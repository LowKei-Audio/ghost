#pragma once
// Ectoplasm — spectral freeze and smear.
//
// An STFT engine keeps a per-bin "body" of magnitudes that swells toward the
// input and decays at a frequency-dependent rate (Decay Shape). Phases are
// re-synthesised with a little randomness so long tails shimmer instead of
// ringing metallically.
//
// Haunt Silence: while you play, the effect stays short and quiet; the moment
// the input goes silent it captures the last sound and lets it bloom and hang.
//
// The same class (in overlay mode) powers Grave Grab: it grabs the current
// output spectrum on press and sustains it while held.
//
// Paint Sweep (1.6) slides the whole painted curve up or down (+-4 octaves), so a
// Ritual lane or a Wanderer can move the painted region through the spectrum.
// Spectral Paint (1.5): 32 bands (20 Hz to 20 kHz, log spaced) weight the wet
// spectrum bin by bin (interpolated across the bands), so Ectoplasm freezes and
// smears only where it is painted. All bands at 100% skip the step entirely: the
// sound is exactly 1.4's. The analysed input is also summed into 32 band levels
// for the paint view's live spectrogram.
//
// Latency equals the frame size (2048 samples; 512 in Low Latency mode) and is
// reported to the host by the engine.

#include "../Module.h"
#include <juce_dsp/juce_dsp.h>

namespace ghost
{
class Ectoplasm final : public Module
{
public:
    explicit Ectoplasm (bool overlay = false) : overlayMode (overlay) {}

    static int frameSizeFor (int quality) noexcept { return quality == 2 ? 512 : 2048; }
    static int hopFor (int quality) noexcept       { return quality == 1 ? 256 : frameSizeFor (quality) / 4; }

    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        fftBig = std::make_unique<juce::dsp::FFT> (11);
        fftSmall = std::make_unique<juce::dsp::FFT> (9);
        for (int c = 0; c < 2; ++c)
        {
            hist[c].assign (kMaxN * 2, 0.0f);
            ola[c].assign (kMaxN * 2, 0.0f);
            dry[c].allocate (kMaxN + 8);
        }
        work.assign (kMaxN * 2, 0.0f);
        calibrate();
        configure (quality);
    }

    void reset() override { configure (quality); mix.primed = false; }

    int latencySamples() const noexcept override { return overlayMode ? 0 : N; }

    bool isFrozen() const noexcept { return frozenNow; }

