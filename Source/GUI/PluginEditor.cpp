#include "PluginEditor.h"

#if VOCYRA_HAS_LOGO
 #include "BinaryData.h"
#endif

namespace vocyra
{
namespace ui
{
// ============================================================================ Logo
Logo::Logo()
{
   #if VOCYRA_HAS_LOGO
    // The supplied logo is used as-is: vector (SVG) preferred so it stays sharp at every GUI scale.
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        int size = 0;
        if (const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
        {
            const juce::String name (BinaryData::originalFilenames[i]);
            if (name.startsWithIgnoreCase ("logo"))
            {
                drawable = juce::Drawable::createFromImageData (data, (size_t) size);
                if (name.endsWithIgnoreCase (".svg")) break;
            }
        }
    }
   #endif
    setInterceptsMouseClicks (false, false);
}

void Logo::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (drawable != nullptr)
    {
        // preserve original proportions, never stretch
        drawable->drawWithin (g, r, juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid | juce::RectanglePlacement::onlyReduceInSize, 1.0f);
        return;
    }
    // Placeholder wordmark until the original logo file is placed in Resources/
    g.setColour (colours::text);
    g.setFont (font (38.0f, false, 0.42f));
    g.drawText ("VOCYRA", r.removeFromTop (r.getHeight() * 0.68f), juce::Justification::bottomLeft);
    g.setFont (font (11.5f, false, 0.2f));
    g.setColour (colours::text.withAlpha (0.85f));
    g.drawText ("ADVANCED VOCAL SYNTHESIS SYSTEM", r.translated (2.0f, 2.0f), juce::Justification::topLeft);
}

// ============================================================================ PresetBar
PresetBar::PresetBar (VocyraProcessor& p, std::function<void()> openBrowser, std::function<void()> openSettings)
    : proc (p), browse (std::move (openBrowser))
{
    for (auto* b : { &prev, &next, &folder, &save, &shuffle, &gear }) addAndMakeVisible (b);
    prev.onClick = [this] { proc.presets->next (-1); };
    next.onClick = [this] { proc.presets->next (1); };
    folder.onClick = [this] { if (browse) browse(); };
    shuffle.onClick = [this] { proc.presets->random(); };
    gear.onClick = std::move (openSettings);
    save.onClick = [this] { if (browse) browse(); };   // Save / Save As live in the browser
    proc.presets->addChangeListener (this);
    setTooltip ("Click the name to open the preset browser");
}

PresetBar::~PresetBar() { proc.presets->removeChangeListener (this); }

void PresetBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawSoftShadow (g, r, 9.0f, 0.5f);
    g.setColour (colours::dark);
    g.fillRoundedRectangle (r, 9.0f);
    g.setColour (colours::darkEdge);
    g.drawVerticalLine (next.getRight() + 6, r.getY() + 7, r.getBottom() - 7);
    g.setColour (colours::darkText);
    g.setFont (font (15.0f, false, 0.02f));
    g.drawFittedText (proc.presets->currentName(), nameArea, juce::Justification::centred, 1, 0.9f);
}

void PresetBar::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    prev.setBounds (r.removeFromLeft (28));
    next.setBounds (r.removeFromLeft (28));
    r.removeFromLeft (12);
    gear.setBounds (r.removeFromRight (34));
    shuffle.setBounds (r.removeFromRight (36));
    save.setBounds (r.removeFromRight (36));
    folder.setBounds (r.removeFromRight (36));
    nameArea = r;
}

void PresetBar::mouseUp (const juce::MouseEvent& e)
{
    if (nameArea.contains (e.getPosition()) && browse) browse();
}

// ============================================================================ TabBar
TabBar::TabBar (VocyraProcessor& p, std::function<void (int)> onSelect) : proc (p), power (p), select (std::move (onSelect))
{
    addAndMakeVisible (power);
    startTimerHz (4);
}

juce::Rectangle<int> TabBar::tabBounds (int i) const
{
    auto r = getLocalBounds().withTrimmedLeft (90).withTrimmedRight (20);
    const int w = r.getWidth() / names().size();
    return r.withX (r.getX() + i * w).withWidth (w);
}

