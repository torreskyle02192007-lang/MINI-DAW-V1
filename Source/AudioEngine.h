#pragma once
#include "Recorder.h"
#include "Common.h"
#include "SequencerModel.h"
#include "Voices.h"
#include "Effects.h"
#include "PluginHost.h"
#include "AudioClipStore.h"
#include "SampleBank.h"
#include "ProAudioFeatures.h"
#include <cstdint>
#include <vector>

namespace daw
{
/** Owns the DSP graph and is the device callback itself (so it sees the input channels):

      clock -> active pattern(s) (PAT: selected pattern, SONG: every playlist lane at this bar) -> voices
      voices / recorded take -> channel gain, mute, solo -> routed insert
      insert i (1..7): 4 effect slots -> fader -> Master insert
      Master: 4 effect slots -> fader -> soft clip -> device

    Thread rules:
      - audioDeviceAboutToStart / saveTake / constructor: message or device thread, may allocate.
      - audioDeviceIOCallbackWithContext: audio thread. Only atomics + pre-allocated buffers.
        No locks, no allocation, no UI, no file I/O. */
struct CapturedMidiEvent
{
    enum class Type { noteOn, noteOff, controller, programChange };
    Type type = Type::noteOn;
    int channel = 1;
    int data1 = 0;
    int data2 = 0;
    double timeSeconds = 0.0;
};

struct AudioExportOptions
{
    double sampleRate = 44100.0;
    int bitDepth = 24; // WAV: 16, 24, or 32-bit float
    bool mono = false;
    bool selectedPattern = false;
    bool normalize = false;
    float normalizeCeilingDb = -1.0f;
};

class AudioEngine : public juce::AudioIODeviceCallback, public juce::MidiInputCallback
{
public:
    explicit AudioEngine (SequencerModel& m) : model (m) {}

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override {}

    /** Called on JUCE MIDI input threads. Queue only; audio processing drains the queue. */
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;
    /** Message-thread only: drains the bounded MIDI capture queue into out. */
    void drainCapturedMidiEvents (std::vector<CapturedMidiEvent>& out);
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext& context) override;

    /** Message thread only. Writes the current take as a 24-bit mono WAV. Refuses while recording. */
    bool saveTake (const juce::File& file) const;
    bool renderSongToFile (const juce::File& file, juce::String& error, const AudioExportOptions& options = {});
    Recorder studio;
    void armMultiTrackRecording (bool arm) noexcept { multiTrack.arm (arm); }
    void stopMultiTrackRecording() noexcept { multiTrack.stop(); }
    bool isMultiTrackRecording() const noexcept { return multiTrack.recording.load(); }
    bool isMultiTrackArmed() const noexcept { return multiTrack.armed.load(); }
    bool saveMultiTrackTake (const juce::File& file) const { return multiTrack.save (file); }
    MidiLearnMap& midiLearn() noexcept { return midiMap; }
    PluginHost& pluginHost() noexcept { return plugins; }
    double getSampleRate() const noexcept { return sampleRate; }
    void setArrangerOnly (int slot) { clipStore.setArrangerOnly (slot); }
    double audioSeconds (int slot) { return clipStore.seconds (slot); }
    std::vector<float> audioPeaks (int slot, int count) { return clipStore.peaks (slot, count); }
    bool loadAudioClip (int slot, const juce::File& file, juce::String& error) { return clipStore.loadClip (slot, file, error); }
    void setAudioClipSettings (int slot, int startBar, int destinationInsert, float gain,
                               float trimStart = 0.0f, float trimEnd = 0.0f, float pan = 0.0f,
                               float fadeIn = 0.0f, float fadeOut = 0.0f,
                               float pitchSemitones = 0.0f, float speed = 1.0f, bool loop = false)
    { clipStore.setSettings (slot, startBar, destinationInsert, gain, trimStart, trimEnd, pan,
                             fadeIn, fadeOut, pitchSemitones, speed, loop); }
    AudioClipInfo getAudioClipInfo (int slot) const { return clipStore.getInfo (slot); }
    bool getAudioWaveform (int slot, std::vector<float>& peaks, int bins = 256) const { return clipStore.getWaveform (slot, peaks, bins); }
    void clearAudioClips() { clipStore.clearAll(); }
    bool loadSamplerSample (int slot, const juce::File& file, juce::String& error) { return sampler.load (slot, file, error); }
    void setSamplerRootNote (int slot, int note) { sampler.setRootNote (slot, note); }
    SamplerSlotInfo getSamplerInfo (int slot) const { return sampler.getInfo (slot); }
    void clearSamplerSample (int slot) { sampler.clear (slot); }
    void clearSampler() { sampler.clearAll(); }

private:
    static constexpr int kChunk = 512;              // internal block size, independent of device buffer
    static constexpr double kMaxTakeSeconds = 60.0; // pre-allocated take length

