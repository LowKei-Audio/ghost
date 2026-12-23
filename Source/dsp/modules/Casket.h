#pragma once
// Casket (1.4) — compressor. Glue a bus, punch a drum, or duck to the Key input.
//
//   Detect  Self: the module's own input (stereo linked, peak).
//           Key:  the Key (sidechain) input, so a kick routed to Ghost's Key ducks
//                 the sound (FL Studio: route the kick's mixer track to Ghost's
//                 insert as a sidechain). With no Key routed it falls back to Self
//                 and the GUI says so.
//   Threshold, Ratio, Knee  a soft-knee gain computer (dB in, dB of reduction out);
//   Attack, Release         the gain reduction's ballistics (branching, in dB);
//   Makeup                  manual gain on top of Auto Makeup;
//   Auto Makeup             gives back what the compression takes, measured on the
//                           programme itself: the energy in and the energy compressed,
//                           followed alike over ~2 s, so their ratio is the level the
//                           compression costs (0 to +18 dB). Deterministic: a bounce
//                           from the start matches playback;
//   Mix                     parallel ("New York") compression at less than 100%.
// No look-ahead and no latency.

#include "../Module.h"

namespace ghost
{
class Casket final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        kEnergyCoef = 1.0 - std::exp (-1.0 / (2.0 * sr));   // 2 s
        lastAttack = lastRelease = -1.0f;
        reset();
    }
    void reset() override
    {
        grDb = 0.0f; shownGr = 0.0f; eIn = eOut = 0.0; lastAuto = 0.0f;
        mix.primed = makeup.primed = false;
    }
    /** A new sound starts with no gain reduction and a fresh level match (the old sound's are not its own). */
    void soundChanged() noexcept override { grDb = 0.0f; eIn = eOut = 0.0; lastAuto = 0.0f; }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const float attack = p.get (CK_ATTACK) * 0.001f, release = p.get (CK_RELEASE) * 0.001f;
        if (std::abs (attack - lastAttack) > 1.0e-7f) { attCoef = dsp::timeCoef (attack, sr); lastAttack = attack; }
        if (std::abs (release - lastRelease) > 1.0e-7f) { relCoef = dsp::timeCoef (release, sr); lastRelease = release; }

        const float thresh = p.get (CK_THRESH);
        const float ratio = std::max (1.0f, p.get (CK_RATIO));
        const float knee = std::max (0.0f, p.get (CK_KNEE));
        const float slope = 1.0f / ratio - 1.0f;                  // dB of change per dB over (<= 0)
        const float autoDb = p.getInt (CK_AUTO) != 0 ? autoMakeupDb() : 0.0f;
        makeup.setTarget (dsp::dbToGain (p.get (CK_MAKEUP) + autoDb), n);
        mix.setTarget (p.get (CK_MIX), n);

        const bool fromKey = p.getInt (CK_KEY) == 1 && ctx.keyPeak != nullptr;
        float chunkGr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = fromKey ? ctx.keyPeak[i] : std::max (std::abs (L[i]), std::abs (R[i]));
            const float target = gainComputer (dsp::gainToDb (x) - thresh, knee, slope);   // <= 0 dB
            // Branching ballistics on the reduction itself: attack while it deepens.
            grDb = target < grDb ? target + (grDb - target) * attCoef : target + (grDb - target) * relCoef;
            grDb = dsp::sanitize (grDb);
            chunkGr = std::min (chunkGr, grDb);
            const float gr = dsp::dbToGain (grDb);
            const double e = (double) L[i] * L[i] + (double) R[i] * R[i];
            eIn += (e - eIn) * kEnergyCoef;
            eOut += (e * gr * gr - eOut) * kEnergyCoef;
            const float g = gr * makeup.next();
            const float m = mix.next();
            L[i] += (L[i] * g - L[i]) * m;
            R[i] += (R[i] * g - R[i]) * m;
        }
        shownGr = -chunkGr;
    }

    /** Gain reduction (dB, >= 0) at its deepest in the last chunk, for the meter and tests. */
    float gainReductionDb() const noexcept { return shownGr; }

    /** Auto Makeup now (dB): what the compression costs in level on the last ~2 s. */
    float autoMakeupDb() const noexcept
    {
        if (eOut < 1.0e-14 || eIn < 1.0e-14) return lastAuto;
        lastAuto = (float) std::clamp (10.0 * std::log10 (eIn / eOut), 0.0, 18.0);
        return lastAuto;
    }

    /** dB of gain change for a signal `over` dB above the threshold (soft knee of `knee` dB). */
    static float gainComputer (float over, float knee, float slope) noexcept
    {
        if (knee > 1.0e-3f && 2.0f * std::abs (over) <= knee)
        {
            const float t = over + knee * 0.5f;
            return slope * t * t / (2.0f * knee);
        }
        return over > 0.0f ? slope * over : 0.0f;
    }

private:
    double sr = 44100.0;
    double eIn = 0.0, eOut = 0.0, kEnergyCoef = 1.0e-5;
    mutable float lastAuto = 0.0f;
    float grDb = 0.0f, shownGr = 0.0f;
    float attCoef = 0.0f, relCoef = 0.0f, lastAttack = -1.0f, lastRelease = -1.0f;
    dsp::Ramp mix, makeup;
};
} // namespace ghost
