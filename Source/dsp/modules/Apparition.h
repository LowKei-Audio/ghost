#pragma once
// Apparition — granular pitch shadows.
//
// Normal mode: grains are sliced from the recent input, pitched (quantised to
// a scale so shadow harmonies stay in key), reversed by probability and
// scattered across the stereo field.
// Formant mode: the input's pitch is detected (YIN on a decimated signal) and
// grains become two periods long, read at normal speed and re-spaced to the new
// pitch (pitch-synchronous overlap-add). Vocals keep their natural formants.
// When no clear pitch is found it falls back to normal mode.
//
// Every random choice is hashed from (seed, timeline sample), so renders are
// repeatable.

#include "../Module.h"

namespace ghost
{
class Apparition final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        int size = 1;
        while (size < (int) (sr * 4.5)) size <<= 1;
        ringL.assign ((size_t) size, 0.0f);
        ringR.assign ((size_t) size, 0.0f);
        mask = size - 1;
        for (int i = 0; i < kWin; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (dsp::kTwoPi * (float) i / (float) (kWin - 1));
        reset();
    }
    void reset() override
    {
        std::fill (ringL.begin(), ringL.end(), 0.0f);
        std::fill (ringR.begin(), ringR.end(), 0.0f);
        written = 0;
        for (auto& g : grains) g.active = false;
        nextSpawn = -1;
        sinceSpawn = 1 << 30; lastInterval = 0;
        fbL = fbR = 0;
        decim.fill (0); decimW = 0; decimAcc = 0; decimCount = 0; sinceDetect = 0;
        periodSamples = 0; confidence = 0; detectedMidi = 0;
        mix.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const float pitch = p.get (AP_PITCH);
        const float sizeMs = p.get (AP_SIZE);
        const float density = p.get (AP_DENSITY);
        const float spread = p.get (AP_SPREAD);
        const float reverseProb = p.get (AP_REVERSE);
        const int scale = p.getInt (AP_SCALE);
        const int key = p.getInt (AP_KEY);
        const float delayS = p.get (AP_DELAY) * 0.001f * (float) sr;
        const float feedback = p.get (AP_FEEDBACK);
        const float width = p.get (AP_WIDTH);
        const bool formant = p.getBool (AP_FORMANT);
        const bool hq = p.getInt (AP_QUALITY) == 1;
        const int maxActive = hq ? kMaxGrains : 24;
        mix.setTarget (p.get (AP_MIX), n);
        // Feedback safety. Grain gain is set for scattered grains summing in power
        // (1.633 / sqrt(overlap)), but the feedback path re-records copies of the
        // same material, which can add in amplitude. Scaling the fed-back signal by
        // the inverse of that gain bounds one trip round the loop to `feedback`
        // (< 1), so echoes always fade and can never sustain themselves as a tone.
        // Pitch-synchronous grains (formant mode with a clear pitch) already sum to
        // unity. Without a clear pitch (including the silence after the input stops)
        // formant mode falls back to scattered grains, so the bound follows the
        // actual mode, not the switch.
        const float overlap = std::max (1.0f, density * sizeMs * 0.001f);
        const bool voicedNow = formant && confidence > 0.5f && periodSamples > 16.0f;
        const float fbNorm = voicedNow ? 1.0f : 1.0f / (1.633f * std::sqrt (overlap));

        if (ctx.discontinuity || ctx.jumped || nextSpawn < 0 || std::abs (nextSpawn - ctx.samplePos) > (int64_t) (sr * 2))
            nextSpawn = ctx.samplePos;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            // Record input plus a soft-limited taste of our own output (feedback).
            ringL[(size_t) (written & mask)] = dsp::sanitize (inL + dsp::fastTanh (fbL * feedback));
            ringR[(size_t) (written & mask)] = dsp::sanitize (inR + dsp::fastTanh (fbR * feedback));
            ++written;
            if (formant) trackPitch ((inL + inR) * 0.5f);

            const int64_t t = ctx.samplePos + i;
            // Rate guard: never spawn sooner than half the last scheduled interval,
            // whatever the timeline does. Grain gain is normalised for the
            // density setting, so grains arriving faster would add up louder and,
            // through the feedback path, could sustain themselves as a tone.
            ++sinceSpawn;
            if (t >= nextSpawn && sinceSpawn >= lastInterval / 2)
            {
                const bool voiced = formant && confidence > 0.5f && periodSamples > 16.0f;
                rng::Rand r (rng::hash64 (ctx.seed ^ 0xA77A1Du, t));
                float semis = pitch + r.nextBi() * spread * 12.0f;
                semis = quantise (semis, scale, key, voiced);
                const float ratio = std::pow (2.0f, semis / 12.0f);
                double interval;
                if (voiced)
                {
                    interval = periodSamples / ratio;
                    // Two-period grains every period/ratio overlap by 2 * ratio
                    // (v1.1.0 used 2 / ratio: up-shifts summed too loud and, with
                    // feedback, could build into a tone).
                    spawn (r, ratio, 2.0f * periodSamples, delayS, width, true, reverseProb, maxActive, ctx, semis, 2.0f * ratio);
                }
                else
                {
                    const float len = sizeMs * 0.001f * (float) sr;
                    interval = sr / density * (1.0 + r.nextBi() * 0.3);
                    spawn (r, ratio, len, delayS, width, false, reverseProb, maxActive, ctx, semis, density * sizeMs * 0.001f);
                }
                nextSpawn = t + std::max<int64_t> (1, (int64_t) interval);
                lastInterval = std::max<int64_t> (1, (int64_t) interval);
                sinceSpawn = 0;
            }

            float wl = 0, wr = 0;
            for (auto& g : grains)
            {
                if (! g.active) continue;
                const float w = window[(size_t) std::min (kWin - 1, (int) ((float) g.age * g.winScale))] * g.gain;
                const float sl = hq ? readCubic (ringL, g.pos) : readLinear (ringL, g.pos);
                const float sr2 = hq ? readCubic (ringR, g.pos) : readLinear (ringR, g.pos);
                // Balance-style panning keeps a stereo source stereo.
                wl += sl * g.panL * w;
                wr += sr2 * g.panR * w;
                g.pos += g.inc;
                if (++g.age >= g.length) g.active = false;
            }
            fbL = wl * fbNorm; fbR = wr * fbNorm;
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = inL * dg + wl * wg;
            R[i] = inR * dg + wr * wg;
        }
    }

