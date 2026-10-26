#pragma once
// Poltergeist — reacts only to sharp peaks. Each detected hit is captured and
// thrown back as a short burst of crushed, jittery echoes that clatter and stop
// dead. Sustained notes pass untouched.

#include "../Module.h"

namespace ghost
{
class Poltergeist final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        maxBurst = (int) (sr * 0.62);
        for (auto& b : bursts) { b.l.assign ((size_t) maxBurst, 0.0f); b.r.assign ((size_t) maxBurst, 0.0f); }
        fast.set (0.0005f, 0.02f, sr);
        slow.set (0.03f, 0.15f, sr);
        reset();
    }
    void reset() override
    {
        for (auto& b : bursts) { b.active = false; b.captured = 0; }
        fast.reset(); slow.reset();
        refractory = 0;
        mix.primed = false;
    }

    /** Number of hits detected so far (for the GUI's crack animation). */
    uint32_t hitCount() const noexcept { return hits; }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const float sens = p.get (PG_SENS);
        const float ratio = dsp::lerp (4.0f, 1.25f, sens);
        const float floorLin = dsp::dbToGain (dsp::lerp (-30.0f, -55.0f, sens));
        const float steps = std::pow (2.0f, p.get (PG_BITS) - 1.0f);
        const float down = p.get (PG_DOWN);
        const int length = std::min (maxBurst, (int) (p.get (PG_LENGTH) * 0.001f * (float) sr));
        const int repeats = (int) std::lround (p.get (PG_REPEATS));
        const int spacing = std::max (1, (int) (p.get (PG_SPACING) * 0.001f * (float) sr));
        const float chaos = p.get (PG_CHAOS);
        lastDecay = 0.35f + p.get (PG_DECAY) * 0.6f; // echo-to-echo gain for new bursts
        mix.setTarget (p.get (PG_MIX), n);
        const int fade = std::max (8, (int) (0.002 * sr));

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            const float mono = std::max (std::abs (inL), std::abs (inR));
            const float ef = fast.tick (mono), es = slow.tick (mono);
            if (refractory > 0) --refractory;
            if (refractory == 0 && ef > floorLin && ef > es * ratio)
            {
                trigger (rng::hash64 (ctx.seed ^ 0x9017U, ctx.samplePos + i), length, repeats, spacing, chaos);
                refractory = (int) (0.06 * sr);
                ++hits;
            }

            float wl = 0, wr = 0;
            for (auto& b : bursts)
            {
                if (! b.active) continue;
                if (b.captured < b.length) // keep recording the hit while it plays back
                {
                    b.l[(size_t) b.captured] = inL;
                    b.r[(size_t) b.captured] = inR;
                    ++b.captured;
                }
                for (int e = 0; e < b.repeats; ++e)
                {
                    const int local = b.age - e * b.spacing - b.jitter[e];
                    if (local < 0 || local >= b.length) continue;
                    // Each echo plays the hit at its own speed and direction.
                    const float pos = (float) local * b.speed[e];
                    int idx = (int) pos;
                    if (b.reverse[e]) idx = b.length - 1 - idx;
                    idx = std::clamp (idx, 0, b.captured - 1);
                    if (idx < 0) continue;
                    // Sample-and-hold downsample + bit reduction.
                    const int held = idx - (idx % std::max (1, (int) down));
                    float sl = b.l[(size_t) std::max (0, held)], sr2 = b.r[(size_t) std::max (0, held)];
                    sl = std::round (sl * steps) / steps;
                    sr2 = std::round (sr2 * steps) / steps;
                    // Hard stop with a tiny fade so it clatters without clicking.
                    const float env = std::min (1.0f, (float) (b.length - local) / (float) fade) * b.gain[e];
                    wl += sl * env * b.panL[e];
                    wr += sr2 * env * b.panR[e];
                }
                if (++b.age > b.repeats * b.spacing + b.maxJitter + b.length) b.active = false;
            }
            // Echoes are layered on top of the untouched input.
            const float m = mix.next();
            L[i] = inL + wl * m;
            R[i] = inR + wr * m;
        }
    }

private:
    static constexpr int kMaxRepeats = 12;
    struct Burst
    {
        std::vector<float> l, r;
        bool active = false;
        int age = 0, captured = 0, length = 0, repeats = 0, spacing = 1, maxJitter = 0;
        float gain[kMaxRepeats] {}, speed[kMaxRepeats] {}, panL[kMaxRepeats] {}, panR[kMaxRepeats] {};
        int jitter[kMaxRepeats] {};
        bool reverse[kMaxRepeats] {};
    };

    void trigger (uint32_t h, int length, int repeats, int spacing, float chaos) noexcept
    {
        // Reuse the oldest burst slot.
        Burst* b = &bursts[0];
        for (auto& x : bursts) if (! x.active || x.age > b->age) b = &x;
        rng::Rand r (h);
        b->active = true; b->age = 0; b->captured = 0;
        b->length = std::max (16, length);
        b->repeats = std::clamp (repeats, 1, kMaxRepeats);
        b->spacing = spacing;
        b->maxJitter = 0;
        float g = 0.9f;
        for (int e = 0; e < b->repeats; ++e)
        {
            b->gain[e] = g;
            g *= lastDecay;
            b->speed[e] = 1.0f + r.nextBi() * chaos * 0.45f;
            b->reverse[e] = r.next01() < chaos * 0.35f;
            b->jitter[e] = (int) (r.next01() * chaos * (float) spacing * 0.6f);
            b->maxJitter = std::max (b->maxJitter, b->jitter[e]);
            float gl, gr;
            dsp::panGains (r.nextBi() * chaos, gl, gr);
            b->panL[e] = gl; b->panR[e] = gr;
        }
        // The first echo lands one spacing after the hit, not on top of it. An echo
        // may only read audio that has already been captured: reverse needs the
        // whole hit, and faster playback must not overtake the recording.
        for (int e = 0; e < b->repeats; ++e)
        {
            b->jitter[e] += spacing;
            const int offset = e * spacing + b->jitter[e];
            if (offset < b->length) b->reverse[e] = false;
            b->speed[e] = std::min (b->speed[e], 1.0f + (float) offset / (float) b->length);
        }
        b->maxJitter += spacing;
    }

    double sr = 44100.0;
    int maxBurst = 1, refractory = 0;
    Burst bursts[2];
    dsp::Envelope fast, slow;
    dsp::Ramp mix;
    float lastDecay = 0.6f;
    uint32_t hits = 0;
};
} // namespace ghost
