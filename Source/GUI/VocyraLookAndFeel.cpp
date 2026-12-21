#include "VocyraLookAndFeel.h"

namespace vocyra::ui
{
VocyraLookAndFeel::VocyraLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colours::background);
    setColour (juce::Label::textColourId, colours::text);
    setColour (juce::ComboBox::textColourId, colours::text);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xffe1ddd7));
    setColour (juce::ComboBox::arrowColourId, colours::text);
    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::amber.withAlpha (0.25f));
    setColour (juce::PopupMenu::highlightedTextColourId, colours::text);
    setColour (juce::TextButton::buttonColourId, juce::Colour (0xffe1ddd7));
    setColour (juce::TextButton::buttonOnColourId, colours::cream);
    setColour (juce::TextButton::textColourOffId, colours::text);
    setColour (juce::TextButton::textColourOnId, colours::text);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xffe1ddd7));
    setColour (juce::TextEditor::textColourId, colours::text);
    setColour (juce::TextEditor::highlightColourId, colours::amber.withAlpha (0.3f));
    setColour (juce::CaretComponent::caretColourId, colours::text);
    setColour (juce::TooltipWindow::backgroundColourId, colours::dark);
    setColour (juce::TooltipWindow::textColourId, colours::darkText);
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ScrollBar::thumbColourId, colours::textFaint);
}

void VocyraLookAndFeel::drawKnob (juce::Graphics& g, juce::Rectangle<float> r, float angle, bool cream, bool enabled)
{
    const float d = juce::jmin (r.getWidth(), r.getHeight());
    auto k = r.withSizeKeepingCentre (d, d).reduced (d * 0.06f);

    // contact shadow + ambient occlusion
    for (int i = 6; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.045f * (float) (7 - i) / 2.0f));
        g.fillEllipse (k.translated (0.0f, (float) i * 0.9f).expanded ((float) i * 0.7f));
    }
    // body
    juce::ColourGradient body = cream
        ? juce::ColourGradient (juce::Colour (0xfff9f4ea), k.getCentreX() - k.getWidth() * 0.25f, k.getY(),
                                juce::Colour (0xffcdbfa6), k.getCentreX() + k.getWidth() * 0.2f, k.getBottom(), true)
        : juce::ColourGradient (colours::knobTop, k.getCentreX() - k.getWidth() * 0.2f, k.getY() + k.getHeight() * 0.1f,
                                colours::knobBottom, k.getCentreX() + k.getWidth() * 0.25f, k.getBottom(), true);
    g.setGradientFill (body);
    g.fillEllipse (k);
    // matte rim highlight
    g.setColour ((cream ? juce::Colours::white : juce::Colour (0xff5a5856)).withAlpha (cream ? 0.7f : 0.35f));
    g.drawEllipse (k.reduced (0.8f), 1.1f);
    g.setColour (juce::Colours::black.withAlpha (cream ? 0.18f : 0.6f));
    g.drawEllipse (k, 1.0f);

    // indicator line
    const float len = k.getWidth() * 0.5f;
    juce::Path line;
    line.startNewSubPath (0.0f, -len * 0.97f);
    line.lineTo (0.0f, -len * 0.58f);
    const auto tr = juce::AffineTransform::rotation (angle).translated (k.getCentreX(), k.getCentreY());
    g.setColour (cream ? colours::dark : juce::Colours::white.withAlpha (enabled ? 0.95f : 0.4f));
    g.strokePath (line, juce::PathStrokeType (juce::jmax (2.0f, d * 0.035f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded), tr);
}

void VocyraLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const bool cream = (bool) s.getProperties().getWithDefault ("cream", false);
    const float angle = start + pos * (end - start);
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);

    // modulation activity ring (set by the editor as a property, -1..1)
    const float mod = (float) (double) s.getProperties().getWithDefault ("mod", 0.0);
    if (std::abs (mod) > 0.002f)
    {
        const float d = juce::jmin (r.getWidth(), r.getHeight());
        auto ring = r.withSizeKeepingCentre (d, d).reduced (d * 0.01f);
        const float a2 = juce::jlimit (start, end, angle + mod * (end - start));
        juce::Path arc;
        arc.addCentredArc (ring.getCentreX(), ring.getCentreY(), ring.getWidth() * 0.5f, ring.getHeight() * 0.5f, 0.0f,
                           juce::jmin (angle, a2), juce::jmax (angle, a2), true);
        g.setColour (colours::amber);
        g.strokePath (arc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    drawKnob (g, r, angle, cream, s.isEnabled());
}

void VocyraLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                          juce::Slider::SliderStyle style, juce::Slider& s)
{
    const bool dark = (bool) s.getProperties().getWithDefault ("dark", false);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const bool vertical = style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical;
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);

    if (style == juce::Slider::LinearBar || style == juce::Slider::LinearBarVertical)
    {
        // step lanes / matrix amount bars
        g.setColour (dark ? colours::darkRaised : juce::Colour (0xffe0dbd4));
        g.fillRoundedRectangle (r, 2.0f);
        juce::Rectangle<float> fill;
        if (vertical)
        {
            const float zeroY = bipolar ? r.getCentreY() : r.getBottom();
            fill = juce::Rectangle<float>::leftTopRightBottom (r.getX(), juce::jmin (zeroY, pos), r.getRight(), juce::jmax (zeroY, pos));
        }
        else
        {
            const float zeroX = bipolar ? r.getCentreX() : r.getX();
            fill = juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zeroX, pos), r.getY(), juce::jmax (zeroX, pos), r.getBottom());
        }
        g.setColour (colours::amber);
        g.fillRoundedRectangle (fill, 2.0f);
        return;
    }

    const float thick = 2.6f;
    const float cy = r.getCentreY(), cx = r.getCentreX();
    auto track = vertical ? juce::Rectangle<float> (cx - thick * 0.5f, r.getY() + 6, thick, r.getHeight() - 12)
                          : juce::Rectangle<float> (r.getX() + 6, cy - thick * 0.5f, r.getWidth() - 12, thick);
    g.setColour (dark ? colours::darkEdge : juce::Colour (0xffcfc9c1));
    g.fillRoundedRectangle (track, thick * 0.5f);
    auto filled = vertical ? track.withTop (pos) : track.withRight (pos);
    g.setColour (dark ? colours::darkTextDim : colours::dark);
    g.fillRoundedRectangle (filled, thick * 0.5f);

    const float t = 18.0f;
    auto thumb = vertical ? juce::Rectangle<float> (cx - t * 0.5f, pos - t * 0.5f, t, t) : juce::Rectangle<float> (pos - t * 0.5f, cy - t * 0.5f, t, t);
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.08f * (float) (4 - i)));
        g.fillEllipse (thumb.translated (0.0f, (float) i * 0.6f).expanded ((float) i * 0.5f));
    }
    g.setGradientFill (juce::ColourGradient (dark ? juce::Colour (0xfff2ece2) : juce::Colours::white, thumb.getX(), thumb.getY(),
                                             dark ? colours::creamShade : juce::Colour (0xffdcd6ce), thumb.getX(), thumb.getBottom(), false));
    g.fillEllipse (thumb);
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.drawEllipse (thumb, 0.8f);
}

void VocyraLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& c)
{
    const bool dark = (bool) c.getProperties().getWithDefault ("dark", false);
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (dark ? colours::darkRaised : juce::Colour (0xffe2ded8));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (dark ? colours::darkEdge : colours::panelEdge);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    juce::Path tri;
    const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
    tri.addTriangle (ax - 5.0f, ay - 2.5f, ax + 5.0f, ay - 2.5f, ax, ay + 3.5f);
    g.setColour (dark ? colours::darkText : colours::text);
    g.fillPath (tri);
}

juce::Font VocyraLookAndFeel::getComboBoxFont (juce::ComboBox& c)
{
    return font (juce::jmin (17.0f, (float) c.getHeight() * 0.5f), ! (bool) c.getProperties().getWithDefault ("dark", false));
}