private:
    static constexpr int kMaxGrains = 64, kWin = 1024;
    int64_t sinceSpawn = 1 << 30, lastInterval = 0; // samples since the last grain; its interval

    struct Grain
    {
        bool active = false;
        double pos = 0, inc = 1;
        int age = 0, length = 1;
        float winScale = 1, gain = 1, panL = 1, panR = 1;
    };

    void spawn (rng::Rand& r, float ratio, float len, float delay, float width, bool voiced, float reverseProb,
                int maxActive, const ProcessContext& ctx, float semis, float overlap) noexcept
    {
        int active = 0;
        Grain* slot = nullptr;
        for (auto& g : grains) { if (g.active) ++active; else if (! slot) slot = &g; }
        if (slot == nullptr || active >= maxActive) return;

        const int length = std::clamp ((int) len, 32, (int) (sr * 0.5));
        const bool reverse = r.next01() < reverseProb;
        const double inc = voiced ? 1.0 : (double) ratio;
        const double span = (double) length * inc;
        const double W = (double) written;
        double start = W - (double) delay - span - (voiced ? 0.0 : r.next01() * length * 0.5);
        if (voiced)
        {
            // Pitch-synchronous: centre the two-period grain on the strongest peak
            // (the pitch mark) of the period at the read position.
            const auto T0 = (int64_t) periodSamples;
            const auto centre = (int64_t) (W - (double) delay) - T0;
            int64_t mark = centre;
            float best = -1.0f;
            for (int64_t j = centre - T0 / 2; j <= centre + T0 / 2; ++j)
            {
                const float v = std::abs (ringL[(size_t) (j & mask)] + ringR[(size_t) (j & mask)]);
                if (v > best) { best = v; mark = j; }
            }
            start = (double) (mark - T0);
        }
        start = std::max (start, W - (double) (mask - 4) + span);

        slot->active = true;
        slot->age = 0;
        slot->length = length;
        slot->winScale = (float) (kWin - 1) / (float) length;
        slot->inc = reverse ? -inc : inc;
        slot->pos = reverse ? start + span : start;
        // Coherent overlap (formant mode) sums in amplitude; scattered grains sum in power.
        // Scattered grains: 1/sqrt(0.375) makes up the Hann window's power loss.
        slot->gain = voiced ? 1.0f / std::max (1.0f, overlap * 0.5f) : 1.633f / std::sqrt (std::max (1.0f, overlap));
        const float pan = r.nextBi() * width;
        slot->panL = 1.0f - std::max (0.0f, pan);   // pan right removes left
        slot->panR = 1.0f + std::min (0.0f, pan);   // pan left removes right

        if (ctx.grains)
            ctx.grains->push ({ semis, (float) length / (float) (sr * 0.5), pan, reverse });
    }

    /** Snaps an interval to the chosen scale. With a detected pitch the target
        note is snapped in the chosen key; otherwise the interval itself is. */
    float quantise (float semis, int scale, int key, bool voiced) const noexcept
    {
        if (scale == 0) return semis; // Free
        static const int sets[6][8] = { { 0,1,2,3,4,5,6,7 }, { 0,2,4,5,7,9,11,-1 }, { 0,2,3,5,7,8,10,-1 },
                                        { 0,2,4,7,9,-1,-1,-1 }, { 0,-1,-1,-1,-1,-1,-1,-1 }, { 0,7,-1,-1,-1,-1,-1,-1 } };
        const int s = std::clamp (scale - 1, 0, 5);
        if (s == 0) return std::round (semis); // Chromatic
        const float base = voiced ? detectedMidi : 0.0f;
        const int root = voiced ? key : 0;
        const float target = base + semis;
        float best = target, bestDist = 1e9f;
        const int centre = (int) std::round (target);
        for (int nNote = centre - 12; nNote <= centre + 12; ++nNote)
        {
            const int deg = ((nNote - root) % 12 + 12) % 12;
            bool inScale = false;
            for (int k = 0; k < 8 && sets[s][k] >= 0; ++k) inScale |= sets[s][k] == deg;
            if (s == 0) inScale = true;
            if (inScale && std::abs ((float) nNote - target) < bestDist) { bestDist = std::abs ((float) nNote - target); best = (float) nNote; }
        }
        return best - base;
    }

    // ---- pitch tracking (YIN on a 4x decimated signal) ---------------------
    void trackPitch (float x) noexcept
    {
        decimAcc += x;
        if (++decimCount < 4) return;
        decim[(size_t) decimW] = decimAcc * 0.25f;
        decimW = (decimW + 1) & (kDecim - 1);
        decimAcc = 0; decimCount = 0;
        if (++sinceDetect < 256) return; // ~47 detections per second at 48 kHz
        sinceDetect = 0;

        const float dsr = (float) sr / 4.0f;
        const int minLag = std::max (2, (int) (dsr / 1000.0f)), maxLag = std::min (kWindow - 2, (int) (dsr / 50.0f));
        float energy = 0;
        for (int j = 0; j < kWindow; ++j) { const float v = at (j); energy += v * v; }
        if (energy / (float) kWindow < 1.0e-6f) { confidence = 0; return; }

        float runningSum = 0, bestVal = 1.0f;
        int bestLag = -1;
        float prevD = 1.0f;
        std::array<float, kWindow> cmndAt {};
        for (int lag = 1; lag <= maxLag; ++lag)
        {
            float d = 0;
            for (int j = 0; j < kWindow - maxLag; ++j) { const float diff = at (j) - at (j + lag); d += diff * diff; }
            runningSum += d;
            const float cmnd = runningSum > 0 ? d * (float) lag / runningSum : 1.0f;
            cmndAt[(size_t) lag] = cmnd;
            if (lag >= minLag && cmnd < 0.15f && cmnd < prevD) { bestLag = lag; bestVal = cmnd; }
            else if (bestLag > 0) break; // passed the first dip under the threshold
            prevD = cmnd;
        }
        if (bestLag < 0) { confidence = 0; return; }
        // Parabolic interpolation around the dip for a sub-sample period.
        float lag = (float) bestLag;
        if (bestLag > 1 && bestLag < maxLag)
        {
            const float a = cmndAt[(size_t) bestLag - 1], b = cmndAt[(size_t) bestLag], c = cmndAt[(size_t) bestLag + 1];
            const float den = a - 2.0f * b + c;
            if (std::abs (den) > 1.0e-9f) lag += std::clamp (0.5f * (a - c) / den, -0.5f, 0.5f);
        }
        const float period = lag * 4.0f;
        periodSamples = periodSamples > 0 ? periodSamples * 0.5f + period * 0.5f : period;
        confidence = 1.0f - bestVal;
        detectedMidi = 69.0f + 12.0f * std::log2 ((float) sr / periodSamples / 440.0f);
    }
    float at (int back) const noexcept { return decim[(size_t) ((decimW - 1 - back) & (kDecim - 1))]; }

    float readLinear (const std::vector<float>& ring, double pos) const noexcept
    {
        const auto i = (int64_t) std::floor (pos);
        const float f = (float) (pos - (double) i);
        const float a = ring[(size_t) (i & mask)], b = ring[(size_t) ((i + 1) & mask)];
        return a + (b - a) * f;
    }
    float readCubic (const std::vector<float>& ring, double pos) const noexcept
    {
        const auto i = (int64_t) std::floor (pos);
        const float f = (float) (pos - (double) i);
        const float y0 = ring[(size_t) ((i - 1) & mask)], y1 = ring[(size_t) (i & mask)];
        const float y2 = ring[(size_t) ((i + 1) & mask)], y3 = ring[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    static constexpr int kDecim = 2048, kWindow = 600;
    double sr = 44100.0;
    std::vector<float> ringL, ringR;
    int64_t mask = 0, written = 0, nextSpawn = -1;
    std::array<Grain, kMaxGrains> grains {};
    std::array<float, kWin> window {};
    float fbL = 0, fbR = 0;
    std::array<float, kDecim> decim {};
    int decimW = 0, decimCount = 0, sinceDetect = 0;
    float decimAcc = 0, periodSamples = 0, confidence = 0, detectedMidi = 0;
    dsp::Ramp mix;
};
} // namespace ghost
