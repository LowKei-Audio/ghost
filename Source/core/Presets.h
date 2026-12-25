#pragma once
// Factory presets and user preset files.

#include "Params.h"
#include <utility>
#include <vector>

namespace ghost
{
struct FactoryPreset
{
    juce::String name;
    juce::String category;
    std::vector<std::pair<int, float>> values; // (Pid, plain value); everything else is default
};

const std::vector<FactoryPreset>& factoryPresets();
juce::StringArray presetCategories();

/** 1.8: the tags a preset gets from what it does (Dark, Bright, Wide, Rhythmic, Ambient, Vocal,
    Lo-Fi, Metallic, Tuned, Subtle, Extreme). Every factory preset has at least one. */
juce::StringArray presetTags (const FactoryPreset& preset);
/** 1.8: tags for a preset's full plain values (also used for user presets). */
juce::StringArray presetTagsFor (const std::vector<float>& plain);
juce::StringArray allPresetTags();

/** Resets every parameter to its default, then applies the preset's values.
    Call on the message thread. Momentary FX are always released. */
void applyPreset (juce::AudioProcessorValueTreeState& state, const FactoryPreset& preset);

/** Sets one parameter (plain value) and notifies the host. */
void setParam (juce::AudioProcessorValueTreeState& state, int pid, float plainValue);

/** Folder for user presets: <user app data>/LowKei Audio/Ghost/Presets. */
juce::File userPresetFolder();
} // namespace ghost