void VocyraLookAndFeel::positionComboBoxText (juce::ComboBox& c, juce::Label& l)
{
    const bool dark = (bool) c.getProperties().getWithDefault ("dark", false);
    l.setBounds (14, 1, c.getWidth() - 40, c.getHeight() - 2);
    l.setFont (getComboBoxFont (c));
    l.setColour (juce::Label::textColourId, dark ? colours::darkText : colours::text);
}

void VocyraLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (colours::panel);
    g.setColour (colours::panelEdge);
    g.drawRect (0, 0, w, h);
}

void VocyraLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const bool dark = (bool) b.getProperties().getWithDefault ("dark", false);
    const bool segment = (bool) b.getProperties().getWithDefault ("segment", false);
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();

    if (segment)
    {
        if (on)
        {
            drawSoftShadow (g, r.reduced (2.0f), r.getHeight() * 0.5f, 0.5f);
            g.setGradientFill (juce::ColourGradient (colours::cream, 0, r.getY(), colours::creamShade, 0, r.getBottom(), false));
            g.fillRoundedRectangle (r.reduced (2.0f), (r.getHeight() - 4.0f) * 0.5f);
        }
        return;
    }
    juce::Colour fill = dark ? colours::darkRaised : juce::Colour (0xffe2ded8);
    if (on) fill = dark ? colours::amber.withAlpha (0.85f) : colours::cream;
    if (over) fill = fill.brighter (0.04f);
    if (down) fill = fill.darker (0.06f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? colours::amber : (dark ? colours::darkEdge : colours::panelEdge));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

juce::Font VocyraLookAndFeel::getTextButtonFont (juce::TextButton& b, int h)
{
    return font (juce::jmin (16.0f, (float) h * 0.48f), (bool) b.getProperties().getWithDefault ("bold", true), 0.04f);
}

void VocyraLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool dark = (bool) b.getProperties().getWithDefault ("dark", false);
    const bool segment = (bool) b.getProperties().getWithDefault ("segment", false);
    const bool on = b.getToggleState();
    g.setFont (getTextButtonFont (b, b.getHeight()));
    juce::Colour c = dark ? colours::darkText : colours::text;
    if (segment && on) c = colours::text;
    if (dark && on && ! segment) c = colours::dark;
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
}

void VocyraLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    // small pill switch with an amber LED
    const bool dark = (bool) b.getProperties().getWithDefault ("dark", false);
    auto r = b.getLocalBounds().toFloat();
    auto pill = r.removeFromLeft (juce::jmin (34.0f, r.getHeight() * 1.8f)).withSizeKeepingCentre (juce::jmin (34.0f, r.getHeight() * 1.8f), 16.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? colours::amber : (dark ? colours::darkEdge : juce::Colour (0xffcfc9c1)));
    g.fillRoundedRectangle (pill, 8.0f);
    if (on) { g.setColour (colours::amberGlow); g.fillRoundedRectangle (pill.expanded (2.0f), 10.0f); }
    auto knob = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ on ? pill.getRight() - 8.0f : pill.getX() + 8.0f, pill.getCentreY() });
    g.setColour (juce::Colours::white);
    g.fillEllipse (knob);
    g.setColour (dark ? colours::darkText : colours::text);
    g.setFont (labelFont());
    g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedLeft (6), juce::Justification::centredLeft, 1);
}

void VocyraLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.setColour (colours::dark);
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 5.0f);
    g.setColour (colours::darkText);
    g.setFont (font (13.0f));
    g.drawFittedText (text, 8, 2, w - 16, h - 4, juce::Justification::centredLeft, 4);
}

void VocyraLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int ts, int tsz, bool, bool)
{
    auto r = vertical ? juce::Rectangle<int> (x + w / 2 - 2, ts, 4, tsz) : juce::Rectangle<int> (ts, y + h / 2 - 2, tsz, 4);
    g.setColour (colours::textFaint.withAlpha (0.6f));
    g.fillRoundedRectangle (r.toFloat(), 2.0f);
}

void VocyraLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (juce::Colour (0xffe2ded8));
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6.0f);
}

void VocyraLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    g.setColour (e.hasKeyboardFocus (true) ? colours::amber : colours::panelEdge);
    g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 6.0f, 1.0f);
}
}
