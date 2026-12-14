#pragma once
#include "Common.h"
#include "Curves.h"
#include "AdvancedWorkflow.h"

namespace daw
{
constexpr int kNumTracks      = 4;    // channels: Kick, Snare, Hi-Hat, Bass
constexpr int kNumDrums       = 3;    // channels 0..2 are step drums, channel 3 is the piano-roll bass
constexpr int kNumSteps       = 16;
constexpr int kNumPatterns    = 32;
constexpr int kPlaylistLanes  = 4;
constexpr int kPlaylistBars   = 64;
constexpr int kNumInserts     = 33;   // insert 0 = Master, 1..32 = inserts
constexpr int kSlotsPerInsert = 8;
constexpr int kWaveBuckets    = 1024; // overview resolution of the recorded take
constexpr int kBassLow        = 0;    // MIDI 0 (full 128-note range)
constexpr int kBassHigh       = 127;  // G9 (full 128-note range)
constexpr int kDefaultBassNote = 33;  // A1
constexpr int kMaxPolyNotes = 2048;
constexpr int kMaxPatternSteps = 65536; // 4,096 bars at 16 steps/bar; bounded real-time storage
constexpr int kAutomationLanes = 8;

inline const char* const kTrackNames[kNumTracks] = { "Kick", "Snare", "Hi-Hat", "Bass" };

enum FxType : int
{
    kFxNone = 0, kFxLowPass, kFxHighPass, kFxDelay, kFxDrive, kFxPeakingEQ,
    kFxCompressor, kFxStereoWidth, kFxBitCrusher, kFxReverb, kFxNoiseGate, kFxChorus, kFxFlanger, kFxMultiband, kNumFxTypes
};
inline const char* const kFxNames[kNumFxTypes] =
{
    "(none)", "Low-pass", "High-pass", "Delay", "Drive", "Parametric EQ",
    "Compressor", "Stereo Width", "Bit Crusher", "Reverb", "Noise Gate", "Chorus", "Flanger", "Multiband Comp"
};

inline juce::String insertName (int i) { return i == 0 ? juce::String ("Master") : "Insert " + juce::String (i); }

/** A polyphonic note event stored in a fixed-size, audio-thread-safe pattern pool. */
struct PolyNote
{
    std::atomic<bool> active { false };
    std::atomic<int> startStep { 0 };
    std::atomic<int> pitch { kDefaultBassNote };
    std::atomic<int> length { 1 };
    std::atomic<int> velocity { 100 };
    std::atomic<int> modulation { 0 }; // per-note modulation lane, 0..127
};

/** One pattern: 3 drum step rows, legacy bass note lane, and a polyphonic MIDI note pool. */
struct Pattern
{
    std::array<std::array<std::atomic<bool>, kNumSteps>, kNumDrums> drums;
    std::array<std::atomic<int>, kNumSteps> bassNote;   // MIDI note, or -1 = no note starts here
    std::array<std::atomic<int>, kNumSteps> bassLen;    // length in steps (legacy projects)
    std::array<PolyNote, kMaxPolyNotes> polyNotes;
    std::atomic<int> lengthSteps { kNumSteps };

    Pattern() { clear(); }

    void clear()
    {
        for (auto& row : drums) for (auto& s : row) s.store (false);
        for (auto& n : bassNote) n.store (-1);
        for (auto& l : bassLen)  l.store (1);
        for (auto& n : polyNotes) n.active.store (false);
        lengthSteps.store (kNumSteps);
    }

    void migrateLegacyNotes()
    {
        for (const auto& n : polyNotes) if (n.active.load()) return;
        for (int step = 0; step < kNumSteps; ++step)
        {
            const int pitch = bassNote[(size_t) step].load();
            if (pitch >= 0) addPolyNote (step, pitch, bassLen[(size_t) step].load(), 100);
        }
    }

    int addPolyNote (int step, int note, int len, int vel = 100)
    {
        for (int i = 0; i < kMaxPolyNotes; ++i)
        {
            auto& n = polyNotes[(size_t) i];
            if (! n.active.load())
            {
                const int safeStart = juce::jlimit (0, kMaxPatternSteps - 1, step);
                const int safeLength = juce::jlimit (1, kMaxPatternSteps - safeStart, len);
                n.startStep.store (safeStart);
                n.pitch.store (juce::jlimit (0, 127, note));
                n.length.store (safeLength);
                n.velocity.store (juce::jlimit (1, 127, vel));
                n.modulation.store (0);
                lengthSteps.store (juce::jmax (lengthSteps.load(), safeStart + safeLength));
                n.active.store (true);
                return i;
            }
        }
        return -1;
    }