void TabBar::paint (juce::Graphics& g)
{
    const auto n = names();
    for (int i = 0; i < n.size(); ++i)
    {
        auto b = tabBounds (i);
        g.setFont (tabFont().withHeight (16.5f));
        g.setColour (i == current ? colours::text : colours::text.withAlpha (0.82f));
        g.drawText (n[i], b, juce::Justification::centred);
        const int tw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), n[i]);
        if (i == current)
        {
            g.setColour (colours::dark);
            g.fillRoundedRectangle ((float) b.getCentreX() - (float) tw * 0.55f, (float) b.getBottom() - 4.0f, (float) tw * 1.1f, 3.0f, 1.5f);
        }
        // indicator dot: EDITOR has a take / is armed, other modules: engine active
        bool dot = false;
        if (n[i] == "EDITOR") dot = proc.noteEditor.hasAudio() || proc.noteEditor.isArmed();
        if (dot)
        {
            g.setColour (proc.noteEditor.isArmed() ? colours::amber : colours::dark);
            g.fillEllipse ((float) b.getCentreX() + (float) tw * 0.5f + 4.0f, (float) b.getCentreY() - 9.0f, 6.0f, 6.0f);
        }
    }
}

void TabBar::resized() { power.setBounds (22, (getHeight() - 46) / 2, 46, 46); }

void TabBar::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < names().size(); ++i)
        if (tabBounds (i).contains (e.getPosition())) { current = i; repaint(); if (select) select (i); }
}

// ============================================================================ BottomBar
BottomBar::BottomBar (VocyraProcessor& p)
    : mode (p, "mode", choices::modes(), true), poly (p, "poly", {}, true), vowel (p, "vowelSet", {}, true),
      glide (p, "glide", {}, true), xy (p, "xyX", "xyY")
{
    for (auto* c : std::initializer_list<juce::Component*> { &mode, &poly, &vowel, &glide, &xy }) addAndMakeVisible (c);
    mode.setTooltip ("Process = vocal effect, Synth = MIDI instrument, Hybrid = both at once");
    glide.slider.setTooltip ("Glide / portamento time");
}

void BottomBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (colours::dark);
    g.fillRect (r.withTrimmedTop (14.0f));
    g.fillRoundedRectangle (r, 16.0f);
    g.setColour (colours::darkTextDim);
    g.setFont (font (14.5f, false, 0.16f));
    const int cy = getHeight() / 2;
    g.drawText ("MODE", 40, cy - 12, 70, 24, juce::Justification::centredLeft);
    g.drawText ("POLY", 410, cy - 12, 60, 24, juce::Justification::centredLeft);
    g.drawText ("GLIDE", 556, cy - 12, 70, 24, juce::Justification::centredLeft);
    g.drawText ("VOWEL", 760, cy - 12, 80, 24, juce::Justification::centredLeft);
    g.setColour (colours::darkEdge);
    for (int x : { 392, 742, 988 }) g.drawVerticalLine (x, (float) cy - 26.0f, (float) cy + 26.0f);
}

void BottomBar::resized()
{
    const int cy = getHeight() / 2;
    mode.setBounds (104, cy - 19, 270, 38);
    poly.setBounds (464, cy - 19, 72, 38);
    glide.setBounds (612, cy - 14, 112, 28);
    vowel.setBounds (840, cy - 19, 135, 38);
    xy.setBounds (getWidth() - 200, 8, 186, getHeight() - 16);
}

