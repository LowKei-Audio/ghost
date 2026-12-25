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
                  bool discontinuity, uint32_t seed, float* sources, float* transientOut, double beat = 0.0) noexcept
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
        // 1.8: Sync locks a Wanderer to the beat: one new place per division, the phase a
        // pure function of the beat (so it lines up with the music and any render). A jump
        // in the beat (a loop, a seek) glides to the new value over about 30 ms.
        static constexpr double kSyncBeats[] = { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
        for (int w = 0; w < kNumWanderers; ++w)
        {
            const int sync = std::clamp (p.getInt (wandererSyncPid (w)), 0, 8);
            const double rate = p.get (wandererPid (w, 0));
            double& phase = wanderPhase[(size_t) w];
            if (sync > 0)
            {
                const double next = std::max (0.0, beat) / kSyncBeats[sync];
                const double expected = phase + (double) n * (lastBpm / 60.0 / sr) / kSyncBeats[sync];
                if (phase >= 0 && (discontinuity || std::abs (next - expected) > 0.02)) wanderGlide[(size_t) w] = 1.0f;   // a restart glides too
                phase = next;
            }
            else if (discontinuity || phase < 0 || wasSynced[(size_t) w]) phase = t * rate;
            else phase += rate * dt;
            wasSynced[(size_t) w] = sync > 0;
            const double ph = phase;
            const float nerve = p.get (wandererPid (w, 3));
            const uint32_t ws = rng::hash (seed, 0xC0FFEEu + (uint32_t) w);
            float v = rng::valueNoise (ws, ph) * (1.0f - nerve * 0.5f) + rng::valueNoise (ws ^ 0x55AA55u, ph * 5.3) * nerve * 0.5f;
            v = dsp::clamp01 (v);
            const float lo = p.get (wandererPid (w, 1)), hi = p.get (wandererPid (w, 2));
            float out = lo + (hi - lo) * v;
            if (wanderGlide[(size_t) w] > 0.0f)
            {
                // Ease from the last value to the new place (an exponential over ~30 ms).
                const float k = std::exp (-(float) n / (0.01f * (float) sr));
                wanderGlide[(size_t) w] *= k;
                if (wanderGlide[(size_t) w] < 1.0e-3f) wanderGlide[(size_t) w] = 0.0f;
                out = out + (lastWander[(size_t) w] - out) * wanderGlide[(size_t) w];
            }
            lastWander[(size_t) w] = out;
            sources[MS_W1 + w] = out;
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
    std::array<float, kNumWanderers> wanderGlide {}, lastWander {};   // 1.8
    std::array<bool, kNumWanderers> wasSynced {};
    double lastBpm = 120.0;
public:
    /** 1.8: the tempo the beat moves at (for telling a jump from normal progress). */
    void setTempo (double bpm) noexcept { lastBpm = bpm; }
};
} // namespace ghost
