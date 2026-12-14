#pragma once
// Revenant (1.2): "Echo of the Dead". It keeps the last seconds it heard and, when
// the input goes quiet (Ghost's Silence detector, from the input or the Key), it
// replays the last phrase before the silence: darkened, optionally reversed and
// pitched down, repeating and fading. Playing again stops it within 30 ms.
//
// Everything follows the audio and the timeline (no free-running randomness), so a
// bounce replays exactly what was heard. The memory is 12 s, so a 4-bar phrase is
// shortened below 80 BPM.

#include "../Module.h"
#include <vector>

namespace ghost
{
class Revenant final : public Module
{
public:
    static constexpr double kMemorySeconds = 12.0;

    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        cap = (int) (kMemorySeconds * sr);
        for (auto& b : buf) b.assign ((size_t) cap, 0.0f);
        edge = std::max (1, (int) (0.010 * sr));    // 10 ms fades at the phrase's ends
        release = 1.0f / (float) (0.030 * sr);       // 30 ms out when the input returns
        tail = (int) (0.100 * sr);                   // keep 100 ms after the last loud sample
        reset();
    }

    void reset() override
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        write = 0; filled = 0; sinceLoud = -1;
        playing = false; wasSilent = true;
        mix.primed = false;
        for (auto& f : tone) f.reset();
        for (auto& f : lowCut) f.reset();
    }

    bool isSpeaking() const noexcept { return playing; }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        static const double beatsFor[] = { 1.0, 2.0, 4.0, 8.0, 16.0 };
        const double beats = beatsFor[std::clamp (p.getInt (RV_LENGTH), 0, 4)];
        const bool reverse = p.getInt (RV_DIRECTION) == 1;
        const double rate = std::pow (2.0, (double) p.get (RV_PITCH) / 12.0);
        const int repeats = std::clamp ((int) std::lround (p.get (RV_REPEATS)), 1, 8);
        const float decay = dsp::dbToGain (p.get (RV_DECAY));
        const float threshold = dsp::dbToGain (p.get (HA_PRES_THRESH));
        for (int c = 0; c < 2; ++c)
        {
            tone[(size_t) c].set (std::min (p.get (RV_TONE), (float) (sr * 0.45)), 0.707f, sr);
            lowCut[(size_t) c].set (90.0f, 0.707f, sr);
        }
        mix.setTarget (p.get (RV_MIX), n);

        // The room fell silent: summon the phrase that ended at the last loud moment.
        const bool silent = ctx.silence > 0.5f;
        if (silent && ! wasSilent && ! playing && sinceLoud >= 0) start (beats, ctx.bpm);
        if (! silent) fading = playing;   // playing again: let it go (30 ms)
        wasSilent = silent;

        for (int i = 0; i < n; ++i)
        {
            float wl = 0.0f, wr = 0.0f;
            if (playing)
            {
                // Read the frozen phrase (recording is paused while it speaks).
                const double t = reverse ? (double) len - 1.0 - phase : phase;
                wl = read (0, t); wr = read (1, t);
                const float e = std::min (1.0f, (float) std::min (phase, (double) len - phase) / (float) edge);
                const float g = e * repeatGain * fadeGain;
                wl *= g; wr *= g;
                phase += rate;
                if (phase >= (double) len)
                {
                    phase = 0.0;
                    repeatGain *= decay;
                    if (++repeat >= repeats) playing = false;
                }
                if (fading && (fadeGain -= release) <= 0.0f) playing = false;
            }
            else
            {
                // Remember what the slot hears.
                buf[0][(size_t) write] = L[i]; buf[1][(size_t) write] = R[i];
                if (++write == cap) write = 0;
                filled = std::min (filled + 1, cap);
                if (std::max (std::abs (L[i]), std::abs (R[i])) > threshold) sinceLoud = 0;
                else if (sinceLoud >= 0 && sinceLoud < cap) ++sinceLoud;
            }
            // Ghosted: darker (Tone) and without the low rumble.
            wl = lowCut[0].hp (tone[0].lp (wl));
            wr = lowCut[1].hp (tone[1].lp (wr));
            const float m = mix.next();
            L[i] += wl * m;
            R[i] += wr * m;
        }
    }

private:
    void start (double beats, double bpm) noexcept
    {
        // The phrase ends shortly after the last loud sample, and runs back `beats`.
        const int endBack = std::max (0, sinceLoud - tail);
        int phrase = (int) std::lround (beats * 60.0 / std::max (20.0, bpm) * sr);
        phrase = std::min (phrase, filled - endBack);
        if (phrase < (int) (0.05 * sr)) return;   // nothing worth haunting
        len = phrase;
        startIdx = ((write - endBack - phrase) % cap + cap) % cap;
        phase = 0.0; repeat = 0; repeatGain = 1.0f; fadeGain = 1.0f;
        playing = true; fading = false;
        sinceLoud = -1;   // a phrase is replayed once; the next one needs new sound
    }

    float read (int c, double t) const noexcept
    {
        t = std::clamp (t, 0.0, (double) len - 1.0);
        const int i0 = (int) t;
        const float f = (float) (t - i0);
        const int a = (startIdx + i0) % cap, b = (a + 1) % cap;
        const auto& v = buf[(size_t) c];
        return v[(size_t) a] + (v[(size_t) b] - v[(size_t) a]) * f;
    }

    double sr = 44100.0;
    std::array<std::vector<float>, 2> buf;
    int cap = 1, write = 0, filled = 0, sinceLoud = -1, edge = 1, tail = 0;
    bool playing = false, fading = false, wasSilent = true;
    int len = 0, startIdx = 0, repeat = 0;
    double phase = 0.0;
    float repeatGain = 1.0f, fadeGain = 1.0f, release = 0.001f;
    std::array<dsp::Svf, 2> tone, lowCut;
    dsp::Ramp mix;
};
} // namespace ghost
