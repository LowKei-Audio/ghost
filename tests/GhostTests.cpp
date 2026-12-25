// Ghost headless test runner.
//
// Exercises the real processor (not mocks): stability of every module and
// preset, CPU cost, latency reporting and dry alignment, bounce determinism
// across host block sizes, state round-trips, special FX and tail decay.
// Exit code is non-zero if any check fails.

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Compat.h"
#include "dsp/modules/Grave.h"
#include "dsp/modules/Hollow.h"
#include "dsp/modules/Knocker.h"
#include "dsp/modules/Limbo.h"
#include "dsp/modules/Shade.h"
#include "dsp/modules/Medium.h"
#include "dsp/modules/Ascension.h"
#include "dsp/modules/Specter.h"
#include "dsp/modules/Vortex.h"
#include "dsp/modules/Relic.h"
#include "core/Conjure.h"
#include <map>
#include <juce_events/juce_events.h>
#include <chrono>
#include <cstdio>

using namespace ghost;

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

struct TestHead final : juce::AudioPlayHead
{
    int64_t pos = 0;
    double bpm = 120.0, sr = 48000.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setBpm (bpm);
        info.setTimeInSamples (pos);
        info.setPpqPosition ((double) pos / sr * bpm / 60.0);
        return info;
    }
};

/** Deterministic test material: drum-like hits, a gliding voice and silent gaps. */
float signal (int64_t i, int ch, double sr)
{
    const double t = (double) i / sr;
    const double cycle = std::fmod (t, 4.0);
    if (cycle > 3.0) return 0.0f; // one second of silence every four (Afterlife / Haunt Silence)
    const double beat = std::fmod (t, 0.5);
    const float hit = beat < 0.08 ? (float) (std::exp (-beat * 60.0) * (rng::unit (rng::hash64 (7u + (uint32_t) ch, i)) * 2.0 - 1.0)) * 0.6f : 0.0f;
    const double f0 = 220.0 * std::pow (2.0, std::floor (std::fmod (t * 2.0, 5.0)) / 12.0) * (1.0 + 0.004 * std::sin (t * 30.0));
    float voice = 0;
    for (int h = 1; h <= 6; ++h) voice += (float) (std::sin (2.0 * 3.14159265 * f0 * h * t) / h);
    return hit + voice * 0.12f;
}

struct Render
{
    std::vector<float> l, r;
    double seconds = 0, cpuSeconds = 0;
    float peak = 0;
    bool finite = true;
    float rms (size_t from, size_t to) const
    {
        double e = 0;
        to = std::min (to, l.size());
        for (size_t i = from; i < to; ++i) e += (double) l[i] * l[i] + (double) r[i] * r[i];
        return (float) std::sqrt (e / std::max<size_t> (1, (to - from) * 2));
    }
};

std::unique_ptr<GhostProcessor> makeProcessor (double sr = 48000.0, int block = 512)
{
    auto p = std::make_unique<GhostProcessor>();
    p->setPlayConfigDetails (2, 2, sr, block);
    p->prepareToPlay (sr, block);
    return p;
}

using Hook = std::function<void (GhostProcessor&, int64_t)>;

Render render (GhostProcessor& p, double seconds, int block, Hook hook = {},
               std::function<float (int64_t, int)> input = {}, bool playing = true)
{
    const double sr = p.getSampleRate();
    TestHead head;
    head.sr = sr;
    head.playing = playing;
    p.setPlayHead (&head);
    const auto total = (int64_t) (seconds * sr);
    Render out;
    out.seconds = seconds;
    out.l.reserve ((size_t) total);
    out.r.reserve ((size_t) total);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int64_t pos = 0; pos < total; pos += block)
    {
        const int n = (int) std::min<int64_t> (block, total - pos);
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                buf.setSample (c, i, input ? input (pos + i, c) : signal (pos + i, c, sr));
        if (hook) hook (p, pos);
        head.pos = pos;
        const auto t0 = std::chrono::high_resolution_clock::now();
        p.processBlock (buf, midi);
        out.cpuSeconds += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
        for (int i = 0; i < n; ++i)
        {
            const float a = buf.getSample (0, i), b = buf.getSample (1, i);
            out.finite &= std::isfinite (a) && std::isfinite (b);
            out.peak = std::max (out.peak, std::max (std::abs (a), std::abs (b)));
            out.l.push_back (a);
            out.r.push_back (b);
        }
    }
    p.setPlayHead (nullptr);
    return out;
}

void setOnly (GhostProcessor& p, std::initializer_list<int> types)
{
    int s = 0;
    for (int t : types) p.setParamValue (slotTypePid (s++), (float) t);
    for (; s < kNumSlots; ++s) p.setParamValue (slotTypePid (s), 0.0f);
}

float maxDiff (const Render& a, const Render& b)
{
    float d = 0;
    const size_t n = std::min (a.l.size(), b.l.size());
    for (size_t i = 0; i < n; ++i)
        d = std::max (d, std::max (std::abs (a.l[i] - b.l[i]), std::abs (a.r[i] - b.r[i])));
    return d;
}

/** Frequency of the strongest spectral peak in a 16384-sample window. */
/** 1.8: a saved value is the reload's fixed point, a few float steps away on a skewed
    range (120.000023 -> 120.000061 Hz), so state checks compare relatively. */
bool sameValue (float a, float b) { return std::abs (a - b) < std::max (1.0e-5f, 1.0e-6f * std::abs (a)); }

float dominantHz (const std::vector<float>& x, size_t from, double sr, float minHz = 30.0f, float maxHz = 20000.0f, int len = 0)
{
    constexpr int order = 14, size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> w ((size_t) size * 2, 0.0f);
    // len (1.8): look at only the first len samples (zero-padded), for a short moment.
    const int n = len > 0 ? std::min (len, size) : size;
    for (int i = 0; i < n && from + (size_t) i < x.size(); ++i)
        w[(size_t) i] = x[from + (size_t) i] * (0.5f - 0.5f * std::cos (2.0f * 3.14159265f * (float) i / (float) n));
    fft.performFrequencyOnlyForwardTransform (w.data());
    int best = 1;
    best = (int) (minHz * size / sr);
    for (int k = best; k < std::min (size / 2, (int) (maxHz * size / sr)); ++k) if (w[(size_t) k] > w[(size_t) best]) best = k;
    // Parabolic interpolation on log magnitude for sub-bin accuracy.
    const float a = std::log (w[(size_t) best - 1] + 1e-12f), b = std::log (w[(size_t) best] + 1e-12f), c = std::log (w[(size_t) best + 1] + 1e-12f);
    const float den = a - 2.0f * b + c;
    const float off = std::abs (den) > 1e-12f ? std::clamp (0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f;
    return (float) (((float) best + off) * sr / size);
}

/** Level of a sine at `hz` (Goertzel), as a linear amplitude. */
float toneLevel (const std::vector<float>& x, size_t from, size_t len, double sr, float hz)
{
    const double k = 2.0 * std::cos (2.0 * 3.14159265358979 * hz / sr);
    double s1 = 0, s2 = 0;
    for (size_t i = from; i < from + len && i < x.size(); ++i) { const double s0 = x[i] + k * s1 - s2; s2 = s1; s1 = s0; }
    return (float) (2.0 * std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - k * s1 * s2)) / (double) len);
}

/** Average spectrum (Welch, 4096-point Hann windows, 50% overlap) over [from, from+len):
    returns the mean magnitude in each FFT bin. For noise-driven measurements. */
std::vector<float> avgSpectrum (const std::vector<float>& x, size_t from, size_t len)
{
    constexpr int order = 12, size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> acc ((size_t) size / 2, 0.0f), w ((size_t) size * 2);
    int frames = 0;
    for (size_t at = from; at + size <= from + len && at + size <= x.size(); at += size / 2, ++frames)
    {
        std::fill (w.begin(), w.end(), 0.0f);
        for (int i = 0; i < size; ++i)
            w[(size_t) i] = x[at + (size_t) i] * (0.5f - 0.5f * std::cos (2.0f * 3.14159265f * (float) i / (float) size));
        fft.performFrequencyOnlyForwardTransform (w.data());
        for (int k = 0; k < size / 2; ++k) acc[(size_t) k] += w[(size_t) k];
    }
    for (auto& v : acc) v /= (float) std::max (1, frames);
    return acc;
}

/** Mean spectrum level (dB) of the band lo..hi Hz, from avgSpectrum(). */
float bandDb (const std::vector<float>& spec, double sr, float lo, float hi)
{
    const double binHz = sr / (double) (spec.size() * 2);
    double e = 0; int n = 0;
    for (int k = (int) (lo / binHz); k <= (int) (hi / binHz) && k < (int) spec.size(); ++k) { e += spec[(size_t) k]; ++n; }
    return 20.0f * std::log10 ((float) (e / std::max (1, n)) + 1.0e-12f);
}
} // namespace

/** Diagnostic: where does a preset's peak come from? (GhostTests probe <preset index>) */
int probe (int index)
{
    for (int drop = -1; drop < kNumSlots; ++drop)
    {
        auto p = makeProcessor();
        p->loadFactoryPreset (index);
        if (drop >= 0)
        {
            if ((int) p->paramValue (slotTypePid (drop)) == 0) continue;
            p->setParamValue (slotTypePid (drop), 0);
        }
        auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
        const auto r = render (*p, 8.0, 512, {}, in);
        size_t at = 0;
        for (size_t i = 0; i < r.l.size(); ++i) if (std::abs (r.l[i]) > std::abs (r.l[at])) at = i;
        std::printf ("  %-26s peak %.3f at %.3f s, rms %.1f dB\n",
                     drop < 0 ? "full preset" : ("without slot " + juce::String (drop + 1)).toRawUTF8(),
                     r.peak, (double) at / 48000.0, 20.0 * std::log10 (r.rms (0, 48000 * 4)));
    }
    return 0;
}

/** Diagnostic for the "hum on initial settings" report (GhostTests hum):
    initial parameters (no preset), transport stopped like the standalone app,
    with (a) digital silence and (b) quiet room noise as input. Prints level
    and dominant frequency over time, the band gain vs input, and per-slot blame. */
int hum()
{
    auto noiseIn = [] (int64_t i, int c) // about -60 dBFS RMS white noise, like a quiet room mic
    {
        return (float) (rng::unit (rng::hash64 (99u + (uint32_t) c, i)) * 2.0 - 1.0) * 0.0017f;
    };
    auto silence = [] (int64_t, int) { return 0.0f; };
    auto report = [] (const char* title, const Render& r, const Render* in)
    {
        std::printf ("\n== %s ==\n  peak %.4f (%.1f dBFS)\n", title, r.peak, 20.0 * std::log10 (r.peak + 1e-12));
        for (int t = 0; t + 2 <= (int) r.seconds; t += 2)
        {
            const float rms = r.rms ((size_t) t * 48000, (size_t) (t + 2) * 48000);
            std::printf ("  %2d-%2d s  rms %7.1f dBFS  dominant %7.1f Hz\n", t, t + 2, 20.0 * std::log10 (rms + 1e-12),
                         rms > 1e-7f ? dominantHz (r.l, (size_t) t * 48000, 48000.0) : 0.0f);
        }
        if (in != nullptr)
        {
            std::printf ("  band gain (out vs in, last 8 s):\n");
            for (float f : { 100.f, 200.f, 400.f, 700.f, 1000.f, 1500.f, 2000.f, 3000.f, 4000.f, 6000.f, 8000.f, 12000.f })
            {
                const size_t from = r.l.size() - 48000 * 8, len = 48000 * 8;
                const float go = toneLevel (r.l, from, len, 48000.0, f), gi = toneLevel (in->l, from, len, 48000.0, f);
                std::printf ("    %6.0f Hz  %+6.1f dB\n", f, 20.0 * std::log10 ((go + 1e-12) / (gi + 1e-12)));
            }
        }
    };

    Render inRec; // the noise input itself, for band gain
    for (int64_t i = 0; i < 48000 * 20; ++i) { inRec.l.push_back (noiseIn (i, 0)); inRec.r.push_back (noiseIn (i, 1)); }

    {
        auto p = makeProcessor();
        report ("initial settings, digital silence, transport stopped", render (*p, 20.0, 512, {}, silence, false), nullptr);
    }
    {
        auto p = makeProcessor();
        report ("initial settings, -60 dBFS room noise, transport stopped", render (*p, 20.0, 512, {}, noiseIn, false), &inRec);
    }
    {
        auto p = makeProcessor();
        report ("initial settings, -60 dBFS room noise, transport playing", render (*p, 20.0, 512, {}, noiseIn, true), &inRec);
    }
    std::printf ("\n== blame: initial settings, room noise, one slot removed at a time ==\n");
    for (int drop = 0; drop < kNumSlots; ++drop)
    {
        auto p = makeProcessor();
        const int type = (int) p->paramValue (slotTypePid (drop));
        if (type == 0) continue;
        p->setParamValue (slotTypePid (drop), 0);
        const auto r = render (*p, 20.0, 512, {}, noiseIn, false);
        std::printf ("  without slot %d (%-11s) last 4 s rms %7.1f dBFS, dominant %7.1f Hz\n", drop + 1, moduleInfo (type).name,
                     20.0 * std::log10 (r.rms (r.l.size() - 4 * 48000, r.l.size()) + 1e-12), dominantHz (r.l, r.l.size() - 16384, 48000.0));
    }
    std::printf ("\n== each module alone at its initial settings, room noise ==\n");
    for (int t = 1; t < MT_Count; ++t)
    {
        auto p = makeProcessor();
        setOnly (*p, { t });
        const auto r = render (*p, 20.0, 512, {}, noiseIn, false);
        std::printf ("  %-12s last 4 s rms %7.1f dBFS, dominant %7.1f Hz\n", moduleInfo (t).name,
                     20.0 * std::log10 (r.rms (r.l.size() - 4 * 48000, r.l.size()) + 1e-12), dominantHz (r.l, r.l.size() - 16384, 48000.0));
    }
    return 0;
}

/** Diagnostic: host playhead behaviours (GhostTests hosts). Initial settings, music-like
    input. Each odd host is compared with a clean host; the error is reported with
    its dominant frequency (a block-rate buzz shows as sr/block Hz). */
struct OddHead final : juce::AudioPlayHead
{
    bool playing = true, hasPos = true, hasPpq = true, hasBpm = true;
    int64_t pos = 0; double ppq = 0, bpm = 120;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        if (hasBpm) info.setBpm (bpm);
        if (hasPos) info.setTimeInSamples (pos);
        if (hasPpq) info.setPpqPosition (ppq);
        return info;
    }
};

int hosts()
{
    const double sr = 44100.0;
    struct Case { const char* name; int block; std::function<void (OddHead&, int64_t blockIndex, int64_t truePos)> head; };
    const Case cases[] = {
        { "clean host, block 512", 512, [] (OddHead& h, int64_t, int64_t p) { h.pos = p; h.ppq = (double) p / 44100.0 * 2.0; } },
        { "position frozen while playing", 512, [] (OddHead& h, int64_t, int64_t) { h.pos = 0; h.ppq = 0; } },
        { "position at 48k rate (host sr mismatch)", 512, [] (OddHead& h, int64_t, int64_t p) { h.pos = p * 48000 / 44100; h.ppq = (double) p / 44100.0 * 2.0; } },
        { "position updates every 2nd block", 256, [] (OddHead& h, int64_t b, int64_t p) { h.pos = p - (b % 2) * 256; h.ppq = (double) h.pos / 44100.0 * 2.0; } },
        { "position jitters +-1 sample", 512, [] (OddHead& h, int64_t b, int64_t p) { h.pos = p + (b % 2 ? 1 : -1); h.ppq = (double) p / 44100.0 * 2.0; } },
        { "no position, ppq only", 512, [] (OddHead& h, int64_t, int64_t p) { h.hasPos = false; h.ppq = (double) p / 44100.0 * 2.0; } },
        { "playing, no position, no ppq, no bpm", 512, [] (OddHead& h, int64_t, int64_t) { h.hasPos = h.hasPpq = h.hasBpm = false; } },
        { "bpm 0 reported", 512, [] (OddHead& h, int64_t, int64_t p) { h.pos = p; h.bpm = 0; h.ppq = 0; } },
        { "clean host, block 128", 128, [] (OddHead& h, int64_t, int64_t p) { h.pos = p; h.ppq = (double) p / 44100.0 * 2.0; } },
        { "frozen position, block 128", 128, [] (OddHead& h, int64_t, int64_t) { h.pos = 0; h.ppq = 0; } },
    };
    auto run = [sr] (const Case& c)
    {
        auto p = makeProcessor (sr, c.block);
        OddHead head;
        p->setPlayHead (&head);
        juce::AudioBuffer<float> buf (2, c.block);
        juce::MidiBuffer midi;
        std::vector<float> out;
        const int64_t total = (int64_t) (sr * 12.0);
        for (int64_t pos = 0, b = 0; pos < total; pos += c.block, ++b)
        {
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < c.block; ++i) buf.setSample (ch, i, signal (pos + i, ch, sr));
            c.head (head, b, pos);
            p->processBlock (buf, midi);
            for (int i = 0; i < c.block; ++i) out.push_back (buf.getSample (0, i));
        }
        p->setPlayHead (nullptr);
        return out;
    };
    const auto ref512 = run (cases[0]), ref128 = run (cases[8]);
    for (auto& c : cases)
    {
        const auto out = run (c);
        const auto& ref = c.block == 128 ? ref128 : ref512;
        // Error vs the clean host over 4-12 s, and the level inside the silent gap (7.1-7.9 s).
        std::vector<float> err (out.size());
        double e = 0, r = 0;
        for (size_t i = (size_t) (sr * 4); i < out.size(); ++i) { err[i] = out[i] - ref[i]; e += err[i] * err[i]; r += ref[i] * ref[i]; }
        double gap = 0; size_t gn = 0;
        for (size_t i = (size_t) (sr * 7.1); i < (size_t) (sr * 7.9); ++i) { gap += out[i] * out[i]; ++gn; }
        std::printf ("  %-42s error vs clean %7.1f dB (rel)  error tone %7.1f Hz  in-gap level %7.1f dBFS\n", c.name,
                     10.0 * std::log10 (e / std::max (r, 1e-20) + 1e-20), dominantHz (err, (size_t) (sr * 5), sr),
                     10.0 * std::log10 (gap / (double) gn + 1e-20));
    }
    return 0;
}

/** Diagnostic: Ectoplasm envelope around the silence onset at 3.0 s. */
int probeEcto (float decay, float smear, int quality, bool haunt)
{
    auto p = makeProcessor();
    setOnly (*p, { MT_Ectoplasm });
    p->setParamValue (EC_MIX, 1); p->setParamValue (EC_DECAY, decay); p->setParamValue (EC_SMEAR, smear);
    p->setParamValue (EC_QUALITY, (float) quality); p->setParamValue (EC_AUTOCAP, haunt ? 1.0f : 0.0f);
    p->setParamValue (GL_OUTPUT, -12.0f); // keep the limiter out of the way
    const bool fade = std::getenv ("GHOST_FADE") != nullptr;
    auto in = [fade] (int64_t i, int)
    {
        const double t = (double) i / 48000.0;
        float g = t < 3.0 ? 1.0f : 0.0f;
        if (fade) g = (float) std::clamp ((3.0 - t) / 0.01 + 1.0, 0.0, 1.0);
        float v = 0;
        for (int h = 1; h <= 6; ++h) v += (float) std::sin (2.0 * 3.14159265358979 * 220.0 * h * t) / (float) h;
        return v * 0.15f * g;
    };
    const auto r = render (*p, 3.12, 512, [] (GhostProcessor& proc, int64_t pos)
    {
        if (auto* e = dynamic_cast<Ectoplasm*> (proc.engine.moduleForTest (MT_Ectoplasm)))
            e->debugFrames = std::getenv ("GHOST_TRACE") != nullptr && pos >= (int64_t) (2.96 * 48000) && pos < (int64_t) (3.03 * 48000);
    }, in);
    for (double t = 2.90; t < 3.10; t += 0.02)
    {
        float pk = 0;
        for (size_t i = (size_t) (t * 48000); i < (size_t) ((t + 0.02) * 48000); ++i) pk = std::max (pk, std::abs (r.l[i]));
        std::printf ("  %.2f s  peak %6.1f dB  rms %6.1f dB\n", t, 20.0 * std::log10 (pk * 3.98 + 1e-9),
                     20.0 * std::log10 (r.rms ((size_t) (t * 48000), (size_t) ((t + 0.02) * 48000)) * 3.98 + 1e-9));
    }
    return 0;
}

/** Renders the editor to a PNG while audio plays:
    GhostTests shot <preset> <file> [tab] [manifest] [slot] [standalone] [pro] [light] */
juce::StringArray shotFlags;   // 1.5: extra screenshot flags (lane2, chance, ratchet, paint, bands)

int screenshot (int preset, const juce::String& file, int tab, float manifestAmt, int slot, bool standalone, bool pro, bool light, bool lock = false)
{
    if (standalone) juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
    auto p = makeProcessor();
    if (shotFlags.contains ("scenes"))   // 1.6: three stored Scenes, the second one active
    {
        for (int k : { 0, 1, 2 }) { p->loadFactoryPreset (preset + k); p->storeScene (k); }
        p->storeScene (5);
        p->loadFactoryPreset (preset + 1); p->storeScene (1);
    }
    p->loadFactoryPreset (preset);
    if (manifestAmt >= 0) p->setParamValue (GL_MANIFEST, manifestAmt);
    p->ui.selectedSlot = slot;
    p->ui.rightTab = tab;
    if (lock) p->setSlotLocked (slot, true);   // 1.3: show a Conjure lock
    if (tab == 0) { p->summonCorners(); p->setParamValue (GL_OUIJA_ON, 1); p->setParamValue (GL_OUIJA_X, 0.3f); p->setParamValue (GL_OUIJA_Y, 0.65f); }
    p->setParamValue (GL_ROOM_X, -0.35f);
    p->setParamValue (GL_ROOM_DEPTH, 0.3f);
    p->ui.proMode = pro;
    if (shotFlags.contains ("xymorph"))   // 1.7: the Scene Morph view, on, between four Scenes
    {
        p->ui.scenesView = 1;
        p->setParamValue (SM_A, 1.0f); p->setParamValue (SM_B, 2.0f); p->setParamValue (SM_C, 3.0f); p->setParamValue (SM_D, 6.0f);
        p->setParamValue (SM_X, 0.35f); p->setParamValue (SM_Y, 0.6f);
        p->setParamValue (SM_ON, 1.0f);
        p->syncMorphCorners();
    }
    std::unique_ptr<GhostEditor> ed (dynamic_cast<GhostEditor*> (p->createEditor()));
    theme::apply (! light); // fixed theme for the docs, whatever the machine's setting
    ed->frameForTest();
    ed->setSize (GhostContent::kWidth, GhostContent::kHeight + (standalone ? GhostContent::kStandaloneBar : 0));
    ed->showTabForTest (tab);
    if (shotFlags.contains ("solo")) p->toggleListen (slot, 0);   // 1.8: the Solo banner
    if (shotFlags.contains ("lane2")) p->ui.ritualLane = 1;
    if (shotFlags.contains ("chance")) ed->contentForTest().ritualViewForTest (1);
    if (shotFlags.contains ("ratchet")) ed->contentForTest().ritualViewForTest (2);
    if (shotFlags.contains ("paint")) ed->contentForTest().paintForTest (true);
    TestHead head;
    p->setPlayHead (&head);
    juce::AudioBuffer<float> buf (2, 1600);
    juce::MidiBuffer midi;
    int64_t pos = 0;
    for (int frame = 0; frame < 75; ++frame) // 2.5 s of audio, one GUI frame per 1/30 s
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 1600; ++i) buf.setSample (c, i, signal (pos + i, c, 48000.0));
        head.pos = pos;
        p->processBlock (buf, midi);
        pos += 1600;
        ed->tickForTest (1.0f / 30.0f);
    }
    p->setPlayHead (nullptr);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds());
    juce::File out (file);
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat png;
    const bool ok = os.openedOk() && png.writeImageToStream (img, os);
    std::printf ("screenshot %s: %s (%dx%d)\n", ok ? "written" : "FAILED", file.toRawUTF8(), img.getWidth(), img.getHeight());
    ed.reset();
    return ok ? 0 : 1;
}


// ---- Static (Serato report, Nov 2026) -----------------------------------------
// Clicks on loop wraps, transport restarts, host resets and sound changes. A held,
// harmonically rich tone plays through the real processor with a scripted host
// playhead; a click shows up as a spike in the fourth difference of the output
// (steps and kinks stand out of it at any level, a smooth sound's own curve does
// not), measured against the sharpest moment each sound makes on its own.
struct StaticRun
{
    static constexpr double fs = 48000.0;
    static constexpr int block = 512;
    struct Head final : juce::AudioPlayHead
    {
        int64_t pos = 0; double bpm = 120.0; bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setIsPlaying (playing);
            info.setBpm (bpm);
            info.setTimeInSamples (pos);
            info.setPpqPosition ((double) pos / fs * bpm / 60.0);
            return info;
        }
    };
    GhostProcessor& p;
    Head head;
    std::vector<float> l, r;
    double phase = 0;
    explicit StaticRun (GhostProcessor& proc) : p (proc) { p.setPlayHead (&head); }
    ~StaticRun() { p.setPlayHead (nullptr); }

    void play (int blocks, bool advance = true)
    {
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                const double fadeIn = std::min (1.0, (double) (l.size() + (size_t) i) / 2400.0);
                const float v = (float) (0.3 * fadeIn * (std::sin (phase) + 0.4 * std::sin (2 * phase) + 0.2 * std::sin (3 * phase)));
                phase += 2.0 * 3.14159265358979 * 233.08 / fs;
                buf.setSample (0, i, v); buf.setSample (1, i, v);
            }
            p.processBlock (buf, midi);
            l.insert (l.end(), buf.getReadPointer (0), buf.getReadPointer (0) + block);
            r.insert (r.end(), buf.getReadPointer (1), buf.getReadPointer (1) + block);
            if (advance && head.playing) head.pos += block;
        }
    }
    float d (int i) const
    {
        if (i < 4 || i >= (int) l.size()) return 0.0f;
        auto d4 = [i] (const std::vector<float>& x) { const auto k = (size_t) i; return std::abs (x[k] - 4 * x[k - 1] + 6 * x[k - 2] - 4 * x[k - 3] + x[k - 4]); };
        return std::max (d4 (l), d4 (r));
    }
    // The event at `at` (+ `after` samples) against the sound's sharpest moments
    // before and after it. Floor: a step under ~-75 dBFS under a loud tone is no click.
    float spike (int at, int after, int refBefore, int refAfter) const
    {
        float ref = 1.0e-3f, m = 0.0f;
        for (int i = at - refBefore; i < at - 2 * block; ++i) ref = std::max (ref, d (i));
        for (int i = at + after + block; i < at + after + refAfter; ++i) ref = std::max (ref, d (i));
        for (int i = at - 16; i < at + after; ++i) m = std::max (m, d (i));
        return m / ref;
    }
    bool finite() const
    {
        for (size_t i = 0; i < l.size(); ++i) if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) return false;
        return true;
    }
};

int staticSuite (bool verbose)
{
    const int before = failures;
    constexpr float kChangeLimit = 1.25f, kWrapLimit = 2.5f;
    float worstWrap = 0, worstRestart = 0, worstReset = 0, worstChange = 0;
    int bad = 0;
    auto report = [&] (const juce::String& what, float ratio, float limit, float& worst)
    {
        worst = std::max (worst, ratio);
        const bool ok = ratio < limit;
        if (! ok) ++bad;
        if (! ok || verbose) std::printf ("    %-52s %7.2f %s\n", what.toRawUTF8(), ratio, ok ? "ok" : "CLICK");
    };

    // 1. Loop wraps, restarts and host resets over sound, for every factory preset.
    const auto& presets = factoryPresets();
    const int loopBlocks = (int) (4 * 0.5 * StaticRun::fs) / StaticRun::block;   // 4 beats at 120 BPM
    for (int k = 0; k < (int) presets.size(); ++k)
        for (int kind = 0; kind < 4; ++kind)   // 0 wrap, 1 wrap with a "stopped" block, 2 restart, 3 host reset()
        {
            auto p = makeProcessor (StaticRun::fs, StaticRun::block);
            p->loadFactoryPreset (k);
            StaticRun run (*p);
            run.play (loopBlocks);
            const int at = (int) run.l.size();
            if (kind == 0) run.head.pos = 0;
            if (kind == 1) { run.head.playing = false; run.play (1, false); run.head.playing = true; run.head.pos = 0; }
            if (kind == 2) { run.head.playing = false; run.play (8, false); run.head.playing = true; run.head.pos = (int64_t) StaticRun::fs / 2; }
            if (kind == 3) p->reset();
            run.play (loopBlocks);
            if (! run.finite()) { ++bad; std::printf ("    %s: NaN/Inf\n", presets[(size_t) k].name.toRawUTF8()); continue; }
            const int window = kind == 2 ? 10 * StaticRun::block : 3 * StaticRun::block;
            const int ref = loopBlocks * StaticRun::block * 3 / 4;
            static const char* kinds[] = { "wrap", "wrap + stopped block", "restart", "host reset" };
            report (presets[(size_t) k].name + ": " + kinds[kind], run.spike (at, window, ref, ref), kWrapLimit,
                    kind <= 1 ? worstWrap : kind == 2 ? worstRestart : worstReset);
        }

    // 2. Sound changes while playing: every factory preset, host programs, A/B and
    //    host state loads (Serato's own preset browser loads that way).
    {
        auto p = makeProcessor (StaticRun::fs, StaticRun::block);
        StaticRun run (*p);
        const int segment = 112;   // ~1.2 s per sound
        std::vector<std::pair<int, juce::String>> changes;
        auto change = [&] (const juce::String& name, const std::function<void()>& f)
        {
            changes.push_back ({ (int) run.l.size(), name });
            f();
            run.play (segment);
        };
        run.play (segment);
        for (int k = 1; k < (int) presets.size(); ++k)
            change ("preset " + presets[(size_t) k].name, [&] { p->loadFactoryPreset (k); });
        for (int k : { 3, 17, 29 })
            change ("host program " + p->getProgramName (k), [&] { p->setCurrentProgram (k); });
        p->copyActiveToOtherSlot();
        p->loadFactoryPreset (7);
        change ("A/B to A", [&] { p->selectSlot (0); });
        change ("A/B to B", [&] { p->selectSlot (1); });
        for (int k : { 5, 21, 33 })
        {
            auto other = makeProcessor (StaticRun::fs, StaticRun::block);
            other->loadFactoryPreset (k);
            juce::MemoryBlock mb;
            other->getStateInformation (mb);
            change ("host state load (" + presets[(size_t) k].name + ")", [&, mb] { p->setStateInformation (mb.getData(), (int) mb.getSize()); });
        }
        if (! run.finite()) { ++bad; std::printf ("    NaN/Inf in sound changes\n"); }
        const int seg = segment * StaticRun::block;
        for (const auto& [at, name] : changes)
            report (name, run.spike (at, 8 * StaticRun::block, seg - 8 * StaticRun::block, seg - 10 * StaticRun::block), kChangeLimit, worstChange);
    }

    std::printf ("  worst: wrap %.2f, restart %.2f, host reset %.2f, sound change %.2f\n", worstWrap, worstRestart, worstReset, worstChange);
    check (bad == 0, juce::String ("no clicks on loop wraps, restarts, host resets and sound changes (")
                         + juce::String (bad) + " event(s) over the limit)");
    return failures - before;
}


// ---- Release compatibility (see Compat.h) ----------------------------------
int compatWrite (const char* path)
{
    std::FILE* f = std::fopen (path, "w");
    if (f == nullptr) return 1;
    std::fprintf (f, "# Ghost reference renders (tests/Compat.h), written by GhostTests compatwrite.\n");
    const auto& presets = factoryPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        auto p = compat::fresh();
        p->setCurrentProgram (i);
        compat::write (f, "preset", presets[(size_t) i].name, compat::render (*p));
    }
    for (int s = 0; s < compat::kSessions; ++s)
    {
        auto src = compat::fresh();
        compat::makeSession (*src, s);
        juce::MemoryBlock blob;
        src->getStateInformation (blob);
        std::fprintf (f, "state %d %s\n", s, blob.toBase64Encoding().toRawUTF8());
        auto a = compat::fresh();
        a->setStateInformation (blob.getData(), (int) blob.getSize());
        compat::write (f, "session", juce::String (s), compat::render (*a));
    }
    std::fclose (f);
    std::printf ("wrote %s\n", path);
    return 0;
}

int compatCheck (const char* path)
{
    juce::StringArray lines;
    juce::File (path).readLines (lines);
    if (lines.isEmpty()) { std::printf ("no references at %s\n", path); return 1; }
    const auto& presets = factoryPresets();
    std::map<juce::String, juce::MemoryBlock> states;
    int presetIndex = 0, checked = 0, bad = 0;
    double worst = 0;
    for (int i = 0; i + 1 < lines.size(); ++i)
    {
        const auto head = juce::StringArray::fromTokens (lines[i], " ", {});
        if (head.size() < 2) continue;
        if (head[0] == "state") { states[head[1]].fromBase64Encoding (head[2]); continue; }
        if (head[0] != "preset" && head[0] != "session") continue;
        std::vector<double> want;
        for (auto& t : juce::StringArray::fromTokens (lines[++i], " ", {})) if (t.isNotEmpty()) want.push_back (t.getDoubleValue());
        auto p = compat::fresh();
        juce::String what = head[0] + " " + head[1];
        if (head[0] == "preset")
        {
            // 1.1 presets keep their program numbers (new presets are appended).
            const bool same = presetIndex < (int) presets.size() && presets[(size_t) presetIndex].name.replace (" ", "_") == head[1];
            if (! same) { ++bad; std::printf ("  [FAIL] preset %d is no longer %s\n", presetIndex, head[1].toRawUTF8()); }
            p->setCurrentProgram (presetIndex++);
        }
        else
        {
            // Set the 1.2 controls away from their defaults first: an older session must
            // still load as it sounded (missing parameters load at their defaults).
            p->setParamValue (GL_DETECT, 1.0f);
            p->setParamValue (GL_MANIFEST_MODE, 1.0f);
            p->setParamValue (BR_SOURCE, 1.0f);
            const auto& blob = states[head[1]];
            p->setStateInformation (blob.getData(), (int) blob.getSize());
        }
        const auto got = compat::render (*p);
        double d = got.size() == want.size() ? 0.0 : 1.0e9;
        for (size_t k = 0; k < std::min (got.size(), want.size()); ++k) d = std::max (d, std::abs (got[k] - want[k]));
        worst = std::max (worst, d);
        ++checked;
        // 1e-12: the stored text round-trips samples exactly; the RMS values (doubles) to ~1e-18.
        if (d > 1.0e-12) { ++bad; std::printf ("  [FAIL] %s differs by %.3g\n", what.toRawUTF8(), d); }
    }
    std::printf ("  compat: %d renders checked, %d differ, worst difference %.3g (%s)\n", checked, bad, worst,
                 worst <= 1.0e-12 ? "identical" : "NOT identical");
    return bad == 0 ? 0 : 1;
}

/** Diagnostic (1.3): a preset's sharpest moments in steady playback (no change), per second (GhostTests steadymax <preset> <seconds>). */
int steadyMax (int k, int seconds)
{
    auto p = makeProcessor (StaticRun::fs, StaticRun::block);
    p->loadFactoryPreset (k);
    StaticRun run (*p);
    run.play ((int) (StaticRun::fs * (seconds + 1)) / StaticRun::block);
    for (int sec = 1; sec <= seconds; ++sec)
    {
        float m = 0;
        for (int i = sec * 48000; i < (sec + 1) * 48000 && i < (int) run.l.size(); ++i) m = std::max (m, run.d (i));
        std::printf ("  second %d: sharpest %.5f\n", sec, m);
    }
    return 0;
}

/** Diagnostic (1.3): conjured sounds saved and loaded, for `count` seeds; prints any
    parameter that does not come back (GhostTests conjuresave <count>). */
