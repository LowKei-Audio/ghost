#pragma once
// Banshee (1.3) — a singing, vowel-shaped resonance laid over the sound.
//
// Three band-pass formants (F1-F3) per channel, morphing through the vowels
// A-E-I-O-U (a tenor's formant table, interpolated). Voice scales every formant
// up or down (the size of the throat), Resonance narrows them, Shriek adds a
// screaming peak above F3 through soft drive, and Whisper excites the formants
// with breath noise that follows the input's envelope, so a drum loop whispers.
//
// A formant filter keeps only a little of a broadband signal, so the wet path has
// a slow auto-gain (as Ectoplasm's sustain does) that holds it near the input's
// RMS level whatever the vowel: within 0 to +24 dB, measured over ~300 ms.
// Coefficients are recomputed every chunk (32 samples) from ramped Vowel and
// Voice values; the TPT filters take coefficient changes without clicks.

#include "../Module.h"

namespace ghost
{
class Banshee final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        msCoef = dsp::timeCoef (0.3f, sr);  // 300 ms mean-square followers for the auto-gain
        msCoefFast = dsp::timeCoef (0.015f, sr);
        breath.set (0.004f, 0.08f, sr);    // whisper follows the input's syllables
        reset();
    }

    void reset() override
    {
        for (auto& ch : form) for (auto& f : ch) f.reset();
        for (auto& f : shriekF) f.reset();
        inMs = wetMs = 0.0f; breath.reset();
        fastLeft = 0;
        makeup = 1.0f;
        mix.primed = vowel.primed = voice.primed = reso.primed = shriek.primed = whisper.primed = false;
        noiseState = 0x9E3779B9u;
    }

    /** A new sound was just taken: its formants need a different makeup than the old one,
        so the level is re-measured quickly (15 ms followers for 0.1 s) while the engine is
        still fading the new sound in, instead of overshooting for ~300 ms. */
    void soundChanged() noexcept override { fastLeft = (int) (0.1 * sr); }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        mix.setTarget (p.get (BN_MIX), n);
        vowel.setTarget (p.get (BN_VOWEL), n);
        voice.setTarget (p.get (BN_VOICE), n);
        reso.setTarget (p.get (BN_RESO), n);
        shriek.setTarget (p.get (BN_SHRIEK), n);
        whisper.setTarget (p.get (BN_WHISPER), n);

        // Coefficients from the chunk's end values (the ramps land there in n samples).
        const float v = std::clamp (vowel.target, 0.0f, 4.0f);
        const float scale = std::pow (2.0f, std::clamp (voice.target, -12.0f, 12.0f) / 12.0f);
        const float q = 0.6f + reso.target * 2.4f;           // Resonance: 0.6x to 3x the tenor's Q
        const int a = std::min ((int) v, 3);
        const float t = v - (float) a;
        for (int k = 0; k < 3; ++k)
        {
            const float hz = dsp::lerp (kVowels[a][k].hz, kVowels[a + 1][k].hz, t) * scale;
            const float bw = dsp::lerp (kVowels[a][k].bw, kVowels[a + 1][k].bw, t) * std::sqrt (scale);
            const float gDb = dsp::lerp (kVowels[a][k].db, kVowels[a + 1][k].db, t);
            gain[k] = dsp::dbToGain (gDb);
            for (auto& ch : form) ch[(size_t) k].set (hz, hz / bw * q, sr);
        }
        const float f3 = dsp::lerp (kVowels[a][2].hz, kVowels[a + 1][2].hz, t) * scale;
        for (auto& f : shriekF) f.set (std::min (f3 * 1.35f, (float) sr * 0.42f), 9.0f + reso.target * 16.0f, sr);

        // Breath noise is seeded from the timeline, like every random choice in Ghost,
        // so a render from any point matches playback from that point.
        noiseState = rng::hash64 (ctx.seed ^ 0xB4A5u, ctx.samplePos) | 1u;

        float* io[2] { L, R };
        for (int i = 0; i < n; ++i)
        {
            const float m = mix.next();
            const float sh = shriek.next(), wh = whisper.next();
            vowel.next(); voice.next(); reso.next();
            const float inPk = std::max (std::abs (L[i]), std::abs (R[i]));
            const float br = breath.tick (inPk);
            float wetSq = 0.0f, w[2];
            for (int c = 0; c < 2; ++c)
            {
                // Breath noise, shaped by the input's envelope, replaces part of the input.
                const float nz = noise() * br * 1.6f;
                const float x = io[c][i] * (1.0f - wh) + nz * wh;
                float y = 0.0f;
                for (int k = 0; k < 3; ++k)
                {
                    auto& f = form[(size_t) c][(size_t) k];
                    y += f.bp (x) * f.k * gain[k];   // k * bp: unity gain at the formant's centre
                }
                if (sh > 0.0f)
                {
                    auto& f = shriekF[(size_t) c];
                    const float s = f.bp (y) * f.k;
                    y += dsp::fastTanh (s * (1.0f + 6.0f * sh) * 2.0f) * sh * 0.5f;
                }
                w[c] = y;
                wetSq += y * y;
            }
            // Auto-gain: the wet path follows the input's RMS level (0 to +24 dB of makeup).
            // RMS, not peaks: a formant keeps a narrow band, whose crest factor is far
            // lower than the broadband input's, so matching peaks would leave it quiet.
            const float coef = fastLeft > 0 ? msCoefFast : msCoef;
            const float inSq = L[i] * L[i] + R[i] * R[i];
            inMs = dsp::sanitize (inSq + (inMs - inSq) * coef);
            wetMs = dsp::sanitize (wetSq + (wetMs - wetSq) * coef);
            if (inMs > 1.0e-10f && wetMs > 1.0e-12f)
            {
                const float want = std::clamp (std::sqrt (inMs / wetMs), 1.0f, kMaxMakeup);
                makeup += (want - makeup) * (fastLeft > 0 ? 0.01f : 0.0005f);   // ~2 ms after a sound change, else ~40 ms
            }
            if (fastLeft > 0) --fastLeft;
            for (int c = 0; c < 2; ++c)
            {
                const float y = dsp::sanitize (w[c] * makeup);
                io[c][i] += (y - io[c][i]) * m;
            }
        }
    }

