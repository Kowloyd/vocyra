#pragma once

#include "Widgets.h"
#include <map>

namespace vocyra::ui
{
/**
    Piano-roll pitch editor with audio note blobs, pitch curves and waveform
    (the central area of the VOCYRA GUI).
      - Editing mode: a captured/imported take from the NoteEditorModel
      - Live mode (no take yet): rolling display of the detected input pitch
        and the correction targets, so the VOICE page is alive while singing
*/
class PitchEditor : public juce::Component,
                    public juce::ChangeListener,
                    private juce::Timer
{
public:
    enum class Tool { Select = 0, Pencil, Transition, Scissors, Formant };

    explicit PitchEditor (VocyraProcessor& p);
    ~PitchEditor() override;

    void setTool (Tool t) { tool = t; setMouseCursor (t == Tool::Scissors ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor); }
    Tool getTool() const noexcept { return tool; }
    const juce::Array<int>& selection() const noexcept { return selected; }
    std::function<void()> onSelectionChanged;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

private:
    void timerCallback() override;

    // geometry
    juce::Rectangle<float> roll() const;
    float yForPitch (float midi) const;
    float pitchForY (float y) const;
    float xForTime (double sec) const;
    double timeForX (float x) const;

    void drawKeyboard (juce::Graphics&, juce::Rectangle<float>);
    void drawGrid (juce::Graphics&, juce::Rectangle<float>);
    void drawWaveform (juce::Graphics&, juce::Rectangle<float>);
    void drawNotes (juce::Graphics&);
    void drawLive (juce::Graphics&);
    void drawBlob (juce::Graphics&, juce::Rectangle<float>, bool selected, bool muted);

    struct Hit { int id = -1; enum Part { None, Body, Start, End } part = None; };
    Hit hitNote (juce::Point<float> p) const;
    float displayPitchAt (const editor::Note& n, double t) const;
    void fitView();

    VocyraProcessor& proc;
    editor::NoteEditorModel& model;
    std::vector<editor::Note> notes;
    juce::Array<int> selected;
    Tool tool = Tool::Select;

    double viewStart = 0.0, viewLen = 8.0;
    float pitchLo = 46.0f, pitchHi = 74.5f;

    // drag state
    Hit dragHit;
    juce::Point<float> dragStart;
    float dragPitchAccum = 0.0f;
    double dragTimeAccum = 0.0;
    std::map<int, editor::Note> dragOrig;
    juce::Rectangle<float> marquee;
    bool marqueeActive = false;

    // live history
    struct LivePoint { float detected = 0, target = 0, level = 0; };
    std::vector<LivePoint> live;
    int liveWrite = 0;
    float playCursor = -1.0f;
};
}
