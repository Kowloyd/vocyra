#include "Pages.h"
#include "../DSP/Effects.h"
#include "../Synth/PhoneticArticulator.h"

namespace vocyra::ui
{
namespace
{
    constexpr int kPanelH = 392;   // editor panel height inside a page (reference layout)

    void styleTextButton (juce::TextButton& b, bool dark = false)
    {
        b.getProperties().set ("dark", dark);
        b.getProperties().set ("bold", true);
    }
}

// ============================================================================ KeyScaleCombo
KeyScaleCombo::KeyScaleCombo (VocyraProcessor& p)
{
    const auto keys = choices::keys(), scales = choices::scaleTypes();
    for (int k = 0; k < 12; ++k)
        for (int s = 0; s < scales.size(); ++s)
            box.addItem (keys[k] + " " + scales[s], 1 + k * scales.size() + s);
    box.setTooltip ("Key and scale used by pitch correction, harmony and the note editor");
    addAndMakeVisible (box);
    keyAtt = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("vp_key"), [this] (float v) { key = juce::roundToInt (v); refresh(); });
    scaleAtt = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("vp_scale"), [this] (float v) { scale = juce::roundToInt (v); refresh(); });
    keyAtt->sendInitialUpdate(); scaleAtt->sendInitialUpdate();
    box.onChange = [this]
    {
        const int id = box.getSelectedId() - 1;
        if (id < 0) return;
        const int n = choices::scaleTypes().size();
        keyAtt->setValueAsCompleteGesture ((float) (id / n));
        scaleAtt->setValueAsCompleteGesture ((float) (id % n));
    };
}
void KeyScaleCombo::refresh() { box.setSelectedId (1 + key * choices::scaleTypes().size() + scale, juce::dontSendNotification); }

// ============================================================================ Toolbar
EditorToolbar::EditorToolbar (VocyraProcessor& p, PitchEditor& ed, bool)
    : editor (ed), scale (p), correction (p, "vp_correction"), strength (p, "vp_strength", "Strength")
{
    const char* ids[] { "select", "pencil", "line", "scissors", "formant" };
    const char* tips[] { "Select / move / resize notes (Alt = fine pitch)", "Modulation & drift: drag up for more vibrato, down to flatten",
                         "Pitch transition: drag right for a longer glide into the note", "Split notes", "Formant: drag up/down per note" };
    for (int i = 0; i < 5; ++i)
    {
        auto* b = tools.add (new IconButton (ids[i], tips[i], false));
        b->setClickingTogglesState (false);
        b->onClick = [this, i] { editor.setTool ((PitchEditor::Tool) i); for (int k = 0; k < tools.size(); ++k) tools[k]->setToggleState (k == i, juce::dontSendNotification); };
        addAndMakeVisible (b);
    }
    tools[0]->setToggleState (true, juce::dontSendNotification);
    addAndMakeVisible (scale);
    addAndMakeVisible (correction);
    addAndMakeVisible (strength);
}

void EditorToolbar::paint (juce::Graphics& g)
{
    if (tools.isEmpty()) return;
    auto group = tools.getFirst()->getBounds().getUnion (tools.getLast()->getBounds()).toFloat().expanded (1.0f);
    g.setColour (juce::Colour (0xffe4e0da));
    g.fillRoundedRectangle (group, 5.0f);
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (group, 5.0f, 1.0f);
    for (int i = 1; i < tools.size(); ++i) g.drawVerticalLine (tools[i]->getX(), group.getY() + 1, group.getBottom() - 1);

    g.setColour (colours::textMuted);
    g.setFont (font (14.5f, false, 0.16f));
    g.drawText ("SCALE", scale.getBounds().withX (scale.getX() - 100).withWidth (88), juce::Justification::centredRight);
    g.drawText ("CORRECTION", correction.getBounds().withX (correction.getX() - 142).withWidth (130), juce::Justification::centredRight);
}

void EditorToolbar::resized()
{
    // positions follow the reference GUI (toolbar local coordinates, width 1146)
    auto r = getLocalBounds().reduced (0, 4);
    auto toolsArea = juce::Rectangle<int> (36, r.getY(), 282, r.getHeight());
    const int tw = toolsArea.getWidth() / 5;
    for (auto* t : tools) t->setBounds (toolsArea.removeFromLeft (tw));
    scale.setBounds (470, r.getY() + 2, 134, r.getHeight() - 4);
    correction.setBounds (762, r.getY() + 2, 130, r.getHeight() - 4);
    strength.setBounds (912, r.getY() + 4, getWidth() - 912, r.getHeight() - 8);
}

// ============================================================================ VOICE page
VoicePage::VoicePage (VocyraProcessor& p) : editor (p), toolbar (p, editor, false)
{
    addAndMakeVisible (editor);
    addAndMakeVisible (toolbar);
    pitch.knob (p, "vp_retune", "RETUNE", false, "Correction speed: 0 ms = hard tune, higher = natural");
    pitch.knob (p, "vp_humanize", "HUMANIZE", false, "Keeps natural movement on sustained notes");
    formant.knob (p, "vp_formant", "SHIFT", true, "Formant shift, independent of pitch");
    formant.knob (p, "vp_preserve", "PRESERVE", false, "Formant preservation while pitch shifting");
    voice.knob (p, "vp_throat", "THROAT", false, "Throat / chest resonance");
    voice.knob (p, "vp_size", "SIZE", false, "Vocal tract size (100 % = natural)");
    vibrato.knob (p, "vp_vibRate", "RATE", false, "Generated vibrato rate");
    vibrato.knob (p, "vp_vibDepth", "DEPTH", false, "Generated vibrato depth");
    for (auto* s : { &pitch, &formant, &voice, &vibrato }) addAndMakeVisible (s);
}

void VoicePage::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().removeFromTop (kPanelH).toFloat(), 12.0f);
}

void VoicePage::resized()
{
    auto r = getLocalBounds();
    auto panel = r.removeFromTop (kPanelH).reduced (12, 8);
    toolbar.setBounds (panel.removeFromTop (48));
    panel.removeFromTop (6);
    editor.setBounds (panel);
    r.removeFromTop (12);
    const int w = r.getWidth() / 4;
    for (auto* s : { &pitch, &formant, &voice, &vibrato }) s->setBounds (r.removeFromLeft (w));
}

