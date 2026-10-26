#pragma once
// The Haunt modulation sources: four Wanderers, the EVP follower, the spectral
// trigger, the silence (presence) detector and the transient detector.
// All are computed from the dry input, chunk by chunk, before the modules run.

#include "ParamBank.h"
#include "../dsp/DspUtils.h"
#include "../dsp/Rng.h"

namespace ghost
{
class ModSystem
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        trFast.set (0.0003f, 0.015f, sr);
        trSlow.set (0.02f, 0.12f, sr);
        presence.set (0.002f, 0.06f, sr);
        specEnv.set (0.005f, 0.12f, sr);
        reset();
    }

    void reset()
    {
        evp.reset(); presence.reset(); specEnv.reset(); trFast.reset(); trSlow.reset();
        specHp.reset(); specLp.reset();
        holdLeft = 0; silenceSm = 1.0f; trHold = 0; pulse = 0; refractory = 0;
        for (auto& p : wanderPhase) p = -1.0;
    }

    /** Analyses one chunk of dry input. Fills `sources` (MS_Count values) and the
        per-sample transient amount used by the Feed split. */
    void analyse (const float* L, const float* R, int n, const ParamBank& p, int64_t samplePos,
                  bool discontinuity, uint32_t seed, float* sources, float* transientOut) noexcept
    {
        evp.set (p.get (HA_EVP_ATTACK) * 0.001f, p.get (HA_EVP_RELEASE) * 0.001f, sr);
        specHp.set (p.get (HA_SPEC_LOW), 0.707f, sr);
        specLp.set (std::max (p.get (HA_SPEC_HIGH), p.get (HA_SPEC_LOW) * 1.05f), 0.707f, sr);
        const float threshold = dsp::dbToGain (p.get (HA_PRES_THRESH));
        const int holdSamples = (int) (p.get (HA_PRES_RELEASE) * 0.001f * (float) sr);
        const float upCoef = dsp::timeCoef (0.15f, sr), downCoef = dsp::timeCoef (0.015f, sr);
        const float trDecay = dsp::timeCoef (0.025f, sr), pulseDecay = dsp::timeCoef (0.15f, sr);

        float evpEnv = 0, spec = 0;
        for (int i = 0; i < n; ++i)
        {
            const float mono = (L[i] + R[i]) * 0.5f;
            const float peak = std::max (std::abs (L[i]), std::abs (R[i]));
            evpEnv = evp.tick (mono);
            spec = specEnv.tick (specLp.lp (specHp.hp (mono)));

            // Silence: the room is "empty" once the input stays under the threshold for the hold time.
            const float pres = presence.tick (peak);
            float target;
            if (pres > threshold) { holdLeft = holdSamples; target = 0.0f; }
            else if (holdLeft > 0) { --holdLeft; target = 0.0f; }
            else target = 1.0f;
            silenceSm = target + (silenceSm - target) * (target > silenceSm ? upCoef : downCoef);

            // Transients: fast envelope jumping above the slow one.
            const float f = trFast.tick (peak), s = trSlow.tick (peak);
            const float ratio = f / (s + 1.0e-6f);
            const float tr = dsp::clamp01 ((ratio - 1.15f) / 1.5f) * (f > 0.003f ? 1.0f : 0.0f);
            trHold = std::max (tr, trHold * trDecay);
            transientOut[i] = trHold;
            if (refractory > 0) --refractory;
            if (refractory == 0 && ratio > 2.0f && f > 0.006f) { pulse = 1.0f; refractory = (int) (0.05 * sr); ++hits; }
            pulse *= pulseDecay;
        }

        sources[MS_None] = 0;
        sources[MS_EVP] = dsp::levelTo01 (evpEnv);
        sources[MS_EVPInv] = 1.0f - sources[MS_EVP];
        sources[MS_Spectral] = dsp::levelTo01 (spec * 2.0f);
        sources[MS_Silence] = silenceSm;
        sources[MS_Transient] = pulse;

        // Wanderers: smooth value noise. The phase integrates the speed so speed
        // changes never jump, and is re-anchored to the timeline after a seek so
        // a render from any point matches playback from that point.
        const double t = (double) samplePos / sr, dt = (double) n / sr;
        for (int w = 0; w < kNumWanderers; ++w)
        {
            const double rate = p.get (wandererPid (w, 0));
            if (discontinuity || wanderPhase[(size_t) w] < 0) wanderPhase[(size_t) w] = t * rate;
            else wanderPhase[(size_t) w] += rate * dt;
            const double ph = wanderPhase[(size_t) w];
            const float nerve = p.get (wandererPid (w, 3));
            const uint32_t ws = rng::hash (seed, 0xC0FFEEu + (uint32_t) w);
            float v = rng::valueNoise (ws, ph) * (1.0f - nerve * 0.5f) + rng::valueNoise (ws ^ 0x55AA55u, ph * 5.3) * nerve * 0.5f;
            v = dsp::clamp01 (v);
            const float lo = p.get (wandererPid (w, 1)), hi = p.get (wandererPid (w, 2));
            sources[MS_W1 + w] = lo + (hi - lo) * v;
        }
    }

    float silence() const noexcept { return silenceSm; }
    uint32_t hitCount() const noexcept { return hits; }

private:
    double sr = 44100.0;
    dsp::Envelope evp, presence, specEnv, trFast, trSlow;
    dsp::Svf specHp, specLp;
    int holdLeft = 0, refractory = 0;
    float silenceSm = 1.0f, trHold = 0, pulse = 0;
    uint32_t hits = 0;
    std::array<double, kNumWanderers> wanderPhase {};
};
} // namespace ghost
