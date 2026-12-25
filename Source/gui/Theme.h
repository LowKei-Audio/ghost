#pragma once
// Ghost's visual language: near-black rooms, pale mist, one ectoplasm accent.
//
// Two palettes that follow the operating system's light/dark setting (like the
// other LowKei Audio plugins), with a per-user override in Settings:
//   Dark  - near-black panels, pale text, bright ectoplasm accents.
//   Light - pale panels with dark text (secondary labels stay dark grey, never
//           light grey on light); accents are deepened for contrast.
// The Room and the Spirit Board are "displays" and stay dark in both themes,
// like a real screen: they draw with the fixed colours in theme::display.
//
// The panel colours below are plain variables that apply() swaps. Every
// component reads them at paint time; the editor rebuilds its components when
// the theme changes, so colours captured at construction are refreshed too.

#include <juce_gui_basics/juce_gui_basics.h>
#include "../core/Params.h"

namespace ghost::theme
{
// ---- Panel palette (swapped by apply) ----------------------------------------
inline juce::Colour bg        { 0xff0a0c10 };
inline juce::Colour panel     { 0xff11151b };
inline juce::Colour panelHi   { 0xff181d25 };
inline juce::Colour line      { 0xff262e3a };
inline juce::Colour text      { 0xffe8edf4 };
inline juce::Colour textDim   { 0xffa9b6c6 }; // secondary labels: still high contrast on the panels
inline juce::Colour ecto      { 0xff7dffcf }; // the accent
inline juce::Colour manifest  { 0xffc45cff };
inline juce::Colour danger    { 0xffff5c7a };
inline juce::Colour mist      { 0xffcfdbe8 };
inline juce::Colour spirit    { 0xff8fd9ff }; // Spirit family tint
inline juce::Colour body      { 0xffe6c99a }; // Body family tint
inline bool isDark = true;
/** Bumped on every theme change; open editors compare it to rebuild. */
inline int generation = 0;

// ---- Display palette (the Room and the Spirit Board: always dark) -------------
namespace display
{
    inline const juce::Colour ecto     { 0xff7dffcf };
    inline const juce::Colour manifest { 0xffc45cff };
    inline const juce::Colour spirit   { 0xff8fd9ff };
    inline const juce::Colour mist     { 0xffcfdbe8 };
    inline const juce::Colour text     { 0xffe8edf4 };
    inline const juce::Colour textDim  { 0xffa9b6c6 };
    inline const juce::Colour panelHi  { 0xff181d25 };
}

/** Switches the panel palette. Returns true when it changed. */
inline bool apply (bool dark)
{
    if (dark == isDark && generation > 0) return false;
    isDark = dark;
    if (dark)
    {
        bg = juce::Colour (0xff0a0c10); panel = juce::Colour (0xff11151b); panelHi = juce::Colour (0xff181d25);
        line = juce::Colour (0xff262e3a); text = juce::Colour (0xffe8edf4); textDim = juce::Colour (0xffa9b6c6);
        ecto = juce::Colour (0xff7dffcf); manifest = juce::Colour (0xffc45cff); danger = juce::Colour (0xffff5c7a);
        mist = juce::Colour (0xffcfdbe8); spirit = juce::Colour (0xff8fd9ff); body = juce::Colour (0xffe6c99a);
    }
    else
    {
        // Contrast on the light panels: text 15:1, secondary text 8:1, accents >= 4.5:1.
        bg = juce::Colour (0xffdde3ea); panel = juce::Colour (0xfff4f6f9); panelHi = juce::Colour (0xffe4e9ef);
        line = juce::Colour (0xffb4bfcc); text = juce::Colour (0xff10151c); textDim = juce::Colour (0xff3b4654);
        ecto = juce::Colour (0xff00704f); manifest = juce::Colour (0xff7d22bd); danger = juce::Colour (0xffb8143a);
        mist = juce::Colour (0xff45556a); spirit = juce::Colour (0xff175f96); body = juce::Colour (0xff7a4d0c);
    }
    ++generation;
    return true;
}

// ---- Per-user theme choice (stored in the user's settings, not the project) ----
enum class Choice { FollowSystem = 0, Dark = 1, Light = 2 };

inline juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Ghost";
    o.filenameSuffix = ".settings";
    o.folderName = "LowKei Audio";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}