    void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept override
    {
        const auto& p = *ctx.p;
        const int q = p.getInt (EC_QUALITY);
        if (q != quality) configure (q);

        const bool freeze = p.getBool (EC_FREEZE);
        const bool haunt = p.getBool (EC_AUTOCAP);
        const float silence = haunt ? ctx.silence : 1.0f;
        smear = p.get (EC_SMEAR);
        setDecay (p.get (EC_DECAY), p.get (EC_SHAPE), silence, freeze);
        tilt = p.get (EC_TILT);
        frozenNow = freeze;
        paintOn = false;
        // 1.6: Paint Sweep slides the painted region (an octave is 32 / log2 (1000) bands).
        paintShift = p.get (EP_SWEEP) * (float) kPaintBands / 9.9657843f;
        for (int b = 0; b < kPaintBands; ++b)
        {
            paint[(size_t) b] = std::clamp (p.get (paintBandPid (b)), 0.0f, 1.0f);
            paintOn |= paint[(size_t) b] < 0.9999f;
        }
        seed = ctx.seed;
        mix.setTarget (p.get (EC_MIX), n);
        wetGain.setTarget (haunt ? 0.55f + 0.45f * silence : 1.0f, n);

        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            float wet[2];
            for (int c = 0; c < 2; ++c)
            {
                const float x = ch[c][i];
                hist[c][(size_t) histPos] = x;
                dry[c].push (x);
                wet[c] = ola[c][(size_t) olaPos];
                ola[c][(size_t) olaPos] = 0.0f;
            }
            histPos = (histPos + 1) % (2 * N);
            olaPos = (olaPos + 1) % (2 * N);
            // Frames sit on a fixed grid of the absolute timeline, so the phase
            // randomness of each frame is the same in every render.
            const int64_t next = ctx.samplePos + i + 1;
            if (next % hop == 0)
            {
                frameIndex = (uint32_t) (next / hop);
                for (int c = 0; c < 2; ++c) frame (c, freeze, false);
            }
            const float g = wetGain.next();
            float dg, wg;
            dsp::equalPowerMix (mix.next(), dg, wg);
            for (int c = 0; c < 2; ++c)
            {
                const float d = dry[c].at (N + 1); // dry delayed by N to line up with the wet
                ch[c][i] = d * dg + wet[c] * g * wg;
            }
        }
    }

    void processBypassed (float* L, float* R, int n, const ProcessContext&) noexcept override
    {
        // Keep the reported latency constant while bypassed.
        float* ch[2] = { L, R };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) { dry[c].push (ch[c][i]); ch[c][i] = dry[c].at (N + 1); }
    }

    // ---- Overlay (Grave Grab) --------------------------------------------
    /** Adds the grabbed layer to L/R. `held` is the Grave Grab button state. */
    void processOverlay (float* L, float* R, int n, bool held, uint32_t seedIn) noexcept
    {
        seed = seedIn;
        if (held && grabState != GrabState::Holding)
        {
            for (int c = 0; c < 2; ++c) frame (c, false, true); // capture now
            grabState = GrabState::Holding;
        }
        else if (! held && grabState == GrabState::Holding)
            grabState = GrabState::Releasing;

        smear = 0.6f;
        tilt = 0.0f;
        const float tRelease = 1.8f;
        for (int k = 0; k <= N / 2; ++k)
            retain[(size_t) k] = grabState == GrabState::Holding ? 1.0f : (float) std::exp (-(double) hop / (sr * tRelease));

        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                hist[c][(size_t) histPos] = ch[c][i];
                ch[c][i] += ola[c][(size_t) olaPos];
                ola[c][(size_t) olaPos] = 0.0f;
            }
            histPos = (histPos + 1) % (2 * N);
            olaPos = (olaPos + 1) % (2 * N);
            if (++hopCount >= hop)
            {
                hopCount = 0;
                ++frameIndex;
                if (grabState != GrabState::Idle)
                {
                    float peak = 0;
                    for (int c = 0; c < 2; ++c) { frame (c, true, false); for (int k = 0; k <= N / 2; ++k) peak = std::max (peak, body[(size_t) c][(size_t) k]); }
                    if (grabState == GrabState::Releasing && peak < 1.0e-6f) grabState = GrabState::Idle;
                }
            }
        }
    }
    bool grabActive() const noexcept { return grabState != GrabState::Idle; }

    /** 1.5: the input's level in each paint band (0..1 across -60..0 dB), for the GUI. */
    float bandLevel (int b) const noexcept { return bandLevels[(size_t) juce::jlimit (0, kPaintBands - 1, b)].load (std::memory_order_relaxed); }

