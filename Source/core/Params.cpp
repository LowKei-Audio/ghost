#include "Params.h"

namespace ghost
{
namespace
{
const ParamSpec kSpecs[] = {
#define GHOST_SPEC(e, id, name, kind, mn, mx, def, centre, unit, module, flags, choices) \
    { id, name, Kind::kind, (float) (mn), (float) (mx), (float) (def), (float) (centre), unit, module, flags, choices },
    GHOST_PARAMS(GHOST_SPEC)
#undef GHOST_SPEC
};
static_assert (sizeof (kSpecs) / sizeof (kSpecs[0]) == NUM_PARAMS, "spec table out of sync");

const ModuleInfo kModules[MT_Count] = {
    { "Empty",       false, "Choose a module for this slot." },
    { "Ectoplasm",   true,  "Spectral freeze and smear. Haunts the silence after you stop playing." },
    { "Apparition",  true,  "Granular pitch shadows that stay in key, with reverse whispers." },
    { "Phantasm",    true,  "Through-zero flanger and asymmetric phaser that passes through you." },
    { "Poltergeist", true,  "Shatters transients into clattering lo-fi bursts." },
    { "Veil",        true,  "Puts the sound in the next room, behind a wall or underwater." },
    { "Shroud",      false, "Filter with resonance, drive and a one-knob DJ mode." },
    { "Echo",        false, "Tempo-synced delay: digital, tape or ping-pong." },
    { "Crypt",       false, "Reverb: room, plate, hall or chamber." },
    { "Haze",        false, "Chorus, ensemble and vibrato." },
    { "Wither",      false, "Saturation, tape warmth, wavefolding and bitcrush." },
    { "Pulse",       false, "Synced tremolo, auto-pan and trance gate." },
    { "Breath",      false, "Pump locked to the beat (no sidechain needed), or ducked by the Key input." },
    { "Tether",      false, "Stereo width, mid/side balance and mono low end." },
    { "Revenant",    true,  "Echo of the Dead: when the input goes quiet, the last phrase comes back, ghosted." },
    { "Banshee",     true,  "A singing, vowel-shaped resonance: make the sound talk, whisper or shriek." },
    { "Rigor",       false, "Transient shaper: punch or soften the hits, lengthen or tighten the tails." },
    { "Casket",      false, "Compressor: glue, punch or duck to the Key input (sidechain)." },
    { "Grave",       false, "3-band EQ: low shelf, a sweepable mid and a high shelf." },
    { "Wraith",      true,  "A reverse swell: a reverb that rises into the beat (or after each hit) and cuts off." },
    { "Doppelganger",true,  "Your double: a detuned, drifting copy that wanders the room and sometimes answers late." },
    { "Hollow",      false, "Tuned resonator: the sound rings in your key, or in the notes you play." },
    { "Knocker",     true,  "Knocks on the beat: slices repeat, reverse or bend, sometimes, on the grid." },
    { "Limbo",       true,  "A drifting cloud of grains from the last moment; Freeze holds it as a drone." },
    { "Shade",       true,  "Shifts every frequency up or down: endless rising echoes, or ring-modulated metal." },
    { "Medium",      true,  "A vocoder: your sound speaks through a chord, from robot to choir to whisper." },
    { "Ascension",   true,  "A shimmer reverb: the tail rises an octave or a fifth as it rings, or freezes." },
    { "Specter",     true,  "A spectral delay: every band of the sound echoes at its own time." },
    { "Vortex",      false, "A rotary speaker: a horn and a drum spinning slow or fast, and speeding between." },
    { "Relic",       false, "Records and tapes, aged: crackle, hiss, wow, flutter and a narrowing band." },
};

juce::String trimFloat (float v, int decimals)
{
    return juce::String (v, decimals);
}
} // namespace

const ParamSpec& spec (int pid)          { return kSpecs[pid]; }
bool isMorphable (int pid)               { return (kSpecs[pid].flags & 1) != 0; }
bool isModDestination (int pid)          { return (kSpecs[pid].flags & 2) != 0; }

juce::StringArray modSourceNames()
{
    return { "None",
             "Wanderer 1", "Wanderer 2", "Wanderer 3", "Wanderer 4",
             "EVP", "EVP Inverted", "Spectral Trigger", "Silence", "Transient",
             "Slot 1 Level", "Slot 2 Level", "Slot 3 Level", "Slot 4 Level",
             "Slot 5 Level", "Slot 6 Level", "Slot 7 Level", "Slot 8 Level",
             "Manifest", "Planchette X", "Planchette Y", "Ritual", "Ritual 2", "Lows", "Mids", "Highs",
             "MIDI Note", "MIDI Velocity", "Mod Wheel", "Pitch Bend" };
}

juce::String modSourceShortName (int src)
{
    static const char* names[] = { "-", "W1", "W2", "W3", "W4", "EVP", "EVP-", "SPEC", "SILENCE", "HIT",
                                   "S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8", "MANIFEST", "PX", "PY", "RITUAL", "RITUAL 2", "LOWS", "MIDS", "HIGHS", "NOTE", "VEL", "MOD", "BEND" };
    return juce::isPositiveAndBelow (src, (int) MS_Count) ? names[src] : "-";
}

const std::vector<int>& modDestinations()
{
    static const std::vector<int> list = []
    {
        std::vector<int> l { -1 }; // index 0 = None
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (isModDestination (i))
                l.push_back (i);
        return l;
    }();
    return list;
}

int destIndexForParam (int pid)
{
    static const std::vector<int> lookup = []
    {
        std::vector<int> l ((size_t) NUM_PARAMS, 0);
        const auto& d = modDestinations();
        for (size_t i = 1; i < d.size(); ++i)
            l[(size_t) d[i]] = (int) i;
        return l;
    }();
    return juce::isPositiveAndBelow (pid, (int) NUM_PARAMS) ? lookup[(size_t) pid] : 0;
}

const ModuleInfo& moduleInfo (int type)
{
    return kModules[juce::jlimit (0, (int) MT_Count - 1, type)];
}

const std::vector<int>& moduleMenuOrder()
{
    static const std::vector<int> order = []
    {
        std::vector<int> o;
        for (bool spirit : { true, false })
            for (int t = 1; t < MT_Count; ++t)
                if (kModules[t].spirit == spirit) o.push_back (t);
        return o;
    }();
    return order;
}

juce::StringArray moduleNames()
{
    juce::StringArray s;
    for (auto& m : kModules)
        s.add (m.name);
    return s;
}

const std::vector<int>& paramsForModule (int type)
{
    static const std::vector<std::vector<int>> lists = []
    {
        std::vector<std::vector<int>> l ((size_t) MT_Count);
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (kSpecs[i].module > 0)
                l[(size_t) kSpecs[i].module].push_back (i);
        // 1.8: Knocker's Hold and Tape Stop came after its Mix; Mix stays the last knob.
        auto& kn = l[(size_t) MT_Knocker];
        kn.erase (std::remove (kn.begin(), kn.end(), (int) KN_MIX), kn.end());
        kn.push_back (KN_MIX);
        // 1.9: appended controls shown where they belong.
        const auto moveBefore = [&] (int type, int pid, int before)
        {
            auto& v = l[(size_t) type];
            v.erase (std::remove (v.begin(), v.end(), pid), v.end());
            v.insert (std::find (v.begin(), v.end(), before), pid);
        };
        moveBefore (MT_Medium, MD_CARRIER, MD_KEY);
        moveBefore (MT_Shade, SD_SYNC, SD_DELAY);
        return l;
    }();
    return lists[(size_t) juce::jlimit (0, (int) MT_Count - 1, type)];
}

juce::StringArray choicesFor (int pid)
{
    const juce::String c (kSpecs[pid].choices);
    if (c == "@SRC")
        return modSourceNames();
    if (c == "@MODULES")
        return moduleNames();
    if (c == "@DST")
    {
        juce::StringArray s;
        s.add ("None");
        const auto& d = modDestinations();
        for (size_t i = 1; i < d.size(); ++i)
        {
            const auto& sp = kSpecs[d[i]];
            const juce::String prefix = sp.module > 0 ? juce::String (moduleInfo (sp.module).name) + " " : juce::String();
            s.add (prefix + sp.name);
        }
        return s;
    }
    return juce::StringArray::fromTokens (c, "|", "");
}

juce::NormalisableRange<float> rangeFor (int pid)
{
    const auto& s = kSpecs[pid];
    switch (s.kind)
    {
        case Kind::Choice: return { 0.0f, (float) juce::jmax (1, choicesFor (pid).size() - 1), 1.0f };
        case Kind::Bool:   return { 0.0f, 1.0f, 1.0f };
        case Kind::Int:    return { s.min, s.max, 1.0f };
        case Kind::Float:  break;
    }
    juce::NormalisableRange<float> r (s.min, s.max);
    if (s.centre > s.min && s.centre < s.max)
        r.setSkewForCentre (s.centre);
    return r;
}

juce::String formatValue (int pid, float v, int)
{
    const auto& s = kSpecs[pid];
    if (s.kind == Kind::Choice)
    {
        const auto c = choicesFor (pid);
        return c[juce::jlimit (0, c.size() - 1, (int) std::lround (v))];
    }
    if (s.kind == Kind::Bool)
        return v >= 0.5f ? "On" : "Off";
    if (s.kind == Kind::Int)
        return juce::String ((int) std::lround (v));

    const juce::String unit (s.unit);
    if (pid == TE_MONO && v < 20.0f)
        return "Off";
    if (unit == "%")
        return juce::String ((int) std::lround (v * 100.0f)) + "%";
    if (unit == "dB")
        return (v > 0.05f ? "+" : "") + trimFloat (v, 1) + " dB";
    // Unit switches use the rounded value, so 999.99 shows as "1.00 kHz", not "1000 Hz",
    // and the text always parses back to the same text.
    if (unit == "Hz")
        return v >= 999.5f ? trimFloat (v / 1000.0f, 2) + " kHz"
                            : (v < 9.995f ? trimFloat (v, 2) : juce::String ((int) std::lround (v))) + " Hz";
    if (unit == "ms")
        // 1.8: the decimal goes by the rounded value (9.97 shows "10 ms", not "10.0 ms"),
        // so the text parses back to the same text.
        return v >= 999.5f ? trimFloat (v / 1000.0f, 2) + " s"
                            : (v < 9.95f ? trimFloat (v, 1) : juce::String ((int) std::lround (v))) + " ms";
    if (unit == "s")   return trimFloat (v, 2) + " s";
    if (unit == "st")  return (v > 0.05f ? "+" : "") + trimFloat (v, 1) + " st";
    if (unit == "x")   return trimFloat (v, 1) + "x";
    if (unit == "vowel")
    {
        // "1.40 E-I": the number first, so typed text parses back exactly.
        static const char* names[] = { "A", "E", "I", "O", "U" };
        const int a = juce::jlimit (0, 4, (int) std::floor (v + 0.005f));
        const bool exact = std::abs (v - std::round (v)) < 0.005f;
        const auto label = exact ? juce::String (names[juce::jlimit (0, 4, (int) std::lround (v))])
                                 : juce::String (names[a]) + "-" + names[juce::jlimit (0, 4, a + 1)];
        return trimFloat (v, 2) + " " + label;
    }
    if (unit == "oct")   return (v > 0.005f ? "+" : "") + trimFloat (v, 2) + " oct";
    if (unit == "ct")    return trimFloat (v, 1) + " ct";
    if (unit == "ratio") return trimFloat (v, 1) + ":1";
    if (unit == "q")     return trimFloat (v, 2);
    if (unit == "bit") return trimFloat (v, 1) + " bit";
    if (unit == "bpm") return trimFloat (v, 1) + " BPM";
    if (unit == "/s")  return trimFloat (v, 1) + " /s";
    if (unit == "pan")
    {
        if (std::lround (std::abs (v) * 100.0f) == 0) return "C";
        return (v < 0 ? "L " : "R ") + juce::String ((int) std::lround (std::abs (v) * 100.0f));
    }
    if (unit == "dj")
    {
        if (std::lround (std::abs (v) * 100.0f) < 2) return "Off";
        return (v < 0 ? "LP " : "HP ") + juce::String ((int) std::lround (std::abs (v) * 100.0f)) + "%";
    }
    return trimFloat (v, 2);
}

float parseValue (int pid, const juce::String& textIn)
{
    const auto& s = kSpecs[pid];
    const auto text = textIn.trim();
    const float number = text.getFloatValue(); // reads a leading number: "+3.5 dB" -> 3.5
    const auto rest = text.trimCharactersAtStart ("+-0123456789. ").trim();
    float v = number;
    const juce::String unit (s.unit);

    if (text.equalsIgnoreCase ("Off") && (pid == TE_MONO || unit == "dj"))
        v = pid == TE_MONO ? s.min : 0.0f;
    else if (unit == "%")
        v = number / 100.0f;
    else if (unit == "Hz")
        v = rest.startsWithIgnoreCase ("k") ? number * 1000.0f : number;
    else if (unit == "ms")
        v = (rest.equalsIgnoreCase ("s") || rest.startsWithIgnoreCase ("sec")) ? number * 1000.0f : number;
    else if (unit == "pan")
    {
        if (text.equalsIgnoreCase ("C")) v = 0.0f;
        else if (text.startsWithIgnoreCase ("L")) v = -text.substring (1).getFloatValue() / 100.0f;
        else if (text.startsWithIgnoreCase ("R")) v = text.substring (1).getFloatValue() / 100.0f;
        else v = std::abs (number) > 1.0f ? number / 100.0f : number;
    }
    else if (unit == "dj")
    {
        if (text.startsWithIgnoreCase ("LP")) v = -text.substring (2).getFloatValue() / 100.0f;
        else if (text.startsWithIgnoreCase ("HP")) v = text.substring (2).getFloatValue() / 100.0f;
        else v = std::abs (number) > 1.0f ? number / 100.0f : number;
    }
    return juce::jlimit (s.min, s.max, v);
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        const auto& s = kSpecs[i];
        const juce::ParameterID pid { s.id, 1 };
        juce::String name (s.name);
        if (s.module > 0)
            name = juce::String (moduleInfo (s.module).name) + " " + name;

        switch (s.kind)
        {
            case Kind::Float:
            {
                auto attrs = juce::AudioParameterFloatAttributes()
                                 .withStringFromValueFunction ([i] (float v, int n) { return formatValue (i, v, n); })
                                 .withValueFromStringFunction ([i] (const juce::String& t) { return parseValue (i, t); });
                layout.add (std::make_unique<juce::AudioParameterFloat> (pid, name, rangeFor (i), s.def, attrs));
                break;
            }
            case Kind::Choice:
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, name, choicesFor (i), (int) s.def));
                break;
            case Kind::Bool:
                // Registered as a two-step Off/On choice rather than AudioParameterBool:
                // a choice snaps the value it is given, so what the host reads back after
                // a state reload is exactly what it set (pluginval checks this).
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, name, juce::StringArray { "Off", "On" }, s.def >= 0.5f ? 1 : 0));
                break;
            case Kind::Int:
                layout.add (std::make_unique<juce::AudioParameterInt> (pid, name, (int) s.min, (int) s.max, (int) s.def));
                break;
        }
    }
    return layout;
}
} // namespace ghost
