#pragma once

#include "../Core/Common.h"

namespace vocyra::ui
{
// Palette taken from the VOCYRA reference GUI
namespace colours
{
    const juce::Colour background   { 0xffe6e2dd };   // warm light grey
    const juce::Colour panel        { 0xffefece8 };   // raised cream panel
    const juce::Colour panelEdge    { 0xffd6d1ca };
    const juce::Colour grid         { 0xffdcd7d0 };
    const juce::Colour gridStrong   { 0xffc9c3bb };
    const juce::Colour text         { 0xff252423 };
    const juce::Colour textMuted    { 0xff6e6a65 };
    const juce::Colour textFaint    { 0xff9b968f };
    const juce::Colour dark         { 0xff1b1a19 };   // preset bar, bottom bar, meter
    const juce::Colour darkRaised   { 0xff2a2826 };
    const juce::Colour darkEdge     { 0xff3a3835 };
    const juce::Colour darkText     { 0xffe9e4dc };
    const juce::Colour darkTextDim  { 0xff8d877f };
    const juce::Colour amber        { 0xfff2a046 };   // accents
    const juce::Colour amberSoft    { 0xfff7c48a };
    const juce::Colour amberGlow    { 0x66ffb35c };
    const juce::Colour cream        { 0xfff1e9da };   // cream knob / selected segment
    const juce::Colour creamShade   { 0xffd2c6b1 };
    const juce::Colour knobTop      { 0xff3a3937 };
    const juce::Colour knobBottom   { 0xff0c0c0c };
    const juce::Colour whiteKey     { 0xfff7f5f2 };
    const juce::Colour blackKey     { 0xff1e1d1c };
}

constexpr int kBaseWidth  = 1200;
constexpr int kBaseHeight = 850;

inline juce::String uiTypeface()
{
   #if JUCE_MAC
    return "Avenir Next";
   #elif JUCE_WINDOWS
    return "Segoe UI";
   #else
    return juce::Font::getDefaultSansSerifFontName();
   #endif
}

inline juce::Font font (float height, bool bold = false, float tracking = 0.0f)
{
    juce::Font f (juce::FontOptions (uiTypeface(), height, bold ? juce::Font::bold : juce::Font::plain));
    return tracking != 0.0f ? f.withExtraKerningFactor (tracking) : f;
}

// Section title style (PITCH, FORMANT, ...)
inline juce::Font sectionFont()  { return font (17.0f, true, 0.12f); }
inline juce::Font labelFont()    { return font (12.5f, true, 0.06f); }
inline juce::Font valueFont()    { return font (13.5f, false); }
inline juce::Font tabFont()      { return font (15.0f, true, 0.14f); }

inline void drawSoftShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, float strength = 0.25f)
{
    for (int i = 4; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (strength * 0.06f * (float) (5 - i)));
        g.fillRoundedRectangle (r.translated (0.0f, (float) i * 0.9f).expanded ((float) i * 0.8f), radius + (float) i);
    }
}
}
