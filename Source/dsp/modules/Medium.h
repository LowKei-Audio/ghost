#pragma once
// Medium (1.8) — a vocoder: the sound speaks through a chord.
//
// The input (the modulator, summed to mono) is split into 12, 20 or 32 bands from
// 120 Hz to 7.5 kHz; each band's level is followed (React sets how fast). A carrier
// (six band-limited saws on a chord, plus Whisper noise) goes through the same bank of
// band-passes, and each carrier band is played at the level of its modulator band:
// the chord takes on the shape, and so the words, of the input.
//
//   Tuning   Key: Key, Scale and Register give the chord (as Hollow's). MIDI: the
//            notes you play (36-40 stay the pads); until you play, the Key's chord.
//   Whisper  noise in the carrier: from sung (0) to a breathy whisper (100%).
//   Formant  moves the carrier bands against the modulator's: up for a smaller,
//            brighter voice, down for a larger one.
//   Brightness tilts the bands (darker to brighter); Spread pans alternate bands.
//
// Everything is per sample and seeded from the timeline (the noise): a bounce matches
// playback, any block size renders the same. No latency.

#include "../Module.h"

namespace ghost
{
class Medium final : public Module
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        builtBands = -1;
        reset();
    }

    void reset() override
    {
        keyRms = 0.0f; keyBlend = 0.0f;
        for (auto& b : bands) b.reset();
        for (auto& s : saws) s.phase = 0.0;
        for (auto& s : saws) s.hz = -1.0f;
        mix.primed = false;
    }

    void soundChanged() noexcept override { reset(); }

    /** MIDI notes (the engine keeps the chord, as for Hollow). */
    void setNotes (const int* notes, int count) noexcept
    {
        noteCount = std::clamp (count, 0, kVoices);
        for (int i = 0; i < noteCount; ++i) midiNotes[(size_t) i] = notes[i];
    }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        // The engine calls with at most one 32-sample chunk; anything longer goes in pieces.
        if (n > kChunk)
        {
            auto part = ctx;
            for (int o = 0; o < n; o += kChunk)
            {
                part.samplePos = ctx.samplePos + o;
                process (L + o, R + o, std::min (kChunk, n - o), part);
            }
            return;
        }
        const auto& p = *ctx.p;
        static const int kBandCounts[] = { 12, 20, 32 };
        const int count = kBandCounts[std::clamp (p.getInt (MD_BANDS), 0, 2)];
        const float formant = p.get (MD_FORMANT);
        if (count != builtBands || std::abs (formant - builtFormant) > 0.01f) build (count, formant);
        const float react = p.get (MD_REACT) * 0.001f;
        const float att = 1.0f - std::exp (-1.0f / (react * (float) sr));
        const float rel = 1.0f - std::exp (-1.0f / (react * 3.0f * (float) sr));
        const float noise = p.get (MD_NOISE);
        const float bright = p.get (MD_BRIGHT);
        const float spread = p.get (MD_SPREAD);
        mix.setTarget (p.get (MD_MIX), n);

        // The chord, gliding 10 ms to a new one.
        float notes[kVoices];
        chordNotes (p, notes);
        const float glide = 1.0f - std::exp (-(float) n / (0.01f * (float) sr));
        for (int v = 0; v < kVoices; ++v)
        {
            const float hz = 440.0f * std::pow (2.0f, (notes[v] - 69.0f) / 12.0f);
            saws[(size_t) v].hz = saws[(size_t) v].hz < 0.0f ? hz : saws[(size_t) v].hz + (hz - saws[(size_t) v].hz) * glide;
        }
        // Band gains: Brightness tilts by up to +-9 dB across the bank, and the sum is
        // scaled for the band count (more, narrower bands carry less each).
        float gl[kMaxBands], gr[kMaxBands];
        const float norm = kOut * std::sqrt (20.0f / (float) count);
        for (int b = 0; b < count; ++b)
        {
            const float pos = count > 1 ? (float) b / (float) (count - 1) - 0.5f : 0.0f;
            const float tilt = dsp::dbToGain ((bright - 0.5f) * 36.0f * pos);
            float l, r;
            dsp::panGains ((b % 2 == 0 ? -1.0f : 1.0f) * spread * 0.8f, l, r);
            gl[b] = tilt * norm * l * 1.41421356f;
            gr[b] = tilt * norm * r * 1.41421356f;
        }

        // Band by band over the chunk (n <= 32): each band's four filters and envelope
        // stay in registers for the whole chunk, which is about twice as fast as visiting
        // every band every sample. Denormals are flushed once per chunk.
        float modBuf[kChunk], carBuf[kChunk], wl[kChunk] {}, wr[kChunk] {};
        const bool useKey = p.getInt (MD_CARRIER) == 1 && ctx.keyL != nullptr;   // no Key routed: the saws
        const float keyRmsCoef = 1.0f - std::exp (-1.0f / (0.3f * (float) sr));
        const float keyBlendStep = 1.0f / (0.02f * (float) sr);
        for (int i = 0; i < n; ++i)
        {
            modBuf[i] = 0.5f * (L[i] + R[i]);
            float saw = 0.0f;   // the carrier: the saws (averaged) and noise
            for (auto& sw : saws) saw += sw.next (sr);
            saw *= 1.0f / (float) kVoices;
            const float white = rng::unit (rng::hash64 (ctx.seed ^ 0x6d656469u, ctx.samplePos + i)) * 2.0f - 1.0f;
            if (! useKey && keyBlend <= 0.0f) { carBuf[i] = saw * (1.0f - noise) * 2.2f + white * noise * 0.9f; continue; }   // as 1.8
            float voice = saw * 2.2f;
            {   // 1.9: the Key input as the voice, levelled to the saws' loudness (about 0.5
                // RMS) by a slow follower, at most +30 dB, so a quiet pad still speaks.
                const float k = ctx.keyL != nullptr ? 0.5f * (ctx.keyL[i] + ctx.keyR[i]) : 0.0f;
                keyRms += keyRmsCoef * (k * k - keyRms);
                const float g = std::min (31.6f, 0.5f / std::sqrt (std::max (keyRms, 1.0e-8f)));
                keyBlend = std::clamp (keyBlend + (useKey ? keyBlendStep : -keyBlendStep), 0.0f, 1.0f);
                voice += (k * g - voice) * keyBlend;
            }
            carBuf[i] = voice * (1.0f - noise) + white * noise * 0.9f;
        }
        keyRms = dsp::sanitize (keyRms);
        for (int b = 0; b < count; ++b)
        {
            auto& band = bands[(size_t) b];
            Bp m1 = band.mod1, m2 = band.mod2, c1 = band.car1, c2 = band.car2;
            float env = band.env;
            const float g_l = gl[b], g_r = gr[b];
            for (int i = 0; i < n; ++i)
            {
                const float a = std::abs (m2.tick (m1.tick (modBuf[i])));
                env += (a > env ? att : rel) * (a - env);
                const float y = c2.tick (c1.tick (carBuf[i])) * env;
                wl[i] += y * g_l;
                wr[i] += y * g_r;
            }
            m1.flush(); m2.flush(); c1.flush(); c2.flush();
            band.mod1 = m1; band.mod2 = m2; band.car1 = c1; band.car2 = c2;
            band.env = dsp::sanitize (env);
        }
        for (int i = 0; i < n; ++i)
        {
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + wl[i] * wg;
            R[i] = R[i] * dg + wr[i] * wg;
        }
    }

