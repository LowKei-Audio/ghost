#pragma once
// Limbo (1.7) — a drifting cloud of grains taken from the last moment of sound.
//
//   Live    grains are read from the last ~0.8 s, a little behind the input: a soft,
//           smeared double of what you play.
//   Freeze  the input stops being recorded and the grains keep reading the last
//           second held in the buffer: a drone that keeps moving (Drift) for as long
//           as Freeze is on. Freeze can be automated, MIDI-learned or driven by a mod
//           route (Ritual, a Wanderer): above half way it holds.
//   Voices  some grains (Voice Blend) play an octave up, an octave down, a fifth up,
//           or either octave.
// Different from Ectoplasm's Freeze, which holds a spectrum (a still, glassy hold):
// Limbo holds grains, so the held sound keeps its texture and wanders.
//
// Grains: Hann windows, 24 voices at most, scheduled on the timeline (`samplePos`) with
// every random choice a hash of the Seed and the grain number, so a bounce matches
// playback and any block size renders the same.

#include "../Module.h"

namespace ghost
{
class Limbo final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& b : buf) b.allocate ((int) std::ceil (3.0 * sr) + 64);
        for (auto& f : tone) f.reset();
        fadeLen = std::max (16, (int) std::lround (0.02 * sr));
        reset();
    }

    void reset() override
    {
        for (auto& b : buf) b.clear();
        for (auto& g : grains) g.active = false;
        for (auto& f : tone) f.reset();
        recordGain = recordRamp = 1.0f; nextGrain = -1; wasFrozen = false;
        mix.primed = false;
    }

    void soundChanged() noexcept override { reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const bool freeze = p.getBool (LB_FREEZE);
        const float sizeS = p.get (LB_SIZE) * 0.001f;
        const float density = p.get (LB_DENSITY);
        const float drift = p.get (LB_DRIFT);
        const int voice = std::clamp (p.getInt (LB_VOICE), 0, 4);
        const float blend = p.get (LB_BLEND);
        const float spread = p.get (LB_SPREAD);
        for (auto& f : tone) f.setHz (p.get (LB_TONE), sr);
        mix.setTarget (p.get (LB_MIX), n);
        // Overlapping Hann grains add up incoherently: scale by 1 / sqrt(overlap * mean(w^2)).
        const float overlap = std::max (1.0f, density * sizeS);
        const float norm = 1.0f / std::sqrt (overlap * 0.375f) * kOut;
        const int grainLen = std::max (64, (int) std::lround (sizeS * sr));
        const double interval = sr / (double) density;
        if (ctx.discontinuity) nextGrain = -1;

        for (int i = 0; i < n; ++i)
        {
            const int64_t now = ctx.samplePos + i;
            // Freezing stops the recording with a 20 ms fade (no step at the held edge),
            // and the held second stays where it is.
            recordRamp = freeze ? std::max (0.0f, recordRamp - 1.0f / (float) fadeLen) : std::min (1.0f, recordRamp + 1.0f / (float) fadeLen);
            recordGain = 0.5f - 0.5f * std::cos (dsp::kPi * recordRamp);   // a raised-cosine fade: no corner at either end
            const bool pushed = recordRamp > 0.0f || ! freeze;
            if (freeze && ! wasFrozen)
            {
                // The grains reading close behind the input would run into the end of the
                // recording: each fades out before it gets there (the held cloud takes over).
                for (auto& g : grains)
                    if (g.active && ! g.frozen)
                    {
                        // The recording goes on for the fade (the grain keeps its distance at
                        // rate 1), then the grain closes in at its rate: out well before it arrives.
                        const double reach = (double) fadeLen * std::max (0.0, 1.0 - std::max (0.0, g.rate - 1.0)) + g.back / std::max (0.25, g.rate);
                        const int len = (int) std::clamp (reach * 0.7, 96.0, 0.06 * sr);
                        g.killStep = 1.0f / (float) len;
                    }
            }
            wasFrozen = freeze;
            if (pushed)
            {
                buf[0].push (L[i] * recordGain);
                buf[1].push (R[i] * recordGain);
            }

            // New grains on the timeline: grain k starts near k * interval (jittered by up to
            // +-17%, so consecutive starts stay in order). A tempo-free grid: Density alone.
            const auto timeOf = [&] (int64_t k)
            {
                const float jitter = rng::unit (rng::hash64 (ctx.seed ^ 0x4c494d42u, k)) - 0.5f;
                return (int64_t) std::floor (((double) k + 0.35 * jitter) * interval);
            };
            if (nextGrain < 0 || nextGrain > now + (int64_t) (2 * interval) || nextGrain < now - (int64_t) (2 * interval))
            {
                nextK = (int64_t) std::floor ((double) now / interval) + 1;
                nextGrain = timeOf (nextK);
            }
            while (now >= nextGrain)
            {
                spawn (nextK, ctx.seed, grainLen, drift, voice, blend, spread, freeze);
                nextGrain = timeOf (++nextK);
            }

            float wl = 0.0f, wr = 0.0f;
            for (auto& g : grains)
            {
                if (! g.active) continue;
                if (g.age > 0 && pushed) g.back += 1.0;
                const float x = (float) g.age / (float) g.len;
                const float w = 0.5f - 0.5f * std::cos (dsp::kTwoPi * x);
                float kg = 1.0f;
                if (g.killStep > 0.0f)
                {
                    kg = 0.5f + 0.5f * std::cos (dsp::kPi * std::min (1.0f, g.kill));   // raised cosine out
                    if ((g.kill += g.killStep) >= 1.0f) g.active = false;
                }
                const float s = read (g.back) * kg;
                wl += s * w * g.gl;
                wr += s * w * g.gr;
                // The grain moves forward through the source (its distance back shrinks by its
                // rate); each new sample recorded pushes it one further back (applied next sample,
                // with that sample's push, so stopping the recording never skips a sample).
                g.back -= g.rate;
                if (++g.age >= g.len) g.active = false;
            }
            wl = tone[0].lp (wl * norm);
            wr = tone[1].lp (wr * norm);
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + wl * wg;
            R[i] = R[i] * dg + wr * wg;
        }
    }

    /** Tests: grains started so far. */
    int64_t spawnCount() const noexcept { return spawned; }
    /** Tests: grains sounding now. */
    int activeGrains() const noexcept
    {
        int c = 0;
        for (auto& g : grains) c += g.active ? 1 : 0;
        return c;
    }

