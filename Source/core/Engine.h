#pragma once
// Ghost's audio engine: slot chain, routing, modulation, Room, global mix,
// Afterlife, special FX, output stage and GUI telemetry.

#include "ParamBank.h"
#include "ModSystem.h"
#include "Ritual.h"
#include "GuiFeed.h"
#include "../dsp/Module.h"
#include "../dsp/SpecialFx.h"
#include "../dsp/modules/Ectoplasm.h"
#include "../state/SoundChangeGate.h"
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
    void attach (std::atomic<float>* values) { bank.attach (values); }
    void prepare (double sampleRate, int maxBlock);
    void reset();

    /** Sound changes: wrap every bulk parameter change (preset, host program, A/B,
        state load, user preset) in a lowkei::SoundChangeGate::Scope on this gate. The
        engine keeps the old sound, fades to the latency-aligned dry (10 ms), feeds the
        slots silence for 10 ms, takes every new setting at once and fades back in
        (30 ms). Over silence the change is taken at once. */
    lowkei::SoundChangeGate soundGate;

    /** A host reset (stop, seek, VST3 setProcessing, CLAP reset), from any thread.
        Carried out on the audio thread: at once over silence, otherwise faded to dry
        first, so clearing the tails is never heard as a click. */
    void requestReset() noexcept { resetRequested.store (true, std::memory_order_release); }

    /** 0 = normal, 1 = fully faded to dry for a sound change (for the tests). */
    float soundTransition() const noexcept { return transition; }

    /** Processes a stereo buffer in place. `keyL` / `keyR` are the Key (sidechain)
        input for the same samples, or nullptr when the host routes none (1.2). */
    void process (float* L, float* R, int n, const TransportInfo& transport,
                  const float* keyL = nullptr, const float* keyR = nullptr) noexcept;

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
    void processChunk (float* L, float* R, int n, int64_t pos, double beat, bool discontinuity, bool jumped) noexcept;
    void beginBlockSoundChange() noexcept;
    void flushTails() noexcept;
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
    ModSystem keySystem;            // 1.2: the same detectors on the Key input (Detect From: Key)
    Ritual ritual { 0 };            // 1.3: the 16-step source
    Ritual ritual2 { 1 };           // 1.4: its second lane
    bool keyRouted = false;         // the host routed a Key this block
    float keyPeakBlock = 0;
    float chunkKeyPeak[32] {};      // per-sample max |Key| for the chunk being processed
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
    float fifoKeyL[kChunk] {}, fifoKeyR[kChunk] {}, chunkKeyL[kChunk] {}, chunkKeyR[kChunk] {};   // the Key, on the same grid
    int fifoFill = 0;
    bool pendingDiscontinuity = true, pendingJump = false;
    bool first = true;
    float lastBlockPeak = 0;   // in or out, last block: is anything sounding?
    std::array<bool, MT_Count> slottedLastChunk {};   // which modules ran last chunk

    // Sound change state (audio thread). transition: 0 = normal, 1 = fully dry.
    std::atomic<bool> resetRequested { false };
    uint32_t seenSoundChange = 0, chunkSeed = 1;
    bool holdingSound = false, flushOnSwap = false;
    float transition = 0, transitionTarget = 0, transitionOut = 0, transitionIn = 0;
    int swapHold = 0, swapHoldSamples = 480;
    // Latency changes (Ectoplasm slotted or not) move the aligned dry tap: crossfaded.
    int dryTapLat = -1, dryTapOld = 0, dryTapLeft = 0;
    static constexpr int kDryTapFade = 256;

    // 1.5: Band Feed. A 3-band Linkwitz-Riley split (LR4) per slot and channel; the low
    // band also passes the high crossover's all-pass, so the three add back to an
    // all-pass (flat in level).
    struct BandSplit
    {
        dsp::Svf a1[2], lo1[2], hi1[2], a2[2], lo2[2], hi2[2], ap2[2];
        void set (float lowHz, float highHz, double sampleRate) noexcept
        {
            constexpr float q = 0.70710678f;
            for (int c = 0; c < 2; ++c)
            {
                for (auto* s : { &a1[c], &lo1[c], &hi1[c] }) s->set (lowHz, q, sampleRate);
                for (auto* s : { &a2[c], &lo2[c], &hi2[c], &ap2[c] }) s->set (highHz, q, sampleRate);
            }
        }
        void reset() noexcept { for (auto* arr : { a1, lo1, hi1, a2, lo2, hi2, ap2 }) for (int c = 0; c < 2; ++c) arr[c].reset(); }
        /** Splits x (channel c) into low, mid and high. */
        void split (float x, int c, float& low, float& mid, float& high) noexcept
        {
            const auto s1 = a1[c].tick (x);
            const float l = lo1[c].lp (s1.lp), h = hi1[c].hp (s1.hp);
            const auto ap = ap2[c].tick (l);
            low = ap.lp - ap2[c].k * ap.bp + ap.hp;            // all-pass at f2
            const auto s2 = a2[c].tick (h);
            mid = lo2[c].lp (s2.lp);
            high = hi2[c].hp (s2.hp);
        }
        float f1 = -1.0f, f2 = -1.0f;
    };
    std::array<BandSplit, kNumSlots> bandSplit;
    // 1.5: what each slot's split paths last carried; a new module or Feed starts them clean
    // (their delay held whatever the slot last split, perhaps long ago, at another latency).
    std::array<int, kNumSlots> splitType {}, splitFeed {};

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
