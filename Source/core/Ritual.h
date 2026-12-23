#pragma once
// Ritual (1.3) — a 16-step sequencer as a Haunt mod source.
//
// The step is read from the beat position, so it is locked to the timeline: a
// bounce matches playback, from any start point and at any block size (it is
// evaluated once per 32-sample chunk, like every mod source).
//   Rate   step length, 1/32 to 1 Bar;
//   Steps  pattern length (1 to 16), counted from the start of the timeline;
//   Swing  delays every second step by up to half a step (0 to 100%);
//   Glide  slides between steps: 3 ms (hard steps that still never click) up to
//          the whole step.

#include "ParamBank.h"
#include <cmath>

namespace ghost
{
class Ritual
{
public:
    void prepare (double sampleRate) noexcept { sr = sampleRate; reset(); }
    void reset() noexcept { primed = false; value = 0.0f; lastStep = -1; }

    /** The source value (0..1) for the chunk starting at `beat`. */
    float next (const ParamBank& p, double beat, double bpm, int chunkSamples, bool discontinuity) noexcept
    {
        static const double kStepBeats[] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0, 2.0, 4.0 };
        const double stepBeats = kStepBeats[std::clamp (p.getInt (RT_RATE), 0, 7)];
        const int steps = std::clamp (p.getInt (RT_STEPS), 1, kRitualSteps);
        const double swing = std::clamp ((double) p.get (RT_SWING), 0.0, 1.0);

        const double pos = std::max (0.0, beat) / stepBeats;
        const double pair = std::floor (pos * 0.5);
        const double inPair = pos - pair * 2.0;                 // 0..2
        const int second = inPair >= 1.0 + swing * 0.5 ? 1 : 0;  // the swung step starts late
        const int64_t absStep = (int64_t) pair * 2 + second;
        step = (int) (absStep % steps);
        const float target = std::clamp (p.get (ritualStepPid (step)), 0.0f, 1.0f);

        // Glide: 3 ms minimum (a hard step on a filter or a mix is a click), up to a whole step.
        const double stepSeconds = stepBeats * 60.0 / std::max (1.0, bpm);
        const double tau = 0.003 + (double) std::clamp (p.get (RT_GLIDE), 0.0f, 1.0f) * stepSeconds;
        const float a = (float) (1.0 - std::exp (-(double) chunkSamples / (sr * tau)));
        if (! primed || discontinuity) { value = target; primed = true; }
        else value += (target - value) * a;
        lastStep = step;
        return value;
    }

    /** The step playing now (for the GUI). */
    int currentStep() const noexcept { return step; }

private:
    double sr = 44100.0;
    float value = 0.0f;
    int step = 0, lastStep = -1;
    bool primed = false;
};
} // namespace ghost