    void prepare (double sr);
    void renderChunk (int numSamples, const float* input) noexcept;
    void triggerStep (int step, int bar, bool song, double samplesPerStep, int sampleOffset, int blockSize) noexcept;
    int  songLength() const noexcept;
    void finishRecording() noexcept;
    void applyMixerCurves (int insert, float* L, float* R, int n) noexcept;
    void runSlots (int insertIndex, float* L, float* R, int n) noexcept;

    SequencerModel& model;
    double sampleRate = 44100.0;

    // Transport clock (audio-thread-only state)
    bool    wasPlaying       = false;
    int     stepIndex        = 0;
    int     barIndex         = 0;
    double  samplesUntilStep = 0.0;
    std::int64_t transportSamples = 0;
    const float* const* deviceInputs = nullptr; int deviceInputCount = 0, deviceInputOffset = 0;
    float curvePos[kChunk] = {};                    // 0..1 in the bar, -1 when stopped
    float filterState[kNumTracks][2] = {};

    // Recording state
    bool  recordingActive = false;
    int   takeWritePos    = 0;
    int   takeCapacity    = 0;
    int   bucketSize      = 1;
    int   curBucket       = -1;
    float bucketMax       = 0.0f;
    int   latencyComp     = 0;

    KickVoice kick; SnareVoice snare; HatVoice hat;
    std::array<PolySynthVoice, 32> polyBass;
    int nextPolyVoice = 0;
    struct PendingNoteOff { int note = -1; int samplesRemaining = 0; bool active = false; };
    std::array<PendingNoteOff, 128> pendingNoteOffs;
    juce::MidiBuffer instrumentMidi;
    juce::MidiMessageCollector externalMidiCollector;
    static constexpr int midiCaptureCapacity = 4096;
    std::array<CapturedMidiEvent, midiCaptureCapacity> midiCaptureQueue {};
    juce::CriticalSection midiCaptureLock;
    int midiCaptureRead = 0, midiCaptureWrite = 0;
    PluginHost plugins;
    MidiLearnMap midiMap;
    MultiTrackTakeRecorder multiTrack;
    TruePeakGuard truePeakGuard;
    std::array<juce::AudioBuffer<float>, kNumInserts> latencyDelay;
    std::array<int, kNumInserts> latencyWrite {};
    AudioClipStore clipStore;
    SampleBank sampler;
    juce::AudioBuffer<float> stereoBassOut;
    float masterEnvelopeL = 0.0f, masterEnvelopeR = 0.0f;
    std::array<float, 64> sidechainEnvelope {};

    juce::AudioBuffer<float> takeBuf;       // 1 x (60 s)
    juce::AudioBuffer<float> takeOut;       // 1 x kChunk
    juce::AudioBuffer<float> trackBuf;      // kNumTracks x kChunk (mono per channel)
    std::array<juce::AudioBuffer<float>, kNumInserts> insertBuf;   // stereo per insert
    std::array<juce::SmoothedValue<float>, kNumTracks>  trackGain;
    std::array<juce::SmoothedValue<float>, kNumInserts> insertGain;
    juce::SmoothedValue<float> takeGainSmoothed;
    std::array<std::array<EffectUnit, kSlotsPerInsert>, kNumInserts> fx;
};
} // namespace daw
