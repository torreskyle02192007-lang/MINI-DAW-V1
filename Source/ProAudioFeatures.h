#pragma once
#include <algorithm>
#include "Common.h"
#include <array>
#include <atomic>
#include <cmath>

namespace daw
{
// Fixed-size controller map: safe to read from MIDI/audio threads without allocation.
struct MidiLearnBinding
{
    std::atomic<bool> enabled { false };
    std::atomic<int> channel { 0 };       // 0 = omni
    std::atomic<int> cc { -1 };
    std::atomic<int> targetType { 0 };    // 0 track gain, 1 mixer insert gain
    std::atomic<int> targetIndex { 0 };
    std::atomic<float> minimum { 0.0f }, maximum { 1.0f };
};

class MidiLearnMap
{
public:
    static constexpr int capacity = 32;
    bool bind (int slot, int channel, int cc, int type, int index, float lo = 0.0f, float hi = 1.0f) noexcept
    {
        if (! juce::isPositiveAndBelow (slot, capacity) || cc < 0 || cc > 127 || channel < 0 || channel > 16 || type < 0 || type > 1) return false;
        auto& b = bindings[(size_t) slot];
        b.enabled.store (false, std::memory_order_release);
        b.channel.store (channel); b.cc.store (cc); b.targetType.store (type); b.targetIndex.store (index);
        b.minimum.store (juce::jmin (lo, hi)); b.maximum.store (juce::jmax (lo, hi));
        b.enabled.store (true, std::memory_order_release);
        return true;
    }
    template <typename TrackArray, typename InsertArray>
    void handleCC (int channel, int cc, int value, TrackArray& tracks, InsertArray& inserts) const noexcept
    {
        for (const auto& b : bindings)
        {
            if (! b.enabled.load (std::memory_order_acquire) || b.cc.load() != cc) continue;
            const int ch = b.channel.load(); if (ch != 0 && ch != channel) continue;
            const float x = (float) juce::jlimit (0, 127, value) / 127.0f;
            const float v = b.minimum.load() + x * (b.maximum.load() - b.minimum.load());
            const int index = b.targetIndex.load();
            if (b.targetType.load() == 0 && juce::isPositiveAndBelow (index, kNumTracks)) tracks[(size_t) index].gain.store (v);
            if (b.targetType.load() == 1 && juce::isPositiveAndBelow (index, kNumInserts)) inserts[(size_t) index].gain.store (v);
        }
    }
    const MidiLearnBinding& get (int i) const noexcept { return bindings[(size_t) juce::jlimit (0, capacity - 1, i)]; }
    void clear() noexcept { for (auto& b : bindings) b.enabled.store (false, std::memory_order_release); }
    juce::XmlElement toXml() const
    {
        juce::XmlElement root ("MidiLearnMap");
        for (int i=0;i<capacity;++i) { const auto& b=bindings[(size_t)i]; if(!b.enabled.load()) continue; auto* e=root.createNewChildElement("Binding"); e->setAttribute("slot",i); e->setAttribute("channel",b.channel.load()); e->setAttribute("cc",b.cc.load()); e->setAttribute("type",b.targetType.load()); e->setAttribute("index",b.targetIndex.load()); e->setAttribute("min",(double)b.minimum.load()); e->setAttribute("max",(double)b.maximum.load()); }
        return root;
    }
    void fromXml(const juce::XmlElement& root) noexcept
    {
        for(auto& b:bindings)b.enabled.store(false);
        for(auto* e:root.getChildWithTagNameIterator("Binding")) bind(e->getIntAttribute("slot"),e->getIntAttribute("channel"),e->getIntAttribute("cc"),e->getIntAttribute("type"),e->getIntAttribute("index"),(float)e->getDoubleAttribute("min",0),(float)e->getDoubleAttribute("max",1));
    }
private:
    std::array<MidiLearnBinding, capacity> bindings;
};

// Destructive clip operations are message-thread only; never call on the audio callback.
class WaveformEditor
{
public:
    static bool normalize (juce::AudioBuffer<float>& b, float target = 0.98f)
    {
        if (b.getNumSamples() == 0) return false;
        float peak = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) peak = juce::jmax (peak, std::abs (b.getSample (c, i)));
        if (peak < 1.0e-8f) return false;
        b.applyGain (juce::jlimit (0.01f, 4.0f, target) / peak); return true;
    }
    static void reverse (juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c) { auto* w = b.getWritePointer (c); std::reverse (w, w + b.getNumSamples()); }
    }
    static void fade (juce::AudioBuffer<float>& b, int fadeIn, int fadeOut)
    {
        const int n = b.getNumSamples(); fadeIn = juce::jlimit (0, n, fadeIn); fadeOut = juce::jlimit (0, n, fadeOut);
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            auto* p = b.getWritePointer (c);
            for (int i = 0; i < fadeIn; ++i) p[i] *= (float) i / (float) juce::jmax (1, fadeIn);
            for (int i = 0; i < fadeOut; ++i) p[n - fadeOut + i] *= 1.0f - (float) i / (float) juce::jmax (1, fadeOut);
        }
    }
    // Varispeed time scaling. This changes pitch; pitch-preserving WSOLA is a later DSP module.
    static bool varispeedStretch (const juce::AudioBuffer<float>& source, juce::AudioBuffer<float>& dest, double ratio)
    {
        if (source.getNumSamples() < 2 || ratio <= 0.05 || ratio > 20.0) return false;
        const int outN = juce::jmax (1, (int) std::llround ((double) source.getNumSamples() / ratio));
        dest.setSize (source.getNumChannels(), outN, false, false, true);
        for (int c = 0; c < source.getNumChannels(); ++c)
        {
            const float* in = source.getReadPointer (c); float* out = dest.getWritePointer (c);
            for (int i = 0; i < outN; ++i)
            {
                const double pos = (double) i * ratio; const int a = juce::jlimit (0, source.getNumSamples() - 1, (int) pos);
                const int z = juce::jmin (source.getNumSamples() - 1, a + 1); const float f = (float) (pos - a);
                out[i] = in[a] + (in[z] - in[a]) * f;
            }
        }
        return true;
    }
};

