#pragma once
// MIDI learn: right-click a knob, switch or pad -> "MIDI Learn", move a hardware
// control, and that CC now drives the parameter. Same behaviour as the other
// LowKei Audio plugins.
//
// Threading: the audio thread only reads/writes atomics (handleCc). The message
// thread applies pending values to the parameters (so hosts see a normal
// parameter change and can record it as automation) via applyPending(), called
// from the processor's timer. One CC drives one parameter; learning a CC that
// is already mapped moves it, and a parameter keeps at most one CC.
//
// The map is part of the session (saved with the project), never of a preset.

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

namespace ghost
{
class MidiLearn
{
public:
    static constexpr int kNumCc = 128;

    explicit MidiLearn (juce::AudioProcessor& processor);

    // ---- Message thread ----
    void startLearning (int paramIndex) noexcept { learning.store (paramIndex); }
    void cancelLearning() noexcept               { learning.store (-1); }
    int  learningParam() const noexcept          { return learning.load(); }
    void clearParam (int paramIndex) noexcept;
    void clearAll() noexcept;
    /** The CC mapped to a parameter, or -1. */
    int  ccForParam (int paramIndex) const noexcept;
    /** Number of mapped CCs (for the settings menu). */
    int  numMappings() const noexcept;

    /** Applies CC values received since the last call; returns true when something changed. */
    bool applyPending();

    void writeState (juce::ValueTree& root) const;
    void readState (const juce::ValueTree& root);

    // ---- Audio thread ----
    void handleCc (int cc, int value) noexcept;

private:
    juce::AudioProcessor& proc;
    std::array<std::atomic<int>, kNumCc> ccToParam;
    std::atomic<int> learning { -1 };
    std::atomic<bool> mapChanged { false };
    std::vector<std::atomic<float>> pending; // per parameter: latest normalised value, < 0 = none
};
} // namespace ghost
