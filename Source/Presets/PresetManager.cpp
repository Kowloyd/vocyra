#include "PresetManager.h"

namespace vocyra
{
PresetManager::PresetManager (GetState g, SetState s, ResetToInit r, SetParam p)
    : getState (std::move (g)), setState (std::move (s)), resetInit (std::move (r)), setParam (std::move (p))
{
    loadFavourites();
    refresh();
}

juce::File PresetManager::userDirectory()
{
    auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("VOCYRA").getChildFile ("User Presets");
    d.createDirectory();
    return d;
}

void PresetManager::refresh()
{
    presets.clearQuick();
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i)
    {
        PresetInfo p;
        p.name = f[(size_t) i].name; p.category = f[(size_t) i].category; p.author = "VOCYRA";
        p.factory = true; p.factoryIndex = i;
        presets.add (p);
    }
    for (const auto& file : userDirectory().findChildFiles (juce::File::findFiles, true, juce::String ("*") + extension))
    {
        PresetInfo p;
        p.factory = false;
        p.file = file;
        p.name = file.getFileNameWithoutExtension();
        p.category = file.getParentDirectory() == userDirectory() ? "User" : file.getParentDirectory().getFileName();
        if (auto xml = juce::parseXML (file))
            if (xml->hasAttribute ("author")) p.author = xml->getStringAttribute ("author");
        presets.add (p);
    }
    current = juce::jlimit (0, juce::jmax (0, presets.size() - 1), current);
    sendChangeMessage();
}

juce::Array<int> PresetManager::filter (const juce::String& search, const juce::String& category, bool favOnly) const
{
    juce::Array<int> out;
    for (int i = 0; i < presets.size(); ++i)
    {
        const auto& p = presets.getReference (i);
        if (category.isNotEmpty() && category != "All" && p.category != category) continue;
        if (favOnly && ! isFavourite (i)) continue;
        if (search.isNotEmpty() && ! p.name.containsIgnoreCase (search) && ! p.category.containsIgnoreCase (search)) continue;
        out.add (i);
    }
    return out;
}

juce::ValueTree PresetManager::wrap (const juce::String& name, const juce::String& category) const
{
    auto state = getState();
    stripSessionData (state);
    juce::ValueTree info (ids::presetInfo);
    info.setProperty ("name", name, nullptr);
    info.setProperty ("category", category, nullptr);
    info.setProperty ("author", juce::SystemStats::getFullUserName(), nullptr);
    state.removeChild (state.getChildWithName (ids::presetInfo), nullptr);
    state.appendChild (info, nullptr);
    state.setProperty (ids::version, kStateVersion, nullptr);
    return state;
}

void PresetManager::checkAssets (const juce::ValueTree& state)
{
    lastWarning = {};
    const auto s = state.getChildWithName (ids::extra).getChildWithName (ids::samples);
    for (const auto& c : s)
    {
        const juce::File f (c["path"].toString());
        if (c["path"].toString().isNotEmpty() && ! f.existsAsFile())
            lastWarning << "Missing sample: " << f.getFileName() << " (" << f.getParentDirectory().getFullPathName() << ")\n";
    }
}

void PresetManager::stripSessionData (juce::ValueTree& state)
{
    // A preset is a sound, not a session: never carry the note-editor take or the window size.
    auto extra = state.getChildWithName (ids::extra);
    if (! extra.isValid()) return;
    extra.removeChild (extra.getChildWithName (ids::editor), nullptr);
    extra.removeChild (extra.getChildWithName (ids::ui), nullptr);
}

bool PresetManager::load (int index)
{
    if (! juce::isPositiveAndBelow (index, presets.size())) return false;
    const auto& p = presets.getReference (index);
    if (p.factory)
    {
        resetInit();
        for (const auto& [id, value] : factoryPresets()[(size_t) p.factoryIndex].values) setParam (id, value);
        lastWarning = {};
    }
    else
    {
        auto xml = juce::parseXML (p.file);
        if (xml == nullptr) { lastWarning = "Could not read " + p.file.getFileName(); return false; }
        auto state = juce::ValueTree::fromXml (*xml);
        migrate (state);
        stripSessionData (state);   // presets saved by older builds may still contain a take
        checkAssets (state);
        setState (state);
    }
    current = index;
    sendChangeMessage();
    return true;
}