// ============================================================================ PresetBrowser
PresetBrowser::PresetBrowser (VocyraProcessor& p) : proc (p)
{
    search.setTextToShowWhenEmpty ("Search presets", colours::textFaint);
    search.onTextChange = [this] { refilter(); };
    search.setFont (font (15.0f));
    addAndMakeVisible (search);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (list);

    juce::StringArray cats { "All" };
    cats.addArray (presetCategories());
    cats.add ("User");
    for (auto& c : cats)
    {
        auto* b = catButtons.add (new juce::TextButton (c));
        b->getProperties().set ("bold", false);
        b->setClickingTogglesState (false);
        b->onClick = [this, c] { category = c; for (auto* x : catButtons) x->setToggleState (x->getButtonText() == c, juce::dontSendNotification); refilter(); };
        addAndMakeVisible (b);
    }
    catButtons[0]->setToggleState (true, juce::dontSendNotification);
    favOnly.setClickingTogglesState (true);
    favOnly.onClick = [this] { refilter(); };

    for (auto* b : { &favOnly, &saveBtn, &saveAsBtn, &renameBtn, &deleteBtn, &importBtn, &exportBtn, &favBtn, &closeBtn }) addAndMakeVisible (b);
    closeBtn.onClick = [this] { closeBrowser(); };
    for (auto* b : { &loadBtn, &previewTgl, &auditionTgl }) addAndMakeVisible (b);
    for (auto* b : { &previewTgl, &auditionTgl }) { b->setClickingTogglesState (true); b->setToggleState (true, juce::dontSendNotification); b->getProperties().set ("bold", false); }
    previewTgl.setTooltip ("Single click previews a preset; Close reverts unless you press Load");
    auditionTgl.setTooltip ("Play a short chord when previewing (Synth / Hybrid presets)");
    loadBtn.onClick = [this] { if (const int i = selectedPreset(); i >= 0) { proc.presets->load (i); commit(); list.repaint(); } };
    saveBtn.onClick = [this] { commit(); saveAs (false); };
    saveAsBtn.onClick = [this] { commit(); saveAs (true); };
    favBtn.onClick = [this] { if (const int i = selectedPreset(); i >= 0) proc.presets->toggleFavourite (i); };
    deleteBtn.onClick = [this]
    {
        const int i = selectedPreset();
        if (i < 0 || proc.presets->all()[i].factory) return;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete preset",
            "Move \"" + proc.presets->all()[i].name + "\" to the trash?", "Delete", "Cancel", this,
            juce::ModalCallbackFunction::create ([this, i] (int r) { if (r == 1) proc.presets->remove (i); }));
    };
    renameBtn.onClick = [this]
    {
        const int i = selectedPreset();
        if (i < 0 || proc.presets->all()[i].factory) return;
        prompt = std::make_unique<juce::AlertWindow> ("Rename preset", "New name:", juce::MessageBoxIconType::NoIcon, this);
        prompt->addTextEditor ("name", proc.presets->all()[i].name);
        prompt->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        prompt->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        prompt->enterModalState (true, juce::ModalCallbackFunction::create ([this, i] (int r)
        {
            if (r == 1) proc.presets->rename (i, prompt->getTextEditorContents ("name"));
            prompt.reset();
        }), false);
    };
    importBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import preset", juce::File(), juce::String ("*") + PresetManager::extension);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.presets->importFile (fc.getResult()); });
    };
    exportBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export preset", juce::File(), juce::String ("*") + PresetManager::extension);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) proc.presets->exportCurrent (fc.getResult(), fc.getResult().getFileNameWithoutExtension()); });
    };
    proc.presets->addChangeListener (this);
    refilter();
}

PresetBrowser::~PresetBrowser() { proc.presets->removeChangeListener (this); }

void PresetBrowser::open()
{
    snapshot = proc.getFullState();
    PresetManager::stripSessionData (snapshot);   // reverting a preview must not touch the note-editor take
    snapshotIndex = proc.presets->currentIndex();
    previewing = false;
    refilter();
    setVisible (true);
    toFront (true);
    search.grabKeyboardFocus();
}

void PresetBrowser::commit()
{
    previewing = false;
    snapshot = proc.getFullState();
    PresetManager::stripSessionData (snapshot);
    snapshotIndex = proc.presets->currentIndex();
}

void PresetBrowser::closeBrowser()
{
    if (previewing && snapshot.isValid())
    {
        proc.applyFullState (snapshot);          // cancel the preview: back to the sound before the browser opened
        proc.presets->setCurrentIndex (snapshotIndex);
    }
    previewing = false;
    setVisible (false);
}

