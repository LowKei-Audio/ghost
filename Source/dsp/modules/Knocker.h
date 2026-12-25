#pragma once
// Knocker (1.7) — knocks on the beat. The timeline is cut into slices on a grid
// (1/32 to 1/4); on some slices (Density) the slice is replaced by a glitch:
//
//   Stutter  the start of the slice, repeated 2 to 8 times (Repeats; Chaos varies it)
//   Reverse  the slice before, played backwards
//   Bend     the slice before, replayed faster or slower (up to Pitch semitones)
//
//   Tape Stop (1.8)  the slice slows to a halt, like a tape machine switched off
//   Hold (1.8)       from the next slice on, the slice that just played knocks again
//                    and again (its stutter, reverse or bend too) until Hold is off;
//                    on and off land on the grid. Recording pauses while it holds.
//
// Everything is read from the past, so there is no latency. Which slices knock and
// how is a hash of the Seed and the slice number, so a bounce matches playback and a
// loop knocks the same way every time round.
//
// Clicks: every replayed segment has 2.5 ms raised-cosine edges, and the change between
// the dry slice and a glitch is a 2.5 ms crossfade. A loop wrap or a seek under sound
// keeps the old head playing for 10 ms and crossfades into the new one.

#include "../Module.h"

namespace ghost
{
class Knocker final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        // Two slices of the longest grid (1/4) at 40 bpm, plus room.
        const int need = (int) std::ceil (2.0 * 1.5 * sr) + 64;
        for (auto& b : buf) b.allocate (need);
        edge = std::max (8, (int) std::lround (0.0025 * sr));
        jumpLen = std::max (16, (int) std::lround (0.010 * sr));
        reset();
    }

    void reset() override
    {
        for (auto& b : buf) b.clear();
        written = 0; clock = 0; jumpLeft = 0;
        holding = false; held = {};
        cur = {}; old = {};
        lastSlice = -1;
        mix.primed = false;
    }

    void soundChanged() noexcept override { reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        static const double kGrid[] = { 0.125, 0.25, 0.5, 1.0 };
        const double sliceBeats = kGrid[std::clamp (p.getInt (KN_GRID), 0, 3)];
        const double beatsPerSample = ctx.bpm / 60.0 / sr;
        const double sliceLen = sliceBeats / beatsPerSample;                 // samples
        settings.density = p.get (KN_DENSITY);
        settings.chaos = p.get (KN_CHAOS);
        settings.reverse = p.get (KN_REVERSE);
        settings.pitch = p.get (KN_PITCH);
        settings.repeats = std::clamp (p.getInt (KN_REPEATS), 2, 8);
        settings.stop = p.get (KN_STOP);
        const bool holdOn = p.getBool (KN_HOLD);
        mix.setTarget (p.get (KN_MIX), n);
        if (ctx.discontinuity) { lastSlice = -1; jumpLeft = 0; }
        else if (ctx.jumped) { old = cur; jumpLeft = jumpLen; }

        for (int i = 0; i < n; ++i)
        {
            // Holding: the held slice stays in the record (nothing new is written over it).
            if (! holding) { buf[0].push (L[i]); buf[1].push (R[i]); ++written; }
            ++clock;
            const double b = std::max (0.0, ctx.beatPos + (double) i * beatsPerSample) / sliceBeats;
            int64_t slice = (int64_t) std::floor (b);
            double t = (b - (double) slice) * sliceLen;                      // samples into the slice
            // The beat is re-read each chunk: a boundary can wobble back by a hair. Only a
            // jump (handled above) goes backwards.
            if (slice == lastSlice - 1 && ! ctx.jumped && ! ctx.discontinuity) { slice = lastSlice; t = 0.0; }
            if (slice != lastSlice)
            {
                const int64_t startClock = clock - 1 - (int64_t) std::llround (t);
                if (holdOn && lastSlice >= 0)
                {
                    // Hold: the slice that just played (as it played, or plainly repeated).
                    if (! holding) { held = cur; if (held.action == 0) { held.action = 4; held.glitch = 1.0f; } holding = true; }
                    cur = held;
                    cur.startClock = startClock;
                    cur.len = held.len;
                }
                else
                {
                    if (holding) { holding = false; buf[0].push (L[i]); buf[1].push (R[i]); ++written; }   // this sample is the new slice's first
                    plan (slice, ctx.seed, sliceLen, t);
                    cur.startClock = startClock;
                }
                lastSlice = slice;
            }
            // Counted in samples from the slice's first sample, so reads land on whole samples.
            cur.t = (double) (clock - 1 - cur.startClock);
            float wl, wr;
            const float g = headOut (cur, sliceLen, wl, wr);
            float ol = L[i], orr = R[i];
            // The glitch replaces the dry slice, with crossfaded edges.
            ol += (wl - ol) * g; orr += (wr - orr) * g;
            if (jumpLeft > 0)
            {
                float jl, jr;
                old.t += old.rate;   // the old head carries on where it was
                const float og = headOut (old, old.len, jl, jr);
                const float pl = L[i] + (jl - L[i]) * og, pr = R[i] + (jr - R[i]) * og;
                const float u = (float) jumpLeft-- / (float) jumpLen;      // 1 -> 0
                const float w = u * u * (3.0f - 2.0f * u);
                ol += (pl - ol) * w; orr += (pr - orr) * w;
            }
            const float m = mix.next();
            L[i] += (ol - L[i]) * m;
            R[i] += (orr - R[i]) * m;
        }
    }

    /** Tests: what the slice now playing does (0 dry, 1 stutter, 2 reverse, 3 bend). */
    int currentAction() const noexcept { return cur.action; }
    double currentSegment() const noexcept { return cur.seg; }
    int64_t currentStart() const noexcept { return cur.startW; }
    int64_t writtenCount() const noexcept { return written; }

