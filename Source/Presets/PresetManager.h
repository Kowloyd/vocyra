#pragma once

#include "../Core/Common.h"

namespace vocyra
{
struct PresetInfo
{
    juce::String name, category, author;
    bool factory = true;
    int  factoryIndex = -1;
    juce::File file;              // user presets
    juce::String key() const { return (factory ? "F:" : "U:") + category + "/" + name; }
};

struct FactoryPreset
{
    const char* name;
    const char* category;
    std::vector<std::pair<const char*, float>> values;   // parameter id -> real-world value
};

const std::vector<FactoryPreset>& factoryPresets();
juce::StringArray presetCategories();

/**
    Preset browser backend: factory bank (compiled in), user bank on disk,
    favourites, search, import/export, versioned format with migration.
*/
class PresetManager : public juce::ChangeBroadcaster
{
public:
    using GetState = std::function<juce::ValueTree()>;
    using SetState = std::function<void (const juce::ValueTree&)>;
    using ResetToInit = std::function<void()>;
    using SetParam = std::function<void (const juce::String&, float)>;

    PresetManager (GetState g, SetState s, ResetToInit r, SetParam p);

    static juce::File userDirectory();
    static constexpr const char* extension = ".vocyrapreset";

    void refresh();
    const juce::Array<PresetInfo>& all() const noexcept { return presets; }
    juce::Array<int> filter (const juce::String& search, const juce::String& category, bool favouritesOnly) const;

    bool load (int index);
    void next (int delta);
    void random();
    bool save (const juce::String& name, const juce::String& category);   // Save / Save As
    bool rename (int index, const juce::String& newName);
    bool remove (int index);
    bool importFile (const juce::File& f);
    bool exportCurrent (const juce::File& f, const juce::String& name);

    bool isFavourite (int index) const;
    void toggleFavourite (int index);

    int currentIndex() const noexcept { return current; }
    void setCurrentIndex (int i) { current = juce::jlimit (0, juce::jmax (0, presets.size() - 1), i); sendChangeMessage(); }   // after a cancelled preview
    juce::String currentName() const;
    juce::String lastWarning;          // e.g. missing sample assets

    static void migrate (juce::ValueTree& state);   // upgrade older preset versions in place
    static void stripSessionData (juce::ValueTree& state);   // remove note-editor take + UI state

private:
    juce::ValueTree wrap (const juce::String& name, const juce::String& category) const;
    void loadFavourites();
    void saveFavourites() const;
    void checkAssets (const juce::ValueTree& state);

    GetState getState; SetState setState; ResetToInit resetInit; SetParam setParam;
    juce::Array<PresetInfo> presets;
    juce::StringArray favourites;
    int current = 0;
    juce::Random rng;
};
}
