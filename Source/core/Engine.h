#pragma once
// Ghost's audio engine: slot chain, routing, modulation, Room, global mix,
// Afterlife, special FX, output stage and GUI telemetry.

#include "ParamBank.h"
#include "ModSystem.h"
#include "GuiFeed.h"
#include "../dsp/Module.h"
#include "../dsp/SpecialFx.h"
#include "../dsp/modules/Ectoplasm.h"
#include <juce_dsp/juce_dsp.h>

namespace ghost
{
struct TransportInfo
{
    bool playing = false;
    bool hasPpq = false;  double ppq = 0;
    bool hasBpm = false;  double bpm = 120;
    bool hasSamplePos = false; int64_t samplePos = 0;
};

class Engine
{
public:
    static constexpr int kChunk = 32;

    Engine();
    void attach (juce::AudioProcessorValueTreeState& state) { bank.attach (state); }
    void prepare (double sampleRate, int maxBlock);
    void reset();

    /** Processes a stereo buffer in place. */
    void process (float* L, float* R, int n, const TransportInfo& transport) noexcept;

    /** Latency the host should compensate: the 32-sample chunk FIFO plus
        Ectoplasm's frame when it is slotted. */
    int latency() const noexcept { return kChunk + chainLatency; }

    /** The latency the current parameter values imply (valid before process()). */
    int latencyForCurrentParams() const noexcept { return kChunk + computeLatency(); }

    ParamBank bank;
    OuijaCorners corners;
    GuiFeed feed;

    /** Performance pads held from MIDI notes (36-40: Banish, Possess, Grave Grab,
        Spirit Box, Rewind). Set by the processor on the audio thread; read by
        the engine (OR-ed with the pad parameters) and by the GUI to light pads. */
    enum MidiPad { PadBanish, PadPossess, PadGrab, PadSpirit, PadRewind, kNumMidiPads };
    std::array<std::atomic<bool>, kNumMidiPads> midiPads {};

#if GHOST_TEST_BUILD
    Module* moduleForTest (int type) { return modules[(size_t) type].get(); }
    int64_t timelineForTest() const { return timeline; }
#endif

private:
    void processChunk (float* L, float* R, int n, int64_t pos, double beat, bool discontinuity) noexcept;
    void runSlot (int slot, int type, float* l, float* r, int n, const ProcessContext& ctx, const float* transient) noexcept;
    int computeLatency() const noexcept;
    void analyseOutput (const float* L, const float* R, int n) noexcept;

    double sr = 44100.0;
    double bpm = 120.0, anchoredBpm = -1.0;
    double beatOffset = 0.0; // beats = beatOffset + samples / sr * bpm / 60, re-anchored on seek or tempo change
    std::array<std::unique_ptr<Module>, MT_Count> modules;
    std::array<int, MT_Count> feedPid {};
    Ectoplasm grabEcto { true };
    ModSystem modSystem;
    SpecialFx specialFx;

    int chainLatency = 0;
    // Timeline. `timeline` is Ghost's own continuous sample clock: it advances by
    // exactly the block length every block and only adopts the host's position
    // on a real event (playback start, a loop or seek). Hosts whose reported
    // position jitters, freezes, updates every other block or runs at another
    // rate (seen in DJ-style hosts such as Serato Studio) can therefore never
    // trigger a reset on every block.
    int64_t timeline = 0, lastHostPos = 0, lastBlock = 0;
    bool hostWasPlaying = false;

    // Whole 32-sample chunks on a fixed timeline grid, whatever the host's block
    // size. This FIFO is what makes renders identical across block sizes.
    float fifoInL[kChunk] {}, fifoInR[kChunk] {}, fifoOutL[kChunk] {}, fifoOutR[kChunk] {};
    int fifoFill = 0;
    bool pendingDiscontinuity = true;
    bool first = true;

    // Compensation delays (latency of Ectoplasm).
    dsp::DelayLine dryDelay[2], parInDelay[2], parAccDelay[2];
    std::array<std::array<dsp::DelayLine, 2>, kNumSlots> splitDelay;

    // Room (the wisp): pan + distance on the processed bus.
    dsp::Svf roomLp[2];
    dsp::Ramp roomGainL, roomGainR, roomWidth, wetAmount, outGain;

    // Output stage.
    dsp::Biquad tiltLow[2], tiltHigh[2];
    float lastTilt = 1000.0f, limEnv = 0, grMin = 1.0f;

    std::array<float, kNumSlots> slotEnv {};
    std::array<float, MS_Count> sources {};

    // Output analysis for the GUI.
    std::unique_ptr<juce::dsp::FFT> anFft;
    std::array<float, 512> anRing {};
    std::array<float, 1024> anWork {};
    int anPos = 0, anCount = 0;
    float peakIn = 0, peakOut = 0, peakWet = 0;
};
} // namespace ghost
