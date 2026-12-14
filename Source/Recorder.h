#pragma once
#include "Common.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace daw
{
/** A take never changes its audio. Editing only moves the trim points, fades and gain. */
struct Take
{
    std::shared_ptr<const juce::AudioBuffer<float>> audio;
    juce::int64 start = 0;              // timeline position of audio sample 0 (latency removed)
    int in = 0, out = 0, fadeIn = 0, fadeOut = 0;
    float gain = 1.0f;
    float sample (int i) const noexcept
    {
        float g = gain;
        if (i - in < fadeIn)  g *= (float) (i - in) / (float) fadeIn;
        if (out - i < fadeOut) g *= (float) (out - i) / (float) fadeOut;
        return audio->getSample (0, i) * g;
    }
};

struct RecTrack
{
    std::atomic<bool> armed { false }, monitor { false }, done { false };
    std::atomic<int> input { 0 };
    std::atomic<float> gain { 1.0f }, peak { 0.0f };
    std::vector<Take> takes;            // message thread; changed under Recorder::lock
    int active = -1;
    juce::AudioBuffer<float> buffer;    // capture scratch, preallocated
    int written = 0; juce::int64 start = 0; bool recording = false;
};

class Recorder
{
public:
    static constexpr int numTracks = 4, maxSeconds = 120;
    std::array<RecTrack, numTracks> tracks;
    std::atomic<bool> punch { false };
    std::atomic<float> punchIn { 0.0f }, punchOut { 8.0f }, offsetMs { 0.0f };
    juce::SpinLock lock;
    juce::StringArray inputNames;       // active device inputs, message thread
    double rate = 0.0;

    void prepare (juce::AudioIODevice& device)
    {
        inputNames.clear();
        const auto names = device.getInputChannelNames();
        const auto activeBits = device.getActiveInputChannels();
        for (int i = 0; i < names.size(); ++i) if (activeBits[i]) inputNames.add (names[i]);
        if (device.getCurrentSampleRate() == rate) return;   // keep takes across device changes
        const juce::SpinLock::ScopedLockType sl (lock);
        rate = device.getCurrentSampleRate();
        for (auto& t : tracks) { t.takes.clear(); t.active = -1; t.recording = false; t.done = false; t.buffer.setSize (1, (int) rate * maxSeconds); }
    }

    void process (const float* const* in, int channels, int offset, int n, bool playing,
                  juce::int64 position, int latency, float* L, float* R) noexcept
    {
        const juce::SpinLock::ScopedTryLockType sl (lock);
        const bool punching = punch.load();
        const auto pIn = (juce::int64) (punchIn.load() * rate), pOut = (juce::int64) (punchOut.load() * rate);
        const auto lat = (juce::int64) latency + (juce::int64) (offsetMs.load() * 0.001 * rate);
        for (auto& t : tracks)
        {
            const int c = t.input.load();
            const float* src = (in != nullptr && c >= 0 && c < channels && in[c] != nullptr) ? in[c] + offset : nullptr;
            const bool armed = t.armed.load(), monitor = t.monitor.load();
            const float g = t.gain.load();
            float pk = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float x = src != nullptr ? src[i] * g : 0.0f;
                pk = juce::jmax (pk, std::abs (x));
                if (monitor) { L[i] += x; R[i] += x; }
                const auto heard = position + i - lat;        // where the player was in the song
                const bool inRange = heard >= 0 && (! punching || (heard >= pIn && heard < pOut));
                if (playing && armed && inRange && ! t.done.load() && t.written < t.buffer.getNumSamples())
                {
                    if (! t.recording) { t.recording = true; t.written = 0; t.start = heard; }
                    t.buffer.setSample (0, t.written++, x);
                }
                else if (t.recording && (! playing || ! armed || ! inRange || t.written >= t.buffer.getNumSamples()))
                { t.recording = false; t.done = true; }

                const auto now = position + i;
                const bool replaced = armed && (! punching || (now >= pIn && now < pOut));
                if (playing && ! replaced && sl.isLocked() && t.active >= 0)
                {
                    const auto& k = t.takes[(size_t) t.active];
                    const auto s = now - k.start;
                    if (s >= k.in && s < k.out) { const float v = k.sample ((int) s); L[i] += v; R[i] += v; }
                }
            }
            t.peak = pk;
        }
    }

    /** Message thread: turn finished captures into new takes. */
    bool collect()
    {
        bool added = false;
        for (auto& t : tracks)
        {
            if (! t.done.load()) continue;
            if (t.written > 0)
            {
                auto audio = std::make_shared<juce::AudioBuffer<float>> (1, t.written);
                audio->copyFrom (0, 0, t.buffer, 0, 0, t.written);
                Take k; k.audio = audio; k.start = t.start; k.out = t.written;
                const juce::SpinLock::ScopedLockType sl (lock);
                t.takes.push_back (k); t.active = (int) t.takes.size() - 1; added = true;
            }
            t.written = 0; t.done = false;
        }
        return added;
    }
};
}
