#pragma once
// Base class for the 29 slot modules.

#include "../core/ParamBank.h"
#include "DspUtils.h"
#include "Rng.h"

namespace ghost
{
/** Grain spawn info sent to the GUI's Grain Cloud. */
struct GrainEvent
{
    float pitchSemis = 0;   // pitch relative to the input
    float size01 = 0;       // grain length, 0..1 of the 500 ms maximum
    float pan = 0;          // -1..1
    bool reverse = false;
};

/** Single-producer / single-consumer queue of grain events (audio -> GUI). */
class GrainEventSink
{
public:
    void push (const GrainEvent& e) noexcept
    {
        const int w = writeIdx.load (std::memory_order_relaxed);
        const int next = (w + 1) & (kSize - 1);
        if (next == readIdx.load (std::memory_order_acquire))
            return; // GUI is not draining (closed): drop
        events[(size_t) w] = e;
        writeIdx.store (next, std::memory_order_release);
    }
    bool pop (GrainEvent& e) noexcept
    {
        const int r = readIdx.load (std::memory_order_relaxed);
        if (r == writeIdx.load (std::memory_order_acquire))
            return false;
        e = events[(size_t) r];
        readIdx.store ((r + 1) & (kSize - 1), std::memory_order_release);
        return true;
    }

private:
    static constexpr int kSize = 256;
    std::array<GrainEvent, kSize> events {};
    std::atomic<int> writeIdx { 0 }, readIdx { 0 };
};

/** Everything a module needs to know about the current 32-sample chunk. */
struct ProcessContext
{
    const ParamBank* p = nullptr;
    double sampleRate = 44100.0;
    double bpm = 120.0;
    double beatPos = 0.0;        // quarter notes at chunk start
    int64_t samplePos = 0;       // absolute timeline sample at chunk start
    bool discontinuity = false;  // the timeline started afresh (from silence): restart exactly
    bool jumped = false;         // the playhead jumped under sound (loop / seek): ease across it
    uint32_t seed = 1;
    float silence = 0;           // 0 = input present, 1 = room is empty
    const float* transient = nullptr; // per-sample transient amount 0..1 for this chunk (always from the input)
    const float* keyPeak = nullptr;   // 1.2: per-sample max |Key| for this chunk, or nullptr when no Key is routed
    const float* keyL = nullptr;      // 1.9: the Key input itself (for Medium's voice), or nullptr when no Key is routed
    const float* keyR = nullptr;
    GrainEventSink* grains = nullptr;
};

class Module
{
public:
    virtual ~Module() = default;
    virtual void prepare (double sampleRate, int maxChunk) = 0;
    virtual void reset() = 0;

    /** Processes one chunk in place (wet/dry mixing is done by the module). */
    virtual void process (float* L, float* R, int n, const ProcessContext& ctx) noexcept = 0;

    /** Called instead of process() when the slot is bypassed. Modules that add
        latency override this to keep the signal delayed by the same amount. */
    virtual void processBypassed (float*, float*, int, const ProcessContext&) noexcept {}

    virtual int latencySamples() const noexcept { return 0; }

    /** 1.3: a sound change (preset, A/B, Conjure, state load) has just been taken, while the
        slots hear silence and the output is faded to dry. Modules with adaptive state that
        the old settings left far from right for the new ones can re-settle here. */
    virtual void soundChanged() noexcept {}

protected:
    /** Mixes dry and wet with a click-free ramp. */
    static void mixInto (float* L, float* R, const float* wl, const float* wr, int n, dsp::Ramp& mix) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = mix.next();
            L[i] += (wl[i] - L[i]) * m;
            R[i] += (wr[i] - R[i]) * m;
        }
    }
};

/** Converts a GHOST_NOTES sync choice to quarter-note beats (0 = free). */
inline double noteBeats (int choice) noexcept
{
    static const double beats[] = { 0.0, 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75,
                                    2.0 / 3.0, 1.0, 1.5, 2.0, 4.0 };
    return beats[std::clamp (choice, 0, 12)];
}

/** Converts a GHOST_LFOSYNC choice to LFO cycles per quarter note (0 = free). */
inline double lfoCyclesPerBeat (int choice) noexcept
{
    static const double c[] = { 0.0, 1.0 / 16.0, 1.0 / 8.0, 1.0 / 4.0, 0.5, 1.0, 2.0, 4.0 };
    return c[std::clamp (choice, 0, 7)];
}
} // namespace ghost
