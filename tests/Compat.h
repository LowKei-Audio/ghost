#pragma once
// Release-to-release compatibility fingerprints (Ghost 1.2: against 1.1.3).
//
// `GhostTests compatwrite <file>` (run with the OLD build) renders every factory preset
// and a few saved sessions through a fixed programme and writes fingerprints plus the
// sessions' state blobs. `GhostTests compat <file>` (the NEW build) renders the same
// things and compares. Ghost has feedback and pitch detection, where one different float
// rounding can grow, so the check is made on one machine (bit-identical expected) and is
// not part of the CI suite; tests/data/compat_1_1_3.txt holds the 1.1.3 references.

#include "PluginProcessor.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace compat
{
using namespace ghost;
constexpr double kSr = 48000.0;
constexpr int kBlock = 512, kSeconds = 6, kPoints = 192, kSlices = 24;

struct Head final : juce::AudioPlayHead
{
    int64_t pos = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (true);
        info.setBpm (120.0);
        info.setTimeInSamples (pos);
        info.setPpqPosition ((double) pos / kSr * 2.0);
        return info;
    }
};

/** Hits, a gliding voice, and one second of silence every three (so the
    silence-driven effects, Afterlife and Haunt Silence, all get to speak). */
inline float programme (int64_t i, int c)
{
    const double t = (double) i / kSr;
    if (std::fmod (t, 3.0) > 2.0) return 0.0f;
    const double beat = std::fmod (t, 0.5);
    uint32_t h = (uint32_t) i * 2654435761u + (uint32_t) c * 40503u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    const double nz = ((double) (h & 0xffff) / 32768.0 - 1.0);
    const double hit = beat < 0.08 ? std::exp (-beat * 60.0) * nz * 0.5 : 0.0;
    const double f0 = 196.0 * std::pow (2.0, std::floor (std::fmod (t * 2.0, 5.0)) / 12.0);
    double voice = 0;
    for (int k = 1; k <= 5; ++k) voice += std::sin (2.0 * 3.141592653589793 * f0 * k * t) / k;
    return (float) (hit + voice * 0.12);
}

inline std::unique_ptr<GhostProcessor> fresh()
{
    auto p = std::make_unique<GhostProcessor>();
    p->setPlayConfigDetails (2, 2, kSr, kBlock);
    p->prepareToPlay (kSr, kBlock);
    return p;
}

/** Fingerprint: kPoints samples per channel from the last 4 s, then kSlices RMS per channel. */
inline std::vector<double> render (GhostProcessor& p)
{
    Head head;
    p.setPlayHead (&head);
    const int total = kSeconds * (int) kSr;
    std::vector<float> out[2] { std::vector<float> ((size_t) total), std::vector<float> ((size_t) total) };
    juce::AudioBuffer<float> buf (2, kBlock);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += kBlock)
    {
        const int n = std::min (kBlock, total - pos);
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < n; ++s) buf.setSample (c, s, programme (pos + s, c));
        head.pos = pos;
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) std::copy (buf.getReadPointer (c), buf.getReadPointer (c) + n, out[c].begin() + pos);
    }
    p.setPlayHead (nullptr);
    std::vector<double> f;
    const int from = 2 * (int) kSr, span = total - from;
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < kPoints; ++k) f.push_back (out[c][(size_t) (from + k * (span / kPoints))]);
    for (int c = 0; c < 2; ++c)
        for (int s = 0; s < kSlices; ++s)
        {
            double e = 0;
            const int a = s * (total / kSlices), b = a + total / kSlices;
            for (int i = a; i < b; ++i) e += (double) out[c][(size_t) i] * out[c][(size_t) i];
            f.push_back (std::sqrt (e / (b - a)));
        }
    return f;
}

inline void write (std::FILE* f, const char* kind, const juce::String& name, const std::vector<double>& v)
{
    std::fprintf (f, "%s %s\n", kind, name.replace (" ", "_").toRawUTF8());
    for (double x : v) std::fprintf (f, "%.17g ", x);
    std::fprintf (f, "\n");
}

/** The saved sessions: built with the old build's API, loaded by both. */
inline void makeSession (GhostProcessor& p, int which)
{
    switch (which)
    {
        case 0:   // a preset, tweaked, with a mod route, Manifest and Afterlife
            p.setCurrentProgram (5);
            p.setParamValue (GL_MANIFEST, 0.6f);
            p.setParamValue (GL_AFTERLIFE, 1.0f);
            p.addModRoute (MS_W1, CR_SIZE);
            break;
        case 1:   // parallel routing with Breath, Pulse and Tether
            p.setParamValue (GL_ROUTING, 1.0f);
            for (int s = 0; s < kNumSlots; ++s) p.setParamValue (slotTypePid (s), 0.0f);
            p.setParamValue (slotTypePid (0), (float) MT_Breath);
            p.setParamValue (slotTypePid (1), (float) MT_Pulse);
            p.setParamValue (slotTypePid (2), (float) MT_Crypt);
            p.setParamValue (slotTypePid (3), (float) MT_Tether);
            p.setParamValue (BR_DEPTH, 0.8f);
            p.setParamValue (TE_WIDTH, 1.6f);
            break;
        default:  // Ectoplasm with Haunt Silence, Manifest high (Classic targets)
            p.setCurrentProgram (12);
            p.setParamValue (GL_MANIFEST, 0.9f);
            break;
    }
}
constexpr int kSessions = 3;
} // namespace compat
