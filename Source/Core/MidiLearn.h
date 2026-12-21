#pragma once

#include "Common.h"

namespace vocyra
{
/**
    MIDI Learn + custom CC mapping. One parameter per CC number (0..127).
    The table is lock-free for the audio thread (atomic pointers); edits happen
    on the message thread or, while learning, on the audio thread itself.
*/
class MidiLearn
{
public:
    explicit MidiLearn (juce::AudioProcessorValueTreeState& s) : state (s)
    {
        for (auto& m : map) m.store (nullptr);
    }

    void startLearning (const juce::String& paramId)
    {
        learnTarget.store (dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (paramId)));
    }
    void cancelLearning() { learnTarget.store (nullptr); }
    bool isLearning() const noexcept { return learnTarget.load() != nullptr; }
    juce::String learningId() const { auto* p = learnTarget.load(); return p ? p->getParameterID() : juce::String(); }

    void clear (const juce::String& paramId)
    {
        for (auto& m : map) if (auto* p = m.load(); p && p->getParameterID() == paramId) m.store (nullptr);
    }
    int ccFor (const juce::String& paramId) const
    {
        for (int cc = 0; cc < 128; ++cc) if (auto* p = map[(size_t) cc].load(); p && p->getParameterID() == paramId) return cc;
        return -1;
    }
    void assign (int cc, const juce::String& paramId)
    {
        if (cc < 0 || cc > 127) return;
        clear (paramId);
        map[(size_t) cc].store (dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (paramId)));
    }

    // Audio thread. Returns true if the CC was consumed by a mapping.
    bool handle (const juce::MidiMessage& m) noexcept
    {
        if (! m.isController()) return false;
        const int cc = m.getControllerNumber();
        if (auto* target = learnTarget.load())
        {
            for (auto& e : map) if (e.load() == target) e.store (nullptr);
            map[(size_t) cc].store (target);
            learnTarget.store (nullptr);
            learnedFlag.store (true);
        }
        if (auto* p = map[(size_t) cc].load())
        {
            p->setValueNotifyingHost ((float) m.getControllerValue() / 127.0f);
            return true;
        }
        return false;
    }
    std::atomic<bool> learnedFlag { false };   // GUI refresh hint

    juce::ValueTree save() const
    {
        juce::ValueTree v (ids::midiMap);
        for (int cc = 0; cc < 128; ++cc)
            if (auto* p = map[(size_t) cc].load())
            {
                juce::ValueTree e ("MAP");
                e.setProperty ("cc", cc, nullptr);
                e.setProperty ("param", p->getParameterID(), nullptr);
                v.appendChild (e, nullptr);
            }
        return v;
    }
    void load (const juce::ValueTree& v)
    {
        for (auto& m : map) m.store (nullptr);
        for (const auto& e : v) assign ((int) e["cc"], e["param"].toString());
    }

private:
    juce::AudioProcessorValueTreeState& state;
    std::array<std::atomic<juce::RangedAudioParameter*>, 128> map;
    std::atomic<juce::RangedAudioParameter*> learnTarget { nullptr };
};
}
