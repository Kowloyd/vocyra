#include "Widgets.h"

namespace vocyra::ui
{
juce::String formatValue (const juce::RangedAudioParameter& p, float v)
{
    if (dynamic_cast<const juce::AudioParameterChoice*> (&p) != nullptr || dynamic_cast<const juce::AudioParameterBool*> (&p) != nullptr)
        return p.getText (p.convertTo0to1 (v), 32);
    const auto label = p.getLabel();
    if (label == "ms")  return v >= 1000.0f ? juce::String (v * 0.001f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms";
    if (label == "%")   return juce::String (juce::roundToInt (v)) + " %";
    if (label == "st")  return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " st";
    if (label == "ct")  return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)) + " ct";
    if (label == "Hz")  return v >= 1000.0f ? juce::String (v * 0.001f, 1) + " kHz" : juce::String (v, v < 20.0f ? 1 : 0) + " Hz";
    if (label == "dB")  return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB";
    if (label == ":1")  return juce::String (v, 1) + ":1";
    if (label == "BPM") return juce::String (v, 0) + " BPM";
    if (dynamic_cast<const juce::AudioParameterInt*> (&p) != nullptr) return juce::String (juce::roundToInt (v));
    return juce::String (v, 2) + (label.isNotEmpty() ? " " + label : juce::String());
}

