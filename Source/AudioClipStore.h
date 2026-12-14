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
    static constexpr int numClips = 256;
    struct Shape { float gain, pitch, stretch, fadeIn, fadeOut; float env[4]; };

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
                      float trimStartSeconds = 0.0f, float trimEndSeconds = 0.0f, float pan = 0.0f,
                      float fadeInSeconds = 0.0f, float fadeOutSeconds = 0.0f,
                      float pitchSemitones = 0.0f, float speed = 1.0f, bool loop = false)
    {
        auto& clip = clips[(size_t) juce::jlimit (0, numClips - 1, slotIndex)];
        const std::lock_guard<std::mutex> lock (clip.mutex);
        clip.startBar = juce::jmax (0, startBar);
        clip.destinationInsert = juce::jlimit (0, kNumInserts - 1, destinationInsert);
        clip.gain = juce::jlimit (0.0f, 2.0f, gain);
        clip.trimStartSeconds = juce::jlimit (0.0f, 120.0f, trimStartSeconds);
        clip.trimEndSeconds = juce::jlimit (0.0f, 120.0f, trimEndSeconds);
        clip.pan = juce::jlimit (-1.0f, 1.0f, pan);
        clip.fadeInSeconds = juce::jlimit (0.0f, 30.0f, fadeInSeconds);
        clip.fadeOutSeconds = juce::jlimit (0.0f, 30.0f, fadeOutSeconds);
        clip.pitchSemitones = juce::jlimit (-24.0f, 24.0f, pitchSemitones);
        clip.speed = juce::jlimit (0.25f, 4.0f, speed);
        clip.loop = loop;
    }

    AudioClipInfo getInfo (int slotIndex) const
    {
        const auto& clip = clips[(size_t) juce::jlimit (0, numClips - 1, slotIndex)];
        const std::lock_guard<std::mutex> lock (clip.mutex);
        return { clip.fileName, clip.filePath, clip.startBar, clip.destinationInsert, clip.gain, clip.loaded,
                 clip.trimStartSeconds, clip.trimEndSeconds, clip.pan, clip.fadeInSeconds, clip.fadeOutSeconds, clip.pitchSemitones, clip.speed, clip.loop };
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

    void setArrangerOnly (int slot) { auto& c = clips[(size_t) slot]; const std::lock_guard<std::mutex> l (c.mutex); c.arrangerOnly = true; }
    double seconds (int slot)
    {
        if (! juce::isPositiveAndBelow (slot, numClips)) return 0.0;
        auto& c = clips[(size_t) slot]; const std::lock_guard<std::mutex> l (c.mutex);
        return c.audio != nullptr ? c.audio->getNumSamples() / c.sampleRate : 0.0;
    }
    std::vector<float> peaks (int slot, int count)
    {
        std::vector<float> out;
        if (! juce::isPositiveAndBelow (slot, numClips)) return out;
        auto& c = clips[(size_t) slot]; const std::lock_guard<std::mutex> l (c.mutex);
        if (c.audio == nullptr) return out;
        const int len = c.audio->getNumSamples();
        for (int i = 0; i < count; ++i)
        {
            const int a = (int) ((juce::int64) len * i / count), b = (int) ((juce::int64) len * (i + 1) / count);
            out.push_back (c.audio->getMagnitude (0, a, juce::jmax (0, b - a)));
        }
        return out;
    }

    void mixClipRange (int slotIndex, std::array<juce::AudioBuffer<float>, kNumInserts>& inserts,
                       std::int64_t transportStart, int samples, double samplesPerBeat,
                       double clipStartBeat, double clipLengthBeats, double sourceOffsetBeats,
                       double outputRate, const Shape& shape) noexcept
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
            const double t = absolute - clipStartSamples;
            const double pitchRatio = std::pow (2.0, shape.pitch / 12.0), stretch = juce::jmax (0.25f, shape.stretch);
            auto read = [&] (const float* src, double position)
            {
                const int s0 = (int) position;
                if (s0 < trimStart || s0 >= trimEnd) return 0.0f;
                return src[s0] + (src[juce::jmin (trimEnd - 1, s0 + 1)] - src[s0]) * (float) (position - s0);
            };
            float l = 0.0f, r = 0.0f;
            const double base = (double) trimStart + sourceOffsetSamples;
            if (stretch == 1.0 && pitchRatio == 1.0) { l = read (srcL, base + t * rateRatio); r = read (srcR, base + t * rateRatio); }
            else
            {
                // two overlapping Hann grains: stretch moves the grain origin, pitch sets the speed inside it
                constexpr double hop = 1024.0;
                const double k = std::floor (t / hop);
                for (int grain = 0; grain < 2; ++grain)
                {
                    const double origin = (k - grain) * hop, gt = t - origin;
                    if (origin < 0.0) continue;
                    const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (gt / hop));
                    const double position = base + (origin / stretch + gt * pitchRatio) * rateRatio;
                    const float weight = k < 1.0 ? 1.0f : w;
                    l += read (srcL, position) * weight; r += read (srcR, position) * weight;
                }
            }
            const double beats = t / samplesPerBeat, leftBeats = (clipEndSamples - absolute) / samplesPerBeat;
            const float x = (float) juce::jlimit (0.0, 2.999, 3.0 * t / (clipEndSamples - clipStartSamples));
            const int p = (int) x;
            float level = clip.gain * shape.gain * (shape.env[p] + (shape.env[p + 1] - shape.env[p]) * (x - p));
            if (beats < shape.fadeIn) level *= (float) beats / shape.fadeIn;
            if (leftBeats < shape.fadeOut) level *= (float) leftBeats / shape.fadeOut;
            left[i] += l * level * panLeft;
            right[i] += r * level * panRight;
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
            if (clip.arrangerOnly) continue;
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
                const double sourceLength = (double) (trimEnd - trimStart);
                const double pitchRatio = std::pow (2.0, (double) clip.pitchSemitones / 12.0);
                const double playbackRatio = rateRatio * pitchRatio * (double) clip.speed;
                double relativeSource = outputPosition * playbackRatio;
                if (clip.loop && sourceLength > 1.0) relativeSource = std::fmod (relativeSource, sourceLength);
                if (relativeSource >= sourceLength) continue;
                const double sourcePosition = (double) trimStart + relativeSource;
                const int s0 = (int) sourcePosition;
                if (s0 < trimStart || s0 >= trimEnd) continue;
                const int s1 = juce::jmin (trimEnd - 1, s0 + 1);
                const float frac = (float) (sourcePosition - (double) s0);
                const float l = srcL[s0] + (srcL[s1] - srcL[s0]) * frac;
                const float r = srcR[s0] + (srcR[s1] - srcR[s0]) * frac;
                const double elapsedSeconds = outputPosition / juce::jmax (1.0, outputRate);
                const double remainingSeconds = (sourceLength - relativeSource) / juce::jmax (1.0, clip.sampleRate * pitchRatio * clip.speed);
                float envelope = 1.0f;
                if (clip.fadeInSeconds > 0.0f) envelope *= (float) juce::jlimit (0.0, 1.0, elapsedSeconds / clip.fadeInSeconds);
                if (clip.fadeOutSeconds > 0.0f && ! clip.loop) envelope *= (float) juce::jlimit (0.0, 1.0, remainingSeconds / clip.fadeOutSeconds);
                left[i] += l * clip.gain * panLeft * envelope;
                right[i] += r * clip.gain * panRight * envelope;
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
        float fadeInSeconds = 0.0f, fadeOutSeconds = 0.0f, pitchSemitones = 0.0f, speed = 1.0f;
        bool loop = false;
        juce::String fileName, filePath;
        bool loaded = false, arrangerOnly = false;
    };
    std::array<Clip, numClips> clips;
};
} // namespace daw
