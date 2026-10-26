#pragma once
// Ghost's visual language: near-black rooms, pale mist, one ectoplasm accent.
// Text colours are chosen to stay clearly readable on the dark panels.

#include <juce_gui_basics/juce_gui_basics.h>
#include "../core/Params.h"

namespace ghost::theme
{
inline const juce::Colour bg        { 0xff0a0c10 };
inline const juce::Colour panel     { 0xff11151b };
inline const juce::Colour panelHi   { 0xff181d25 };
inline const juce::Colour line      { 0xff262e3a };
inline const juce::Colour text      { 0xffe8edf4 };
inline const juce::Colour textDim   { 0xffa9b6c6 }; // secondary labels: still high contrast on the panels
inline const juce::Colour ecto      { 0xff7dffcf }; // the accent
inline const juce::Colour manifest  { 0xffc45cff };
inline const juce::Colour danger    { 0xffff5c7a };
inline const juce::Colour mist      { 0xffcfdbe8 };
inline const juce::Colour spirit    { 0xff8fd9ff }; // Spirit family tint
inline const juce::Colour body      { 0xffe6c99a }; // Body family tint

inline juce::Colour sourceColour (int src)
{
    switch (src)
    {
        case MS_W1: return juce::Colour (0xff7dffcf);
        case MS_W2: return juce::Colour (0xff6fb7ff);
        case MS_W3: return juce::Colour (0xffd58bff);
        case MS_W4: return juce::Colour (0xffffb86b);
        case MS_EVP: return juce::Colour (0xffff6b8b);
        case MS_EVPInv: return juce::Colour (0xffff9eb3);
        case MS_Spectral: return juce::Colour (0xfff5e76b);
        case MS_Silence: return juce::Colour (0xffcfdbe8);
        case MS_Transient: return juce::Colour (0xffff8c42);
        case MS_Manifest: return manifest;
        case MS_OuijaX: case MS_OuijaY: return juce::Colour (0xffe0c48a);
        default: return juce::Colour (0xff9aa7b8); // slot levels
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