// ============================================================================ EDITOR page
NoteEditorPage::NoteEditorPage (VocyraProcessor& p)
    : proc (p), editor (p), toolbar (p, editor, true), playback (p, "ed_playback", "A/B"), timing (p, "ed_timeStrength", "Timing")
{
    addAndMakeVisible (editor);
    addAndMakeVisible (toolbar);
    for (auto* b : { &transfer, &importBtn, &autoBtn, &qTime, &undoBtn, &redoBtn, &midiBtn, &resetBtn }) { styleTextButton (*b); addAndMakeVisible (b); }
    transfer.setClickingTogglesState (true);
    transfer.setTooltip ("Arm, then start the host: the input is captured in sync with the timeline");
    transfer.onClick = [this] { proc.noteEditor.setArmed (transfer.getToggleState()); };
    importBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import a vocal take", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.noteEditor.importAudioFile (fc.getResult()); });
    };
    autoBtn.onClick = [this]
    {
        const int key = proc.params.idx (proc.params.h ("vp_key"));
        const auto mask = dsp::scaleMask (proc.params.idx (proc.params.h ("vp_scale")), proc.params.idx (proc.params.h ("vp_customMask")));
        proc.noteEditor.autoCorrect (key, mask, proc.params.get (proc.params.h ("vp_strength")) * 0.01f, proc.params.get (proc.params.h ("vp_drift")) * 0.01f);
    };
    qTime.onClick = [this]
    {
        proc.noteEditor.beginGesture ("Quantize time");
        auto sel = editor.selection();
        if (sel.isEmpty()) for (const auto& n : proc.noteEditor.notes()) sel.add (n.id);
        proc.noteEditor.quantizeTime (sel, proc.hostBpm.load(), 0.25, proc.params.get (proc.params.h ("ed_timeStrength")) * 0.01f);
    };
    undoBtn.onClick = [this] { proc.noteEditor.getUndoManager().undo(); };
    redoBtn.onClick = [this] { proc.noteEditor.getUndoManager().redo(); };
    resetBtn.onClick = [this] { proc.noteEditor.beginGesture ("Reset notes"); proc.noteEditor.resetEdits (editor.selection()); };
    midiBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export notes as MIDI", juce::File(), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) proc.noteEditor.exportMidi (fc.getResult().withFileExtension ("mid"), proc.hostBpm.load()); });
    };
    addAndMakeVisible (playback);
    addAndMakeVisible (timing);
    timing.slider.onValueChange = [this] { proc.noteEditor.timingStrength.store ((float) timing.slider.getValue() * 0.01f); proc.noteEditor.requestRender(); };

    const std::array<std::tuple<const char*, juce::Identifier, double, double, double>, 6> defs {{
        { "PITCH", editor::NoteEditorModel::pOffset, -24.0, 24.0, 0.0 },
        { "DRIFT", editor::NoteEditorModel::pDrift, 0.0, 1.0, 0.0 },
        { "MODULATION", editor::NoteEditorModel::pMod, 0.0, 2.0, 1.0 },
        { "FORMANT", editor::NoteEditorModel::pFormant, -12.0, 12.0, 0.0 },
        { "TRANSITION", editor::NoteEditorModel::pTransition, 0.0, 400.0, 40.0 },
        { "GAIN", editor::NoteEditorModel::pGain, -24.0, 12.0, 0.0 } }};
    for (size_t i = 0; i < defs.size(); ++i)
    {
        auto& k = noteKnobs[i];
        k.name = std::get<0> (defs[i]); k.prop = std::get<1> (defs[i]);
        k.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k.s.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        k.s.setRange (std::get<2> (defs[i]), std::get<3> (defs[i]), 0.0);
        k.s.setValue (std::get<4> (defs[i]), juce::dontSendNotification);
        k.s.setDoubleClickReturnValue (true, std::get<4> (defs[i]));
        k.s.getProperties().set ("cream", i == 0);
        k.s.onDragStart = [this] { proc.noteEditor.beginGesture ("Edit selected notes"); };
        k.s.onValueChange = [this, i] { applyToSelection (noteKnobs[i].prop, noteKnobs[i].s.getValue()); repaint(); };
        addAndMakeVisible (k.s);
    }
    editor.onSelectionChanged = [this] { selectionChanged(); };
    proc.noteEditor.addChangeListener (this);
}

NoteEditorPage::~NoteEditorPage() { proc.noteEditor.removeChangeListener (this); }

void NoteEditorPage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    transfer.setToggleState (proc.noteEditor.isArmed(), juce::dontSendNotification);
    undoBtn.setEnabled (proc.noteEditor.getUndoManager().canUndo());
    redoBtn.setEnabled (proc.noteEditor.getUndoManager().canRedo());
    repaint();
}

void NoteEditorPage::applyToSelection (const juce::Identifier& prop, double v)
{
    for (int id : editor.selection()) proc.noteEditor.setNoteValue (id, prop, v);
}

void NoteEditorPage::selectionChanged()
{
    const auto notes = proc.noteEditor.notes();
    for (const auto& n : notes)
        if (editor.selection().contains (n.id))
        {
            noteKnobs[0].s.setValue (n.pitchOffset, juce::dontSendNotification);
            noteKnobs[1].s.setValue (n.drift, juce::dontSendNotification);
            noteKnobs[2].s.setValue (n.modulation, juce::dontSendNotification);
            noteKnobs[3].s.setValue (n.formant, juce::dontSendNotification);
            noteKnobs[4].s.setValue (n.transitionMs, juce::dontSendNotification);
            noteKnobs[5].s.setValue (n.gainDb, juce::dontSendNotification);
            break;
        }
    repaint();
}

void NoteEditorPage::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().removeFromTop (kPanelH).toFloat(), 12.0f);
    auto strip = getLocalBounds().withTrimmedTop (kPanelH + 12);
    drawSection (g, "SELECTED NOTES", strip.reduced (30, 8));
    g.setColour (colours::textMuted);
    g.setFont (font (12.5f));
    const auto& sel = editor.selection();
    g.drawText (sel.isEmpty() ? "No selection - click a note blob, drag to box-select, Cmd/Ctrl+A for all"
                              : juce::String (sel.size()) + " note(s) selected",
                strip.reduced (30, 10).removeFromTop (20).withTrimmedLeft (200), juce::Justification::centredLeft);
    for (auto& k : noteKnobs)
    {
        auto b = k.s.getBounds();
        g.setColour (colours::text);
        g.setFont (labelFont().withHeight (14.0f));
        g.drawText (k.name, b.withY (b.getBottom() + 4).withHeight (18).expanded (30, 0), juce::Justification::centred);
        const double v = k.s.getValue();
        juce::String t = k.prop == editor::NoteEditorModel::pTransition ? juce::String (juce::roundToInt (v)) + " ms"
                       : (k.prop == editor::NoteEditorModel::pGain ? juce::String (v, 1) + " dB"
                       : (k.prop == editor::NoteEditorModel::pOffset || k.prop == editor::NoteEditorModel::pFormant ? (v > 0 ? "+" : "") + juce::String (v, 2) + " st"
                       : juce::String (juce::roundToInt (v * 100.0)) + " %"));
        g.setFont (valueFont().withHeight (15.0f));
        g.drawText (t, b.withY (b.getBottom() + 22).withHeight (18).expanded (30, 0), juce::Justification::centred);
    }
    g.setColour (colours::gridStrong);
    g.drawVerticalLine (790, (float) strip.getY() + 12, (float) strip.getBottom() - 12);
}

