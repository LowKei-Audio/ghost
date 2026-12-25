#pragma once
// Ascension (1.9) — a shimmer reverb: the tail rises as it rings.
//
// An 8-line feedback delay network (as Crypt: Hadamard mixing, input diffusion,
// damping) with a pitch shifter in the loop. The tank's output is shifted by the
// Interval (an octave, a fifth, a fourth, two octaves, an octave and a fifth, or an
// octave down) and fed back in, so each pass climbs again: a reverb that blooms into a
// choir above the sound. Shimmer sets how much is shifted back in, Decay how long the
// tank rings, Darken how quickly the climbing voices dull.
//   Freeze  the tank holds forever (no decay, no new input, no new shimmer): a pad
//           made of the last moment. It eases in and out over 50 ms.
// The shifter is two crossfaded delay taps per channel (80 ms Hann windows). No latency.

#include "../Module.h"

namespace ghost
{
class Ascension final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& l : lines) l.allocate ((int) (sr * 0.2));
        for (auto& ch : diff) for (auto& a : ch) a.allocate ((int) (sr * 0.03));
        pre.allocate ((int) (sr * 0.26));
        for (auto& s : shift) s.buf.allocate ((int) (sr * 0.2));
        window = (float) (0.08 * sr);
        reset();
    }

    void reset() override
    {
        for (auto& l : lines) l.clear();
        for (auto& ch : diff) for (auto& a : ch) a.clear();
        for (auto& d : damp) d.reset();
        for (auto& d : shimTone) d.reset();
        for (auto& h : lowCut) h.reset();
        for (auto& s : shift) { s.buf.clear(); s.phase = 0.0f; s.dc = {}; }
        pre.clear();
        scaleSm = preSm = -1.0f;
        gainsPrimed = lensPrimed = false;
        modPhase = 0.0f;
        freezeAmt = 0.0f;
        shimBack[0] = shimBack[1] = 0.0f;
        mix.primed = false;
    }

    void soundChanged() noexcept override { reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        if (ctx.discontinuity) reset();
        static const float kRatio[] = { 2.0f, 1.5f, 1.33484f, 4.0f, 3.0f, 0.5f };
        const float ratio = kRatio[std::clamp (p.getInt (AS_INTERVAL), 0, 5)];
        const bool freeze = p.getInt (AS_FREEZE) == 1;
        const float shimmer = p.get (AS_SHIMMER);
        const float dark = p.get (AS_DARK);
        const float targetScale = 0.6f + p.get (AS_SIZE) * 1.0f;
        if (scaleSm < 0.0f) scaleSm = targetScale;
        scaleSm += (targetScale - scaleSm) * 0.05f;
        const float t60 = p.get (AS_DECAY);
        const float modDepth = p.get (AS_MOD) * 0.0012f * (float) sr;

        static const float baseMs[kLines] = { 31.3f, 37.9f, 43.1f, 47.7f, 56.3f, 61.9f, 71.3f, 79.1f };
        float lenStep[kLines], gainStep[kLines];
        const float freezeStep = 1.0f / (0.05f * (float) sr) * (float) n;
        freezeAmt = std::clamp (freezeAmt + (freeze ? freezeStep : -freezeStep), 0.0f, 1.0f);
        for (int l = 0; l < kLines; ++l)
        {
            const float len = baseMs[l] * 0.001f * scaleSm * (float) sr;
            if (! lensPrimed) lineLen[l] = len;
            lenStep[l] = (len - lineLen[l]) / (float) std::max (1, n);
            // Frozen: the gain goes to 1 (the energy circulates for ever).
            const float g = std::pow (10.0f, -3.0f * len / (t60 * (float) sr));
            const float target = g + (1.0f - g) * freezeAmt;
            if (! gainsPrimed) gain[l] = target;
            gainStep[l] = (target - gain[l]) / (float) std::max (1, n);
        }
        gainsPrimed = lensPrimed = true;
        // Darken: the tank's damping and the shimmer's own low-pass.
        const float dampHz = 16000.0f * std::pow (0.16f, dark);
        for (auto& d : damp) d.setHz (dampHz, sr);
        for (auto& d : shimTone) d.setHz (std::max (900.0f, dampHz * 0.7f), sr);
        lowCut[0].setHz (120.0f, sr); lowCut[1].setHz (120.0f, sr);
        static const float diffMs[4] = { 4.3f, 3.1f, 11.9f, 8.7f };
        for (int c = 0; c < 2; ++c)
            for (int a = 0; a < 4; ++a)
            {
                diff[c][a].g = 0.7f;
                diff[c][a].len = std::max (1, (int) (diffMs[a] * (c ? 1.07f : 1.0f) * 0.001f * (float) sr));
            }
        const float preTarget = std::max (1.0f, p.get (AS_PREDELAY) * 0.001f * (float) sr);
        if (preSm < 0.0f) preSm = preTarget;
        const float preCoef = dsp::timeCoef (0.05f, sr);
        mix.setTarget (p.get (AS_MIX), n);
        // The shifted part fed back: at most 0.55 of the tank's output, none while frozen.
        const float shimAmt = 0.55f * shimmer * shimmer * (1.0f - freezeAmt);
        const float inGain = 1.0f - freezeAmt;
        const float phaseInc = (1.0f - ratio) / window;
        const float modInc = 0.31f / (float) sr;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            pre.push ((inL + inR) * 0.5f * inGain);
            preSm = preTarget + (preSm - preTarget) * preCoef;
            const float preOut = pre.readLinear (preSm);
            const float side = (inL - inR) * 0.25f * inGain;
            float xl = lowCut[0].hp (preOut + side + shimBack[0]);
            float xr = lowCut[1].hp (preOut - side + shimBack[1]);
            for (int a = 0; a < 4; ++a) { xl = diff[0][a].tick (xl); xr = diff[1][a].tick (xr); }

            modPhase += modInc; if (modPhase >= 1.0f) modPhase -= 1.0f;
            float y[kLines];
            for (int l = 0; l < kLines; ++l)
            {
                lineLen[l] += lenStep[l];
                float d = lineLen[l];
                if (l == 1) d += modDepth * std::sin (dsp::kTwoPi * modPhase);
                if (l == 6) d += modDepth * std::sin (dsp::kTwoPi * (modPhase * 1.41f + 0.4f));
                y[l] = damp[l].lp (lines[l].readLinear (d));
            }
            float h[kLines];
            for (int l = 0; l < kLines; ++l) h[l] = y[l];
            for (int st = 1; st < kLines; st <<= 1)
                for (int b = 0; b < kLines; b += st << 1)
                    for (int k = b; k < b + st; ++k) { const float u = h[k], v = h[k + st]; h[k] = u + v; h[k + st] = u - v; }
            for (int l = 0; l < kLines; ++l)
            {
                gain[l] += gainStep[l];
                lines[l].push (dsp::sanitize (h[l] * 0.35355339f * gain[l] + ((l & 1) ? xr : xl)));
            }
            float wl = (y[0] - y[1] + y[2] - y[3] + y[4] - y[5] + y[6] - y[7]) * 0.17f;
            float wr = (y[0] + y[1] - y[2] - y[3] + y[4] + y[5] - y[6] - y[7]) * 0.17f;

            // The shifter: the tank's output read back through two sliding taps.
            const float out[2] = { wl, wr };
            for (int c = 0; c < 2; ++c)
            {
                auto& s = shift[(size_t) c];
                s.buf.push (out[c]);
                s.phase += phaseInc;
                s.phase -= std::floor (s.phase);
                const float p2 = s.phase + 0.5f - std::floor (s.phase + 0.5f);
                const float g1 = std::sin (3.14159265f * s.phase), g2 = std::sin (3.14159265f * p2);
                const float v = s.buf.readLinear (16.0f + s.phase * window) * g1 * g1 + s.buf.readLinear (16.0f + p2 * window) * g2 * g2;
                const float toned = shimTone[c].lp (s.dc.tick (v));
                shimBack[c] = dsp::fastTanh (toned * shimAmt * 1.6f) * 0.625f;
            }

            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = inL * dg + wl * kOut * wg;
            R[i] = inR * dg + wr * kOut * wg;
        }
        for (auto& s : shimBack) s = dsp::sanitize (s);
    }

private:
    static constexpr int kLines = 8;
    static constexpr float kOut = 1.0f;   // measured against the reference material
    struct DcBlock { float x1 = 0, y1 = 0; float tick (float x) noexcept { const float y = x - x1 + 0.995f * y1; x1 = x; y1 = dsp::sanitize (y); return y; } };
    struct Shifter { dsp::DelayLine buf; float phase = 0.0f; DcBlock dc; };
    double sr = 44100.0;
    dsp::DelayLine lines[kLines], pre;
    dsp::Allpass diff[2][4];
    dsp::OnePole damp[kLines], shimTone[2], lowCut[2];
    std::array<Shifter, 2> shift;
    dsp::Ramp mix;
    float window = 3840.0f, scaleSm = -1.0f, preSm = -1.0f, modPhase = 0.0f, freezeAmt = 0.0f;
    float gain[kLines] {}, lineLen[kLines] {}, shimBack[2] {};
    bool gainsPrimed = false, lensPrimed = false;
};
} // namespace ghost
