#pragma once
// Wraith (1.5) — a reverse swell. A reverb whose level rises along a curve and is
// cut off at the end of each segment, like the classic reversed-reverb "suck" into
// a hit, without any latency.
//
//   Trigger  Beat: segments of Length on the beat grid, read from the timeline, so the
//                  swell rises into every beat (or bar) and cuts on it. Bounces match.
//            Hits: a segment starts at each detected hit (Sensitivity) and the swell
//                  rises after it, cutting off Length later.
//   Length   1/8, 1/4, 1/2 or 1 Bar.
//   Size     the reverb's decay (0.4 to 4 s).
//   Rise     the curve: low is an early, gentle rise, high a late, steep one.
//   Tone     the reverb's high cut.
// Why not a true reverse (the tail of the hit, played backwards, before it)? That
// needs the future: as much latency as the Length (up to a bar). The rising,
// gated reverb sounds the same on music that repeats and works live.
//
// Reverb: 4 all-pass diffusers per channel into a 4-line feedback delay network
// (Householder mix, damped). The swell is level-compensated by the curve's RMS.

#include "../Module.h"

namespace ghost
{
class Wraith final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        const double scale = sr / 48000.0;
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < 4; ++k)
            {
                diff[c][k].allocate ((int) std::ceil (kDiffLen[k] * 1.1 * scale) + 4);
                diff[c][k].len = std::max (1, (int) std::lround (kDiffLen[k] * scale * (c ? 1.07 : 1.0)));
                diff[c][k].g = 0.62f;
            }
        for (int k = 0; k < 4; ++k) fdn[k].allocate ((int) std::ceil (kLineLen[k] * scale) + 8);
        cutFade = (float) (1.0 / (0.012 * sr));   // 12 ms cut at the end of a segment (4 ms read as a click)
        glideLen = (int) (0.03 * sr);
        refractory = (int) (0.06 * sr);
        reset();
    }

    void reset() override
    {
        for (auto& ch : diff) for (auto& a : ch) a.clear();
        for (auto& d : fdn) d.clear();
        for (auto& f : damp) f.reset();
        for (auto& f : toneLp) f.reset();
        phase = 1.0; sinceHit = 1 << 30; armed = false;
        lastPhase = 1.0; oldPhase = 1.0; glideLeft = 0;
        mix.primed = false;
        lastSize = lastTone = -1.0f;
    }

    /** A new sound starts with an empty reverb (the old one's tail is not the new sound's). */
    void soundChanged() noexcept override
    {
        for (auto& ch : diff) for (auto& a : ch) a.clear();
        for (auto& d : fdn) d.clear();
        for (auto& f : damp) f.reset();
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        static const double kBeats[] = { 0.5, 1.0, 2.0, 4.0 };
        const double lenBeats = kBeats[std::clamp (p.getInt (WR_LENGTH), 0, 3)];
        const bool beatMode = p.getInt (WR_TRIGGER) == 0;
        const float size = p.get (WR_SIZE), tone = p.get (WR_TONE);
        if (std::abs (size - lastSize) > 1.0e-6f || std::abs (tone - lastTone) > 1.0e-3f) setRoom (size, tone);
        const float e = 0.6f + 3.4f * p.get (WR_RISE);              // the curve's exponent
        const float comp = std::sqrt (2.0f * e + 1.0f) * 0.65f;     // RMS of phase^e is 1/sqrt(2e+1)
        const float thresh = 0.9f - 0.75f * p.get (WR_SENS);
        mix.setTarget (p.get (WR_MIX), n);

        const double beatsPerSample = ctx.bpm / 60.0 / sr;
        const double segSamples = lenBeats / beatsPerSample;
        if (ctx.discontinuity) { phase = 1.0; sinceHit = 1 << 30; }
        // A loop wrap, a seek or a restart moves the segment under a sounding reverb. Instead of
        // jumping, the old segment carries on for 30 ms and crossfades into the new one, so the
        // swell's gain keeps both its value and its slope (a jump is a click of up to 60 dB).
        if (ctx.discontinuity || ctx.jumped) { oldPhase = lastPhase + 1.0 / segSamples; glideLeft = glideLen; }
        const auto gainAt = [&] (double ph)
        {
            if (ph >= 1.0) return 0.0f;
            float g = std::pow ((float) ph, e) * comp;
            const float toEnd = (float) ((1.0 - ph) * segSamples) * cutFade;   // 1 at the cut's start
            if (toEnd < 1.0f) g *= 0.5f - 0.5f * std::cos (dsp::kPi * std::max (0.0f, toEnd));
            return g;
        };

        for (int i = 0; i < n; ++i)
        {
            // Where in the segment are we (0..1, >= 1: closed)?
            double ph;
            if (beatMode)
            {
                const double b = std::max (0.0, ctx.beatPos + (double) i * beatsPerSample) / lenBeats;
                ph = b - std::floor (b);
            }
            else
            {
                const float tr = ctx.transient != nullptr ? ctx.transient[i] : 0.0f;
                if (tr > thresh && ! armed && sinceHit > refractory) { phase = 0.0; sinceHit = 0; armed = true; }
                if (tr < thresh * 0.5f) armed = false;
                ++sinceHit;
                ph = phase;
                phase = std::min (2.0, phase + 1.0 / segSamples);
            }
            float g = gainAt (ph);
            if (glideLeft > 0)
            {
                const float t = (float) glideLeft-- / (float) glideLen;   // 1 -> 0
                g += (gainAt (oldPhase) - g) * t * t * (3.0f - 2.0f * t);
                oldPhase = std::min (2.0, oldPhase + 1.0 / segSamples);
            }
            lastPhase = ph;

            // The reverb (always running, so the swell is never a cold start).
            float x[2] = { L[i], R[i] };
            for (int c = 0; c < 2; ++c)
                for (auto& a : diff[c]) x[c] = a.tick (x[c]);
            float o[4];
            for (int k = 0; k < 4; ++k) o[k] = fdn[k].at (lineLen[k]);
            const float s = (o[0] + o[1] + o[2] + o[3]) * 0.5f;      // Householder: out - 2/N * sum
            const float in[4] = { x[0], x[1], x[0], x[1] };
            for (int k = 0; k < 4; ++k)
                fdn[k].push (dsp::sanitize (damp[k].lp ((o[k] - s) * fb[k]) + in[k] * 0.5f));
            const float wl = toneLp[0].lp (o[0] + o[2] * 0.6f), wr = toneLp[1].lp (o[1] + o[3] * 0.6f);

            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + wl * g * wg * kWetGain;
            R[i] = R[i] * dg + wr * g * wg * kWetGain;
        }
    }

    /** Tests: the segment's open fraction (beat mode reads the timeline instead). */
    double hitPhase() const noexcept { return phase; }

