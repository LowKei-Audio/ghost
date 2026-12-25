#pragma once
// Vortex (1.10) — a rotary speaker cabinet: a horn and a drum, each spinning.
//
// The input (its mid, as the real cabinet is fed one channel) goes through the
// preamp (Drive: a soft tanh, unity for quiet sounds) and is split at 800 Hz by a
// Linkwitz-Riley crossover: the highs to the horn, the lows to the drum. Each rotor
// is a delay line read by two microphones (left and right, Mic Spread apart): as the
// rotor turns, its distance to each mic swings (Doppler, the pitch wobble), and it
// gets louder and brighter as it points at the mic.
//   Speed    Slow (horn 0.83 Hz, drum 0.67 Hz), Fast (6.8 Hz, 5.9 Hz) or Brake (stopped).
//            The rotors speed up and slow down like the real motors: the light horn in
//            about 0.3-1.5 s, the heavy drum in 1.2-5 s (Inertia), slowing a little
//            slower than speeding. The phase never jumps, so a change never clicks.
//   Horn / Drum  -1 the horn alone, +1 the drum alone.
// A timeline restart starts both rotors at the front at the current Speed, so a
// bounce is the same every time. No latency (the rotors sit 2 ms back).

#include "../Module.h"

namespace ghost
{
class Vortex final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        horn.allocate ((int) (sr * 0.01) + 64);
        drum.allocate ((int) (sr * 0.01) + 64);
        lp1.set (800.0, sr, false); lp2.set (800.0, sr, false);
        hp1.set (800.0, sr, true);  hp2.set (800.0, sr, true);
        for (auto& t : tone) t.setHz (2500.0f, sr);
        reset();
    }

    void reset() override
    {
        horn.clear(); drum.clear();
        lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset();
        for (auto& t : tone) t.reset();
        phaseH = phaseD = 0.0;
        rateH = rateD = -1.0;   // set to the Speed's rates on the next chunk
        mix.primed = false;
    }

    void soundChanged() noexcept override { reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        if (ctx.discontinuity) reset();
        static const double kHorn[] = { 0.83, 6.8, 0.0 }, kDrum[] = { 0.67, 5.9, 0.0 };
        const int speed = std::clamp (p.getInt (VX_SPEED), 0, 2);
        const double targetH = kHorn[speed], targetD = kDrum[speed];
        if (rateH < 0.0) { rateH = targetH; rateD = targetD; }
        const double inertia = p.get (VX_INERTIA);
        const double tauH = (0.3 + 1.2 * inertia) * (targetH < rateH ? 1.4 : 1.0);
        const double tauD = (1.2 + 3.8 * inertia) * (targetD < rateD ? 1.4 : 1.0);
        const double kH = 1.0 - std::exp (-1.0 / (tauH * sr)), kD = 1.0 - std::exp (-1.0 / (tauD * sr));

        const float drive = p.get (VX_DRIVE);
        const float g = 1.0f + 5.0f * drive;
        const float bal = p.get (VX_BALANCE);
        const float gH = std::sqrt (1.0f - bal), gD = std::sqrt (1.0f + bal);   // 1 and 1 at the centre
        const float dop = p.get (VX_DOPPLER);
        const float depthH = dop * 0.00085f * (float) sr, depthD = dop * 0.0003f * (float) sr;
        const float base = 0.002f * (float) sr;
        const float spread = p.get (VX_SPREAD) * 1.5707963f;   // each mic up to 90 degrees off the front
        mix.setTarget (p.get (VX_MIX), n);

        for (int i = 0; i < n; ++i)
        {
            rateH += (targetH - rateH) * kH;
            rateD += (targetD - rateD) * kD;
            phaseH += rateH / sr; phaseH -= std::floor (phaseH);
            phaseD += rateD / sr; phaseD -= std::floor (phaseD);

            const float m = 0.5f * (L[i] + R[i]);
            const float x = std::tanh (m * g) / g;
            horn.push (hp2.tick (hp1.tick (x)));
            drum.push (lp2.tick (lp1.tick (x)));

            const float aH = (float) (phaseH * 6.283185307179586), aD = (float) (phaseD * 6.283185307179586);
            float out[2];
            for (int c = 0; c < 2; ++c)
            {
                const float mic = c == 0 ? -spread : spread;
                const float ch = std::cos (aH - mic), cd = std::cos (aD - mic);
                // The horn: nearer when pointing at the mic (less delay), louder and brighter.
                const float h = horn.readLinear (base + depthH * 0.5f * (1.0f - ch));
                const float hb = tone[(size_t) c].lp (h);
                const float facing = 0.5f + 0.5f * ch;
                const float hornOut = (hb + (h - hb) * facing) * (0.6f + 0.4f * facing);
                const float d = drum.readLinear (base + depthD * 0.5f * (1.0f - cd));
                const float drumOut = d * (0.75f + 0.25f * cd);
                out[c] = (hornOut * gH + drumOut * gD) * kOut;
            }
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + out[0] * wg;
            R[i] = R[i] * dg + out[1] * wg;
        }
        lp1.flush(); lp2.flush(); hp1.flush(); hp2.flush();
    }

    /** For the panel: how fast the horn turns now (Hz), as the rotors speed up or slow down. */
    float hornRate() const noexcept { return (float) std::max (0.0, rateH); }

private:
    static constexpr float kOut = 1.45f;  // measured: the cabinet sits level with the input (-3.3 dB at 1)

    struct Sos   // a Butterworth section, transposed direct form II
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float tick (float x) noexcept { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() noexcept { z1 = z2 = 0; }
        void flush() noexcept { z1 = dsp::sanitize (z1); z2 = dsp::sanitize (z2); }
        void set (double hz, double sr, bool high) noexcept
        {
            const double w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w), alpha = std::sin (w) / (2.0 * 0.70710678118654752);
            const double a0 = 1.0 + alpha, k = high ? (1.0 + c) * 0.5 : (1.0 - c) * 0.5;
            b0 = (float) (k / a0); b1 = (float) ((high ? -2.0 : 2.0) * k / a0); b2 = b0;
            a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - alpha) / a0);
        }
    };

    double sr = 44100.0, phaseH = 0.0, phaseD = 0.0, rateH = -1.0, rateD = -1.0;
    dsp::DelayLine horn, drum;
    Sos lp1, lp2, hp1, hp2;
    std::array<dsp::OnePole, 2> tone {};   // the horn turned away: duller
    dsp::Ramp mix;
};
} // namespace ghost
