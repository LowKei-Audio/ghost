#pragma once
// Pulse — tempo-synced tremolo, auto-pan and 16-step trance gate.

#include "../Module.h"

namespace ghost
{
class Pulse final : public Module
{
public:
    void prepare (double sampleRate, int) override { sr = sampleRate; glide.prepare (sr); reset(); }
    void reset() override { freePhase = 0; gainL = gainR = 1; mix.primed = false; glide.reset(); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int mode = p.getInt (PU_MODE);
        const double stepBeats = noteBeats (p.getInt (PU_SYNC));
        const float rate = p.get (PU_RATE);
        const float depth = p.get (PU_DEPTH);
        const int shapeType = p.getInt (PU_SHAPE);
        const uint16_t pattern = patterns[std::clamp (p.getInt (PU_PATTERN), 0, 7)];
        const float smooth = dsp::timeCoef (0.0005f + p.get (PU_SMOOTH) * 0.03f, sr);
        const float stereo = p.get (PU_PHASE) * 0.5f;
        mix.setTarget (p.get (PU_MIX), n);
        const double beatsPerSample = ctx.bpm / 60.0 / sr;

        if (ctx.discontinuity) freePhase = 0;
        if (ctx.jumped) glide.arm();

        for (int i = 0; i < n; ++i)
        {
            // Cycle position: synced to the timeline, or free-running.
            double cycles;
            if (stepBeats > 0) cycles = glide.next ((ctx.beatPos + i * beatsPerSample) / stepBeats);
            else { freePhase += rate / sr; cycles = freePhase; glide.reset(); }
            const double phL = cycles - std::floor (cycles);
            double phR = phL + stereo; phR -= std::floor (phR);

            float tl, tr;
            if (mode == 2) // gate: one pattern bit per step, 16 steps per cycle of the pattern
            {
                const auto stepL = (int64_t) std::floor (cycles);
                const auto stepR = (int64_t) std::floor (cycles + stereo * 16.0);
                tl = bit (pattern, stepL) ? 1.0f : 1.0f - depth;
                tr = bit (pattern, stepR) ? 1.0f : 1.0f - depth;
            }
            else if (mode == 1) // auto-pan
            {
                const float pan = (shape (shapeType, (float) phL) * 2.0f - 1.0f) * depth;
                dsp::panGains (pan, tl, tr); // unity in the centre
            }
            else // tremolo
            {
                tl = 1.0f - depth * (1.0f - shape (shapeType, (float) phL));
                tr = 1.0f - depth * (1.0f - shape (shapeType, (float) phR));
            }
            gainL = tl + (gainL - tl) * smooth;
            gainR = tr + (gainR - tr) * smooth;

            const float m = mix.next();
            L[i] += (L[i] * gainL - L[i]) * m;
            R[i] += (R[i] * gainR - R[i]) * m;
        }
    }

private:
    static bool bit (uint16_t pat, int64_t step) noexcept { return ((pat >> (15 - (int) (step & 15))) & 1) != 0; }

    static float shape (int type, float ph) noexcept
    {
        switch (type)
        {
            case 1:  return ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f;
            case 2:  return ph < 0.5f ? 1.0f : 0.0f;
            case 3:  return ph;
            case 4:  return 1.0f - ph;
            default: return 0.5f - 0.5f * std::cos (dsp::kTwoPi * ph);
        }
    }

    // Straight, Offbeat, Gallop, Stutter, Trance A, Trance B, Broken, Sparse
    static constexpr uint16_t patterns[8] = { 0b1010101010101010, 0b0101010101010101, 0b1011101110111011,
                                              0b1110100011101100, 0b1101101101101101, 0b1011011011011010,
                                              0b1001001001101001, 0b1000001000001001 };
    double sr = 44100.0, freePhase = 0;
    dsp::CycleGlide glide;   // synced position across playhead jumps
    float gainL = 1, gainR = 1;
    dsp::Ramp mix;
};
} // namespace ghost
