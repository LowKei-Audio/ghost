#pragma once
// Hollow (1.6) — a tuned resonator. Six feedback combs ring at the notes of a chord,
// so drums, noise and voices ring in tune, like the hollow body of a haunted string
// instrument.
//
//   Tuning    Key: the six notes come from Key, Scale and Register (root, then the
//                  scale's chord tones). MIDI: they follow the notes you play (the
//                  latest six; the chord keeps ringing after you let go). Notes 36-40
//                  still play the performance pads and are never resonator notes.
//                  Until a note has been played, MIDI rings in the Key.
//   Decay     how long the combs ring (T60, 50 ms to 6 s).
//   Brightness the damping inside the loop (1 kHz to 16 kHz).
//   Spread    the six combs from the centre out to alternate sides.
// Retuning glides (20 ms), so a new chord slides in instead of clicking. Each comb's
// input is scaled by sqrt(1 - g^2), which keeps its broadband level near the input's
// whatever the Decay.

#include "../Module.h"

namespace ghost
{
class Hollow final : public Module
{
public:
    static constexpr int kCombs = 6;

    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& c : combs) c.line.allocate ((int) std::ceil (sr / 25.0) + 8);
        glide = (float) (1.0 - std::exp (-32.0 / (0.02 * sr)));
        reset();
    }

    void reset() override
    {
        for (auto& c : combs) { c.line.clear(); c.damp.reset(); c.delay = -1.0f; }
        mix.primed = false;
    }

    // A new sound starts in tune: no glide from the last sound's notes.
    void soundChanged() noexcept override { for (auto& c : combs) { c.line.clear(); c.damp.reset(); c.delay = -1.0f; } }

    /** MIDI mode's notes (set by the engine from the MIDI input; < 0: none yet). */
    void setNotes (const int* notes, int count) noexcept
    {
        noteCount = std::clamp (count, 0, kCombs);
        for (int i = 0; i < noteCount; ++i) midiNotes[(size_t) i] = notes[i];
    }

    /** The six frequencies (Hz) the combs are tuned to now (tests and the GUI). */
    float combHz (int i) const noexcept { return combs[(size_t) std::clamp (i, 0, kCombs - 1)].hz; }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        float notes[kCombs];
        chordNotes (p, notes);
        const float t60 = p.get (HL_DECAY);
        const float bright = 1000.0f * std::pow (16.0f, p.get (HL_BRIGHT));
        const float spread = p.get (HL_SPREAD);
        mix.setTarget (p.get (HL_MIX), n);
        for (int k = 0; k < kCombs; ++k)
        {
            auto& c = combs[(size_t) k];
            const float hz = 440.0f * std::pow (2.0f, (notes[k] - 69.0f) / 12.0f);
            c.damp.setHz (bright, sr);
            // The damping filter in the loop delays the signal too (a / (1 - a) samples at low
            // frequencies): taken off the line, or the high notes ring flat (35 cents at C4).
            const float lpDelay = c.damp.a / std::max (1.0e-4f, 1.0f - c.damp.a);
            const float target = std::clamp ((float) sr / hz - lpDelay, 4.0f, (float) c.line.capacity() - 4.0f);
            c.hz = hz;
            // The glide is worked out per chunk but read per sample (a step at each chunk
            // would put a small kink in the waveform every 32 samples while it glides).
            const float from = c.delay < 0.0f ? target : c.delay;
            c.delay = c.delay < 0.0f ? target : c.delay + (target - c.delay) * glide;
            c.read = from;
            c.step = (c.delay - from) / (float) std::max (1, n);
            c.g = std::min (0.9995f, (float) std::pow (10.0, -3.0 * (double) c.delay / (sr * std::max (0.02f, t60))));
            c.in = std::sqrt (1.0f - c.g * c.g);
            // Alternate sides, widening with the comb number: the lowest stays central.
            const float pan = spread * (k % 2 == 0 ? -1.0f : 1.0f) * (0.35f + 0.65f * (float) (k / 2) / 2.0f);
            dsp::panGains (pan, c.gl, c.gr);
        }
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (L[i] + R[i]);
            float wl = 0.0f, wr = 0.0f;
            for (auto& c : combs)
            {
                c.read += c.step;
                const float y = x * c.in + c.g * c.damp.lp (c.line.readCubic (c.read));
                c.line.push (dsp::sanitize (y));
                wl += y * c.gl; wr += y * c.gr;
            }
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            L[i] = L[i] * dg + wl * kOut * wg;
            R[i] = R[i] * dg + wr * kOut * wg;
        }
    }

private:
    static constexpr float kOut = 0.4f;   // six combs, equal-power panned: back near the input's level (measured: +0.5 dB wet)

    struct Comb
    {
        dsp::DelayLine line;
        dsp::OnePole damp;
        float delay = -1.0f, read = 0.0f, step = 0.0f, g = 0.0f, in = 1.0f, gl = 1.0f, gr = 1.0f, hz = 0.0f;
    };

    void chordNotes (const ParamBank& p, float* out) const noexcept
    {
        static const int kScales[6][kCombs] = {
            { 0, 4, 7, 11, 12, 16 },   // Major: root, 3rd, 5th, 7th, octave, 10th
            { 0, 3, 7, 10, 12, 15 },   // Minor
            { 0, 2, 4, 7, 9, 12 },     // Pentatonic
            { 0, 3, 5, 7, 10, 12 },    // Minor Pentatonic
            { 0, 12, 24, -12, 12, 24 },// Octaves
            { 0, 7, 12, 19, 24, 31 },  // Fifths
        };
        if (p.getInt (HL_MODE) == 1 && noteCount > 0)
        {
            // The played notes; fewer than six are doubled an octave up, then two.
            for (int k = 0; k < kCombs; ++k)
                out[k] = (float) (midiNotes[(size_t) (k % noteCount)] + 12 * (k / noteCount));
            return;
        }
        const int root = 36 + 12 * std::clamp (p.getInt (HL_REGISTER), 0, 2) + std::clamp (p.getInt (HL_KEY), 0, 11);
        const int sc = std::clamp (p.getInt (HL_SCALE), 0, 5);
        for (int k = 0; k < kCombs; ++k)
            out[k] = (float) (root + kScales[sc][k]) + (sc == 4 && k >= 4 ? 0.03f : 0.0f);   // Octaves: the doubles a hair sharp
    }

    double sr = 44100.0;
    std::array<Comb, kCombs> combs;
    std::array<int, kCombs> midiNotes {};
    int noteCount = 0;
    float glide = 0.02f;
    dsp::Ramp mix;
};
} // namespace ghost
