#pragma once
#include "Common.h"

// Tiny synthesized voices. All state is plain members: no heap, no locks, no virtuals
// in the hot path. prepare() is called from prepareToPlay (never from the audio thread).
namespace daw
{
inline float decayCoeff (double tauSeconds, double sr) noexcept
{
    return (float) std::exp (-1.0 / (tauSeconds * sr));
}

struct KickVoice
{
    void prepare (double sr) { sampleRate = sr; ampCoeff = decayCoeff (0.14, sr); pitchCoeff = decayCoeff (0.035, sr); amp = 0.f; }
    void trigger() noexcept  { amp = 1.f; freq = 170.f; phase = 0.f; }

    float next() noexcept
    {
        if (amp < 1.0e-4f) return 0.f;
        freq  = 48.f + (freq - 48.f) * pitchCoeff;            // pitch sweep 170 -> 48 Hz
        phase += (float) (freq / sampleRate);
        if (phase >= 1.f) phase -= 1.f;
        const float s = std::sin (juce::MathConstants<float>::twoPi * phase) * amp;
        amp *= ampCoeff;
        return s;
    }

    double sampleRate = 44100.0;
    float amp = 0.f, freq = 48.f, phase = 0.f, ampCoeff = 0.999f, pitchCoeff = 0.999f;
};

struct SnareVoice
{
    void prepare (double sr) { sampleRate = sr; noiseCoeff = decayCoeff (0.09, sr); toneCoeff = decayCoeff (0.05, sr); noiseAmp = toneAmp = 0.f; }
    void trigger() noexcept  { noiseAmp = 1.f; toneAmp = 1.f; phase = 0.f; }

    float next() noexcept
    {
        if (noiseAmp < 1.0e-4f && toneAmp < 1.0e-4f) return 0.f;
        const float n = rng.nextFloat() * 2.f - 1.f;
        phase += (float) (190.0 / sampleRate);
        if (phase >= 1.f) phase -= 1.f;
        const float tone = std::sin (juce::MathConstants<float>::twoPi * phase);
        const float s = n * noiseAmp * 0.7f + tone * toneAmp * 0.5f;
        noiseAmp *= noiseCoeff;
        toneAmp  *= toneCoeff;
        return s;
    }

    juce::Random rng;   // seeded at construction (message thread); nextFloat() is RT-safe
    double sampleRate = 44100.0;
    float noiseAmp = 0.f, toneAmp = 0.f, phase = 0.f, noiseCoeff = 0.999f, toneCoeff = 0.999f;
};

struct HatVoice
{
    void prepare (double sr) { coeff = decayCoeff (0.035, sr); amp = 0.f; prev = 0.f; }
    void trigger() noexcept  { amp = 1.f; }

    float next() noexcept
    {
        if (amp < 1.0e-4f) return 0.f;
        const float n  = rng.nextFloat() * 2.f - 1.f;
        const float hp = n - prev;                              // crude high-pass
        prev = n;
        const float s = hp * amp * 0.45f;
        amp *= coeff;
        return s;
    }

    juce::Random rng;
    float amp = 0.f, prev = 0.f, coeff = 0.999f;
};

struct BassVoice
{
    void prepare (double sr)
    {
        sampleRate = sr;
        sustainCoeff = decayCoeff (0.9, sr);     // slow droop while the note is held
        releaseCoeff = decayCoeff (0.03, sr);    // quick release once the gate ends
        amp = 0.f; lp = 0.f; gate = 0;
    }

    /** lengthSamples = how long the note is held (piano roll note length). */
    void trigger (float hz, int lengthSamples, float velocity = 1.0f) noexcept
    {
        freq = hz; amp = juce::jlimit (0.0f, 1.0f, velocity); gate = juce::jmax (1, lengthSamples);
        phase = 0.0f; lp = 0.0f;
    }