private:
    static constexpr int kVoices = 6, kMaxBands = 32;
    static constexpr float kOut = 9.0f;   // band envelopes (about 0.6 x the band level) times band-limited carriers: measured back near the input

    struct Saw
    {
        double phase = 0.0;
        float hz = -1.0f;
        /** A PolyBLEP saw (band-limited enough for a carrier). */
        float next (double sr) noexcept
        {
            const double dt = (double) hz / sr;
            phase += dt;
            if (phase >= 1.0) phase -= 1.0;
            float v = (float) (2.0 * phase - 1.0);
            if (phase < dt) { const double t = phase / dt; v -= (float) (t + t - t * t - 1.0); }
            else if (phase > 1.0 - dt) { const double t = (phase - 1.0) / dt; v -= (float) (t * t + t + t + 1.0); }
            return v;
        }
    };

    static constexpr int kChunk = 32;   // the engine's chunk: n is never more

    /** A constant-peak band-pass, (b0, 0, -b0) over (1, a1, a2), direct form I. */
    struct Bp
    {
        float b0 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float tick (float x) noexcept
        {
            const float y = b0 * (x - x2) - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
        void flush() noexcept { x1 = dsp::sanitize (x1); x2 = dsp::sanitize (x2); y1 = dsp::sanitize (y1); y2 = dsp::sanitize (y2); }
        void reset() noexcept { x1 = x2 = y1 = y2 = 0; }
    };

    float keyRms = 0.0f, keyBlend = 0.0f;   // 1.9: the Key voice's level follower and fade

    struct Band
    {
        Bp mod1, mod2, car1, car2;
        float env = 0.0f;
        void reset() { mod1.reset(); mod2.reset(); car1.reset(); car2.reset(); env = 0.0f; }
    };

    /** Constant-peak band-passes (two in series for each), log spaced 120 Hz to 7.5 kHz. */
    void build (int count, float formant) noexcept
    {
        const double lo = 120.0, hi = 7500.0;
        const double ratio = std::pow (hi / lo, 1.0 / (double) std::max (1, count - 1));
        const double q = std::sqrt (ratio) / (ratio - 1.0) * 1.2;   // about one band wide
        const double shift = std::pow (2.0, (double) formant / 12.0);
        for (int b = 0; b < count; ++b)
        {
            const double f = lo * std::pow (ratio, (double) b);
            setBandPass (bands[(size_t) b].mod1, f, q);
            setBandPass (bands[(size_t) b].mod2, f, q);
            const double fc = std::min (f * shift, sr * 0.45);
            setBandPass (bands[(size_t) b].car1, fc, q);
            setBandPass (bands[(size_t) b].car2, fc, q);
        }
        if (count != builtBands) for (auto& b : bands) b.reset();
        builtBands = count;
        builtFormant = formant;
    }

    void setBandPass (Bp& bq, double hz, double q) const noexcept
    {
        const double w = 2.0 * 3.14159265358979323846 * hz / sr, alpha = std::sin (w) / (2.0 * q), c = std::cos (w);
        const double a0 = 1.0 + alpha;
        bq.b0 = (float) (alpha / a0); bq.a1 = (float) (-2.0 * c / a0); bq.a2 = (float) ((1.0 - alpha) / a0);
    }

    void chordNotes (const ParamBank& p, float* out) const noexcept
    {
        static const int kScales[6][kVoices] = {
            { 0, 4, 7, 11, 12, 16 }, { 0, 3, 7, 10, 12, 15 }, { 0, 2, 4, 7, 9, 12 },
            { 0, 3, 5, 7, 10, 12 }, { 0, 12, 24, -12, 12, 24 }, { 0, 7, 12, 19, 24, 31 },
        };   // as Hollow's
        if (p.getInt (MD_MODE) == 1 && noteCount > 0)
        {
            for (int k = 0; k < kVoices; ++k) out[k] = (float) (midiNotes[(size_t) (k % noteCount)] + 12 * (k / noteCount));
            return;
        }
        const int root = 36 + 12 * std::clamp (p.getInt (MD_REGISTER), 0, 2) + std::clamp (p.getInt (MD_KEY), 0, 11);
        const int sc = std::clamp (p.getInt (MD_SCALE), 0, 5);
        for (int k = 0; k < kVoices; ++k) out[k] = (float) (root + kScales[sc][k]) + (k > 0 ? 0.02f * (float) (k % 3 - 1) : 0.0f);   // a hair of detune
    }

    double sr = 44100.0;
    std::array<Band, kMaxBands> bands;
    std::array<Saw, kVoices> saws;
    std::array<int, kVoices> midiNotes {};
    int noteCount = 0, builtBands = -1;
    float builtFormant = 0.0f;
    dsp::Ramp mix;
};
} // namespace ghost
