#pragma once
// Performance effects on the final output (hold to engage):
//   Rewind     — replays the last 1/2, 1 or 2 beats backwards, looping while held.
//   Spirit Box — stepped band-pass radio scan with static, synced to the beat.
//   Banish     — sucks the tail out with a reverse swell over one beat, then cuts
//                to silence until released (a drop transition).
// (Possess Throw and Grave Grab live in the parameter bank and Ectoplasm.)

#include "DspUtils.h"
#include "Rng.h"

namespace ghost
{
class SpecialFx
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        ringSize = 1;
        while (ringSize < (int) (sr * 4.5)) ringSize <<= 1;
        ringL.assign ((size_t) ringSize, 0.0f);
        ringR.assign ((size_t) ringSize, 0.0f);
        fadeStep = 1.0f / (float) (0.01 * sr);
        reset();
    }
    void reset()
    {
        std::fill (ringL.begin(), ringL.end(), 0.0f);
        std::fill (ringR.begin(), ringR.end(), 0.0f);
        w = 0;
        rewindMix = spiritMix = banishMix = 0;
        rewindActive = banishActive = false;
        for (auto& f : bp) f.reset();
    }

    struct Controls
    {
        bool rewind = false, spirit = false, banish = false;
        int rewindLen = 1;    // 0 = 1/2 beat, 1 = 1 beat, 2 = 2 beats
        int spiritRate = 1;   // 0 = 1/8, 1 = 1/16, 2 = 1/32
        double bpm = 120, beatPos = 0;
        int64_t samplePos = 0;
        uint32_t seed = 1;
    };

    void process (float* L, float* R, int n, const Controls& c) noexcept
    {
        const int mask = ringSize - 1;
        const double beatSamples = sr * 60.0 / std::max (20.0, c.bpm);

        // Rewind: on press, lock the segment that just played.
        if (c.rewind && ! rewindActive)
        {
            static const double lens[] = { 0.5, 1.0, 2.0 };
            rewindLen = std::clamp ((int) (lens[std::clamp (c.rewindLen, 0, 2)] * beatSamples), 256, ringSize - 256);
            rewindStart = w; rewindPos = 0; rewindActive = true;
        }
        if (c.banish && ! banishActive)
        {
            banishLen = std::clamp ((int) beatSamples, 256, ringSize - 256);
            banishStart = w; banishPos = 0; banishActive = true;
        }

        const double stepsPerBeat = c.spiritRate == 0 ? 2.0 : (c.spiritRate == 1 ? 4.0 : 8.0);
        const double beatsPerSample = c.bpm / 60.0 / sr;
        const int edge = std::max (16, (int) (0.002 * sr));
        const int gap = (int) (0.008 * sr);

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            // Record the live output unless we are replaying it.
            if (! rewindActive && ! banishActive)
            {
                ringL[(size_t) w] = l; ringR[(size_t) w] = r;
                w = (w + 1) & mask;
            }

            // ---- Rewind ----
            rewindMix = step (rewindMix, c.rewind);
            if (rewindActive)
            {
                const int k = rewindPos % rewindLen;
                const int idx = (rewindStart - 1 - k) & mask;
                // Short fades at the loop seam avoid clicks.
                const float seam = std::min (1.0f, (float) std::min (k, rewindLen - 1 - k) / (float) edge);
                const float rl = ringL[(size_t) idx] * seam, rr = ringR[(size_t) idx] * seam;
                l += (rl - l) * rewindMix; r += (rr - r) * rewindMix;
                ++rewindPos;
                if (! c.rewind && rewindMix <= 0.0f) rewindActive = false;
            }

            // ---- Spirit Box ----
            spiritMix = step (spiritMix, c.spirit);
            if (spiritMix > 0.0f)
            {
                const double s = (c.beatPos + i * beatsPerSample) * stepsPerBeat;
                const auto stepIdx = (int64_t) std::floor (s);
                if (stepIdx != lastStep)
                {
                    lastStep = stepIdx;
                    const float u = rng::unit (rng::hash64 (c.seed ^ 0x5B1Bu, stepIdx));
                    const float hz = 320.0f * std::pow (12.0f, u); // 320 Hz .. 3.8 kHz
                    for (auto& f : bp) f.set (hz, 5.0f, sr);
                    stepNoise = rng::unit (rng::hash64 (c.seed ^ 0x77u, stepIdx)) * 0.06f;
                }
                const int inStep = (int) ((s - (double) stepIdx) / stepsPerBeat / beatsPerSample);
                const float chop = inStep < gap ? (float) inStep / (float) gap : 1.0f; // tuning gap
                const float noise = (rng::unit (rng::hash64 (c.seed, c.samplePos + i)) * 2.0f - 1.0f) * stepNoise;
                const float sl = (bp[0].bp (l) * 2.5f + noise) * chop;
                const float srr = (bp[1].bp (r) * 2.5f + noise) * chop;
                l += (sl - l) * spiritMix; r += (srr - r) * spiritMix;
            }

            // ---- Banish ----
            banishMix = step (banishMix, c.banish);
            if (banishActive)
            {
                float bl = 0, br = 0;
                if (banishPos < banishLen) // the last beat played backwards, swelling up
                {
                    const int idx = (banishStart - 1 - banishPos) & mask;
                    const float t = (float) banishPos / (float) banishLen;
                    const float g = t * t * std::min (1.0f, (float) (banishLen - banishPos) / (float) edge);
                    bl = ringL[(size_t) idx] * g; br = ringR[(size_t) idx] * g;
                    ++banishPos;
                }
                l += (bl - l) * banishMix; r += (br - r) * banishMix;
                if (! c.banish && banishMix <= 0.0f) banishActive = false;
            }

            L[i] = l; R[i] = r;
        }
    }

private:
    float step (float v, bool on) const noexcept
    {
        return on ? std::min (1.0f, v + fadeStep) : std::max (0.0f, v - fadeStep);
    }

    double sr = 44100.0;
    std::vector<float> ringL, ringR;
    int ringSize = 1, w = 0;
    float fadeStep = 0.01f, rewindMix = 0, spiritMix = 0, banishMix = 0, stepNoise = 0;
    bool rewindActive = false, banishActive = false;
    int rewindStart = 0, rewindPos = 0, rewindLen = 1, banishStart = 0, banishPos = 0, banishLen = 1;
    int64_t lastStep = -1;
    dsp::Svf bp[2];
};
} // namespace ghost