    float next() noexcept
    {
        if (amp < 1.0e-4f) return 0.f;
        phase += (float) (freq / sampleRate);
        if (phase >= 1.f) phase -= 1.f;
        const float saw = 2.f * phase - 1.f;                    // naive saw (PolyBLEP later)
        const float a   = 0.04f + 0.35f * amp;                  // filter envelope follows amp
        lp += a * (saw - lp);
        const float s = lp * amp * 0.6f;
        if (gate > 0) { --gate; amp *= sustainCoeff; }
        else          { amp *= releaseCoeff; }
        return s;
    }

    double sampleRate = 44100.0;
    int   gate = 0;
    float amp = 0.f, freq = 55.f, phase = 0.f, lp = 0.f, sustainCoeff = 0.9999f, releaseCoeff = 0.99f;
};

/** Polyphonic subtractive synth voice with selectable oscillator, ADSR and resonant-style one-pole tone control.
    This is a lightweight built-in instrument; VST3 instruments can be layered alongside it. */
struct PolySynthVoice
{
    void prepare (double sr) noexcept { sampleRate = sr; active = false; phase = 0.0f; lowpass = 0.0f; envelope = 0.0f; }

    void trigger (float hz, int lengthSamples, float velocity, int wave, float attackSeconds,
                  float decaySeconds, float sustainLevel, float releaseSeconds, float cutoffHz) noexcept
    {
        frequency = juce::jlimit (8.0f, (float) (sampleRate * 0.45), hz);
        gateSamples = juce::jmax (1, lengthSamples);
        ageSamples = 0;
        attackSamples = juce::jmax (1, (int) (juce::jlimit (0.001f, 5.0f, attackSeconds) * sampleRate));
        decaySamples = juce::jmax (1, (int) (juce::jlimit (0.001f, 5.0f, decaySeconds) * sampleRate));
        sustain = juce::jlimit (0.0f, 1.0f, sustainLevel);
        releaseCoeff = std::exp (-1.0f / (juce::jlimit (0.005f, 10.0f, releaseSeconds) * (float) sampleRate));
        amplitude = juce::jlimit (0.0f, 1.0f, velocity);
        waveform = juce::jlimit (0, 3, wave);
        const float cutoff = juce::jlimit (30.0f, (float) (sampleRate * 0.45), cutoffHz);
        filterCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sampleRate);
        phase = 0.0f;
        lowpass = 0.0f;
        envelope = 0.0f;
        active = true;
    }

    float next() noexcept
    {
        if (! active) return 0.0f;
        phase += frequency / (float) sampleRate;
        if (phase >= 1.0f) phase -= std::floor (phase);

        float oscillator = 0.0f;
        switch (waveform)
        {
            case 0: oscillator = std::sin (juce::MathConstants<float>::twoPi * phase); break;
            case 1: oscillator = 2.0f * phase - 1.0f; break;
            case 2: oscillator = phase < 0.5f ? 1.0f : -1.0f; break;
            default: oscillator = 1.0f - 4.0f * std::abs (phase - 0.5f); break;
        }

        if (gateSamples > 0)
        {
            if (ageSamples < attackSamples)
                envelope = (float) ageSamples / (float) attackSamples;
            else if (ageSamples < attackSamples + decaySamples)
            {
                const float t = (float) (ageSamples - attackSamples) / (float) decaySamples;
                envelope = 1.0f + (sustain - 1.0f) * t;
            }
            else envelope = sustain;
            --gateSamples;
            ++ageSamples;
        }
        else
        {
            envelope *= releaseCoeff;
            if (envelope < 1.0e-4f) { active = false; return 0.0f; }
        }

        lowpass += filterCoeff * (oscillator - lowpass);
        return lowpass * envelope * amplitude * 0.55f;
    }

    double sampleRate = 44100.0;
    int gateSamples = 0, ageSamples = 0, attackSamples = 1, decaySamples = 1, waveform = 1;
    float frequency = 55.0f, phase = 0.0f, envelope = 0.0f, sustain = 0.7f;
    float amplitude = 0.0f, releaseCoeff = 0.99f, filterCoeff = 0.9f, lowpass = 0.0f;
    bool active = false;
};

} // namespace daw