inline Choice loadChoice()
{
    juce::PropertiesFile f (settingsOptions());
    return (Choice) juce::jlimit (0, 2, f.getIntValue ("theme", 0));
}

inline void saveChoice (Choice c)
{
    juce::PropertiesFile f (settingsOptions());
    f.setValue ("theme", (int) c);
    f.saveIfNeeded();
}

/** 1.10: the window size last chosen in any Ghost (0 = never chosen): new instances open at it. */
inline float loadScale()
{
    juce::PropertiesFile f (settingsOptions());
    return (float) f.getDoubleValue ("scale", 0.0);
}

inline void saveScale (float s)
{
    juce::PropertiesFile f (settingsOptions());
    f.setValue ("scale", (double) s);
    f.saveIfNeeded();
}

/** Resolves a choice against the OS setting. */
inline bool wantsDark (Choice c)
{
    if (c == Choice::Dark) return true;
    if (c == Choice::Light) return false;
    return juce::Desktop::getInstance().isDarkModeActive();
}

// ---- Colours derived from the palette ------------------------------------------
/** Deepens a bright accent for the light panels (the dark theme uses it as is). */
inline juce::Colour onPanel (juce::Colour c)
{
    return isDark ? c : c.withMultipliedSaturation (1.15f).withMultipliedBrightness (0.52f);
}

inline juce::Colour sourceColour (int src)
{
    switch (src)
    {
        case MS_W1: return onPanel (juce::Colour (0xff7dffcf));
        case MS_W2: return onPanel (juce::Colour (0xff6fb7ff));
        case MS_W3: return onPanel (juce::Colour (0xffd58bff));
        case MS_W4: return onPanel (juce::Colour (0xffffb86b));
        case MS_EVP: return onPanel (juce::Colour (0xffff6b8b));
        case MS_EVPInv: return onPanel (juce::Colour (0xffff9eb3));
        case MS_Spectral: return onPanel (juce::Colour (0xfff5e76b));
        case MS_Silence: return isDark ? juce::Colour (0xffcfdbe8) : mist;
        case MS_Transient: return onPanel (juce::Colour (0xffff8c42));
        case MS_Manifest: return manifest;
        case MS_OuijaX: case MS_OuijaY: return onPanel (juce::Colour (0xffe0c48a));
        case MS_Ritual: return onPanel (juce::Colour (0xffff5fd2));   // 1.3: Ritual
        case MS_Ritual2: return onPanel (juce::Colour (0xffb98cff));  // 1.4: Ritual 2
        case MS_Lows:  return onPanel (juce::Colour (0xffff7a59));    // 1.6: the bands
        case MS_Mids:  return onPanel (juce::Colour (0xff8be36b));
        case MS_Highs: return onPanel (juce::Colour (0xff6be3e3));
        case MS_Note:      return onPanel (juce::Colour (0xfff2a65a));   // 1.7: MIDI in
        case MS_Velocity:  return onPanel (juce::Colour (0xffe36b8b));
        case MS_ModWheel:  return onPanel (juce::Colour (0xff6b9be3));
        case MS_PitchBend: return onPanel (juce::Colour (0xffc9e36b));
        default: return onPanel (juce::Colour (0xff9aa7b8)); // slot levels
    }
}

inline juce::Colour familyColour (int moduleType)
{
    return moduleType <= MT_None ? textDim : (moduleInfo (moduleType).spirit ? spirit : body);
}

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
}

/** Small caps-style section label. */
inline void drawLabel (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r,
                       juce::Justification j = juce::Justification::centredLeft, juce::Colour c = textDim, float size = 11.0f)
{
    g.setColour (c);
    g.setFont (font (size, true));
    g.drawText (s.toUpperCase(), r, j, true);
}

inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner = 8.0f)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r, corner);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}
} // namespace ghost::theme
