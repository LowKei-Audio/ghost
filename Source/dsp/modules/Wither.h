#pragma once
// Wither — saturation and lo-fi: tape, tube, wavefold and bitcrush/downsample,
// with a tone tilt and optional 2x/4x oversampling for the nonlinear modes.

#include "../Module.h"
#include <juce_dsp/juce_dsp.h>

namespace ghost
{
class Wither final : public Module
{
public:
    void prepare (double sampleRate, int maxChunk) override
    {
        sr = sampleRate;
        using OS = juce::dsp::Oversampling<float>;
        os2 = std::make_unique<OS> (2, 1, OS::filterHalfBandPolyphaseIIR, true);
        os4 = std::make_unique<OS> (2, 2, OS::filterHalfBandPolyphaseIIR, true);
        os2->initProcessing ((size_t) maxChunk);
        os4->initProcessing ((size_t) maxChunk);
        reset();
    }
    void reset() override
    {
        if (os2) os2->reset();
        if (os4) os4->reset();
        tone[0].reset(); tone[1].reset();
        dc[0].reset(); dc[1].reset();
        holdL = holdR = 0; holdPhase = 1;
        mix.primed = trim.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int mode = p.getInt (WI_MODE);
        const float drive = p.get (WI_DRIVE);
        const float g = dsp::dbToGain (drive * 30.0f);
        const float toneAmt = p.get (WI_TONE);
        tone[0].setHz (3000.0f, sr); tone[1].setHz (3000.0f, sr);
        dc[0].setHz (8.0f, sr); dc[1].setHz (8.0f, sr); // asymmetric shapers create DC
        mix.setTarget (p.get (WI_MIX), n);
        trim.setTarget (dsp::dbToGain (p.get (WI_TRIM)), n);

        float dryL[64], dryR[64];
        std::copy (L, L + n, dryL);
        std::copy (R, R + n, dryR);

        if (mode == 3)
        {
            crush (L, R, n, g, p.get (WI_BITS), p.get (WI_RATE));
        }
        else
        {
            const int osChoice = p.getInt (WI_OS);
            // Normalise loudness at a -12 dBFS reference so drive changes tone, not just level.
            const float norm = mode == 2 ? 0.5f : 0.25f / std::max (0.05f, shape (mode, 0.25f * g));
            if (osChoice == 0)
            {
                for (int i = 0; i < n; ++i) { L[i] = shape (mode, L[i] * g) * norm; R[i] = shape (mode, R[i] * g) * norm; }
            }
            else
            {
                float* chans[2] = { L, R };
                juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
                auto& os = osChoice == 1 ? *os2 : *os4;
                auto up = os.processSamplesUp (block);
                for (size_t c = 0; c < 2; ++c)
                {
                    auto* d = up.getChannelPointer (c);
                    for (size_t i = 0; i < up.getNumSamples(); ++i)
                        d[i] = shape (mode, d[i] * g) * norm;
                }
                os.processSamplesDown (block);
            }
        }

        for (int i = 0; i < n; ++i)
        {
            float y[2] = { L[i], R[i] };
            for (int c = 0; c < 2; ++c)
            {
                if (mode != 3) y[c] = dc[c].hp (y[c]);
                const float lp = tone[c].lp (y[c]);
                y[c] = toneAmt < 0 ? y[c] + (lp - y[c]) * -toneAmt : y[c] + (y[c] - lp) * toneAmt;
            }
            const float t = trim.next(), m = mix.next();
            L[i] = dryL[i] + (y[0] * t - dryL[i]) * m;
            R[i] = dryR[i] + (y[1] * t - dryR[i]) * m;
        }
    }

private:
    static float shape (int mode, float x) noexcept
    {
        switch (mode)
        {
            case 0: return dsp::fastTanh (x + 0.08f * x * x);                      // tape: soft, slight asymmetry
            case 1: return x >= 0 ? dsp::fastTanh (x) : dsp::fastTanh (x * 0.6f) / 0.6f * 0.8f; // tube: asymmetric
            default: return std::sin (std::clamp (x, -12.0f, 12.0f) * dsp::kPi * 0.5f); // wavefold
        }
    }

    void crush (float* L, float* R, int n, float g, float bits, float rate) noexcept
    {
        const float steps = std::pow (2.0f, bits - 1.0f);
        const float inc = 1.0f / std::max (1.0f, rate);
        // Drive pushes the signal into the quantiser, then is undone: more grit, same level.
        const float pre = std::min (g, 4.0f);
        for (int i = 0; i < n; ++i)
        {
            holdPhase += inc;
            if (holdPhase >= 1.0f)
            {
                holdPhase -= 1.0f;
                holdL = std::round (std::clamp (L[i] * pre, -1.0f, 1.0f) * steps) / steps / pre;
                holdR = std::round (std::clamp (R[i] * pre, -1.0f, 1.0f) * steps) / steps / pre;
            }
            L[i] = holdL; R[i] = holdR;
        }
    }

    double sr = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os2, os4;
    dsp::OnePole tone[2], dc[2];
    dsp::Ramp mix, trim;
    float holdL = 0, holdR = 0, holdPhase = 1;
};
} // namespace ghost
