#pragma once
#include "Common.h"
#include "SequencerModel.h"

namespace daw
{
/** One insert effect slot. Every unit owns the state for every effect type (filter + delay line),
    pre-allocated in prepare(), so switching the type from the UI never allocates on the audio thread. */
class EffectUnit
{
public:
    void prepare (double sr, int maxBlock)
    {
        sampleRate = sr;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
        filter.prepare (spec);
        for (auto* x : { &split1, &split2, &align }) x->prepare (spec);
        split1.setCutoffFrequency (200.0f); split2.setCutoffFrequency (2500.0f); align.setCutoffFrequency (2500.0f);
        align.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        reverb.prepare (spec);
        delay.setMaximumDelayInSamples ((int) sr);          // up to 1 s
        delay.prepare (spec);
        dry.setSize (2, maxBlock);
        lastType = -1;
    }

    void process (float* L, float* R, int n, int type, float p1, float p2, float mix,
                  float p3 = 0.0f, const float* keyL = nullptr, const float* keyR = nullptr) noexcept
    {
        if (type != lastType)
        {
            split1.reset(); split2.reset(); align.reset(); bandEnv = {};
            filter.reset(); delay.reset(); reverb.reset();
            eqZ1[0] = eqZ1[1] = eqZ2[0] = eqZ2[1] = 0.0f;
            compressorEnvelope = 0.0f;
            crusherHeldL = crusherHeldR = 0.0f;
            crusherCounter = 0;
            gateEnvelopeL = gateEnvelopeR = 0.0f; lfoPhase = 0.0;
            lastEqFrequency = lastEqGain = -9999.0f;
            lastType = type;
        }
        if (type == kFxNone) return;
        mix = juce::jlimit (0.0f, 1.0f, mix);

        if (type == kFxLowPass || type == kFxHighPass)
        {
            float* d0 = dry.getWritePointer (0);
            float* d1 = dry.getWritePointer (1);
            juce::FloatVectorOperations::copy (d0, L, n);
            juce::FloatVectorOperations::copy (d1, R, n);

            filter.setType (type == kFxLowPass ? juce::dsp::StateVariableTPTFilterType::lowpass
                                               : juce::dsp::StateVariableTPTFilterType::highpass);
            filter.setCutoffFrequency (juce::jlimit (20.0f, (float) (sampleRate * 0.45), p1));
            filter.setResonance (juce::jlimit (0.1f, 10.0f, p2));

            float* ch[2] = { L, R };
            juce::dsp::AudioBlock<float> block (ch, 2, (size_t) n);
            juce::dsp::ProcessContextReplacing<float> ctx (block);
            filter.process (ctx);

            for (int i = 0; i < n; ++i)
            {
                L[i] = d0[i] + (L[i] - d0[i]) * mix;
                R[i] = d1[i] + (R[i] - d1[i]) * mix;
            }
        }
        else if (type == kFxDelay)
        {
            const float dSamples = juce::jlimit (1.0f, (float) delay.getMaximumDelayInSamples(), p1 * 0.001f * (float) sampleRate);
            const float fb = juce::jlimit (0.0f, 0.9f, p2);
            float* ch[2] = { L, R };
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float in      = ch[c][i];
                    const float delayed = delay.popSample (c, dSamples, true);
                    delay.pushSample (c, in + delayed * fb);
                    ch[c][i] = in + delayed * mix;
                }
        }
        else if (type == kFxPeakingEQ)
        {
            const float q = p3 > 0.0f ? p3 : 0.707f;
            if (q != eqQ || std::abs (p1 - lastEqFrequency) > 0.01f || std::abs (p2 - lastEqGain) > 0.001f)
                { eqQ = q; updateEq (p1, p2); }
            float* d0 = dry.getWritePointer (0);
            float* d1 = dry.getWritePointer (1);
            juce::FloatVectorOperations::copy (d0, L, n);
            juce::FloatVectorOperations::copy (d1, R, n);
            for (int i = 0; i < n; ++i)
            {
                const float yl = eqB0 * L[i] + eqZ1[0];
                eqZ1[0] = eqB1 * L[i] - eqA1 * yl + eqZ2[0];
                eqZ2[0] = eqB2 * L[i] - eqA2 * yl;
                const float yr = eqB0 * R[i] + eqZ1[1];
                eqZ1[1] = eqB1 * R[i] - eqA1 * yr + eqZ2[1];
                eqZ2[1] = eqB2 * R[i] - eqA2 * yr;
                L[i] = d0[i] + (yl - d0[i]) * mix;
                R[i] = d1[i] + (yr - d1[i]) * mix;
            }
        }
        else if (type == kFxDrive)
        {
            const float drive = juce::jlimit (1.0f, 30.0f, p1);
            const float level = juce::jlimit (0.0f, 2.0f, p2);
            for (int i = 0; i < n; ++i)
            {
                const float wl = std::tanh (L[i] * drive) * level;
                const float wr = std::tanh (R[i] * drive) * level;
                L[i] += (wl - L[i]) * mix;
                R[i] += (wr - R[i]) * mix;
            }
        }
        else if (type == kFxCompressor)
        {
            const float threshold = juce::Decibels::decibelsToGain (juce::jlimit (-48.0f, 0.0f, p1));
            const float ratio = juce::jlimit (1.0f, 20.0f, p2);
            const float attack = std::exp (-1.0f / (0.010f * (float) sampleRate));
            const float release = std::exp (-1.0f / (0.120f * (float) sampleRate));
            for (int i = 0; i < n; ++i)
            {
                const float detector = juce::jmax (std::abs ((keyL ? keyL : L)[i]), std::abs ((keyR ? keyR : R)[i]));
                const float coeff = detector > compressorEnvelope ? attack : release;
                compressorEnvelope = coeff * compressorEnvelope + (1.0f - coeff) * detector;
                float gain = 1.0f;
                if (compressorEnvelope > threshold && compressorEnvelope > 1.0e-6f)
                {
                    const float levelDb = juce::Decibels::gainToDecibels (compressorEnvelope);
                    const float thresholdDb = juce::Decibels::gainToDecibels (threshold);
                    const float compressedDb = thresholdDb + (levelDb - thresholdDb) / ratio;
                    gain = juce::Decibels::decibelsToGain (compressedDb - levelDb);
                }
                L[i] *= 1.0f + (gain - 1.0f) * mix;
                R[i] *= 1.0f + (gain - 1.0f) * mix;
            }
        }
        else if (type == kFxMultiband)
        {
            // three bands split at 200 Hz and 2.5 kHz. p1 = threshold dB, p2 = ratio, p3 = makeup dB
            const float attack = std::exp (-1.0f / (0.010f * (float) sampleRate));
            const float release = std::exp (-1.0f / (0.150f * (float) sampleRate));
            const float slope = 1.0f / juce::jlimit (1.0f, 20.0f, p2) - 1.0f;
            const float makeup = juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 18.0f, p3));
            for (int i = 0; i < n; ++i)
            {
                float band[3][2];
                float* io[2] = { L, R };
                for (int c = 0; c < 2; ++c)
                {
                    float low = 0.0f, rest = 0.0f;
                    split1.processSample (c, io[c][i], low, rest);
                    split2.processSample (c, rest, band[1][c], band[2][c]);
                    band[0][c] = align.processSample (c, low);
                }
                float sum[2] = { 0.0f, 0.0f };
                for (int b = 0; b < 3; ++b)
                {
                    const float d = juce::jmax (std::abs (band[b][0]), std::abs (band[b][1]));
                    auto& env = bandEnv[(size_t) b];
                    env = d + (d > env ? attack : release) * (env - d);
                    const float over = juce::Decibels::gainToDecibels (env) - p1;
                    const float g = makeup * (over > 0.0f ? juce::Decibels::decibelsToGain (over * slope) : 1.0f);
                    sum[0] += band[b][0] * g; sum[1] += band[b][1] * g;
                }
                for (int c = 0; c < 2; ++c) io[c][i] += (sum[c] - io[c][i]) * mix;
            }
        }
        else if (type == kFxStereoWidth)
        {
            const float width = juce::jlimit (0.0f, 2.0f, p1);
            for (int i = 0; i < n; ++i)
            {
                const float mid = 0.5f * (L[i] + R[i]);
                const float side = 0.5f * (L[i] - R[i]) * width;
                const float wetL = mid + side, wetR = mid - side;
                L[i] += (wetL - L[i]) * mix;
                R[i] += (wetR - R[i]) * mix;
            }
        }
        else if (type == kFxBitCrusher)
        {
            const int bits = juce::jlimit (4, 16, (int) std::lround (p1));
            const int holdEvery = juce::jlimit (1, 32, (int) std::lround (p2));
            const float levels = (float) (1 << (bits - 1));
            for (int i = 0; i < n; ++i)
            {
                if (crusherCounter <= 0)
                {
                    crusherHeldL = std::round (juce::jlimit (-1.0f, 1.0f, L[i]) * levels) / levels;
                    crusherHeldR = std::round (juce::jlimit (-1.0f, 1.0f, R[i]) * levels) / levels;
                    crusherCounter = holdEvery;
                }
                --crusherCounter;
                L[i] += (crusherHeldL - L[i]) * mix;
                R[i] += (crusherHeldR - R[i]) * mix;
            }
        }
        else if (type == kFxNoiseGate)
        {
            const float threshold = juce::Decibels::decibelsToGain (juce::jlimit (-80.0f, -6.0f, p1));
            const float attack = std::exp (-1.0f / (0.002f * (float) sampleRate));
            const float release = std::exp (-1.0f / (juce::jlimit (10.0f, 1000.0f, p2) * 0.001f * (float) sampleRate));
            float* dryL = dry.getWritePointer (0); float* dryR = dry.getWritePointer (1);
            juce::FloatVectorOperations::copy (dryL, L, n); juce::FloatVectorOperations::copy (dryR, R, n);
            for (int i = 0; i < n; ++i)
            {
                const float al = std::abs ((keyL ? keyL : L)[i]), ar = std::abs ((keyR ? keyR : R)[i]);
                gateEnvelopeL = (al > gateEnvelopeL ? attack : release) * gateEnvelopeL + (1.0f - (al > gateEnvelopeL ? attack : release)) * al;
                gateEnvelopeR = (ar > gateEnvelopeR ? attack : release) * gateEnvelopeR + (1.0f - (ar > gateEnvelopeR ? attack : release)) * ar;
                // A smooth knee avoids clicks as the signal crosses the threshold.
                const float gl = juce::jlimit (0.0f, 1.0f, (gateEnvelopeL - threshold * 0.35f) / juce::jmax (1.0e-5f, threshold * 0.65f));
                const float gr = juce::jlimit (0.0f, 1.0f, (gateEnvelopeR - threshold * 0.35f) / juce::jmax (1.0e-5f, threshold * 0.65f));
                L[i] = dryL[i] + (dryL[i] * gl - dryL[i]) * mix;
                R[i] = dryR[i] + (dryR[i] * gr - dryR[i]) * mix;
            }
        }
        else if (type == kFxChorus || type == kFxFlanger)
        {
            const float rate = juce::jlimit (0.03f, 5.0f, p1);
            const float depthMs = type == kFxChorus ? juce::jlimit (1.0f, 15.0f, p2) : juce::jlimit (0.1f, 3.0f, p2 * 3.0f);
            const float baseMs = type == kFxChorus ? 22.0f : 4.5f;
            const float feedback = type == kFxChorus ? 0.12f : juce::jlimit (0.0f, 0.85f, p2);
            const float depthSamples = depthMs * 0.001f * (float) sampleRate;
            const float baseSamples = baseMs * 0.001f * (float) sampleRate;
            for (int i = 0; i < n; ++i)
            {
                const float lfoL = std::sin ((float) (juce::MathConstants<double>::twoPi * lfoPhase));
                const float lfoR = std::sin ((float) (juce::MathConstants<double>::twoPi * lfoPhase + 0.7));
                const float inL = L[i], inR = R[i];
                const float dL = delay.popSample (0, juce::jmax (1.0f, baseSamples + depthSamples * (0.5f + 0.5f * lfoL)), true);
                const float dR = delay.popSample (1, juce::jmax (1.0f, baseSamples + depthSamples * (0.5f + 0.5f * lfoR)), true);
                delay.pushSample (0, inL + dL * feedback); delay.pushSample (1, inR + dR * feedback);
                L[i] = inL + (dL - inL) * mix; R[i] = inR + (dR - inR) * mix;
                lfoPhase += (double) rate / sampleRate; if (lfoPhase >= 1.0) lfoPhase -= 1.0;
            }
        }
        else if (type == kFxReverb)
        {
            // p1 controls room size and p2 controls damping. The JUCE reverb is
            // pre-prepared, so this branch performs no allocation on the audio thread.
            const float room = juce::jlimit (0.05f, 0.95f, p1);
            const float damping = juce::jlimit (0.0f, 0.95f, p2);
            juce::dsp::Reverb::Parameters params;
            params.roomSize = room;
            params.damping = damping;
            params.wetLevel = 1.0f;
            params.dryLevel = 0.0f;
            params.width = 1.0f;
            params.freezeMode = 0.0f;
            reverb.setParameters (params);

            float* dryL = dry.getWritePointer (0);
            float* dryR = dry.getWritePointer (1);
            juce::FloatVectorOperations::copy (dryL, L, n);
            juce::FloatVectorOperations::copy (dryR, R, n);
            float* channels[2] = { L, R };
            juce::dsp::AudioBlock<float> block (channels, 2, (size_t) n);
            juce::dsp::ProcessContextReplacing<float> context (block);
            reverb.process (context);
            for (int i = 0; i < n; ++i)
            {
                L[i] = dryL[i] + (L[i] - dryL[i]) * mix;
                R[i] = dryR[i] + (R[i] - dryR[i]) * mix;
            }
        }
    }