private:
    static constexpr int kVoices = 24;
    static constexpr float kOut = 1.0f;

    struct Grain
    {
        bool active = false;
        int age = 0, len = 1;
        double back = 0.0;    // where it reads: samples before the newest recorded sample
        double rate = 1.0;
        float gl = 0.7f, gr = 0.7f;
        bool frozen = false;      // spawned from the held second
        float kill = 0.0f, killStep = 0.0f;   // fading out: progress 0..1
    };

    void spawn (int64_t k, uint32_t seed, int len, float drift, int voice, float blend, float spread, bool frozen) noexcept
    {
        Grain* slot = nullptr;
        for (auto& g : grains) if (! g.active) { slot = &g; break; }
        ++spawned;
        if (slot == nullptr) return;   // all 24 busy: skip this one
        const uint32_t h = rng::hash64 (seed ^ 0x6c696d62u, k);
        const auto u = [h] (uint32_t salt) { return rng::unit (rng::hash (h, salt)); };
        // Pitch: Drift wobbles every grain by up to +-25 cents; Voice Blend sends some to the voice.
        double semis = (double) ((u (1) - 0.5f) * 0.5f * drift);
        if (voice > 0 && u (2) < blend)
        {
            static const double kVoice[] = { 0.0, 12.0, -12.0, 7.0, 0.0 };
            semis += voice == 4 ? (u (3) < 0.5f ? 12.0 : -12.0) : kVoice[voice];
        }
        const double rate = std::pow (2.0, semis / 12.0);
        // Where it reads: behind the input far enough that a faster grain never overtakes
        // the newest sample (live), or anywhere in the held second (frozen). Drift scatters it.
        const double span = (double) len * rate;
        // (Frozen: clear of the last 30 ms too, where the recording faded out.)
        const double minBack = std::max (32.0, span - (double) len) + (frozen ? 0.03 : 0.01) * sr;
        const double region = frozen ? 0.9 * sr : 0.05 * sr + 0.7 * sr * (double) drift;
        double back = minBack + span + (double) u (4) * region;
        back = std::min (back, (double) buf[0].capacity() - span - 64.0);
        slot->active = true;
        slot->age = 0;
        slot->len = len;
        slot->back = back;
        slot->frozen = frozen;
        slot->kill = 0.0f;
        slot->killStep = 0.0f;
        slot->rate = rate;
        const float pan = (u (5) * 2.0f - 1.0f) * spread;
        dsp::panGains (pan, slot->gl, slot->gr);
    }

    /** Mono source (the two channels averaged), `back` samples before the newest. */
    float read (double back) const noexcept
    {
        const float d = (float) std::max (1.0, back + 1.0);
        return 0.5f * (buf[0].readCubic (std::max (2.0f, d)) + buf[1].readCubic (std::max (2.0f, d)));
    }

    double sr = 44100.0;
    std::array<dsp::DelayLine, 2> buf;
    std::array<Grain, kVoices> grains;
    std::array<dsp::OnePole, 2> tone;
    int64_t nextGrain = -1, nextK = 0, spawned = 0;
    float recordGain = 1.0f, recordRamp = 1.0f;
    bool wasFrozen = false;
    int fadeLen = 960;
    dsp::Ramp mix;
};
} // namespace ghost