private:
    struct Formant { float hz, bw, db; };
    // A, E, I, O, U for a tenor (centre, bandwidth, level). The last row repeats U so
    // the interpolation at Vowel = 4 needs no special case.
    static constexpr Formant kVowels[6][3] = {
        { { 650, 80, 0 },  { 1080, 90, -6 },  { 2650, 120, -7 } },   // A
        { { 400, 70, 0 },  { 1700, 80, -14 }, { 2600, 100, -12 } },  // E
        { { 290, 40, 0 },  { 1870, 90, -15 }, { 2800, 100, -18 } },  // I
        { { 400, 70, 0 },  { 800, 80, -10 },  { 2600, 100, -12 } },  // O
        { { 350, 40, 0 },  { 600, 60, -20 },  { 2700, 100, -17 } },  // U
        { { 350, 40, 0 },  { 600, 60, -20 },  { 2700, 100, -17 } },  // U (guard)
    };
    static constexpr float kMaxMakeup = 15.8489f;   // +24 dB: three formants keep only a sliver of white noise

    float noise() noexcept
    {
        noiseState ^= noiseState << 13; noiseState ^= noiseState >> 17; noiseState ^= noiseState << 5;
        return (float) (int32_t) noiseState * (1.0f / 2147483648.0f);
    }

    double sr = 44100.0;
    std::array<std::array<dsp::Svf, 3>, 2> form {};
    std::array<dsp::Svf, 2> shriekF {};
    float gain[3] { 1, 1, 1 };
    dsp::Envelope breath;
    float inMs = 0.0f, wetMs = 0.0f, msCoef = 0.999f, msCoefFast = 0.99f;
    int fastLeft = 0;   // samples of quick re-measuring left after a sound change
    float makeup = 1.0f;
    uint32_t noiseState = 0x9E3779B9u;
    dsp::Ramp mix, vowel, voice, reso, shriek, whisper;
};
} // namespace ghost
