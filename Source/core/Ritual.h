#pragma once
// Ritual — a 16-step sequencer lane as a Haunt mod source. 1.3 had one lane
// (Ritual); 1.4 adds a second (Ritual 2) with its own rate, length, glide and
// swing, so the two can run against each other (12 steps over 16: a polyrhythm).
//
// The step is read from the beat position, so it is locked to the timeline: a
// bounce matches playback, from any start point and at any block size (it is
// evaluated once per 32-sample chunk, like every mod source).
//   Rate   step length, 1/32 to 1 Bar;
//   Steps  pattern length (1 to 16), counted from the start of the timeline;
//   Swing  delays every second step by up to half a step (0 to 100%);
//   Glide  slides between steps: 3 ms (hard steps that still never click) up to
//          the whole step.
//   Chance (1.4) each step plays with its chance; a skipped step holds the value
//          of the last step that played. Whether a step plays is a hash of the
//          Seed, the lane and the absolute step number on the timeline, so the
//          skips are the same on every pass of a bounce, from any start point.
//   Ratchet (1.5) 2 to 4 pulses within a step: the step's value for the first half
//          of each pulse, 0 for the second (Glide still smooths each edge). A held
//          value repeated would change nothing, so a ratchet is a pulse.
//   Slide (1.9) a step marked to slide (shift-click) holds its value, then over the
//          last part of the step (Slide Time, 5 to 100% of it) moves in a straight line
//          to the next step's value, arriving as the next step starts. Read from the
//          beat like the rest, so a slide is the same on every pass. A slide into a step
//          its Chance skips, or on a ratchet, does nothing.

#include "ParamBank.h"
#include "../dsp/Rng.h"
#include <cmath>

namespace ghost
{
class Ritual
{
public:
    explicit Ritual (int laneIndex = 0) noexcept : lane (laneIndex) {}

    void prepare (double sampleRate) noexcept { sr = sampleRate; reset(); }
    void reset() noexcept { primed = false; value = 0.0f; cachedAbs = -1; }

    /** Whether absolute step `absStep` plays (pure: the same answer on every pass). */
    static bool plays (const ParamBank& p, int lane, int steps, int64_t absStep, uint32_t seed) noexcept
    {
        const float chance = std::clamp (p.get (ritualLaneChancePid (lane, (int) (absStep % steps))), 0.0f, 1.0f);
        if (chance >= 0.999f) return true;
        if (chance <= 0.001f) return false;
        return rng::unit (rng::hash64 (seed ^ (0x5172A1u + (uint32_t) lane * 0x9E37u), absStep)) < chance;
    }

    /** The source value (0..1) for the chunk starting at `beat`. */
    float next (const ParamBank& p, double beat, double bpm, int chunkSamples, bool discontinuity, uint32_t seed) noexcept
    {
        static const double kStepBeats[] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0, 2.0, 4.0 };
        const double stepBeats = kStepBeats[std::clamp (p.getInt (ritualLaneRatePid (lane)), 0, 7)];
        const int steps = std::clamp (p.getInt (ritualLaneStepsPid (lane)), 1, kRitualSteps);
        const double swing = std::clamp ((double) p.get (ritualLaneSwingPid (lane)), 0.0, 1.0);

        const double pos = std::max (0.0, beat) / stepBeats;
        const double pair = std::floor (pos * 0.5);
        const double inPair = pos - pair * 2.0;                 // 0..2
        const int second = inPair >= 1.0 + swing * 0.5 ? 1 : 0;  // the swung step starts late
        const int64_t absStep = (int64_t) pair * 2 + second;
        step = (int) (absStep % steps);
        // Where in its step the chunk is (0..1), for the ratchets.
        const double firstLen = 1.0 + swing * 0.5;
        const double inStep = second == 0 ? inPair / firstLen : (inPair - firstLen) / std::max (1.0e-9, 2.0 - firstLen);

        // Chance: walk back to the last step that played (a few steps at most, unless the
        // chances are very low; capped, and the walk is only redone when the step moves).
        if (absStep != cachedAbs || steps != cachedSteps || seed != cachedSeed)
        {
            int64_t a = absStep;
            for (int k = 0; k < kLookBack && a > 0 && ! plays (p, lane, steps, a, seed); ++k) --a;
            sourceStep = (int) (a % steps);
            playing = a == absStep;
            cachedAbs = absStep; cachedSteps = steps; cachedSeed = seed;
        }
        float target = std::clamp (p.get (ritualLaneStepPid (lane, sourceStep)), 0.0f, 1.0f);
        if (playing)
        {
            const int ratchets = std::clamp (p.getInt (ritualLaneRatchetPid (lane, step)), 1, 4);
            if (ratchets > 1)
            {
                const double sub = std::clamp (inStep, 0.0, 0.999999) * ratchets;
                if (sub - std::floor (sub) >= 0.5) target = 0.0f;
            }
            const int slides = p.getInt (ritualLaneSlidesPid (lane));
            if (slides != 0 && ratchets <= 1 && ((slides >> step) & 1) != 0 && plays (p, lane, steps, absStep + 1, seed))
            {
                const double len = std::clamp ((double) p.get (ritualLaneSlideTimePid (lane)), 0.05, 1.0);
                const double into = (std::clamp (inStep, 0.0, 1.0) - (1.0 - len)) / len;
                if (into > 0.0)
                {
                    const float to = std::clamp (p.get (ritualLaneStepPid (lane, (int) ((absStep + 1) % steps))), 0.0f, 1.0f);
                    target += (to - target) * (float) std::min (1.0, into);
                }
            }
        }

        // Glide: 3 ms minimum (a hard step on a filter or a mix is a click), up to a whole step.
        const double stepSeconds = stepBeats * 60.0 / std::max (1.0, bpm);
        const double tau = 0.003 + (double) std::clamp (p.get (ritualLaneGlidePid (lane)), 0.0f, 1.0f) * stepSeconds;
        const float a = (float) (1.0 - std::exp (-(double) chunkSamples / (sr * tau)));
        if (! primed || discontinuity) { value = target; primed = true; }
        else value += (target - value) * a;
        return value;
    }

    /** The step playing now (for the GUI). */
    int currentStep() const noexcept { return step; }
    /** False while the current step was skipped by its Chance (for the GUI). */
    bool currentPlays() const noexcept { return playing; }

private:
    static constexpr int kLookBack = 64;
    int lane = 0;
    double sr = 44100.0;
    float value = 0.0f;
    int step = 0, sourceStep = 0, cachedSteps = 0;
    int64_t cachedAbs = -1;
    uint32_t cachedSeed = 0;
    bool primed = false, playing = true;
};
} // namespace ghost