void NoteEditorPage::resized()
{
    auto r = getLocalBounds();
    auto panel = r.removeFromTop (kPanelH).reduced (12, 8);
    toolbar.setBounds (panel.removeFromTop (48));
    panel.removeFromTop (6);
    editor.setBounds (panel);

    r.removeFromTop (12);
    auto knobsArea = r.removeFromLeft (790).withTrimmedTop (48);
    const int kw = knobsArea.getWidth() / 6;
    for (auto& k : noteKnobs) k.s.setBounds (knobsArea.removeFromLeft (kw).removeFromTop (110).withSizeKeepingCentre (68, 68));

    auto right = r.reduced (24, 18);
    auto row1 = right.removeFromTop (40);
    transfer.setBounds (row1.removeFromLeft (160).reduced (2));
    importBtn.setBounds (row1.removeFromLeft (100).reduced (2));
    playback.setBounds (row1.removeFromLeft (100).reduced (2).withTrimmedTop (0));
    right.removeFromTop (10);
    auto row2 = right.removeFromTop (40);
    autoBtn.setBounds (row2.removeFromLeft (180).reduced (2));
    qTime.setBounds (row2.removeFromLeft (180).reduced (2));
    right.removeFromTop (10);
    auto row3 = right.removeFromTop (40);
    undoBtn.setBounds (row3.removeFromLeft (90).reduced (2));
    redoBtn.setBounds (row3.removeFromLeft (90).reduced (2));
    resetBtn.setBounds (row3.removeFromLeft (180).reduced (2));
    right.removeFromTop (10);
    auto row4 = right.removeFromTop (36);
    midiBtn.setBounds (row4.removeFromLeft (150).reduced (2));
    timing.setBounds (row4.reduced (4, 0));
    playback.setBounds (playback.getBounds().withHeight (40));
}

// ============================================================================ VOCODER page
VocoderPage::VocoderPage (VocyraProcessor& p) : proc (p), onToggle (p, "vc_on", "VOCODER ON")
{
    addAndMakeVisible (onToggle);
    modeS.add<ParamCombo> (p, "vc_mode", "Mode");
    modeS.add<ParamCombo> (p, "vc_bands", "Bands");
    modeS.add<ParamCombo> (p, "vc_carrier", "Carrier");
    bandS.knob (p, "vc_low", "LOW"); bandS.knob (p, "vc_high", "HIGH");
    bandS.knob (p, "vc_emph", "EMPHASIS"); bandS.knob (p, "vc_formEmph", "FORMANT", true);
    dynS.knob (p, "vc_attack", "ATTACK"); dynS.knob (p, "vc_release", "RELEASE");
    dynS.knob (p, "vc_sens", "SENSITIVITY"); dynS.knob (p, "vc_gate", "GATE");
    outS.knob (p, "vc_smooth", "SMOOTHING"); outS.knob (p, "vc_carLevel", "CARRIER"); outS.knob (p, "vc_modLevel", "MODULATOR");
    outS.knob (p, "vc_unvoiced", "SIBILANCE"); outS.knob (p, "vc_width", "WIDTH"); outS.knob (p, "vc_mix", "MIX", true);
    for (auto* s : { &modeS, &bandS, &dynS, &outS }) addAndMakeVisible (s);
    startTimerHz (20);
}

void VocoderPage::paint (juce::Graphics& g)
{
    auto top = getLocalBounds().removeFromTop (150).toFloat();
    drawPanel (g, top, 12.0f);
    // band layout display (log frequency axis with the current band centres)
    auto r = top.reduced (24.0f, 20.0f).withTrimmedLeft (200.0f);
    const int nb = choices::bandsFromIndex (proc.params.idx (proc.params.h ("vc_bands")));
    const float lo = proc.params.get (proc.params.h ("vc_low")), hi = proc.params.get (proc.params.h ("vc_high"));
    const bool formantMode = proc.params.idx (proc.params.h ("vc_mode")) == 2;
    auto xFor = [&r] (float hz) { return r.getX() + std::log (hz / 20.0f) / std::log (1000.0f) * r.getWidth(); };
    g.setColour (colours::grid);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        g.drawVerticalLine ((int) xFor (f), r.getY(), r.getBottom() - 14.0f);
        g.setColour (colours::textMuted); g.setFont (font (10.5f));
        g.drawText (f >= 1000.0f ? juce::String (f / 1000.0f, 0) + "k" : juce::String ((int) f), juce::Rectangle<float> (xFor (f) - 20, r.getBottom() - 13, 40, 13), juce::Justification::centred);
        g.setColour (colours::grid);
    }
    for (int b = 0; b < nb; ++b)
    {
        const float u = nb > 1 ? (float) b / (float) (nb - 1) : 0.5f;
        float f = lo * std::pow (hi / lo, u);
        if (formantMode)
        {
            const float fl = juce::jmax (lo, 250.0f), fh = juce::jmin (hi, 3500.0f);
            f = u < 0.2f ? lo * std::pow (fl / lo, u / 0.2f) : (u < 0.8f ? fl * std::pow (fh / fl, (u - 0.2f) / 0.6f) : fh * std::pow (hi / fh, (u - 0.8f) / 0.2f));
        }
        const float x = xFor (f);
        const float h = (r.getHeight() - 20.0f) * (0.35f + 0.65f * std::abs (std::sin ((float) b * 0.7f + (float) juce::Time::getMillisecondCounter() * 0.0007f)) * (proc.params.on (proc.params.h ("vc_on")) ? 1.0f : 0.2f));
        g.setColour (colours::amber.withAlpha (0.8f));
        g.fillRoundedRectangle (x - 1.5f, r.getBottom() - 16.0f - h, 3.0f, h, 1.5f);
    }
    drawPanel (g, getLocalBounds().withTrimmedTop (162).toFloat(), 12.0f);
}

void VocoderPage::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (150);
    onToggle.setBounds (top.reduced (24, 20).removeFromLeft (170).removeFromTop (28));
    r.removeFromTop (12);
    modeS.setBounds (r.removeFromLeft (230));
    bandS.setBounds (r.removeFromLeft (280));
    dynS.setBounds (r.removeFromLeft (280));
    outS.setBounds (r);
}

