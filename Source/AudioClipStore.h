#pragma once
#include "SequencerModel.h"
#include <mutex>
#include <cstdint>
#include <vector>

namespace daw
{
/** Small non-destructive audio clip pool. Source files are decoded off the audio thread;
    the mixer reads clip buffers using try-locks and simple linear sample-rate conversion. */
class AudioClipStore
{
public:
    static constexpr int numClips = 8;

    bool loadClip (int slotIndex, const juce::File& file, juce::String& error)
    {
        const int index = juce::jlimit (0, numClips - 1, slotIndex);
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr) { error = "Unsupported or unreadable audio file."; return false; }
        if (reader->lengthInSamples <= 0 || reader->lengthInSamples > (std::int64_t) reader->sampleRate * 120.0)
        {
            error = "Audio clip must be between 1 sample and 2 minutes.";
            return false;
        }

        const int length = (int) reader->lengthInSamples;
        auto decoded = std::make_unique<juce::AudioBuffer<float>> (2, length);
        decoded->clear();
        if (! reader->read (decoded.get(), 0, length, 0, true, true))
        {
            error = "Could not decode the audio file.";
            return false;
        }
        if (reader->numChannels == 1)
            juce::FloatVectorOperations::copy (decoded->getWritePointer (1), decoded->getReadPointer (0), length);

        auto& clip = clips[(size_t) index];
        const std::lock_guard<std::mutex> lock (clip.mutex);
        clip.audio = std::move (decoded);
        clip.sampleRate = reader->sampleRate;
        clip.startBar = 0;
        clip.destinationInsert = 1;
        clip.gain = 1.0f;
        clip.trimStartSeconds = 0.0f;
        clip.trimEndSeconds = 0.0f;
        clip.pan = 0.0f;
        clip.fileName = file.getFileName();
        clip.filePath = file.getFullPathName();
        clip.loaded = true;
        return true;
    }

    void clearAll()
    {
        for (auto& clip : clips)
        {
            const std::lock_guard<std::mutex> lock (clip.mutex);
            clip.audio.reset(); clip.fileName.clear(); clip.filePath.clear(); clip.loaded = false;
        }
    }

    void setSettings (int slotIndex, int startBar, int destinationInsert, float gain,
                      float trimStartSeconds = 0.0f, float trimEndSeconds = 0.0f, float pan = 0.0f)
    {
        auto& clip = clips[(size_t) juce::jlimit (0, numClips - 1, slotIndex)];
        const std::lock_guard<std::mutex> lock (clip.mutex);
        clip.startBar = juce::jmax (0, startBar);
        clip.destinationInsert = juce::jlimit (0, kNumInserts - 1, destinationInsert);
        clip.gain = juce::jlimit (0.0f, 2.0f, gain);
        clip.trimStartSeconds = juce::jlimit (0.0f, 120.0f, trimStartSeconds);
        clip.trimEndSeconds = juce::jlimit (0.0f, 120.0f, trimEndSeconds);
        clip.pan = juce::jlimit (-1.0f, 1.0f, pan);
    }

    AudioClipInfo getInfo (int slotIndex) const
    {
        const auto& clip = clips[(size_t) juce::jlimit (0, numClips - 1, slotIndex)];
        const std::lock_guard<std::mutex> lock (clip.mutex);
        return { clip.fileName, clip.filePath, clip.startBar, clip.destinationInsert, clip.gain, clip.loaded,
                 clip.trimStartSeconds, clip.trimEndSeconds, clip.pan };
    }

    bool getWaveform (int slotIndex, std::vector<float>& peaks, int bins = 256) const
    {
        if (! juce::isPositiveAndBelow (slotIndex, numClips)) return false;
        const auto& clip = clips[(size_t) slotIndex];
        std::unique_lock<std::mutex> lock (clip.mutex, std::try_to_lock);
        if (! lock.owns_lock() || ! clip.loaded || clip.audio == nullptr) return false;
        bins = juce::jlimit (16, 2048, bins);
        peaks.assign ((size_t) bins, 0.0f);
        const int length = clip.audio->getNumSamples();
        const int stride = juce::jmax (1, length / bins);
        const float* l = clip.audio->getReadPointer (0);
        const float* r = clip.audio->getReadPointer (1);
        for (int b = 0; b < bins; ++b)
        {
            const int begin = b * stride, end = juce::jmin (length, begin + stride);
            float peak = 0.0f;
            for (int i = begin; i < end; ++i) peak = juce::jmax (peak, std::abs (l[i]), std::abs (r[i]));
            peaks[(size_t) b] = peak;
        }
        return true;
    }