juce::Path icon (const juce::String& n, juce::Rectangle<float> r)
{
    juce::Path p;
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    if (n == "folder")
    {
        p.startNewSubPath (x, y + h * 0.2f); p.lineTo (x + w * 0.38f, y + h * 0.2f); p.lineTo (x + w * 0.5f, y + h * 0.34f);
        p.lineTo (x + w, y + h * 0.34f); p.lineTo (x + w, y + h * 0.9f); p.lineTo (x, y + h * 0.9f); p.closeSubPath();
        p.startNewSubPath (x, y + h * 0.45f); p.lineTo (x + w, y + h * 0.45f);
    }
    else if (n == "save")
    {
        p.addRoundedRectangle (x, y, w, h, w * 0.12f);
        p.addRectangle (x + w * 0.25f, y, w * 0.5f, h * 0.32f);
        p.addRectangle (x + w * 0.22f, y + h * 0.55f, w * 0.56f, h * 0.45f);
    }
    else if (n == "shuffle")
    {
        p.startNewSubPath (x, y + h * 0.25f); p.cubicTo (x + w * 0.45f, y + h * 0.25f, x + w * 0.45f, y + h * 0.75f, x + w * 0.9f, y + h * 0.75f);
        p.startNewSubPath (x, y + h * 0.75f); p.cubicTo (x + w * 0.45f, y + h * 0.75f, x + w * 0.45f, y + h * 0.25f, x + w * 0.9f, y + h * 0.25f);
        for (float yy : { 0.25f, 0.75f })
        {
            p.startNewSubPath (x + w * 0.75f, y + h * (yy - 0.13f)); p.lineTo (x + w, y + h * yy); p.lineTo (x + w * 0.75f, y + h * (yy + 0.13f));
        }
    }
    else if (n == "gear")
    {
        const auto c = r.getCentre();
        const float ro = w * 0.5f, ri = w * 0.36f;
        for (int i = 0; i < 16; ++i)
        {
            const float a = (float) i / 16.0f * kTwoPi, rr = (i % 2 == 0) ? ro : ri;
            const auto pt = c + juce::Point<float> (std::sin (a), -std::cos (a)) * rr;
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        p.closeSubPath();
        p.addEllipse (r.reduced (w * 0.33f));
    }
    else if (n == "power")
    {
        const auto c = r.getCentre();
        p.addCentredArc (c.x, c.y + h * 0.04f, w * 0.42f, h * 0.42f, 0.0f, 0.65f, kTwoPi - 0.65f, true);
        p.startNewSubPath (c.x, y); p.lineTo (c.x, c.y);
    }
    else if (n == "prev") { p.startNewSubPath (x + w * 0.7f, y); p.lineTo (x + w * 0.25f, y + h * 0.5f); p.lineTo (x + w * 0.7f, y + h); }
    else if (n == "next") { p.startNewSubPath (x + w * 0.3f, y); p.lineTo (x + w * 0.75f, y + h * 0.5f); p.lineTo (x + w * 0.3f, y + h); }
    else if (n == "select")
    {
        p.startNewSubPath (x + w * 0.25f, y); p.lineTo (x + w * 0.25f, y + h * 0.85f); p.lineTo (x + w * 0.45f, y + h * 0.65f);
        p.lineTo (x + w * 0.62f, y + h); p.lineTo (x + w * 0.74f, y + h * 0.94f); p.lineTo (x + w * 0.57f, y + h * 0.6f);
        p.lineTo (x + w * 0.85f, y + h * 0.58f); p.closeSubPath();
    }
    else if (n == "pencil")
    {
        p.startNewSubPath (x + w * 0.15f, y + h * 0.85f); p.lineTo (x + w * 0.22f, y + h * 0.6f); p.lineTo (x + w * 0.72f, y + h * 0.1f);
        p.lineTo (x + w * 0.9f, y + h * 0.28f); p.lineTo (x + w * 0.4f, y + h * 0.78f); p.closeSubPath();
        p.startNewSubPath (x + w * 0.5f, y + h); p.lineTo (x + w, y + h);
    }
    else if (n == "line")
    {
        p.startNewSubPath (x, y + h * 0.95f); p.lineTo (x + w * 0.35f, y + h * 0.95f);
        p.cubicTo (x + w * 0.55f, y + h * 0.95f, x + w * 0.55f, y + h * 0.1f, x + w * 0.75f, y + h * 0.1f); p.lineTo (x + w, y + h * 0.1f);
        p.addEllipse (x + w * 0.27f, y + h * 0.82f, w * 0.16f, w * 0.16f);
        p.addEllipse (x + w * 0.67f, y, w * 0.16f, w * 0.16f);
    }
    else if (n == "scissors")
    {
        p.addEllipse (x, y + h * 0.62f, w * 0.36f, h * 0.36f);
        p.addEllipse (x + w * 0.64f, y + h * 0.62f, w * 0.36f, h * 0.36f);
        p.startNewSubPath (x + w * 0.3f, y + h * 0.66f); p.lineTo (x + w * 0.8f, y);
        p.startNewSubPath (x + w * 0.7f, y + h * 0.66f); p.lineTo (x + w * 0.2f, y);
    }
    else if (n == "formant")
    {
        p.startNewSubPath (x + w * 0.1f, y + h * 0.9f); p.lineTo (x + w * 0.7f, y + h * 0.3f);
        p.addEllipse (x + w * 0.6f, y, w * 0.4f, h * 0.4f);
        p.startNewSubPath (x + w * 0.5f, y + h); p.lineTo (x + w, y + h);
    }
    else if (n == "undo")  { p.addCentredArc (r.getCentreX(), r.getCentreY(), w * 0.4f, h * 0.4f, 0.0f, -2.2f, 1.6f, true); p.startNewSubPath (x, y + h * 0.15f); p.lineTo (x + w * 0.12f, y + h * 0.45f); p.lineTo (x + w * 0.42f, y + h * 0.32f); }
    else if (n == "redo")  { p = icon ("undo", r); p.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f, r.getCentreX(), r.getCentreY())); }
    else if (n == "record") p.addEllipse (r.reduced (w * 0.15f));
    else if (n == "star")  p.addStar (r.getCentre(), 5, w * 0.22f, w * 0.5f);
    return p;
}

void showParamMenu (VocyraProcessor& proc, const juce::String& id, juce::Component* target)
{
    juce::PopupMenu m;
    const int cc = proc.midiLearn.ccFor (id);
    m.addItem (1, proc.midiLearn.isLearning() && proc.midiLearn.learningId() == id ? "Waiting for MIDI CC..." : "MIDI Learn");
    m.addItem (2, cc >= 0 ? "Clear MIDI CC " + juce::String (cc) : "No MIDI mapping", cc >= 0);
    m.addItem (3, "Reset to default");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [&proc, id] (int r)
    {
        if (r == 1) proc.midiLearn.startLearning (id);
        if (r == 2) proc.midiLearn.clear (id);
        if (r == 3) if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->getDefaultValue());
    });
}