void PresetManager::next (int delta)
{
    if (presets.isEmpty()) return;
    load ((current + delta + presets.size()) % presets.size());
}

void PresetManager::random()
{
    if (presets.size() > 1) load (rng.nextInt (presets.size()));
}

bool PresetManager::save (const juce::String& name, const juce::String& category)
{
    const auto safe = juce::File::createLegalFileName (name.trim());
    if (safe.isEmpty()) return false;
    auto dir = category.isEmpty() || category == "User" ? userDirectory() : userDirectory().getChildFile (juce::File::createLegalFileName (category));
    dir.createDirectory();
    const auto file = dir.getChildFile (safe + extension);
    auto xml = wrap (name, category).createXml();
    if (xml == nullptr || ! xml->writeTo (file)) return false;
    refresh();
    for (int i = 0; i < presets.size(); ++i) if (presets[i].file == file) current = i;
    sendChangeMessage();
    return true;
}

bool PresetManager::rename (int index, const juce::String& newName)
{
    if (! juce::isPositiveAndBelow (index, presets.size()) || presets[index].factory) return false;
    const auto f = presets[index].file;
    const auto target = f.getSiblingFile (juce::File::createLegalFileName (newName) + extension);
    if (target.exists() || ! f.moveFileTo (target)) return false;
    if (auto xml = juce::parseXML (target))
    {
        if (auto* info = xml->getChildByName (ids::presetInfo.toString())) info->setAttribute ("name", newName);
        xml->writeTo (target);
    }
    refresh();
    return true;
}

bool PresetManager::remove (int index)
{
    if (! juce::isPositiveAndBelow (index, presets.size()) || presets[index].factory) return false;
    if (! presets[index].file.moveToTrash()) return false;      // recoverable delete
    refresh();
    return true;
}

bool PresetManager::importFile (const juce::File& f)
{
    auto xml = juce::parseXML (f);
    if (xml == nullptr || ! xml->hasTagName (ids::root.toString())) return false;
    const auto dest = userDirectory().getChildFile (f.getFileName());
    if (! f.copyFileTo (dest.getNonexistentSibling())) return false;
    refresh();
    return true;
}

bool PresetManager::exportCurrent (const juce::File& f, const juce::String& name)
{
    auto xml = wrap (name, presets.isEmpty() ? "User" : presets[current].category).createXml();
    return xml != nullptr && xml->writeTo (f.withFileExtension (extension));
}

bool PresetManager::isFavourite (int index) const
{
    return juce::isPositiveAndBelow (index, presets.size()) && favourites.contains (presets[index].key());
}

void PresetManager::toggleFavourite (int index)
{
    if (! juce::isPositiveAndBelow (index, presets.size())) return;
    const auto k = presets[index].key();
    if (favourites.contains (k)) favourites.removeString (k); else favourites.add (k);
    saveFavourites();
    sendChangeMessage();
}

juce::String PresetManager::currentName() const
{
    return juce::isPositiveAndBelow (current, presets.size()) ? presets[current].name : juce::String ("Init");
}

void PresetManager::loadFavourites()
{
    const auto f = userDirectory().getChildFile ("favourites.txt");
    favourites.clear();
    if (f.existsAsFile()) favourites.addLines (f.loadFileAsString());
    favourites.removeEmptyStrings();
}

void PresetManager::saveFavourites() const
{
    userDirectory().getChildFile ("favourites.txt").replaceWithText (favourites.joinIntoString ("\n"));
}

void PresetManager::migrate (juce::ValueTree& state)
{
    const int v = state.getProperty (ids::version, 0);
    if (v < 1)
    {
        // v0 (pre-release) stored the master gain as linear 0..1; v1 uses dB
        for (auto c : state)
            if (c.hasType ("PARAM") && c["id"].toString() == "master")
            {
                const float lin = (float) (double) c["value"];
                if (lin >= 0.0f && lin <= 1.0f) c.setProperty ("value", juce::Decibels::gainToDecibels (lin, -60.0f), nullptr);
            }
    }
    state.setProperty (ids::version, kStateVersion, nullptr);
}
}