    void copyFrom (const Pattern& o)
    {
        lengthSteps.store (o.lengthSteps.load());
        for (size_t d = 0; d < (size_t) kNumDrums; ++d)
            for (size_t s = 0; s < (size_t) kNumSteps; ++s)
                drums[d][s].store (o.drums[d][s].load());
        for (size_t s = 0; s < (size_t) kNumSteps; ++s)
        {
            bassNote[s].store (o.bassNote[s].load());
            bassLen[s].store (o.bassLen[s].load());
        }
        for (size_t i = 0; i < (size_t) kMaxPolyNotes; ++i)
        {
            const auto& src = o.polyNotes[i]; auto& dst = polyNotes[i];
            const bool active = src.active.load();
            dst.active.store (false);
            dst.startStep.store (src.startStep.load());
            dst.pitch.store (src.pitch.load());
            dst.length.store (src.length.load());
            dst.velocity.store (src.velocity.load());
            dst.modulation.store (src.modulation.load());
            dst.active.store (active);
        }
    }

    bool stepOn (int track, int step) const noexcept
    {
        return track < kNumDrums ? drums[(size_t) track][(size_t) step].load (std::memory_order_relaxed)
                                 : bassNote[(size_t) step].load (std::memory_order_relaxed) >= 0;
    }
};

/** A channel (instrument): its fader, mute/solo, and which mixer insert it feeds. */
struct TrackState
{
    std::atomic<float> gain     { 0.8f };
    std::atomic<bool>  mute     { false };
    std::atomic<bool>  solo     { false };
    std::atomic<float> peak     { 0.0f };
    std::atomic<int>   insert   { 1 };
    std::atomic<int>   sendDest { 0 };
    std::atomic<float> sendGain { 0.0f };
};

struct AutomationLane
{
    std::atomic<bool> enabled { false };
    std::atomic<int> targetTrack { 0 };
    std::array<std::atomic<float>, kNumSteps> values;
    AutomationLane() { for (auto& v : values) v.store (1.0f); }
};

struct PluginParameterAutomation
{
    std::atomic<bool> enabled { false };
    std::atomic<int> insert { 1 };
    std::atomic<int> parameter { 0 };
    std::array<std::atomic<float>, kNumSteps> values;
    PluginParameterAutomation() { for (auto& v : values) v.store (0.0f); }
};

struct AudioClipInfo
{
    juce::String fileName;
    juce::String filePath;
    int startBar = 0;
    int destinationInsert = 1;
    float gain = 1.0f;
    bool loaded = false;
    float trimStartSeconds = 0.0f;
    float trimEndSeconds = 0.0f; // zero means end of file
    float pan = 0.0f;
    float fadeInSeconds = 0.0f, fadeOutSeconds = 0.0f;
    float pitchSemitones = 0.0f, speed = 1.0f;
    bool loop = false;
};

struct EffectSlot
{
    std::atomic<int>   type { kFxNone };
    std::atomic<float> p1 { 0.0f }, p2 { 0.0f }, mix { 1.0f }, p3 { 0.0f };
    // LowPass/HighPass: p1 = cutoff Hz, p2 = Q.   Delay: p1 = time ms, p2 = feedback.   Drive: p1 = drive, p2 = level.
};

struct InsertState
{
    std::atomic<float> gain { 0.8f };
    std::atomic<bool>  mute { false };
    std::atomic<float> peak { 0.0f };
    std::array<EffectSlot, kSlotsPerInsert> slots;
    std::atomic<float> width { 1.0f }, sendAmount { 0.0f };
    std::atomic<int> sidechain { 0 }, sendTo { 0 };    // 0 = off
    std::atomic<bool> clipped { false };
};

/** The single shared "document". UI writes, audio thread reads (and vice versa for
    currentStep / peaks). Everything is a lock-free atomic with fixed size. */
struct SequencerModel
{
    AdvancedWorkflowState advanced;
    std::array<Pattern, kNumPatterns> patterns;
    std::array<std::array<std::atomic<int>, kPlaylistBars>, kPlaylistLanes> playlist;   // pattern index or -1
    std::array<TrackState,  kNumTracks>  tracks;
    std::array<InsertState, kNumInserts> inserts;
    std::array<AutomationLane, kAutomationLanes> automation;
    std::array<PluginParameterAutomation, 8> pluginAutomation;
    std::array<CurveLane, kCurveLanes> curves;

