#pragma once

#include "VocyraLookAndFeel.h"
#include "../PluginProcessor.h"

namespace vocyra::ui
{
using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

juce::String formatValue (const juce::RangedAudioParameter& p, float value);
juce::Path icon (const juce::String& name, juce::Rectangle<float> r);   // folder, save, shuffle, gear, power, prev, next, ...
void showParamMenu (VocyraProcessor& proc, const juce::String& paramId, juce::Component* target);

// ---------------------------------------------------------------------------
/** Rotary knob with title + value read-out, MIDI learn menu, tooltip and modulation ring. */
class Knob : public juce::Component, private juce::Timer
{
public:
    Knob (VocyraProcessor& p, const juce::String& paramId, const juce::String& title = {}, bool cream = false, const juce::String& tip = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    void setCompact (bool c) { compact = c; resized(); }
    void setTitle (const juce::String& t) { title = t; repaint(); }
    void setShowText (bool b) { showText = b; resized(); repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    juce::Slider slider;

private:
    void timerCallback() override;
    VocyraProcessor& proc;
    juce::String id, title;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<SliderAttachment> att;
    int modIndex = -1;
    bool compact = false;
    juce::Rectangle<int> textArea;
    bool showText = true;
};

// ---------------------------------------------------------------------------
class ParamCombo : public juce::Component
{
public:
    ParamCombo (VocyraProcessor& p, const juce::String& paramId, const juce::String& title = {}, bool dark = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::ComboBox box;
private:
    juce::String title;
    std::unique_ptr<ComboAttachment> att;
    bool dark;
};

class ParamToggle : public juce::Component
{
public:
    ParamToggle (VocyraProcessor& p, const juce::String& paramId, const juce::String& text, bool dark = false);
    void resized() override { button.setBounds (getLocalBounds()); }
    juce::ToggleButton button;
private:
    std::unique_ptr<ButtonAttachment> att;
};

class ParamSlider : public juce::Component
{
public:
    ParamSlider (VocyraProcessor& p, const juce::String& paramId, const juce::String& title = {}, bool dark = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
private:
    juce::String title;
    std::unique_ptr<SliderAttachment> att;
    bool dark;
};

// ---------------------------------------------------------------------------
/** Horizontal LED meter-bridge with -24..+6 dB scale (master section). */
class MeterBridge : public juce::Component, private juce::Timer
{
public:
    explicit MeterBridge (VocyraProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    VocyraProcessor& proc;
    float l = 0.0f, r = 0.0f, holdL = 0.0f, holdR = 0.0f;
};

// ---------------------------------------------------------------------------
class SegmentedChoice : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentedChoice (VocyraProcessor& p, const juce::String& paramId, const juce::StringArray& labels, bool dark = true);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> att;
    bool dark;
};

// ---------------------------------------------------------------------------
class XYPad : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    XYPad (VocyraProcessor& p, const juce::String& xId, const juce::String& yId);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    void timerCallback() override { repaint(); }
    void set (juce::Point<float> p);
    juce::RangedAudioParameter *px, *py;
};

// ---------------------------------------------------------------------------
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& iconName, const juce::String& tip, bool darkStyle = true)
        : juce::Button (iconName), iconId (iconName), dark (darkStyle) { setTooltip (tip); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::String iconId;
private:
    bool dark;
};

class PowerButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PowerButton (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::unique_ptr<juce::ParameterAttachment> att;
    bool on = true;
};

/** Section header (title in caps) */
inline void drawSection (juce::Graphics& g, const juce::String& title, juce::Rectangle<int> r, bool dark = false)
{
    g.setColour (dark ? colours::darkText : colours::text);
    g.setFont (sectionFont());
    g.drawText (title, r, juce::Justification::topLeft);
}

inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 10.0f)
{
    drawSoftShadow (g, r, radius, 0.35f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}
}