int conjureSave (int count, bool background = false)
{
    int bad = 0;
    for (int k = 1; k <= count; ++k)
    {
        auto p = makeProcessor();
        if (background)
        {
            p->conjure (true);
            while (p->isConjuring()) { juce::Thread::sleep (5); p->applyPendingConjure(); }
        }
        else p->conjureNow ((k & 1) != 0, (uint32_t) k * 2654435761u);
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        auto q = makeProcessor();
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (! sameValue (p->paramValue (i), q->paramValue (i)))
            {
                ++bad;
                std::printf ("  seed %d: %s %.6f saved, %.6f loaded\n", k, spec (i).id, p->paramValue (i), q->paramValue (i));
            }
    }
    std::printf ("%d mismatches\n", bad);
    return bad == 0 ? 0 : 1;
}

/** Diagnostic (1.3): presets `a` .. `b` in a row over the static test's held tone, as
    the static check plays them. For each change: the ratio the check reports, and where
    the sharpest sample of the change window is (GhostTests changeprobe <a> <b>). */
/** Diagnostic (1.6): save, load into a fresh instance, save again; the bytes must match (clap-validator). */
int stateProbe (bool randomise, bool pump)
{
    auto a = makeProcessor();
    if (randomise)
    {
        juce::Random r (7);
        for (auto* prm : a->getParameters()) prm->setValueNotifyingHost (r.nextFloat());
    }
    if (pump) for (int k = 0; k < 10; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
    juce::MemoryBlock s1, s2;
    a->getStateInformation (s1);
    auto b = makeProcessor();
    b->setStateInformation (s1.getData(), (int) s1.getSize());
    if (pump) for (int k = 0; k < 10; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
    b->getStateInformation (s2);
    const bool same = s1 == s2;
    std::printf ("  state round trip (random %d, pump %d): %s (%d / %d bytes)\n", (int) randomise, (int) pump, same ? "identical" : "DIFFERS", (int) s1.getSize(), (int) s2.getSize());
    if (! same)
    {
        auto x1 = juce::AudioProcessor::getXmlFromBinary (s1.getData(), (int) s1.getSize());
        auto x2 = juce::AudioProcessor::getXmlFromBinary (s2.getData(), (int) s2.getSize());
        juce::File ("/tmp/st1.xml").replaceWithText (x1->toString());
        juce::File ("/tmp/st2.xml").replaceWithText (x2->toString());
    }
    return same ? 0 : 1;
}

int changeProbe (int a, int b)
{
    auto p = makeProcessor (StaticRun::fs, StaticRun::block);
    StaticRun run (*p);
    const int segment = 112, blk = StaticRun::block, seg = segment * blk;
    p->loadFactoryPreset (a);
    run.play (segment);
    std::vector<int> ats;
    for (int k = a + 1; k <= b; ++k) { ats.push_back ((int) run.l.size()); p->loadFactoryPreset (k); run.play (segment); }
    for (size_t c = 0; c < ats.size(); ++c)
    {
        const int at = ats[c];
        const float ratio = run.spike (at, 8 * blk, seg - 8 * blk, seg - 10 * blk);
        float m = 0; int where = 0;
        for (int i = at - 16; i < at + 8 * blk; ++i) if (run.d (i) > m) { m = run.d (i); where = i - at; }
        std::printf ("  -> %-24s ratio %.2f, sharpest %.5f at %+d samples\n", factoryPresets()[(size_t) (a + 1 + (int) c)].name.toRawUTF8(), ratio, m, where);
        if (std::getenv ("GHOST_PROBE_DUMP"))
            for (int i = at + where - 400; i <= at + where + 40; i += (i < at + where - 20 ? 20 : 1))
                std::printf ("    %+d: %.6f  d %.6f\n", i - at, run.l[(size_t) i], run.d (i));
    }
    return 0;
}

/** Diagnostic (1.7): Limbo's Freeze switched on, then off, under a held tone (GhostTests limboprobe). */
int limboProbe()
{
    auto p = makeProcessor (StaticRun::fs, StaticRun::block);
    p->loadFactoryPreset (104);
    if (std::getenv ("LP_ONLY")) { setOnly (*p, { MT_Limbo }); p->setParamValue (LB_VOICE, 0.0f); p->setParamValue (LB_DRIFT, 0.0f); p->setParamValue (LB_MIX, 1.0f); }
    StaticRun run (*p);
    run.play (100);
    const int on = (int) run.l.size();
    p->setParamValue (LB_FREEZE, 1.0f);
    run.play (100);
    const int off = (int) run.l.size();
    p->setParamValue (LB_FREEZE, 0.0f);
    run.play (100);
    for (auto [name, at] : { std::pair<const char*, int> { "steady", on - 30000 }, { "on", on }, { "off", off } })
    {
        float m = 0; int where = 0;
        for (int i = at; i < at + 20000; ++i) if (run.d (i) > m) { m = run.d (i); where = i - at; }
        std::printf ("  %s: sharpest %.6f at %+d\n", name, m, where);
        if (std::getenv ("LP_DUMP") && std::string (name) == "on") for (int i = at + where - 8; i <= at + where + 4; ++i) std::printf ("    %+d: %.6f d %.6f\n", i - at, run.l[(size_t) i], run.d (i));
    }
    return 0;
}

/** Diagnostic (1.5): where a preset's loop wrap is sharpest (GhostTests wrapprobe <preset>). */
int wrapProbe (int k)
{
    auto p = makeProcessor (StaticRun::fs, StaticRun::block);
    p->loadFactoryPreset (k);
    StaticRun run (*p);
    const int loopBlocks = (int) (4 * 0.5 * StaticRun::fs) / StaticRun::block;
    run.play (loopBlocks);
    const int at = (int) run.l.size();
    run.head.pos = 0;
    run.play (loopBlocks);
    float m = 0; int where = 0;
    for (int i = at - 16; i < at + 3 * StaticRun::block; ++i) if (run.d (i) > m) { m = run.d (i); where = i - at; }
    float ref = 0; int refAt = 0;
    for (int i = at - loopBlocks * StaticRun::block * 3 / 4; i < at - 2 * StaticRun::block; ++i) if (run.d (i) > ref) { ref = run.d (i); refAt = i - at; }
    std::printf ("  sharpest %.6f at %+d; before it %.6f at %+d\n", m, where, ref, refAt);
    for (int i = at + where - 6; i <= at + where + 6; ++i) std::printf ("    %+d: %.6f  d4 %.6f\n", i - at, run.l[(size_t) i], run.d (i));
    return 0;
}

/** 1.3: Banshee, Rigor, Ritual and Conjure (`GhostTests 1.3` runs only these). */
void tests13()
{
    std::printf ("\n== 1.3: Banshee, Rigor, Ritual ==\n");
    {
        constexpr double sr = 48000.0;
        const auto noiseIn = [] (int64_t i, int c) -> float { return (float) (rng::unit (rng::hash64 (91u + (uint32_t) c, i)) * 2.0 - 1.0) * 0.25f; };
        auto banshee = [&] (float vowel, float voice, float extra = -1.0f)
        {
            auto p = makeProcessor (sr, 512);
            setOnly (*p, { MT_Banshee });
            p->setParamValue (BN_MIX, 1.0f);
            p->setParamValue (BN_VOWEL, vowel);
            p->setParamValue (BN_VOICE, voice);
            if (extra >= 0.0f) p->setParamValue (BN_SHRIEK, extra);
            return render (*p, 3.0, 512, {}, noiseIn);
        };
        {
            // Vowel A: the strongest band is F1 (650 Hz), far above the gap below F2.
            const auto r = banshee (0.0f, 0.0f);
            const auto sp = avgSpectrum (r.l, 48000, 96000);
            const float f1 = bandDb (sp, sr, 600, 700), gap = bandDb (sp, sr, 1600, 2100);
            check (r.finite && f1 - gap > 10.0f, "Banshee A: a formant at 650 Hz (" + juce::String (f1 - gap, 1) + " dB above 1.6-2.1 kHz)");
            // Level: the auto-gain holds the wet path near the input's level.
            const float in = 0.25f / std::sqrt (3.0f);
            const float lvl = 20.0f * std::log10 (r.rms (48000, 144000) / in);
            check (std::abs (lvl) < 3.0f, "Banshee: wet level within 3 dB of the input (" + juce::String (lvl, 1) + " dB)");
        }
        {
            // Vowel I: F1 low (290 Hz), F2 high (1870 Hz); the A formant at 650 Hz is gone.
            const auto r = banshee (2.0f, 0.0f);
            const auto sp = avgSpectrum (r.l, 48000, 96000);
            const float f1 = bandDb (sp, sr, 260, 320), f2 = bandDb (sp, sr, 1800, 1950), a1 = bandDb (sp, sr, 600, 700);
            check (f1 - a1 > 6.0f && f2 - a1 > 0.0f, "Banshee I: formants at 290 Hz and 1.87 kHz, not 650 Hz ("
                       + juce::String (f1 - a1, 1) + " / " + juce::String (f2 - a1, 1) + " dB)");
        }
        {
            // Voice +12: every formant an octave up (A's F1 at 1.3 kHz).
            const auto r = banshee (0.0f, 12.0f);
            const auto sp = avgSpectrum (r.l, 48000, 96000);
            const float up = bandDb (sp, sr, 1200, 1400), old = bandDb (sp, sr, 600, 700);
            check (up - old > 6.0f, "Banshee Voice +12: F1 moves to 1.3 kHz (" + juce::String (up - old, 1) + " dB above 650 Hz)");
            const auto s = banshee (0.0f, 0.0f, 1.0f);
            check (s.finite && s.peak <= 1.0f, "Banshee Shriek 100%: finite, under 0 dBFS (peak " + juce::String (s.peak, 2) + ")");
        }
        {
            // Bit-identical at any block size (the breath noise is seeded from the timeline).
            auto a = makeProcessor (sr, 512), b = makeProcessor (sr, 61);
            for (auto* p : { a.get(), b.get() }) { setOnly (*p, { MT_Banshee }); p->setParamValue (BN_WHISPER, 0.7f); p->setParamValue (BN_VOWEL, 1.3f); }
            check (maxDiff (render (*a, 2.0, 512), render (*b, 2.0, 61)) == 0.0f, "Banshee with Whisper: bit-identical at block sizes 512 and 61");
        }

        // Rigor on hits: a 300 Hz tone burst every 0.5 s with a 120 ms decay.
        const auto hits = [] (int64_t i, int) -> float
        {
            const double t = std::fmod ((double) i / 48000.0, 0.5);
            return (float) (0.3 * std::exp (-t / 0.12) * std::sin (2.0 * 3.14159265 * 300.0 * t));
        };
        auto rigor = [&] (float attack, float sustain)
        {
            auto p = makeProcessor (sr, 512);
            setOnly (*p, { MT_Rigor });
            p->setParamValue (RG_MIX, 1.0f);
            p->setParamValue (RG_ATTACK, attack);
            p->setParamValue (RG_SUSTAIN, sustain);
            return render (*p, 3.0, 512, {}, hits);
        };
        const auto dry = rigor (0.0f, 0.0f);
        {
            // Window inside a hit (latency is 32 samples): onset 0-4 ms, tail 150-300 ms.
            auto win = [] (const Render& r, double a, double b) { return r.rms ((size_t) (48000 * (1.0 + a) + 32), (size_t) (48000 * (1.0 + b) + 32)); };
            const float in0 = win (dry, 0.0005, 0.004), tail0 = win (dry, 0.15, 0.3);
            const auto punch = rigor (1.0f, 0.0f), soft = rigor (-1.0f, 0.0f), longer = rigor (0.0f, 1.0f), tight = rigor (0.0f, -1.0f);
            const float dbPunch = 20.0f * std::log10 (win (punch, 0.0005, 0.004) / in0);
            const float dbSoft  = 20.0f * std::log10 (win (soft, 0.0005, 0.004) / in0);
            const float dbLong  = 20.0f * std::log10 (win (longer, 0.15, 0.3) / tail0);
            const float dbTight = 20.0f * std::log10 (win (tight, 0.15, 0.3) / tail0);
            check (dbPunch > 4.0f, "Rigor Attack +100%: the onset louder (" + juce::String (dbPunch, 1) + " dB)");
            check (dbSoft < -4.0f, "Rigor Attack -100%: the onset softer (" + juce::String (dbSoft, 1) + " dB)");
            check (dbLong > 3.0f, "Rigor Sustain +100%: the tail louder (" + juce::String (dbLong, 1) + " dB)");
            check (dbTight < -3.0f, "Rigor Sustain -100%: the tail tighter (" + juce::String (dbTight, 1) + " dB)");
            // At 0 / 0 Rigor changes nothing.
            auto bypass = makeProcessor (sr, 512);
            setOnly (*bypass, {});
            check (maxDiff (dry, render (*bypass, 3.0, 512, {}, hits)) < 1.0e-6f, "Rigor at Attack 0, Sustain 0 leaves the sound untouched");
            auto clip = makeProcessor (sr, 512);
            setOnly (*clip, { MT_Rigor });
            clip->setParamValue (RG_ATTACK, 1.0f); clip->setParamValue (RG_CLIP, 1.0f);
            const auto c = render (*clip, 3.0, 512, {}, [&] (int64_t i, int ch) { return hits (i, ch) * 3.0f; });
            check (c.finite && c.peak <= 1.0f, "Rigor Clip: punched-up peaks stay under 0 dBFS (" + juce::String (c.peak, 2) + ")");
        }

        // Ritual: 1/16 at 120 BPM = 6000 samples a step.
        {
            auto p = makeProcessor (sr, 500);
            p->setParamValue (RT_STEPS, 4.0f);
            const float pattern[4] { 0.0f, 1.0f, 0.25f, 0.75f };
            for (int k = 0; k < 4; ++k) p->setParamValue (ritualStepPid (k), pattern[k]);
            int wrongStep = 0, wrongValue = 0;
            render (*p, 1.0, 500, [&] (GhostProcessor& q, int64_t pos)
            {
                // Halfway through each step (the hook sees the state after the previous block).
                if (pos == 0 || (pos - 3000) % 6000 != 0) return;
                const int k = (int) ((pos - 3000) / 6000) % 4;
                if (q.engine.feed.ritualStep.load() != k) ++wrongStep;
                if (std::abs (q.engine.feed.ritual.load() - pattern[k]) > 0.01f) ++wrongValue;
            });
            check (wrongStep == 0 && wrongValue == 0, "Ritual: 4 steps of 1/16 land on the beat grid with their values ("
                       + juce::String (wrongStep) + " wrong steps, " + juce::String (wrongValue) + " wrong values)");
            auto q = makeProcessor (sr, 500);
            q->setParamValue (RT_SWING, 1.0f);
            int swungLate = 0;
            render (*q, 0.5, 500, [&] (GhostProcessor& r, int64_t pos) { if (pos == 7500) swungLate = r.engine.feed.ritualStep.load() == 0 ? 1 : 0; });
            check (swungLate == 1, "Ritual Swing 100%: the second step starts half a step late");
        }
        {
            // A Ritual route renders identically at any block size, and moves its target.
            auto a = makeProcessor (sr, 512), b = makeProcessor (sr, 37), flat = makeProcessor (sr, 512);
            for (auto* p : { a.get(), b.get(), flat.get() })
            {
                setOnly (*p, { MT_Shroud });
                p->setParamValue (SH_CUTOFF, 800.0f);
                p->setParamValue (SH_MIX, 1.0f);
                p->setParamValue (RT_GLIDE, 0.3f);
            }
            a->addModRoute (MS_Ritual, SH_CUTOFF, 0.8f);
            b->addModRoute (MS_Ritual, SH_CUTOFF, 0.8f);
            const auto ra = render (*a, 3.0, 512);
            check (maxDiff (ra, render (*b, 3.0, 37)) == 0.0f, "Ritual route: bit-identical at block sizes 512 and 37");
            check (maxDiff (ra, render (*flat, 3.0, 512)) > 0.01f, "Ritual route: moves its target");
        }
        {
            // A 1.2 session loads with the 1.3 controls at their defaults.
            auto src = makeProcessor();
            juce::MemoryBlock blob;
            src->getStateInformation (blob);
            auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
            for (int i = BN_VOWEL; i < NUM_PARAMS; ++i)
                if (auto* e = xml->getChildByAttribute ("id", spec (i).id)) xml->removeChildElement (e, true);
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            auto dst = makeProcessor();
            dst->setParamValue (RT_STEPS, 3.0f); dst->setParamValue (RT_S2, 1.0f); dst->setParamValue (BN_VOWEL, 3.0f); dst->setParamValue (RG_CLIP, 1.0f);
            dst->setStateInformation (old.getData(), (int) old.getSize());
            check (dst->paramValue (RT_STEPS) == 16.0f && std::abs (dst->paramValue (RT_S2) - 0.2f) < 1.0e-4f
                       && dst->paramValue (BN_VOWEL) == 0.0f && dst->paramValue (RG_CLIP) == 0.0f,
                   "a 1.2 session loads with the 1.3 controls at their defaults");
        }
    }

    std::printf ("\n== 1.3: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        for (int k = 51; k < std::min (63, (int) list.size()); ++k)   // 1.4's are checked in tests14
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 12.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   (list[(size_t) k].category + " / " + list[(size_t) k].name).paddedRight (' ', 46) + " level " + juce::String (gainDb, 1)
                       + " dB  peak " + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }

    std::printf ("\n== 1.3: Conjure ==\n");
    {
        int notOk = 0, outOfRange = 0, runaway = 0;
        float worstLevel = 0.0f;
        double cpu = 0.0;
        int tries = 0;
        for (bool newChain : { false, true })
            for (uint32_t seed = 1; seed <= 12; ++seed)
            {
                auto p = makeProcessor();
                p->loadFactoryPreset ((int) (seed * 7) % (int) factoryPresets().size());
                const auto t0 = std::chrono::high_resolution_clock::now();
                const auto r = p->conjureNow (newChain, seed * 2654435761u);
                cpu += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
                ++tries;
                if (! r.ok) { ++notOk; continue; }
                worstLevel = std::max (worstLevel, std::abs (r.levelDb));
                if (std::abs (r.levelDb) > 2.0f) ++outOfRange;
                // Through the real processor: finite, under 0 dBFS, and quiet at the end of
                // the test material's silences (6 s of silence after 4 s of music).
                const auto out = render (*p, 10.0, 512, {}, [] (int64_t i, int c) { return i < 192000 ? signal (i, c, 48000.0) : 0.0f; });
                const float tail = 20.0f * std::log10 (out.rms (out.l.size() - 48000, out.l.size()) + 1.0e-9f);
                if (! out.finite || out.peak > 1.0f || tail > -45.0f) { ++runaway; std::printf ("    seed %u %s: peak %.2f tail %.1f dB\n", seed, newChain ? "new" : "keep", out.peak, tail); }
            }
        check (notOk == 0, "Conjure: every draw found a sound (" + juce::String (tries - notOk) + " of " + juce::String (tries) + ")");
        check (outOfRange == 0, "Conjure: every sound within 2 dB of the input (worst " + juce::String (worstLevel, 2) + " dB)");
        check (runaway == 0, "Conjure: every sound finite, under 0 dBFS and quiet after 5 s of silence");
        std::printf ("  Conjure takes %.0f ms on average (this machine, one core)\n", 1000.0 * cpu / tries);
    }
    {
        // New chain: modules redrawn, the locked slot untouched (module, settings, its route).
        auto p = makeProcessor();
        setOnly (*p, { MT_Crypt, MT_Echo, MT_Haze });
        p->setParamValue (CR_DECAY, 3.3f);
        p->addModRoute (MS_W2, CR_SIZE, 0.4f);
        p->setSlotLocked (0, true);
        const auto before = std::vector<float> { p->paramValue (CR_DECAY), p->paramValue (CR_SIZE), p->paramValue (CR_MIX) };
        int changedChains = 0, kept = 0, sizesOk = 0;
        for (uint32_t seed = 1; seed <= 6; ++seed)
        {
            const auto r = p->conjureNow (true, seed * 40503u);
            if (! r.ok) continue;
            int modules = 0;
            for (int s = 0; s < kNumSlots; ++s) modules += p->paramValue (slotTypePid (s)) > 0.5f ? 1 : 0;
            sizesOk += modules - 1 >= 2 && modules - 1 <= 5 ? 1 : 0;   // drawn: 2 to 5, beside the locked slot
            changedChains += (int) p->paramValue (slotTypePid (1)) != MT_Echo || (int) p->paramValue (slotTypePid (2)) != MT_Haze ? 1 : 0;
            kept += (int) p->paramValue (slotTypePid (0)) == MT_Crypt && p->paramValue (CR_DECAY) == before[0]
                    && p->paramValue (CR_SIZE) == before[1] && p->paramValue (CR_MIX) == before[2]
                    && p->routesFor (CR_SIZE).size() == 1 ? 1 : 0;
        }
        check (kept == 6, "Conjure New chain: the locked slot keeps its module, settings and route (" + juce::String (kept) + " of 6)");
        check (changedChains >= 5 && sizesOk == 6, "Conjure New chain: the other slots redrawn, 2 to 5 new modules ("
                   + juce::String (changedChains) + " changed, " + juce::String (sizesOk) + " sized right)");

        // Keep chain: the same modules, new settings.
        p->setSlotLocked (0, false);
        int types[kNumSlots];
        for (int s = 0; s < kNumSlots; ++s) types[s] = (int) p->paramValue (slotTypePid (s));
        std::vector<float> settings;
        for (int i = 0; i < NUM_PARAMS; ++i) settings.push_back (p->paramValue (i));
        p->conjureNow (false, 777u);
        bool sameChain = true;
        int moved = 0;
        for (int s = 0; s < kNumSlots; ++s) sameChain &= types[s] == (int) p->paramValue (slotTypePid (s));
        for (int i = 0; i < NUM_PARAMS; ++i) moved += std::abs (settings[(size_t) i] - p->paramValue (i)) > 1.0e-6f ? 1 : 0;
        check (sameChain && moved > 3, "Conjure Keep chain: the same modules, new settings (" + juce::String (moved) + " controls changed)");

        // Undo steps back exactly, preset name included.
        bool exact = p->undoConjure();
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (i < FX_BANISH || i > FX_REWIND) exact &= std::abs (settings[(size_t) i] - p->paramValue (i)) < 1.0e-5f;
        check (exact, "Conjure Undo restores the previous sound exactly");
        int undos = 0;
        while (p->undoConjure()) ++undos;
        check (undos >= 1 && ! p->canUndoConjure(), "Conjure Undo steps back through the history (" + juce::String (undos) + " more)");
        check (p->getPresetName() == "Untitled" || p->getPresetName().isNotEmpty(), "the preset name is restored");
    }
    {
        // The background Conjure applies through the timer, through the sound-change gate.
        auto p = makeProcessor();
        p->conjure (true);
        const auto deadline = juce::Time::getMillisecondCounter() + 20000;
        while (p->isConjuring() && juce::Time::getMillisecondCounter() < deadline)
        {
            juce::Thread::sleep (20);
            p->applyPendingConjure();
        }
        check (! p->isConjuring() && p->getPresetName().startsWith ("Conjured"), "Conjure on a worker thread: applied when ready ("
                   + p->getPresetName() + ")");
        // A Conjure is never saved: the project holds its result as ordinary parameters.
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        auto q = makeProcessor();
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true;
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (! sameValue (p->paramValue (i), q->paramValue (i)))
            {
                same = false;
                std::printf ("    %s: %.6f saved, %.6f loaded\n", spec (i).id, p->paramValue (i), q->paramValue (i));
            }
        check (same && ! q->canUndoConjure(), "a conjured sound saves and loads as ordinary settings; the undo history is not saved");
    }

}

// ---- 1.4 ------------------------------------------------------------------------------------
namespace
{
/** A processor with a stereo Key (sidechain) bus enabled. */
std::unique_ptr<GhostProcessor> keyedProcessor()
{
    auto p = std::make_unique<GhostProcessor>();
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::stereo());
    l.inputBuses.add (juce::AudioChannelSet::stereo());
    l.outputBuses.add (juce::AudioChannelSet::stereo());
    p->setBusesLayout (l);
    p->setRateAndBufferSizeDetails (48000.0, 512);
    p->prepareToPlay (48000.0, 512);
    return p;
}

/** Renders with the Key on channels 2-3 (when the Key bus is on). */
Render renderKeyed (GhostProcessor& p, double seconds, std::function<float (int64_t, int)> in,
                    std::function<float (int64_t, int)> key, int block = 512)
{
    TestHead head; head.sr = 48000.0;
    p.setPlayHead (&head);
    const int keyCh = p.getBus (true, 1)->isEnabled() ? p.getBus (true, 1)->getNumberOfChannels() : 0;
    Render out;
    juce::MidiBuffer midi;
    const auto total = (int64_t) (seconds * 48000.0);
    for (int64_t pos = 0; pos < total; pos += block)
    {
        const int n = (int) std::min<int64_t> (block, total - pos);
        juce::AudioBuffer<float> buf (2 + keyCh, n);
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c) buf.setSample (c, i, in (pos + i, c));
            for (int c = 0; c < keyCh; ++c) buf.setSample (2 + c, i, key ? key (pos + i, c) : 0.0f);
        }
        head.pos = pos;
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i)
        {
            const float a = buf.getSample (0, i), b = buf.getSample (1, i);
            out.l.push_back (a); out.r.push_back (b);
            out.finite &= std::isfinite (a) && std::isfinite (b);
            out.peak = std::max (out.peak, std::max (std::abs (a), std::abs (b)));
        }
    }
    p.setPlayHead (nullptr);
    return out;
}

float dbOf (float ratio) { return 20.0f * std::log10 (std::max (ratio, 1.0e-12f)); }
} // namespace