// ============================================================================ SYNTH page
SynthPage::SynthPage (VocyraProcessor& p) : proc (p)
{
    const char* names[] { "FORMANT", "CHOIR", "GRANULAR", "SPECTRAL" };
    for (int e = 0; e < kNumEngines; ++e)
    {
        const juce::String pre = "e" + juce::String (e + 1) + "_";
        auto* card = cards.add (new Section (names[e], 2, false, true));
        card->knob (p, pre + "level", "LEVEL");
        card->knob (p, pre + "pan", "PAN");
        addAndMakeVisible (card);
        auto* t = cardToggles.add (new ParamToggle (p, pre + "on", "ON"));
        addAndMakeVisible (t);

        auto* d = details.add (new Section ("ENVELOPE & PITCH", 5, true, true));
        d->knob (p, pre + "attack", "ATTACK"); d->knob (p, pre + "decay", "DECAY"); d->knob (p, pre + "sustain", "SUSTAIN");
        d->knob (p, pre + "release", "RELEASE"); d->knob (p, pre + "width", "WIDTH");
        d->knob (p, pre + "octave", "OCTAVE"); d->knob (p, pre + "semi", "SEMI"); d->knob (p, pre + "fine", "FINE");
        d->knob (p, pre + "formant", "FORMANT", true); d->knob (p, pre + "send", "FX SEND");
        addChildComponent (d);

        auto* s = specifics.add (new Section (juce::String (names[e]) + " ENGINE", 5, false, true));
        switch (e)
        {
            case 0:
                s->knob (p, "e1_vowel", "VOWEL", true); s->knob (p, "e1_bw", "BANDWIDTH"); s->knob (p, "e1_reso", "RESONANCE");
                s->knob (p, "e1_tilt", "TILT"); s->knob (p, "e1_character", "CHARACTER"); s->knob (p, "e1_breath", "BREATH");
                s->add<ParamCombo> (p, "e1_type", "Voice"); s->add<ParamToggle> (p, "e1_followVowel", "FOLLOW VOWEL");
                break;
            case 1:
                s->knob (p, "e2_size", "VOICES"); s->knob (p, "e2_gender", "MALE/FEMALE", true); s->knob (p, "e2_spread", "SPREAD");
                s->knob (p, "e2_pitchVar", "PITCH VAR"); s->knob (p, "e2_formVar", "FORMANT VAR"); s->knob (p, "e2_detune", "DETUNE");
                s->knob (p, "e2_humanize", "HUMANIZE"); s->knob (p, "e2_density", "DENSITY"); s->knob (p, "e2_vowel", "VOWEL");
                break;
            case 2:
                s->knob (p, "e3_size", "GRAIN SIZE"); s->knob (p, "e3_density", "DENSITY"); s->knob (p, "e3_pos", "POSITION", true);
                s->knob (p, "e3_posRand", "POS RANDOM"); s->knob (p, "e3_pitchRand", "PITCH RND"); s->knob (p, "e3_env", "ENVELOPE");
                s->knob (p, "e3_reverse", "REVERSE"); s->knob (p, "e3_texture", "TEXTURE"); s->knob (p, "e3_spread", "SPREAD");
                s->knob (p, "e3_root", "ROOT"); s->add<ParamCombo> (p, "e3_source", "Source");
                s->add<ParamToggle> (p, "e3_freeze", "FREEZE"); s->add<ParamToggle> (p, "e3_preserve", "FORMANT PRESERVE");
                break;
            case 3:
                s->knob (p, "e4_shift", "SHIFT"); s->knob (p, "e4_blur", "BLUR"); s->knob (p, "e4_morph", "MORPH", true);
                s->knob (p, "e4_lowCut", "LOW CUT"); s->knob (p, "e4_highCut", "HIGH CUT"); s->knob (p, "e4_harmonic", "HARMONIC");
                s->knob (p, "e4_inharm", "INHARMONIC"); s->knob (p, "e4_motion", "MOTION"); s->knob (p, "e4_texture", "TEXTURE");
                s->add<ParamCombo> (p, "e4_source", "Source"); s->add<ParamToggle> (p, "e4_freeze", "VOICE FREEZE");
                s->add<ParamToggle> (p, "e4_preserve", "FORMANT PRESERVE");
                break;
            default: break;
        }
        addChildComponent (s);
    }
    auto* morph = cards.add (new Section ("VOCAL MORPH", 3, false, true));
    morph->knob (p, "morph", "MORPH", true, "0 Formant - 1 Choir - 2 Granular - 3 Spectral");
    morph->knob (p, "sy_cutoff", "FILTER");
    morph->knob (p, "sy_reso", "RESO");
    addAndMakeVisible (morph);
    auto* mt = cardToggles.add (new ParamToggle (p, "morphOn", "ON"));
    addAndMakeVisible (mt);

    styleTextButton (loadSample); styleTextButton (freezeBtn);
    addAndMakeVisible (loadSample); addAndMakeVisible (freezeBtn);
    loadSample.setTooltip ("Load a vocal sample for the Granular / Spectral engines (reference is stored in presets)");
    loadSample.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load vocal sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) { proc.loadSample (fc.getResult()); repaint(); } });
    };
    freezeBtn.onClick = [this] { proc.captureVoiceFreeze(); };
    select (0);
}

void SynthPage::select (int e)
{
    selected = e;
    for (int i = 0; i < kNumEngines; ++i) { details[i]->setVisible (i == e); specifics[i]->setVisible (i == e); }
    loadSample.setVisible (e >= 2);
    freezeBtn.setVisible (e == 3);
    repaint();
}

void SynthPage::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < kNumEngines; ++i)
        if (cards[i]->getBounds().contains (e.getPosition())) select (i);
}

void SynthPage::paint (juce::Graphics& g)
{
    for (int i = 0; i < cards.size(); ++i)
    {
        auto b = cards[i]->getBounds().toFloat().expanded (2.0f);
        drawPanel (g, b, 10.0f);
        if (i == selected)
        {
            g.setColour (colours::amber);
            g.drawRoundedRectangle (b.reduced (1.0f), 10.0f, 1.6f);
        }
    }
    drawPanel (g, getLocalBounds().withTrimmedTop (182).toFloat(), 12.0f);
    g.setColour (colours::textMuted);
    g.setFont (font (12.0f));
    g.drawText ("Sample: " + proc.sampleName() + "   |   Voices " + juce::String (proc.activeVoices.load()) + " / " + juce::String (proc.effectivePoly.load())
                + " (CPU budget limits polyphony when engines are stacked)", getLocalBounds().removeFromBottom (24).reduced (24, 2), juce::Justification::centredLeft);
}

void SynthPage::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (170);
    const int cw = (top.getWidth() - 4 * 12) / 5;
    for (int i = 0; i < cards.size(); ++i)
    {
        auto c = top.removeFromLeft (cw);
        cards[i]->setBounds (c.reduced (2));
        cardToggles[i]->setBounds (c.getRight() - 64, c.getY() + 8, 60, 22);
        top.removeFromLeft (12);
    }
    r.removeFromTop (12);
    auto inner = r.reduced (12, 10).withTrimmedBottom (20);
    auto left = inner.removeFromLeft (520);
    for (auto* d : details) d->setBounds (left);
    for (auto* s : specifics) s->setBounds (inner);
    loadSample.setBounds (inner.getRight() - 300, inner.getY() + 2, 140, 28);
    freezeBtn.setBounds (inner.getRight() - 152, inner.getY() + 2, 150, 28);
}

// ============================================================================ HARMONY page
HarmonyPage::HarmonyPage (VocyraProcessor& p) : proc (p)
{
    global.add<ParamToggle> (p, "hm_on", "HARMONY ON");
    global.add<ParamCombo> (p, "hm_mode", "Mode");
    global.add<ParamCombo> (p, "hm_chord", "Chord");
    global.add<ParamCombo> (p, "hm_chordRoot", "Root");
    global.add<ParamToggle> (p, "hm_voiceLead", "VOICE LEADING");
    global.knob (p, "hm_mix", "MIX", true);
    global.knob (p, "hm_formant", "FORMANT");
    addAndMakeVisible (global);
    for (int v = 1; v <= kNumHarmonyVoices; ++v)
    {
        const juce::String pre = "h" + juce::String (v) + "_";
        auto* s = voices.add (new Section ("VOICE " + juce::String (v), 2, v < kNumHarmonyVoices, true));
        s->add<ParamToggle> (p, pre + "on", "ON"); s->knob (p, pre + "interval", "INTERVAL", true);
        s->knob (p, pre + "fine", "FINE"); s->knob (p, pre + "formant", "FORMANT");
        s->knob (p, pre + "level", "LEVEL"); s->knob (p, pre + "pan", "PAN");
        s->knob (p, pre + "delay", "DELAY"); s->knob (p, pre + "humanize", "HUMAN");
        s->knob (p, pre + "vibrato", "VIBRATO"); s->knob (p, pre + "send", "SEND");
        s->knob (p, pre + "attack", "ATTACK"); s->knob (p, pre + "release", "RELEASE");
        addAndMakeVisible (s);
    }
}