// ============================================================================ Knob
Knob::Knob (VocyraProcessor& p, const juce::String& paramId, const juce::String& t, bool cream, const juce::String& tip)
    : proc (p), id (paramId), title (t)
{
    param = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (paramId));
    jassert (param != nullptr);
    if (title.isEmpty() && param != nullptr) title = param->getName (32).toUpperCase();
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.getProperties().set ("cream", cream);
    slider.setPopupMenuEnabled (false);
    slider.setTooltip (tip.isNotEmpty() ? tip : title);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    att = std::make_unique<SliderAttachment> (proc.apvts, paramId, slider);
    slider.setDoubleClickReturnValue (true, param ? param->convertFrom0to1 (param->getDefaultValue()) : 0.0);
    slider.addMouseListener (this, false);
    modIndex = Params::modDestinationIds().indexOf (paramId);
    if (modIndex > 0) startTimerHz (25);
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) showParamMenu (proc, id, this);
}

void Knob::timerCallback()
{
    const float m = proc.modulation.destActivity[(size_t) juce::jlimit (0, 63, modIndex)].load();
    const float old = (float) (double) slider.getProperties().getWithDefault ("mod", 0.0);
    if (std::abs (m - old) > 0.003f) { slider.getProperties().set ("mod", m); slider.repaint(); }
}

void Knob::resized()
{
    auto r = getLocalBounds();
    const int textH = ! showText ? 0 : (compact ? 30 : 46);
    const int d = juce::jmin (r.getWidth() - 4, r.getHeight() - textH - 4, showText ? (compact ? 44 : 70) : 200);
    const int top = r.getY() + juce::jmax (0, (r.getHeight() - (d + textH + 6)) / 2);
    slider.setBounds (r.getCentreX() - d / 2, top, d, d);
    textArea = juce::Rectangle<int> (r.getX(), top + d + 6, r.getWidth(), textH);
}

void Knob::paint (juce::Graphics& g)
{
    if (! showText) return;
    auto text = textArea;
    g.setColour (colours::text);
    g.setFont (compact ? font (11.0f, true, 0.06f) : labelFont().withHeight (15.0f));
    g.drawText (title, text.removeFromTop (compact ? 14 : 22), juce::Justification::centred);
    if (param != nullptr)
    {
        g.setColour (colours::text.withAlpha (0.85f));
        g.setFont (compact ? font (11.5f) : valueFont().withHeight (16.0f));
        g.drawText (formatValue (*param, (float) slider.getValue()), text, juce::Justification::centredTop);
    }
    if (proc.midiLearn.isLearning() && proc.midiLearn.learningId() == id)
    {
        g.setColour (colours::amber);
        g.drawRoundedRectangle (slider.getBounds().toFloat().expanded (3.0f), 8.0f, 1.5f);
    }
}

// ============================================================================ Combo / Toggle / Slider
ParamCombo::ParamCombo (VocyraProcessor& p, const juce::String& paramId, const juce::String& t, bool d) : title (t), dark (d)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (paramId)))
        box.addItemList (c->choices, 1);
    box.getProperties().set ("dark", dark);
    box.setTooltip (title.isNotEmpty() ? title : paramId);
    addAndMakeVisible (box);
    att = std::make_unique<ComboAttachment> (p.apvts, paramId, box);
}
void ParamCombo::resized()
{
    auto r = getLocalBounds();
    if (title.isNotEmpty()) r.removeFromTop (18);
    box.setBounds (r);
}
void ParamCombo::paint (juce::Graphics& g)
{
    if (title.isEmpty()) return;
    g.setColour (dark ? colours::darkTextDim : colours::textMuted);
    g.setFont (font (11.5f, true, 0.1f));
    g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (16), juce::Justification::centredLeft);
}

ParamToggle::ParamToggle (VocyraProcessor& p, const juce::String& paramId, const juce::String& text, bool dark)
{
    button.setButtonText (text);
    button.getProperties().set ("dark", dark);
    button.setTooltip (text);
    addAndMakeVisible (button);
    att = std::make_unique<ButtonAttachment> (p.apvts, paramId, button);
}