void tests14()
{
    const double sr = 48000.0;
    const auto sine = [] (float amp, float hz) { return [amp, hz] (int64_t i, int) -> float { return amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0); }; };

    std::printf ("\n== 1.4: Casket (compressor) ==\n");
    {
        auto casket = [&] (std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, int block = 512)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Casket });
            p->setParamValue (CK_ATTACK, 0.1f); p->setParamValue (CK_RELEASE, 1000.0f);
            p->setParamValue (CK_KNEE, 0.0f); p->setParamValue (CK_AUTO, 0.0f);
            setup (*p);
            return render (*p, seconds, block, {}, in);
        };
        {
            // -6 dBFS peaks, Threshold -18, Ratio 4: 12 dB over, 9 dB of reduction.
            const auto in = sine (0.5f, 220.0f);
            const auto r = casket ([] (GhostProcessor& p) { p.setParamValue (CK_THRESH, -18.0f); p.setParamValue (CK_RATIO, 4.0f); }, 2.0, in);
            const float got = dbOf (toneLevel (r.l, 48000, 48000, sr, 220.0f) / 0.5f);
            check (std::abs (got + 9.0f) < 0.6f, "Casket 4:1 at -18 dB: -6 dBFS peaks reduced by 9 dB (" + juce::String (got, 2) + " dB)");
            const auto r20 = casket ([] (GhostProcessor& p) { p.setParamValue (CK_THRESH, -18.0f); p.setParamValue (CK_RATIO, 20.0f); }, 2.0, in);
            const float got20 = dbOf (toneLevel (r20.l, 48000, 48000, sr, 220.0f) / 0.5f);
            check (std::abs (got20 + 11.4f) < 0.6f, "Casket 20:1: 11.4 dB of reduction (" + juce::String (got20, 2) + " dB)");
            const auto under = casket ([] (GhostProcessor& p) { p.setParamValue (CK_THRESH, 0.0f); p.setParamValue (CK_RATIO, 8.0f); }, 2.0, in);
            check (std::abs (dbOf (toneLevel (under.l, 48000, 48000, sr, 220.0f) / 0.5f)) < 0.05f, "Casket: a signal under the threshold is untouched");
        }
        {
            // Ratio 1:1 is an exact pass-through.
            auto none = makeProcessor (sr, 512); setOnly (*none, {});
            const auto ref = render (*none, 3.0, 512);
            const auto r = casket ([] (GhostProcessor& p) { p.setParamValue (CK_RATIO, 1.0f); }, 3.0, {});
            check (maxDiff (ref, r) < 1.0e-6f, "Casket 1:1 leaves the sound untouched");
        }
        {
            // Soft knee: at the threshold itself, a 12 dB knee at 4:1 takes 1.1 dB (a hard knee none).
            const auto in = sine (dsp::dbToGain (-18.0f), 220.0f);
            auto lvl = [&] (float knee) { auto r = casket ([knee] (GhostProcessor& p) { p.setParamValue (CK_THRESH, -18.0f); p.setParamValue (CK_RATIO, 4.0f); p.setParamValue (CK_KNEE, knee); }, 2.0, in);
                                          return dbOf (toneLevel (r.l, 48000, 48000, sr, 220.0f) / dsp::dbToGain (-18.0f)); };
            const float hard = lvl (0.0f), soft = lvl (12.0f);
            check (std::abs (hard) < 0.05f && std::abs (soft + 1.125f) < 0.3f,
                   "Casket Knee 12 dB: 1.1 dB at the threshold, none with a hard knee (" + juce::String (soft, 2) + " / " + juce::String (hard, 2) + " dB)");
        }
        {
            // Attack and Release: a step from -30 to -6 dBFS, Threshold -24, 10:1.
            const auto step = [] (int64_t i, int) -> float { const float a = i < 48000 ? 0.0316f : 0.5f; return a * (float) std::sin (2.0 * 3.14159265358979 * 1000.0 * (double) i / 48000.0); };
            auto run = [&] (float attack) { return casket ([attack] (GhostProcessor& p) { p.setParamValue (CK_THRESH, -24.0f); p.setParamValue (CK_RATIO, 10.0f);
                                                                       p.setParamValue (CK_ATTACK, attack); p.setParamValue (CK_RELEASE, 100.0f); }, 2.0, step); };
            const auto fast = run (0.5f), slow = run (30.0f);
            const size_t at = 48000 + 32 + 48 * 5;   // 5 ms after the step
            const float f5 = toneLevel (fast.l, at, 96, sr, 1000.0f), s5 = toneLevel (slow.l, at, 96, sr, 1000.0f);
            check (dbOf (s5 / f5) > 6.0f, "Casket Attack 30 ms lets the first 5 ms through (+" + juce::String (dbOf (s5 / f5), 1) + " dB over 0.5 ms)");
        }
        {
            // Auto Makeup keeps the programme near its own level.
            auto none = makeProcessor (sr, 512); setOnly (*none, {});
            const auto ref = render (*none, 4.0, 512);
            float worst = 0;
            for (auto [t, ra] : { std::pair<float, float> { -12.0f, 2.0f }, { -18.0f, 4.0f }, { -24.0f, 4.0f }, { -30.0f, 8.0f } })
            {
                const auto r = casket ([t = t, ra = ra] (GhostProcessor& p) { p.setParamValue (CK_THRESH, t); p.setParamValue (CK_RATIO, ra); p.setParamValue (CK_AUTO, 1.0f);
                                                                    p.setParamValue (CK_ATTACK, 10.0f); p.setParamValue (CK_RELEASE, 120.0f); p.setParamValue (CK_KNEE, 6.0f); }, 4.0, {});
                const float d = dbOf (r.rms (48000, 48000 * 4) / ref.rms (48000, 48000 * 4));
                std::printf ("    auto makeup %.0f dB %.0f:1 -> %+.2f dB\n", t, ra, d);
                if (std::abs (d) > std::abs (worst)) worst = d;
            }
            check (std::abs (worst) < 1.5f, "Casket Auto Makeup: the programme within 1.5 dB of its level at four settings (worst " + juce::String (worst, 1) + " dB)");
        }
        {
            // Bounce determinism.
            auto set = [] (GhostProcessor& p) { p.setParamValue (CK_THRESH, -24.0f); p.setParamValue (CK_RATIO, 6.0f); p.setParamValue (CK_ATTACK, 3.0f); p.setParamValue (CK_RELEASE, 80.0f); };
            check (maxDiff (casket (set, 3.0, {}, 512), casket (set, 3.0, {}, 37)) == 0.0f, "Casket: bit-identical at block sizes 512 and 37");
        }
        {
            // Key: a steady tone ducked by a kick on the Key input (sidechain).
            const auto tone = sine (0.3f, 220.0f);
            const auto kick = [] (int64_t i, int) -> float
            {
                const double t = std::fmod ((double) i / 48000.0, 0.5);
                return t < 0.15 ? (float) (0.9 * std::exp (-t * 20.0) * std::sin (2.0 * 3.14159265 * 55.0 * t)) : 0.0f;
            };
            auto p = keyedProcessor();
            setOnly (*p, { MT_Casket });
            p->setParamValue (CK_KEY, 1.0f); p->setParamValue (CK_THRESH, -30.0f); p->setParamValue (CK_RATIO, 10.0f);
            p->setParamValue (CK_ATTACK, 1.0f); p->setParamValue (CK_RELEASE, 80.0f); p->setParamValue (CK_AUTO, 0.0f);
            const auto r = renderKeyed (*p, 3.0, tone, kick);
            // On the kick (10-40 ms into a beat) vs before the next one (420-490 ms).
            const auto beatWin = [&] (double a, double b) { return toneLevel (r.l, (size_t) (48000 * (2.0 + a)) + 32, (size_t) (48000 * (b - a)), sr, 220.0f); };
            const float duck = dbOf (beatWin (0.01, 0.04) / 0.3f), back = dbOf (beatWin (0.42, 0.49) / 0.3f);
            check (duck < -12.0f && back > -1.5f, "Casket Key: the tone ducks under the kick and comes back ("
                       + juce::String (duck, 1) + " dB on the kick, " + juce::String (back, 1) + " dB between)");
            check (p->engine.feed.casketKey.load() == 1, "Casket Key: reported as ducking to the Key");
            // The tone itself is under the threshold of Self... (-10.5 dBFS > -30: Self would squash it all the time)
            auto q = makeProcessor (sr, 512);
            setOnly (*q, { MT_Casket });
            q->setParamValue (CK_KEY, 1.0f);
            const auto rq = render (*q, 1.0, 512, {}, tone);
            check (rq.finite && q->engine.feed.casketKey.load() == 2, "Casket Key with no Key routed: falls back to Self and says so");
        }
    }

    std::printf ("\n== 1.4: Grave (3-band EQ) ==\n");
    {
        auto grave = [&] (std::function<void (GhostProcessor&)> setup, std::function<float (int64_t, int)> in, int block = 512, double seconds = 2.0)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Grave });
            setup (*p);
            return render (*p, seconds, block, {}, in);
        };
        {
            auto none = makeProcessor (sr, 512); setOnly (*none, {});
            const auto ref = render (*none, 3.0, 512);
            const auto flat = grave ([] (GhostProcessor& p) { p.setParamValue (GV_MID_FREQ, 2500.0f); p.setParamValue (GV_MID_Q, 4.0f); }, {}, 512, 3.0);
            check (maxDiff (ref, flat) < 1.0e-6f, "Grave with every band at 0 dB leaves the sound untouched");
        }
        {
            struct Case { int pid; float db; float freqPid; float freq; float probeHz; float want; const char* what; };
            const Case cases[] = {
                { GV_LOW_GAIN,  6.0f,  GV_LOW_FREQ,  120.0f, 30.0f,    6.0f, "Low shelf +6 dB at 120 Hz: 30 Hz up 6 dB" },
                { GV_LOW_GAIN,  6.0f,  GV_LOW_FREQ,  120.0f, 2000.0f,  0.0f, "Low shelf +6 dB: 2 kHz untouched" },
                { GV_MID_GAIN,  9.0f,  GV_MID_FREQ,  1000.0f, 1000.0f, 9.0f, "Mid +9 dB at 1 kHz: 1 kHz up 9 dB" },
                { GV_MID_GAIN, -9.0f,  GV_MID_FREQ,  1000.0f, 1000.0f, -9.0f, "Mid -9 dB at 1 kHz: 1 kHz down 9 dB" },
                { GV_MID_GAIN,  9.0f,  GV_MID_FREQ,  1000.0f, 100.0f,  0.0f, "Mid +9 dB at 1 kHz: 100 Hz nearly untouched" },
                { GV_HIGH_GAIN,-6.0f,  GV_HIGH_FREQ, 4000.0f, 16000.0f,-6.0f, "High shelf -6 dB at 4 kHz: 16 kHz down 6 dB" },
            };
            for (const auto& c : cases)
            {
                const auto r = grave ([&c] (GhostProcessor& p) { p.setParamValue ((int) c.freqPid, c.freq); p.setParamValue (c.pid, c.db); }, sine (0.1f, c.probeHz));
                const float got = dbOf (toneLevel (r.l, 48000, 48000, sr, c.probeHz) / 0.1f);
                check (std::abs (got - c.want) < (c.want == 0.0f ? 0.4f : 0.5f), juce::String (c.what) + " (" + juce::String (got, 2) + " dB)");
            }
            auto* g = dynamic_cast<Grave*> (makeProcessor()->engine.moduleForTest (MT_Grave));
            check (g != nullptr, "Grave registered in the engine");
        }
        {
            // A Ritual-swept bell: finite, and bit-identical at any block size.
            auto set = [] (GhostProcessor& p) { p.setParamValue (GV_MID_GAIN, 12.0f); p.setParamValue (GV_MID_Q, 3.0f); p.setParamValue (RT_GLIDE, 0.2f);
                                                p.addModRoute (MS_Ritual, GV_MID_FREQ, 0.9f); };
            const auto a = grave (set, {}, 512, 3.0), b = grave (set, {}, 37, 3.0);
            check (a.finite && a.peak <= 1.0f && maxDiff (a, b) == 0.0f, "Grave: a Ritual-swept bell is finite and bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.4: Ritual 2 and step Chance ==\n");
    {
        {
            // Ritual 2: 3 steps of 1/16 (6000 samples), its own pattern.
            auto p = makeProcessor (sr, 500);
            p->setParamValue (R2_STEPS, 3.0f);
            const float pattern[3] { 0.9f, 0.1f, 0.5f };
            for (int k = 0; k < 3; ++k) p->setParamValue (ritualLaneStepPid (1, k), pattern[k]);
            int wrongStep = 0, wrongValue = 0;
            render (*p, 1.0, 500, [&] (GhostProcessor& q, int64_t pos)
            {
                if (pos == 0 || (pos - 3000) % 6000 != 0) return;
                const int k = (int) ((pos - 3000) / 6000) % 3;
                if (q.engine.feed.ritual2Step.load() != k) ++wrongStep;
                if (std::abs (q.engine.feed.ritual2.load() - pattern[k]) > 0.01f) ++wrongValue;
            });
            check (wrongStep == 0 && wrongValue == 0, "Ritual 2: 3 steps of 1/16 on the beat grid with their values ("
                       + juce::String (wrongStep) + " wrong steps, " + juce::String (wrongValue) + " wrong values)");
        }
        {
            // Chance 0% on step 2 of 4: the value of step 1 is held through it.
            auto p = makeProcessor (sr, 500);
            p->setParamValue (RT_STEPS, 4.0f);
            const float pattern[4] { 0.8f, 0.0f, 0.3f, 0.6f };
            for (int k = 0; k < 4; ++k) p->setParamValue (ritualStepPid (k), pattern[k]);
            p->setParamValue (ritualLaneChancePid (0, 1), 0.0f);
            int wrong = 0, shownSkip = 0;
            render (*p, 1.0, 500, [&] (GhostProcessor& q, int64_t pos)
            {
                if (pos == 0 || (pos - 3000) % 6000 != 0) return;
                const int k = (int) ((pos - 3000) / 6000) % 4;
                const float want = k == 1 ? pattern[0] : pattern[k];
                if (std::abs (q.engine.feed.ritual.load() - want) > 0.01f) ++wrong;
                if (k == 1 && ! q.engine.feed.ritualPlays[0].load()) ++shownSkip;
            });
            check (wrong == 0 && shownSkip >= 2, "Ritual Chance 0%: the skipped step holds the last value (" + juce::String (wrong) + " wrong, "
                       + juce::String (shownSkip) + " skips shown)");
        }
        {
            // Chance 50%: about half the steps play; the same ones on every bounce, at any block
            // size, and from any start point (a pure function of seed, lane and step).
            auto p = makeProcessor (sr, 512);
            for (int k = 0; k < kRitualSteps; ++k) p->setParamValue (ritualLaneChancePid (1, k), 0.5f);
            render (*p, 0.05, 512);   // the bank reads the parameters on the audio thread
            int played = 0;
            for (int64_t a = 0; a < 256; ++a) played += Ritual::plays (p->engine.bank, 1, 16, a, 1313u) ? 1 : 0;
            check (played > 96 && played < 160, "Ritual 2 Chance 50%: " + juce::String (played) + " of 256 steps play");
            int differ = 0;
            for (int64_t a = 0; a < 256; ++a) differ += Ritual::plays (p->engine.bank, 1, 16, a, 1313u) != Ritual::plays (p->engine.bank, 1, 16, a, 1313u);
            int otherSeed = 0;
            for (int64_t a = 0; a < 256; ++a) otherSeed += Ritual::plays (p->engine.bank, 1, 16, a, 1313u) != Ritual::plays (p->engine.bank, 1, 16, a, 77u);
            check (differ == 0 && otherSeed > 40, "Ritual Chance: the same skips every pass; another Seed, other skips (" + juce::String (otherSeed) + " differ)");

            auto set = [] (GhostProcessor& q)
            {
                setOnly (q, { MT_Shroud });
                q.setParamValue (SH_CUTOFF, 900.0f); q.setParamValue (SH_MIX, 1.0f);
                for (int k = 0; k < kRitualSteps; ++k) { q.setParamValue (ritualLaneChancePid (1, k), 0.5f); q.setParamValue (ritualLaneChancePid (0, k), 0.7f); }
                q.addModRoute (MS_Ritual2, SH_CUTOFF, 0.8f);
                q.addModRoute (MS_Ritual, SH_RESO, 0.5f);
            };
            auto a = makeProcessor (sr, 512), b = makeProcessor (sr, 37), flat = makeProcessor (sr, 512);
            set (*a); set (*b);
            setOnly (*flat, { MT_Shroud }); flat->setParamValue (SH_CUTOFF, 900.0f); flat->setParamValue (SH_MIX, 1.0f);
            const auto ra = render (*a, 4.0, 512);
            check (maxDiff (ra, render (*b, 4.0, 37)) == 0.0f, "Ritual 2 with Chance: bit-identical at block sizes 512 and 37");
            check (maxDiff (ra, render (*flat, 4.0, 512)) > 0.01f, "Ritual 2 route: moves its target");
        }
        {
            // From a start point: the lane's value at a time is the same whether playback
            // started at 0 or at 2.0 s (the step and its skips come from the timeline).
            auto valueAt = [&] (int64_t startPos, int64_t probe)
            {
                auto p = makeProcessor (sr, 500);
                p->setParamValue (R2_RATE, 2.0f);
                for (int k = 0; k < kRitualSteps; ++k) p->setParamValue (ritualLaneChancePid (1, k), 0.4f);
                TestHead head; head.sr = sr; p->setPlayHead (&head);
                juce::AudioBuffer<float> buf (2, 500); juce::MidiBuffer midi;
                float v = -1.0f;
                for (int64_t pos = startPos; pos <= probe; pos += 500)
                {
                    buf.clear();
                    head.pos = pos;
                    p->processBlock (buf, midi);
                    if (pos + 500 > probe) v = p->engine.feed.ritual2.load();
                }
                p->setPlayHead (nullptr);
                return v;
            };
            int same = 0, total = 0;
            for (int64_t probe : { 150000, 171000, 207000, 240500 })
            {
                ++total;
                same += std::abs (valueAt (0, probe) - valueAt (96000, probe)) < 1.0e-4f ? 1 : 0;
            }
            check (same == total, "Ritual Chance: the same value from any start point (" + juce::String (same) + " of " + juce::String (total) + ")");
        }
        {
            // A 1.3 session loads with the 1.4 controls at their defaults.
            auto src = makeProcessor();
            juce::MemoryBlock blob;
            src->getStateInformation (blob);
            auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
            for (int i = CK_THRESH; i < NUM_PARAMS; ++i)
                if (auto* e = xml->getChildByAttribute ("id", spec (i).id)) xml->removeChildElement (e, true);
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            auto dst = makeProcessor();
            dst->setParamValue (CK_RATIO, 9.0f); dst->setParamValue (GV_LOW_GAIN, 4.0f); dst->setParamValue (R2_STEPS, 5.0f);
            dst->setParamValue (ritualLaneChancePid (0, 3), 0.1f);
            dst->setStateInformation (old.getData(), (int) old.getSize());
            check (dst->paramValue (CK_RATIO) == 4.0f && dst->paramValue (GV_LOW_GAIN) == 0.0f && dst->paramValue (R2_STEPS) == 12.0f
                       && dst->paramValue (ritualLaneChancePid (0, 3)) == 1.0f,
                   "a 1.3 session loads with the 1.4 controls at their defaults");
        }
    }

    std::printf ("\n== 1.4: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        check (list.size() >= 75, juce::String ((int) list.size()) + " factory presets (63 + 12 new in 1.4)");
        for (int k = 63; k < 75; ++k)
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 12.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   (list[(size_t) k].category + " / " + list[(size_t) k].name).paddedRight (' ', 46) + " level " + juce::String (gainDb, 1)
                       + " dB  peak " + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }

    std::printf ("\n== 1.4: Conjure Styles and Mutate ==\n");
    {
        // Every Style finds level-matched, safe sounds, and leans its own way.
        const auto names = conjureStyleNames();
        auto has = [] (GhostProcessor& p, std::initializer_list<int> types)
        {
            for (int s = 0; s < kNumSlots; ++s)
                for (int t : types) if ((int) p.paramValue (slotTypePid (s)) == t) return true;
            return false;
        };
        int notOk = 0, outOfRange = 0, runaway = 0, tries = 0;
        int rhythmicHits = 0, vocalHits = 0, anyRhythmic = 0, anyVocal = 0, lofiHits = 0, anyLofi = 0;
        for (int style = 0; style < CS_Count; ++style)
            for (uint32_t seed = 1; seed <= (style == CS_Any || style == CS_Rhythmic || style == CS_Vocal || style == CS_LoFi ? 8u : 3u); ++seed)
            {
                auto p = makeProcessor();
                p->ui.conjureStyle = style;
                const auto r = p->conjureNow (true, seed * 2246822519u + (uint32_t) style);
                ++tries;
                if (! r.ok) { ++notOk; continue; }
                if (std::abs (r.levelDb) > 2.0f) ++outOfRange;
                const auto out = render (*p, 10.0, 512, {}, [] (int64_t i, int c) { return i < 192000 ? signal (i, c, 48000.0) : 0.0f; });
                const float tail = 20.0f * std::log10 (out.rms (out.l.size() - 48000, out.l.size()) + 1.0e-9f);
                if (! out.finite || out.peak > 1.0f || tail > -45.0f) { ++runaway; std::printf ("    %s seed %u: peak %.2f tail %.1f dB\n", names[style].toRawUTF8(), seed, out.peak, tail); }
                const bool rh = has (*p, { MT_Pulse, MT_Breath, MT_Rigor }), vo = has (*p, { MT_Banshee }), lf = has (*p, { MT_Wither });
                if (style == CS_Rhythmic) rhythmicHits += rh; if (style == CS_Vocal) vocalHits += vo; if (style == CS_LoFi) lofiHits += lf;
                if (style == CS_Any) { anyRhythmic += rh; anyVocal += vo; anyLofi += lf; }
            }
        check (notOk == 0 && outOfRange == 0 && runaway == 0, "Conjure Styles: every draw level-matched (2 dB), finite, under 0 dBFS and quiet after the music ("
                   + juce::String (tries - notOk) + " of " + juce::String (tries) + ")");
        check (rhythmicHits >= 6 && rhythmicHits > anyRhythmic, "Conjure Rhythmic: Pulse, Breath or Rigor in " + juce::String (rhythmicHits) + " of 8 (Any: " + juce::String (anyRhythmic) + ")");
        check (vocalHits >= 4 && vocalHits > anyVocal, "Conjure Vocal: Banshee in " + juce::String (vocalHits) + " of 8 (Any: " + juce::String (anyVocal) + ")");
        check (lofiHits >= 4 && lofiHits > anyLofi, "Conjure Lo-Fi: Wither in " + juce::String (lofiHits) + " of 8 (Any: " + juce::String (anyLofi) + ")");
    }
    {
        // Mutate: the same chain, every control near where it was, the level kept, undoable.
        auto spread = [] (const std::vector<float>& a, GhostProcessor& p)
        {
            double sum = 0; int n = 0; float worst = 0;
            for (int s = 0; s < kNumSlots; ++s)
                for (int pid : paramsForModule ((int) p.paramValue (slotTypePid (s))))
                    if (spec (pid).kind == Kind::Float)
                    {
                        const auto range = rangeFor (pid);
                        const float d = std::abs (range.convertTo0to1 (a[(size_t) pid]) - range.convertTo0to1 (p.paramValue (pid)));
                        sum += d; ++n; worst = std::max (worst, d);
                    }
            return std::make_pair ((float) (sum / std::max (1, n)), worst);
        };
        int ok = 0, sameChain = 0, levelOk = 0, nearOk = 0, named = 0;
        float subtleMean = 0, wildMean = 0, worstLevel = 0;
        double mutateSeconds = 0;
        const int presetsToTry[] = { 3, 17, 30, 52, 60 };
        for (int k : presetsToTry)
            for (int amount : { 0, 2 })
            {
                auto p = makeProcessor();
                p->loadFactoryPreset (k);
                p->ui.mutateAmount = amount;
                std::vector<float> before;
                for (int i = 0; i < NUM_PARAMS; ++i) before.push_back (p->paramValue (i));
                const auto levelBefore = measureSound (before, false).levelDb;
                const auto t0 = std::chrono::high_resolution_clock::now();
                const auto r = p->mutateNow (91u + (uint32_t) k * 13u);
                mutateSeconds += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
                if (! r.ok) { std::printf ("    preset %d (%s): no mutation passed\n", k, factoryPresets()[(size_t) k].name.toRawUTF8()); continue; }
                ++ok;
                bool same = true;
                for (int s = 0; s < kNumSlots; ++s) same &= (int) before[(size_t) slotTypePid (s)] == (int) p->paramValue (slotTypePid (s));
                sameChain += same;
                const auto [mean, worst] = spread (before, *p);
                (amount == 0 ? subtleMean : wildMean) += mean / 5.0f;
                nearOk += worst <= (amount == 0 ? 0.08f : 0.35f) + 1.0e-4f;
                std::vector<float> after;
                for (int i = 0; i < NUM_PARAMS; ++i) after.push_back (p->paramValue (i));
                const float d = measureSound (after, false).levelDb - levelBefore;
                worstLevel = std::max (worstLevel, std::abs (d));
                levelOk += std::abs (d) <= 2.0f;
                named += p->getPresetName().endsWith (" (Mutated)");
                // Undo: back exactly.
                p->undoConjure();
                bool exact = true;
                for (int i = 0; i < NUM_PARAMS; ++i) if (i < FX_BANISH || i > FX_REWIND) exact &= std::abs (before[(size_t) i] - p->paramValue (i)) < 1.0e-5f;
                if (! exact) { ok -= 100; std::printf ("    preset %d: undo not exact\n", k); }
            }
        check (ok == 10, "Mutate: a nudged sound found for every preset and amount (" + juce::String (ok) + " of 10), and Undo goes back exactly");
        check (sameChain == ok && nearOk == ok, "Mutate keeps the chain; no control moves more than the amount (Subtle 8%, Wild 35%)");
        check (wildMean > subtleMean * 2.0f, "Mutate Wild moves further than Subtle (" + juce::String (wildMean * 100.0f, 1) + "% vs "
                   + juce::String (subtleMean * 100.0f, 1) + "% on average)");
        check (levelOk == ok, "Mutate keeps the level within 2 dB of the sound before (worst " + juce::String (worstLevel, 2) + " dB)");
        check (named == ok, "Mutate: the preset name says \"(Mutated)\"");
        std::printf ("  Mutate takes %.0f ms on average (this machine, one core)\n", 1000.0 * mutateSeconds / 10.0);
    }
    {
        // Mutate leaves a locked slot exactly as it is.
        auto p = makeProcessor();
        setOnly (*p, { MT_Crypt, MT_Echo, MT_Grave });
        p->setParamValue (CR_DECAY, 3.3f); p->setParamValue (CR_SIZE, 0.7f);
        p->setSlotLocked (0, true);
        p->ui.mutateAmount = 2;
        const float d = p->paramValue (CR_DECAY), z = p->paramValue (CR_SIZE), t = p->paramValue (EO_TIME);
        const auto r = p->mutateNow (5u);
        check (r.ok && p->paramValue (CR_DECAY) == d && p->paramValue (CR_SIZE) == z && p->paramValue (EO_TIME) != t,
               "Mutate: a locked slot stays exactly as it is; the others move");
    }
    {
        // Style, Mutate amount and the Ritual lane shown are saved with the session.
        auto p = makeProcessor();
        p->ui.conjureStyle = CS_Ambient; p->ui.mutateAmount = 0; p->ui.ritualLane = 1; p->ui.rightTab = 3;
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        auto q = makeProcessor();
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        check (q->ui.conjureStyle.load() == CS_Ambient && q->ui.mutateAmount.load() == 0 && q->ui.ritualLane.load() == 1 && q->ui.rightTab.load() == 3,
               "the Conjure Style, the Mutate amount, the Ritual lane and the Ritual tab are saved with the project");
    }
}


// ---- 1.5 ------------------------------------------------------------------------------------
void tests15()
{
    const double sr = 48000.0;
    const auto sine = [] (float amp, float hz) { return [amp, hz] (int64_t i, int) -> float { return amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0); }; };
    const auto noise = [] (int64_t i, int c) -> float { return (rng::unit (rng::hash64 (31u + (uint32_t) c, i)) * 2.0f - 1.0f) * 0.25f; };
    auto win = [] (const Render& r, size_t a, size_t b) { return r.rms (a, b); };

    std::printf ("\n== 1.5: Wraith (reverse swell) ==\n");
    {
        auto wraith = [&] (std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, int block = 512)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Wraith });
            p->setParamValue (WR_MIX, 1.0f);
            setup (*p);
            return render (*p, seconds, block, {}, in);
        };
        {
            // Beat, 1/4 at 120 BPM: 24000-sample segments on the grid (plus 32 samples of latency).
            const auto r = wraith ([] (GhostProcessor&) {}, 4.0, noise);
            float riseDb = 0, cutDb = 0;
            int n = 0;
            for (int seg = 2; seg < 7; ++seg, ++n)
            {
                const size_t s0 = (size_t) seg * 24000 + 32;
                const float early = win (r, s0 + 600, s0 + 6000), late = win (r, s0 + 18000, s0 + 23700);
                const float after = win (r, s0 + 24000 + 24, s0 + 24000 + 144);   // 0.5 to 3 ms into the next segment
                riseDb += dbOf (late / early); cutDb += dbOf (after / late);
            }
            riseDb /= (float) n; cutDb /= (float) n;
            check (riseDb > 12.0f, "Wraith Beat: the swell rises through each beat (" + juce::String (riseDb, 1) + " dB from the first to the last quarter)");
            check (cutDb < -30.0f, "Wraith Beat: cut off on the beat (" + juce::String (cutDb, 1) + " dB just after it)");
        }
        {
            // Hits, 1/8 (12000 samples): opens at each hit (every 0.5 s), closed after.
            const auto hits = [] (int64_t i, int c) -> float
            {
                const double t = std::fmod ((double) i / 48000.0, 0.5);
                const float hit = t < 0.03 ? (float) std::exp (-t * 80.0) : 0.0f;
                return (hit + 0.05f) * (rng::unit (rng::hash64 (5u + (uint32_t) c, i)) * 2.0f - 1.0f);
            };
            const auto r = wraith ([] (GhostProcessor& p) { p.setParamValue (WR_TRIGGER, 1.0f); p.setParamValue (WR_LENGTH, 0.0f); }, 4.0, hits);
            float open = 0, closed = 0;
            for (int k = 2; k < 7; ++k)
            {
                const size_t h = (size_t) k * 24000 + 32;
                open += win (r, h + 8000, h + 11800);
                closed += win (r, h + 13000, h + 23000);
            }
            check (dbOf (closed / open) < -30.0f, "Wraith Hits: open for the Length after each hit, closed until the next ("
                       + juce::String (dbOf (closed / open), 1) + " dB)");
        }
        {
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, sr)); dry.r.push_back (signal (i, 1, sr)); }
            const auto r = wraith ([] (GhostProcessor&) {}, 4.0, {});
            const float lvl = dbOf (r.rms (24000, 48000 * 4) / dry.rms (24000, dry.l.size()));
            check (std::abs (lvl) < 4.0f, "Wraith: the wet swell within 4 dB of the input's level (" + juce::String (lvl, 1) + " dB)");
            auto set = [] (GhostProcessor& p) { p.setParamValue (WR_SIZE, 1.0f); p.setParamValue (WR_RISE, 0.9f); };
            const auto a = wraith (set, 3.0, {}, 512), b = wraith (set, 3.0, {}, 37);
            auto setH = [] (GhostProcessor& p) { p.setParamValue (WR_TRIGGER, 1.0f); };
            const auto c = wraith (setH, 3.0, {}, 512), d = wraith (setH, 3.0, {}, 61);
            check (a.finite && a.peak <= 1.0f && maxDiff (a, b) == 0.0f && maxDiff (c, d) == 0.0f,
                   "Wraith: finite, under 0 dBFS, bit-identical at block sizes 512/37 (Beat) and 512/61 (Hits)");
        }
    }

    std::printf ("\n== 1.5: Doppelganger (your double) ==\n");
    {
        auto dopp = [&] (std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, int block = 512)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Doppelganger });
            p->setParamValue (DG_MIX, 1.0f); p->setParamValue (DG_DRIFT, 0.0f); p->setParamValue (DG_WANDER, 0.0f); p->setParamValue (DG_LATE, 0.0f);
            setup (*p);
            return render (*p, seconds, block, {}, in);
        };
        {
            const auto r = dopp ([] (GhostProcessor& p) { p.setParamValue (DG_DETUNE, 50.0f); }, 3.0, sine (0.3f, 440.0f));
            const float hz = dominantHz (r.l, 48000, sr, 300.0f, 700.0f), want = 440.0f * std::pow (2.0f, 50.0f / 1200.0f);
            check (std::abs (hz - want) < 1.5f, "Doppelganger Detune 50 ct: 440 Hz in, " + juce::String (hz, 1) + " Hz out (" + juce::String (want, 1) + ")");
            const auto z = dopp ([] (GhostProcessor& p) { p.setParamValue (DG_DETUNE, 0.0f); }, 3.0, sine (0.3f, 440.0f));
            check (std::abs (dominantHz (z.l, 48000, sr, 300.0f, 700.0f) - 440.0f) < 1.0f, "Doppelganger Detune 0: the double stays at the input's pitch");
        }
        {
            // Delay: a click comes back Delay later.
            const auto click = [] (int64_t i, int) -> float { return i == 4800 ? 1.0f : 0.0f; };
            const auto r = dopp ([] (GhostProcessor& p) { p.setParamValue (DG_DETUNE, 0.0f); p.setParamValue (DG_DELAY, 200.0f); }, 1.0, click);
            size_t at = 0; float pk = 0;
            for (size_t i = 0; i < r.l.size(); ++i) if (std::abs (r.l[i]) > pk) { pk = std::abs (r.l[i]); at = i; }
            const float ms = (float) ((double) ((int64_t) at - 4800 - 32) / 48.0);
            check (std::abs (ms - 200.0f) <= 1.0f, "Doppelganger Delay 200 ms: the double answers " + juce::String (ms, 1) + " ms later");
        }
        {
            // Wander: the double roams; at 0 it stays in the centre.
            auto balanceRange = [&] (const Render& r)
            {
                float lo = 1e9f, hi = -1e9f;
                for (size_t s0 = 48000; s0 + 24000 <= r.l.size(); s0 += 24000)
                {
                    double el = 0, er = 0;
                    for (size_t i = s0; i < s0 + 24000; ++i) { el += r.l[i] * r.l[i]; er += r.r[i] * r.r[i]; }
                    const float b = (float) (10.0 * std::log10 ((el + 1e-12) / (er + 1e-12)));
                    lo = std::min (lo, b); hi = std::max (hi, b);
                }
                return hi - lo;
            };
            const auto mono = [] (int64_t i, int) -> float { return (rng::unit (rng::hash64 (9u, i)) * 2.0f - 1.0f) * 0.2f; };
            const auto still = dopp ([] (GhostProcessor&) {}, 20.0, mono), roam = dopp ([] (GhostProcessor& p) { p.setParamValue (DG_WANDER, 1.0f); }, 20.0, mono);
            check (balanceRange (still) < 0.5f && balanceRange (roam) > 6.0f, "Doppelganger Wander: the double roams left and right ("
                       + juce::String (balanceRange (roam), 1) + " dB of swing; " + juce::String (balanceRange (still), 2) + " dB at 0)");
        }
        {
            auto set = [] (GhostProcessor& p) { p.setParamValue (DG_DRIFT, 1.0f); p.setParamValue (DG_WANDER, 1.0f); p.setParamValue (DG_LATE, 1.0f); };
            const auto a = dopp (set, 4.0, {}, 512), b = dopp (set, 4.0, {}, 37), none = dopp ([] (GhostProcessor&) {}, 4.0, {}, 512);
            check (a.finite && a.peak <= 1.0f && maxDiff (a, b) == 0.0f, "Doppelganger with Drift, Wander and Late Answer: finite, bit-identical at block sizes 512 and 37");
            check (maxDiff (a, none) > 0.01f, "Doppelganger Late Answer: some beats answer later");
        }
    }

    std::printf ("\n== 1.5: Band Feed (Lows, Mids, Highs) ==\n");
    {
        const float tones[3] = { 100.0f, 1000.0f, 8000.0f };
        const auto three = [] (int64_t i, int) -> float
        {
            const double t = (double) i / 48000.0;
            return (float) (0.1 * (std::sin (2.0 * 3.14159265 * 100.0 * t) + std::sin (2.0 * 3.14159265 * 1000.0 * t) + std::sin (2.0 * 3.14159265 * 8000.0 * t)));
        };
        auto levels = [&] (const Render& r) { std::array<float, 3> d {}; for (int k = 0; k < 3; ++k) d[(size_t) k] = dbOf (toneLevel (r.l, 48000, 48000, sr, tones[k]) / 0.1f); return d; };
        {
            // A transparent module on one band: the three bands add back flat.
            float worst = 0;
            for (int band = FM_Lows; band <= FM_Highs; ++band)
            {
                auto p = makeProcessor();
                setOnly (*p, { MT_Grave });
                p->setParamValue (GV_FEED, (float) band);
                const auto r = render (*p, 2.0, 512, {}, three);
                for (float d : levels (r)) worst = std::max (worst, std::abs (d));
            }
            check (worst < 0.2f, "Band Feed: the bands add back flat at 100 Hz, 1 kHz and 8 kHz (worst " + juce::String (worst, 3) + " dB)");
        }
        {
            // A +12 dB high shelf fed only the Lows leaves 8 kHz alone; fed the Highs, it lifts it.
            auto run = [&] (int feed) { auto p = makeProcessor(); setOnly (*p, { MT_Grave }); p->setParamValue (GV_HIGH_GAIN, 12.0f); p->setParamValue (GV_HIGH_FREQ, 4000.0f);
                                        p->setParamValue (GV_FEED, (float) feed); return levels (render (*p, 2.0, 512, {}, three)); };
            const auto lows = run (FM_Lows), highs = run (FM_Highs);
            check (std::abs (lows[2]) < 0.3f && highs[2] > 10.0f && std::abs (highs[0]) < 0.3f,
                   "Band Feed: a module fed the Lows does not touch 8 kHz (" + juce::String (lows[2], 2) + " dB); fed the Highs, 8 kHz rises "
                       + juce::String (highs[2], 1) + " dB and 100 Hz stays (" + juce::String (highs[0], 2) + " dB)");
            auto p = makeProcessor(); setOnly (*p, { MT_Grave }); p->setParamValue (GV_LOW_GAIN, 12.0f); p->setParamValue (GV_LOW_FREQ, 1000.0f);
            p->setParamValue (GV_FEED, (float) FM_Mids); p->setParamValue (GL_XOVER_LOW, 300.0f); p->setParamValue (GL_XOVER_HIGH, 3000.0f);
            const auto m = levels (render (*p, 2.0, 512, {}, three));
            // 100 Hz is 1.6 octaves under the 300 Hz split: the LR4 slopes (24 dB/oct) leave about -38 dB of it in the Mids, boosted 12 dB here.
            check (m[1] > 5.0f && std::abs (m[0]) < 0.5f && std::abs (m[2]) < 0.3f, "Band Feed Mids (300 Hz - 3 kHz): only 1 kHz changes ("
                       + juce::String (m[0], 2) + " / " + juce::String (m[1], 1) + " / " + juce::String (m[2], 2) + " dB)");
        }
        {
            // With latency (Ectoplasm, mix 0): the bands around it are delayed to match (no comb).
            float worst = 0;
            auto p = makeProcessor(); setOnly (*p, { MT_Ectoplasm }); p->setParamValue (EC_MIX, 0.0f); p->setParamValue (EC_FEED, (float) FM_Mids);
            const auto r = render (*p, 2.0, 512, {}, three);
            for (int k = 0; k < 3; ++k) worst = std::max (worst, std::abs (dbOf (toneLevel (r.l, 50000, 40000, sr, tones[k]) / 0.1f)));
            check (worst < 0.3f, "Band Feed around Ectoplasm (2048 samples of latency): flat, no comb (worst " + juce::String (worst, 3) + " dB)");
            auto a = makeProcessor (sr, 512), b = makeProcessor (sr, 37);
            for (auto* q : { a.get(), b.get() }) { setOnly (*q, { MT_Wither, MT_Crypt }); q->setParamValue (WI_FEED, (float) FM_Highs); q->setParamValue (CR_FEED, (float) FM_Lows); }
            check (maxDiff (render (*a, 3.0, 512), render (*b, 3.0, 37)) == 0.0f, "Band Feed: bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.5: Ritual ratchets ==\n");
    {
        // Step 1 of 1/16 (6000 samples) with 4 ratchets: on for 750 samples, off for 750, four times.
        auto p = makeProcessor (sr, 250);
        p->setParamValue (RT_STEPS, 2.0f);
        p->setParamValue (ritualStepPid (0), 0.9f); p->setParamValue (ritualStepPid (1), 0.4f);
        p->setParamValue (ritualLaneRatchetPid (0, 0), 4.0f);
        int wrong = 0, probes = 0;
        render (*p, 1.0, 250, [&] (GhostProcessor& q, int64_t pos)
        {
            const int64_t inBar = pos % 12000;
            if (pos < 12000 || inBar >= 6000) return;
            const int64_t inSub = inBar % 1500;
            const float v = q.engine.feed.ritual.load();
            if (inSub == 500) { ++probes; wrong += std::abs (v - 0.9f) > 0.05f; }
            if (inSub == 1250) { ++probes; wrong += v > 0.1f; }
        });
        check (probes >= 8 && wrong == 0, "Ritual ratchet x4: the step pulses four times (" + juce::String (probes - wrong) + " of " + juce::String (probes) + " probes right)");
        auto q = makeProcessor (sr, 250);
        q->setParamValue (RT_STEPS, 2.0f);
        q->setParamValue (ritualStepPid (0), 0.9f); q->setParamValue (ritualStepPid (1), 0.4f);
        q->setParamValue (ritualLaneRatchetPid (0, 1), 3.0f); q->setParamValue (ritualLaneChancePid (0, 1), 0.0f);
        int pulsed = 0;
        render (*q, 1.0, 250, [&] (GhostProcessor& r, int64_t pos) { if (pos > 12000 && pos % 12000 > 6500 && r.engine.feed.ritual.load() < 0.5f) ++pulsed; });
        check (pulsed == 0, "Ritual ratchet on a skipped step: no pulses, the last value holds");
        auto set = [] (GhostProcessor& g) { setOnly (g, { MT_Shroud }); g.setParamValue (SH_MIX, 1.0f); for (int k = 0; k < 16; ++k) g.setParamValue (ritualLaneRatchetPid (1, k), (float) (1 + k % 4));
                                            g.addModRoute (MS_Ritual2, SH_CUTOFF, 0.7f); };
        auto a = makeProcessor (sr, 512), b = makeProcessor (sr, 37);
        set (*a); set (*b);
        check (maxDiff (render (*a, 3.0, 512), render (*b, 3.0, 37)) == 0.0f, "Ritual 2 ratchets on a route: bit-identical at block sizes 512 and 37");
    }

    std::printf ("\n== 1.5: Spectral Paint (Ectoplasm) ==\n");
    {
        const auto two = [] (int64_t i, int) -> float
        {
            const double t = (double) i / 48000.0;
            return i < 48000 * 2 ? (float) (0.15 * (std::sin (2.0 * 3.14159265 * 200.0 * t) + std::sin (2.0 * 3.14159265 * 4000.0 * t))) : 0.0f;
        };
        auto ecto = [&] (std::function<void (GhostProcessor&)> setup)
        {
            auto p = makeProcessor();
            setOnly (*p, { MT_Ectoplasm });
            p->setParamValue (EC_MIX, 1.0f); p->setParamValue (EC_AUTOCAP, 0.0f); p->setParamValue (EC_DECAY, 0.8f);
            setup (*p);
            return std::make_pair (render (*p, 3.0, 512, {}, two), std::move (p));
        };
        auto [plain, pp] = ecto ([] (GhostProcessor&) {});
        auto [same, ps] = ecto ([] (GhostProcessor& p) { for (int b = 0; b < kPaintBands; ++b) p.setParamValue (paintBandPid (b), 1.0f); });
        check (maxDiff (plain, same) == 0.0f, "Spectral Paint at 100% everywhere: exactly the unpainted sound");
        // Paint out everything below 1 kHz.
        auto [lowOut, pl] = ecto ([] (GhostProcessor& p) { for (int b = 0; b < kPaintBands; ++b) if (paintBandEdgeHz ((float) b + 1.0f) < 1000.0f) p.setParamValue (paintBandPid (b), 0.0f); });
        const size_t from = 48000 + 2048, len = 24000;
        const float d200 = dbOf (toneLevel (lowOut.l, from, len, sr, 200.0f) / toneLevel (plain.l, from, len, sr, 200.0f));
        const float d4k = dbOf (toneLevel (lowOut.l, from, len, sr, 4000.0f) / toneLevel (plain.l, from, len, sr, 4000.0f));
        check (d200 < -20.0f && std::abs (d4k) < 1.0f, "Spectral Paint: bands below 1 kHz painted out take 200 Hz down " + juce::String (-d200, 1)
                   + " dB; 4 kHz unchanged (" + juce::String (d4k, 2) + " dB)");
        int b200 = 0, b4k = 0, b50 = 0;
        for (int b = 0; b < kPaintBands; ++b)
        {
            if (paintBandEdgeHz ((float) b) <= 200.0f && paintBandEdgeHz ((float) b + 1) > 200.0f) b200 = b;
            if (paintBandEdgeHz ((float) b) <= 4000.0f && paintBandEdgeHz ((float) b + 1) > 4000.0f) b4k = b;
            if (paintBandEdgeHz ((float) b) <= 50.0f && paintBandEdgeHz ((float) b + 1) > 50.0f) b50 = b;
        }
        juce::ignoreUnused (b200);
        // The live spectrogram (the input seen by Ectoplasm), read after a fresh second of tones.
        auto q = makeProcessor(); setOnly (*q, { MT_Ectoplasm });
        render (*q, 1.0, 512, {}, two);
        const float at4k = q->engine.feed.ectoBands[(size_t) b4k].load(), at50 = q->engine.feed.ectoBands[(size_t) b50].load();
        check (at4k > 0.6f && at50 < at4k - 0.3f, "Spectral Paint view: the 4 kHz band lit (" + juce::String (at4k, 2) + "), 50 Hz dark (" + juce::String (at50, 2) + ")");
    }

    {
        // A 1.4 session loads with the 1.5 controls at their defaults.
        auto src = makeProcessor();
        juce::MemoryBlock blob;
        src->getStateInformation (blob);
        auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
        for (int i = WR_TRIGGER; i < NUM_PARAMS; ++i)
            if (auto* e = xml->getChildByAttribute ("id", spec (i).id)) xml->removeChildElement (e, true);
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*xml, old);
        auto dst = makeProcessor();
        dst->setParamValue (WR_SIZE, 0.1f); dst->setParamValue (GL_XOVER_LOW, 900.0f); dst->setParamValue (paintBandPid (5), 0.0f);
        dst->setParamValue (ritualLaneRatchetPid (1, 2), 4.0f);
        dst->setStateInformation (old.getData(), (int) old.getSize());
        check (std::abs (dst->paramValue (WR_SIZE) - 0.6f) < 1.0e-4f && std::abs (dst->paramValue (GL_XOVER_LOW) - 250.0f) < 0.01f && dst->paramValue (paintBandPid (5)) == 1.0f
                   && dst->paramValue (ritualLaneRatchetPid (1, 2)) == 1.0f,
               "a 1.4 session loads with the 1.5 controls at their defaults");
    }

    std::printf ("\n== 1.5: preset search, Spectral Paint and Ratchet views (editor) ==\n");
    {
        auto p = makeProcessor();
        p->ui.proMode = true;
        std::unique_ptr<GhostEditor> ed (dynamic_cast<GhostEditor*> (p->createEditor()));
        ed->setSize (GhostContent::kWidth, GhostContent::kHeight);
        std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
        {
            if (c.getComponentID() == id) return &c;
            for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
            return nullptr;
        };
        auto* button = dynamic_cast<juce::Button*> (find (*ed, "presetButton"));
        if (button != nullptr) button->triggerClick();
        std::function<juce::CallOutBox* (juce::Component&)> findBox = [&] (juce::Component& c) -> juce::CallOutBox*
        {
            if (auto* b = dynamic_cast<juce::CallOutBox*> (&c)) return b;
            for (auto* k : c.getChildren()) if (auto* f = findBox (*k)) return f;
            return nullptr;
        };
        // The box opens asynchronously: wait for it (up to 2 s; a busy machine can take a while).
        juce::CallOutBox* box = nullptr;
        for (int k = 0; k < 200 && box == nullptr; ++k)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            box = findBox (*ed);
        }
        for (int k = 0; k < 5; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        check (button != nullptr && box != nullptr, "clicking the preset name opens the search browser inside the editor");
        if (box != nullptr) box->dismiss();
        for (int k = 0; k < 10; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        // The browser filters: "ritual" finds the Rituals (by name or category); nonsense finds none.
        auto countFor = [&] (const juce::String& q)
        {
            auto b = makePresetBrowser (*p, q);
            for (auto* c : b->getChildren()) if (auto* lb = dynamic_cast<juce::ListBox*> (c)) return lb->getListBoxModel()->getNumRows();
            return -1;
        };
        int rituals = 0;
        for (auto& pr : factoryPresets()) rituals += pr.category == "Rituals" || pr.name.containsIgnoreCase ("ritual") ? 1 : 0;
        check (countFor ("ritual") == rituals && countFor ("zzqx") == 0 && countFor ("") == (int) factoryPresets().size() + p->userPresets().size()
                   && countFor ("everyday reverse") == 1,
               "preset search: by name or category, every word must match (" + juce::String (countFor ("ritual")) + " for \"ritual\")");
        // The editor survives the new views being shown and hidden.
        ed->contentForTest().paintForTest (true);
        ed->contentForTest().ritualViewForTest (2);
        ed->tickForTest (0.05f);
        ed->contentForTest().paintForTest (false);
        ed->contentForTest().ritualViewForTest (0);
        ed->tickForTest (0.05f);
        check (true, "the Paint and Ratchet views open and close cleanly");
    }

    std::printf ("\n== 1.5: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        check (list.size() >= 87, juce::String ((int) list.size()) + " factory presets (75 + 12 new in 1.5)");
        for (int k = 75; k < 87; ++k)
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 12.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   (list[(size_t) k].category + " / " + list[(size_t) k].name).paddedRight (' ', 46) + " level " + juce::String (gainDb, 1)
                       + " dB  peak " + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }
}

// ---- 1.6 ------------------------------------------------------------------------------------
namespace
{
/** Renders with MIDI: `midiAt (pos)` fills the block's MIDI before it is processed. */
Render renderMidi (GhostProcessor& p, double seconds, std::function<float (int64_t, int)> in, std::function<void (juce::MidiBuffer&, int64_t)> midiAt, int block = 512)
{
    TestHead head; head.sr = 48000.0;
    p.setPlayHead (&head);
    Render out;
    const auto total = (int64_t) (seconds * 48000.0);
    juce::AudioBuffer<float> buf (2, block);
    for (int64_t pos = 0; pos < total; pos += block)
    {
        const int n = (int) std::min<int64_t> (block, total - pos);
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) buf.setSample (c, i, in ? in (pos + i, c) : 0.0f);
        juce::MidiBuffer midi;
        if (midiAt) midiAt (midi, pos);
        head.pos = pos;
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i)
        {
            const float a = buf.getSample (0, i), b = buf.getSample (1, i);
            out.l.push_back (a); out.r.push_back (b);
            out.finite &= std::isfinite (a) && std::isfinite (b);
            out.peak = std::max (out.peak, std::max (std::abs (a), std::abs (b)));
        }
    }
    p.setPlayHead (nullptr);
    return out;
}
float midiHz (float note) { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }
} // namespace

