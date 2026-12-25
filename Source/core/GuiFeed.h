#pragma once
// Lock-free telemetry from the audio thread to the GUI. The audio thread only
// stores relaxed atomics; the GUI polls at its frame rate. Nothing here is read
// back by the DSP, so the GUI can never change the sound.

#include "Params.h"
#include "../dsp/Module.h"
#include <array>
#include <atomic>

namespace ghost
{
struct GuiFeed
{
    static constexpr int kBands = 16;

    std::atomic<float> inLevel { 0 }, outLevel { 0 }, wetLevel { 0 }, gainReduction { 0 };
    std::atomic<float> silence { 1 }, evp { 0 }, spectral { 0 }, transientPulse { 0 };
    std::atomic<float> manifest { 0 }, ouijaX { 0.5f }, ouijaY { 0.5f }, centroid { 0.3f };
    std::atomic<uint32_t> hits { 0 };
    std::atomic<bool> ectoFrozen { false }, grabActive { false };
    std::atomic<int> latency { 0 };
    std::atomic<int> keyState { 0 };            // 1.2: 0 detect from the input, 1 from the Key, 2 Key chosen but none routed
    std::atomic<float> keyLevel { 0 };          // Key peak (linear), last block
    std::atomic<bool> revenantSpeaking { false };
    std::atomic<float> ritual { 0 };            // 1.3: Ritual's value
    std::atomic<int> ritualStep { 0 };          // 1.3: the step playing now
    std::atomic<float> ritual2 { 0 };           // 1.4: Ritual 2's value
    std::atomic<int> ritual2Step { 0 };
    std::array<std::atomic<bool>, 2> ritualPlays { { true, true } };   // 1.4: false while a step is skipped
    std::atomic<float> casketGr { 0 };          // 1.4: Casket gain reduction (dB, >= 0)
    std::atomic<int> casketKey { 0 };
    std::array<std::atomic<float>, kPaintBands> ectoBands {};
    std::array<std::atomic<float>, 4> midiSources {};            // 1.7: Note, Velocity, Mod Wheel, Pitch Bend
    std::atomic<int> listening { -1 };                           // 1.8: slot * 2 + mode (0 Solo, 1 Delta) being heard, or -1
    std::array<std::atomic<float>, 3> bandSources {};            // 1.6: Lows, Mids, Highs   // 1.5: Ectoplasm's input per paint band (0..1)           // 1.4: 0 Self, 1 Key, 2 Key chosen but none routed
    std::array<std::atomic<float>, kNumSlots> slotLevel {};
    std::array<std::atomic<float>, kNumWanderers> wander {};
    std::array<std::atomic<float>, NUM_PARAMS> effNorm {};
    std::array<std::atomic<float>, kBands> bands {};
    GrainEventSink grains;

    static void put (std::atomic<float>& a, float v) noexcept { a.store (v, std::memory_order_relaxed); }
    static float get (const std::atomic<float>& a) noexcept   { return a.load (std::memory_order_relaxed); }
};
} // namespace ghost