ParamSlider::ParamSlider (VocyraProcessor& p, const juce::String& paramId, const juce::String& t, bool d) : title (t), dark (d)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("dark", dark);
    slider.setTooltip (title);
    addAndMakeVisible (slider);
    att = std::make_unique<SliderAttachment> (p.apvts, paramId, slider);
}
void ParamSlider::resized()
{
    auto r = getLocalBounds();
    if (title.isNotEmpty()) r.removeFromLeft (juce::jmin (104, r.getWidth() / 2));
    slider.setBounds (r);
}
void ParamSlider::paint (juce::Graphics& g)
{
    if (title.isEmpty()) return;
    g.setColour (dark ? colours::darkTextDim : colours::textMuted);
    g.setFont (font (14.0f, false, 0.14f));
    g.drawText (title.toUpperCase(), getLocalBounds().removeFromLeft (juce::jmin (104, getWidth() / 2)), juce::Justification::centredLeft);
}

// ============================================================================ Meter bridge
void MeterBridge::timerCallback()
{
    auto toNorm = [] (float lin) { const float db = juce::Decibels::gainToDecibels (lin, -60.0f); return juce::jlimit (0.0f, 1.0f, (db + 24.0f) / 30.0f); };
    const float nl = toNorm (proc.meter.peakL.load()), nr = toNorm (proc.meter.peakR.load());
    l = nl > l ? nl : l * 0.9f + nl * 0.1f;
    r = nr > r ? nr : r * 0.9f + nr * 0.1f;
    holdL = juce::jmax (l, holdL - 0.005f); holdR = juce::jmax (r, holdR - 0.005f);
    repaint();
}

void MeterBridge::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto meters = b.removeFromTop (b.getHeight() * 0.55f).reduced (2.0f, 6.0f);
    const int segs = 46;
    const float segW = meters.getWidth() / (float) segs;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto row = meters.removeFromTop (meters.getHeight() * (ch == 0 ? 0.5f : 1.0f)).reduced (0.0f, 1.5f);
        const float v = ch == 0 ? l : r, hold = ch == 0 ? holdL : holdR;
        for (int s = 0; s < segs; ++s)
        {
            const float pos = (float) s / (float) segs;
            auto seg = juce::Rectangle<float> (row.getX() + (float) s * segW, row.getY(), segW - 1.4f, row.getHeight());
            const bool lit = pos < v || std::abs (pos - hold) < 0.5f / (float) segs;
            juce::Colour c = pos > 0.8f ? juce::Colour (0xffff6a3c) : colours::amber;
            if (lit)
            {
                g.setColour (c.withAlpha (0.35f));
                g.fillRoundedRectangle (seg.expanded (1.0f, 2.0f), 1.5f);
                g.setColour (c.brighter (0.25f));
            }
            else g.setColour (juce::Colour (0xff2e2b28));
            g.fillRoundedRectangle (seg, 1.0f);
        }
    }
    // scale -24 -18 -12 -6 -3 0 +3 +6
    g.setColour (colours::darkTextDim);
    g.setFont (font (10.5f));
    for (int db : { -24, -18, -12, -6, -3, 0, 3, 6 })
    {
        const float x = b.getX() + 2.0f + (float) (db + 24) / 30.0f * (b.getWidth() - 4.0f);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (x - 14.0f, b.getY() + 2.0f, 28.0f, 14.0f), juce::Justification::centred);
    }
}

// ============================================================================ Segmented choice
SegmentedChoice::SegmentedChoice (VocyraProcessor& p, const juce::String& id, const juce::StringArray& labels, bool d) : dark (d)
{
    auto* param = p.apvts.getParameter (id);
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->getProperties().set ("segment", true);
        b->getProperties().set ("dark", dark);
        b->getProperties().set ("bold", false);
        b->setClickingTogglesState (false);
        b->onClick = [this, i, param]
        {
            if (att) att->setValueAsCompleteGesture ((float) i);
            juce::ignoreUnused (param);
        };
        addAndMakeVisible (b);
    }
    att = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
    {
        for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == juce::roundToInt (v), juce::dontSendNotification);
        repaint();
    });
    att->sendInitialUpdate();
}
void SegmentedChoice::resized()
{
    auto r = getLocalBounds();
    const int w = r.getWidth() / juce::jmax (1, buttons.size());
    for (auto* b : buttons) b->setBounds (r.removeFromLeft (w));
}
void SegmentedChoice::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (dark ? juce::Colour (0xff232120) : juce::Colour (0xffe2ded8));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (dark ? colours::darkEdge : colours::panelEdge);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    const float w = r.getWidth() / (float) juce::jmax (1, buttons.size());
    for (int i = 1; i < buttons.size(); ++i)
        if (! buttons[i]->getToggleState() && ! buttons[i - 1]->getToggleState())
        {
            g.setColour (dark ? colours::darkEdge : colours::panelEdge);
            g.drawVerticalLine ((int) (r.getX() + w * (float) i), r.getY() + 6.0f, r.getBottom() - 6.0f);
        }
}