    void mixClipRange (int slotIndex, std::array<juce::AudioBuffer<float>, kNumInserts>& inserts,
                       std::int64_t transportStart, int samples, double samplesPerBeat,
                       double clipStartBeat, double clipLengthBeats, double sourceOffsetBeats,
                       double outputRate) noexcept
    {
        if (! juce::isPositiveAndBelow (slotIndex, numClips) || samplesPerBeat <= 0.0) return;
        auto& clip = clips[(size_t) slotIndex];
        std::unique_lock<std::mutex> lock (clip.mutex, std::try_to_lock);
        if (! lock.owns_lock() || ! clip.loaded || clip.audio == nullptr) return;
        const double clipStartSamples = clipStartBeat * samplesPerBeat;
        const double clipEndSamples = clipStartSamples + juce::jmax (0.0625, clipLengthBeats) * samplesPerBeat;
        const double rateRatio = clip.sampleRate / juce::jmax (1.0, outputRate);
        const int length = clip.audio->getNumSamples();
        const int trimStart = juce::jlimit (0, length - 1, (int) (clip.trimStartSeconds * clip.sampleRate));
        const int trimEnd = clip.trimEndSeconds > clip.trimStartSeconds
                          ? juce::jlimit (trimStart + 1, length, (int) (clip.trimEndSeconds * clip.sampleRate)) : length;
        const double sourceOffsetSamples = sourceOffsetBeats * samplesPerBeat * rateRatio;
        const float* srcL = clip.audio->getReadPointer (0);
        const float* srcR = clip.audio->getReadPointer (1);
        const float panLeft = clip.pan > 0.0f ? 1.0f - clip.pan : 1.0f;
        const float panRight = clip.pan < 0.0f ? 1.0f + clip.pan : 1.0f;
        float* left = inserts[(size_t) juce::jlimit (0, kNumInserts - 1, clip.destinationInsert)].getWritePointer (0);
        float* right = inserts[(size_t) juce::jlimit (0, kNumInserts - 1, clip.destinationInsert)].getWritePointer (1);
        for (int i = 0; i < samples; ++i)
        {
            const double absolute = (double) transportStart + (double) i;
            if (absolute < clipStartSamples || absolute >= clipEndSamples) continue;
            const double sourcePosition = (double) trimStart + sourceOffsetSamples
                                        + (absolute - clipStartSamples) * rateRatio;
            const int s0 = (int) sourcePosition;
            if (s0 < trimStart || s0 >= trimEnd) continue;
            const int s1 = juce::jmin (trimEnd - 1, s0 + 1);
            const float frac = (float) (sourcePosition - (double) s0);
            left[i] += (srcL[s0] + (srcL[s1] - srcL[s0]) * frac) * clip.gain * panLeft;
            right[i] += (srcR[s0] + (srcR[s1] - srcR[s0]) * frac) * clip.gain * panRight;
        }
    }

    void mixInto (std::array<juce::AudioBuffer<float>, kNumInserts>& inserts,
                  std::int64_t transportStart, int samples, double samplesPerBar, double outputRate,
                  const std::array<bool, numClips>* skipSlots = nullptr) noexcept
    {
        for (int clipIndex = 0; clipIndex < numClips; ++clipIndex)
        {
            if (skipSlots != nullptr && (*skipSlots)[(size_t) clipIndex]) continue;
            auto& clip = clips[(size_t) clipIndex];
            std::unique_lock<std::mutex> lock (clip.mutex, std::try_to_lock);
            if (! lock.owns_lock() || ! clip.loaded || clip.audio == nullptr) continue;
            const int dest = juce::jlimit (0, kNumInserts - 1, clip.destinationInsert);
            float* left = inserts[(size_t) dest].getWritePointer (0);
            float* right = inserts[(size_t) dest].getWritePointer (1);
            const double clipStart = (double) clip.startBar * samplesPerBar;
            const double rateRatio = clip.sampleRate / juce::jmax (1.0, outputRate);
            const int length = clip.audio->getNumSamples();
            const int trimStart = juce::jlimit (0, length - 1, (int) (clip.trimStartSeconds * clip.sampleRate));
            const int trimEnd = clip.trimEndSeconds > clip.trimStartSeconds
                              ? juce::jlimit (trimStart + 1, length, (int) (clip.trimEndSeconds * clip.sampleRate))
                              : length;
            const float* srcL = clip.audio->getReadPointer (0);
            const float* srcR = clip.audio->getReadPointer (1);
            const float panLeft = clip.pan > 0.0f ? 1.0f - clip.pan : 1.0f;
            const float panRight = clip.pan < 0.0f ? 1.0f + clip.pan : 1.0f;

            for (int i = 0; i < samples; ++i)
            {
                const double outputPosition = (double) transportStart + (double) i - clipStart;
                if (outputPosition < 0.0) continue;
                const double sourcePosition = (double) trimStart + outputPosition * rateRatio;
                const int s0 = (int) sourcePosition;
                if (s0 < trimStart || s0 >= trimEnd) continue;
                const int s1 = juce::jmin (trimEnd - 1, s0 + 1);
                const float frac = (float) (sourcePosition - (double) s0);
                const float l = srcL[s0] + (srcL[s1] - srcL[s0]) * frac;
                const float r = srcR[s0] + (srcR[s1] - srcR[s0]) * frac;
                left[i] += l * clip.gain * panLeft;
                right[i] += r * clip.gain * panRight;
            }
        }
    }

private:
    struct Clip
    {
        mutable std::mutex mutex;
        std::unique_ptr<juce::AudioBuffer<float>> audio;
        double sampleRate = 44100.0;
        int startBar = 0;
        int destinationInsert = 1;
        float gain = 1.0f;
        float trimStartSeconds = 0.0f, trimEndSeconds = 0.0f, pan = 0.0f;
        juce::String fileName, filePath;
        bool loaded = false;
    };
    std::array<Clip, numClips> clips;
};
} // namespace daw
