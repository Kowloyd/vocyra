#pragma once

#include "Pages.h"

namespace vocyra
{
namespace ui
{
class Logo : public juce::Component
{
public:
    Logo();
    void paint (juce::Graphics&) override;
private:
    std::unique_ptr<juce::Drawable> drawable;   // the user's original logo (Resources/logo.svg or logo.png)
};

class PresetBrowser;

class PresetBar : public juce::Component, public juce::SettableTooltipClient, private juce::ChangeListener
{
public:
    PresetBar (VocyraProcessor& p, std::function<void()> openBrowser, std::function<void()> openSettings);
    ~PresetBar() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    VocyraProcessor& proc;
    IconButton prev { "prev", "Previous preset" }, next { "next", "Next preset" }, folder { "folder", "Preset browser" },
               save { "save", "Save preset" }, shuffle { "shuffle", "Random preset" }, gear { "gear", "Settings" };
    std::function<void()> browse;
    juce::Rectangle<int> nameArea;
};

class TabBar : public juce::Component, private juce::Timer
{
public:
    TabBar (VocyraProcessor& p, std::function<void (int)> onSelect);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void setCurrent (int i) { current = i; repaint(); }
    static juce::StringArray names() { return { "VOICE", "VOCODER", "SYNTH", "HARMONY", "ARP", "PHRASE", "EDITOR", "FX", "MATRIX" }; }
private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<int> tabBounds (int i) const;
    VocyraProcessor& proc;
    PowerButton power;
    std::function<void (int)> select;
    int current = 0;
};

class BottomBar : public juce::Component
{
public:
    explicit BottomBar (VocyraProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    SegmentedChoice mode;
    ParamCombo poly, vowel;
    ParamSlider glide;
    XYPad xy;
};

class PresetBrowser : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener
{
public:
    explicit PresetBrowser (VocyraProcessor& p);
    ~PresetBrowser() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void open();
    void saveAs (bool forceDialog);
private:
    int getNumRows() override { return filtered.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refilter(); }
    void refilter();
    juce::Rectangle<int> panelBounds() const;
    int selectedPreset() const;

    VocyraProcessor& proc;
    juce::TextEditor search;
    juce::ListBox list { "presets", this };
    juce::OwnedArray<juce::TextButton> catButtons;
    juce::TextButton favOnly { "FAVOURITES" }, saveBtn { "SAVE" }, saveAsBtn { "SAVE AS" }, renameBtn { "RENAME" }, deleteBtn { "DELETE" },
                     importBtn { "IMPORT" }, exportBtn { "EXPORT" }, favBtn { "FAVOURITE" }, closeBtn { "CLOSE" },
                     loadBtn { "LOAD" }, previewTgl { "PREVIEW" }, auditionTgl { "AUDITION" };
    // preview: single click auditions a preset; CLOSE / click outside reverts unless it was loaded
    juce::ValueTree snapshot;
    int snapshotIndex = 0;
    bool previewing = false;
    void commit();
    void closeBrowser();
    juce::String category = "All";
    juce::Array<int> filtered;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> prompt;
};

/** Fixed 1200 x 850 design surface; the editor scales it uniformly (50 - 150 %). */
class MainView : public juce::Component
{
public:
    explicit MainView (VocyraProcessor& p, std::function<void (float)> setScale);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void showPage (int i);
    void showSettings();

    VocyraProcessor& proc;
    std::function<void (float)> setScale;
    Logo logo;
    PresetBar presetBar;
    Knob master;
    MeterBridge meter;
    TabBar tabs;
    BottomBar bottom;
    VoicePage voicePage;
    VocoderPage vocoderPage;
    SynthPage synthPage;
    HarmonyPage harmonyPage;
    ArpPage arpPage;
    PhrasePage phrasePage;
    NoteEditorPage editorPage;
    FxPage fxPage;
    MatrixPage matrixPage;
    PresetBrowser browser;
    std::array<juce::Component*, 9> pages {};
    int current = 0;
    std::unique_ptr<juce::FileChooser> chooser;
};
}

class VocyraEditor : public juce::AudioProcessorEditor
{
public:
    explicit VocyraEditor (VocyraProcessor&);
    ~VocyraEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    VocyraProcessor& proc;
    ui::VocyraLookAndFeel lnf;
    std::unique_ptr<ui::MainView> view;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocyraEditor)
};
}