void tests16()
{
    const double sr = 48000.0;
    const auto sine = [] (float amp, float hz) { return [amp, hz] (int64_t i, int) -> float { return amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0); }; };
    const auto burst = [] (int64_t i, int c) -> float { return i < 4800 ? (rng::unit (rng::hash64 (3u + (uint32_t) c, i)) * 2.0f - 1.0f) * 0.5f : 0.0f; };

    std::printf ("\n== 1.6: Hollow (tuned resonator) ==\n");
    {
        auto hollow = [&] (std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in,
                           std::function<void (juce::MidiBuffer&, int64_t)> midi = {}, int block = 512)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Hollow });
            p->setParamValue (HL_MIX, 1.0f);
            setup (*p);
            auto r = renderMidi (*p, seconds, in, midi, block);
            return std::make_pair (std::move (r), std::move (p));
        };
        {
            auto [r, p] = hollow ([] (GhostProcessor& q) { q.setParamValue (HL_SCALE, 0.0f); }, 1.0, burst);   // C major, Mid
            auto* h = dynamic_cast<Hollow*> (p->engine.moduleForTest (MT_Hollow));
            const float want[6] { 48, 52, 55, 59, 60, 64 };
            float worst = 0;
            for (int k = 0; k < 6; ++k) worst = std::max (worst, std::abs (h->combHz (k) / midiHz (want[k]) - 1.0f));
            check (worst < 0.003f, "Hollow C Major (Mid): combs at C3 E3 G3 B3 C4 E4 (worst " + juce::String (worst * 100.0f, 2) + "% off)");
            // A noise burst rings at the chord: G3 (196 Hz) stands well above 180 Hz in the tail.
            const float g3 = toneLevel (r.l, 9600, 19200, sr, 196.0f), off = toneLevel (r.l, 9600, 19200, sr, 180.0f);
            check (dbOf (g3 / off) > 10.0f, "Hollow rings in tune: 196 Hz " + juce::String (dbOf (g3 / off), 1) + " dB above 180 Hz in the tail");
            // High register, octaves of A: the ring really is at A4 (440 Hz), not flat (the loop's
            // damping is taken into account).
            auto [rh, ph] = hollow ([] (GhostProcessor& q) { q.setParamValue (HL_SCALE, 4.0f); q.setParamValue (HL_KEY, 9.0f); q.setParamValue (HL_REGISTER, 2.0f);
                                                             q.setParamValue (HL_BRIGHT, 0.3f); q.setParamValue (HL_DECAY, 3.0f); }, 1.0, burst);
            const float hz = dominantHz (rh.l, 9600, sr, 400.0f, 480.0f);
            check (std::abs (hz / 440.0f - 1.0f) < 0.003f, "Hollow High register: rings at " + juce::String (hz, 1) + " Hz for A4 (440)");
            juce::ignoreUnused (ph);
        }
        {
            // Decay 1.2 s: about 30 dB down 0.6 s later.
            auto [r, p] = hollow ([] (GhostProcessor& q) { q.setParamValue (HL_DECAY, 1.2f); q.setParamValue (HL_BRIGHT, 1.0f); }, 2.0, burst);
            const float a = r.rms (9600, 14400), b = r.rms (9600 + 28800, 14400 + 28800);
            check (std::abs (dbOf (b / a) + 30.0f) < 8.0f, "Hollow Decay 1.2 s: " + juce::String (dbOf (b / a), 1) + " dB 0.6 s later (about -30)");
            juce::ignoreUnused (p);
        }
        {
            // MIDI: notes 60 and 67 tune it (the rest an octave up, then two); note 38 is a pad, not a note.
            auto midi = [] (juce::MidiBuffer& m, int64_t pos) { if (pos == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 38, 0.8f), 0); m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0); m.addEvent (juce::MidiMessage::noteOn (1, 67, 0.8f), 0); } };
            auto [r, p] = hollow ([] (GhostProcessor& q) { q.setParamValue (HL_MODE, 1.0f); }, 0.5, burst, midi);
            auto* h = dynamic_cast<Hollow*> (p->engine.moduleForTest (MT_Hollow));
            const float want[6] { 60, 67, 72, 79, 84, 91 };
            float worst = 0;
            for (int k = 0; k < 6; ++k) worst = std::max (worst, std::abs (h->combHz (k) / midiHz (want[k]) - 1.0f));
            check (worst < 0.003f && p->engine.midiPads[2].load(), "Hollow MIDI: tuned to the notes played (C4, G4, then octaves up); note 38 still holds Grave Grab");
            // Before any note, MIDI mode rings in the Key.
            auto [r2, p2] = hollow ([] (GhostProcessor& q) { q.setParamValue (HL_MODE, 1.0f); q.setParamValue (HL_KEY, 9.0f); }, 0.3, burst);
            check (std::abs (dynamic_cast<Hollow*> (p2->engine.moduleForTest (MT_Hollow))->combHz (0) / midiHz (57) - 1.0f) < 0.003f,
                   "Hollow MIDI with no note yet: rings in the Key (A)");
            juce::ignoreUnused (r, r2);
        }
        {
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, sr)); dry.r.push_back (signal (i, 1, sr)); }
            auto [r, p] = hollow ([] (GhostProcessor&) {}, 4.0, [sr] (int64_t i, int c) { return signal (i, c, sr); });
            const float lvl = dbOf (r.rms (24000, 48000 * 4) / dry.rms (24000, dry.l.size()));
            check (std::abs (lvl) < 4.0f && r.finite && r.peak <= 1.0f, "Hollow: wet level within 4 dB of the input (" + juce::String (lvl, 1) + " dB), under 0 dBFS");
            auto set = [] (GhostProcessor& q) { q.setParamValue (HL_DECAY, 4.0f); q.setParamValue (HL_SCALE, 5.0f); q.addModRoute (MS_W1, HL_BRIGHT, 0.5f); };
            auto [a, pa] = hollow (set, 3.0, {}, {}, 512);
            auto [b, pb] = hollow (set, 3.0, {}, {}, 37);
            juce::ignoreUnused (pa, pb);
            // (no input: render() would feed the test signal; renderMidi with no input is silence, so use the signal)
            auto [c, pc] = hollow (set, 3.0, [sr] (int64_t i, int ch) { return signal (i, ch, sr); }, {}, 512);
            auto [d, pd] = hollow (set, 3.0, [sr] (int64_t i, int ch) { return signal (i, ch, sr); }, {}, 37);
            juce::ignoreUnused (a, b, pc, pd);
            check (maxDiff (c, d) == 0.0f, "Hollow: bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.6: Paint Sweep and the Band sources ==\n");
    {
        const auto two = [] (int64_t i, int) -> float
        {
            const double t = (double) i / 48000.0;
            return i < 48000 * 2 ? (float) (0.15 * (std::sin (2.0 * 3.14159265 * 700.0 * t) + std::sin (2.0 * 3.14159265 * 2800.0 * t))) : 0.0f;
        };
        auto ecto = [&] (float sweep)
        {
            auto p = makeProcessor();
            setOnly (*p, { MT_Ectoplasm });
            p->setParamValue (EC_MIX, 1.0f); p->setParamValue (EC_AUTOCAP, 0.0f); p->setParamValue (EC_DECAY, 0.5f);
            for (int b = 0; b < kPaintBands; ++b)
            {
                const float c = paintBandEdgeHz ((float) b + 0.5f);
                p->setParamValue (paintBandPid (b), c > 500.0f && c < 1000.0f ? 1.0f : 0.0f);
            }
            p->setParamValue (EP_SWEEP, sweep);
            return render (*p, 2.0, 512, {}, two);
        };
        const auto still = ecto (0.0f), up = ecto (2.0f);
        const size_t from = 48000 + 2048, len = 24000;
        const float a700 = dbOf (toneLevel (still.l, from, len, sr, 700.0f) / 0.15f), a2800 = dbOf (toneLevel (still.l, from, len, sr, 2800.0f) / 0.15f);
        const float b700 = dbOf (toneLevel (up.l, from, len, sr, 700.0f) / 0.15f), b2800 = dbOf (toneLevel (up.l, from, len, sr, 2800.0f) / 0.15f);
        check (a700 - a2800 > 30.0f && b2800 - b700 > 30.0f, "Paint Sweep +2 oct: the painted region moves from 700 Hz to 2.8 kHz ("
                   + juce::String (a700 - a2800, 0) + " dB, then " + juce::String (b2800 - b700, 0) + " dB the other way)");
        check (destIndexForParam (EP_SWEEP) > 0, "Paint Sweep is a mod target (Ritual or a Wanderer can sweep it)");

        auto bands = [&] (float hz)
        {
            auto p = makeProcessor(); setOnly (*p, {});
            render (*p, 1.0, 512, {}, sine (0.3f, hz));
            return std::array<float, 3> { p->engine.feed.bandSources[0].load(), p->engine.feed.bandSources[1].load(), p->engine.feed.bandSources[2].load() };
        };
        const auto lo = bands (60.0f), hi = bands (8000.0f), mid = bands (1000.0f);
        check (lo[0] > lo[2] + 0.3f && hi[2] > hi[0] + 0.3f && mid[1] > mid[0] + 0.2f && mid[1] > mid[2] + 0.2f,
               "Band sources: 60 Hz lights Lows (" + juce::String (lo[0], 2) + "), 1 kHz Mids (" + juce::String (mid[1], 2) + "), 8 kHz Highs (" + juce::String (hi[2], 2) + ")");
        auto set = [] (GhostProcessor& q) { setOnly (q, { MT_Shroud }); q.setParamValue (SH_MIX, 1.0f); q.addModRoute (MS_Lows, SH_CUTOFF, 0.6f); q.addModRoute (MS_Highs, SH_RESO, 0.4f); };
        auto a = makeProcessor (sr, 512), b = makeProcessor (sr, 37);
        set (*a); set (*b);
        const auto ra = render (*a, 3.0, 512), rb = render (*b, 3.0, 37);
        auto flat = makeProcessor(); setOnly (*flat, { MT_Shroud }); flat->setParamValue (SH_MIX, 1.0f);
        check (maxDiff (ra, rb) == 0.0f && maxDiff (ra, render (*flat, 3.0, 512)) > 0.01f, "Band source routes: move their targets, bit-identical at block sizes 512 and 37");
    }

    std::printf ("\n== 1.6: Scenes ==\n");
    {
        const auto tone = sine (0.2f, 1500.0f);   // 32 samples a cycle: one cycle per window
        // Output gain per 32-sample window (output over input), in dB.
        auto gainAt = [] (const Render& r, size_t at) { return dbOf (r.rms (at, at + 32) / (0.2f * 0.70710678f)); };
        {
            // Quantised to the beat: recalled at beat 1.25 (30000), it switches at beat 2 (48000 + 32 of latency).
            auto p = makeProcessor (sr, 500);
            setOnly (*p, {});
            p->storeScene (0);                            // Output 0 dB
            p->setParamValue (GL_OUTPUT, -12.0f);         // live: -12 dB
            p->ui.sceneQuant = 1; p->ui.sceneMorph = 0;
            const auto r = render (*p, 1.5, 500, [&] (GhostProcessor& q, int64_t pos) { if (pos == 30000) q.recallScene (0); }, tone);
            const float before = gainAt (r, 47000), after = gainAt (r, 48032 + 600);
            int crossing = -1;
            for (size_t i = 40000; i + 32 < r.l.size(); i += 16) if (gainAt (r, i) > -6.0f) { crossing = (int) i; break; }
            check (std::abs (before + 12.0f) < 0.5f && std::abs (after) < 0.5f && crossing >= 48032 - 32 && crossing <= 48032 + 480,
                   "Scene on the next beat: -12 dB until beat 2, 0 dB from it (half way at sample " + juce::String (crossing) + ", the beat is 48032)");
            check (std::abs (p->paramValue (GL_OUTPUT) + 12.0f) < 1.0e-3f && p->engine.bank.overlayActive(), "while the Scene is taken, Ghost plays it; the host still shows the old value");
            p->commitScene();
            check (std::abs (p->paramValue (GL_OUTPUT)) < 1.0e-4f && (int) p->paramValue (GL_SCENE) == 1, "the timer writes the Scene to the host parameters (Scene parameter: 1)");
            render (*p, 0.05, 500, {}, tone);
            check (! p->engine.bank.overlayActive() && p->activeScene() == 0, "then the engine lets go of the Scene (nothing changes)");
        }
        {
            // On the bar, a module change lands on the bar (beat 4: 96000). 1.9: an empty slot
            // becoming a Shroud is a module-only change, so it crossfades from the bar over 120 ms.
            auto p = makeProcessor (sr, 512);
            setOnly (*p, { MT_Shroud });
            p->setParamValue (SH_TYPE, 1.0f); p->setParamValue (SH_CUTOFF, 9000.0f); p->setParamValue (SH_MIX, 1.0f);   // a high-pass: 1.5 kHz falls
            p->storeScene (2);
            setOnly (*p, {});
            p->ui.sceneQuant = 2; p->ui.sceneMorph = 0;
            const auto r = render (*p, 2.5, 512, [&] (GhostProcessor& q, int64_t pos) { if (pos == 30208) q.recallScene (2); }, tone);
            const float pre = gainAt (r, 94000), post = gainAt (r, 96032 + 7000);
            // Sharpest moment around the switch against the steady tone (fourth difference).
            auto d4 = [&] (size_t i) { return std::abs (r.l[i] - 4 * r.l[i - 1] + 6 * r.l[i - 2] - 4 * r.l[i - 3] + r.l[i - 4]); };
            float steady = 1.0e-4f, change = 0.0f;
            for (size_t i = 50000; i < 90000; ++i) steady = std::max (steady, d4 (i));
            for (size_t i = 93000; i < 100000; ++i) change = std::max (change, d4 (i));
            int cross = -1;
            for (size_t i = 90000; i + 32 < r.l.size(); i += 16) if (gainAt (r, i) < -6.0f) { cross = (int) i; break; }
            check (std::abs (pre) < 0.5f && post < -20.0f && cross >= 96032 && cross <= 96032 + 3500,
                   "Scene with a module change: on the bar (" + juce::String (pre, 1) + " dB before, " + juce::String (post, 1)
                       + " dB after; the new sound fades in from the bar, half way at " + juce::String (cross) + ", the bar is 96032)");
            check (change / steady < 1.25f, "Scene with a module change: no click (" + juce::String (change / steady, 2) + " x the steady tone)");
        }
        {
            // Morph over 1 beat from the switch: half way there half way through (0 to -12 dB: about -6).
            auto p = makeProcessor (sr, 500);
            setOnly (*p, {});
            p->setParamValue (GL_OUTPUT, -12.0f);
            p->storeScene (1);
            p->setParamValue (GL_OUTPUT, 0.0f);
            p->ui.sceneQuant = 0; p->ui.sceneMorph = 1;
            const auto r = render (*p, 1.0, 500, [&] (GhostProcessor& q, int64_t pos) { if (pos == 10000) q.recallScene (1); }, tone);
            const float mid = gainAt (r, 10000 + 32 + 12000), end = gainAt (r, 10000 + 32 + 26000);
            check (std::abs (mid + 6.0f) < 1.5f && std::abs (end + 12.0f) < 0.5f, "Scene morph over a beat: " + juce::String (mid, 1) + " dB half way, " + juce::String (end, 1) + " dB at the end");
        }
        {
            // Transport stopped: the switch is taken at once, whatever the quantise.
            auto p = makeProcessor (sr, 500);
            setOnly (*p, {});
            p->storeScene (0);
            p->setParamValue (GL_OUTPUT, -12.0f);
            p->ui.sceneQuant = 2;
            const auto r = render (*p, 0.5, 500, [&] (GhostProcessor& q, int64_t pos) { if (pos == 5000) q.recallScene (0); }, tone, false);
            check (std::abs (gainAt (r, 5000 + 1200)) < 0.5f, "Scene with the transport stopped: taken at once");
        }
        {
            // The host recalls Scenes through the Scene parameter (automation, a program list).
            auto p = makeProcessor (sr, 500);
            setOnly (*p, {});
            p->storeScene (4);
            p->setParamValue (GL_OUTPUT, -12.0f);
            p->ui.sceneQuant = 0;
            if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p->getParameters()[GL_SCENE])) prm->setValueNotifyingHost (prm->convertTo0to1 (5.0f));
            for (int k = 0; k < 6; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);   // the timer takes the request
            render (*p, 0.2, 500, {}, tone);
            p->commitScene();
            check (std::abs (p->paramValue (GL_OUTPUT)) < 1.0e-4f, "the host's Scene parameter recalls Scene 5");
            // Saved with the project.
            juce::MemoryBlock mb;
            p->getStateInformation (mb);
            auto q = makeProcessor();
            q->setStateInformation (mb.getData(), (int) mb.getSize());
            check (q->sceneUsed (4) && ! q->sceneUsed (3) && q->sceneName (4) == p->sceneName (4), "Scenes are saved with the project");
            // Save, load, save gives the same bytes (clap-validator's state-reproducibility checks).
            juce::MemoryBlock again;
            q->getStateInformation (again);
            auto fresh = makeProcessor();
            juce::MemoryBlock e1, e2;
            fresh->getStateInformation (e1);
            auto fresh2 = makeProcessor();
            fresh2->setStateInformation (e1.getData(), (int) e1.getSize());
            fresh2->getStateInformation (e2);
            check (again == mb && e2 == e1, "save, load, save: the same bytes, with Scenes and without (one SCENES block)");
            check (p->canUndo(), "a Scene recall is an undo step");
        }
    }

    std::printf ("\n== 1.6: Undo / Redo, Dice, favourites ==\n");
    {
        {
            auto p = makeProcessor();
            check (! p->canUndo(), "a new instance has nothing to undo");
            // Host automation (no gesture) is not an edit.
            if (auto* prm = p->getParameters()[CR_MIX]) prm->setValueNotifyingHost (0.7f);
            check (! p->canUndo(), "host automation is not recorded");
            // A knob move by hand (a gesture), then Undo and Redo.
            const float before = p->paramValue (EO_FEEDBACK);
            p->setParamValue (EO_FEEDBACK, 0.7f);
            check (p->canUndo() && p->undo() && std::abs (p->paramValue (EO_FEEDBACK) - before) < 1.0e-5f, "Undo takes a knob back");
            check (p->canRedo() && p->redo() && std::abs (p->paramValue (EO_FEEDBACK) - 0.7f) < 1.0e-5f, "Redo puts it back again");
            // Changes in one tick are one step.
            const float t0 = p->paramValue (CR_DECAY), s0 = p->paramValue (SH_CUTOFF);
            p->setParamValue (CR_DECAY, 6.0f); p->setParamValue (SH_CUTOFF, 300.0f);
            p->undo();
            check (std::abs (p->paramValue (CR_DECAY) - t0) < 1.0e-4f && std::abs (p->paramValue (SH_CUTOFF) - s0) < 1.0e-3f, "edits in the same moment are one undo step");
            // A preset load.
            p->loadFactoryPreset (5);
            const auto name = p->getPresetName();
            p->loadFactoryPreset (9);
            p->undo();
            check (p->getPresetName() == name, "Undo goes back to the previous preset (" + name + ")");
            // A new edit clears Redo.
            p->setParamValue (EO_MIX, 0.1f);
            check (! p->canRedo(), "a new edit clears Redo");
        }
        {
            // Dice: one module's settings, the level kept, the rest untouched; Undo exact.
            auto p = makeProcessor();
            p->loadFactoryPreset (20);
            int slot = -1;
            for (int s = 0; s < kNumSlots && slot < 0; ++s) if (p->paramValue (slotTypePid (s)) > 0.5f) slot = s;
            std::vector<float> before;
            for (int i = 0; i < NUM_PARAMS; ++i) before.push_back (p->paramValue (i));
            const int type = (int) before[(size_t) slotTypePid (slot)];
            const auto lvl = measureSound (before, false).levelDb;
            const auto r = p->diceNow (slot, 4242u);
            int moved = 0, strays = 0;
            const auto& own = paramsForModule (type);
            for (int i = 0; i < NUM_PARAMS; ++i)
            {
                if (i == GL_OUTPUT || (i >= FX_BANISH && i <= FX_REWIND)) continue;
                const bool mine = std::find (own.begin(), own.end(), i) != own.end();
                const bool changed = std::abs (before[(size_t) i] - p->paramValue (i)) > 1.0e-5f;
                moved += mine && changed; strays += ! mine && changed;
            }
            std::vector<float> after;
            for (int i = 0; i < NUM_PARAMS; ++i) after.push_back (p->paramValue (i));
            const float d = measureSound (after, false).levelDb - lvl;
            check (r.ok && moved > 0 && strays == 0 && std::abs (d) <= 2.0f, "Dice: " + juce::String (moved) + " of " + moduleInfo (type).name
                       + "'s controls re-rolled, nothing else, level within 2 dB (" + juce::String (d, 2) + ")");
            p->undo();
            bool exact = true;
            for (int i = 0; i < NUM_PARAMS; ++i) if (i < FX_BANISH || i > FX_REWIND) exact &= std::abs (before[(size_t) i] - p->paramValue (i)) < 1.0e-5f;
            check (exact, "Undo after Dice is exact");
        }
        {
            // Favourites: per user, by name (this machine's settings are restored afterwards).
            const auto saved = favouritePresets();
            setFavouritePreset ("Hall Bloom", true);
            const bool on = isFavouritePreset ("Hall Bloom");
            setFavouritePreset ("Hall Bloom", false);
            const bool off = ! isFavouritePreset ("Hall Bloom");
            for (auto& n : saved) if (n.isNotEmpty()) setFavouritePreset (n, true);
            check (on && off, "preset favourites are stored and removed");
        }
    }
    std::printf ("\n== 1.6: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        check (list.size() >= 99, juce::String ((int) list.size()) + " factory presets (87 + 12 new in 1.6)");
        for (int k = 87; k < 99; ++k)
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 12.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   (list[(size_t) k].category + " / " + list[(size_t) k].name).paddedRight (' ', 46) + " level " + juce::String (gainDb, 1)
                       + " dB  peak " + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }
}