// 4x inter-sample peak estimate with immediate attack and smoothed release.
// This is a lightweight true-peak guard, not a standards-certified oversampled limiter.
class TruePeakGuard
{
public:
    void prepare (double sr) noexcept { release = std::exp (-1.0f / (0.080f * (float) sr)); gain = 1.0f; }
    void process (float* l, float* r, int n, float ceilingDb = -1.0f) noexcept
    {
        const float ceiling = juce::Decibels::decibelsToGain (ceilingDb);
        float prevL = n > 0 ? l[0] : 0.0f, prevR = n > 0 ? r[0] : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float a = l[i], b = r[i]; float peak = juce::jmax (std::abs (a), std::abs (b));
            for (int k = 1; k <= 3; ++k)
            {
                const float t = (float) k * 0.25f;
                peak = juce::jmax (peak, std::abs (prevL + (a - prevL) * t), std::abs (prevR + (b - prevR) * t));
            }
            const float wanted = peak > ceiling ? ceiling / peak : 1.0f;
            if (wanted < gain) gain = wanted; else gain = release * gain + (1.0f - release) * wanted;
            l[i] = a * gain; r[i] = b * gain; prevL = a; prevR = b;
        }
    }
private:
    float gain = 1.0f, release = 0.999f;
};

// Preallocated multichannel input capture. Capture runs in the device callback; file writing is message-thread only.
class MultiTrackTakeRecorder
{
public:
    static constexpr int maxInputs = 8;
    void prepare (double sr, int seconds = 180)
    {
        sampleRate = sr; capacity = (int) (sr * seconds);
        for (auto& b : data) { b.setSize (1, capacity); b.clear(); }
        length.store (0); armed.store (false); recording.store (false);
    }
    void arm (bool b) noexcept { armed.store (b); }
    void capture (const float* const* inputs, int channels, int samples) noexcept
    {
        if (armed.exchange (false)) { writePos = 0; recording.store (true); }
        if (! recording.load()) return;
        const int count = juce::jmin (maxInputs, channels);
        const int n = juce::jmin (samples, capacity - writePos);
        for (int c = 0; c < count; ++c)
        {
            auto* dst = data[(size_t) c].getWritePointer (0) + writePos;
            if (inputs != nullptr && inputs[c] != nullptr) juce::FloatVectorOperations::copy (dst, inputs[c], n);
            else juce::FloatVectorOperations::clear (dst, n);
        }
        writePos += n; length.store (writePos);
        if (writePos >= capacity) recording.store (false);
    }
    void stop() noexcept { recording.store (false); armed.store (false); }
    bool save (const juce::File& file) const
    {
        const int n = length.load(); if (n <= 0 || recording.load()) return false;
        juce::AudioBuffer<float> out (maxInputs, n);
        for (int c = 0; c < maxInputs; ++c) out.copyFrom (c, 0, data[(size_t) c], 0, 0, n);
        juce::WavAudioFormat wav; file.deleteFile();
        std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
        if (! stream || ! stream->openedOk()) return false;
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), sampleRate, maxInputs, 24, {}, 0));
        if (! writer) return false; stream.release(); return writer->writeFromAudioSampleBuffer (out, 0, n);
    }
    std::atomic<bool> armed { false }, recording { false };
    std::atomic<int> length { 0 };
private:
    double sampleRate = 44100.0; int capacity = 0, writePos = 0;
    std::array<juce::AudioBuffer<float>, maxInputs> data;
};
} // namespace daw
