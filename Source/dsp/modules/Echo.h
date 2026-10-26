#pragma once
// Echo — tempo-synced delay with digital, tape and ping-pong modes,
// filtered feedback, wow/flutter, input ducking and stereo width.

#include "../Module.h"

namespace ghost
{
class Echo final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        // 1/1 at 40 BPM is 6 s; leave headroom for wow modulation.
        for (auto& d : line) d.allocate ((int) (sr * 6.5));
        duckEnv.set (0.005f, 0.25f, sr);
        reset();
    }
    void reset() override
    {
        for (auto& d : line) d.clear();
        for (auto& f : hp) f.reset();
        for (auto& f : lp) f.reset();
        duckEnv.reset();
        delaySmoothed = -1;
        wowPhase = flutterPhase = 0;
        mix.primed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int mode = p.getInt (EO_MODE);
        const double beats = noteBeats (p.getInt (EO_SYNC));
        const float timeS = beats > 0 ? (float) (beats * 60.0 / ctx.bpm) : p.get (EO_TIME) * 0.001f;
        const float target = std::clamp (timeS * (float) sr, 2.0f, (float) line[0].capacity() - (float) sr * 0.05f);
        const float fb = p.get (EO_FEEDBACK);
        const float wow = p.get (EO_WOW);
        const float duck = p.get (EO_DUCK);
        const float width = p.get (EO_WIDTH);
        for (int c = 0; c < 2; ++c) { hp[c].setHz (p.get (EO_HP), sr); lp[c].setHz (p.get (EO_LP), sr); }
        mix.setTarget (p.get (EO_MIX), n);

        if (delaySmoothed < 0) delaySmoothed = target;
        // Tape glides between times (pitch bend); digital moves quickly.
        const float glide = dsp::timeCoef (mode == 1 ? 0.35f : 0.04f, sr);
        const float wowDepth = mode == 1 ? wow * 0.0025f * (float) sr : wow * 0.0004f * (float) sr;
        const float flutterDepth = mode == 1 ? wow * 0.0003f * (float) sr : 0.0f;
        const float wowInc = 0.6f / (float) sr, flutterInc = 6.7f / (float) sr;

        for (int i = 0; i < n; ++i)
        {
            delaySmoothed = target + (delaySmoothed - target) * glide;
            wowPhase += wowInc;         if (wowPhase >= 1) wowPhase -= 1;
            flutterPhase += flutterInc; if (flutterPhase >= 1) flutterPhase -= 1;
            const float d = delaySmoothed + wowDepth * std::sin (dsp::kTwoPi * wowPhase)
                                          + flutterDepth * std::sin (dsp::kTwoPi * flutterPhase);

            const float inL = L[i], inR = R[i];
            float yL = line[0].readCubic (d);
            float yR = line[1].readCubic (d);

            float fL = lp[0].lp (yL); fL = hp[0].hp (fL);
            float fR = lp[1].lp (yR); fR = hp[1].hp (fR);
            if (mode == 1) { fL = dsp::fastTanh (fL * 1.3f) / 1.3f; fR = dsp::fastTanh (fR * 1.3f) / 1.3f; }
            fL *= fb; fR *= fb;

            if (mode == 2) // ping-pong: mono input enters left, feedback crosses sides
            {
                line[0].push (dsp::sanitize ((inL + inR) * 0.5f + fR));
                line[1].push (dsp::sanitize (fL));
            }
            else
            {
                line[0].push (dsp::sanitize (inL + fL));
                line[1].push (dsp::sanitize (inR + fR));
            }

            // Duck the repeats while the input is loud so they bloom in the gaps.
            const float env = duckEnv.tick (std::max (std::abs (inL), std::abs (inR)));
            const float g = 1.0f - duck * dsp::clamp01 (env * 4.0f);
            const float mid = (yL + yR) * 0.5f, side = (yL - yR) * 0.5f * width;
            yL = (mid + side) * g;
            yR = (mid - side) * g;

            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = inL * dg + yL * wg;
            R[i] = inR * dg + yR * wg;
        }
    }

private:
    double sr = 44100.0;
    dsp::DelayLine line[2];
    dsp::OnePole hp[2], lp[2];
    dsp::Envelope duckEnv;
    dsp::Ramp mix;
    float delaySmoothed = -1, wowPhase = 0, flutterPhase = 0;
};
} // namespace ghost