private:
    static constexpr double kDiffLen[4] = { 142, 107, 379, 277 };          // samples at 48 kHz
    static constexpr double kLineLen[4] = { 1557, 1617, 1491, 1422 };
    static constexpr float kWetGain = 0.9f;

    /** Size sets the decay only: the line lengths never move, so Size can be modulated
        (a moving read position in a full delay line is heard as a click, each time round). */
    void setRoom (float size, float tone) noexcept
    {
        const double scale = sr / 48000.0;
        const double t60 = 0.4 * std::pow (10.0, (double) size);        // 0.4 to 4 s
        for (int k = 0; k < 4; ++k)
        {
            lineLen[k] = std::max (8, (int) std::lround (kLineLen[k] * scale));
            fb[k] = (float) std::pow (10.0, -3.0 * (double) lineLen[k] / (sr * t60));
            damp[k].setHz (std::min (tone * 1.5f, 18000.0f), sr);
        }
        for (auto& f : toneLp) f.setHz (tone, sr);
        lastSize = size; lastTone = tone;
    }

    double sr = 44100.0;
    dsp::Allpass diff[2][4];
    dsp::DelayLine fdn[4];
    int lineLen[4] { 1557, 1617, 1491, 1422 };
    float fb[4] { 0.8f, 0.8f, 0.8f, 0.8f };
    dsp::OnePole damp[4], toneLp[2];
    double phase = 1.0;
    int sinceHit = 1 << 30, refractory = 2880;
    bool armed = false;
    float cutFade = 0.005f, lastSize = -1.0f, lastTone = -1.0f;
    double lastPhase = 1.0, oldPhase = 1.0;
    int glideLeft = 0, glideLen = 1440;
    dsp::Ramp mix;
};
} // namespace ghost