private:
    static constexpr int kMaxN = 2048;

    /** Paint weight of bin k: the band curve interpolated at the bin's frequency. */
    float paintWeight (int k) const noexcept
    {
        const float pos = std::clamp (bandPos[(size_t) k] - paintShift, 0.0f, (float) kPaintBands - 1.0f);
        const int b = (int) pos;
        const float f = pos - (float) b;
        const float a = paint[(size_t) std::clamp (b, 0, kPaintBands - 1)], c = paint[(size_t) std::clamp (b + 1, 0, kPaintBands - 1)];
        return a + (c - a) * f;
    }

    /** Sums the last analysis (in `work`) into the 32 paint bands for the GUI. */
    void publishBands() noexcept
    {
        std::array<double, kPaintBands> e {};
        std::array<int, kPaintBands> cnt {};
        for (int k = 1; k <= N / 2; ++k)
        {
            const auto kk = (size_t) k;
            const int b = std::clamp ((int) std::lround (bandPos[kk]), 0, kPaintBands - 1);
            e[(size_t) b] += (double) work[2 * kk] * work[2 * kk] + (double) work[2 * kk + 1] * work[2 * kk + 1];
            ++cnt[(size_t) b];
        }
        const double norm = 1.0 / ((double) N * 0.25);   // a Hann frame's peak for a unit sine
        for (int b = 0; b < kPaintBands; ++b)
        {
            const float lin = cnt[(size_t) b] > 0 ? (float) (std::sqrt (e[(size_t) b]) * norm) : 0.0f;
            auto& a = bandLevels[(size_t) b];
            const float shown = a.load (std::memory_order_relaxed), now = dsp::levelTo01 (lin);
            a.store (now > shown ? now : shown + (now - shown) * 0.25f, std::memory_order_relaxed);
        }
    }
    enum class GrabState { Idle, Holding, Releasing };

    void configure (int q) noexcept
    {
        quality = std::clamp (q, 0, 2);
        N = frameSizeFor (quality);
        hop = hopFor (quality);
        fft = N == 2048 ? fftBig.get() : fftSmall.get();
        for (int i = 0; i < N; ++i)
            win[(size_t) i] = 0.5f - 0.5f * std::cos (dsp::kTwoPi * (float) i / (float) N); // periodic Hann
        // Overlap-add normalisation for Hann analysis x Hann synthesis.
        olaNorm = (float) hop / ((float) N * 0.375f) * calib[N == 2048 ? 1 : 0];
        for (int c = 0; c < 2; ++c)
        {
            std::fill (hist[c].begin(), hist[c].end(), 0.0f);
            std::fill (ola[c].begin(), ola[c].end(), 0.0f);
            dry[c].clear();
            const auto cc = (size_t) c;
            body[cc].fill (0.0f);
            phase[cc].fill (0.0f);
            lastIn[cc].fill (0.0f);
            inputRef[c] = 0; gainSmoothed[c] = 1;
            for (int k = 0; k <= N / 2; ++k) freqAdv[cc][(size_t) k] = dsp::kTwoPi * (float) k * (float) hop / (float) N;
        }
        histPos = olaPos = hopCount = 0;
        grabState = GrabState::Idle;
        // Paint band position of each bin (bands 0..31 centred at their log midpoints).
        for (int k = 0; k <= N / 2; ++k)
        {
            const double hz = std::max (1.0, (double) k * sr / (double) N);
            bandPos[(size_t) k] = (float) std::clamp (std::log (hz / 20.0) / std::log (1000.0) * kPaintBands - 0.5, 0.0, (double) kPaintBands - 1);
        }
    }

    /** Measures the FFT round-trip gain once, so output level is right whatever
        scaling convention the FFT implementation uses. */
    void calibrate() noexcept
    {
        for (int k = 0; k < 2; ++k)
        {
            auto* f = k ? fftBig.get() : fftSmall.get();
            const int size = k ? 2048 : 512;
            std::fill (work.begin(), work.end(), 0.0f);
            work[3] = 1.0f;
            f->performRealOnlyForwardTransform (work.data());
            f->performRealOnlyInverseTransform (work.data());
            calib[k] = std::abs (work[3]) > 1.0e-9f ? 1.0f / work[3] : 1.0f / (float) size;
        }
    }

    void setDecay (float decay, float shape, float silence, bool freeze) noexcept
    {
        // 0..1 maps to 50 ms .. 30 s; the top of the range holds forever.
        const bool infinite = decay >= 0.995f;
        const double T = 0.05 * std::pow (600.0, (double) decay);
        // While the room is occupied, tails stay short so the playing stays clear.
        const double playT = std::min (T * 0.15, 3.0);
        const double t = infinite && silence > 0.5f ? 1.0e9 : playT + (T - playT) * silence;
        const int half = N / 2;
        for (int k = 0; k <= half; ++k)
        {
            if (freeze) { retain[(size_t) k] = 1.0f; continue; }
            const double tilted = t * std::pow (2.0, (shape - 0.5) * 4.0 * ((double) k / half - 0.5));
            retain[(size_t) k] = (float) std::exp (-(double) hop / (sr * tilted));
        }
        // Auto-gain reference falls no faster than the body decays (energy: 2x rate).
        refRelease = infinite && silence > 0.5f ? 1.0 : std::exp (-2.0 * (double) hop / (sr * std::max (t, 0.5)));
    }

    /** Windowed FFT of the N samples ending `back` samples ago, into `work`. */
    void analyse (int c, int back) noexcept
    {
        const int size = 2 * N;
        const int start = histPos - back - N;
        for (int i = 0; i < N; ++i)
            work[(size_t) i] = hist[c][(size_t) (((start + i) % size + size) % size)] * win[(size_t) i];
        std::fill (work.begin() + N, work.begin() + 2 * N, 0.0f);
        fft->performRealOnlyForwardTransform (work.data());
    }

    static float wrap (float x) noexcept { return std::remainder (x, dsp::kTwoPi); }

    void frame (int c, bool hold, bool capture) noexcept
    {
        const int half = N / 2;
        auto& A = body[(size_t) c];
        auto& P = phase[(size_t) c];
        auto& F = freqAdv[(size_t) c];
        auto& Lp = lastIn[(size_t) c];
        const float binAdv = dsp::kTwoPi * (float) hop / (float) N;

        if (capture)
        {
            // Two consecutive frames give each bin's true frequency (phase vocoder),
            // so a grabbed sound keeps its exact pitch.
            analyse (c, hop);
            for (int k = 0; k <= half; ++k) Lp[(size_t) k] = std::atan2 (work[(size_t) (2 * k + 1)], work[(size_t) (2 * k)]);
        }
        if (! hold || capture)
            analyse (c, 0);

        rng::Rand r (rng::hash (seed ^ (uint32_t) (c * 7919), frameIndex));
        // Shimmer on the tail: a per-frame phase offset (uniform +-J) that does not
        // accumulate, so tails decorrelate (no metallic ringing) without drifting
        // in pitch. Bins that are tracking the live input get none (clean).
        const float J = (0.1f + 0.9f * smear * smear) * dsp::kPi;
        // Overlap-add level of partially decorrelated frames: coherent fraction c
        // = sin(J)/J; fully random frames keep 3/(2K) of the coherent power.
        const float coh = std::sin (J) / J;
        const float K = (float) N / (float) hop;
        const float tailComp = 1.0f / std::sqrt (coh * coh + (1.0f - coh * coh) * 1.5f / K);
        const float attack = 1.0f - smear * 0.85f;
        double frameEnergy = 0;

        for (int k = 0; k <= half; ++k)
        {
            const auto kk = (size_t) k;
            bool tracking = false;
            if (! hold || capture)
            {
                const float re = work[2 * kk], im = work[2 * kk + 1];
                const float mag = std::sqrt (re * re + im * im);
                frameEnergy += (double) mag * mag;
                const float ph = std::atan2 (im, re);
                // Learn the bin's true frequency only while it carries real signal;
                // in silence the measured phase is noise, so keep the last estimate
                // (otherwise sustained tails lose coherence and cancel out).
                if (mag > 0.25f * A[kk] && mag > 1.0e-6f)
                    F[kk] = binAdv * (float) k + wrap (ph - Lp[kk] - binAdv * (float) k);
                Lp[kk] = ph;
                if (capture) { A[kk] = mag; P[kk] = ph; tracking = false; }
                else
                {
                    const float decayed = A[kk] * retain[kk];
                    if (mag > decayed)
                    {
                        A[kk] = decayed + (mag - decayed) * attack;
                        P[kk] = ph; // follow the input while it dominates
                        tracking = true;
                    }
                    else
                    {
                        A[kk] = decayed;
                        P[kk] += F[kk];
                    }
                }
            }
            else
            {
                A[kk] *= retain[kk];
                P[kk] += F[kk];
            }
            P[kk] = wrap (P[kk]);
            trackFlag[kk] = tracking;
        }
        inputEnergy = frameEnergy;
        if (c == 0 && ! overlayMode && (! hold || capture)) publishBands();

        // Output magnitudes: the stored body, plus a light frequency blur on the
        // output only (blurring the stored body would diffuse energy every frame).
        auto& M = outMag;
        for (int k = 0; k <= half; ++k) M[(size_t) k] = A[(size_t) k];
        if (smear > 0.05f)
        {
            const float a = smear * 0.22f;
            for (int k = 1; k < half; ++k)
                M[(size_t) k] = A[(size_t) k] * (1.0f - 2.0f * a) + (A[(size_t) k - 1] + A[(size_t) k + 1]) * a;
        }

        // Sustain auto-gain: with long decays every note played piles up in the
        // body (like a held sustain pedal). Keep the body no louder than the
        // recent input. The reference only falls as fast as the decay itself,
        // so tails still hang; a freeze holds the reference and the level.
        float bodyGain = 1.0f;
        if (! overlayMode)
        {
            double eb = 0;
            for (int k = 0; k <= half; ++k) eb += (double) A[(size_t) k] * A[(size_t) k];
            auto& ref = inputRef[c];
            if (! hold)
            {
                if (inputEnergy > ref) ref = ref + (inputEnergy - ref) * 0.5;
                else ref *= refRelease;
            }
            if (eb > ref && eb > 1.0e-12) bodyGain = (float) std::sqrt (ref / eb);
            gainSmoothed[c] += (bodyGain - gainSmoothed[c]) * 0.3f;
            bodyGain = gainSmoothed[c];
        }
#if GHOST_TEST_BUILD
        if (debugFrames && c == 0)
        {
            double eb2 = 0; int tr = 0;
            for (int k = 0; k <= half; ++k) { eb2 += (double) A[(size_t) k] * A[(size_t) k]; tr += trackFlag[(size_t) k] ? 1 : 0; }
            std::printf ("    frame %u hold=%d inE=%.3e bodyE=%.3e gain=%.3f tracking=%d\n", frameIndex, (int) hold, inputEnergy, eb2, bodyGain, tr);
        }
#endif

        // Synthesis.
        for (int k = 0; k <= half; ++k)
        {
            const auto kk = (size_t) k;
            float mag = M[kk] * bodyGain;
            if (std::abs (tilt) > 1.0e-6f && k > 0)
                mag *= std::pow ((float) k * (float) sr / (float) N / 1000.0f, tilt * 0.6f);
            if (paintOn) mag *= paintWeight (k);
            float ph = P[kk];
            const float jitter = r.nextBi() * J; // drawn for every bin: keeps the sequence stable
            if (! trackFlag[kk]) { ph += jitter; mag *= tailComp; }
            work[2 * kk] = mag * std::cos (ph);
            work[2 * kk + 1] = (k == 0 || k == half) ? 0.0f : mag * std::sin (ph);
        }
        fft->performRealOnlyInverseTransform (work.data());
        for (int i = 0; i < N; ++i)
        {
            auto& o = ola[c][(size_t) ((olaPos + i) % (2 * N))];
            o = dsp::sanitize (o + work[(size_t) i] * win[(size_t) i] * olaNorm);
        }
    }

    const bool overlayMode;
    double sr = 44100.0;
    std::unique_ptr<juce::dsp::FFT> fftBig, fftSmall;
    juce::dsp::FFT* fft = nullptr;
    int quality = 0, N = 2048, hop = 512, histPos = 0, olaPos = 0, hopCount = 0;
    uint32_t frameIndex = 0, seed = 1;
    float smear = 0.5f, tilt = 0.0f, olaNorm = 1.0f;
    float calib[2] { 1.0f, 1.0f };
    bool frozenNow = false;
public:
    bool debugFrames = false; // test builds only: per-frame trace
private:
    double inputEnergy = 0, refRelease = 1.0;
    double inputRef[2] { 0, 0 };
    float gainSmoothed[2] { 1, 1 };
    GrabState grabState = GrabState::Idle;
    std::array<float, kMaxN> win {};
    std::array<float, kMaxN / 2 + 1> retain {};
    std::array<std::array<float, kMaxN / 2 + 1>, 2> body {}, phase {}, freqAdv {}, lastIn {};
    std::array<float, kMaxN / 2 + 1> outMag {}, bandPos {};
    std::array<float, kPaintBands> paint {};
    bool paintOn = false;
    float paintShift = 0.0f;
    std::array<std::atomic<float>, kPaintBands> bandLevels {};
    std::array<bool, kMaxN / 2 + 1> trackFlag {};
    std::vector<float> hist[2], ola[2], work;
    dsp::DelayLine dry[2];
    dsp::Ramp mix, wetGain;
};
} // namespace ghost
