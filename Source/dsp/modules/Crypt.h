#pragma once
// Crypt — 8-line feedback delay network reverb (Hadamard mixing) with input
// diffusion, pre-delay, damping, low cut, gentle line modulation and width.
// Types change the line lengths and diffusion: Room, Plate, Hall, Chamber.
// 1.9 appends two types with their own character:
//   Spring  two spring tanks (left, right): a feedback delay with a chain of 24
//           all-passes in the loop. The all-passes delay the highs less than the lows,
//           so every pass comes back as a chirp, the drip of a spring; the tank is dark
//           (at most 4.5 kHz) and Movement wobbles the tension.
//   Gated   the 80s drum reverb: a dense, bright tank (4 s) cut off by a gate that the
//           input opens. Decay sets how long the gate holds (0.08 to 1.2 s).
// Switching to or from them crossfades over 40 ms; Room to Chamber are exactly as in 1.8.

#include "../Module.h"

namespace ghost
{
class Crypt final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        const int maxLine = (int) (sr * 0.16); // longest base line * max scales, with headroom
        for (auto& l : lines) l.allocate (maxLine);
        for (auto& sp : springs) sp.line.allocate ((int) (sr * 0.09));   // 1.9
        for (auto& ch : diff) for (auto& a : ch) a.allocate ((int) (sr * 0.03));
        pre.allocate ((int) (sr * 0.26));
        reset();
    }
    void reset() override
    {
        for (auto& l : lines) l.clear();
        for (auto& ch : diff) for (auto& a : ch) a.clear();
        for (auto& d : damp) d.reset();
        for (auto& h : lowCut) h.reset();
        pre.clear();
        scaleSmoothed = t60Smoothed = preSmoothed = diffSmoothed = -1;
        gainsPrimed = lensPrimed = false;
        modPhase = 0;
        mix.primed = false;
        for (auto& sp : springs) sp.reset();
        springAmt = gateAmt = 0.0f; gateEnv = gateOpen = 0.0f; gateHold = 0;
        typePrimed = false;
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int type = p.getInt (CR_TYPE);
        // (Spring keeps the tank of a Room underneath, heard only while it crossfades.)
        static const float typeScale[] = { 0.42f, 0.68f, 1.0f, 0.8f, 0.42f, 0.62f };
        static const float typeDiffusion[] = { 0.62f, 0.75f, 0.65f, 0.7f, 0.62f, 0.78f };
        static const float typeBright[] = { 1.0f, 1.35f, 0.9f, 1.05f, 1.0f, 1.3f };
        const bool spring = type == 4, gated = type == 5;
        if (! typePrimed) { springAmt = spring ? 1.0f : 0.0f; gateAmt = gated ? 1.0f : 0.0f; typePrimed = true; }
        const float targetScale = typeScale[std::clamp (type, 0, 5)] * (0.55f + p.get (CR_SIZE) * 1.05f);
        if (scaleSmoothed < 0) scaleSmoothed = targetScale;
        scaleSmoothed += (targetScale - scaleSmoothed) * 0.05f; // per chunk glide

        static const float baseMs[kLines] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.4f, 73.1f };
        // Decay glides like Size, and each line's feedback gain ramps across the chunk.
        // A gain that stepped (a Decay change, a preset load) put a step into the tank,
        // which came back out of every line as a click tens of ms later.
        // Gated: Decay is the gate's hold; the tank itself always rings 4 s.
        const float t60Target = gated ? 4.0f : p.get (CR_DECAY);
        if (t60Smoothed < 0) t60Smoothed = t60Target;
        t60Smoothed += (t60Target - t60Smoothed) * 0.05f;
        const float t60 = t60Smoothed;
        const float modMs = p.get (CR_MOD) * 0.8f;
        // Line lengths move per sample from last chunk's to this chunk's: a length that
        // stepped once a chunk (Size or Type changing) made the taps jump ~50 samples
        // at a time, a burst of small clicks.
        float len[kLines], lenStep[kLines], gainStep[kLines];
        for (int l = 0; l < kLines; ++l)
        {
            len[l] = baseMs[l] * 0.001f * scaleSmoothed * (float) sr;
            if (! lensPrimed) lineLen[l] = len[l];
            lenStep[l] = (len[l] - lineLen[l]) / (float) std::max (1, n);
            const float target = std::pow (10.0f, -3.0f * len[l] / (t60 * (float) sr));
            if (! gainsPrimed) gain[l] = target;
            gainStep[l] = (target - gain[l]) / (float) std::max (1, n);
        }
        gainsPrimed = true;
        const float dampHz = (1500.0f + 17000.0f * (1.0f - p.get (CR_DAMP)) * (1.0f - p.get (CR_DAMP))) * typeBright[std::clamp (type, 0, 5)];
        for (auto& d : damp) d.setHz (dampHz, sr);
        lowCut[0].setHz (p.get (CR_LOWCUT), sr); lowCut[1].setHz (p.get (CR_LOWCUT), sr);
        // Diffusion glides with the type change too: an allpass gain that jumps while
        // the diffusers still ring puts a step into the tank, heard tens of ms later.
        const float gTarget = typeDiffusion[std::clamp (type, 0, 5)];
        if (diffSmoothed < 0) diffSmoothed = gTarget;
        diffSmoothed += (gTarget - diffSmoothed) * 0.05f;
        const float g = diffSmoothed;
        static const float diffMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
        float diffStep[2][4];
        for (int c = 0; c < 2; ++c)
            for (int a = 0; a < 4; ++a)
            {
                diff[c][a].g = g;
                const float target = std::max (1.0f, diffMs[a] * (c ? 1.07f : 1.0f) * 0.001f * (float) sr * std::min (1.0f, scaleSmoothed));
                if (! lensPrimed) diffLen[c][a] = target;
                diffStep[c][a] = (target - diffLen[c][a]) / (float) std::max (1, n);
            }
        lensPrimed = true;
        // Pre-delay glides too: a tap that jumped landed on older audio, a step into the tank.
        const float preTarget = std::max (1.0f, p.get (CR_PREDELAY) * 0.001f * (float) sr);
        if (preSmoothed < 0) preSmoothed = preTarget;
        const float preCoef = dsp::timeCoef (0.05f, sr);
        const float width = p.get (CR_WIDTH);
        mix.setTarget (p.get (CR_MIX), n);
        const float modInc = 0.43f / (float) sr;

        // 1.9: Spring and Gated settings for this chunk.
        const bool springRun = spring || springAmt > 0.0f, gateRun = gated || gateAmt > 0.0f;
        const float xfStep = 1.0f / (0.04f * (float) sr);
        if (springRun)
        {
            const float springT60 = std::max (0.2f, p.get (CR_DECAY));
            const float dampS = 1.0f - p.get (CR_DAMP);
            for (int c = 0; c < 2; ++c)
            {
                auto& sp = springs[(size_t) c];
                const float target = (0.026f + 0.034f * p.get (CR_SIZE)) * (c ? 1.13f : 1.0f) * (float) sr;
                if (sp.len <= 0.0f) sp.len = target;
                sp.lenStep = (target - sp.len) / (float) std::max (1, n);
                sp.gain = std::pow (10.0f, -3.0f * target / (springT60 * (float) sr));
                sp.damp.setHz (1200.0f + 3300.0f * dampS * dampS, sr);
                sp.post.setHz (2500.0f + 3000.0f * dampS, sr);
                sp.lowCut.setHz (std::max (60.0f, p.get (CR_LOWCUT)), sr);
            }
        }
        const float holdS = std::clamp (0.04f + 0.06f * p.get (CR_DECAY), 0.08f, 1.2f);
        const int holdSamples = (int) (holdS * (float) sr);
        const float gateAtt = 1.0f / (0.002f * (float) sr), gateRel = 1.0f / (0.012f * (float) sr);
        const float detCoef = dsp::timeCoef (0.03f, sr);

        // 1.9: the loop twice over, with and without the Spring and Gated code, so Room to
        // Chamber run exactly the 1.8 loop, with no new branches in it.
        const auto run = [&] (auto extraTag)
        {
        constexpr bool Extra = decltype (extraTag)::value;
        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            pre.push ((inL + inR) * 0.5f);
            preSmoothed = preTarget + (preSmoothed - preTarget) * preCoef;
            // Keep the stereo image going in: L feeds even lines, R odd lines.
            const float preOut = pre.readLinear (preSmoothed);
            float xl = lowCut[0].hp (preOut + (inL - inR) * 0.25f);
            float xr = lowCut[1].hp (preOut - (inL - inR) * 0.25f);
            for (int a = 0; a < 4; ++a)
            {
                diffLen[0][a] += diffStep[0][a]; diffLen[1][a] += diffStep[1][a];
                xl = diff[0][a].tickFrac (xl, diffLen[0][a]);
                xr = diff[1][a].tickFrac (xr, diffLen[1][a]);
            }

            modPhase += modInc; if (modPhase >= 1) modPhase -= 1;
            const float mod = modMs * 0.001f * (float) sr;
            float y[kLines];
            for (int l = 0; l < kLines; ++l)
            {
                lineLen[l] += lenStep[l];
                float d = lineLen[l];
                if (l == 0) d += mod * std::sin (dsp::kTwoPi * modPhase);
                if (l == 5) d += mod * std::sin (dsp::kTwoPi * (modPhase * 1.37f + 0.3f));
                y[l] = damp[l].lp (lines[l].readLinear (d));
            }

            // 8-point fast Hadamard transform, normalised.
            float h[kLines];
            for (int l = 0; l < kLines; ++l) h[l] = y[l];
            for (int s = 1; s < kLines; s <<= 1)
                for (int b = 0; b < kLines; b += s << 1)
                    for (int k = b; k < b + s; ++k)
                    {
                        const float u = h[k], v = h[k + s];
                        h[k] = u + v; h[k + s] = u - v;
                    }
            for (int l = 0; l < kLines; ++l)
            {
                gain[l] += gainStep[l];
                lines[l].push (dsp::sanitize (h[l] * 0.35355339f * gain[l] + ((l & 1) ? xr : xl)));
            }

            // Output taps, scaled for roughly unity loudness (measured).
            float wl = (y[0] - y[1] + y[2] - y[3] + y[4] - y[5] + y[6] - y[7]) * 0.185f;
            float wr = (y[0] + y[1] - y[2] - y[3] + y[4] + y[5] - y[6] - y[7]) * 0.185f;
            if constexpr (Extra) if (springRun)
            {
                // Two springs: each pass through the all-pass chain smears the highs ahead
                // of the lows, the chirp that makes a spring sound like one.
                springAmt = std::clamp (springAmt + (spring ? xfStep : -xfStep), 0.0f, 1.0f);
                const float wob = p.get (CR_MOD) * 0.0006f * (float) sr * std::sin (dsp::kTwoPi * (modPhase * 2.6f));
                float out[2];
                for (int c = 0; c < 2; ++c)
                {
                    auto& sp = springs[(size_t) c];
                    sp.len += sp.lenStep;
                    float x = sp.lowCut.hp ((c ? xr : xl) * 0.5f) + sp.fb;
                    for (auto& ap : sp.chain) x = ap.tick (x);
                    sp.line.push (dsp::sanitize (x));
                    const float y = sp.damp.lp (sp.line.readLinear (sp.len + (c ? -wob : wob)));
                    sp.fb = dsp::fastTanh (y * sp.gain);
                    out[c] = sp.post.lp (y);   // a second pole: a spring's top falls away steeply
                }
                const float sl = out[0] * kSpringOut, sr2 = out[1] * kSpringOut;
                wl += (sl - wl) * springAmt;
                wr += (sr2 - wr) * springAmt;
            }
            if constexpr (Extra) if (gateRun)
            {
                // The gate opens on the input (above -32 dB), holds, then shuts in 12 ms.
                gateAmt = std::clamp (gateAmt + (gated ? xfStep : -xfStep), 0.0f, 1.0f);
                const float lvl = std::max (std::abs (inL), std::abs (inR));
                gateEnv = std::max (lvl, gateEnv * detCoef);
                if (gateEnv > 0.025f) gateHold = holdSamples;
                else if (gateHold > 0) --gateHold;
                gateOpen = gateHold > 0 ? std::min (1.0f, gateOpen + gateAtt) : std::max (0.0f, gateOpen - gateRel);
                const float g = 1.0f - gateAmt * (1.0f - gateOpen * gateOpen * (3.0f - 2.0f * gateOpen)) ;
                wl *= g;   // (the dense 4 s tank is already a little louder than a Room: measured +2 dB)
                wr *= g;
            }
            const float mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * width;
            wl = mid + side; wr = mid - side;

            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = inL * dg + wl * wg;
            R[i] = inR * dg + wr * wg;
        }
        };
        if (springRun || gateRun) run (std::true_type {}); else run (std::false_type {});
    }