/** 1.7: Knocker, Limbo, Mid/Side Feed, MIDI sources, Scene Morph, Euclid, history, Favourites (`GhostTests 1.7`). */
void tests17()
{
    const double sr = 48000.0;
    const auto noise = [] (int64_t i, int c) -> float { return (rng::unit (rng::hash64 (17u + (uint32_t) c, i)) * 2.0f - 1.0f) * 0.3f; };
    const auto monoNoise = [] (int64_t i, int) -> float { return (rng::unit (rng::hash64 (17u, i)) * 2.0f - 1.0f) * 0.3f; };
    const auto dryOf = [sr] (std::function<float (int64_t, int)> in, double seconds)
    {
        Render d;
        for (int64_t i = 0; i < (int64_t) (seconds * sr); ++i) { d.l.push_back (in (i, 0)); d.r.push_back (in (i, 1)); }
        return d;
    };

    std::printf ("\n== 1.7: Knocker (tempo-synced slice glitch) ==\n");
    {
        auto knock = [&] (std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, int block = 512)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Knocker });
            setup (*p);
            auto r = render (*p, seconds, block, {}, in);
            return std::make_pair (std::move (r), std::move (p));
        };
        // The engine's 32-sample FIFO delays everything by its latency: compare against that.
        const auto lat = [] (GhostProcessor& p) { return (int64_t) p.engine.latency(); };
        {
            auto [r, p] = knock ([] (GhostProcessor& q) { q.setParamValue (KN_DENSITY, 0.0f); }, 2.0, noise);
            const auto d = dryOf (noise, 2.0);
            float worst = 0;
            const auto L = lat (*p);
            for (size_t i = (size_t) L; i < r.l.size(); ++i) worst = std::max (worst, std::abs (r.l[i] - d.l[i - (size_t) L]));
            check (worst < 1.0e-6f, "Knocker at Density 0: the input (within float rounding)");
        }
        // Grid 1/16 at 120 bpm: 6000-sample slices. Every slice a stutter of 4 (Chaos 0): the
        // second quarter of each slice is its first quarter again.
        {
            auto [r, p] = knock ([] (GhostProcessor& q) { q.setParamValue (KN_DENSITY, 1.0f); q.setParamValue (KN_REVERSE, 0.0f);
                                                         q.setParamValue (KN_PITCH, 0.0f); q.setParamValue (KN_CHAOS, 0.0f); q.setParamValue (KN_REPEATS, 4.0f); }, 2.0, noise);
            const auto d = dryOf (noise, 2.0);
            const auto L = (size_t) lat (*p);
            // (A slice may start a sample early or late: its edge is read off the beat, in floating point.)
            float worst = 0;
            for (int s = 2; s < 14; ++s)
            {
                float best = 1.0e9f;
                for (int o = -2; o <= 2; ++o)
                {
                    float w = 0;
                    for (int k = 200; k < 1300; ++k)
                    {
                        const size_t start = (size_t) (s * 6000 + o);
                        w = std::max (w, std::abs (r.l[start + 1500 + (size_t) k + L] - d.l[start + (size_t) k]));
                    }
                    best = std::min (best, w);
                }
                worst = std::max (worst, best);
            }
            check (worst < 1.0e-5f, "Knocker stutter: the slice's start repeats exactly (Repeats 4: every 1500 samples; worst " + juce::String (worst, 7) + ")");
        }
        {
            auto [r, p] = knock ([] (GhostProcessor& q) { q.setParamValue (KN_DENSITY, 1.0f); q.setParamValue (KN_REVERSE, 1.0f); }, 2.0, noise);
            const auto d = dryOf (noise, 2.0);
            const auto L = (size_t) lat (*p);
            float worst = 0;
            for (int s = 2; s < 14; ++s)
            {
                float best = 1.0e9f;
                for (int o = -2; o <= 2; ++o)
                {
                    float w = 0;
                    for (int k = 300; k < 5700; ++k)
                    {
                        const size_t start = (size_t) (s * 6000 + o);
                        w = std::max (w, std::abs (r.l[start + (size_t) k + L] - d.l[start - 1 - (size_t) k]));
                    }
                    best = std::min (best, w);
                }
                worst = std::max (worst, best);
            }
            check (worst < 1.0e-5f, "Knocker reverse: the slice before, backwards (worst " + juce::String (worst, 7) + ")");
        }
        {
            // Over 256 slices at Density 0.5: about half knock, and with Chaos all three kinds appear.
            auto p = makeProcessor (sr, 32);
            setOnly (*p, { MT_Knocker });
            p->setParamValue (KN_GRID, 0.0f); p->setParamValue (KN_DENSITY, 0.5f); p->setParamValue (KN_CHAOS, 0.8f); p->setParamValue (KN_REVERSE, 0.3f);
            auto* k = dynamic_cast<Knocker*> (p->engine.moduleForTest (MT_Knocker));
            std::array<int, 4> counts {};
            int lastSlice = -1;
            render (*p, 256 * 0.0625 + 0.5, 32, [&] (GhostProcessor&, int64_t pos)
            {
                const int slice = (int) (pos / 1500);
                if (slice != lastSlice && pos % 1500 > 500) { lastSlice = slice; ++counts[(size_t) k->currentAction()]; }
            }, noise);
            const int total = counts[0] + counts[1] + counts[2] + counts[3];
            const float knocked = (float) (total - counts[0]) / (float) std::max (1, total);
            check (std::abs (knocked - 0.5f) < 0.12f && counts[1] > 0 && counts[2] > 0 && counts[3] > 0,
                   "Knocker Density 0.5: " + juce::String (knocked * 100.0f, 0) + "% of " + juce::String (total) + " slices knock (stutter "
                   + juce::String (counts[1]) + ", reverse " + juce::String (counts[2]) + ", bend " + juce::String (counts[3]) + ")");
        }
        {
            const auto in = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
            auto [r, p] = knock ([] (GhostProcessor&) {}, 6.0, in);
            const auto d = dryOf (in, 6.0);
            const float lvl = dbOf (r.rms (24000, r.l.size()) / d.rms (24000, d.l.size()));
            check (std::abs (lvl) < 2.0f && r.finite && r.peak <= 1.0f, "Knocker (defaults): level within 2 dB of the input (" + juce::String (lvl, 1) + " dB)");
            auto set = [] (GhostProcessor& q) { q.setParamValue (KN_DENSITY, 0.7f); q.setParamValue (KN_CHAOS, 0.9f); q.addModRoute (MS_W1, KN_PITCH, 0.4f); };
            auto [a, pa] = knock (set, 3.0, in, 512);
            auto [b, pb] = knock (set, 3.0, in, 37);
            check (maxDiff (a, b) == 0.0f, "Knocker: bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.7: Limbo (granular drone) ==\n");
    {
        auto limbo = [&] (std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, Hook hook = {}, int block = 512)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Limbo });
            p->setParamValue (LB_MIX, 1.0f);
            setup (*p);
            auto r = render (*p, seconds, block, hook, in);
            return std::make_pair (std::move (r), std::move (p));
        };
        {
            const auto in = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
            auto [r, p] = limbo ([] (GhostProcessor&) {}, 6.0, in);
            const auto d = dryOf (in, 6.0);
            const float lvl = dbOf (r.rms (48000, r.l.size()) / d.rms (48000, d.l.size()));
            check (std::abs (lvl) < 4.0f && r.finite && r.peak <= 1.0f, "Limbo (live): wet level within 4 dB of the input (" + juce::String (lvl, 1) + " dB), under 0 dBFS");
        }
        const auto tone = [] (float hz, double until) { return [hz, until] (int64_t i, int) -> float { return (double) i / 48000.0 < until ? 0.3f * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0) : 0.0f; }; };
        {
            // Frozen at 1.5 s, the input stopping at 2 s: it holds; without Freeze it fades out.
            auto [fr, fp] = limbo ([] (GhostProcessor& q) { q.setParamValue (LB_VOICE, 0.0f); }, 6.0, tone (440.0f, 2.0), [] (GhostProcessor& q, int64_t pos) { if (pos >= 72000 && pos < 72512) q.setParamValue (LB_FREEZE, 1.0f); });
            auto [lr, lp] = limbo ([] (GhostProcessor& q) { q.setParamValue (LB_VOICE, 0.0f); }, 6.0, tone (440.0f, 2.0));
            const float held = dbOf (fr.rms (48000 * 4, 48000 * 6) / fr.rms (48000, 48000 * 3 / 2));
            const float gone = dbOf (lr.rms (48000 * 4, 48000 * 6) + 1.0e-9f);
            check (std::abs (held) < 6.0f && gone < -80.0f, "Limbo Freeze holds the sound (" + juce::String (held, 1) + " dB, 2 to 4 s after the input stopped); "
                                                             "without it the cloud is gone (" + juce::String (gone, 0) + " dBFS)");
            const float hz = dominantHz (fr.l, 48000 * 4, sr, 200.0f, 2000.0f);
            check (std::abs (hz / 440.0f - 1.0f) < 0.02f, "Limbo frozen: it is still the held 440 Hz (" + juce::String (hz, 1) + " Hz)");
            juce::ignoreUnused (fp, lp);
        }
        {
            // A new input while frozen is not heard in the cloud.
            const auto change = [] (int64_t i, int) -> float
            { const double t = (double) i / 48000.0; return 0.3f * (float) std::sin (2.0 * 3.14159265358979 * (t < 2.0 ? 440.0 : 1000.0) * t); };
            auto [r, p] = limbo ([] (GhostProcessor& q) { q.setParamValue (LB_DRIFT, 0.0f); q.setParamValue (LB_VOICE, 0.0f); }, 5.0, change,
                                 [] (GhostProcessor& q, int64_t pos) { if (pos >= 72000 && pos < 72512) q.setParamValue (LB_FREEZE, 1.0f); });
            const float a = toneLevel (r.l, 48000 * 3, 48000, sr, 440.0f), b = toneLevel (r.l, 48000 * 3, 48000, sr, 1000.0f);
            check (dbOf (a / b) > 20.0f, "Limbo frozen: a new input (1 kHz) stays out of the cloud (440 Hz " + juce::String (dbOf (a / b), 1) + " dB above it)");
            juce::ignoreUnused (p);
        }
        {
            auto [r, p] = limbo ([] (GhostProcessor& q) { q.setParamValue (LB_VOICE, 1.0f); q.setParamValue (LB_BLEND, 1.0f); q.setParamValue (LB_DRIFT, 0.0f); },
                                 3.0, tone (440.0f, 3.0));
            const float hz = dominantHz (r.l, 48000, sr, 200.0f, 2000.0f);
            check (std::abs (hz / 880.0f - 1.0f) < 0.02f, "Limbo Voices Octave Up (Blend 100%): the cloud is at " + juce::String (hz, 1) + " Hz (880)");
            juce::ignoreUnused (p);
        }
        {
            // Freeze on and off under a held tone: no click (the recording fades, and the grains
            // reading close behind the input fade out before they reach its end).
            auto p = makeProcessor (StaticRun::fs, StaticRun::block);
            setOnly (*p, { MT_Limbo });
            p->setParamValue (LB_MIX, 1.0f);
            StaticRun run (*p);
            run.play (100);
            const int on = (int) run.l.size();
            p->setParamValue (LB_FREEZE, 1.0f);
            run.play (100);
            const int off = (int) run.l.size();
            p->setParamValue (LB_FREEZE, 0.0f);
            run.play (100);
            const float a = run.spike (on, 4 * StaticRun::block, 20000, 20000), b = run.spike (off, 4 * StaticRun::block, 20000, 20000);
            check (a < 2.5f && b < 2.5f, "Limbo Freeze on and off: no click (" + juce::String (a, 2) + ", " + juce::String (b, 2) + "; the limit is 2.5)");
        }
        {
            check (isModDestination (LB_FREEZE), "Limbo Freeze is a mod target (Ritual or a Wanderer can hold it)");
            const auto in = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
            auto set = [] (GhostProcessor& q) { q.setParamValue (LB_DRIFT, 0.8f); q.setParamValue (LB_VOICE, 4.0f); q.addModRoute (MS_W2, LB_SIZE, 0.3f); };
            auto [a, pa] = limbo (set, 3.0, in, {}, 512);
            auto [b, pb] = limbo (set, 3.0, in, {}, 37);
            check (maxDiff (a, b) == 0.0f, "Limbo: bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.7: Mid/Side Feed ==\n");
    {
        // Mid = A (300 Hz), Side = B (2 kHz): L = A + B, R = A - B.
        const auto ms = [] (int64_t i, int c) -> float
        {
            const double t = (double) i / 48000.0;
            const float a = 0.25f * (float) std::sin (2.0 * 3.14159265358979 * 300.0 * t), b = 0.2f * (float) std::sin (2.0 * 3.14159265358979 * 2000.0 * t);
            return c == 0 ? a + b : a - b;
        };
        auto run = [&] (int feed)
        {
            auto p = makeProcessor();
            setOnly (*p, { MT_Shroud });
            p->setParamValue (SH_FEED, (float) feed);
            p->setParamValue (SH_MIX, 1.0f);
            p->setParamValue (SH_CUTOFF, 150.0f);   // a low-pass far below both tones
            return render (*p, 1.0, 512, {}, ms);
        };
        const auto d = dryOf (ms, 1.0);
        const auto midOf = [] (const Render& r, size_t from, size_t to) { Render m; for (size_t i = from; i < to; ++i) { m.l.push_back (0.5f * (r.l[i] + r.r[i])); m.r.push_back (m.l.back()); } return m; };
        const auto sideOf = [] (const Render& r, size_t from, size_t to) { Render m; for (size_t i = from; i < to; ++i) { m.l.push_back (0.5f * (r.l[i] - r.r[i])); m.r.push_back (m.l.back()); } return m; };
        const auto L = (size_t) 32;
        {
            const auto r = run (FM_Mid);
            const float midDrop = dbOf (midOf (r, 24000, 48000).rms (0, 24000) / midOf (d, 24000 - L, 48000 - L).rms (0, 24000));
            float sideErr = 0;
            for (size_t i = 24000; i < 48000; ++i) sideErr = std::max (sideErr, std::abs (0.5f * (r.l[i] - r.r[i]) - 0.5f * (d.l[i - L] - d.r[i - L])));
            check (midDrop < -12.0f && sideErr < 1.0e-6f, "M/S Mid Feed: the filter takes the centre down " + juce::String (midDrop, 1) + " dB; the sides exactly as they were");
        }
        {
            const auto r = run (FM_Side);
            const float sideDrop = dbOf (sideOf (r, 24000, 48000).rms (0, 24000) / sideOf (d, 24000 - L, 48000 - L).rms (0, 24000));
            float midErr = 0;
            for (size_t i = 24000; i < 48000; ++i) midErr = std::max (midErr, std::abs (0.5f * (r.l[i] + r.r[i]) - 0.5f * (d.l[i - L] + d.r[i - L])));
            check (sideDrop < -12.0f && midErr < 1.0e-6f, "M/S Side Feed: the filter takes the sides down " + juce::String (sideDrop, 1) + " dB; the centre exactly as it was");
        }
    }

    std::printf ("\n== 1.7: MIDI sources ==\n");
    {
        auto p = makeProcessor();
        setOnly (*p, {});
        auto midi = [] (juce::MidiBuffer& m, int64_t pos)
        {
            if (pos == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 38, 0.9f), 0); m.addEvent (juce::MidiMessage::controllerEvent (1, 1, 127), 0); }
            if (pos == 512 * 10) { m.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 64), 0); m.addEvent (juce::MidiMessage::pitchWheel (1, 16383), 0); }
        };
        std::array<float, 4> afterPad {};
        renderMidi (*p, 0.2, [] (int64_t, int) { return 0.0f; }, [&] (juce::MidiBuffer& m, int64_t pos)
        {
            midi (m, pos);
            if (pos == 512 * 9) for (int k = 0; k < 4; ++k) afterPad[(size_t) k] = p->engine.feed.midiSources[(size_t) k].load();
        });
        std::array<float, 4> now {};
        for (int k = 0; k < 4; ++k) now[(size_t) k] = p->engine.feed.midiSources[(size_t) k].load();
        check (std::abs (afterPad[0] - 0.5f) < 1.0e-4f && std::abs (afterPad[2] - 1.0f) < 0.01f,
               "MIDI sources: note 38 (a pad) is not a note (Note stays " + juce::String (afterPad[0], 2) + "); the mod wheel reads " + juce::String (afterPad[2], 2));
        check (std::abs (now[0] - 72.0f / 127.0f) < 0.01f && std::abs (now[1] - 64.0f / 127.0f) < 0.02f && std::abs (now[3] - 1.0f) < 0.01f,
               "MIDI sources: Note " + juce::String (now[0], 3) + " (72 / 127), Velocity " + juce::String (now[1], 2) + ", Pitch Bend " + juce::String (now[3], 2));
        check (modSourceShortName (MS_PitchBend) == "BEND" && modSourceNames().size() == MS_Count, "MIDI sources: named in every list (Haunt chips, the Matrix)");
    }

    std::printf ("\n== 1.7: Scene Morph ==\n");
    {
        const auto tone = [] (int64_t i, int) -> float { return 0.25f * (float) std::sin (2.0 * 3.14159265358979 * 1500.0 * (double) i / 48000.0); };
        auto p = makeProcessor (sr, 32);
        setOnly (*p, { MT_Shroud });
        p->setParamValue (SH_MIX, 0.0f);
        p->setParamValue (GL_OUTPUT, 0.0f);
        p->storeScene (0);
        p->setParamValue (GL_OUTPUT, -12.0f);
        p->storeScene (1);
        p->setParamValue (slotTypePid (0), (float) MT_Crypt);
        p->storeScene (2);   // a different module
        p->setParamValue (slotTypePid (0), (float) MT_Shroud);
        p->setParamValue (GL_OUTPUT, 0.0f);
        // Corners: A = Scene 1 (0 dB), B = Scene 2 (-12 dB), C = Scene 1, D = Scene 2.
        p->setParamValue (SM_A, 1.0f); p->setParamValue (SM_B, 2.0f); p->setParamValue (SM_C, 1.0f); p->setParamValue (SM_D, 2.0f);
        p->syncMorphCorners();
        const auto levelAt = [&] (float x, float y)
        {
            p->setParamValue (SM_X, x); p->setParamValue (SM_Y, y);
            const auto r = render (*p, 0.25, 32, {}, tone);
            return dbOf (r.rms (r.l.size() - 4800, r.l.size()) / (0.25f / std::sqrt (2.0f)));
        };
        p->setParamValue (SM_ON, 1.0f);
        const float a = levelAt (0.0f, 0.0f), half = levelAt (0.5f, 0.3f);
        const float b = levelAt (1.0f, 0.0f);
        // Half way is half way along the control (its knob's travel), as a morph between presets is.
        const auto outR = rangeFor (GL_OUTPUT);
        const float mid = outR.convertFrom0to1 (0.5f * (outR.convertTo0to1 (0.0f) + outR.convertTo0to1 (-12.0f)));
        check (std::abs (a) < 0.3f && std::abs (half - mid) < 0.3f && std::abs (b + 12.0f) < 0.3f,
               "Scene Morph: X blends the corners' knobs (" + juce::String (a, 1) + ", " + juce::String (half, 1) + ", " + juce::String (b, 1)
               + " dB at X 0, 0.5, 1; half way along Output's knob is " + juce::String (mid, 1) + ")");
        check (p->paramValue (GL_OUTPUT) == 0.0f, "Scene Morph: the host's parameters are not moved while it plays");
        // Off: the morphed sound is written to the parameters, and nothing changes.
        p->setParamValue (SM_X, 0.5f);
        levelAt (0.5f, 0.3f);
        p->setParamValue (SM_ON, 0.0f);
        render (*p, 0.05, 32, {}, tone);
        p->commitMorph();
        const float afterOff = levelAt (0.5f, 0.3f);
        check (std::abs (p->paramValue (GL_OUTPUT) - mid) < 0.05f && std::abs (afterOff - mid) < 0.3f && p->canUndo(),
               "Scene Morph off: the parameters take the morphed sound (Output " + juce::String (p->paramValue (GL_OUTPUT), 2) + " dB), heard the same, one undo step");
        // Nearest corner: Scene 3 (Crypt in slot 1) at corner D; across the middle the module
        // changes through the fade.
        p->setParamValue (GL_OUTPUT, 0.0f);
        p->setParamValue (SM_D, 3.0f);
        p->syncMorphCorners();
        p->setParamValue (SM_ON, 1.0f);
        levelAt (0.1f, 0.1f);
        bool faded = false, crossfaded = false;
        p->setParamValue (SM_X, 0.9f); p->setParamValue (SM_Y, 0.9f);
        render (*p, 0.3, 32, [&] (GhostProcessor& q, int64_t) { faded |= q.engine.soundTransition() > 0.5f; crossfaded |= q.engine.slotCrossfading (0); }, tone);
        // (1.9: a corner that only changes modules crossfades the slot instead of gating.)
        check (p->engine.bank.getInt (slotTypePid (0)) == MT_Crypt && p->paramValue (slotTypePid (0)) == (float) MT_Shroud && (faded || crossfaded) && p->engine.morphNearest() == 3,
               "Scene Morph: modules follow the nearest corner (Crypt from Scene 3), through a click-free fade"
               + juce::String (crossfaded ? " (a slot crossfade)" : " (the gate)"));
        // A recalled Scene ends the morph.
        p->recallScene (0);
        check (p->paramValue (SM_ON) < 0.5f, "Scene Morph: recalling a Scene switches it off");
        check (isModDestination (SM_X) && isModDestination (SM_Y) && ! p->isSoundParameter (SM_X), "Scene Morph X and Y are mod targets, and not part of a sound (no undo steps, not in Scenes)");
    }

    std::printf ("\n== 1.7: Euclidean Ritual, lane copy and paste ==\n");
    {
        const auto str = [] (const std::vector<bool>& v) { juce::String s; for (bool b : v) s << (b ? "x" : "."); return s; };
        check (str (euclideanPattern (3, 8, 0)) == "x..x..x." && str (euclideanPattern (5, 8, 0)) == "x.xx.xx." && str (euclideanPattern (3, 8, 1)) == ".x..x..x",
               "Euclid: 3 in 8 is " + str (euclideanPattern (3, 8, 0)) + ", 5 in 8 " + str (euclideanPattern (5, 8, 0)) + ", rotated by 1 " + str (euclideanPattern (3, 8, 1)));
        auto p = makeProcessor();
        p->setParamValue (RT_STEPS, 8.0f);
        p->commitTransactionForTest();
        const int before = p->historyLabels (false).size();
        p->applyEuclid (0, 0, 3, 0, true);
        p->applyEuclid (0, 0, 3, 2, false);   // the same session: dragging Rotate
        bool ok = true;
        const auto want = euclideanPattern (3, 8, 2);
        for (int st = 0; st < 8; ++st) ok &= p->paramValue (ritualLaneStepPid (0, st)) == (want[(size_t) st] ? 1.0f : 0.0f);
        check (ok && p->paramValue (ritualLaneStepPid (0, 8)) == spec (ritualLaneStepPid (0, 8)).def && p->historyLabels (false).size() == before + 1,
               "Euclid fills the lane's active steps (the rest untouched), one undo step for the session (" + p->historyLabels (false)[0] + ")");
        p->applyEuclid (0, 2, 4, 0, true);
        check (p->paramValue (ritualLaneRatchetPid (0, 0)) == 2.0f && p->paramValue (ritualLaneRatchetPid (0, 1)) == 1.0f, "Euclid in the Ratchet view: hits roll (2), rests stay 1");
        p->copyLane (0);
        p->pasteLane (1);
        bool same = p->canPasteLane();
        for (int st = 0; st < kRitualSteps; ++st)
            same &= p->paramValue (ritualLaneStepPid (1, st)) == p->paramValue (ritualLaneStepPid (0, st))
                 && p->paramValue (ritualLaneRatchetPid (1, st)) == p->paramValue (ritualLaneRatchetPid (0, st));
        same &= p->paramValue (R2_STEPS) == 8.0f;
        check (same && p->undo() && p->paramValue (R2_STEPS) == spec (R2_STEPS).def, "Lane copy and paste: lane 2 becomes lane 1 (steps, chances, ratchets, rate, length); Undo takes it back");
    }

    std::printf ("\n== 1.7: the undo history ==\n");
    {
        auto p = makeProcessor();
        p->loadFactoryPreset (3);
        p->setParamValue (slotTypePid (0), (float) MT_Hollow);
        p->commitTransactionForTest();
        if (auto* prm = p->state.getParameter (spec (HL_DECAY).id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (0.9f); prm->endChangeGesture(); }
        p->commitTransactionForTest();
        const auto labels = p->historyLabels (false);
        check (labels.size() >= 2 && labels[0] == "Hollow Decay" && labels[labels.size() - 1].startsWith ("Preset: "),
               "History: named steps, newest first (" + labels.joinIntoString (", ") + ")");
        const float before = p->paramValue (HL_DECAY);
        const int taken = p->undoSteps (labels.size());
        check (taken == labels.size() && p->historyLabels (true).size() == labels.size() && p->historyLabels (true)[0] == labels[labels.size() - 1],
               "History: jump back " + juce::String (taken) + " steps at once; Redo's list has them, oldest step first in line");
        p->redoSteps (labels.size());
        check (std::abs (p->paramValue (HL_DECAY) - before) < 1.0e-4f, "History: Redo all the way returns to where it was");
    }

    std::printf ("\n== 1.7: Conjure from favourites ==\n");
    {
        auto p = makeProcessor();
        const auto& list = factoryPresets();
        const juce::String favName = list[10].name;
        ConjureRequest req;
        req.current.resize ((size_t) NUM_PARAMS);
        for (int i = 0; i < NUM_PARAMS; ++i) req.current[(size_t) i] = p->paramValue (i);
        req.style = CS_Favourites;
        req.seed = 99;
        req.favourites.push_back (p->presetPlain (favName));
        const auto fav = req.favourites.front();
        const auto r = ghost::conjure (req);
        bool sameChain = r.ok;
        for (int s = 0; s < kNumSlots; ++s) sameChain &= std::lround (r.plain[(size_t) slotTypePid (s)]) == std::lround (fav[(size_t) slotTypePid (s)]);
        float moved = 0;
        for (int i = 0; i < NUM_PARAMS; ++i) if (spec (i).kind == Kind::Float) moved = std::max (moved, std::abs (rangeFor (i).convertTo0to1 (r.plain[(size_t) i]) - rangeFor (i).convertTo0to1 (fav[(size_t) i])));
        check (sameChain && moved > 0.01f && std::abs (r.levelDb) < 2.0f,
               "Favourites: Conjure starts from the starred preset (" + favName + ": its chain), mutated, level within 2 dB (" + juce::String (r.levelDb, 1) + ")");
        // Dice in Favourites: the module's settings come from a favourite that uses it.
        int crypt = -1;
        for (int k = 0; k < (int) list.size() && crypt < 0; ++k)
            for (auto& [pid, v] : list[(size_t) k].values) if (pid == slotTypePid (1) && (int) v == MT_Crypt && list[(size_t) k].name != favName) { crypt = k; break; }
        req.favourites = { p->presetPlain (list[(size_t) crypt].name) };
        setOnly (*p, { MT_Shroud, MT_Crypt });
        for (int i = 0; i < NUM_PARAMS; ++i) req.current[(size_t) i] = p->paramValue (i);
        req.diceSlot = 1;
        const auto dr = ghost::conjure (req);
        bool fromFav = dr.ok;
        for (int pid : paramsForModule (MT_Crypt)) fromFav &= std::abs (dr.plain[(size_t) pid] - req.favourites[0][(size_t) pid]) < 1.0e-5f;
        check (fromFav, "Favourites: Dice takes Crypt's settings from a starred preset that uses it (" + list[(size_t) crypt].name + ")");
        req.favourites.clear(); req.diceSlot = -1;
        check (ghost::conjure (req).ok, "Favourites with nothing starred: Conjure draws as Any");
        check (p->presetPlain ("No Such Preset").empty() && conjureStyleNames()[CS_Favourites] == "Favourites", "Favourites: the Style is listed; an unknown name is skipped");
    }

    check (NUM_PARAMS >= 445 && (int) modDestinations().size() - 1 >= 171,
           juce::String (NUM_PARAMS) + " parameters (420 + 25), " + juce::String ((int) modDestinations().size() - 1) + " mod targets (156 + 15)");

    std::printf ("\n== 1.7: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        check (list.size() >= 111, juce::String ((int) list.size()) + " factory presets (99 + 12 new in 1.7)");
        for (int k = 99; k < 111; ++k)
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 12.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   juce::String (list[(size_t) k].category) + " / " + list[(size_t) k].name + "  level " + juce::String (gainDb, 1) + " dB  peak "
                   + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }
}

/** 1.8: Shade, Medium, Knocker Hold and Tape Stop, Solo/Delta, Wanderer Sync, sample-accurate
    MIDI, preset tags, Scene copy and swap (`GhostTests 1.8`). */
void tests18()
{
    const double sr = 48000.0;
    const auto sine = [] (float hz, float amp = 0.3f) { return [hz, amp] (int64_t i, int) -> float { return amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0); }; };
    const auto noise = [] (int64_t i, int c) -> float { return (rng::unit (rng::hash64 (17u + (uint32_t) c, i)) * 2.0f - 1.0f) * 0.3f; };
    const auto dryOf = [sr] (std::function<float (int64_t, int)> in, double seconds)
    {
        Render d;
        for (int64_t i = 0; i < (int64_t) (seconds * sr); ++i) { d.l.push_back (in (i, 0)); d.r.push_back (in (i, 1)); }
        return d;
    };
    const auto only = [&] (int type, std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, int block = 512)
    {
        auto p = makeProcessor (sr, block);
        setOnly (*p, { type });
        setup (*p);
        auto r = render (*p, seconds, block, {}, in);
        return r;
    };

    std::printf ("\n== 1.8: Shade (frequency shifter, ring modulator) ==\n");
    {
        const auto shade = [] (int mode, int dir, float hz) { return [=] (GhostProcessor& q) { q.setParamValue (SD_MODE, (float) mode); q.setParamValue (SD_DIR, (float) dir);
                                                                  q.setParamValue (SD_SHIFT, hz); q.setParamValue (SD_FEEDBACK, 0.0f); q.setParamValue (SD_MIX, 1.0f); }; };
        {
            const auto r = only (MT_Shade, shade (0, 0, 100.0f), 1.0, sine (1000.0f));
            const float up = toneLevel (r.l, 24000, 24000, sr, 1100.0f), lo = toneLevel (r.l, 24000, 24000, sr, 900.0f), orig = toneLevel (r.l, 24000, 24000, sr, 1000.0f);
            check (dbOf (up / lo) > 30.0f && dbOf (up / orig) > 30.0f, "Shade Shift Up 100 Hz: 1 kHz becomes 1.1 kHz (" + juce::String (dbOf (up / lo), 1) + " dB over 900 Hz, "
                                                                        + juce::String (dbOf (up / orig), 1) + " dB over 1 kHz)");
        }
        {
            const auto r = only (MT_Shade, shade (0, 1, 100.0f), 1.0, sine (1000.0f));
            const float lo = toneLevel (r.l, 24000, 24000, sr, 900.0f), up = toneLevel (r.l, 24000, 24000, sr, 1100.0f);
            check (dbOf (lo / up) > 30.0f, "Shade Shift Down 100 Hz: 1 kHz becomes 900 Hz (" + juce::String (dbOf (lo / up), 1) + " dB over 1.1 kHz)");
        }
        {
            const auto r = only (MT_Shade, shade (0, 2, 100.0f), 1.0, sine (1000.0f));
            const float lu = toneLevel (r.l, 24000, 24000, sr, 1100.0f), rd = toneLevel (r.r, 24000, 24000, sr, 900.0f);
            check (lu > 0.05f && rd > 0.05f, "Shade Both: left goes up, right goes down");
        }
        {
            const auto r = only (MT_Shade, shade (1, 0, 100.0f), 1.0, sine (1000.0f));
            const float up = toneLevel (r.l, 24000, 24000, sr, 1100.0f), lo = toneLevel (r.l, 24000, 24000, sr, 900.0f), orig = toneLevel (r.l, 24000, 24000, sr, 1000.0f);
            check (std::abs (dbOf (up / lo)) < 1.0f && dbOf (up / orig) > 30.0f, "Shade Ring: both sidebands (900 Hz and 1.1 kHz within " + juce::String (std::abs (dbOf (up / lo)), 2) + " dB), the carrier gone");
        }
        {
            // The barber pole: a 1 kHz burst, shifted up 50 Hz each time round a 100 ms loop.
            const auto burst = [] (int64_t i, int) -> float { return i < 2400 ? 0.3f * (float) std::sin (2.0 * 3.14159265358979 * 1000.0 * (double) i / 48000.0) : 0.0f; };
            const auto r = only (MT_Shade, [] (GhostProcessor& q) { q.setParamValue (SD_SHIFT, 50.0f); q.setParamValue (SD_DELAY, 100.0f); q.setParamValue (SD_FEEDBACK, 0.7f);
                                                                    q.setParamValue (SD_TONE, 20000.0f); q.setParamValue (SD_MIX, 1.0f); }, 0.5, burst);
            // The direct sound is shifted once (1050 Hz), the first echo twice, the second three times.
            const float hz1 = dominantHz (r.l, 4800 + 600, sr, 600.0f, 2000.0f, 1600), hz2 = dominantHz (r.l, 4800 * 2 + 600, sr, 600.0f, 2000.0f, 1600);
            check (std::abs (hz1 - 1100.0f) < 15.0f && std::abs (hz2 - 1150.0f) < 15.0f, "Shade Feedback: each echo 50 Hz higher (" + juce::String (hz1, 0) + " Hz, then "
                                                                                      + juce::String (hz2, 0) + " Hz)");
        }
        {
            const auto in = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
            const auto r = only (MT_Shade, [] (GhostProcessor&) {}, 6.0, in);
            const auto d = dryOf (in, 6.0);
            const float lvl = dbOf (r.rms (24000, r.l.size()) / d.rms (24000, d.l.size()));
            check (std::abs (lvl) < 2.0f && r.finite && r.peak <= 1.0f, "Shade (defaults): level within 2 dB of the input (" + juce::String (lvl, 1) + " dB)");
            const auto hot = only (MT_Shade, [] (GhostProcessor& q) { q.setParamValue (SD_FEEDBACK, 0.92f); q.setParamValue (SD_MIX, 1.0f); }, 6.0, in);
            check (hot.finite && hot.peak <= 1.0f, "Shade at full Feedback: stays finite and under 0 dBFS (peak " + juce::String (hot.peak, 2) + ")");
            auto set = [] (GhostProcessor& q) { q.setParamValue (SD_DIR, 2.0f); q.addModRoute (MS_W1, SD_SHIFT, 0.3f); };
            check (maxDiff (only (MT_Shade, set, 3.0, in, 512), only (MT_Shade, set, 3.0, in, 37)) == 0.0f, "Shade: bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.8: Medium (vocoder) ==\n");
    {
        const auto in = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
        {
            const auto r = only (MT_Medium, [] (GhostProcessor& q) { q.setParamValue (MD_MIX, 1.0f); }, 6.0, in);
            const auto d = dryOf (in, 6.0);
            const float lvl = dbOf (r.rms (24000, r.l.size()) / d.rms (24000, d.l.size()));
            check (std::abs (lvl) < 3.0f && r.finite && r.peak <= 1.0f, "Medium (wet): level within 3 dB of the input (" + juce::String (lvl, 1) + " dB)");
        }
        {
            const auto r = only (MT_Medium, [] (GhostProcessor& q) { q.setParamValue (MD_MIX, 1.0f); q.setParamValue (MD_NOISE, 0.0f); }, 1.0, [] (int64_t, int) { return 0.0f; });
            check (dbOf (r.rms (24000, r.l.size()) + 1.0e-9f) < -90.0f, "Medium: no input, no voice (the chord speaks only through the input)");
        }
        {
            // Noise in: the chord comes out. C minor, Mid register: C3 (130.8 Hz) is there, 140 Hz is not.
            const auto r = only (MT_Medium, [] (GhostProcessor& q) { q.setParamValue (MD_MIX, 1.0f); q.setParamValue (MD_NOISE, 0.0f); q.setParamValue (MD_BANDS, 2.0f); }, 2.0, noise);
            const float c3 = toneLevel (r.l, 48000, 48000, sr, 130.81f), off = toneLevel (r.l, 48000, 48000, sr, 140.0f);
            const float eb = toneLevel (r.l, 48000, 48000, sr, 155.56f), e = toneLevel (r.l, 48000, 48000, sr, 164.81f);
            check (dbOf (c3 / off) > 12.0f && dbOf (eb / e) > 10.0f, "Medium Key C Minor: the voice is on the chord (C3 " + juce::String (dbOf (c3 / off), 1)
                                                                    + " dB over 140 Hz; E-flat " + juce::String (dbOf (eb / e), 1) + " dB over E)");
        }
        {
            auto p = makeProcessor();
            setOnly (*p, { MT_Medium });
            p->setParamValue (MD_MIX, 1.0f); p->setParamValue (MD_NOISE, 0.0f); p->setParamValue (MD_MODE, 1.0f);
            const auto r = renderMidi (*p, 2.0, noise, [] (juce::MidiBuffer& m, int64_t pos) { if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 10); });
            const float a3 = toneLevel (r.l, 48000, 48000, sr, 220.0f), off = toneLevel (r.l, 48000, 48000, sr, 233.08f);
            check (dbOf (a3 / off) > 15.0f, "Medium MIDI: A3 played, the voice is at 220 Hz (" + juce::String (dbOf (a3 / off), 1) + " dB over A-sharp)");
        }
        {
            const auto centroid = [&] (float formant)
            {
                const auto r = only (MT_Medium, [formant] (GhostProcessor& q) { q.setParamValue (MD_MIX, 1.0f); q.setParamValue (MD_FORMANT, formant); }, 2.0, in);
                float num = 0, den = 0;
                for (float hz = 200.0f; hz < 8000.0f; hz *= 1.12f) { const float a = toneLevel (r.l, 48000, 48000, sr, hz); num += a * hz; den += a; }
                return num / std::max (1.0e-9f, den);
            };
            const float down = centroid (-12.0f), up = centroid (12.0f);
            check (up > down * 1.5f, "Medium Formant: +12 st raises the voice's centre (" + juce::String (down, 0) + " Hz at -12, " + juce::String (up, 0) + " Hz at +12)");
            auto set = [] (GhostProcessor& q) { q.setParamValue (MD_SCALE, 5.0f); q.addModRoute (MS_W2, MD_FORMANT, 0.3f); };
            check (maxDiff (only (MT_Medium, set, 2.0, in, 512), only (MT_Medium, set, 2.0, in, 37)) == 0.0f, "Medium: bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.8: Knocker Hold and Tape Stop ==\n");
    {
        {
            const auto r = only (MT_Knocker, [] (GhostProcessor& q) { q.setParamValue (KN_DENSITY, 1.0f); q.setParamValue (KN_STOP, 1.0f); q.setParamValue (KN_GRID, 3.0f); }, 2.0, sine (1000.0f));
            // 1/4 at 120 bpm: 24000-sample slices. A third of the way in, the tape runs at about 0.4 of its speed.
            const float hz = dominantHz (r.l, 24000 * 2 + 32 + 7000, sr, 100.0f, 2000.0f, 2048);
            check (hz < 750.0f && hz > 250.0f, "Knocker Tape Stop: 1 kHz has sunk to " + juce::String (hz, 0) + " Hz a third of the way through the slice");
        }
        {
            // Hold on during slice 4 (1/16: 6000 samples), off during slice 9: slices 5 to 9 replay slice 4.
            auto p = makeProcessor (sr, 512);
            setOnly (*p, { MT_Knocker });
            p->setParamValue (KN_DENSITY, 0.0f);
            const auto r = render (*p, 2.0, 512, [] (GhostProcessor& q, int64_t pos)
            {
                if (pos >= 4 * 6000 + 2000 && pos < 4 * 6000 + 2512) q.setParamValue (KN_HOLD, 1.0f);
                if (pos >= 9 * 6000 + 2000 && pos < 9 * 6000 + 2512) q.setParamValue (KN_HOLD, 0.0f);
            }, noise);
            const auto d = dryOf (noise, 2.0);
            const size_t L = 32;
            float heldErr = 0, afterErr = 0;
            for (int s = 5; s <= 9; ++s)
                for (int k = 300; k < 5700; ++k) heldErr = std::max (heldErr, std::abs (r.l[(size_t) (s * 6000 + k) + L] - d.l[(size_t) (4 * 6000 + k)]));
            for (int k = 300; k < 5700; ++k) afterErr = std::max (afterErr, std::abs (r.l[(size_t) (11 * 6000 + k) + L] - d.l[(size_t) (11 * 6000 + k)]));
            check (heldErr < 1.0e-5f && afterErr < 1.0e-5f, "Knocker Hold: slices 5 to 9 replay slice 4 exactly (worst " + juce::String (heldErr, 7)
                                                            + "); after Hold, the input again (" + juce::String (afterErr, 7) + ")");
        }
    }

    std::printf ("\n== 1.8: Slot Solo and Delta ==\n");
    {
        const auto in = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
        auto chain = [] (GhostProcessor& q)
        {
            setOnly (q, { MT_Shroud, MT_Wither });
            q.setParamValue (SH_CUTOFF, 600.0f); q.setParamValue (SH_MIX, 1.0f);
            q.setParamValue (WI_DRIVE, 0.6f); q.setParamValue (WI_MIX, 0.5f);
            q.setParamValue (GL_MIX, 0.3f);
        };
        auto p = makeProcessor();
        chain (*p);
        p->toggleListen (0, 0);
        const auto solo = render (*p, 2.0, 512, {}, in);
        auto ref = makeProcessor();
        setOnly (*ref, { MT_Shroud });
        ref->setParamValue (SH_CUTOFF, 600.0f); ref->setParamValue (SH_MIX, 1.0f);
        const auto alone = render (*ref, 2.0, 512, {}, in);
        float err = 0;
        for (size_t i = 4800; i < solo.l.size(); ++i) err = std::max (err, std::abs (solo.l[i] - alone.l[i]));
        check (err < 1.0e-4f && p->listeningTo() == 0, "Solo slot 1: Ghost plays only slot 1's output, all wet (Mix 30% aside; worst " + juce::String (err, 6) + ")");
        // Delta of a module at Mix 0 is silence.
        auto q = makeProcessor();
        chain (*q);
        q->setParamValue (WI_MIX, 0.0f);
        q->toggleListen (1, 1);
        const auto delta = render (*q, 2.0, 512, {}, in);
        check (dbOf (delta.rms (24000, delta.l.size()) + 1.0e-9f) < -90.0f && q->listeningTo() == 3, "Delta: a module at Mix 0 adds nothing, so its Delta is silence");
        q->toggleListen (1, 1);
        check (q->listeningTo() == -1, "Delta again: stops listening");
        juce::MemoryBlock st;
        p->getStateInformation (st);
        auto fresh = makeProcessor();
        fresh->setStateInformation (st.getData(), (int) st.getSize());
        check (fresh->listeningTo() == -1, "Solo and Delta are not saved: a project never opens soloed");
        // The switch is a 10 ms crossfade: no click.
        auto c = makeProcessor (StaticRun::fs, StaticRun::block);
        chain (*c);
        StaticRun run (*c);
        run.play (60);
        const int at = (int) run.l.size();
        c->toggleListen (0, 1);
        run.play (60);
        const int back = (int) run.l.size();
        c->toggleListen (-1, 0);
        run.play (60);
        const float a = run.spike (at, 4 * StaticRun::block, 20000, 20000), b = run.spike (back, 4 * StaticRun::block, 20000, 20000);
        check (a < 2.5f && b < 2.5f, "Solo and Delta in and out: no click (" + juce::String (a, 2) + ", " + juce::String (b, 2) + "; the limit is 2.5)");
    }

    std::printf ("\n== 1.8: Wanderer Sync ==\n");
    {
        // Synced to 1/4, a Wanderer is a function of the beat: the same place at beat 6.5 at
        // 120 bpm and at 90 bpm, at any block size.
        const auto valueAtBeat = [&] (double bpm, int block)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, {});
            p->setParamValue (W1_SYNC, 3.0f);
            p->setParamValue (GL_BPM, (float) bpm);
            const int64_t target = (int64_t) (6.5 / (bpm / 60.0) * sr);
            float v = -1.0f;
            TestHead head; head.sr = sr; head.bpm = bpm;
            p->setPlayHead (&head);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            for (int64_t pos = 0; pos <= target + 64; pos += block)
            {
                buf.clear();
                head.pos = pos;
                p->processBlock (buf, midi);
                if (pos <= target && target < pos + block) v = p->engine.feed.wander[0].load();
            }
            p->setPlayHead (nullptr);
            return v;
        };
        const float a = valueAtBeat (120.0, 32), b = valueAtBeat (90.0, 32), c = valueAtBeat (120.0, 512);
        check (std::abs (a - b) < 0.02f && std::abs (a - c) < 0.02f, "Wanderer Sync 1/4: beat 6.5 is the same place at 120 and 90 bpm and any block size ("
                                                                    + juce::String (a, 3) + ", " + juce::String (b, 3) + ", " + juce::String (c, 3) + ")");
    }

    std::printf ("\n== 1.8: sample-accurate MIDI ==\n");
    {
        // A pad and notes at odd places inside blocks: the render is the same at any block
        // size (before 1.8 an event took effect at the start of the block it came in).
        const std::vector<std::pair<int64_t, juce::MidiMessage>> events {
            { 7001, juce::MidiMessage::noteOn (1, 36, 0.9f) }, { 19333, juce::MidiMessage::noteOff (1, 36) },
            { 12345, juce::MidiMessage::noteOn (1, 60, 0.7f) }, { 30111, juce::MidiMessage::controllerEvent (1, 1, 90) } };
        const auto run = [&] (int block)
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Hollow, MT_Crypt });
            p->setParamValue (HL_MODE, 1.0f);
            p->addModRoute (MS_ModWheel, SH_CUTOFF, 0.0f);
            return renderMidi (*p, 1.0, [] (int64_t i, int c) { return signal (i, c, 48000.0); }, [&] (juce::MidiBuffer& m, int64_t pos)
            {
                for (auto& [at, msg] : events) if (at >= pos && at < pos + block) m.addEvent (msg, (int) (at - pos));
            }, block);
        };
        const auto a = run (512), b = run (37), c = run (1024);
        check (maxDiff (a, b) == 0.0f && maxDiff (a, c) == 0.0f, "MIDI events land on their sample: renders identical at block sizes 512, 37 and 1024");
        // Banish (note 36) acts from its sample, not the block's start.
        auto p = makeProcessor (sr, 512);
        setOnly (*p, { MT_Crypt });
        p->setParamValue (CR_MIX, 0.5f);
        const auto with = renderMidi (*p, 0.5, [] (int64_t i, int c) { return signal (i, c, 48000.0); }, [] (juce::MidiBuffer& m, int64_t pos) { if (pos == 7168) m.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), 300); });
        auto p2 = makeProcessor (sr, 512);
        setOnly (*p2, { MT_Crypt });
        p2->setParamValue (CR_MIX, 0.5f);
        const auto without = renderMidi (*p2, 0.5, [] (int64_t i, int c) { return signal (i, c, 48000.0); }, {});
        int first = -1;
        for (size_t i = 0; i < with.l.size() && first < 0; ++i) if (std::abs (with.l[i] - without.l[i]) > 1.0e-7f) first = (int) i;
        check (first >= 7168 + 300 && first <= 7168 + 300 + 64, "A pad note 300 samples into a block acts from there (first change at sample " + juce::String (first)
                                                                 + "; the event is at 7468, plus the 32-sample latency)");
    }

    std::printf ("\n== 1.8: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        check (list.size() >= 123 && NUM_PARAMS >= 472 && (int) modDestinations().size() - 1 >= 185,
               juce::String ((int) list.size()) + " factory presets (111 + 12 new in 1.8), " + juce::String (NUM_PARAMS) + " parameters, "
               + juce::String ((int) modDestinations().size() - 1) + " mod targets");
        for (int k = 111; k < 123; ++k)
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 12.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   juce::String (list[(size_t) k].category) + " / " + list[(size_t) k].name + "  level " + juce::String (gainDb, 1) + " dB  peak "
                   + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }

    std::printf ("\n== 1.8: preset tags, Scene copy and swap ==\n");
    {
        std::map<juce::String, int> uses;
        bool every = true;
        for (const auto& pr : factoryPresets())
        {
            const auto t = presetTags (pr);
            every &= ! t.isEmpty();
            for (auto& x : t) { ++uses[x]; every &= allPresetTags().contains (x); }
        }
        bool allUsed = true;
        for (auto& t : allPresetTags()) allUsed &= uses[t] > 0;
        check (every && allUsed, "Tags: every preset has at least one, and every tag is used (Ambient " + juce::String (uses["Ambient"]) + ", Wide " + juce::String (uses["Wide"])
                                 + ", Rhythmic " + juce::String (uses["Rhythmic"]) + ", Metallic " + juce::String (uses["Metallic"]) + ")");
        auto p = makeProcessor();
        p->loadFactoryPreset (5);
        p->storeScene (0);
        p->copyScene (0, 3);
        const bool copied = p->sceneUsed (3) && p->sceneName (3) == p->sceneName (0);
        p->loadFactoryPreset (6);
        p->storeScene (1);
        p->swapScenes (1, 3);
        check (copied && p->sceneName (1) == factoryPresets()[5].name && p->sceneName (3) == factoryPresets()[6].name, "Scenes: copy to another pad, and swap two pads");
        p->swapScenes (2, 1);
        check (p->sceneUsed (2) && ! p->sceneUsed (1), "Scenes: swapping with an empty pad moves the Scene there");
    }
}