void HarmonyPage::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().removeFromTop (96).toFloat(), 12.0f);
    drawPanel (g, getLocalBounds().withTrimmedTop (108).toFloat(), 12.0f);
    juce::ignoreUnused (proc);
}

void HarmonyPage::resized()
{
    auto r = getLocalBounds();
    global.setBounds (r.removeFromTop (96).reduced (8, 0));
    r.removeFromTop (12);
    r = r.reduced (6, 4);
    const int w = r.getWidth() / kNumHarmonyVoices;
    for (auto* s : voices) s->setBounds (r.removeFromLeft (w));
}

// ============================================================================ ARP page
ArpPage::ArpPage (VocyraProcessor& p) : proc (p)
{
    main.add<ParamCombo> (p, "ar_mode", "Mode"); main.add<ParamCombo> (p, "ar_rate", "Rate");
    main.knob (p, "ar_swing", "SWING"); main.knob (p, "ar_gate", "GATE"); main.knob (p, "ar_octaves", "OCTAVES");
    main.knob (p, "ar_steps", "STEPS", true); main.knob (p, "ar_length", "LENGTH"); main.knob (p, "ar_velocity", "VELOCITY");
    main.knob (p, "ar_accent", "ACCENT"); main.knob (p, "ar_prob", "PROBABILITY"); main.knob (p, "ar_humanize", "HUMANIZE");
    main.knob (p, "ar_freeBpm", "FREE BPM");
    toggles.add<ParamToggle> (p, "ar_on", "ARP ON"); toggles.add<ParamToggle> (p, "ar_hold", "HOLD");
    toggles.add<ParamToggle> (p, "ar_latch", "LATCH"); toggles.add<ParamToggle> (p, "ar_retrig", "RETRIGGER");
    toggles.add<ParamToggle> (p, "ar_sync", "DAW SYNC"); toggles.add<ParamToggle> (p, "ar_midiOut", "MIDI OUT");
    addAndMakeVisible (main); addAndMakeVisible (toggles); addAndMakeVisible (grid);

    pattern = p.arp.pattern.get();
    auto* pat = &pattern;
    auto publish = [this] { proc.arp.pattern.publish (pattern); };
    const char* vowels[] { "-", "A", "E", "I", "O", "U" };
    grid.setLanes ({
        { "On",       2, false, [pat] (int s) { return pat->steps[(size_t) s].on ? 1.0f : 0.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].on = v > 0.5f; } },
        { "Pitch",    0, true,  [pat] (int s) { return (pat->steps[(size_t) s].pitch + 24) / 48.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].pitch = juce::roundToInt (v * 48.0f) - 24; },
                                [pat] (int s) { return juce::String (pat->steps[(size_t) s].pitch); } },
        { "Gate",     0, false, [pat] (int s) { return pat->steps[(size_t) s].gate / 2.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].gate = v * 2.0f; } },
        { "Velocity", 0, false, [pat] (int s) { return pat->steps[(size_t) s].velocity; }, [pat] (int s, float v) { pat->steps[(size_t) s].velocity = v; } },
        { "Accent",   2, false, [pat] (int s) { return pat->steps[(size_t) s].accent ? 1.0f : 0.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].accent = v > 0.5f; } },
        { "Vowel",    6, false, [pat] (int s) { return (float) (pat->steps[(size_t) s].vowel + 1); }, [pat] (int s, float v) { pat->steps[(size_t) s].vowel = (int) v - 1; },
                                [pat, vowels] (int s) { return juce::String (vowels[juce::jlimit (0, 5, pat->steps[(size_t) s].vowel + 1)]); } },
        { "Formant",  0, true,  [pat] (int s) { return (pat->steps[(size_t) s].formant + 12.0f) / 24.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].formant = v * 24.0f - 12.0f; } },
        { "Pan",      0, true,  [pat] (int s) { return (pat->steps[(size_t) s].pan + 1.0f) * 0.5f; }, [pat] (int s, float v) { pat->steps[(size_t) s].pan = v * 2.0f - 1.0f; } },
        { "Breath",   0, false, [pat] (int s) { return pat->steps[(size_t) s].breath; }, [pat] (int s, float v) { pat->steps[(size_t) s].breath = v; } },
        { "Vibrato",  0, false, [pat] (int s) { return pat->steps[(size_t) s].vibrato; }, [pat] (int s, float v) { pat->steps[(size_t) s].vibrato = v; } },
        { "FX Send",  0, false, [pat] (int s) { return pat->steps[(size_t) s].send; }, [pat] (int s, float v) { pat->steps[(size_t) s].send = v; } },
        { "Prob",     0, false, [pat] (int s) { return pat->steps[(size_t) s].probability; }, [pat] (int s, float v) { pat->steps[(size_t) s].probability = v; } } });
    grid.onEdit = publish;
    grid.setStepCount ([&p] { return p.params.idx (p.params.h ("ar_steps")); });
    grid.setCurrentStep ([&p] { return p.params.on (p.params.h ("ar_on")) ? p.arp.currentStep.load() : -1; });
}

void ArpPage::resized()
{
    auto r = getLocalBounds();
    main.setBounds (r.removeFromTop (130));
    toggles.setBounds (r.removeFromTop (40));
    r.removeFromTop (10);
    grid.setBounds (r);
}

