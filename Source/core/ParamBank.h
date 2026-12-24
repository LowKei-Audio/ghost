#pragma once
// Effective parameter values for the audio thread.
//
// Once per 32-sample chunk the bank combines, in order:
//   1. the host value of each parameter (what the knob says),
//   2. the Spirit Board morph between the four corner snapshots,
//   3. Manifest (the macro pushes its targets toward their "possessed" values),
//   4. the mod-matrix offsets,
// and stores the resulting plain values for the modules to read.
// Chunks are aligned to the absolute timeline, so the result does not depend
// on the host's block size (this is what makes bounces match playback).

#include "Params.h"
#include <array>
#include <atomic>

namespace ghost
{
/** Four Spirit Board corner snapshots of the morphable parameters (normalised values).
    Written on the message thread, read on the audio thread. */
struct OuijaCorners
{
    std::array<std::array<std::atomic<float>, NUM_PARAMS>, 4> values {};
    std::array<std::atomic<bool>, 4> valid {};
};

class ParamBank
{
public:
    void attach (juce::AudioProcessorValueTreeState& state);
    /** 1.3: attach to plain values held elsewhere (Conjure's scratch engine, off the message thread). */
    void attach (std::atomic<float>* values);

    /** Evaluate all effective values. `sources` holds MS_Count mod-source values
        in 0..1 (the bank fills MS_Manifest / MS_OuijaX / MS_OuijaY itself). */
    void evaluate (float* sources, const OuijaCorners& corners, bool possessHeld, float chunkSeconds) noexcept;

    float get (int pid) const noexcept           { return plain[(size_t) pid]; }
    int   getInt (int pid) const noexcept        { return (int) std::lround (plain[(size_t) pid]); }
    bool  getBool (int pid) const noexcept       { return plain[(size_t) pid] >= 0.5f; }
    float getNorm (int pid) const noexcept       { return norm[(size_t) pid]; }

    /** Host (unmodulated) value; while a Scene is being taken (1.6), the Scene's value. */
    float base (int pid) const noexcept
    {
        return overlayOn && overlayMask[(size_t) pid] ? overlay[(size_t) pid] : raw[(size_t) pid]->load (std::memory_order_relaxed);
    }
    /** The host value itself, whatever a Scene is doing. */
    float hostValue (int pid) const noexcept     { return raw[(size_t) pid]->load (std::memory_order_relaxed); }

    // ---- 1.6: Scene overlay (audio thread only) -----------------------------------------
    // A Scene switch must land on the beat, so the audio thread takes the new values itself:
    // they override the host values here until the message thread has written them to the
    // host parameters (then the overlay is released, and nothing changes).
    void setOverlay (int pid, float plainValue) noexcept { overlay[(size_t) pid] = plainValue; overlayMask[(size_t) pid] = true; }
    void enableOverlay (bool on) noexcept         { overlayOn = on; if (! on) overlayMask.fill (false); }
    bool overlayActive() const noexcept           { return overlayOn; }
    const juce::NormalisableRange<float>& rangeOf (int pid) const noexcept { return ranges[(size_t) pid]; }
    float baseNorm (int pid) const noexcept      { return ranges[(size_t) pid].convertTo0to1 (base (pid)); }

    float manifestAmount() const noexcept        { return manifestSmoothed; }
    float ouijaX() const noexcept                { return ouijaEffX; }
    float ouijaY() const noexcept                { return ouijaEffY; }

    /** Forces every value to its host value (used on prepare / reset). */
    void snapToBase() noexcept;

private:
    std::array<std::atomic<float>*, NUM_PARAMS> raw {};
    std::array<juce::NormalisableRange<float>, NUM_PARAMS> ranges;
    std::array<float, NUM_PARAMS> plain {}, norm {}, offsets {};
    std::array<float, NUM_PARAMS> manifestTarget {}; // normalised target, < 0 = none
    std::array<bool, NUM_PARAMS> manifestRelative {};
    std::array<float, NUM_PARAMS> manifestRelAmount {};
    float manifestSmoothed = 0, ouijaEffX = 0.5f, ouijaEffY = 0.5f;
    std::array<float, NUM_PARAMS> overlay {};
    std::array<bool, NUM_PARAMS> overlayMask {};
    bool overlayOn = false;

    void setupManifestTargets();
};
} // namespace ghost