/** 1.9: Ascension, Specter, Crypt Spring and Gated, Medium's Key voice, Shade's Delay
    Sync, Ritual slides, smooth stepped morphs, module presets (`GhostTests 1.9`). */
void tests19()
{
    const double sr = 48000.0;
    const auto sine = [] (float hz, float amp = 0.3f) { return [hz, amp] (int64_t i, int) -> float { return amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0); }; };
    const auto burst = [] (float hz, int64_t len, float amp = 0.3f) { return [=] (int64_t i, int) -> float { return i < len ? amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0) : 0.0f; }; };
    const auto noise = [] (int64_t i, int c) -> float { return (rng::unit (rng::hash64 (17u + (uint32_t) c, i)) * 2.0f - 1.0f) * 0.3f; };
    const auto music = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
    const auto dryOf = [sr] (std::function<float (int64_t, int)> in, double seconds)
    {
        Render d;
        for (int64_t i = 0; i < (int64_t) (seconds * sr); ++i) { d.l.push_back (in (i, 0)); d.r.push_back (in (i, 1)); }
        return d;
    };
    const auto only = [&] (int type, std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, int block = 512)
    {
        auto p = makeProcessor (sr, block);
        setOnly (*p, { type });
        setup (*p);
        return render (*p, seconds, block, {}, in);
    };
    const auto levelDb = [&] (const Render& r, std::function<float (int64_t, int)> in, double seconds)
    {
        const auto d = dryOf (in, seconds);
        return dbOf (r.rms (24000, r.l.size()) / d.rms (24000, d.l.size()));
    };
    const auto rmsDb = [] (const Render& r, double from, double to) { return dbOf (r.rms ((size_t) (from * 48000.0), (size_t) (to * 48000.0)) + 1.0e-9f); };

    std::printf ("\n== 1.9: Ascension (shimmer reverb) ==\n");
    {
        {
            const auto r = only (MT_Ascension, [] (GhostProcessor& q) { q.setParamValue (AS_MIX, 1.0f); }, 6.0, music);
            const float lvl = levelDb (r, music, 6.0);
            check (std::abs (lvl) < 3.0f && r.finite && r.peak <= 1.0f, "Ascension (wet): level within 3 dB of the input (" + juce::String (lvl, 1) + " dB)");
        }
        {
            // A 440 Hz note: with Shimmer the tail grows a voice an octave up (880 Hz).
            const auto tail = [&] (float shimmer, int interval, float hz)
            {
                const auto r = only (MT_Ascension, [=] (GhostProcessor& q) { q.setParamValue (AS_MIX, 1.0f); q.setParamValue (AS_SHIMMER, shimmer);
                                                                             q.setParamValue (AS_INTERVAL, (float) interval); q.setParamValue (AS_DARK, 0.0f); }, 3.0, burst (440.0f, 24000));
                return toneLevel (r.l, 48000, 48000, sr, hz) + toneLevel (r.r, 48000, 48000, sr, hz);
            };
            const float with = tail (0.8f, 0, 880.0f), without = tail (0.0f, 0, 880.0f);
            check (dbOf (with / without) > 12.0f, "Ascension Octave: the tail rises an octave (880 Hz " + juce::String (dbOf (with / without), 1) + " dB above no Shimmer)");
            const float fifth = tail (0.8f, 1, 660.0f), fifth0 = tail (0.0f, 1, 660.0f);
            check (dbOf (fifth / fifth0) > 12.0f, "Ascension Fifth: a voice at 660 Hz (" + juce::String (dbOf (fifth / fifth0), 1) + " dB)");
            const float down = tail (0.8f, 5, 220.0f), down0 = tail (0.0f, 5, 220.0f);
            check (dbOf (down / down0) > 12.0f, "Ascension Octave Down: a voice at 220 Hz (" + juce::String (dbOf (down / down0), 1) + " dB)");
        }
        {
            // Freeze: the tank holds once the input has stopped; off again, it decays.
            auto p = makeProcessor();
            setOnly (*p, { MT_Ascension });
            p->setParamValue (AS_MIX, 1.0f); p->setParamValue (AS_DECAY, 2.0f); p->setParamValue (AS_SHIMMER, 0.3f);
            const auto r = render (*p, 14.0, 512, [] (GhostProcessor& q, int64_t pos)
            {
                if (pos >= 48000 && pos < 48512) q.setParamValue (AS_FREEZE, 1.0f);
                if (pos >= 48000 * 9 && pos < 48000 * 9 + 512) q.setParamValue (AS_FREEZE, 0.0f);
            }, burst (300.0f, 48000));
            const float at2 = rmsDb (r, 2.0, 2.5), at8 = rmsDb (r, 8.0, 8.5), at13 = rmsDb (r, 13.0, 13.5);
            check (at8 > at2 - 6.0f && at13 < at8 - 30.0f && r.finite, "Ascension Freeze: held (" + juce::String (at2, 1) + " dB at 2 s, " + juce::String (at8, 1)
                                                                      + " dB at 8 s); released, it decays (" + juce::String (at13, 1) + " dB at 13 s)");
        }
        {
            const auto hot = only (MT_Ascension, [] (GhostProcessor& q) { q.setParamValue (AS_SHIMMER, 1.0f); q.setParamValue (AS_DECAY, 30.0f); q.setParamValue (AS_INTERVAL, 3.0f);
                                                                         q.setParamValue (AS_DARK, 0.0f); q.setParamValue (AS_MIX, 1.0f); }, 20.0, music);
            check (hot.finite && hot.peak <= 1.0f, "Ascension at full Shimmer and 30 s Decay: finite and under 0 dBFS (peak " + juce::String (hot.peak, 2) + ")");
            auto set = [] (GhostProcessor& q) { q.setParamValue (AS_SHIMMER, 0.7f); q.addModRoute (MS_W1, AS_SIZE, 0.3f); };
            check (maxDiff (only (MT_Ascension, set, 3.0, music, 512), only (MT_Ascension, set, 3.0, music, 37)) == 0.0f, "Ascension: bit-identical at block sizes 512 and 37");
        }
    }

    std::printf ("\n== 1.9: Specter (spectral delay) ==\n");
    {
        // When a band's echo arrives: the first time the output comes back after a short burst.
        const auto arrival = [&] (float tilt, float hz, int sync)
        {
            const auto r = only (MT_Specter, [=] (GhostProcessor& q) { q.setParamValue (SP_MIX, 1.0f); q.setParamValue (SP_FEEDBACK, 0.0f); q.setParamValue (SP_TILT, tilt);
                                                                       q.setParamValue (SP_SYNC, (float) sync); q.setParamValue (SP_TIME, 300.0f); q.setParamValue (SP_BANDS, 2.0f); }, 2.0, burst (hz, 480));
            float peak = 0; for (auto v : r.l) peak = std::max (peak, std::abs (v));
            for (size_t i = 2400; i < r.l.size(); ++i) if (std::abs (r.l[i]) > peak * 0.3f) return (float) i / 48.0f;   // ms
            return -1.0f;
        };
        const float lowUp = arrival (1.0f, 150.0f, 0), highUp = arrival (1.0f, 7000.0f, 0);
        const float lowDn = arrival (-1.0f, 150.0f, 0), highDn = arrival (-1.0f, 7000.0f, 0);
        check (highUp > lowUp * 2.5f && lowDn > highDn * 2.5f, "Specter Tilt: +1 brings the highs back last (150 Hz at " + juce::String (lowUp, 0) + " ms, 7 kHz at "
                                                              + juce::String (highUp, 0) + " ms); -1 the lows (" + juce::String (lowDn, 0) + ", " + juce::String (highDn, 0) + " ms)");
        const float flatLow = arrival (0.0f, 150.0f, 9), flatHigh = arrival (0.0f, 7000.0f, 9);
        check (std::abs (flatLow - 500.0f) < 15.0f && std::abs (flatHigh - 500.0f) < 15.0f, "Specter Sync 1/4 at 120 bpm, Tilt 0: every band at 500 ms (" + juce::String (flatLow, 0)
                                                                                         + " and " + juce::String (flatHigh, 0) + " ms)");
        const auto r = only (MT_Specter, [] (GhostProcessor& q) { q.setParamValue (SP_MIX, 1.0f); q.setParamValue (SP_FEEDBACK, 0.0f); }, 6.0, noise);
        const float lvl = levelDb (r, noise, 6.0);
        check (std::abs (lvl) < 3.0f, "Specter (wet, no feedback): the echoes as loud as the input within 3 dB (" + juce::String (lvl, 1) + " dB)");
        const auto hot = only (MT_Specter, [] (GhostProcessor& q) { q.setParamValue (SP_FEEDBACK, 0.9f); q.setParamValue (SP_TIME, 40.0f); q.setParamValue (SP_SYNC, 0.0f);
                                                                     q.setParamValue (SP_TONE, 20000.0f); q.setParamValue (SP_MIX, 1.0f); }, 10.0, music);
        check (hot.finite && hot.peak <= 1.0f, "Specter at full Feedback: finite and under 0 dBFS (peak " + juce::String (hot.peak, 2) + ")");
        auto set = [] (GhostProcessor& q) { q.setParamValue (SP_SCATTER, 0.6f); q.setParamValue (SP_SYNC, 0.0f); q.addModRoute (MS_W1, SP_TIME, 0.3f); };
        check (maxDiff (only (MT_Specter, set, 3.0, music, 512), only (MT_Specter, set, 3.0, music, 37)) == 0.0f, "Specter: bit-identical at block sizes 512 and 37");
    }

    std::printf ("\n== 1.9: Crypt Spring and Gated ==\n");
    {
        const auto crypt = [] (int type) { return [type] (GhostProcessor& q) { q.setParamValue (CR_TYPE, (float) type); q.setParamValue (CR_MIX, 1.0f); }; };
        const auto room = only (MT_Crypt, crypt (0), 6.0, music), spring = only (MT_Crypt, crypt (4), 6.0, music), gated = only (MT_Crypt, crypt (5), 6.0, music);
        const float lr = levelDb (room, music, 6.0), ls = levelDb (spring, music, 6.0), lg = levelDb (gated, music, 6.0);
        check (std::abs (ls - lr) < 3.0f && spring.finite && spring.peak <= 1.0f, "Spring: level within 3 dB of a Room (" + juce::String (ls, 1) + " against " + juce::String (lr, 1) + " dB)");
        check (std::abs (lg - lr) < 3.0f && gated.finite && gated.peak <= 1.0f, "Gated: level within 3 dB of a Room (" + juce::String (lg, 1) + " dB)");
        // A spring is dark: little above 7 kHz next to a Plate.
        const auto hi = [&] (const Render& r) { float e = 0; for (float hz = 7000.0f; hz < 14000.0f; hz *= 1.1f) e += toneLevel (r.l, 48000, 96000, sr, hz); return e; };
        const auto plate = only (MT_Crypt, crypt (1), 4.0, noise), spr = only (MT_Crypt, crypt (4), 4.0, noise);
        check (dbOf (hi (spr) / hi (plate)) < -10.0f, "Spring: dark, " + juce::String (dbOf (hi (spr) / hi (plate)), 1) + " dB above 7 kHz next to a Plate");
        // The drip: a click comes back as a chirp, its highs ahead of its lows.
        {
            const auto click = [] (int64_t i, int) -> float { return i == 100 ? 0.8f : 0.0f; };
            const auto r = only (MT_Crypt, [] (GhostProcessor& q) { q.setParamValue (CR_TYPE, 4.0f); q.setParamValue (CR_MIX, 1.0f); q.setParamValue (CR_DAMP, 0.0f);
                                                                    q.setParamValue (CR_PREDELAY, 0.0f); q.setParamValue (CR_SIZE, 0.0f); }, 0.3, click);
            // The first pass (26 ms of line plus the chain): where its 4 kHz and 300 Hz parts peak.
            const auto peakAt = [&] (float hz)
            {
                dsp::Biquad bp; bp.setNormalised (0, 0, 0, 1, 0, 0);
                const double w = 2.0 * 3.14159265358979 * hz / sr, al = std::sin (w) / (2.0 * 4.0);
                bp.setNormalised (al, 0, -al, 1 + al, -2 * std::cos (w), 1 - al);
                float best = 0; int at = 0;
                for (int i = 0; i < 4800; ++i) { const float y = std::abs (bp.tick (r.l[(size_t) i])); if (i > 600 && y > best) { best = y; at = i; } }
                return at;
            };
            const int h = peakAt (4000.0f), l = peakAt (300.0f);
            check (h < l, "Spring: the drip (a click's 4 kHz arrives " + juce::String ((l - h) / 48.0, 1) + " ms ahead of its 300 Hz)");
        }
        {
            // Gated: the tail stops after the hold; a Hall rings on.
            const auto after = [&] (int type)
            {
                const auto r = only (MT_Crypt, [type] (GhostProcessor& q) { q.setParamValue (CR_TYPE, (float) type); q.setParamValue (CR_MIX, 1.0f); q.setParamValue (CR_DECAY, 2.5f); },
                                     2.0, burst (500.0f, 9600));
                return rmsDb (r, 0.75, 1.0) - rmsDb (r, 0.05, 0.2);
            };
            const float g = after (5), h = after (2);
            check (g < -50.0f && h > -30.0f, "Gated: 0.55 s after the hit the tail is gone (" + juce::String (g, 1) + " dB), a Hall still rings (" + juce::String (h, 1) + " dB)");
        }
        {
            // Into Spring and back under sound: a 20 ms crossfade, no click.
            auto c = makeProcessor (StaticRun::fs, StaticRun::block);
            setOnly (*c, { MT_Crypt });
            c->setParamValue (CR_MIX, 0.5f);
            StaticRun run (*c);
            run.play (60);
            const int at = (int) run.l.size();
            c->setParamValue (CR_TYPE, 4.0f);
            run.play (60);
            const int back = (int) run.l.size();
            c->setParamValue (CR_TYPE, 5.0f);
            run.play (60);
            const float a = run.spike (at, 4 * StaticRun::block, 20000, 20000), b = run.spike (back, 4 * StaticRun::block, 20000, 20000);
            check (a < 2.5f && b < 2.5f, "Crypt into Spring, then Gated, under sound: no click (" + juce::String (a, 2) + ", " + juce::String (b, 2) + ")");
        }
    }

    std::printf ("\n== 1.9: Medium's Key voice, Shade's Delay Sync ==\n");
    {
        // Noise speaks through a 196 Hz tone on the Key input.
        auto p = keyedProcessor();
        setOnly (*p, { MT_Medium });
        p->setParamValue (MD_MIX, 1.0f); p->setParamValue (MD_NOISE, 0.0f); p->setParamValue (MD_CARRIER, 1.0f); p->setParamValue (MD_BANDS, 2.0f);
        const auto key = [] (int64_t i, int) { const double ph = std::fmod (196.0 * (double) i / 48000.0, 1.0); return (float) (0.1 * (2.0 * ph - 1.0)); };
        const auto r = renderKeyed (*p, 2.0, noise, key);
        const float on = toneLevel (r.l, 48000, 48000, sr, 196.0f), off = toneLevel (r.l, 48000, 48000, sr, 130.81f);
        check (dbOf (on / (off + 1.0e-9f)) > 15.0f && r.finite, "Medium Voice Key Input: the voice is the Key's 196 Hz, not the C minor chord (" + juce::String (dbOf (on / (off + 1.0e-9f)), 1) + " dB)");
        auto q = makeProcessor();   // no Key bus: the saws
        setOnly (*q, { MT_Medium });
        q->setParamValue (MD_MIX, 1.0f); q->setParamValue (MD_NOISE, 0.0f); q->setParamValue (MD_CARRIER, 1.0f); q->setParamValue (MD_BANDS, 2.0f);
        const auto s = render (*q, 2.0, 512, {}, noise);
        check (dbOf (toneLevel (s.l, 48000, 48000, sr, 130.81f) / (toneLevel (s.l, 48000, 48000, sr, 140.0f) + 1.0e-9f)) > 12.0f, "Medium Voice Key Input with no Key: the saws' chord");

        const auto echoAt = [&] (int sync)
        {
            const auto e = only (MT_Shade, [sync] (GhostProcessor& g) { g.setParamValue (SD_SYNC, (float) sync); g.setParamValue (SD_FEEDBACK, 0.5f); g.setParamValue (SD_SHIFT, 5.0f);
                                                                        g.setParamValue (SD_MIX, 1.0f); }, 1.5, burst (1000.0f, 480));
            float peak = 0; for (size_t i = 0; i < 2400; ++i) peak = std::max (peak, std::abs (e.l[i]));
            for (size_t i = 4800; i < e.l.size(); ++i) if (std::abs (e.l[i]) > peak * 0.2f) return (float) i / 48.0f;
            return -1.0f;
        };
        const float q8 = echoAt (6), q4 = echoAt (9);
        check (std::abs (q8 - 250.0f) < 10.0f && std::abs (q4 - 500.0f) < 10.0f, "Shade Delay Sync: echoes on 1/8 (" + juce::String (q8, 0) + " ms) and 1/4 (" + juce::String (q4, 0) + " ms) at 120 bpm");
    }

    std::printf ("\n== 1.9: Ritual step slides ==\n");
    {
        // Lane 1 at 1/4 (one step a beat at 120 bpm = 24000 samples), steps 0 and 1; step 0 slides.
        const auto run = [&] (int slides, float slideTime)
        {
            auto p = makeProcessor (sr, 512);
            setOnly (*p, {});
            p->setParamValue (RT_RATE, 5.0f); p->setParamValue (RT_STEPS, 2.0f); p->setParamValue (RT_GLIDE, 0.0f);
            p->setParamValue (RT_S1, 0.0f); p->setParamValue (RT_S2, 1.0f);
            p->setParamValue (RT_SLIDES, (float) slides); p->setParamValue (RT_SLIDE, slideTime);
            std::vector<float> v;
            render (*p, 2.0, 512, [&] (GhostProcessor& q, int64_t) { v.push_back (q.engine.feed.ritual.load()); }, music);
            return v;   // one value per 512-sample block
        };
        const auto none = run (0, 0.5f), slid = run (1, 0.5f), whole = run (1, 1.0f);
        // Block 30 is 15360 samples into step 0 (64%): sliding from half way, about a quarter there.
        const float a = slid[30], b = none[30], c = whole[30], d = slid[20];
        check (b < 0.01f && d < 0.01f && a > 0.15f && a < 0.45f && c > a, "Ritual slide: step 1 holds, then slides into step 2 over the last half ("
                                                                    + juce::String (a, 2) + " at 64% of the step; " + juce::String (c, 2) + " sliding the whole step; no slide " + juce::String (b, 2) + ")");
        const auto again = run (1, 0.5f);
        check (again == slid, "Ritual slide: the same on every pass (locked to the beat)");
        auto p = makeProcessor();
        p->setParamValue (RT_SLIDES, 5.0f);
        p->copyLane (0);
        p->pasteLane (1);
        check ((int) p->paramValue (R2_SLIDES) == 5, "Ritual slide: lane copy and paste carry the slides");
    }

    std::printf ("\n== 1.9: smooth stepped morphs ==\n");
    {
        // Scene Morph between a Shroud corner and a Crypt corner, swept across the middle under a
        // tone: the slot crossfades the modules (no gate, no click). The level moves a few dB as
        // the new reverb fills (its first reflections beat with the dry tone), never to silence.
        auto p = makeProcessor (StaticRun::fs, StaticRun::block);
        setOnly (*p, { MT_Shroud });
        p->setParamValue (SH_CUTOFF, 3000.0f); p->setParamValue (SH_MIX, 0.6f);
        p->storeScene (0);
        p->setParamValue (slotTypePid (0), (float) MT_Crypt); p->setParamValue (CR_MIX, 0.3f);
        p->storeScene (1);
        p->setParamValue (slotTypePid (0), (float) MT_Shroud);
        p->setParamValue (SM_A, 1.0f); p->setParamValue (SM_B, 2.0f); p->setParamValue (SM_C, 1.0f); p->setParamValue (SM_D, 2.0f);
        p->syncMorphCorners();
        p->setParamValue (SM_ON, 1.0f);
        p->setParamValue (SM_X, 0.2f); p->setParamValue (SM_Y, 0.0f);
        StaticRun run (*p);
        run.play (80);
        bool gated = false, crossed = false;
        const int at = (int) run.l.size();
        p->setParamValue (SM_X, 0.8f);
        for (int b = 0; b < 40; ++b)
        {
            run.play (1);
            gated |= p->engine.soundTransition() > 0.01f;
            crossed |= p->engine.slotCrossfading (0);
        }
        const float spike = run.spike (at, 8 * StaticRun::block, 20000, 20000);
        float lo = 1.0e9f, ref = 0.0f;
        for (int k = at - 9600; k < at + 9600; k += 480)
        {
            float e = 0; for (int i = k; i < k + 480; ++i) e += run.l[(size_t) i] * run.l[(size_t) i];
            e = std::sqrt (e / 480.0f);
            if (k < at - 4800) ref = std::max (ref, e);
            lo = std::min (lo, e);
        }
        check (crossed && ! gated && p->engine.bank.getInt (slotTypePid (0)) == MT_Crypt && spike < 2.5f && dbOf (lo / ref) > -6.0f,
               "XY morph across the middle: Shroud to Crypt crossfades the slot (no gate; quietest moment " + juce::String (dbOf (lo / ref), 1)
               + " dB; click ratio " + juce::String (spike, 2) + ")");
    }
    {
        // A Scene morphing over 1/2 note (a beat at 120 bpm = 24000 samples): Echo's mode (stepped,
        // not a module) changes at the midpoint, through the gate, the knobs moving all along.
        auto p = makeProcessor (sr, 500);
        setOnly (*p, { MT_Echo });
        p->setParamValue (EO_MODE, 0.0f); p->setParamValue (GL_OUTPUT, 0.0f);
        p->storeScene (0);
        p->setParamValue (EO_MODE, 1.0f); p->setParamValue (GL_OUTPUT, -12.0f);
        p->storeScene (1);
        p->setParamValue (EO_MODE, 0.0f); p->setParamValue (GL_OUTPUT, 0.0f);
        p->ui.sceneQuant = 0; p->ui.sceneMorph = 2;   // 1/2 note: 48000 samples
        std::vector<int> mode;
        render (*p, 2.0, 500, [&] (GhostProcessor& q, int64_t pos) { if (pos == 10000) q.recallScene (1); mode.push_back (q.engine.bank.getInt (EO_MODE)); }, music);
        // Blocks of 500: the switch at 10000, the midpoint 24000 later.
        const int quarter = (10000 + 12000) / 500, threeQ = (10000 + 40000) / 500;
        check (mode[(size_t) quarter] == 0 && mode[(size_t) threeQ] == 1 && mode.back() == 1, "Scene morph: a stepped setting switches at the midpoint (still Digital a quarter of the way, Tape at three quarters)");
    }

    std::printf ("\n== 1.9: module presets ==\n");
    {
        auto p = makeProcessor();
        setOnly (*p, { MT_Echo });
        p->setParamValue (EO_MODE, 2.0f); p->setParamValue (EO_FEEDBACK, 0.66f); p->setParamValue (EO_MIX, 0.41f);
        check (p->saveModulePreset (MT_Echo, "GhostTest Echo 19"), "Module preset: an Echo saved on its own");
        const auto file = p->modulePresetFolder (MT_Echo).getChildFile ("GhostTest Echo 19.ghostmodule");
        p->setParamValue (EO_MODE, 0.0f); p->setParamValue (EO_FEEDBACK, 0.1f); p->setParamValue (EO_MIX, 0.9f); p->setParamValue (GL_OUTPUT, -3.0f);
        const bool listed = p->modulePresets (MT_Echo).contains (file);
        const bool loaded = p->loadModulePreset (MT_Echo, file);
        check (listed && loaded && (int) p->paramValue (EO_MODE) == 2 && std::abs (p->paramValue (EO_FEEDBACK) - 0.66f) < 1.0e-4f && std::abs (p->paramValue (EO_MIX) - 0.41f) < 1.0e-4f
                   && p->paramValue (GL_OUTPUT) == -3.0f,
               "Module preset: loaded back, only Echo's controls change (Output stays at -3 dB)");
        p->undo();
        check ((int) p->paramValue (EO_MODE) == 0 && std::abs (p->paramValue (EO_MIX) - 0.9f) < 1.0e-4f, "Module preset: loading is one undo step");
        check (! p->loadModulePreset (MT_Crypt, file), "Module preset: an Echo preset does not load into Crypt");
        p->resetModule (MT_Echo);
        check (p->paramValue (EO_FEEDBACK) == spec (EO_FEEDBACK).def && p->paramValue (EO_MIX) == spec (EO_MIX).def, "Module preset: Defaults puts the module back");
        file.deleteFile();
    }

    std::printf ("\n== 1.9: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        check (list.size() >= 135 && (int) modDestinations().size() - 1 >= 185, juce::String ((int) list.size()) + " factory presets (123 + 12 new), "
                                                                                + juce::String (NUM_PARAMS) + " parameters, " + juce::String ((int) modDestinations().size() - 1) + " mod targets");
        for (int k = 123; k < 135; ++k)
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 14.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   juce::String (list[(size_t) k].category) + " / " + list[(size_t) k].name + "  level " + juce::String (gainDb, 1) + " dB  peak "
                   + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }
}