// ============================================================================ XY pad
XYPad::XYPad (VocyraProcessor& p, const juce::String& xId, const juce::String& yId)
{
    px = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (xId));
    py = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (yId));
    setTooltip ("XY pad: X = vowel position, Y = vocal character (assign more targets in the Matrix)");
    startTimerHz (30);
}
void XYPad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0xff141312));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (colours::darkEdge);
    g.drawRoundedRectangle (r, 10.0f, 1.0f);
    const float x = r.getX() + px->getValue() * r.getWidth();
    const float y = r.getBottom() - py->getValue() * r.getHeight();
    g.setColour (juce::Colour (0xff3a3734));
    g.drawHorizontalLine ((int) y, r.getX() + 6, r.getRight() - 6);
    g.drawVerticalLine ((int) x, r.getY() + 6, r.getBottom() - 6);
    juce::ColourGradient glow (colours::amberSoft.withAlpha (0.9f), x, y, colours::amber.withAlpha (0.0f), x + 22.0f, y, true);
    g.setGradientFill (glow);
    g.fillEllipse (x - 22.0f, y - 22.0f, 44.0f, 44.0f);
    g.setColour (juce::Colour (0xfff6dcb6));
    g.fillEllipse (x - 8.5f, y - 8.5f, 17.0f, 17.0f);
}
void XYPad::set (juce::Point<float> p)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    px->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (p.x - r.getX()) / r.getWidth()));
    py->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (r.getBottom() - p.y) / r.getHeight()));
}
void XYPad::mouseDown (const juce::MouseEvent& e) { px->beginChangeGesture(); py->beginChangeGesture(); set (e.position); }
void XYPad::mouseDrag (const juce::MouseEvent& e) { set (e.position); }
void XYPad::mouseUp (const juce::MouseEvent&)    { px->endChangeGesture(); py->endChangeGesture(); }

// ============================================================================ Icon / power buttons
void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat();
    if (getToggleState())
    {
        g.setColour (dark ? juce::Colours::white.withAlpha (0.08f) : colours::dark);
        g.fillRoundedRectangle (r, 5.0f);
    }
    auto ic = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()) * 0.55f, juce::jmin (r.getWidth(), r.getHeight()) * 0.55f);
    juce::Colour c = dark ? colours::darkText : colours::text;
    if (! dark && getToggleState()) c = juce::Colours::white;
    if (over) c = c.withMultipliedAlpha (0.8f);
    if (down) c = colours::amber;
    g.setColour (c);
    const auto path = icon (iconId, ic);
    if (iconId == "record" || iconId == "star") g.fillPath (path);
    else g.strokePath (path, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

PowerButton::PowerButton (VocyraProcessor& p)
{
    setTooltip ("Power (bypasses all processing)");
    att = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("power"), [this] (float v) { on = v > 0.5f; repaint(); });
    att->sendInitialUpdate();
}
void PowerButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    drawSoftShadow (g, r, r.getWidth() * 0.5f, 0.6f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3836), r.getX(), r.getY(), colours::dark, r.getX(), r.getBottom(), false));
    g.fillEllipse (r);
    g.setColour (on ? juce::Colours::white : colours::darkTextDim);
    g.strokePath (icon ("power", r.reduced (r.getWidth() * 0.3f)), juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (on)
    {
        g.setColour (colours::amberGlow.withAlpha (0.25f));
        g.drawEllipse (r.expanded (1.0f), 1.5f);
    }
}
void PowerButton::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition())) att->setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}
}
