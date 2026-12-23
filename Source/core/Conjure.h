#pragma once
// Conjure (1.3) — one click, a new sound.
//
// conjure() draws a fresh, musical sound and makes it level-safe:
//   1. The chain: kept as it is (Keep chain), or redrawn (New chain: one or two
//      Spirit modules and one to three Body modules, in a natural order: Revenant
//      first, reverb and width last). Locked slots keep their module, its settings
//      and the routes into it, in their place.
//   2. Settings: each unlocked module's controls are drawn around their defaults
//      from tamed ranges: no runaway feedback, no Freeze, short Revenant returns,
//      Quality / Oversampling left as they are. Mostly Full Feed. A new chain also
//      gets one or two gentle mod routes (a Wanderer, Ritual or EVP).
//   3. Level: the candidate is rendered through a scratch Engine (the same DSP)
//      with a fixed programme, its Output set so it plays within ~2 dB of the
//      input, and the result checked: finite, under 0 dBFS, and quiet again after
//      six seconds of silence. A candidate that fails is redrawn (up to 8 tries).
// Pure: it reads only the request and allocates its own engine, so it runs on
// any thread. The processor runs it on a worker and applies the result through
// the sound-change gate.

#include "Params.h"
#include <array>
#include <vector>

namespace ghost
{
struct ConjureRequest
{
    std::vector<float> current;                 // plain value of every parameter (NUM_PARAMS)
    std::array<bool, kNumSlots> locked {};      // slots Conjure must leave alone
    bool newChain = false;                      // redraw the modules too
    uint32_t seed = 1;
};

struct ConjureResult
{
    std::vector<float> plain;                   // the new sound (NUM_PARAMS plain values)
    float levelDb = 0.0f;                       // output RMS minus input RMS, after matching
    int attempts = 0;
    bool ok = false;                            // false: nothing passed; `plain` is the request unchanged
};

/** Draws, renders and level-matches a new sound. Takes about 0.1 to 1 s of CPU. */
ConjureResult conjure (const ConjureRequest& request);

/** Measures a sound: level (output minus input RMS, dB) over the programme, and
    whether it stays finite, under 0 dBFS and quiet after the silence. For Conjure
    and the tests. */
struct ConjureMeasure { float levelDb = 0.0f; float tailDb = -200.0f; float peak = 0.0f; bool finite = true; };
ConjureMeasure measureSound (const std::vector<float>& plain, bool withSilence);
} // namespace ghost