// ============================================================================ PHRASE page
PhrasePage::PhrasePage (VocyraProcessor& p) : proc (p)
{
    main.knob (p, "ps_steps", "STEPS", true); main.add<ParamCombo> (p, "ps_rate", "Rate");
    main.knob (p, "ps_swing", "SWING"); main.knob (p, "ps_transpose", "TRANSPOSE"); main.knob (p, "ps_variation", "VARIATION");
    main.knob (p, "ps_vowelTime", "VOWEL TIME"); main.knob (p, "ps_consonant", "CONSONANT"); main.knob (p, "ps_vowelLen", "VOWEL LEN");
    main.knob (p, "ps_syllLen", "SYLLABLE"); main.knob (p, "ps_artic", "ARTICULATE"); main.knob (p, "ps_humanize", "HUMANIZE");
    main.knob (p, "ps_timing", "TIMING");
    toggles.add<ParamToggle> (p, "ps_on", "PHRASE ON"); toggles.add<ParamToggle> (p, "ps_hold", "HOLD");
    toggles.add<ParamToggle> (p, "ps_retrig", "RETRIGGER"); toggles.add<ParamToggle> (p, "ps_reverse", "REVERSE");
    toggles.add<ParamToggle> (p, "ps_sync", "DAW SYNC"); toggles.add<ParamToggle> (p, "ps_midiTrig", "MIDI TRIGGER");
    toggles.add<ParamToggle> (p, "ps_vowelSmooth", "SMOOTH VOWELS");
    addAndMakeVisible (main); addAndMakeVisible (toggles); addAndMakeVisible (grid);
    styleTextButton (randomize);
    addAndMakeVisible (randomize);

    pattern = p.phrase.pattern.get();
    auto* pat = &pattern;
    const auto syl = synth::PhoneticArticulator::syllableNames();
    const char* vowels[] { "A", "E", "I", "O", "U" };
    const char* types[] { "NOTE", "REST", "TIE" };
    grid.setLanes ({
        { "Note",     0, true,  [pat] (int s) { return (pat->steps[(size_t) s].note + 24) / 48.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].note = juce::roundToInt (v * 48.0f) - 24; },
                                [pat] (int s) { return juce::String (pat->steps[(size_t) s].note); } },
        { "Type",     3, false, [pat] (int s) { return (float) (int) pat->steps[(size_t) s].type; }, [pat] (int s, float v) { pat->steps[(size_t) s].type = (seq::StepType) (int) v; },
                                [pat, types] (int s) { return juce::String (types[(int) pat->steps[(size_t) s].type]); } },
        { "Syllable", 15, false, [pat] (int s) { return (float) pat->steps[(size_t) s].syllable; }, [pat] (int s, float v) { pat->steps[(size_t) s].syllable = (int) v; },
                                [pat, syl] (int s) { return syl[pat->steps[(size_t) s].syllable]; } },
        { "Vowel",    5, false, [pat] (int s) { return (float) pat->steps[(size_t) s].vowel; }, [pat] (int s, float v) { pat->steps[(size_t) s].vowel = (int) v; },
                                [pat, vowels] (int s) { return juce::String (vowels[juce::jlimit (0, 4, pat->steps[(size_t) s].vowel)]); } },
        { "Gate",     0, false, [pat] (int s) { return pat->steps[(size_t) s].gate; }, [pat] (int s, float v) { pat->steps[(size_t) s].gate = juce::jmax (0.05f, v); } },
        { "Velocity", 0, false, [pat] (int s) { return pat->steps[(size_t) s].velocity; }, [pat] (int s, float v) { pat->steps[(size_t) s].velocity = v; } },
        { "Prob",     0, false, [pat] (int s) { return pat->steps[(size_t) s].probability; }, [pat] (int s, float v) { pat->steps[(size_t) s].probability = v; } },
        { "Ratchet",  4, false, [pat] (int s) { return (float) (pat->steps[(size_t) s].ratchet - 1); }, [pat] (int s, float v) { pat->steps[(size_t) s].ratchet = (int) v + 1; },
                                [pat] (int s) { return "x" + juce::String (pat->steps[(size_t) s].ratchet); } },
        { "Length",   0, false, [pat] (int s) { return (pat->steps[(size_t) s].length - 0.25f) / 3.75f; }, [pat] (int s, float v) { pat->steps[(size_t) s].length = 0.25f + std::round (v * 15.0f) * 0.25f; },
                                [pat] (int s) { return juce::String (pat->steps[(size_t) s].length, 2); } },
        { "Slide",    2, false, [pat] (int s) { return pat->steps[(size_t) s].slide ? 1.0f : 0.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].slide = v > 0.5f; } },
        { "Accent",   2, false, [pat] (int s) { return pat->steps[(size_t) s].accent ? 1.0f : 0.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].accent = v > 0.5f; } },
        { "Skip",     2, false, [pat] (int s) { return pat->steps[(size_t) s].skip ? 1.0f : 0.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].skip = v > 0.5f; } },
        { "Formant",  0, true,  [pat] (int s) { return (pat->steps[(size_t) s].formant + 12.0f) / 24.0f; }, [pat] (int s, float v) { pat->steps[(size_t) s].formant = v * 24.0f - 12.0f; } },
        { "Pan",      0, true,  [pat] (int s) { return (pat->steps[(size_t) s].pan + 1.0f) * 0.5f; }, [pat] (int s, float v) { pat->steps[(size_t) s].pan = v * 2.0f - 1.0f; } } });
    grid.onEdit = [this] { proc.phrase.pattern.publish (pattern); };
    grid.setStepCount ([&p] { return p.params.idx (p.params.h ("ps_steps")); });
    grid.setCurrentStep ([&p] { return p.params.on (p.params.h ("ps_on")) ? p.phrase.currentStep.load() : -1; });

    randomize.onClick = [this]
    {
        juce::Random rnd;
        static const int minorScale[] { 0, 2, 3, 5, 7, 8, 10, 12 };
        for (auto& s : pattern.steps)
        {
            s.note = minorScale[rnd.nextInt (8)] + (rnd.nextFloat() < 0.15f ? -12 : 0);
            s.syllable = rnd.nextInt (15);
            s.vowel = rnd.nextInt (5);
            s.type = rnd.nextFloat() < 0.15f ? seq::StepType::Rest : (rnd.nextFloat() < 0.1f ? seq::StepType::Tie : seq::StepType::Note);
            s.ratchet = rnd.nextFloat() < 0.12f ? 2 : 1;
            s.accent = rnd.nextFloat() < 0.25f;
            s.velocity = 0.6f + 0.35f * rnd.nextFloat();
        }
        proc.phrase.pattern.publish (pattern);
        grid.repaint();
    };
}

void PhrasePage::resized()
{
    auto r = getLocalBounds();
    main.setBounds (r.removeFromTop (130));
    auto row = r.removeFromTop (40);
    randomize.setBounds (row.removeFromRight (140).reduced (4));
    toggles.setBounds (row);
    r.removeFromTop (10);
    grid.setBounds (r);
}