private:
    static constexpr int kLines = 8;
    double sr = 44100.0;
    dsp::DelayLine lines[kLines], pre;
    dsp::Allpass diff[2][4];
    dsp::OnePole damp[kLines], lowCut[2];
    dsp::Ramp mix;
    float scaleSmoothed = -1, t60Smoothed = -1, preSmoothed = -1, diffSmoothed = -1, modPhase = 0;
    float gain[kLines] {}, lineLen[kLines] {}, diffLen[2][4] {};
    bool gainsPrimed = false, lensPrimed = false;

    // 1.9: Spring and Gated.
    static constexpr float kSpringOut = 1.8f;   // measured: a Spring sits level with a Room
    struct Ap1
    {
        float a = -0.62f, x1 = 0, y1 = 0;   // first order: y = a x + x1 - a y1
        float tick (float x) noexcept { const float y = a * x + x1 - a * y1; x1 = x; y1 = dsp::sanitize (y); return y; }
    };
    struct Spring
    {
        dsp::DelayLine line;
        std::array<Ap1, 24> chain {};
        dsp::OnePole damp, lowCut, post;
        float len = -1.0f, lenStep = 0.0f, gain = 0.0f, fb = 0.0f;
        void reset() noexcept { line.clear(); for (auto& a : chain) a.x1 = a.y1 = 0; damp.reset(); lowCut.reset(); post.reset(); len = -1.0f; fb = 0.0f; }
    };
    std::array<Spring, 2> springs;
    float springAmt = 0, gateAmt = 0, gateEnv = 0, gateOpen = 0;
    int gateHold = 0;
    bool typePrimed = false;
};
} // namespace ghost