/** 1.10: Vortex, Relic, factory module presets (`GhostTests 1.10`). */
void tests110()
{
    const double sr = 48000.0;
    const auto sine = [] (float hz, float amp = 0.3f) { return [hz, amp] (int64_t i, int) -> float { return amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0); }; };
    const auto music = [] (int64_t i, int c) { return signal (i, c, 48000.0); };
    const auto noise = [] (int64_t i, int c) -> float { return (rng::unit (rng::hash64 (17u + (uint32_t) c, i)) * 2.0f - 1.0f) * 0.3f; };
    const auto only = [&] (int type, std::function<void (GhostProcessor&)> setup, double seconds, std::function<float (int64_t, int)> in, int block = 512)
    {
        auto p = makeProcessor (sr, block);
        setOnly (*p, { type });
        setup (*p);
        return render (*p, seconds, block, {}, in);
    };
    const auto levelDb = [&] (const Render& r, std::function<float (int64_t, int)> in)
    {
        Render d;
        for (size_t i = 0; i < r.l.size(); ++i) { d.l.push_back (in ((int64_t) i, 0)); d.r.push_back (in ((int64_t) i, 1)); }
        return dbOf (r.rms (24000, r.l.size()) / d.rms (24000, d.l.size()));
    };
    const auto rmsDb = [] (const std::vector<float>& x, size_t from, size_t to) { double e = 0; for (size_t i = from; i < to; ++i) e += x[i] * x[i]; return dbOf ((float) std::sqrt (e / (double) (to - from)) + 1.0e-9f); };

    std::printf ("\n== 1.10: Vortex (rotary speaker) ==\n");
    {
        {
            const auto r = only (MT_Vortex, [] (GhostProcessor&) {}, 6.0, music);
            const float lvl = levelDb (r, music);
            check (std::abs (lvl) < 3.0f && r.finite && r.peak <= 1.0f, "Vortex (defaults): level within 3 dB of the input (" + juce::String (lvl, 1) + " dB)");
        }
        {
            // The horn speeds up and slows down, never jumping.
            auto p = makeProcessor (sr, 512);
            setOnly (*p, { MT_Vortex });
            auto* vx = dynamic_cast<Vortex*> (p->engine.moduleForTest (MT_Vortex));
            std::vector<float> rate;
            render (*p, 12.0, 512, [&] (GhostProcessor& q, int64_t pos)
            {
                if (pos >= 48000 * 2 && pos < 48000 * 2 + 512) q.setParamValue (VX_SPEED, 1.0f);
                if (pos >= 48000 * 7 && pos < 48000 * 7 + 512) q.setParamValue (VX_SPEED, 2.0f);
                rate.push_back (vx->hornRate());
            }, music);
            const auto at = [&] (double s) { return rate[(size_t) (s * 48000.0 / 512.0)]; };
            float maxStep = 0; for (size_t i = 2; i < rate.size(); ++i) maxStep = std::max (maxStep, std::abs (rate[i] - rate[i - 1]));
            check (std::abs (at (1.9) - 0.83f) < 0.02f && at (2.4) > 1.5f && at (2.4) < 6.0f && std::abs (at (6.9) - 6.8f) < 0.05f && at (11.9) < 0.2f && maxStep < 0.6f,
                   "Vortex Speed: Slow " + juce::String (at (1.9), 2) + " Hz, speeding up (" + juce::String (at (2.4), 2) + " Hz after 0.4 s), Fast "
                   + juce::String (at (6.9), 2) + " Hz, Brake " + juce::String (at (11.9), 2) + " Hz; no jump over " + juce::String (maxStep, 2) + " Hz a block");
        }
        {
            // On Fast, a 3 kHz tone (the horn) pulses at the horn's rate, left against right.
            const auto r = only (MT_Vortex, [] (GhostProcessor& q) { q.setParamValue (VX_SPEED, 1.0f); q.setParamValue (VX_SPREAD, 1.0f); q.setParamValue (VX_DRIVE, 0.0f); }, 4.0, sine (3000.0f, 0.2f));
            std::vector<float> el, er;
            for (size_t k = 96000; k + 480 < r.l.size(); k += 240) { el.push_back (rmsDb (r.l, k, k + 480)); er.push_back (rmsDb (r.r, k, k + 480)); }
            const auto mm = std::minmax_element (el.begin(), el.end());
            double corr = 0, ml = 0, mr = 0;
            for (size_t i = 0; i < el.size(); ++i) { ml += el[i]; mr += er[i]; }
            ml /= (double) el.size(); mr /= (double) er.size();
            double sl = 0, s2 = 0;
            for (size_t i = 0; i < el.size(); ++i) { corr += (el[i] - ml) * (er[i] - mr); sl += (el[i] - ml) * (el[i] - ml); s2 += (er[i] - mr) * (er[i] - mr); }
            corr /= std::sqrt (sl * s2 + 1e-12);
            check (*mm.second - *mm.first > 3.0f && corr < -0.3, "Vortex horn: the highs swing " + juce::String (*mm.second - *mm.first, 1) + " dB, left against right (correlation "
                                                                 + juce::String (corr, 2) + ")");
            const auto low = [&] (float bal) { const auto q = only (MT_Vortex, [bal] (GhostProcessor& g) { g.setParamValue (VX_BALANCE, bal); }, 2.0, sine (150.0f, 0.2f)); return rmsDb (q.l, 48000, 96000); };
            const float both = low (0.0f), hornOnly = low (-1.0f);
            check (both - hornOnly > 20.0f, "Vortex Horn / Drum at -1: the drum (150 Hz) gone, " + juce::String (both - hornOnly, 1) + " dB down");
        }
        {
            // Into Fast and to Brake under sound: no click.
            auto c = makeProcessor (StaticRun::fs, StaticRun::block);
            setOnly (*c, { MT_Vortex });
            StaticRun run (*c);
            run.play (60);
            const int a = (int) run.l.size();
            c->setParamValue (VX_SPEED, 1.0f);
            run.play (120);
            const int b = (int) run.l.size();
            c->setParamValue (VX_SPEED, 2.0f);
            run.play (60);
            const float s1 = run.spike (a, 4 * StaticRun::block, 20000, 20000), s2 = run.spike (b, 4 * StaticRun::block, 20000, 20000);
            check (s1 < 2.5f && s2 < 2.5f, "Vortex: Slow to Fast, Fast to Brake under sound, no click (" + juce::String (s1, 2) + ", " + juce::String (s2, 2) + ")");
        }
        auto set = [] (GhostProcessor& q) { q.setParamValue (VX_SPEED, 1.0f); q.addModRoute (MS_W1, VX_DOPPLER, 0.3f); };
        check (maxDiff (only (MT_Vortex, set, 3.0, music, 512), only (MT_Vortex, set, 3.0, music, 37)) == 0.0f, "Vortex: bit-identical at block sizes 512 and 37");
    }

    std::printf ("\n== 1.10: Relic (records and tapes, aged) ==\n");
    {
        const auto quiet = [] (GhostProcessor& q) { q.setParamValue (RL_WOW, 0.0f); q.setParamValue (RL_FLUTTER, 0.0f); };
        for (int m = 0; m < 3; ++m)
        {
            const auto r = only (MT_Relic, [m] (GhostProcessor& q) { q.setParamValue (RL_MEDIUM, (float) m); }, 6.0, music);
            const float lvl = levelDb (r, music);
            check (std::abs (lvl) < 3.5f && r.finite && r.peak <= 1.0f, juce::String (m == 0 ? "Vinyl" : m == 1 ? "Tape" : "Wax Cylinder") + ": level within 3.5 dB of the input ("
                                                                       + juce::String (lvl, 1) + " dB)");
        }
        {
            // Noise Follows: the crackle and hiss fade out after the music stops; off, they stay.
            const auto stopAt4 = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto on = only (MT_Relic, [] (GhostProcessor& q) { q.setParamValue (RL_HISS, 0.8f); }, 9.0, stopAt4);
            const auto off = only (MT_Relic, [] (GhostProcessor& q) { q.setParamValue (RL_HISS, 0.8f); q.setParamValue (RL_FOLLOW, 0.0f); }, 9.0, stopAt4);
            const float a = rmsDb (on.l, 48000 * 8, 48000 * 9), b = rmsDb (off.l, 48000 * 8, 48000 * 9), playing = rmsDb (on.l, 48000 * 1, 48000 * 3);
            check (a < -90.0f && b > -60.0f && b < playing - 20.0f, "Relic Noise Follows: silent 4 s after the music stops (" + juce::String (a, 1) + " dB); off, the noise stays ("
                                                                    + juce::String (b, 1) + " dB, under the music by " + juce::String (playing - b, 0) + " dB)");
        }
        {
            // Crackle on Vinyl: clicks counted in the noise alone (no hiss, Noise Follows off).
            const auto r = only (MT_Relic, [] (GhostProcessor& q) { q.setParamValue (RL_HISS, 0.0f); q.setParamValue (RL_FOLLOW, 0.0f); q.setParamValue (RL_CRACKLE, 1.0f); },
                                 10.0, [] (int64_t, int) { return 0.0f; });
            int clicks = 0; int64_t last = -10000;
            for (size_t i = 0; i < r.l.size(); ++i) if (std::abs (r.l[i]) > 0.02f && (int64_t) i - last > 240) { ++clicks; last = (int64_t) i; }
            check (clicks > 100 && clicks < 600 && r.peak < 0.5f, "Relic Crackle (full, Vinyl): " + juce::String (clicks / 10.0, 1) + " clicks a second, peak " + juce::String (r.peak, 2));
        }
        {
            // Wow: the pitch of a 1 kHz tone wanders; with Wow and Flutter at 0 it holds.
            const auto spreadHz = [&] (float wow)
            {
                const auto r = only (MT_Relic, [wow] (GhostProcessor& q) { q.setParamValue (RL_WOW, wow); q.setParamValue (RL_FLUTTER, 0.0f); q.setParamValue (RL_HISS, 0.0f);
                                                                          q.setParamValue (RL_CRACKLE, 0.0f); q.setParamValue (RL_AGE, 0.5f); }, 6.0, sine (1000.0f));
                float lo = 1e9f, hi = 0;
                for (size_t k = 48000; k + 4096 < r.l.size(); k += 2400) { const float hz = dominantHz (r.l, k, sr, 900.0f, 1100.0f, 4096); lo = std::min (lo, hz); hi = std::max (hi, hz); }
                return hi - lo;
            };
            const float wobble = spreadHz (1.0f), steady = spreadHz (0.0f);
            check (wobble > 4.0f && steady < 1.5f, "Relic Wow: a 1 kHz tone wanders " + juce::String (wobble, 1) + " Hz (" + juce::String (steady, 1) + " Hz without)");
        }
        {
            const auto highs = [&] (int medium, float tone)
            {
                const auto r = only (MT_Relic, [=] (GhostProcessor& q) { q.setParamValue (RL_MEDIUM, (float) medium); q.setParamValue (RL_TONE, tone); q.setParamValue (RL_CRACKLE, 0.0f);
                                                                         q.setParamValue (RL_HISS, 0.0f); }, 3.0, noise);
                float e = 0; for (float hz = 8000.0f; hz < 14000.0f; hz *= 1.1f) e += toneLevel (r.l, 48000, 96000, sr, hz);
                return e;
            };
            const float wide = highs (0, 1.0f), narrow = highs (0, 0.0f), wax = highs (2, 1.0f);
            check (dbOf (narrow / wide) < -20.0f && dbOf (wax / wide) < -20.0f, "Relic Bandwidth: narrow " + juce::String (dbOf (narrow / wide), 1) + " dB above 8 kHz; Wax Cylinder "
                                                                               + juce::String (dbOf (wax / wide), 1) + " dB");
        }
        auto set = [] (GhostProcessor& q) { q.setParamValue (RL_MEDIUM, 1.0f); q.setParamValue (RL_WEAR, 0.8f); q.setParamValue (RL_FOLLOW, 0.0f); q.addModRoute (MS_W1, RL_WOW, 0.3f); };
        const auto a = only (MT_Relic, set, 4.0, music, 512), b = only (MT_Relic, set, 4.0, music, 37), c = only (MT_Relic, set, 4.0, music, 512);
        check (maxDiff (a, b) == 0.0f && maxDiff (a, c) == 0.0f, "Relic: the noise is the same every time, bit-identical at block sizes 512 and 37");
    }

    std::printf ("\n== 1.10: factory module presets ==\n");
    {
        int fewest = 99; juce::String which;
        for (int t = 1; t < MT_Count; ++t)
        {
            const auto f = GhostProcessor::factoryModulePresets (t);
            if ((int) f.size() < fewest) { fewest = (int) f.size(); which = moduleInfo (t).name; }
        }
        check (fewest >= 2, "Every module has at least two factory module presets (fewest: " + which + ", " + juce::String (fewest) + ")");
        auto p = makeProcessor();
        setOnly (*p, { MT_Vortex });
        p->setParamValue (GL_OUTPUT, -2.0f);
        const auto f = GhostProcessor::factoryModulePresets (MT_Vortex);
        p->loadModuleValues (MT_Vortex, f[1].name, f[1].values);
        bool same = true;
        for (auto& [pid, v] : f[1].values) same &= std::abs (p->paramValue (pid) - v) < 1.0e-4f;
        check (same && p->paramValue (GL_OUTPUT) == -2.0f, "A factory module preset (" + f[1].name + ") sets only Vortex's controls");
        p->undo();
        check ((int) p->paramValue (VX_SPEED) == 0 && std::abs (p->paramValue (VX_DRIVE) - spec (VX_DRIVE).def) < 1.0e-4f, "and is one undo step");
    }

    std::printf ("\n== 1.10: the new presets (level-matched like the factory set) ==\n");
    {
        const auto& list = factoryPresets();
        check (list.size() == 147, juce::String ((int) list.size()) + " factory presets (135 + 12 new), " + juce::String (NUM_PARAMS) + " parameters, "
                                   + juce::String ((int) modDestinations().size() - 1) + " mod targets");
        for (int k = 135; k < (int) list.size(); ++k)
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (k);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            const auto r = render (*p, 14.0, 512, {}, in);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (r.rms (0, 48000 * 4) / dry.rms (0, dry.l.size()));
            const float tail = 20.0f * std::log10 (r.rms (r.l.size() - 48000, r.l.size()) + 1.0e-9f);
            check (r.finite && r.peak <= 1.0f && std::abs (gainDb) <= 2.0f && tail < -45.0f,
                   juce::String (list[(size_t) k].category) + " / " + list[(size_t) k].name + "  level " + juce::String (gainDb, 1) + " dB  peak "
                   + juce::String (r.peak, 2) + "  tail " + juce::String (tail, 1) + " dB");
        }
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 3 && juce::String (argv[1]) == "shot")
    {
        juce::StringArray flags;
        for (int i = 7; i < argc; ++i) flags.add (argv[i]);
        shotFlags = flags;
        return screenshot (juce::String (argv[2]).getIntValue(), argv[3], argc > 4 ? juce::String (argv[4]).getIntValue() : 0,
                           argc > 5 ? juce::String (argv[5]).getFloatValue() : -1.0f, argc > 6 ? juce::String (argv[6]).getIntValue() : 0,
                           flags.contains ("standalone"), flags.contains ("pro"), flags.contains ("light"), flags.contains ("lock"));
    }
    if (argc > 3 && juce::String (argv[1]) == "browser")   // 1.5: GhostTests browser <query> <file.png> [light]
    {
        auto p = makeProcessor();
        theme::apply (! (argc > 4 && juce::String (argv[4]) == "light"));
        auto b = makePresetBrowser (*p, argv[2]);
        auto img = b->createComponentSnapshot (b->getLocalBounds());
        juce::File out (argv[3]); out.deleteFile();
        juce::FileOutputStream os (out); juce::PNGImageFormat png;
        return os.openedOk() && png.writeImageToStream (img, os) ? 0 : 1;
    }
    if (argc > 4 && juce::String (argv[1]) == "ecto")
        return probeEcto (juce::String (argv[2]).getFloatValue(), juce::String (argv[3]).getFloatValue(), juce::String (argv[4]).getIntValue(), argc > 5);
    if (argc > 1 && juce::String (argv[1]) == "hum")
        return hum();
    if (argc > 1 && juce::String (argv[1]) == "hosts")
        return hosts();
    if (argc > 1 && juce::String (argv[1]) == "ectodecay") // Ectoplasm tail level vs time after the input stops
    {
        for (float shape : { 0.5f, 1.0f })
            for (float decay : { 0.6f, 0.8f, 0.9f, 0.95f, 0.99f })
            {
                auto p = makeProcessor();
                setOnly (*p, { MT_Ectoplasm });
                p->setParamValue (EC_DECAY, decay); p->setParamValue (EC_SHAPE, shape); p->setParamValue (EC_MIX, 1.0f);
                auto in = [] (int64_t i, int c) { return i < 48000 * 3 ? signal (i, c, 48000.0) : 0.0f; };
                const auto r = render (*p, 63.0, 512, {}, in);
                std::printf ("  shape %.1f decay %.2f:", shape, decay);
                for (int t : { 4, 8, 13, 23, 33, 61 })
                    std::printf ("  %2ds %6.1f", t, 20.0 * std::log10 (r.rms ((size_t) t * 48000, (size_t) (t + 2) * 48000) + 1e-9));
                std::printf (" dBFS\n");
            }
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "extremes") // every module at random extreme settings: does it fade?
    {
        for (int t = 1; t < MT_Count; ++t)
        {
            float worst = -200.0f; juce::String worstDesc;
            for (int seed = 1; seed <= 12; ++seed)
            {
                auto p = makeProcessor();
                setOnly (*p, { t });
                rng::Rand r (rng::hash (77u, (uint32_t) (t * 100 + seed)));
                juce::String desc;
                for (int pid : paramsForModule (t))
                {
                    const auto& sp = spec (pid);
                    if (sp.kind != Kind::Float) { if (sp.kind == Kind::Choice) p->setParamValue (pid, (float) (int) (r.next01() * (choicesFor (pid).size() - 0.01f))); else if (sp.kind == Kind::Bool) p->setParamValue (pid, r.next01() < 0.5f ? 1.0f : 0.0f); continue; }
                    const float v = r.next01() < 0.5f ? sp.max : (r.next01() < 0.5f ? sp.min : sp.min + (sp.max - sp.min) * r.next01());
                    p->setParamValue (pid, v);
                }
                if (t == MT_Ectoplasm) { p->setParamValue (EC_FREEZE, 0.0f); p->setParamValue (EC_DECAY, std::min (p->paramValue (EC_DECAY), 0.99f)); }
                for (int pid : paramsForModule (t)) desc << spec (pid).name << "=" << formatValue (pid, p->paramValue (pid)) << " ";
                auto in = [] (int64_t i, int c) { return i < 48000 * 3 ? signal (i, c, 48000.0) : 0.0f; };
                const auto res = render (*p, 40.0, 512, {}, in);
                const float tail = 20.0f * std::log10 (res.rms (48000 * 14, 48000 * 16) + 1e-9f);
                const float late = 20.0f * std::log10 (res.rms (res.l.size() - 48000 * 2, res.l.size()) + 1e-9f);
                if (tail > worst) { worst = tail; worstDesc = desc + "\n    level at 14-16 s " + juce::String (tail, 1) + " dBFS, at 38-40 s " + juce::String (late, 1) + " dBFS"; }
            }
            std::printf ("%-12s worst tail after 11 s of silence: %7.1f dBFS%s\n", moduleInfo (t).name, worst,
                         worst > -60.0f ? ("\n    " + worstDesc).toRawUTF8() : "");
        }
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "hostsblame") // jittering position (+-1), which modules run away?
    {
        auto run = [] (std::function<void (GhostProcessor&)> setup)
        {
            const double sr = 44100.0;
            auto p = makeProcessor (sr, 512);
            setup (*p);
            OddHead head; p->setPlayHead (&head);
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
            double gap = 0; size_t gn = 0;
            for (int64_t pos = 0, b = 0; pos < (int64_t) (sr * 8); pos += 512, ++b)
            {
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) buf.setSample (ch, i, signal (pos + i, ch, sr));
                head.pos = pos + (b % 2 ? 1 : -1); head.ppq = (double) pos / sr * 2.0;
                p->processBlock (buf, midi);
                for (int i = 0; i < 512; ++i) if (pos + i > sr * 7.1 && pos + i < sr * 7.9) { gap += buf.getSample (0, i) * buf.getSample (0, i); ++gn; }
            }
            p->setPlayHead (nullptr);
            return 10.0 * std::log10 (gap / (double) std::max<size_t> (gn, 1) + 1e-20);
        };
        std::printf ("  full initial chain: in-gap %7.1f dBFS\n", run ([] (GhostProcessor&) {}));
        std::printf ("  empty chain:        in-gap %7.1f dBFS\n", run ([] (GhostProcessor& p) { setOnly (p, {}); }));
        for (int t = 1; t < MT_Count; ++t)
            std::printf ("  %-12s alone:  in-gap %7.1f dBFS\n", moduleInfo (t).name, run ([t] (GhostProcessor& p) { setOnly (p, { t }); }));
        return 0;
    }
    if (argc > 2 && juce::String (argv[1]) == "humdump") // 40 s: room noise in -> raw float32 out (L) for spectral analysis
    {
        auto noiseIn = [] (int64_t i, int c) { return (float) (rng::unit (rng::hash64 (99u + (uint32_t) c, i)) * 2.0 - 1.0) * 0.0017f; };
        auto p = makeProcessor();
        const auto r = render (*p, 40.0, 512, {}, noiseIn, false);
        juce::FileOutputStream out (juce::File (juce::String (argv[2]) + ".out.f32")), in (juce::File (juce::String (argv[2]) + ".in.f32"));
        out.setPosition (0); out.truncate(); in.setPosition (0); in.truncate();
        for (size_t i = 0; i < r.l.size(); ++i) { out.writeFloat (r.l[i]); in.writeFloat (noiseIn ((int64_t) i, 0)); }
        std::printf ("humdump: %d samples\n", (int) r.l.size());
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "humshort") // for valgrind: 3 s, initial settings, silence in
    {
        auto p = makeProcessor();
        const auto r = render (*p, 3.0, 512, {}, [] (int64_t, int) { return 0.0f; }, false);
        std::printf ("humshort: peak %.6g\n", r.peak);
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "static") // loops, restarts, resets, sound changes ("v": every event)
    {
        std::printf ("\n== Static: loop wraps, restarts, host resets and sound changes ==\n");
        staticSuite (argc > 2 && juce::String (argv[2]) == "v");
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 2 && juce::String (argv[1]) == "conjuresave") return conjureSave (juce::String (argv[2]).getIntValue(), argc > 3);
    if (argc > 3 && juce::String (argv[1]) == "steadymax") return steadyMax (juce::String (argv[2]).getIntValue(), juce::String (argv[3]).getIntValue());
    if (argc > 1 && juce::String (argv[1]) == "tags")   // 1.8 diagnostic: every factory preset's tags
    {
        std::map<juce::String, int> count;
        for (const auto& pr : factoryPresets())
        {
            const auto t = presetTags (pr);
            for (auto& x : t) ++count[x];
            std::printf ("%-26s %-28s %s\n", pr.name.toRawUTF8(), pr.category.toRawUTF8(), t.joinIntoString (", ").toRawUTF8());
        }
        for (auto& [k, c] : count) std::printf ("  %s: %d\n", k.toRawUTF8(), c);
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "limboprobe") return limboProbe();
    if (argc > 2 && juce::String (argv[1]) == "wrapprobe") return wrapProbe (juce::String (argv[2]).getIntValue());
    if (argc > 3 && juce::String (argv[1]) == "stateprobe") return stateProbe (juce::String (argv[2]) == "1", juce::String (argv[3]) == "1");
    if (argc > 3 && juce::String (argv[1]) == "changeprobe") return changeProbe (juce::String (argv[2]).getIntValue(), juce::String (argv[3]).getIntValue());
    if (argc > 1 && juce::String (argv[1]) == "cpu")   // 1.9: each module's CPU alone (GhostTests cpu [type])
    {
        for (int t = 1; t < MT_Count; ++t)
        {
            if (argc > 2 && juce::String (argv[2]).getIntValue() != t) continue;
            auto p = makeProcessor();
            setOnly (*p, { t });
            const auto r = render (*p, 6.0, 512);
            std::printf ("%-13s %.2f%%\n", moduleInfo (t).name, r.cpuSeconds / r.seconds * 100.0);
        }
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.10")
    {
        tests110();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.9")
    {
        tests19();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.8")
    {
        tests18();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.7")
    {
        tests17();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.6")
    {
        tests16();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.5")
    {
        tests15();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.4")
    {
        tests14();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "1.3")
    {
        tests13();
        std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 2 && juce::String (argv[1]) == "compatwrite") return compatWrite (argv[2]);
    if (argc > 2 && juce::String (argv[1]) == "compat") return compatCheck (argv[2]);
    if (argc > 2 && juce::String (argv[1]) == "probe")
        return probe (juce::String (argv[2]).getIntValue());

    std::printf ("\n== Parameter table ==\n");
    {
        juce::StringArray ids;
        for (int i = 0; i < NUM_PARAMS; ++i) ids.add (spec (i).id);
        ids.removeDuplicates (false);
        check (ids.size() == NUM_PARAMS, juce::String (NUM_PARAMS) + " parameters, all ids unique");
        check (modDestinations().size() > 100, juce::String ((int) modDestinations().size() - 1) + " mod destinations");
        check (factoryPresets().size() >= 40, juce::String ((int) factoryPresets().size()) + " factory presets");
        auto p = makeProcessor();
        check (p->getParameters().size() == NUM_PARAMS, "host sees every parameter");
        bool indexMatches = true;
        for (int i = 0; i < NUM_PARAMS; ++i) indexMatches &= p->paramIndex (i) == i;
        check (indexMatches, "parameter index equals its table position (MIDI learn and A/B rely on it)");
        // Typed values: value -> text -> value -> text must give the same text
        // (hosts that accept typed values, and CLAP's param-conversions check).
        int bad = 0;
        juce::String firstBad;
        for (int i = 0; i < NUM_PARAMS; ++i)
        {
            auto* prm = p->getParameters()[i];
            for (int k = 0; k <= 180; ++k)
            {
                const float n = (float) k / 180.0f;
                const auto t1 = prm->getText (n, 64);
                const auto t2 = prm->getText (prm->getValueForText (t1), 64);
                if (t1 != t2) { ++bad; if (firstBad.isEmpty()) firstBad = prm->getName (64) + ": '" + t1 + "' -> '" + t2 + "'"; }
            }
        }
        check (bad == 0, "display text round-trips for every parameter" + (bad > 0 ? " (" + juce::String (bad) + " bad, e.g. " + firstBad + ")" : juce::String()));
    }

    std::printf ("\n== Each module alone (6 s, 48 kHz, block 512) ==\n");
    for (int t = 1; t < MT_Count; ++t)
    {
        auto p = makeProcessor();
        setOnly (*p, { t });
        const auto r = render (*p, 6.0, 512);
        const float cpu = (float) (r.cpuSeconds / r.seconds * 100.0);
        check (r.finite && r.peak <= 1.0f && r.rms (0, r.l.size()) > 1.0e-4f,
               juce::String (moduleInfo (t).name).paddedRight (' ', 12) + " peak " + juce::String (r.peak, 3)
                   + "  CPU " + juce::String (cpu, 2) + "% of one core");
    }

    std::printf ("\n== Module loudness (wet only, and at the default mix) ==\n");
    {
        Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
        const float ref = dry.rms (0, dry.l.size());
        for (int t = 1; t < MT_Count; ++t)
        {
            float lv[2];
            for (int k = 0; k < 2; ++k)
            {
                auto p = makeProcessor();
                setOnly (*p, { t });
                if (k == 0) for (int pid : paramsForModule (t)) if (juce::String (spec (pid).id).endsWith ("_mix")) p->setParamValue (pid, 1.0f);
                const auto r = render (*p, 4.0, 512);
                lv[k] = 20.0f * std::log10 (r.rms (0, r.l.size()) / ref);
            }
            std::printf ("  %-12s wet %6.1f dB   default mix %6.1f dB\n", moduleInfo (t).name, lv[0], lv[1]);
        }
    }

    std::printf ("\n== Heavy chain CPU (8 heavy modules, HQ, 4x oversampling) ==\n");
    {
        auto p = makeProcessor();
        setOnly (*p, { MT_Ectoplasm, MT_Apparition, MT_Crypt, MT_Echo, MT_Phantasm, MT_Poltergeist, MT_Haze, MT_Wither });
        p->setParamValue (EC_QUALITY, 1);
        p->setParamValue (AP_QUALITY, 1);
        p->setParamValue (AP_DENSITY, 60);
        p->setParamValue (AP_SIZE, 500);
        p->setParamValue (WI_OS, 2);
        p->setParamValue (PH_PASS, 0.7f);
        p->addModRoute (MS_W1, AP_PITCH);
        p->addModRoute (MS_W2, CR_SIZE);
        const auto r = render (*p, 10.0, 512);
        const float cpu = (float) (r.cpuSeconds / r.seconds * 100.0);
        check (r.finite && r.peak <= 1.0f, "worst case: CPU " + juce::String (cpu, 2) + "% of one core");
        check (cpu < 60.0f, "worst case stays well inside real time");
    }

    std::printf ("\n== Latency and alignment ==\n");
    {
        auto p = makeProcessor();
        check (p->getLatencySamples() == 32, "default chain reports 32 samples (chunk FIFO)");
        setOnly (*p, { MT_Ectoplasm });
        p->setParamValue (EC_MIX, 0.0f);
        auto impulse = [] (int64_t i, int) { return i == 1000 ? 1.0f : 0.0f; };
        auto r = render (*p, 0.5, 512, {}, impulse);
        check (p->getLatencySamples() == 32 + 2048, "Ectoplasm (Eco) reports 32 + 2048 samples, got " + juce::String (p->getLatencySamples()));
        size_t peakAt = 0;
        for (size_t i = 0; i < r.l.size(); ++i) if (std::abs (r.l[i]) > std::abs (r.l[peakAt])) peakAt = i;
        check (peakAt == (size_t) (1000 + p->getLatencySamples()), "dry path delayed by exactly the reported latency (peak at " + juce::String ((int) peakAt) + ")");

        p->setParamValue (EC_QUALITY, 2);
        render (*p, 0.1, 512);
        check (p->getLatencySamples() == 32 + 512, "Low Latency mode reports 32 + 512 samples");

        // Parallel routing must keep dry and non-latent branches aligned.
        setOnly (*p, { MT_Ectoplasm, MT_Shroud });
        p->setParamValue (EC_QUALITY, 0);
        p->setParamValue (GL_ROUTING, 1);
        p->setParamValue (SH_MIX, 0.0f);
        r = render (*p, 0.5, 512, {}, impulse);
        peakAt = 0;
        for (size_t i = 0; i < r.l.size(); ++i) if (std::abs (r.l[i]) > std::abs (r.l[peakAt])) peakAt = i;
        check (peakAt == (size_t) (1000 + p->getLatencySamples()), "parallel routing stays aligned (peak at " + juce::String ((int) peakAt) + ")");
    }

    std::printf ("\n== Ectoplasm level calibration ==\n");
    {
        auto p = makeProcessor();
        setOnly (*p, { MT_Ectoplasm });
        p->setParamValue (EC_MIX, 1.0f);
        p->setParamValue (EC_SMEAR, 0.0f);
        p->setParamValue (EC_DECAY, 0.0f);
        p->setParamValue (EC_AUTOCAP, 0.0f);
        auto noise = [] (int64_t i, int c) { return (rng::unit (rng::hash64 (3u + (uint32_t) c, i)) * 2.0f - 1.0f) * 0.25f; };
        const auto r = render (*p, 3.0, 512, {}, noise);
        const float ratio = r.rms (48000, r.l.size()) / (0.25f / std::sqrt (3.0f));
        std::printf ("  wet/dry RMS ratio %.3f (%.2f dB)\n", ratio, 20.0 * std::log10 (ratio));
        check (ratio > 0.5f && ratio < 2.0f, "Ectoplasm wet level within 6 dB of the input");
    }


    std::printf ("\n== Functional checks (does each effect do what it says?) ==\n");
    {
        const double sr = 48000.0;
        auto sine = [] (float hz) { return [hz] (int64_t i, int) { return 0.3f * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0); }; };
        auto harmonic = [] (float hz) { return [hz] (int64_t i, int)
        {
            float v = 0;
            for (int h = 1; h <= 8; ++h) v += (float) std::sin (2.0 * 3.14159265358979 * hz * h * (double) i / 48000.0) / (float) h;
            return v * 0.15f;
        }; };

        { // Apparition: -12 semitones on a 440 Hz sine lands on 220 Hz.
            auto p = makeProcessor();
            setOnly (*p, { MT_Apparition });
            p->setParamValue (AP_MIX, 1); p->setParamValue (AP_SPREAD, 0); p->setParamValue (AP_REVERSE, 0);
            p->setParamValue (AP_FEEDBACK, 0); p->setParamValue (AP_PITCH, -12); p->setParamValue (AP_QUALITY, 1);
            const auto r = render (*p, 2.0, 512, {}, sine (440.0f));
            const float hz = dominantHz (r.l, 48000, sr);
            check (std::abs (hz - 220.0f) < 3.0f, "Apparition -12 st: 440 Hz in -> " + juce::String (hz, 1) + " Hz out");
        }
        { // Formant mode: pitch-synchronous shift of a harmonic tone, fundamental 220 -> 110.
            auto p = makeProcessor();
            setOnly (*p, { MT_Apparition });
            p->setParamValue (AP_MIX, 1); p->setParamValue (AP_SPREAD, 0); p->setParamValue (AP_REVERSE, 0);
            p->setParamValue (AP_FEEDBACK, 0); p->setParamValue (AP_PITCH, -12); p->setParamValue (AP_FORMANT, 1);
            p->setParamValue (AP_SCALE, 0);
            const auto r = render (*p, 3.0, 512, {}, harmonic (220.0f));
            const float hz = dominantHz (r.l, 96000, sr, 60.0f);
            const float f110 = toneLevel (r.l, 96000, 24000, sr, 110.0f), f220 = toneLevel (r.l, 96000, 24000, sr, 220.0f);
            const float fund = dominantHz (r.l, 96000, sr, 60.0f, 160.0f);
            check (f110 > f220 * 0.3f && std::abs (fund - 110.0f) < 2.0f,
                   "Apparition formant mode: new fundamental at " + juce::String (fund, 1) + " Hz (110 Hz level "
                       + juce::String (f110, 4) + " vs 220 Hz " + juce::String (f220, 4) + ", strongest overall " + juce::String (hz, 1) + " Hz)");
        }
        { // Echo: free 250 ms, one repeat.
            auto p = makeProcessor();
            setOnly (*p, { MT_Echo });
            p->setParamValue (EO_SYNC, 0); p->setParamValue (EO_TIME, 250); p->setParamValue (EO_FEEDBACK, 0);
            p->setParamValue (EO_MIX, 1); p->setParamValue (EO_WOW, 0);
            const auto r = render (*p, 1.0, 512, {}, [] (int64_t i, int) { return i == 4800 ? 1.0f : 0.0f; });
            size_t at = 0;
            for (size_t i = 0; i < r.l.size(); ++i) if (std::abs (r.l[i]) > std::abs (r.l[at])) at = i;
            const double ms = (double) ((int) at - 4800 - p->getLatencySamples()) / 48.0;
            check (std::abs (ms - 250.0) < 1.0, "Echo 250 ms: repeat measured at " + juce::String (ms, 2) + " ms");
        }
        { // Shroud: 24 dB low-pass at 500 Hz removes a 5 kHz tone.
            auto p = makeProcessor();
            setOnly (*p, { MT_Shroud });
            p->setParamValue (SH_CUTOFF, 500); p->setParamValue (SH_RESO, 0);
            const auto r = render (*p, 1.0, 512, {}, sine (5000.0f));
            const float db = 20.0f * std::log10 (toneLevel (r.l, 9600, 24000, sr, 5000.0f) / 0.3f);
            check (db < -60.0f, "Shroud 24 dB LP @ 500 Hz: 5 kHz attenuated by " + juce::String (-db, 1) + " dB");
        }
        { // Crypt: impulse response decay roughly matches the Decay setting (2 s).
            auto p = makeProcessor();
            setOnly (*p, { MT_Crypt });
            p->setParamValue (CR_DECAY, 2.0f); p->setParamValue (CR_MIX, 1); p->setParamValue (CR_PREDELAY, 0);
            p->setParamValue (CR_MOD, 0);
            const auto r = render (*p, 3.0, 512, {}, [] (int64_t i, int) { return i == 100 ? 1.0f : 0.0f; });
            const float a = r.rms (12000, 24000), b = r.rms (60000, 72000);
            const float dbPerS = 20.0f * std::log10 (a / b) / 1.0f;
            const float t60 = 60.0f / dbPerS;
            check (t60 > 1.4f && t60 < 2.8f, "Crypt Decay 2.0 s: measured T60 " + juce::String (t60, 2) + " s");
        }
        { // Pulse gate: 'Straight' pattern at 1/16 alternates open / closed every 16th.
            auto p = makeProcessor();
            setOnly (*p, { MT_Pulse });
            p->setParamValue (PU_MODE, 2); p->setParamValue (PU_PATTERN, 0); p->setParamValue (PU_SYNC, 3);
            p->setParamValue (PU_DEPTH, 1); p->setParamValue (PU_SMOOTH, 0);
            const auto r = render (*p, 2.0, 512, {}, sine (1000.0f));
            const int lat = p->getLatencySamples();
            const size_t step = 6000; // a 16th at 120 BPM
            const float open = r.rms (lat + 48000 + 1000, lat + 48000 + step - 1000);
            const float closed = r.rms (lat + 48000 + step + 1000, lat + 48000 + 2 * step - 1000);
            check (closed < open * 0.01f, "Pulse gate: closed steps " + juce::String (20.0f * std::log10 (closed / open + 1e-9f), 1) + " dB below open");
        }
        { // Tether: mono below 150 Hz removes the side signal at 60 Hz but keeps it at 2 kHz.
            auto p = makeProcessor();
            setOnly (*p, { MT_Tether });
            p->setParamValue (TE_MONO, 150);
            auto anti = [] (int64_t i, int c)
            {
                const double t = (double) i / 48000.0;
                const float v = 0.2f * (float) (std::sin (2.0 * 3.14159265358979 * 60.0 * t) + std::sin (2.0 * 3.14159265358979 * 2000.0 * t));
                return c == 0 ? v : -v;
            };
            const auto r = render (*p, 1.0, 512, {}, anti);
            std::vector<float> side (r.l.size());
            for (size_t i = 0; i < side.size(); ++i) side[i] = (r.l[i] - r.r[i]) * 0.5f;
            const float lo = toneLevel (side, 24000, 19200, sr, 60.0f), hi = toneLevel (side, 24000, 19200, sr, 2000.0f);
            check (lo < hi * 0.1f, "Tether mono-bass: side at 60 Hz " + juce::String (20.0f * std::log10 (lo / hi + 1e-9f), 1) + " dB vs 2 kHz");
        }
        { // Ectoplasm freeze: the sound keeps sounding after the input stops.
            auto p = makeProcessor();
            setOnly (*p, { MT_Ectoplasm });
            p->setParamValue (EC_MIX, 1); p->setParamValue (EC_AUTOCAP, 0);
            const auto r = render (*p, 3.0, 512, [] (GhostProcessor& proc, int64_t pos)
            {
                if (pos >= 48000 && proc.paramValue (EC_FREEZE) < 0.5f) proc.setParamValue (EC_FREEZE, 1);
            }, [] (int64_t i, int) { return i < 52000 ? 0.3f * (float) std::sin (2.0 * 3.14159265358979 * 330.0 * (double) i / 48000.0) : 0.0f; });
            const float held = r.rms (120000, 140000);
            check (held > 0.02f, "Ectoplasm freeze: tone still sounding 1.5 s after the input stopped ("
                                     + juce::String (20.0f * std::log10 (held), 1) + " dB)");
            check (std::abs (dominantHz (r.l, 120000, sr) - 330.0f) < 5.0f, "Ectoplasm freeze keeps the pitch (" + juce::String (dominantHz (r.l, 120000, sr), 1) + " Hz)");
        }
        { // Afterlife: processed sound is held back while playing and appears in the silence.
            auto p = makeProcessor();
            setOnly (*p, { MT_Shroud });
            p->setParamValue (SH_TYPE, 1); p->setParamValue (SH_CUTOFF, 15000); // nearly removes the 330 Hz tone
            p->setParamValue (GL_AFTERLIFE, 1);
            const auto r = render (*p, 2.0, 512, {}, sine (330.0f));
            const float playing = r.rms (48000, 72000);
            check (playing > 0.15f, "Afterlife: dry passes untouched while the input plays (" + juce::String (20.0f * std::log10 (playing / 0.212f), 1) + " dB)");
        }
    }

    std::printf ("\n== Bounce determinism (same render, different host block sizes) ==\n");
    {
        auto setup = [] (GhostProcessor& p)
        {
            setOnly (p, { MT_Apparition, MT_Poltergeist, MT_Ectoplasm, MT_Phantasm, MT_Pulse, MT_Echo });
            p.addModRoute (MS_W1, AP_PITCH);
            p.addModRoute (MS_W3, PH_DEPTH);
            p.addModRoute (MS_EVP, EO_FEEDBACK);
            p.setParamValue (AP_SPREAD, 0.4f);
            p.setParamValue (PU_MODE, 2);
            p.setParamValue (GL_AFTERLIFE, 1);
            p.setParamValue (GL_MANIFEST, 0.3f);
        };
        Render renders[3];
        const int blocks[3] = { 512, 97, 1024 };
        for (int k = 0; k < 3; ++k)
        {
            auto p = makeProcessor (48000.0, blocks[k]);
            setup (*p);
            renders[k] = render (*p, 8.0, blocks[k]);
        }
        const float d1 = maxDiff (renders[0], renders[1]), d2 = maxDiff (renders[0], renders[2]);
        check (d1 < 1.0e-5f && d2 < 1.0e-5f, "max difference across block sizes: " + juce::String (std::max (d1, d2), 8));
    }

    std::printf ("\n== Transparency ==\n");
    {
        auto p = makeProcessor();
        setOnly (*p, {});
        const auto r = render (*p, 2.0, 512);
        Render dry; // the input, delayed by the reported latency
        const int lat = p->getLatencySamples();
        for (int64_t i = 0; i < (int64_t) r.l.size(); ++i)
        {
            dry.l.push_back (i >= lat ? signal (i - lat, 0, 48000.0) : 0.0f);
            dry.r.push_back (i >= lat ? signal (i - lat, 1, 48000.0) : 0.0f);
        }
        check (maxDiff (r, dry) < 1.0e-4f, "empty chain passes audio unchanged (max diff " + juce::String (maxDiff (r, dry), 7) + ")");

        setOnly (*p, { MT_Echo });
        p->setParamValue (slotBypassPid (0), 1.0f);
        auto rb = render (*p, 2.0, 512);
        // This render restarts at 0 while the last one still sounds: like a host loop,
        // the audio already in the pipeline (latency + one 32-sample chunk) plays out
        // first instead of being cut (cutting it was the 1.1.2 loop-wrap click).
        const auto skip = (size_t) (lat + 32);
        for (auto* v : { &rb.l, &rb.r }) std::fill (v->begin(), v->begin() + (std::ptrdiff_t) skip, 0.0f);
        auto dryB = dry;
        for (auto* v : { &dryB.l, &dryB.r }) std::fill (v->begin(), v->begin() + (std::ptrdiff_t) skip, 0.0f);
        check (maxDiff (rb, dryB) < 1.0e-4f, "bypassed slot passes audio unchanged (max diff " + juce::String (maxDiff (rb, dryB), 7) + ")");
    }

    std::printf ("\n== State round trip ==\n");
    {
        auto a = makeProcessor();
        a->loadFactoryPreset (14);
        a->setParamValue (EC_SMEAR, 0.77f);
        a->setParamValue (GL_OUIJA_ON, 1);
        a->captureCorner (1);
        a->summonCorners();
        a->clearCorner (2);
        juce::MemoryBlock mb;
        a->getStateInformation (mb);
        auto b = makeProcessor();
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true;
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (! sameValue (a->paramValue (i), b->paramValue (i)))
            { same = false; std::printf ("    %s: %.9g -> %.9g\n", spec (i).id, a->paramValue (i), b->paramValue (i)); }
        check (same, "all parameter values restored");
        check (b->cornerValid (0) && ! b->cornerValid (2), "Ouija corners restored");
        check (std::abs (b->engine.corners.values[1][EC_SMEAR].load() - a->engine.corners.values[1][EC_SMEAR].load()) < 1.0e-6f, "corner values restored");
        check (b->getPresetName() == a->getPresetName(), "preset name restored: " + b->getPresetName());
    }

    std::printf ("\n== Host timing (DJ-style hosts such as Serato Studio) ==\n");
    {
        // Initial settings, music-like input with silent gaps, 44.1 kHz. Each odd
        // playhead must sound like a clean host: no tone in the silence, and no
        // reset on every block (v1.1.0 hummed in Serato Studio because of this).
        const double sr = 44100.0;
        auto run = [sr] (int block, std::function<void (OddHead&, int64_t, int64_t)> head)
        {
            auto p = makeProcessor (sr, block);
            OddHead h;
            p->setPlayHead (&h);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            std::vector<float> out;
            for (int64_t pos = 0, b = 0; pos < (int64_t) (sr * 9.0); pos += block, ++b)
            {
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < block; ++i) buf.setSample (ch, i, signal (pos + i, ch, sr));
                head (h, b, pos);
                p->processBlock (buf, midi);
                for (int i = 0; i < block; ++i) out.push_back (buf.getSample (0, i));
            }
            p->setPlayHead (nullptr);
            return out;
        };
        auto gapDb = [sr] (const std::vector<float>& x)
        {
            double e = 0; size_t k = 0;
            for (size_t i = (size_t) (sr * 7.1); i < (size_t) (sr * 7.9); ++i) { e += x[i] * x[i]; ++k; }
            return 10.0 * std::log10 (e / (double) k + 1e-20);
        };
        auto same = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            float d = 0;
            for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs (a[i] - b[i]));
            return d;
        };
        const auto clean = run (512, [sr] (OddHead& h, int64_t, int64_t p) { h.pos = p; h.ppq = (double) p / sr * 2.0; });
        const double cleanGap = gapDb (clean);
        struct Odd { const char* name; std::function<void (OddHead&, int64_t, int64_t)> head; bool identical; };
        const Odd odd[] = {
            { "position frozen while playing", [] (OddHead& h, int64_t, int64_t) { h.pos = 0; h.ppq = 0; }, true },
            { "position at another sample rate", [sr] (OddHead& h, int64_t, int64_t p) { h.pos = p * 48000 / 44100; h.ppq = (double) p / sr * 2.0; }, true },
            { "position updated every other block", [sr] (OddHead& h, int64_t b, int64_t p) { h.pos = p - (b % 2) * 512; h.ppq = (double) h.pos / sr * 2.0; }, true },
            { "position jitters by one sample", [sr] (OddHead& h, int64_t b, int64_t p) { h.pos = p + (b % 2 ? 1 : -1); h.ppq = (double) p / sr * 2.0; }, false },
            { "play flag flickers every block", [sr] (OddHead& h, int64_t b, int64_t p) { h.playing = b % 2 == 0; h.pos = p; h.ppq = (double) p / sr * 2.0; }, true },
            { "no position, no tempo", [] (OddHead& h, int64_t, int64_t) { h.hasPos = h.hasPpq = h.hasBpm = false; }, true },
        };
        for (auto& o : odd)
        {
            const auto r = run (512, o.head);
            const double g = gapDb (r);
            const float d = same (r, clean);
            const bool ok = std::abs (g - cleanGap) < 3.0 && (! o.identical || d < 1.0e-6f);
            check (ok, juce::String (o.name).paddedRight (' ', 36) + " silence " + juce::String (g, 1) + " dBFS (clean " + juce::String (cleanGap, 1)
                           + ")" + (o.identical ? ", max diff vs clean " + juce::String (d, 7) : juce::String()));
        }
        // A real loop (jump back) and a seek forward are still followed.
        auto p = makeProcessor (sr, 512);
        OddHead h; p->setPlayHead (&h);
        juce::AudioBuffer<float> buf (2, 512); buf.clear(); juce::MidiBuffer midi;
        h.pos = 0; p->processBlock (buf, midi);
        h.pos = 512; p->processBlock (buf, midi);
        h.pos = 441000; p->processBlock (buf, midi); // seek forward 10 s
        check (p->engine.timelineForTest() == 441000 + 512, "a seek forward is followed (timeline " + juce::String (p->engine.timelineForTest()) + ")");
        h.pos = 1024; p->processBlock (buf, midi);   // loop back
        check (p->engine.timelineForTest() == 1024 + 512, "a loop back is followed (timeline " + juce::String (p->engine.timelineForTest()) + ")");
        p->setPlayHead (nullptr);
    }

    std::printf ("\n== Apparition worst case: feedback, density and size at maximum ==\n");
    {
        auto p = makeProcessor();
        setOnly (*p, { MT_Apparition });
        p->setParamValue (AP_FEEDBACK, 0.9f);
        p->setParamValue (AP_DENSITY, 60.0f);
        p->setParamValue (AP_SIZE, 500.0f);
        p->setParamValue (AP_MIX, 1.0f);
        auto in = [] (int64_t i, int c) { return i < 48000 * 3 ? signal (i, c, 48000.0) : 0.0f; };
        const auto r = render (*p, 16.0, 512, {}, in);
        const float tail = r.rms (r.l.size() - 48000 * 2, r.l.size());
        check (r.finite && r.peak <= 1.0f && tail < 1.0e-3f, "fades after the input stops (last 2 s " + juce::String (20.0f * std::log10 (tail + 1e-9f), 1) + " dBFS)");
    }

    std::printf ("\n== Every module at random extreme settings never builds up after the input stops ==\n");
    for (int t = 1; t < MT_Count; ++t)
    {
        float worstGrowth = -200.0f, worstLate = -200.0f;
        bool finite = true;
        for (int seed = 1; seed <= 6; ++seed)
        {
            auto p = makeProcessor();
            setOnly (*p, { t });
            rng::Rand r (rng::hash (77u, (uint32_t) (t * 100 + seed)));
            for (int pid : paramsForModule (t))
            {
                const auto& sp = spec (pid);
                float v;
                if (sp.kind == Kind::Choice) v = (float) (int) (r.next01() * ((float) choicesFor (pid).size() - 0.01f));
                else if (sp.kind == Kind::Bool) v = r.next01() < 0.5f ? 1.0f : 0.0f;
                else v = r.next01() < 0.5f ? sp.max : (r.next01() < 0.5f ? sp.min : sp.min + (sp.max - sp.min) * r.next01());
                p->setParamValue (pid, v);
            }
            // Ectoplasm's Freeze and Decay 100% hold the sound forever on purpose.
            if (t == MT_Ectoplasm) { p->setParamValue (EC_FREEZE, 0.0f); p->setParamValue (EC_DECAY, std::min (p->paramValue (EC_DECAY), 0.99f)); }
            auto in = [] (int64_t i, int c) { return i < 48000 * 3 ? signal (i, c, 48000.0) : 0.0f; };
            const auto res = render (*p, 30.0, 512, {}, in);
            finite &= res.finite && res.peak <= 1.0f;
            const float mid = 20.0f * std::log10 (res.rms (48000 * 12, 48000 * 14) + 1e-9f);
            const float late = 20.0f * std::log10 (res.rms (res.l.size() - 48000 * 2, res.l.size()) + 1e-9f);
            if (late > -90.0f) worstGrowth = std::max (worstGrowth, late - mid);
            worstLate = std::max (worstLate, late);
        }
        check (finite && worstGrowth <= 0.5f, juce::String (moduleInfo (t).name).paddedRight (' ', 12) + " loudest at 28-30 s "
                   + juce::String (worstLate, 1) + " dBFS" + (worstGrowth > -200.0f ? ", change from 12-14 s " + juce::String (worstGrowth, 1) + " dB" : juce::String()));
    }

    std::printf ("\n== Session state vs presets (view, MIDI map, A/B) ==\n");
    {
        auto a = makeProcessor();
        check (! a->ui.proMode, "a new instance opens in the Easy view");
        a->loadFactoryPreset (5);
        a->ui.proMode = true;
        a->midiLearn.startLearning (a->paramIndex (GL_MIX));
        juce::MidiBuffer cc; cc.addEvent (juce::MidiMessage::controllerEvent (1, 21, 100), 0);
        juce::AudioBuffer<float> buf (2, 256); buf.clear();
        a->processBlock (buf, cc);
        a->midiLearn.applyPending();
        a->selectSlot (1);
        a->setParamValue (GL_TILT, 3.0f);
        a->selectSlot (0);
        juce::MemoryBlock mb;
        a->getStateInformation (mb);

        auto b = makeProcessor();
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        check (b->ui.proMode, "Pro view restored with the project");
        check (b->midiLearn.ccForParam (b->paramIndex (GL_MIX)) == 21, "MIDI map restored with the project");
        b->selectSlot (1);
        check (std::abs (b->paramValue (GL_TILT) - 3.0f) < 1.0e-3f, "A/B slot B restored with the project");

        // A preset file that also carries view/MIDI/A-B data (as v1.0 presets did)
        // must only change the sound.
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GhostTest.ghostpreset");
        xml->writeTo (file);
        auto c = makeProcessor();
        c->loadFactoryPreset (0);
        check (c->loadUserPreset (file), "user preset loads");
        bool same = true;
        for (int i = 0; i < NUM_PARAMS; ++i) same &= sameValue (a->paramValue (i), c->paramValue (i));
        check (same, "preset applies every sound parameter");
        check (! c->ui.proMode && c->midiLearn.numMappings() == 0 && c->getActiveSlot() == 0,
               "preset leaves the view, MIDI map and A/B alone");

        // A latched pad: the project restores it, a preset never applies it.
        a->setParamValue (FX_GRAB, 1.0f);
        juce::MemoryBlock latched;
        a->getStateInformation (latched);
        auto d = makeProcessor();
        d->setStateInformation (latched.getData(), (int) latched.getSize());
        check (d->paramValue (FX_GRAB) >= 0.5f, "a latched pad is restored with the project");
        juce::AudioProcessor::getXmlFromBinary (latched.getData(), (int) latched.getSize())->writeTo (file);
        auto e = makeProcessor();
        e->loadUserPreset (file);
        check (e->paramValue (FX_GRAB) < 0.5f, "a preset never presses a pad");
        file.deleteFile();
    }

    std::printf ("\n== MIDI learn and MIDI-played pads ==\n");
    {
        auto p = makeProcessor();
        juce::AudioBuffer<float> buf (2, 256); buf.clear();
        const int mixIndex = p->paramIndex (GL_MIX);
        p->midiLearn.startLearning (mixIndex);
        juce::MidiBuffer m1; m1.addEvent (juce::MidiMessage::controllerEvent (3, 20, 64), 10);
        p->processBlock (buf, m1);
        check (p->midiLearn.learningParam() < 0 && p->midiLearn.ccForParam (mixIndex) == 20, "moving CC 20 maps it to Mix");
        check (m1.isEmpty(), "MIDI is consumed, not passed on");
        p->midiLearn.applyPending();
        check (std::abs (p->paramValue (GL_MIX) - 64.0f / 127.0f) < 1.0e-3f, "CC value reaches the parameter: " + juce::String (p->paramValue (GL_MIX), 3));
        // Learning the same CC for another control moves it.
        p->midiLearn.startLearning (p->paramIndex (GL_TILT));
        juce::MidiBuffer m2; m2.addEvent (juce::MidiMessage::controllerEvent (1, 20, 127), 0);
        p->processBlock (buf, m2);
        check (p->midiLearn.ccForParam (mixIndex) < 0 && p->midiLearn.ccForParam (p->paramIndex (GL_TILT)) == 20, "one CC drives one control");
        // Switches: CC 127 turns a toggle on.
        p->midiLearn.startLearning (p->paramIndex (GL_AFTERLIFE));
        juce::MidiBuffer m3; m3.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
        p->processBlock (buf, m3);
        p->midiLearn.applyPending();
        check (p->paramValue (GL_AFTERLIFE) >= 0.5f, "a learned switch follows its CC");

        // Notes 36-40 hold the pads, exactly like the pad parameters.
        juce::MidiBuffer on; on.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 0);
        p->processBlock (buf, on);
        check (p->engine.midiPads[Engine::PadGrab].load(), "note 38 holds Grave Grab");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 38), 0);
        p->processBlock (buf, off);
        check (! p->engine.midiPads[Engine::PadGrab].load(), "note-off releases it");

        // Same audio whether Banish is held from the pad parameter or from MIDI note 36.
        auto runBanish = [] (bool viaMidi)
        {
            auto q = makeProcessor();
            q->loadFactoryPreset (0);
            TestHead head; q->setPlayHead (&head);
            juce::AudioBuffer<float> b (2, 512);
            std::vector<float> out;
            for (int blk = 0; blk < 300; ++blk)
            {
                const int64_t pos = (int64_t) blk * 512;
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, signal (pos + i, c, 48000.0));
                juce::MidiBuffer m;
                if (blk == 100 || blk == 200)
                {
                    const bool press = blk == 100;
                    if (viaMidi) m.addEvent (press ? juce::MidiMessage::noteOn (1, 36, (juce::uint8) 90) : juce::MidiMessage::noteOff (1, 36), 0);
                    else q->setParamValue (FX_BANISH, press ? 1.0f : 0.0f);
                }
                head.pos = pos;
                q->processBlock (b, m);
                for (int i = 0; i < 512; ++i) out.push_back (b.getSample (0, i));
            }
            q->setPlayHead (nullptr);
            return out;
        };
        const auto viaParam = runBanish (false), viaMidi = runBanish (true);
        float d = 0, energy = 0;
        for (size_t i = 0; i < viaParam.size(); ++i) { d = std::max (d, std::abs (viaParam[i] - viaMidi[i])); energy += viaParam[i] * viaParam[i]; }
        check (energy > 1.0f && d < 1.0e-6f, "Banish from note 36 matches the pad exactly (max diff " + juce::String (d, 8) + ")");

        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        auto q = makeProcessor();
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        check (q->midiLearn.numMappings() == 2, "MIDI map survives save/restore (" + juce::String (q->midiLearn.numMappings()) + " mappings)");
    }

    std::printf ("\n== A/B compare and morph ==\n");
    {
        auto p = makeProcessor();
        p->loadFactoryPreset (3);
        p->setParamValue (GL_MIX, 0.2f);
        p->setParamValue (slotTypePid (7), (float) MT_Shroud);
        p->selectSlot (1);
        check (std::abs (p->paramValue (GL_MIX) - 0.2f) < 1.0e-4f, "B starts as a copy of A");
        p->setParamValue (GL_MIX, 0.8f);
        p->setParamValue (slotTypePid (7), (float) MT_Tether);
        p->setParamValue (FX_GRAB, 1.0f); // a held pad is not part of a sound
        p->selectSlot (0);
        check (std::abs (p->paramValue (GL_MIX) - 0.2f) < 1.0e-4f && (int) p->paramValue (slotTypePid (7)) == MT_Shroud, "A comes back unchanged");
        check (p->paramValue (FX_GRAB) >= 0.5f, "compare never presses or releases a pad");
        p->setParamValue (FX_GRAB, 0.0f);
        p->morph (0.25f);
        check (std::abs (p->paramValue (GL_MIX) - 0.35f) < 1.0e-3f && (int) p->paramValue (slotTypePid (7)) == MT_Shroud, "morph 25%: knobs blend, modules stay A");
        p->morph (0.75f);
        check (std::abs (p->paramValue (GL_MIX) - 0.65f) < 1.0e-3f && (int) p->paramValue (slotTypePid (7)) == MT_Tether, "morph 75%: knobs blend, modules flip to B");
        p->selectSlot (1);
        check (std::abs (p->paramValue (GL_MIX) - 0.8f) < 1.0e-4f, "switching after a morph loads B as stored");
        p->selectSlot (0);
        check (std::abs (p->paramValue (GL_MIX) - 0.2f) < 1.0e-4f, "and A is still A (the blend was not stored)");
        p->setParamValue (GL_MIX, 0.5f);
        p->copyActiveToOtherSlot();
        p->selectSlot (1);
        check (std::abs (p->paramValue (GL_MIX) - 0.5f) < 1.0e-4f, "copy A > B");
    }

    std::printf ("\n== Editor: Easy/Pro views and themes ==\n");
    {
        auto p = makeProcessor();
        std::unique_ptr<GhostEditor> ed (dynamic_cast<GhostEditor*> (p->createEditor()));
        ed->setSize (GhostContent::kWidth, GhostContent::kHeight);
        ed->frameForTest();
        check (ed->contentForTest().showsEasyControls(), "Easy view shows the Room, FX and slot mix only");
        const auto easyRoom = ed->contentForTest().roomBoundsForTest();
        ed->setModeForTest (true);
        check (ed->contentForTest().showsProControls(), "Pro view shows the module panel and the Spirit Board tabs");
        check (ed->contentForTest().roomBoundsForTest().getWidth() < easyRoom.getWidth(), "the Room is larger in Easy");
        for (int tab = 0; tab < 3; ++tab) { ed->showTabForTest (tab); ed->tickForTest (1.0f / 30.0f); }
        ed->setModeForTest (false);
        check (ed->contentForTest().showsEasyControls(), "back to Easy hides every Pro panel");
        const bool before = theme::isDark;
        theme::apply (! before);
        ed->frameForTest(); // rebuilds every control in the new palette
        theme::apply (before);
        ed->frameForTest();
        check (ed->contentForTest().showsEasyControls(), "a theme change keeps the view (" + juce::String (theme::generation) + " palette changes)");
        juce::Image img = ed->createComponentSnapshot (ed->getLocalBounds());
        check (img.isValid(), "editor renders after the theme rebuild");
        ed.reset();
    }

    std::printf ("\n== Factory presets (4 s each, then 14 s of silence) ==\n");
    {
        int idx = 0;
        for (auto& preset : factoryPresets())
        {
            auto p = makeProcessor();
            p->loadFactoryPreset (idx++);
            auto in = [] (int64_t i, int c) { return i < 48000 * 4 ? signal (i, c, 48000.0) : 0.0f; };
            float maxGr = 0;
            const auto r = render (*p, 18.0, 512, [&maxGr] (GhostProcessor& proc, int64_t)
            { maxGr = std::max (maxGr, proc.engine.feed.gainReduction.load()); }, in);
            const float grDb = -20.0f * std::log10 (std::max (1.0e-6f, 1.0f - maxGr));
            const float tail = r.rms (r.l.size() - 48000, r.l.size());
            const float body = r.rms (0, 48000 * 4);
            Render dry; for (int64_t i = 0; i < 48000 * 4; ++i) { dry.l.push_back (signal (i, 0, 48000.0)); dry.r.push_back (signal (i, 1, 48000.0)); }
            const float gainDb = 20.0f * std::log10 (body / dry.rms (0, dry.l.size()));
            const bool ok = r.finite && r.peak <= 1.0f && body > 1.0e-3f;
            check (ok, (preset.category + " / " + preset.name).paddedRight (' ', 50) + " peak " + juce::String (r.peak, 2)
                           + "  level " + juce::String (gainDb, 1) + " dB  limiter " + juce::String (grDb, 1) + " dB  tail " + juce::String (20.0f * std::log10 (std::max (tail, 1.0e-9f)), 1) + " dB  CPU "
                           + juce::String (r.cpuSeconds / r.seconds * 100.0, 1) + "%");
        }
    }

    std::printf ("\n== Special FX (held for 1.5 s each) ==\n");
    for (int fx : { FX_BANISH, FX_POSSESS, FX_GRAB, FX_SPIRIT, FX_REWIND })
    {
        auto p = makeProcessor();
        p->loadFactoryPreset (0);
        const auto r = render (*p, 5.0, 512, [fx] (GhostProcessor& proc, int64_t pos)
        {
            const bool held = pos >= 48000 * 2 && pos < 48000 * 3.5;
            if ((proc.paramValue (fx) >= 0.5f) != held) proc.setParamValue (fx, held ? 1.0f : 0.0f);
        });
        const float during = r.rms (48000 * 2 + 4800, (size_t) (48000 * 3.4));
        juce::String note = "rms while held " + juce::String (20.0f * std::log10 (std::max (during, 1.0e-9f)), 1) + " dB";
        if (fx == FX_BANISH)
        {
            const float end = r.rms ((size_t) (48000 * 3.0), (size_t) (48000 * 3.45));
            note << ", after the swell " << juce::String (20.0f * std::log10 (std::max (end, 1.0e-9f)), 1) << " dB";
            check (r.finite && end < 1.0e-4f, juce::String (spec (fx).name) + ": " + note);
        }
        else
            check (r.finite && r.peak <= 1.0f && during > 1.0e-4f, juce::String (spec (fx).name) + ": " + note);
    }


    std::printf ("\n== 1.2: Revenant, the Key input, Breath Key, Manifest Mode ==\n");
    {
        constexpr double sr = 48000.0;
        // A 440 Hz phrase for 1.5 s, then silence (the phrase should come back, ghosted).
        const auto phrase = [] (int64_t i, int) -> float { return i < 72000 ? 0.4f * (float) std::sin (2.0 * 3.14159265 * 440.0 * (double) i / 48000.0) : 0.0f; };
        auto revenant = [&] (std::function<void (GhostProcessor&)> setup, double seconds = 5.0, int block = 512,
                             std::function<float (int64_t, int)> input = {})
        {
            auto p = makeProcessor (sr, block);
            setOnly (*p, { MT_Revenant });
            p->setParamValue (RV_MIX, 1.0f);
            p->setParamValue (RV_TONE, 20000.0f);
            if (setup) setup (*p);
            return render (*p, seconds, block, {}, input ? input : phrase);
        };
        {
            const auto r = revenant ({}, 6.5);
            // The Silence detector holds 400 ms after the input stops; the 1.6 s phrase
            // (1 bar asked for, 1.5 s of tone recorded) returns about 0.7 s later.
            const float ghost = r.rms ((size_t) (sr * 2.4), (size_t) (sr * 3.5));
            const float hz = dominantHz (r.l, (size_t) (sr * 2.4), sr);
            check (r.finite && r.peak <= 1.0f && ghost > 0.05f && std::abs (hz - 440.0f) < 8.0f,
                   "Revenant: the phrase comes back in the silence (" + juce::String (20.0f * std::log10 (ghost), 1) + " dB rms, " + juce::String (hz, 1) + " Hz)");
            // Repeats 2 at Decay -6 dB: a second, quieter pass, then nothing.
            const float second = r.rms ((size_t) (sr * 4.0), (size_t) (sr * 5.0));
            const float after = r.rms ((size_t) (sr * 5.6), r.l.size());
            const float dropDb = 20.0f * std::log10 (second / ghost);
            check (std::abs (dropDb + 6.0f) < 0.5f && after < 1.0e-4f,
                   "Revenant: Repeats and Decay (2nd pass " + juce::String (dropDb, 1) + " dB, then silent)");
        }
        {
            const auto r = revenant ([] (GhostProcessor& p) { p.setParamValue (RV_PITCH, -12.0f); });
            const float hz = dominantHz (r.l, (size_t) (sr * 2.4), sr);
            check (std::abs (hz - 220.0f) < 5.0f, "Revenant Pitch -12: the phrase returns an octave down (" + juce::String (hz, 1) + " Hz)");
        }
        {
            // Playing again stops it at once: from 3 s the tone resumes, and 50 ms later the
            // output is the dry input alone (Ghost's 32-sample grid latency).
            const auto back = [] (int64_t i, int) -> float
            { return (i < 72000 || i >= 144000) ? 0.4f * (float) std::sin (2.0 * 3.14159265 * 440.0 * (double) i / 48000.0) : 0.0f; };
            const auto r = revenant ([] (GhostProcessor& p) { p.setParamValue (RV_REPEATS, 8.0f); }, 4.0, 512, back);
            float err = 0;
            for (int64_t i = (int64_t) (sr * 3.05); i < (int64_t) (sr * 4.0); ++i)
                err = std::max (err, std::abs (r.l[(size_t) i] - back (i - 32, 0)));
            check (err < 2.0e-3f, "Revenant stops when you play again (left over after 50 ms: " + juce::String (err, 5) + ")");
        }
        {
            const auto a = revenant ([] (GhostProcessor& p) { p.setParamValue (RV_DIRECTION, 1.0f); p.setParamValue (RV_PITCH, -5.0f); }, 5.0, 512);
            const auto b = revenant ([] (GhostProcessor& p) { p.setParamValue (RV_DIRECTION, 1.0f); p.setParamValue (RV_PITCH, -5.0f); }, 5.0, 37);
            check (maxDiff (a, b) == 0.0f && a.rms ((size_t) (sr * 2.4), (size_t) (sr * 3.4)) > 0.05f,
                   "Revenant reversed and pitched: bit-identical at block sizes 512 and 37");
        }

        // Key input helpers: the Key rides channels 2-3 of the host buffer.
        auto keyed = [] (bool stereoKey)
        {
            auto p = std::make_unique<GhostProcessor>();
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::stereo());
            l.inputBuses.add (stereoKey ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono());
            l.outputBuses.add (juce::AudioChannelSet::stereo());
            const bool ok = p->setBusesLayout (l);
            p->setRateAndBufferSizeDetails (48000.0, 512);
            p->prepareToPlay (48000.0, 512);
            return std::make_pair (std::move (p), ok);
        };
        auto renderKey = [] (GhostProcessor& p, double seconds, std::function<float (int64_t, int)> in,
                             std::function<float (int64_t, int)> key, int block = 512)
        {
            TestHead head; head.sr = 48000.0;
            p.setPlayHead (&head);
            const int keyCh = p.getBus (true, 1)->isEnabled() ? p.getBus (true, 1)->getNumberOfChannels() : 0;
            Render out;
            juce::MidiBuffer midi;
            const auto total = (int64_t) (seconds * 48000.0);
            for (int64_t pos = 0; pos < total; pos += block)
            {
                const int n = (int) std::min<int64_t> (block, total - pos);
                juce::AudioBuffer<float> buf (2 + keyCh, n);
                for (int i = 0; i < n; ++i)
                {
                    for (int c = 0; c < 2; ++c) buf.setSample (c, i, in (pos + i, c));
                    for (int c = 0; c < keyCh; ++c) buf.setSample (2 + c, i, key ? key (pos + i, c) : 0.0f);
                }
                head.pos = pos;
                p.processBlock (buf, midi);
                for (int i = 0; i < n; ++i)
                {
                    out.l.push_back (buf.getSample (0, i)); out.r.push_back (buf.getSample (1, i));
                    out.finite &= std::isfinite (buf.getSample (0, i)) && std::isfinite (buf.getSample (1, i));
                    out.peak = std::max (out.peak, std::abs (buf.getSample (0, i)));
                }
            }
            p.setPlayHead (nullptr);
            return out;
        };
        const auto voice = [] (int64_t i, int c) { return signal (i, c, 48000.0); };   // has a 1 s gap every 4 s
        const auto steady = [] (int64_t i, int) -> float { return 0.3f * (float) std::sin (2.0 * 3.14159265 * 110.0 * (double) i / 48000.0); };

        {
            auto [p, ok] = keyed (true);
            check (ok, "Key bus: stereo main with a stereo Key accepted");
            auto [q, okMono] = keyed (false);
            check (okMono, "Key bus: a mono Key accepted");
            check (! makeProcessor()->getBus (true, 1)->isEnabled(), "Key bus starts off (a plain stereo setup)");
        }
        {
            // Detect From Key, fed the input itself: bit-identical to Detect From Input.
            auto [a, okA] = keyed (true);
            auto [b, okB] = keyed (true);
            for (auto* p : { a.get(), b.get() })
            {
                setOnly (*p, { MT_Ectoplasm, MT_Revenant, MT_Crypt });
                p->setParamValue (GL_AFTERLIFE, 1.0f);
                p->addModRoute (MS_EVP, CR_SIZE, 0.5f);
            }
            b->setParamValue (GL_DETECT, 1.0f);
            const auto ra = renderKey (*a, 9.0, voice, voice);
            const auto rb = renderKey (*b, 9.0, voice, voice);
            check (okA && okB && maxDiff (ra, rb) == 0.0f, "Detect Key fed with the input = Detect Input (bit-identical: the Key rides the same grid)");
            check (b->engine.feed.keyState.load() == 1, "the Haunt panel is told: detecting from the Key");
        }
        {
            // Detect Key with no Key routed: exactly Detect Input, and said so.
            auto a = makeProcessor(), b = makeProcessor();
            for (auto* p : { a.get(), b.get() }) { setOnly (*p, { MT_Revenant, MT_Crypt }); p->setParamValue (GL_AFTERLIFE, 1.0f); }
            b->setParamValue (GL_DETECT, 1.0f);
            const auto ra = render (*a, 6.0, 512), rb = render (*b, 6.0, 512);
            check (maxDiff (ra, rb) == 0.0f && b->engine.feed.keyState.load() == 2, "Detect Key, no Key routed: follows the input (and says No Key)");
        }
        {
            // Afterlife from the Key: a steady pad never goes silent, but the vocal on the Key
            // does (1 s in every 4): the haunted pad comes through only in the vocal's gaps.
            auto [p, ok] = keyed (true);
            setOnly (*p, { MT_Crypt });
            p->setParamValue (CR_MIX, 1.0f);
            p->setParamValue (GL_AFTERLIFE, 1.0f);
            p->setParamValue (GL_DETECT, 1.0f);
            const auto r = renderKey (*p, 8.0, steady, voice);
            Render dry;
            for (int64_t i = 0; i < (int64_t) r.l.size(); ++i) { dry.l.push_back (steady (i - 32, 0)); dry.r.push_back (steady (i - 32, 1)); }
            auto wet = [&] (double a, double b)
            {
                double e = 0;
                for (int64_t i = (int64_t) (a * 48000); i < (int64_t) (b * 48000); ++i) e += std::pow (r.l[(size_t) i] - dry.l[(size_t) i], 2.0);
                return (float) std::sqrt (e / ((b - a) * 48000));
            };
            const float during = wet (5.0, 6.8), gap = wet (7.6, 7.95);
            check (ok && gap > during * 10.0f, "Afterlife from the Key: the effect opens in the vocal's gaps ("
                   + juce::String (20.0f * std::log10 (gap / std::max (during, 1.0e-9f)), 1) + " dB more wet)");
        }
        {
            // Breath, Source Key: a kick on the Key pumps a steady pad.
            auto [p, ok] = keyed (false);
            setOnly (*p, { MT_Breath });
            p->setParamValue (BR_SOURCE, 1.0f);
            p->setParamValue (BR_DEPTH, 1.0f);
            const auto kick = [] (int64_t i, int) -> float
            { const int64_t t = i % 24000; return t < 2400 ? 0.8f * (float) std::sin (2.0 * 3.14159265 * 55.0 * (double) i / 48000.0) : 0.0f; };
            const auto r = renderKey (*p, 4.0, steady, kick);
            Render lv; lv.l = r.l; lv.r = r.r;
            const float onKick = lv.rms ((size_t) (24000 * 4 + 800), (size_t) (24000 * 4 + 2200));
            const float between = lv.rms ((size_t) (24000 * 4 + 16000), (size_t) (24000 * 4 + 23000));
            check (ok && onKick < between * 0.2f, "Breath Key: the pad ducks on each kick (" + juce::String (20.0f * std::log10 (onKick / between), 1) + " dB)");
            // Breath Key with no Key routed falls back to the beat-locked pump.
            auto a = makeProcessor(), b = makeProcessor();
            for (auto* q : { a.get(), b.get() }) setOnly (*q, { MT_Breath });
            b->setParamValue (BR_SOURCE, 1.0f);
            check (maxDiff (render (*a, 3.0, 512), render (*b, 3.0, 512)) == 0.0f, "Breath Key, no Key routed: the beat-locked pump");
        }
        {
            // Manifest Mode: Routes Only at Manifest 100% with no routes = Manifest 0.
            auto a = makeProcessor(), b = makeProcessor(), c = makeProcessor();
            b->setParamValue (GL_MANIFEST_MODE, 1.0f); b->setParamValue (GL_MANIFEST, 1.0f);
            c->setParamValue (GL_MANIFEST, 1.0f);
            const auto ra = render (*a, 4.0, 512), rb = render (*b, 4.0, 512), rc = render (*c, 4.0, 512);
            check (maxDiff (ra, rb) == 0.0f && maxDiff (ra, rc) > 0.01f, "Manifest Mode Routes Only: no fixed targets (Classic still possesses)");
            // ...but a route from the Manifest source still works.
            auto d = makeProcessor();
            d->setParamValue (GL_MANIFEST_MODE, 1.0f); d->setParamValue (GL_MANIFEST, 1.0f);
            d->addModRoute (MS_Manifest, GL_TILT, 1.0f);
            check (maxDiff (ra, render (*d, 4.0, 512)) > 0.01f, "Manifest Mode Routes Only: a Manifest route still moves its target");
        }
        {
            // An older session (no 1.2 parameters) loads with the 1.2 controls at their defaults,
            // even into an instance where they were changed.
            auto src = makeProcessor();
            juce::MemoryBlock blob;
            src->getStateInformation (blob);
            auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
            for (auto* id : { "detect", "manifest_mode", "br_source", "rv_length", "rv_mix" })
                if (auto* e = xml->getChildByAttribute ("id", id)) xml->removeChildElement (e, true);
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            auto dst = makeProcessor();
            dst->setParamValue (GL_DETECT, 1.0f); dst->setParamValue (GL_MANIFEST_MODE, 1.0f);
            dst->setParamValue (BR_SOURCE, 1.0f); dst->setParamValue (RV_LENGTH, 4.0f); dst->setParamValue (RV_MIX, 0.1f);
            dst->setStateInformation (old.getData(), (int) old.getSize());
            check (dst->paramValue (GL_DETECT) == 0.0f && dst->paramValue (GL_MANIFEST_MODE) == 0.0f && dst->paramValue (BR_SOURCE) == 0.0f
                       && dst->paramValue (RV_LENGTH) == 2.0f && std::abs (dst->paramValue (RV_MIX) - 0.7f) < 1.0e-4f,
                   "a 1.1 session loads with the 1.2 controls at their defaults");
        }
    }

    tests13();
    tests14();
    tests15();
    tests16();
    tests17();
    tests18();
    tests19();
    tests110();

    std::printf ("\n== Mono input / stopped transport / other sample rates ==\n");
    {
        auto p = std::make_unique<GhostProcessor>();
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.inputBuses.add (juce::AudioChannelSet::disabled());   // the Key (1.2), off
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check (p->setBusesLayout (layout), "mono in / stereo out accepted");
        for (double sr : { 44100.0, 96000.0 })
        {
            auto q = makeProcessor (sr, 256);
            setOnly (*q, { MT_Ectoplasm, MT_Apparition, MT_Crypt, MT_Echo });
            const auto r = render (*q, 3.0, 256, {}, {}, false);
            check (r.finite && r.peak <= 1.0f && r.rms (0, r.l.size()) > 1.0e-4f,
                   juce::String (sr / 1000.0, 1) + " kHz with the transport stopped");
        }
    }

    std::printf ("\n== Static: loop wraps, restarts, host resets and sound changes ==\n");
    staticSuite (false);

    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