// ============================================================================ FX / MIXER page
FxPage::FxPage (VocyraProcessor& p)
    : proc (p), routing (p, "fx_routing", "FX Routing"), mixRouting (p, "mx_routing", "Module Routing"), dryWet (p, "mx_drywet", "DRY/WET", true)
{
    for (auto* b : { &fxTab, &mixTab })
    {
        b->getProperties().set ("segment", true);
        addAndMakeVisible (b);
    }
    fxTab.setToggleState (true, juce::dontSendNotification);
    fxTab.onClick = [this] { showMixer = false; fxTab.setToggleState (true, juce::dontSendNotification); mixTab.setToggleState (false, juce::dontSendNotification); resized(); repaint(); };
    mixTab.onClick = [this] { showMixer = true; mixTab.setToggleState (true, juce::dontSendNotification); fxTab.setToggleState (false, juce::dontSendNotification); resized(); repaint(); };
    addAndMakeVisible (routing);
    addAndMakeVisible (mixRouting);
    addAndMakeVisible (dryWet);

    for (int s = 0; s < kNumFxSlots; ++s)
    {
        const juce::String pre = "fx" + juce::String (s + 1) + "_";
        auto* sec = slots.add (new Section ("SLOT " + juce::String (s + 1), 3, false, true));
        sec->add<ParamCombo> (p, pre + "type");
        sec->add<ParamToggle> (p, pre + "on", "ON");
        slotKnobs[(size_t) s].add (&sec->knob (p, pre + "mix", "MIX", true));
        for (int k = 1; k <= 4; ++k) slotKnobs[(size_t) s].add (&sec->knob (p, pre + "p" + juce::String (k)));
        addAndMakeVisible (sec);
        auto* ir = irButtons.add (new juce::TextButton ("LOAD IR"));
        styleTextButton (*ir);
        ir->onClick = [this, s]
        {
            chooser = std::make_unique<juce::FileChooser> ("Load impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this, s] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadImpulse (s, fc.getResult()); });
        };
        addChildComponent (ir);
        lastType[(size_t) s] = -1;
    }
    const auto ids = choices::mixChannelIds(), names = choices::mixChannelNames();
    for (int c = 0; c < kNumMixChannels; ++c)
    {
        const juce::String pre = "mx_" + ids[c] + "_";
        auto* st = strips.add (new Section (names[c].toUpperCase(), 2, c < kNumMixChannels - 1, true));
        st->knob (p, pre + "level", "LEVEL", true); st->knob (p, pre + "pan", "PAN");
        st->knob (p, pre + "send", "FX SEND"); st->add<ParamCombo> (p, pre + "out", "Out");
        st->add<ParamToggle> (p, pre + "mute", "MUTE"); st->add<ParamToggle> (p, pre + "solo", "SOLO");
        st->add<ParamToggle> (p, pre + "phase", "PHASE");
        addChildComponent (st);
    }
    startTimerHz (10);
}

void FxPage::timerCallback()
{
    for (int s = 0; s < kNumFxSlots; ++s)
    {
        const int t = proc.params.idx (proc.params.h ("fx" + juce::String (s + 1) + "_type"));
        if (t == lastType[(size_t) s]) continue;
        lastType[(size_t) s] = t;
        const auto names = dsp::fxParamNames (t);
        for (int k = 0; k < 4; ++k)
        {
            slotKnobs[(size_t) s][k + 1]->setTitle (names[k].toUpperCase());
            slotKnobs[(size_t) s][k + 1]->setVisible (! showMixer && names[k] != "-");
        }
        irButtons[s]->setVisible (! showMixer && t == (int) dsp::FxType::Convolution);
    }
}

void FxPage::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().withTrimmedTop (54).toFloat(), 12.0f);
}

void FxPage::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (54).reduced (8, 6);
    auto seg = head.removeFromLeft (260);
    fxTab.setBounds (seg.removeFromLeft (130));
    mixTab.setBounds (seg);
    head.removeFromLeft (30);
    routing.setBounds (head.removeFromLeft (180));
    head.removeFromLeft (20);
    mixRouting.setBounds (head.removeFromLeft (180));
    dryWet.setBounds (head.removeFromRight (90).withTrimmedTop (-6));
    dryWet.setCompact (true);

    r = r.reduced (10, 10);
    for (auto* s : slots) s->setVisible (! showMixer);
    for (auto* s : strips) s->setVisible (showMixer);
    if (! showMixer)
    {
        const int w = r.getWidth() / 4, h = r.getHeight() / 2;
        for (int i = 0; i < slots.size(); ++i)
        {
            auto b = juce::Rectangle<int> (r.getX() + (i % 4) * w, r.getY() + (i / 4) * h, w, h).reduced (6);
            slots[i]->setBounds (b);
            irButtons[i]->setBounds (b.getRight() - 90, b.getY() + 2, 84, 22);
        }
        for (auto& l : lastType) l = -1;   // refresh labels / visibility
        timerCallback();
    }
    else
    {
        for (auto* b : irButtons) b->setVisible (false);
        const int w = r.getWidth() / kNumMixChannels;
        for (auto* s : strips) s->setBounds (r.removeFromLeft (w));
    }
}

// ============================================================================ MATRIX page
MatrixPage::Row::Row (VocyraProcessor& p, int i)
    : index (i), on (p, "mm" + juce::String (i + 1) + "_on", juce::String (i + 1)),
      src (p, "mm" + juce::String (i + 1) + "_src"), dst (p, "mm" + juce::String (i + 1) + "_dst"),
      pol (p, "mm" + juce::String (i + 1) + "_pol"), curve (p, "mm" + juce::String (i + 1) + "_curve"),
      amt (p, "mm" + juce::String (i + 1) + "_amt")
{
    amt.slider.setSliderStyle (juce::Slider::LinearBar);
    amt.slider.getProperties().set ("bipolar", true);
    for (auto* c : std::initializer_list<juce::Component*> { &on, &src, &dst, &pol, &curve, &amt }) addAndMakeVisible (c);
}
void MatrixPage::Row::resized()
{
    auto r = getLocalBounds().reduced (2, 3);
    on.setBounds (r.removeFromLeft (70));
    src.setBounds (r.removeFromLeft (170).reduced (3, 0));
    dst.setBounds (r.removeFromLeft (170).reduced (3, 0));
    amt.setBounds (r.removeFromLeft (170).reduced (6, 4));
    pol.setBounds (r.removeFromLeft (110).reduced (3, 0));
    curve.setBounds (r.removeFromLeft (110).reduced (3, 0));
}
void MatrixPage::Row::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (index % 2 == 0) { g.setColour (juce::Colour (0xffe9e5df)); g.fillRoundedRectangle (r, 4.0f); }
    // activity meter
    auto m = r.removeFromRight (26.0f).reduced (6.0f, 8.0f);
    g.setColour (juce::Colour (0xffd8d2ca)); g.fillRoundedRectangle (m, 2.0f);
    const float a = juce::jlimit (0.0f, 1.0f, std::abs (activity));
    g.setColour (colours::amber.withAlpha (0.3f + 0.7f * a));
    g.fillRoundedRectangle (m.withTrimmedTop (m.getHeight() * (1.0f - a)), 2.0f);
}