    // Mastering controls: conservative defaults keep the original master sound.
    std::atomic<float> masterThresholdDb { -9.0f };
    std::atomic<float> masterRatio { 2.0f };
    std::atomic<float> masterCeilingDb { -1.0f };
    std::atomic<float> masterSaturation { 1.0f };

    // Built-in poly synth patch (also used when no VST3 instrument is loaded).
    std::atomic<int>   synthWaveform { 1 }; // sine, saw, square, triangle
    std::atomic<float> synthAttack { 0.005f };
    std::atomic<float> synthDecay { 0.12f };
    std::atomic<float> synthSustain { 0.70f };
    std::atomic<float> synthRelease { 0.18f };
    std::atomic<float> synthCutoff { 12000.0f };

    // Transport
    std::atomic<bool>  playing        { false };
    std::atomic<bool>  songMode       { false };   // false = PAT (loop the selected pattern), true = SONG (play playlist)
    std::atomic<float> bpm            { 120.0f };
    std::atomic<int>   currentPattern { 0 };       // selected for editing, and played in PAT mode
    std::atomic<int>   currentStep    { -1 };
    std::atomic<int>   currentBar     { -1 };
    std::atomic<int>   playingPattern { -1 };
    std::atomic<int>   lastBassPitch  { kDefaultBassNote };
    std::atomic<int>   revision       { 0 };       // bumped after project load/new so the UI re-syncs

    // Audio recording: one mono take, captured from input channel 0
    std::atomic<bool>   recordArmed   { false };
    std::atomic<bool>   recording     { false };
    std::atomic<bool>   monitor       { false };
    std::atomic<bool>   takeMute      { false };
    std::atomic<bool>   clearTake     { false };
    std::atomic<float>  takeGain      { 0.9f };
    std::atomic<int>    takeInsert    { 5 };
    std::atomic<float>  inputGain     { 1.0f };
    std::atomic<float>  inputPeak     { 0.0f };
    std::atomic<float>  latencyTrimMs { 0.0f };
    std::atomic<int>    takeLength    { 0 };
    std::atomic<int>    takeCapacity  { 0 };
    std::atomic<double> sampleRate    { 44100.0 };
    std::array<std::atomic<float>, kWaveBuckets> wave;

    SequencerModel()
    {
        for (auto& w : wave) w.store (0.0f);
        resetProject (true);
    }

    void setBpm (float v) noexcept { bpm.store (juce::jlimit (30.0f, 300.0f, v)); }

    bool anySolo() const noexcept
    {
        for (auto& t : tracks)
            if (t.solo.load (std::memory_order_relaxed)) return true;
        return false;
    }

    /** Params are stored before the type so the audio thread never sees a new type with stale params. */
    static void applyFxDefaults (EffectSlot& s, int type) noexcept
    {
        switch (type)
        {
            case kFxLowPass:  s.p1.store (18000.0f); s.p2.store (0.7f); s.mix.store (1.0f);  break;
            case kFxHighPass: s.p1.store (80.0f);    s.p2.store (0.7f); s.mix.store (1.0f);  break;
            case kFxDelay:    s.p1.store (300.0f);   s.p2.store (0.35f); s.mix.store (0.25f); break;
            case kFxDrive:    s.p1.store (4.0f);     s.p2.store (0.7f); s.mix.store (1.0f);  break;
            case kFxPeakingEQ: s.p3.store (0.707f); s.p1.store (1000.0f); s.p2.store (0.0f); s.mix.store (1.0f); break;
            case kFxCompressor: s.p1.store (-18.0f); s.p2.store (4.0f); s.mix.store (1.0f); break;
            case kFxStereoWidth: s.p1.store (1.0f); s.p2.store (0.0f); s.mix.store (1.0f); break;
            case kFxBitCrusher: s.p1.store (8.0f); s.p2.store (4.0f); s.mix.store (1.0f); break;
            case kFxReverb: s.p1.store (0.55f); s.p2.store (0.35f); s.mix.store (0.25f); break;
            case kFxMultiband: s.p1.store (-20.0f); s.p2.store (3.0f); s.p3.store (0.0f); s.mix.store (1.0f); break;
            case kFxNoiseGate: s.p1.store (-42.0f); s.p2.store (120.0f); s.mix.store (1.0f); break;
            case kFxChorus: s.p1.store (0.8f); s.p2.store (8.0f); s.mix.store (0.35f); break;
            case kFxFlanger: s.p1.store (0.25f); s.p2.store (0.35f); s.mix.store (0.5f); break;
            default:          s.p1.store (0.0f);     s.p2.store (0.0f); s.mix.store (1.0f);  break;
        }
        s.type.store (type);
    }

