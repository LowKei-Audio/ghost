#pragma once
// Doppelganger (1.5) — your double. A delayed, slightly detuned copy of the sound
// that drifts in time and pitch, wanders around the stereo field, and now and then
// answers late.
//
//   Delay        20 to 400 ms behind you.
//   Detune       0 to 50 cents sharp: a constant shift (two crossfaded read heads
//                rotating through a 50 ms window), not a wobble.
//   Drift        how far the detune and the delay drift (slow value noise).
//   Wander       how far the double roams left and right.
//   Late Answer  the chance, each beat, that the double answers 250 to 600 ms later
//                than usual; the change crossfades (40 ms) between two voices.
//   Tone         the double's high cut.
// Everything random is a pure function of the Seed and the timeline position
// (value noise of the time, a hash of the beat number), so a bounce matches.

#include "../Module.h"

namespace ghost
{
class Doppelganger final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        buf.allocate ((int) std::ceil (1.4 * sr) + 64);
        window = (float) (0.05 * sr);
        xfadeStep = (float) (1.0 / (0.04 * sr));
        smK = (float) (1.0 - std::exp (-32.0 / (0.03 * sr)));   // per 32-sample chunk
        reset();
    }

    void reset() override
    {
        buf.clear();
        tone[0].reset(); tone[1].reset();
        for (auto& v : voice) v = {};
        active = 0; xf = 1.0f; lastBeat = -1; smPrimed = false;
        mix.primed = panL.primed = panR.primed = delay.primed = ratio.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const double t = (double) ctx.samplePos / sr;
        const float drift = p.get (DG_DRIFT), wander = p.get (DG_WANDER);
        // Slow motion: value noise of the timeline (drift ~0.13 Hz, the pan ~0.09 Hz).
        const float nd = rng::valueNoise (ctx.seed ^ 0xD0B1u, t * 0.13) * 2.0f - 1.0f;
        const float nc = rng::valueNoise (ctx.seed ^ 0xD0B2u, t * 0.17) * 2.0f - 1.0f;
        const float np = rng::valueNoise (ctx.seed ^ 0xD0B3u, t * 0.09) * 2.0f - 1.0f;
        const float cents = p.get (DG_DETUNE) * (1.0f + 0.8f * drift * nc);
        // The targets glide (30 ms) on top of the per-chunk ramps, so a loop wrap or a seek,
        // which moves the value noise to another time, slides the double instead of jolting it.
        const float tDelay = p.get (DG_DELAY) * 0.001f * (float) sr * (1.0f + 0.15f * drift * nd);
        const float tRatio = std::pow (2.0f, cents / 1200.0f), tPan = wander * np;
        if (! smPrimed) { smDelay = tDelay; smRatio = tRatio; smPan = tPan; smPrimed = true; }
        smDelay += (tDelay - smDelay) * smK; smRatio += (tRatio - smRatio) * smK; smPan += (tPan - smPan) * smK;
        ratio.setTarget (smRatio, n);
        delay.setTarget (smDelay, n);
        float gl, gr;
        dsp::panGains (smPan, gl, gr);
        panL.setTarget (gl * 0.70710678f, n);
        panR.setTarget (gr * 0.70710678f, n);
        mix.setTarget (p.get (DG_MIX), n);
        for (auto& f : tone) f.setHz (p.get (DG_TONE), sr);

        // Late Answer: one decision per beat, from a hash of the beat number.
        const auto beat = (int64_t) std::floor (std::max (0.0, ctx.beatPos));
        if (beat != lastBeat || ctx.discontinuity)
        {
            const float late = p.get (DG_LATE);
            const uint32_t h = rng::hash64 (ctx.seed ^ 0x1A7Eu, beat);
            const float extra = rng::unit (h) < late * 0.5f ? (float) ((0.25 + 0.35 * rng::unit (rng::hash32 (h))) * sr) : 0.0f;
            if (ctx.discontinuity || lastBeat < 0) { voice[active].extra = extra; xf = 1.0f; }
            else if (std::abs (extra - voice[active].extra) > 1.0f)
            {
                active ^= 1;                       // the other voice takes the new delay
                voice[active].extra = extra;
                voice[active].phase = voice[active ^ 1].phase;
                xf = 0.0f;
            }
            lastBeat = beat;
        }

        for (int i = 0; i < n; ++i)
        {
            buf.push (0.5f * (L[i] + R[i]));
            const float r = ratio.next(), d = delay.next();
            float y = 0.0f;
            const float wA = xf, wB = 1.0f - xf;
            for (int v = 0; v < 2; ++v)
            {
                const float w = v == active ? wA : wB;
                auto& vo = voice[v];
                vo.phase += (r - 1.0f) / window;
                vo.phase -= std::floor (vo.phase);
                if (w <= 0.0f) continue;
                y += w * shifted (vo, d);
            }
            xf = std::min (1.0f, xf + xfadeStep);
            float dl = tone[0].lp (y) * panL.next() * 2.0f, dr = tone[1].lp (y) * panR.next() * 2.0f;
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + dl * wg;
            R[i] = R[i] * dg + dr * wg;
        }
    }

private:
    struct Voice { float phase = 0.0f; float extra = 0.0f; };

    /** Two read heads half a window apart, Hann-crossfaded (their gains sum to 1). At 0 ct the
        heads stand still at f = 0 (silent) and f = 0.5 (full), so the double is exactly Delay late. */
    float shifted (const Voice& v, float baseDelay) const noexcept
    {
        float y = 0.0f;
        for (int h = 0; h < 2; ++h)
        {
            float f = v.phase + 0.5f * (float) h;
            f -= std::floor (f);
            // The delay shrinks as the head turns (pitch up), centred on the Delay setting; near
            // the window's end, where it could fall under 20 ms, the head is faded out anyway.
            const float d = std::max (2.0f, baseDelay + v.extra + window * (0.5f - f));
            const float g = std::sin (dsp::kPi * f);
            y += g * g * buf.readCubic (d);
        }
        return y;
    }

    double sr = 44100.0;
    dsp::DelayLine buf;
    dsp::OnePole tone[2];
    Voice voice[2];
    int active = 0;
    int64_t lastBeat = -1;
    float window = 2400.0f, xf = 1.0f, xfadeStep = 0.0005f;
    float smDelay = 0.0f, smRatio = 1.0f, smPan = 0.0f, smK = 0.02f;
    bool smPrimed = false;
    dsp::Ramp mix, panL, panR, delay, ratio;
};
} // namespace ghost