MatrixPage::MatrixPage (VocyraProcessor& p) : proc (p), motion (p)
{
    for (int l = 1; l <= kNumLfos; ++l)
    {
        const juce::String pre = "lfo" + juce::String (l) + "_";
        auto* s = sources.add (new Section ("LFO " + juce::String (l), 4, false, true));
        s->knob (p, pre + "rate", "RATE"); s->add<ParamCombo> (p, pre + "shape"); s->add<ParamToggle> (p, pre + "sync", "SYNC");
        s->add<ParamCombo> (p, pre + "syncRate");
        addAndMakeVisible (s);
    }
    for (int e = 1; e <= kNumModEnvs; ++e)
    {
        const juce::String pre = "menv" + juce::String (e) + "_";
        auto* s = sources.add (new Section ("ENV " + juce::String (e), 4, false, true));
        s->knob (p, pre + "attack", "A"); s->knob (p, pre + "decay", "D"); s->knob (p, pre + "sustain", "S"); s->knob (p, pre + "release", "R");
        addAndMakeVisible (s);
    }
    auto* rnd = sources.add (new Section ("RANDOM / STEPS", 4, false, true));
    rnd->knob (p, "rnd_rate", "RATE"); rnd->knob (p, "rnd_smooth", "SMOOTH"); rnd->add<ParamCombo> (p, "mstep_rate"); rnd->knob (p, "mstep_len", "LENGTH");
    addAndMakeVisible (rnd);
    auto* mo = sources.add (new Section ("VOCAL MOTION", 5, false, true));
    mo->add<ParamToggle> (p, "mo_on", "ON"); mo->knob (p, "mo_bars", "BARS"); mo->knob (p, "mo_formant", "FORMANT");
    mo->knob (p, "mo_vibrato", "VIBRATO"); mo->knob (p, "mo_pitch", "PITCH"); mo->add<ParamToggle> (p, "mo_sync", "SYNC");
    mo->knob (p, "mo_artic", "ARTIC"); mo->knob (p, "mo_stereo", "STEREO"); mo->knob (p, "mo_breath", "BREATH"); mo->knob (p, "mo_dyn", "DYNAMICS");
    addAndMakeVisible (mo);
    addAndMakeVisible (motion);

    for (int i = 0; i < kNumModSlots; ++i)
    {
        auto* row = rows.add (new Row (p, i));
        rowHolder.addAndMakeVisible (row);
    }
    viewport.setViewedComponent (&rowHolder, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    startTimerHz (20);
}

void MatrixPage::timerCallback()
{
    for (auto* r : rows)
    {
        const float a = proc.modulation.slotActivity[(size_t) r->index].load();
        if (std::abs (a - r->activity) > 0.01f) { r->activity = a; r->repaint(); }
    }
    motion.repaint();
}

void MatrixPage::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().removeFromLeft (392).toFloat(), 12.0f);
    auto right = getLocalBounds().withTrimmedLeft (404).toFloat();
    drawPanel (g, right, 12.0f);
    g.setColour (colours::textMuted);
    g.setFont (font (11.5f, true, 0.1f));
    auto h = right.reduced (14.0f, 10.0f).removeFromTop (18.0f);
    for (auto [label, w] : std::initializer_list<std::pair<const char*, float>> { { "#", 70 }, { "SOURCE", 170 }, { "DESTINATION", 170 }, { "AMOUNT", 170 }, { "POLARITY", 110 }, { "CURVE", 110 } })
        g.drawText (label, h.removeFromLeft (w).withTrimmedLeft (6), juce::Justification::centredLeft);
}

void MatrixPage::resized()
{
    auto r = getLocalBounds();
    auto left = r.removeFromLeft (392).reduced (6, 8);
    for (int i = 0; i < kNumLfos; ++i) sources[i]->setBounds (left.removeFromTop (64));
    for (int e = 0; e < kNumModEnvs; ++e) sources[kNumLfos + e]->setBounds (left.removeFromTop (64));
    sources[kNumLfos + kNumModEnvs]->setBounds (left.removeFromTop (64));
    left.removeFromTop (4);
    motion.setBounds (left.removeFromBottom (left.getHeight() / 2).reduced (8, 2));
    sources[kNumLfos + kNumModEnvs + 1]->setBounds (left);

    auto right = r.withTrimmedLeft (12).reduced (10, 10);
    right.removeFromTop (22);
    viewport.setBounds (right);
    rowHolder.setSize (right.getWidth() - 10, kNumModSlots * 40);
    for (auto* row : rows) row->setBounds (0, row->index * 40, rowHolder.getWidth(), 40);
}

void MatrixPage::MotionEditor::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xffe6e1da));
    g.fillRoundedRectangle (r, 6.0f);
    auto tabs = r.removeFromTop (20.0f);
    for (int c = 0; c < kNumMotionCurves; ++c)
    {
        auto t = tabs.removeFromLeft (r.getWidth() / 4.0f).reduced (2.0f, 2.0f);
        g.setColour (c == curve ? colours::dark : juce::Colours::transparentBlack);
        g.fillRoundedRectangle (t, 4.0f);
        g.setColour (c == curve ? colours::darkText : colours::textMuted);
        g.setFont (font (10.5f, true, 0.08f));
        g.drawText ("MOTION " + juce::String (c + 1), t, juce::Justification::centred);
    }
    auto area = r.reduced (6.0f, 4.0f);
    juce::Path p;
    for (int i = 0; i <= 120; ++i)
    {
        const float x = (float) i / 120.0f;
        const auto pt = juce::Point<float> (area.getX() + x * area.getWidth(), area.getBottom() - curves.eval (curve, x) * area.getHeight());
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    g.setColour (colours::amber);
    g.strokePath (p, juce::PathStrokeType (2.0f));
    for (int i = 0; i < curves.count[(size_t) curve]; ++i)
    {
        const auto& pt = curves.pts[(size_t) curve][(size_t) i];
        g.setColour (juce::Colours::white);
        g.fillEllipse (area.getX() + pt.x * area.getWidth() - 4.0f, area.getBottom() - pt.y * area.getHeight() - 4.0f, 8.0f, 8.0f);
    }
    const float ph = proc.modulation.motionPhase.load();
    g.setColour (colours::dark.withAlpha (0.6f));
    g.drawVerticalLine ((int) (area.getX() + ph * area.getWidth()), area.getY(), area.getBottom());
}

void MatrixPage::MotionEditor::mouseDown (const juce::MouseEvent& e)
{
    if (e.position.y < 20.0f) { curve = juce::jlimit (0, 3, (int) (e.position.x / (getWidth() / 4.0f))); repaint(); return; }
    auto area = getLocalBounds().toFloat().withTrimmedTop (20.0f).reduced (6.0f, 4.0f);
    const float x = (e.position.x - area.getX()) / area.getWidth(), y = (area.getBottom() - e.position.y) / area.getHeight();
    auto& pts = curves.pts[(size_t) curve];
    auto& n = curves.count[(size_t) curve];
    dragPoint = -1;
    for (int i = 0; i < n; ++i) if (std::abs (pts[(size_t) i].x - x) < 0.03f) dragPoint = i;
    if (e.mods.isPopupMenu() && dragPoint >= 0 && n > 2)
    {
        for (int i = dragPoint; i < n - 1; ++i) pts[(size_t) i] = pts[(size_t) i + 1];
        --n; dragPoint = -1;
    }
    else if (dragPoint < 0 && n < 16)
    {
        int pos = n;
        for (int i = 0; i < n; ++i) if (pts[(size_t) i].x > x) { pos = i; break; }
        for (int i = n; i > pos; --i) pts[(size_t) i] = pts[(size_t) i - 1];
        pts[(size_t) pos] = { juce::jlimit (0.0f, 1.0f, x), juce::jlimit (0.0f, 1.0f, y) };
        ++n; dragPoint = pos;
    }
    proc.modulation.motion.publish (curves);
    repaint();
}

void MatrixPage::MotionEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragPoint < 0) return;
    auto area = getLocalBounds().toFloat().withTrimmedTop (20.0f).reduced (6.0f, 4.0f);
    auto& pts = curves.pts[(size_t) curve];
    const int n = curves.count[(size_t) curve];
    const float lo = dragPoint > 0 ? pts[(size_t) dragPoint - 1].x + 0.005f : 0.0f;
    const float hi = dragPoint < n - 1 ? pts[(size_t) dragPoint + 1].x - 0.005f : 1.0f;
    pts[(size_t) dragPoint] = { juce::jlimit (lo, hi, (e.position.x - area.getX()) / area.getWidth()),
                                juce::jlimit (0.0f, 1.0f, (area.getBottom() - e.position.y) / area.getHeight()) };
    proc.modulation.motion.publish (curves);
    repaint();
}
}
