#include "MidiLearn.h"

namespace ghost
{
namespace
{
    // Session-state tags (inside the plugin state, never in presets).
    const juce::Identifier kMidiMap ("MIDIMAP"), kMap ("MAP"), kCc ("cc"), kParam ("param");
}

MidiLearn::MidiLearn (juce::AudioProcessor& processor)
    : proc (processor), pending ((size_t) processor.getParameters().size())
{
    for (auto& c : ccToParam) c.store (-1);
    for (auto& p : pending) p.store (-1.0f);
}

void MidiLearn::clearParam (int paramIndex) noexcept
{
    for (auto& c : ccToParam)
        if (c.load() == paramIndex) c.store (-1);
}

void MidiLearn::clearAll() noexcept
{
    for (auto& c : ccToParam) c.store (-1);
}

int MidiLearn::ccForParam (int paramIndex) const noexcept
{
    for (int cc = 0; cc < kNumCc; ++cc)
        if (ccToParam[(size_t) cc].load() == paramIndex) return cc;
    return -1;
}

int MidiLearn::numMappings() const noexcept
{
    int n = 0;
    for (auto& c : ccToParam) n += c.load() >= 0 ? 1 : 0;
    return n;
}

void MidiLearn::handleCc (int cc, int value) noexcept
{
    if (cc < 0 || cc >= kNumCc) return;

    if (const int target = learning.load(); target >= 0)
    {
        for (auto& c : ccToParam)                // one CC per parameter
            if (c.load() == target) c.store (-1);
        ccToParam[(size_t) cc].store (target);
        learning.store (-1);
        mapChanged.store (true);
    }

    const int param = ccToParam[(size_t) cc].load();
    if (param >= 0 && param < (int) pending.size())
        pending[(size_t) param].store ((float) value / 127.0f);
}

bool MidiLearn::applyPending()
{
    bool any = mapChanged.exchange (false);
    const auto& params = proc.getParameters();
    for (size_t i = 0; i < pending.size() && i < (size_t) params.size(); ++i)
    {
        const float v = pending[i].exchange (-1.0f);
        if (v < 0.0f) continue;
        auto* p = params[(int) i];
        if (std::abs (p->getValue() - v) < 1.0e-6f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost (v);
        p->endChangeGesture();
        any = true;
    }
    return any;
}

void MidiLearn::writeState (juce::ValueTree& root) const
{
    auto map = root.getOrCreateChildWithName (kMidiMap, nullptr);
    map.removeAllChildren (nullptr);
    const auto& params = proc.getParameters();
    for (int cc = 0; cc < kNumCc; ++cc)
    {
        const int p = ccToParam[(size_t) cc].load();
        if (p < 0 || p >= params.size()) continue;
        // Stored by parameter id, so the map survives parameters being appended later.
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[p]))
        {
            juce::ValueTree m (kMap);
            m.setProperty (kCc, cc, nullptr);
            m.setProperty (kParam, withId->paramID, nullptr);
            map.appendChild (m, nullptr);
        }
    }
}

void MidiLearn::readState (const juce::ValueTree& root)
{
    clearAll();
    const auto map = root.getChildWithName (kMidiMap);
    const auto& params = proc.getParameters();
    for (const auto& m : map)
    {
        const int cc = (int) m.getProperty (kCc, -1);
        const auto id = m.getProperty (kParam).toString();
        if (cc < 0 || cc >= kNumCc) continue;
        for (int i = 0; i < params.size(); ++i)
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[i]); withId != nullptr && withId->paramID == id)
            {
                ccToParam[(size_t) cc].store (i);
                break;
            }
    }
}
} // namespace ghost