void PresetBrowser::saveAs (bool forceDialog)
{
    const auto& all = proc.presets->all();
    const int cur = proc.presets->currentIndex();
    if (! forceDialog && juce::isPositiveAndBelow (cur, all.size()) && ! all[cur].factory)
    {
        proc.presets->save (all[cur].name, all[cur].category);
        return;
    }
    prompt = std::make_unique<juce::AlertWindow> ("Save preset", "Name and category:", juce::MessageBoxIconType::NoIcon, this);
    prompt->addTextEditor ("name", proc.presets->currentName() + (juce::isPositiveAndBelow (cur, all.size()) && all[cur].factory ? " (User)" : ""));
    juce::StringArray cats = presetCategories(); cats.insert (0, "User");
    prompt->addComboBox ("cat", cats);
    prompt->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    prompt->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    prompt->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int r)
    {
        if (r == 1)
            if (auto* cb = prompt->getComboBoxComponent ("cat"))
                proc.presets->save (prompt->getTextEditorContents ("name"), cb->getText());
        prompt.reset();
    }), false);
}

int PresetBrowser::selectedPreset() const
{
    const int row = list.getSelectedRow();
    return juce::isPositiveAndBelow (row, filtered.size()) ? filtered[row] : -1;
}

void PresetBrowser::refilter()
{
    filtered = proc.presets->filter (search.getText(), category, favOnly.getToggleState());
    list.updateContent();
    list.repaint();
}

juce::Rectangle<int> PresetBrowser::panelBounds() const { return getLocalBounds().withSizeKeepingCentre (820, 600); }

void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.35f));
    auto p = panelBounds().toFloat();
    drawPanel (g, p, 14.0f);
    drawSection (g, "PRESETS", panelBounds().reduced (24, 18));
    if (proc.presets->lastWarning.isNotEmpty())
    {
        g.setColour (juce::Colour (0xffb5532a));
        g.setFont (font (12.5f));
        // below the PREVIEW / AUDITION toggles (left column), so it never covers the buttons
        const auto area = juce::Rectangle<int> (auditionTgl.getX(), auditionTgl.getBottom() + 6, auditionTgl.getWidth(),
                                                panelBounds().getBottom() - 18 - auditionTgl.getBottom() - 6);
        g.drawFittedText (proc.presets->lastWarning, area, juce::Justification::topLeft, 6);
    }
}

void PresetBrowser::resized()
{
    auto r = panelBounds().reduced (24, 18);
    auto head = r.removeFromTop (34);
    head.removeFromLeft (130);
    closeBtn.setBounds (head.removeFromRight (90));
    head.removeFromRight (10);
    favOnly.setBounds (head.removeFromRight (120));
    head.removeFromRight (10);
    search.setBounds (head);
    r.removeFromTop (12);
    auto cats = r.removeFromLeft (200);
    for (auto* b : catButtons) b->setBounds (cats.removeFromTop (34).reduced (0, 2));
    cats.removeFromTop (10);
    previewTgl.setBounds (cats.removeFromTop (34).reduced (0, 2));
    auditionTgl.setBounds (cats.removeFromTop (34).reduced (0, 2));
    r.removeFromLeft (14);
    auto row2 = r.removeFromBottom (36);
    auto row1 = r.removeFromBottom (38);
    const int bw = row1.getWidth() / 4;
    for (auto* b : { &loadBtn, &saveBtn, &saveAsBtn, &renameBtn }) b->setBounds (row1.removeFromLeft (bw).reduced (3, 2));
    for (auto* b : { &deleteBtn, &favBtn, &importBtn, &exportBtn }) b->setBounds (row2.removeFromLeft (bw).reduced (3, 2));
    r.removeFromBottom (8);
    list.setBounds (r);
}

void PresetBrowser::mouseUp (const juce::MouseEvent& e)
{
    if (! panelBounds().contains (e.getPosition())) closeBrowser();
}

void PresetBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel)
{
    if (! juce::isPositiveAndBelow (row, filtered.size())) return;
    const int idx = filtered[row];
    const auto& p = proc.presets->all()[idx];
    if (sel) { g.setColour (colours::amber.withAlpha (0.25f)); g.fillRoundedRectangle (0, 1, (float) w, (float) h - 2, 5.0f); }
    if (idx == proc.presets->currentIndex()) { g.setColour (colours::amber); g.fillRoundedRectangle (2, 6, 3, (float) h - 12, 1.5f); }
    g.setColour (colours::text);
    g.setFont (font (15.0f, idx == proc.presets->currentIndex()));
    g.drawText (p.name, 14, 0, w - 260, h, juce::Justification::centredLeft);
    g.setColour (colours::textMuted);
    g.setFont (font (12.5f));
    g.drawText (p.category + (p.factory ? "" : "  -  user"), w - 250, 0, 210, h, juce::Justification::centredRight);
    if (proc.presets->isFavourite (idx))
    {
        g.setColour (colours::amber);
        g.fillPath (icon ("star", { (float) w - 30.0f, (float) h * 0.5f - 8.0f, 16.0f, 16.0f }));
    }
}

void PresetBrowser::returnKeyPressed (int row)
{
    if (juce::isPositiveAndBelow (row, filtered.size())) { proc.presets->load (filtered[row]); commit(); }
    list.repaint();
}

void PresetBrowser::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (! previewTgl.getToggleState() || ! juce::isPositiveAndBelow (row, filtered.size())) return;
    proc.presets->load (filtered[row]);
    previewing = true;
    if (auditionTgl.getToggleState()) proc.requestAudition();
    list.repaint();
    repaint();
}

void PresetBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, filtered.size())) { proc.presets->load (filtered[row]); commit(); }
    list.repaint();
    repaint();
}

// ============================================================================ MainView
MainView::MainView (VocyraProcessor& p, std::function<void (float)> scale)
    : proc (p), setScale (std::move (scale)),
      presetBar (p, [this] { browser.open(); }, [this] { showSettings(); }),
      master (p, "master", "", true, "Master output level"),
      meter (p),
      tabs (p, [this] (int i) { showPage (i); }),
      bottom (p),
      voicePage (p), vocoderPage (p), synthPage (p), harmonyPage (p), arpPage (p), phrasePage (p), editorPage (p), fxPage (p), matrixPage (p),
      browser (p)
{
    master.setShowText (false);
    for (auto* c : std::initializer_list<juce::Component*> { &logo, &presetBar, &master, &meter, &tabs, &bottom }) addAndMakeVisible (c);
    pages = { &voicePage, &vocoderPage, &synthPage, &harmonyPage, &arpPage, &phrasePage, &editorPage, &fxPage, &matrixPage };
    for (auto* pg : pages) addChildComponent (pg);
    addChildComponent (browser);
    showPage (0);
}

void MainView::showPage (int i)
{
    current = juce::jlimit (0, (int) pages.size() - 1, i);
    for (int k = 0; k < (int) pages.size(); ++k) pages[(size_t) k]->setVisible (k == current);
    tabs.setCurrent (current);
}

void MainView::showSettings()
{
    juce::PopupMenu m, size, cpu, bend, voiceMode;
    const float cur = proc.uiScale.load();
    for (int s : { 50, 75, 100, 125, 150 }) size.addItem (100 + s, juce::String (s) + " %", true, std::abs (cur * 100.0f - (float) s) < 1.0f);
    const int cpuIdx = proc.params.idx (proc.params.h ("cpu"));
    for (int i = 0; i < 3; ++i) cpu.addItem (300 + i, choices::cpuBudget()[i], true, cpuIdx == i);
    const int vm = proc.params.idx (proc.params.h ("voiceMode"));
    for (int i = 0; i < 3; ++i) voiceMode.addItem (400 + i, choices::voiceModes()[i], true, vm == i);
    const int br = proc.params.idx (proc.params.h ("bendRange"));
    for (int s : { 2, 7, 12, 24, 48 }) bend.addItem (500 + s, juce::String (s) + " semitones", true, br == s);
    m.addSectionHeader ("VOCYRA " + juce::String (JucePlugin_VersionString));
    m.addSubMenu ("GUI Size", size);
    m.addSubMenu ("CPU Budget (voice allocation)", cpu);
    m.addSubMenu ("Voice Mode", voiceMode);
    m.addSubMenu ("Pitch Bend Range", bend);
    m.addItem (600, "MPE", true, proc.params.on (proc.params.h ("mpe")));
    m.addItem (601, "Legato", true, proc.params.on (proc.params.h ("legato")));
    m.addSeparator();
    m.addItem (700, "Load Granular / Spectral Sample...");
    m.addItem (701, "Clear all MIDI CC mappings");
    m.addSeparator();
    m.addItem (800, "Latency: " + juce::String (proc.getLatencySamples()) + " samples (Process/Hybrid PSOLA)", false);
    m.addItem (801, "Effective polyphony: " + juce::String (proc.effectivePoly.load()), false);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBar), [this] (int r)
    {
        auto setParam = [this] (const char* id, float v) { if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        if (r >= 150 && r <= 250) { if (setScale) setScale ((float) (r - 100) / 100.0f); }
        else if (r >= 300 && r < 303) setParam ("cpu", (float) (r - 300));
        else if (r >= 400 && r < 403) setParam ("voiceMode", (float) (r - 400));
        else if (r >= 500 && r <= 548) setParam ("bendRange", (float) (r - 500));
        else if (r == 600) setParam ("mpe", proc.params.on (proc.params.h ("mpe")) ? 0.0f : 1.0f);
        else if (r == 601) setParam ("legato", proc.params.on (proc.params.h ("legato")) ? 0.0f : 1.0f);
        else if (r == 700)
        {
            chooser = std::make_unique<juce::FileChooser> ("Load vocal sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadSample (fc.getResult()); });
        }
        else if (r == 701) proc.midiLearn.load (juce::ValueTree (ids::midiMap));
    });
}

