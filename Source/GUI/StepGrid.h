#pragma once

#include "Widgets.h"

namespace vocyra::ui
{
/**
    Generic 32-step lane editor used by the arpeggiator and the phrase sequencer.
    Each lane exposes a normalised value per step (bars), or a discrete value
    (cells with labels). Edits are applied to a local copy of the pattern and
    published lock-free to the audio thread.
*/
class StepGrid : public juce::Component, private juce::Timer
{
public:
    struct Lane
    {
        juce::String name;
        int discrete = 0;                                   // 0 = continuous bar, N = N discrete values
        bool bipolar = false;
        std::function<float (int)> get;                     // 0..1 (or 0..N-1 for discrete)
        std::function<void (int, float)> set;
        std::function<juce::String (int)> text;             // optional cell label
    };

    StepGrid() { startTimerHz (20); }
    void setLanes (std::vector<Lane> l) { lanes = std::move (l); laneIndex = 0; repaint(); }
    void setStepCount (std::function<int()> f) { stepCount = std::move (f); }
    void setCurrentStep (std::function<int()> f) { currentStep = std::move (f); }
    std::function<void()> onEdit;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override { edit (e, true); }
    void mouseDrag (const juce::MouseEvent& e) override { edit (e, false); }

private:
    void timerCallback() override { repaint(); }
    void edit (const juce::MouseEvent& e, bool down);
    juce::Rectangle<float> laneArea() const { return getLocalBounds().toFloat().withTrimmedTop (34.0f).reduced (6.0f, 6.0f); }

    std::vector<Lane> lanes;
    int laneIndex = 0;
    std::function<int()> stepCount = [] { return 16; };
    std::function<int()> currentStep = [] { return -1; };
    int lastDiscreteStep = -1;
};

inline void StepGrid::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    drawPanel (g, b, 8.0f);

    // lane tabs
    auto tabs = b.removeFromTop (34.0f).reduced (8.0f, 6.0f);
    const float tw = lanes.empty() ? 0.0f : tabs.getWidth() / (float) lanes.size();
    for (int i = 0; i < (int) lanes.size(); ++i)
    {
        auto t = tabs.withX (tabs.getX() + tw * (float) i).withWidth (tw - 4.0f);
        if (i == laneIndex) { g.setColour (colours::dark); g.fillRoundedRectangle (t, 5.0f); }
        g.setColour (i == laneIndex ? colours::darkText : colours::textMuted);
        g.setFont (font (11.5f, true, 0.08f));
        g.drawText (lanes[(size_t) i].name.toUpperCase(), t, juce::Justification::centred);
    }
    if (lanes.empty()) return;

    auto area = laneArea();
    const int n = juce::jlimit (1, kMaxSteps, stepCount());
    const float sw = area.getWidth() / (float) kMaxSteps;
    const auto& lane = lanes[(size_t) laneIndex];
    const int cur = currentStep();
    for (int s = 0; s < kMaxSteps; ++s)
    {
        auto cell = juce::Rectangle<float> (area.getX() + sw * (float) s, area.getY(), sw - 3.0f, area.getHeight());
        const bool active = s < n;
        g.setColour (s % 4 == 0 ? juce::Colour (0xffe1dcd5) : juce::Colour (0xffe8e4de));
        g.fillRoundedRectangle (cell, 3.0f);
        if (! active) { g.setColour (colours::background.withAlpha (0.6f)); g.fillRoundedRectangle (cell, 3.0f); continue; }

        const float v = lane.get (s);
        if (lane.discrete > 0)
        {
            const float norm = lane.discrete > 1 ? v / (float) (lane.discrete - 1) : v;
            auto fill = cell.reduced (2.0f).withTrimmedTop (cell.getHeight() * (1.0f - juce::jlimit (0.06f, 1.0f, norm + 0.06f)));
            g.setColour (colours::amber.withAlpha (0.25f + 0.5f * norm));
            g.fillRoundedRectangle (fill, 2.0f);
            if (lane.text)
            {
                g.setColour (colours::text);
                g.setFont (font (11.0f, true));
                g.drawFittedText (lane.text (s), cell.toNearestInt().removeFromTop (22), juce::Justification::centred, 1);
            }
        }
        else
        {
            const float zero = lane.bipolar ? cell.getCentreY() : cell.getBottom();
            const float y = cell.getBottom() - juce::jlimit (0.0f, 1.0f, v) * cell.getHeight();
            auto fill = juce::Rectangle<float>::leftTopRightBottom (cell.getX() + 2.0f, juce::jmin (zero, y), cell.getRight() - 2.0f, juce::jmax (zero, y));
            g.setColour (colours::amber.withAlpha (0.85f));
            g.fillRoundedRectangle (fill, 2.0f);
            if (lane.text)
            {
                g.setColour (colours::text.withAlpha (0.7f));
                g.setFont (font (10.0f));
                g.drawFittedText (lane.text (s), cell.toNearestInt().removeFromTop (16), juce::Justification::centred, 1);
            }
        }
        if (s == cur)
        {
            g.setColour (colours::dark);
            g.drawRoundedRectangle (cell, 3.0f, 1.6f);
        }
    }
}

inline void StepGrid::edit (const juce::MouseEvent& e, bool down)
{
    if (e.position.y < 34.0f && down)
    {
        const float tw = (getWidth() - 16.0f) / (float) juce::jmax<size_t> (1, lanes.size());
        laneIndex = juce::jlimit (0, (int) lanes.size() - 1, (int) ((e.position.x - 8.0f) / tw));
        repaint();
        return;
    }
    if (lanes.empty()) return;
    auto area = laneArea();
    const int s = (int) ((e.position.x - area.getX()) / (area.getWidth() / (float) kMaxSteps));
    if (s < 0 || s >= juce::jlimit (1, kMaxSteps, stepCount())) return;
    const float norm = juce::jlimit (0.0f, 1.0f, (area.getBottom() - e.position.y) / area.getHeight());
    auto& lane = lanes[(size_t) laneIndex];
    if (lane.discrete > 0)
    {
        if (lane.discrete == 2) { if (down || s != lastDiscreteStep) lane.set (s, lane.get (s) > 0.5f ? 0.0f : 1.0f); }
        else lane.set (s, std::round (norm * (float) (lane.discrete - 1)));
        lastDiscreteStep = s;
    }
    else lane.set (s, norm);
    if (onEdit) onEdit();
    repaint();
}
}