private:
    void updateEq (float frequency, float gainDb) noexcept
    {
        const double f = juce::jlimit (20.0, sampleRate * 0.45, (double) frequency);
        const double A = std::pow (10.0, juce::jlimit (-18.0f, 18.0f, gainDb) / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sampleRate;
        const double sn = std::sin (w), cs = std::cos (w);
        const double q = juce::jlimit (0.1f, 18.0f, eqQ);
        const double alpha = sn / (2.0 * q);
        const double a0 = 1.0 + alpha / A;
        eqB0 = (float) ((1.0 + alpha * A) / a0);
        eqB1 = (float) ((-2.0 * cs) / a0);
        eqB2 = (float) ((1.0 - alpha * A) / a0);
        eqA1 = (float) ((-2.0 * cs) / a0);
        eqA2 = (float) ((1.0 - alpha / A) / a0);
        lastEqFrequency = frequency;
        lastEqGain = gainDb;
    }

    double sampleRate = 44100.0;
    juce::dsp::LinkwitzRileyFilter<float> split1, split2, align;
    std::array<float, 3> bandEnv {};
    float eqQ = 0.707f;
    int lastType = -1;
    juce::dsp::StateVariableTPTFilter<float> filter;
    juce::dsp::Reverb reverb;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delay;
    juce::AudioBuffer<float> dry;
    float eqB0 = 1.0f, eqB1 = 0.0f, eqB2 = 0.0f, eqA1 = 0.0f, eqA2 = 0.0f;
    float eqZ1[2] { 0.0f, 0.0f }, eqZ2[2] { 0.0f, 0.0f };
    float lastEqFrequency = -9999.0f, lastEqGain = -9999.0f;
    float compressorEnvelope = 0.0f;
    float crusherHeldL = 0.0f, crusherHeldR = 0.0f;
    float gateEnvelopeL = 0.0f, gateEnvelopeR = 0.0f;
    double lfoPhase = 0.0;
    int crusherCounter = 0;
};
} // namespace daw