void MainView::paint (juce::Graphics& g)
{
    // warm background with a subtle top-light
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffebe8e4), 0, 0, juce::Colour (0xffe1ddd7), 0, (float) getHeight(), false));
    g.fillAll();
    // header divider
    g.setColour (colours::gridStrong.withAlpha (0.7f));
    g.drawHorizontalLine (78, 820.0f, (float) getWidth() - 20.0f);
    // MASTER label + dark meter housing
    g.setColour (colours::text);
    g.setFont (font (15.0f, true, 0.12f));
    g.drawText ("MASTER", 780, 22, 88, 26, juce::Justification::centredRight);
    auto housing = juce::Rectangle<float> (885.0f, 14.0f, 296.0f, 56.0f);
    drawSoftShadow (g, housing, 12.0f, 0.5f);
    g.setColour (colours::dark);
    g.fillRoundedRectangle (housing, 12.0f);
}

void MainView::resized()
{
    logo.setBounds (40, 14, 310, 60);
    presetBar.setBounds (366, 24, 416, 40);
    master.setBounds (878, 8, 70, 70);
    meter.setBounds (958, 20, 212, 46);
    tabs.setBounds (0, 82, getWidth(), 50);
    const juce::Rectangle<int> pageArea (15, 140, getWidth() - 30, 592);
    for (auto* pg : pages) pg->setBounds (pageArea);
    bottom.setBounds (0, 744, getWidth(), getHeight() - 744);
    browser.setBounds (getLocalBounds());
}
}

// ============================================================================ Editor
VocyraEditor::VocyraEditor (VocyraProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
    view = std::make_unique<ui::MainView> (p, [this] (float s)
    {
        setSize (juce::roundToInt (ui::kBaseWidth * s), juce::roundToInt (ui::kBaseHeight * s));
    });
    view->setBounds (0, 0, ui::kBaseWidth, ui::kBaseHeight);
    addAndMakeVisible (*view);

    setResizable (true, true);
    setResizeLimits (ui::kBaseWidth / 2, ui::kBaseHeight / 2, ui::kBaseWidth * 3 / 2, ui::kBaseHeight * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) ui::kBaseWidth / (double) ui::kBaseHeight);
    const float s = juce::jlimit (0.5f, 1.5f, proc.uiScale.load());
    setSize (juce::roundToInt (ui::kBaseWidth * s), juce::roundToInt (ui::kBaseHeight * s));
}

VocyraEditor::~VocyraEditor()
{
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void VocyraEditor::paint (juce::Graphics& g) { g.fillAll (ui::colours::background); }

void VocyraEditor::resized()
{
    const float s = (float) getWidth() / (float) ui::kBaseWidth;
    view->setTransform (juce::AffineTransform::scale (s));
    proc.uiScale.store (s);
}
}
