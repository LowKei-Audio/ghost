#pragma once
// The Room: Ghost's main view.
//
//   * The wisp is the processed sound. Drag it left/right to pan, up/down to push
//     it into the distance; fling it and it drifts and bounces off the walls.
//     Its motion is written to the Room parameters, so the host can record it.
//   * The wisp is faint while you play and fully visible in the silence.
//   * Mist density follows the output level; its colour follows brightness.
//   * Apparition's grains appear as particles (height = pitch, drift = direction).
//   * Detected hits crack the room and jolt it.
//   * Click and hold the mist to freeze the moment (Grave Grab).
//   * Manifest glitches the room; at full power a face forms in the mist.
//
// Software-rendered, capped by the editor's frame timer, cheap when idle.

#include "Widgets.h"
#include <deque>

namespace ghost
{
class RoomView final : public juce::Component
{
public:
    explicit RoomView (GhostProcessor& p);
    void tick (float dt, bool reducedMotion);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    struct Puff { float x, y, speed, phase, scale; int band, image; };
    struct Particle { float x, y, vx, vy, size, life, maxLife; bool reverse; };
    struct Crack { juce::Path path; float life; };

    void renderScene (juce::Graphics&);
    void buildBackground();
    juce::Point<float> wispPos (float x, float depth) const;
    float wispRadius (float depth) const;
    void writeRoom (float x, float depth);
    void setGrab (bool on);

    GhostProcessor& proc;
    juce::Image background, frame;
    std::vector<Puff> puffs;
    std::vector<Particle> particles;
    std::vector<Crack> cracks;
    std::deque<juce::Point<float>> trail;

    float time = 0, wet = 0, glow = 0, manifest = 0, centroid = 0.3f, shake = 0, grabGlow = 0;
    std::array<float, GuiFeed::kBands> bands {};
    uint32_t lastHits = 0;
    uint32_t frameCounter = 0;
    bool reduced = false;

    // Interaction.
    bool draggingWisp = false, flinging = false, holdingMist = false, hoverWisp = false;
    juce::Point<float> velocity;            // parameter units per second
    juce::Point<float> lastDragPos;
    double lastDragTime = 0;
    float flingX = 0, flingDepth = 0;
};
} // namespace ghost
