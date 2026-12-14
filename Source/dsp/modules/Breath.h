#pragma once
// Breath — sidechain-style volume pump. Source Beat (the default) locks the pump to
// the beat, with no sidechain needed, so it works in every host. Source Key (1.2)
// ducks from the Key input instead: a real sidechain pump. With no Key routed, Key
// falls back to the beat.

#include "../Module.h"

namespace ghost
{
class Breath final : public Module
{
public:
    void prepare (double sampleRate, int) override { sr = sampleRate; glide.prepare (sr); reset(); }
    void reset() override { mix.primed = false; glide.reset(); keyEnv = 0.0f; }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        static const double periods[] = { 1.0, 2.0, 4.0, 8.0 };
        const double period = periods[std::clamp (p.getInt (BR_SYNC), 0, 3)];
        const float depth = p.get (BR_DEPTH);
        const float duckLen = 0.003f + (1.0f - p.get (BR_ATTACK)) * 0.08f; // fraction of the period
        const float recLen = 0.12f + p.get (BR_RELEASE) * 0.8f;
        const double offset = p.get (BR_OFFSET);
        mix.setTarget (p.get (BR_MIX), n);
        const double beatsPerSample = ctx.bpm / 60.0 / sr;
        if (ctx.jumped) glide.arm();

        if (p.getInt (BR_SOURCE) == 1 && ctx.keyPeak != nullptr)
        {
            // Key: duck by the Key's level. Duck Speed sets the attack (30 ms .. 1 ms),
            // Recovery the release (60 ms .. 1.2 s). -40 dBFS on the Key starts the duck,
            // -6 dBFS gives the full Depth.
            const float att = dsp::timeCoef (0.001f + (1.0f - p.get (BR_ATTACK)) * 0.029f, sr);
            const float rel = dsp::timeCoef (0.06f + p.get (BR_RELEASE) * 1.14f, sr);
            for (int i = 0; i < n; ++i)
            {
                const float k = ctx.keyPeak[i];
                keyEnv = dsp::sanitize (k > keyEnv ? k + (keyEnv - k) * att : k + (keyEnv - k) * rel);
                const float amount = dsp::clamp01 ((dsp::gainToDb (keyEnv) + 40.0f) / 34.0f);
                const float g = 1.0f - depth * amount;
                const float m = mix.next();
                L[i] += (L[i] * g - L[i]) * m;
                R[i] += (R[i] * g - R[i]) * m;
            }
            return;
        }

        for (int i = 0; i < n; ++i)
        {
            double ph = glide.next ((ctx.beatPos + i * beatsPerSample) / period) + offset;
            ph -= std::floor (ph);
            const float x = (float) ph;
            float g;
            if (x < duckLen)
                g = 1.0f - depth * (x / duckLen);
            else if (x < duckLen + recLen)
            {
                const float t = (x - duckLen) / recLen;
                const float s = t * t * (3.0f - 2.0f * t); // smoothstep recovery
                g = 1.0f - depth * (1.0f - s);
            }
            else
                g = 1.0f;
            const float m = mix.next();
            L[i] += (L[i] * g - L[i]) * m;
            R[i] += (R[i] * g - R[i]) * m;
        }
    }

private:
    double sr = 44100.0;
    dsp::CycleGlide glide;   // synced position across playhead jumps
    dsp::Ramp mix;
    float keyEnv = 0.0f;
};
} // namespace ghost
