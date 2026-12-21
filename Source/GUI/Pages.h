#pragma once

#include "PitchEditor.h"
#include "StepGrid.h"

namespace vocyra::ui
{
// ---------------------------------------------------------------------------
/** Titled group of knobs / controls laid out on a grid, separated by thin dividers. */
class Section : public juce::Component
{
public:
    Section (juce::String t, int cols, bool divider = true, bool compactKnobs = false)
        : title (std::move (t)), columns (cols), showDivider (divider), compact (compactKnobs) {}
    Knob& knob (VocyraProcessor& p, const juce::String& id, const juce::String& name = {}, bool cream = false, const juce::String& tip = {})
    {
        auto* k = knobs.add (new Knob (p, id, name, cream, tip));
        k->setCompact (compact);
        addAndMakeVisible (k);
        items.add (k);
        return *k;
    }
    template <typename C, typename... A> C& add (A&&... args)
    {
        auto* c = new C (std::forward<A> (args)...);
        owned.add (c);
        addAndMakeVisible (c);
        items.add (c);
        return *c;
    }
    void paint (juce::Graphics& g) override
    {
        if (title.isNotEmpty()) drawSection (g, title, getLocalBounds().reduced (compact ? 8 : 30, compact ? 4 : 8));
        if (showDivider) { g.setColour (colours::gridStrong); g.drawVerticalLine (getWidth() - 1, 12.0f, (float) getHeight() - 12.0f); }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (compact ? 6 : 14, 0);
        r.removeFromTop (title.isNotEmpty() ? (compact ? 24 : 44) : 6);
        const int rows = (items.size() + columns - 1) / juce::jmax (1, columns);
        const int cw = r.getWidth() / juce::jmax (1, columns), rh = r.getHeight() / juce::jmax (1, rows);
        for (int i = 0; i < items.size(); ++i)
            items[i]->setBounds (r.getX() + (i % columns) * cw, r.getY() + (i / columns) * rh, cw, rh);
    }
    juce::String title;

private:
    int columns; bool showDivider, compact;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<juce::Component> owned;
    juce::Array<juce::Component*> items;
};

// ---------------------------------------------------------------------------
/** Key + scale in one combo, displayed as "A Minor" (reference GUI). */
class KeyScaleCombo : public juce::Component
{
public:
    explicit KeyScaleCombo (VocyraProcessor& p);
    void resized() override { box.setBounds (getLocalBounds()); }
    juce::ComboBox box;
private:
    std::unique_ptr<juce::ParameterAttachment> keyAtt, scaleAtt;
    int key = 9, scale = 1;
    void refresh();
};

class EditorToolbar : public juce::Component
{
public:
    EditorToolbar (VocyraProcessor& p, PitchEditor& ed, bool full);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    PitchEditor& editor;
    juce::OwnedArray<IconButton> tools;
    KeyScaleCombo scale;
    ParamCombo correction;
    ParamSlider strength;
};

// ---------------------------------------------------------------------------
class VoicePage : public juce::Component
{
public:
    explicit VoicePage (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    PitchEditor editor;
    EditorToolbar toolbar;
    Section pitch { "PITCH", 2 }, formant { "FORMANT", 2 }, voice { "VOICE", 2 }, vibrato { "VIBRATO", 2, false };
};

class NoteEditorPage : public juce::Component, private juce::ChangeListener
{
public:
    explicit NoteEditorPage (VocyraProcessor& p);
    ~NoteEditorPage() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void selectionChanged();
    void applyToSelection (const juce::Identifier& prop, double v);
    VocyraProcessor& proc;
    PitchEditor editor;
    EditorToolbar toolbar;
    juce::TextButton transfer { "TRANSFER" }, importBtn { "IMPORT" }, autoBtn { "AUTO-CORRECT" }, qTime { "QUANTIZE TIME" },
                     undoBtn { "UNDO" }, redoBtn { "REDO" }, midiBtn { "EXPORT MIDI" }, resetBtn { "RESET NOTES" };
    ParamCombo playback;
    ParamSlider timing;
    struct NoteKnob { juce::Slider s; juce::String name; juce::Identifier prop; };
    std::array<NoteKnob, 6> noteKnobs;
    std::unique_ptr<juce::FileChooser> chooser;
};

class VocoderPage : public juce::Component, private juce::Timer
{
public:
    explicit VocoderPage (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { if (isShowing()) repaint (getLocalBounds().removeFromTop (150)); }
    VocyraProcessor& proc;
    ParamToggle onToggle;
    Section modeS { "ENGINE", 1, true, true }, bandS { "BANDS", 2 }, dynS { "RESPONSE", 2 }, outS { "OUTPUT", 3, false };
};

class SynthPage : public juce::Component
{
public:
    explicit SynthPage (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void select (int e);
    VocyraProcessor& proc;
    int selected = 0;
    juce::OwnedArray<Section> cards;                 // 4 engine cards + morph card
    juce::OwnedArray<ParamToggle> cardToggles;
    juce::OwnedArray<Section> details;               // per engine: common + specific
    juce::OwnedArray<Section> specifics;
    juce::TextButton loadSample { "LOAD SAMPLE" }, freezeBtn { "CAPTURE FREEZE" };
    std::unique_ptr<juce::FileChooser> chooser;
};

class HarmonyPage : public juce::Component
{
public:
    explicit HarmonyPage (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    VocyraProcessor& proc;
    Section global { "HARMONY", 7, false, true };
    juce::OwnedArray<Section> voices;
};

class ArpPage : public juce::Component
{
public:
    explicit ArpPage (VocyraProcessor& p);
    void resized() override;
private:
    VocyraProcessor& proc;
    Section main { "ARPEGGIATOR", 12, false, true }, toggles { "", 7, false, true };
    StepGrid grid;
    seq::ArpPattern pattern;
};

class PhrasePage : public juce::Component
{
public:
    explicit PhrasePage (VocyraProcessor& p);
    void resized() override;
private:
    VocyraProcessor& proc;
    Section main { "PHRASE SEQUENCER", 13, false, true }, toggles { "", 7, false, true };
    StepGrid grid;
    seq::PhrasePattern pattern;
    juce::TextButton randomize { "RANDOMIZE" };
};

class FxPage : public juce::Component, private juce::Timer
{
public:
    explicit FxPage (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    VocyraProcessor& proc;
    juce::TextButton fxTab { "EFFECTS" }, mixTab { "MIXER" };
    ParamCombo routing, mixRouting;
    juce::OwnedArray<Section> slots, strips;
    std::array<int, kNumFxSlots> lastType {};
    std::array<juce::Array<Knob*>, kNumFxSlots> slotKnobs;
    juce::OwnedArray<juce::TextButton> irButtons;
    Knob dryWet;
    std::unique_ptr<juce::FileChooser> chooser;
    bool showMixer = false;
};

class MatrixPage : public juce::Component, private juce::Timer
{
public:
    explicit MatrixPage (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    VocyraProcessor& proc;
    juce::OwnedArray<Section> sources;
    struct Row : juce::Component
    {
        Row (VocyraProcessor& p, int index);
        void resized() override;
        void paint (juce::Graphics&) override;
        int index; float activity = 0.0f;
        ParamToggle on; ParamCombo src, dst, pol, curve; ParamSlider amt;
    };
    juce::OwnedArray<Row> rows;
    juce::Component rowHolder;
    juce::Viewport viewport;

    struct MotionEditor : juce::Component
    {
        explicit MotionEditor (VocyraProcessor& p) : proc (p) { curves = p.modulation.motion.get(); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        VocyraProcessor& proc; seq::MotionCurves curves; int curve = 0, dragPoint = -1;
    };
    MotionEditor motion;
};
}
