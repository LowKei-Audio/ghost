#pragma once
// Phantasm — through-zero flanger plus an asymmetric 6-stage phaser, with
// Pass-Through Motion: a pan / Doppler / high-frequency-loss sweep that moves
// the sound past and through the listener.

#include "../Module.h"

namespace ghost
{
class Phantasm final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& d : flangeWet) d.allocate ((int) (sr * 0.03));
        for (auto& d : flangeDry) d.allocate ((int) (sr * 0.03));
        for (auto& d : doppler) d.allocate ((int) (sr * 0.02));
        glide.prepare (sr);
        reset();
    }
    void reset() override
    {
        for (auto& d : flangeWet) d.clear();
        for (auto& d : flangeDry) d.clear();
        for (auto& d : doppler) d.clear();
        for (auto& ch : ap) for (auto& s : ch) s = 0;
        for (auto& s : lpPass) s.reset();
        fbFlange[0] = fbFlange[1] = fbPhase[0] = fbPhase[1] = 0;
        freePhase = passPhase = 0;
        mix.primed = false;
        glide.reset();
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int mode = p.getInt (PH_MODE);
        const double cpb = lfoCyclesPerBeat (p.getInt (PH_SYNC));
        const float rate = p.get (PH_RATE);
        const float depth = p.get (PH_DEPTH);
        const float fb = p.get (PH_FEEDBACK);
        const float skew = p.get (PH_SKEW);
        const float stereo = p.get (PH_STEREO);
        const float pass = p.get (PH_PASS);
        const float passRate = p.get (PH_PASSRATE);
        mix.setTarget (p.get (PH_MIX), n);
        if (ctx.discontinuity) { freePhase = 0; }
        if (ctx.jumped) glide.arm();

        const double beatsPerSample = ctx.bpm / 60.0 / sr;
        const float centre = 0.0035f * (float) sr; // 3.5 ms: the through-zero point
        const float rise = 0.5f - skew * 0.45f;     // asymmetric LFO: fast rise, slow fall

        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            double cyc;
            if (cpb > 0) cyc = glide.next ((ctx.beatPos + i * beatsPerSample) * cpb);
            else { freePhase += rate / sr; cyc = freePhase; glide.reset(); }
            passPhase += passRate / (float) sr; if (passPhase >= 1) passPhase -= 1;

            float out[2];
            for (int c = 0; c < 2; ++c)
            {
                double ph = cyc + (c ? stereo * 0.5 : 0.0);
                ph -= std::floor (ph);
                const float lfo = std::sin (dsp::kTwoPi * skewPhase ((float) ph, rise));
                const float x = ch[c][i];
                float y = x;

                if (mode != 1) // through-zero flange: wet delay sweeps across the fixed dry delay
                {
                    flangeDry[c].push (y);
                    flangeWet[c].push (dsp::sanitize (y + fbFlange[c] * fb));
                    const float wetD = centre * (1.0f + depth * 0.95f * lfo);
                    const float wet = flangeWet[c].readCubic (std::max (1.0f, wetD));
                    fbFlange[c] = wet;
                    // 0.707 keeps average power through the comb (0.5 would lose ~3 dB).
                    y = 0.7071f * (flangeDry[c].readLinear (centre) + (fb < 0 ? -wet : wet));
                }
                if (mode != 0) // asymmetric phaser: 6 one-pole all-passes swept 200 Hz..6 kHz
                {
                    const float fc = 200.0f * std::pow (30.0f, 0.5f + 0.5f * lfo * depth);
                    const float t = std::tan (dsp::kPi * std::min (fc, (float) sr * 0.45f) / (float) sr);
                    const float a = (t - 1.0f) / (t + 1.0f);
                    float s = y + fbPhase[c] * std::abs (fb) * 0.9f;
                    for (int k = 0; k < 6; ++k)
                    {
                        const float o = a * s + ap[c][k];
                        ap[c][k] = dsp::sanitize (s - a * o);
                        s = o;
                    }
                    fbPhase[c] = s;
                    y = 0.7071f * (y + s);
                }
                out[c] = y;
            }

            if (pass > 0.001f) // the sound walks through you: pan, Doppler and air loss
            {
                const float pos = std::sin (dsp::kTwoPi * passPhase);
                const float vel = std::cos (dsp::kTwoPi * passPhase);
                float gl, gr;
                dsp::panGains (pos * pass, gl, gr);
                const float dd = (4.0f + 2.5f * vel * pass) * 0.001f * (float) sr;
                const float cut = 20000.0f - std::abs (pos) * pass * 15000.0f;
                for (int c = 0; c < 2; ++c)
                {
                    doppler[c].push (out[c]);
                    lpPass[c].setHz (cut, sr);
                    out[c] = lpPass[c].lp (doppler[c].readLinear (dd));
                }
                out[0] *= gl;
                out[1] *= gr;
            }

            // Equal-power: the swept comb is largely decorrelated from the input.
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + out[0] * wg;
            R[i] = R[i] * dg + out[1] * wg;
        }
    }

private:
    static float skewPhase (float ph, float rise) noexcept
    {
        return ph < rise ? ph / rise * 0.5f : 0.5f + (ph - rise) / (1.0f - rise) * 0.5f;
    }

    double sr = 44100.0, freePhase = 0;
    dsp::CycleGlide glide;   // synced position across playhead jumps
    float passPhase = 0;
    dsp::DelayLine flangeWet[2], flangeDry[2], doppler[2];
    float ap[2][6] {};
    float fbFlange[2] {}, fbPhase[2] {};
    dsp::OnePole lpPass[2];
    dsp::Ramp mix;
};
} // namespace ghost