private:
    struct Head
    {
        int action = 0;          // 0 dry, 1 stutter, 2 reverse, 3 bend, 4 repeat (Hold), 5 tape stop (1.8)
        float glitch = 0.0f;     // 1 when the slice is a glitch
        double t = 0.0;          // samples into the slice
        double len = 1.0;        // slice length (samples)
        double seg = 1.0;        // stutter: segment length
        double rate = 1.0;       // bend: playback rate
        float decay = 0.0f;      // stutter: level lost per repeat
        int64_t startW = 0;      // the record's index (`written`) of the slice's first sample
        int64_t startClock = 0;  // the clock at the slice's start (1.8: they differ once Hold has paused the record)
    };

    /** Decides what slice `slice` does (a hash of the seed and the slice number). */
    void plan (int64_t slice, uint32_t seed, double sliceLen, double intoSlice) noexcept
    {
        Head h;
        h.len = sliceLen;
        // The slice's first sample (the sample just written is `intoSlice` samples into it:
        // 0, or more after a jump into the middle of a slice).
        h.startW = written - 1 - (int64_t) std::llround (intoSlice);
        const uint32_t base = rng::hash64 (seed ^ 0x6b6e6f63u, slice);
        const float u1 = rng::unit (rng::hash (base, 1)), u2 = rng::unit (rng::hash (base, 2));
        const float u3 = rng::unit (rng::hash (base, 3)), u4 = rng::unit (rng::hash (base, 4));
        const bool havePast = written > (int64_t) (sliceLen * 1.02) + 8;   // a slice before this one exists
        const float u5 = rng::unit (rng::hash (base, 7));
        if (u1 < settings.density)
        {
            h.glitch = 1.0f;
            if (u5 < settings.stop) h.action = 5;   // 1.8: checked first, so Tape Stop's share is its own
            else if (havePast && u2 < settings.reverse) h.action = 2;
            else if (havePast && settings.pitch > 0.05f && u3 < 0.25f + 0.5f * settings.chaos) h.action = 3;
            else h.action = 1;
            if (h.action == 1)
            {
                // The most repeats Repeats allows at Chaos 0; with Chaos, any of 2..Repeats.
                static const int kCounts[] = { 2, 3, 4, 6, 8 };
                int allowed[5], na = 0;
                for (int c : kCounts) if (c <= settings.repeats) allowed[na++] = c;
                const int pick = settings.chaos < 0.02f ? na - 1 : std::min (na - 1, (int) (u4 * (float) na * (0.4f + 0.6f * settings.chaos) + (1.0f - settings.chaos) * (float) (na - 1) * 0.6f));
                h.seg = sliceLen / (double) allowed[std::max (0, pick)];
                h.decay = 0.18f * settings.chaos;
            }
            else if (h.action == 3)
            {
                // Up or down by up to Pitch semitones; Chaos also allows an octave down.
                float semis = settings.pitch * (0.35f + 0.65f * u4) * (rng::unit (rng::hash (base, 5)) < 0.5f ? -1.0f : 1.0f);
                if (settings.chaos > 0.6f && rng::unit (rng::hash (base, 6)) < 0.3f) semis = -12.0f;
                h.rate = std::pow (2.0, (double) semis / 12.0);
            }
        }
        cur = h;
    }

    /** Raised-cosine window of length `len` with edges of `edge` samples. */
    float window (double t, double len) const noexcept
    {
        const double e = std::min ((double) edge, len * 0.25);
        const double d = std::min (t, len - t);
        if (d >= e) return 1.0f;
        if (d <= 0.0) return 0.0f;
        const float x = (float) (d / e);
        return 0.5f - 0.5f * std::cos (dsp::kPi * x);
    }

    /** One head's output now: returns how much of it replaces the dry signal (0..1). */
    float headOut (const Head& h, double sliceLen, float& wl, float& wr) const noexcept
    {
        wl = wr = 0.0f;
        if (h.glitch <= 0.0f || h.t < 0.0 || h.t >= sliceLen) return 0.0f;
        // The dry/glitch crossfade at the slice's edges.
        const float g = window (h.t, sliceLen);
        const int64_t now = written - 1;   // the newest sample in the record
        double src = 0.0;                  // `written` index to read
        float w = 1.0f;
        if (h.action == 1)
        {
            const double k = std::floor (h.t / h.seg);
            const double within = h.t - k * h.seg;
            src = (double) h.startW + within;
            // The first segment is the slice itself (live), faded out only at its end.
            w = k < 0.5 ? (within > h.seg * 0.5 ? window (within, h.seg) : 1.0f)
                        : window (within, h.seg) * std::pow (1.0f - h.decay, (float) k);
        }
        else if (h.action == 2)
        {
            src = (double) h.startW - 1.0 - h.t;
        }
        else if (h.action == 4)
        {
            src = (double) h.startW + h.t;   // Hold: the slice again, as it was
        }
        else if (h.action == 5)
        {
            // Tape Stop: the speed falls from 1 to 0 over the slice (a little faster at
            // first, as a motor winding down), so the pitch sinks to nothing.
            const double x = std::min (1.0, h.t / h.len);
            const double pos = h.len * (1.0 - std::pow (1.0 - x, 2.5)) / 2.5;
            src = (double) h.startW + pos;
            w = (float) (1.0 - x * x * x);   // and it fades as it stops
        }
        else
        {
            // The slice before, replayed at `rate` (looping inside it).
            const double pos = std::fmod (h.t * h.rate, h.len);
            src = (double) h.startW - h.len + pos;
            w = window (pos, h.len);
        }
        const double back = (double) now - src;     // samples back from the newest
        const double cap = (double) buf[0].capacity() - 8.0;
        if (back < 0.0 || back > cap) return 0.0f;
        wl = read (0, back) * w;
        wr = read (1, back) * w;
        return g;
    }

    /** The sample `back` samples before the newest (fractional; 0 is the newest). */
    float read (int c, double back) const noexcept
    {
        const float d = (float) back + 1.0f;
        return d < 2.0f ? buf[(size_t) c].readLinear (d) : buf[(size_t) c].readCubic (d);
    }

    struct Settings { float density = 0.35f, chaos = 0.4f, reverse = 0.25f, pitch = 5.0f, stop = 0.0f; int repeats = 4; };

    double sr = 44100.0;
    std::array<dsp::DelayLine, 2> buf;
    int64_t written = 0, clock = 0, lastSlice = -1;
    Head cur, old, held;
    bool holding = false;
    Settings settings;
    int edge = 120, jumpLen = 480, jumpLeft = 0;
    dsp::Ramp mix;
};
} // namespace ghost
