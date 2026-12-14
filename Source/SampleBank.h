#pragma once
#include "Common.h"
#include <mutex>
#include <cstdint>

namespace daw
{
struct SamplerSlotInfo
{
    juce::String fileName;
    juce::String filePath;
    int rootNote = 36;
    bool loaded = false;
};

/** Eight-slot, key-mapped, polyphonic one-shot sampler.
    Files are decoded on the message thread. Audio uses a non-blocking lock and fixed voice pool. */
class SampleBank
{
public:
    static constexpr int numSlots = 8;
    static constexpr int numVoices = 32;

    bool load (int slotIndex, const juce::File& file, juce::String& error)
    {
        const int index = juce::jlimit (0, numSlots - 1, slotIndex);
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr) { error = "Unsupported or unreadable sample file."; return false; }
        if (reader->lengthInSamples <= 0 || reader->lengthInSamples > (std::int64_t) reader->sampleRate * 60.0)
        { error = "Sampler files must be between 1 sample and 1 minute."; return false; }

        const int length = (int) reader->lengthInSamples;
        auto decoded = std::make_unique<juce::AudioBuffer<float>> (2, length);
        decoded->clear();
        if (! reader->read (decoded.get(), 0, length, 0, true, true))
        { error = "Could not decode sample file."; return false; }
        if (reader->numChannels == 1)
            juce::FloatVectorOperations::copy (decoded->getWritePointer (1), decoded->getReadPointer (0), length);

        const std::lock_guard<std::mutex> lock (mutex);
        auto& slot = slots[(size_t) index];
        slot.audio = std::move (decoded);
        slot.sampleRate = reader->sampleRate;
        slot.fileName = file.getFileName();
        slot.filePath = file.getFullPathName();
        slot.loaded = true;
        for (auto& voice : voices) if (voice.active && voice.slot == index) voice.active = false;
        return true;
    }

    void clear (int slotIndex)
    {
        const int index = juce::jlimit (0, numSlots - 1, slotIndex);
        const std::lock_guard<std::mutex> lock (mutex);
        auto& slot = slots[(size_t) index];
        slot.audio.reset(); slot.fileName.clear(); slot.filePath.clear(); slot.loaded = false;
        for (auto& voice : voices) if (voice.active && voice.slot == index) voice.active = false;
    }

    void clearAll()
    {
        const std::lock_guard<std::mutex> lock (mutex);
        for (auto& slot : slots)
        { slot.audio.reset(); slot.fileName.clear(); slot.filePath.clear(); slot.loaded = false; }
        for (auto& voice : voices) voice.active = false;
    }

    void setRootNote (int slotIndex, int note)
    {
        const int index = juce::jlimit (0, numSlots - 1, slotIndex);
        const std::lock_guard<std::mutex> lock (mutex);
        slots[(size_t) index].rootNote = juce::jlimit (0, 127, note);
    }

    SamplerSlotInfo getInfo (int slotIndex) const
    {
        const int index = juce::jlimit (0, numSlots - 1, slotIndex);
        const std::lock_guard<std::mutex> lock (mutex);
        const auto& slot = slots[(size_t) index];
        return { slot.fileName, slot.filePath, slot.rootNote, slot.loaded };
    }

    /** Trigger nearest-root sample for a MIDI note. Safe to call from the audio callback. */
    void trigger (int midiNote, int velocity, int sampleOffset = 0) noexcept
    {
        std::unique_lock<std::mutex> lock (mutex, std::try_to_lock);
        if (! lock.owns_lock()) return;
        const int note = juce::jlimit (0, 127, midiNote);
        int chosen = -1, distance = 1000;
        for (int i = 0; i < numSlots; ++i)
        {
            const auto& slot = slots[(size_t) i];
            if (! slot.loaded || slot.audio == nullptr) continue;
            const int d = std::abs (slot.rootNote - note);
            if (d < distance) { chosen = i; distance = d; }
        }
        if (chosen < 0) return;
        auto& slot = slots[(size_t) chosen];
        auto& voice = voices[(size_t) nextVoice];
        nextVoice = (nextVoice + 1) % numVoices;
        voice.slot = chosen;
        voice.position = 0.0;
        voice.startDelay = juce::jmax (0, sampleOffset);
        voice.rate = (slot.sampleRate / outputSampleRate) * std::pow (2.0, (note - slot.rootNote) / 12.0);
        voice.gain = (float) juce::jlimit (1, 127, velocity) / 127.0f;
        voice.active = true;
    }

    void setOutputSampleRate (double sr) noexcept
    {
        outputSampleRate = juce::jmax (8000.0, sr);
    }

    /** Mixes active one-shot voices to a stereo DAW channel; no file I/O or allocations. */
    void mixInto (float* left, float* right, int samples) noexcept
    {
        std::unique_lock<std::mutex> lock (mutex, std::try_to_lock);
        if (! lock.owns_lock()) return;
        for (auto& voice : voices)
        {
            if (! voice.active || voice.slot < 0 || voice.slot >= numSlots) continue;
            const auto& slot = slots[(size_t) voice.slot];
            if (slot.audio == nullptr) { voice.active = false; continue; }
            const auto& audio = *slot.audio;
            const int length = audio.getNumSamples();
            const float* sourceLeft = audio.getReadPointer (0);
            const float* sourceRight = audio.getReadPointer (1);
            for (int i = 0; i < samples; ++i)
            {
                if (voice.startDelay > 0) { --voice.startDelay; continue; }
                const int index = (int) voice.position;
                if (index >= length) { voice.active = false; break; }
                const int next = juce::jmin (index + 1, length - 1);
                const float frac = (float) (voice.position - index);
                const float l = sourceLeft[index] + (sourceLeft[next] - sourceLeft[index]) * frac;
                const float r = sourceRight[index] + (sourceRight[next] - sourceRight[index]) * frac;
                left[i] += l * voice.gain * 0.8f;
                right[i] += r * voice.gain * 0.8f;
                voice.position += voice.rate;
            }
        }
    }

private:
    struct Slot
    {
        std::unique_ptr<juce::AudioBuffer<float>> audio;
        double sampleRate = 44100.0;
        juce::String fileName, filePath;
        int rootNote = 36;
        bool loaded = false;
    };
    struct Voice
    {
        int slot = -1;
        double position = 0.0, rate = 1.0;
        int startDelay = 0;
        float gain = 1.0f;
        bool active = false;
    };
    mutable std::mutex mutex;
    std::array<Slot, numSlots> slots;
    std::array<Voice, numVoices> voices;
    int nextVoice = 0;
    double outputSampleRate = 44100.0;
};
} // namespace daw
