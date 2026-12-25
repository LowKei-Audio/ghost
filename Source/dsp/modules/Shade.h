#pragma once
// Shade (1.8) — moves every frequency of the sound by the same number of hertz.
//
//   Shift  a frequency shifter (single sideband): a Hilbert pair of all-pass chains
//          gives the sound and its 90-degree twin, and a complex oscillator moves the
//          whole spectrum up or down by Shift. Small shifts (a few Hz) beat and swirl;
//          large ones turn harmonic sounds metallic. With Feedback, the delayed output
//          goes round again and is shifted again each time: echoes that rise (or fall)
//          for ever, the "barber pole".
//   Ring   a ring modulator: the sound times a sine at Shift, both sidebands at once.
//   Direction  Up, Down, or Both (left up, right down: the two drift apart in the stereo).
//   Spread     the right channel's oscillator offset in phase (Shift) or frequency (Ring).
//
// The oscillator's phase restarts with the timeline (a bounce matches playback); the
// all-pass chains carry on across blocks, so any block size renders the same. No latency.

#include "../Module.h"

namespace ghost
{
class Shade final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& d : loop) d.allocate ((int) std::ceil (4.1 * sr) + 64);   // 1.9: room for a synced 1/1 at 60 bpm
        reset();
    }

    void reset() override
    {
        for (auto& h : hilbert) h.reset();
        for (auto& d : loop) d.clear();
        for (auto& t : tone) t.reset();
        for (auto& b : dcBlock) b = {};
        phase = 0.0;
        mix.primed = false;
        delaySm = -1.0f;
    }

    void soundChanged() noexcept override { reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const bool ring = p.getInt (SD_MODE) == 1;
        const int dir = std::clamp (p.getInt (SD_DIR), 0, 2);
        const double hz = (double) p.get (SD_SHIFT);
        const float fb = std::min (0.92f, p.get (SD_FEEDBACK));
        const float spread = p.get (SD_SPREAD);
        // 1.9: Delay Sync puts every shifted echo on the grid (Free: the Delay knob).
        const double syncBeats = noteBeats (p.getInt (SD_SYNC));
        const float delayTarget = syncBeats > 0.0
            ? std::clamp ((float) (syncBeats * 60.0 / std::max (20.0, ctx.bpm) * sr), 8.0f, (float) loop[0].capacity() - 8.0f)
            : std::max (8.0f, p.get (SD_DELAY) * 0.001f * (float) sr);
        for (auto& t : tone) t.setHz (p.get (SD_TONE), sr);
        mix.setTarget (p.get (SD_MIX), n);
        if (ctx.discontinuity) { phase = 0.0; for (auto& d : loop) d.clear(); for (auto& h : hilbert) h.reset(); }
        if (delaySm < 0.0f) delaySm = delayTarget;
        // Shift direction per channel: Up +1, Down -1, Both: left up, right down.
        const double signL = dir == 1 ? -1.0 : 1.0, signR = dir == 0 ? 1.0 : -1.0;
        const double inc = hz / sr;
        const double rightOffset = ring ? 0.0 : 0.25 * (double) spread;     // Shift: a quarter turn at most
        const double rightRate = ring ? 1.0 + 0.5 * (double) spread : 1.0;   // Ring: up to half again
        const float delayStep = (delayTarget - delaySm) / (float) std::max (1, n);
        for (int i = 0; i < n; ++i)
        {
            delaySm += delayStep;
            float in[2] = { L[i], R[i] };
            float out[2];
            for (int c = 0; c < 2; ++c)
            {
                // The loop: the input plus the delayed, filtered output, shifted again.
                const float back = loop[(size_t) c].readCubic (delaySm);
                const float x = in[c] + fb * back;
                const double ph = c == 0 ? phase : phase * rightRate + rightOffset;
                const double sign = c == 0 ? signL : signR;
                float y;
                if (ring)
                    y = x * (float) std::cos (dsp::kTwoPi * ph);
                else
                {
                    float re, im;
                    hilbert[(size_t) c].process (x, re, im);
                    // One sideband only: with this Hilbert pair, re cos + im sin moves everything up (measured).
                    const double a = dsp::kTwoPi * ph;
                    y = (float) ((double) re * std::cos (a) + sign * (double) im * std::sin (a));
                }
                // A DC blocker and the Tone low-pass in the loop keep the barber pole clean.
                y = dcBlock[(size_t) c].process (y);
                const float looped = tone[(size_t) c].lp (y);
                loop[(size_t) c].push (softClip (looped));
                out[c] = y;
            }
            phase += inc;
            if (phase > 1.0e6) phase -= std::floor (phase);
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + out[0] * wg * kOut;
            R[i] = R[i] * dg + out[1] * wg * kOut;
        }
    }

private:
    static constexpr float kOut = 0.7f;

    /** A gentle limit in the loop, so a high Feedback saturates instead of running away. */
    static float softClip (float x) noexcept
    {
        x = std::clamp (x, -3.0f, 3.0f);
        return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
    }   // the loop's echoes add level; measured back near the input

    /** Two chains of four all-passes, 90 degrees apart from about 20 Hz to 20 kHz
        (Olli Niemitalo's coefficients). */
    struct Hilbert
    {
        void reset() { for (auto& s : a) s = {}; for (auto& s : b) s = {}; bDelay = 0.0f; }
        void process (float x, float& re, float& im) noexcept
        {
            static constexpr float ka[4] = { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f };
            static constexpr float kb[4] = { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
            float ya = x, yb = x;
            // Each all-pass is (c^2 + z^-2) / (1 + c^2 z^-2); the first chain is taken one
            // sample late. Measured: the other sideband 49 dB down at 1 kHz.
            for (int k = 0; k < 4; ++k) { ya = a[(size_t) k].run (ya, ka[k] * ka[k]); yb = b[(size_t) k].run (yb, kb[k] * kb[k]); }
            re = bDelay;   // the first chain, one sample later
            bDelay = ya;
            im = yb;
        }
        struct AllPass
        {
            float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            float run (float x, float c) noexcept
            {
                const float y = c * (x + y2) - x2;
                x2 = x1; x1 = x; y2 = y1; y1 = y;
                return y;
            }
        };
        std::array<AllPass, 4> a, b;
        float bDelay = 0.0f;   // (holds the first chain's last output)
    };

    struct DcBlock
    {
        float x1 = 0, y1 = 0;
        float process (float x) noexcept { const float y = x - x1 + 0.9995f * y1; x1 = x; y1 = y; return y; }
    };

    double sr = 44100.0, phase = 0.0;
    std::array<Hilbert, 2> hilbert;
    std::array<dsp::DelayLine, 2> loop;
    std::array<dsp::OnePole, 2> tone;
    std::array<DcBlock, 2> dcBlock;
    float delaySm = -1.0f;
    dsp::Ramp mix;
};
} // namespace ghost