    void resetProject (bool demo)
    {
        advanced = AdvancedWorkflowState{};
        playing.store (false);
        for (auto& p : patterns) p.clear();
        for (auto& lane : playlist) for (auto& b : lane) b.store (-1);

        bpm.store (120.0f);
        songMode.store (false);
        currentPattern.store (0);

        for (size_t t = 0; t < (size_t) kNumTracks; ++t)
        {
            tracks[t].gain.store (0.8f);
            tracks[t].mute.store (false);
            tracks[t].solo.store (false);
            tracks[t].insert.store ((int) t + 1);
            tracks[t].sendDest.store (0);
            tracks[t].sendGain.store (0.0f);
        }
        for (auto& c : curves) { c.enabled = false; c.type = 0; c.target = 0; c.parameter = 0; c.reset (curveVolume); }
        for (auto& lane : pluginAutomation)
        {
            lane.enabled.store (false); lane.insert.store (1); lane.parameter.store (0);
            for (auto& v : lane.values) v.store (0.0f);
        }
        for (auto& lane : automation)
        {
            lane.enabled.store (false);
            lane.targetTrack.store (0);
            for (auto& v : lane.values) v.store (1.0f);
        }
        masterThresholdDb.store (-9.0f);
        masterRatio.store (2.0f);
        masterCeilingDb.store (-1.0f);
        masterSaturation.store (1.0f);
        synthWaveform.store (1);
        synthAttack.store (0.005f);
        synthDecay.store (0.12f);
        synthSustain.store (0.70f);
        synthRelease.store (0.18f);
        synthCutoff.store (12000.0f);
        for (auto& ins : inserts)
        {
            ins.gain.store (0.8f);
            ins.mute.store (false);
            for (auto& slot : ins.slots) applyFxDefaults (slot, kFxNone);
            ins.width = 1.0f; ins.sendAmount = 0.0f; ins.sidechain = 0; ins.sendTo = 0; ins.clipped = false;
        }
        applyFxDefaults (inserts[0].slots[0], kFxLowPass);          // master: low-pass (open) ...
        applyFxDefaults (inserts[0].slots[1], kFxDelay);            // ... and a little delay
        inserts[0].slots[1].mix.store (0.2f);

        takeGain.store (0.9f);
        takeMute.store (false);
        takeInsert.store (5);

        if (demo) loadDemo();
        revision.fetch_add (1);
    }

    void loadDemo()
    {
        auto& p0 = patterns[0];
        for (int s : { 0, 4, 8, 12 })                      p0.drums[0][(size_t) s].store (true);
        for (int s : { 4, 12 })                            p0.drums[1][(size_t) s].store (true);
        for (int s : { 0, 2, 4, 6, 8, 10, 12, 14 })        p0.drums[2][(size_t) s].store (true);

        auto bass = [] (Pattern& p, int step, int note, int len)
        { p.bassNote[(size_t) step].store (note); p.bassLen[(size_t) step].store (len); };
        bass (p0, 0, 33, 2);  bass (p0, 3, 33, 2);  bass (p0, 6, 43, 2);
        bass (p0, 8, 33, 2);  bass (p0, 11, 33, 2); bass (p0, 14, 40, 2);

        auto& p1 = patterns[1];
        p1.copyFrom (p0);
        for (int s : { 7, 14 }) p1.drums[1][(size_t) s].store (true);
        bass (p1, 0, 36, 2);  bass (p1, 6, 46, 2);  bass (p1, 14, 43, 2);

        for (int b : { 0, 1, 3 }) playlist[0][(size_t) b].store (0);
        playlist[0][2].store (1);
        for (auto& pattern : patterns) pattern.migrateLegacyNotes();
    }
};
} // namespace daw
