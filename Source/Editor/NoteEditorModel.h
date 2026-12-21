#pragma once

#include "EditorTypes.h"
#include "AudioAnalysis.h"
#include "OfflineRenderer.h"

namespace vocyra::editor
{
/**
    Message-thread controller of the VOCYRA Note Editor.
      - capture ("Transfer") of the input in sync with the host timeline
      - background analysis and rendering (never on the audio thread)
      - note edits stored in a ValueTree with full undo/redo
      - non-destructive: the original take is kept, A/B playback
      - Audio-to-MIDI export, state save/restore with asset reference
*/
class NoteEditorModel : public juce::ChangeBroadcaster,
                        private juce::ValueTree::Listener,
                        private juce::Timer
{
public:
    NoteEditorModel();
    ~NoteEditorModel() override;

    // ------------------------------------------------------------- audio thread side (capture + playback)
    void prepare (double sampleRate);
    void captureBlock (const float* mono, int n, bool hostPlaying, double hostSeconds) noexcept;
    // Writes the editor playback for this block. Returns false if nothing is available.
    bool playbackBlock (float* out, int n, bool hostPlaying, double hostSeconds, bool original) const noexcept;

    // ------------------------------------------------------------- message thread
    void setArmed (bool shouldCapture);
    bool isArmed() const noexcept { return armed.load(); }
    bool isCapturing() const noexcept { return capturedSamples.load() > 0 && armed.load(); }
    bool importAudioFile (const juce::File& f);

    const Analysis& analysis() const noexcept { return current; }
    std::vector<Note> notes() const;
    bool hasAudio() const noexcept { return original.getNumSamples() > 0; }
    double durationSeconds() const noexcept { return original.getNumSamples() / juce::jmax (1.0, srcRate); }
    bool isBusy() const noexcept { return busy.load(); }
    double hostStart() const noexcept { return hostStartSec; }

    // Edits (each call is one undoable transaction unless `continueGesture`)
    void beginGesture (const juce::String& name) { undo.beginNewTransaction (name); }
    void setNoteValue (int id, const juce::Identifier& prop, double value);
    void offsetPitch (const juce::Array<int>& ids, float semis);
    void moveTime (const juce::Array<int>& ids, double seconds);
    void setStartEnd (int id, double start, double end);
    void splitNote (int id, double atSeconds);
    void joinWithNext (int id);
    void deleteNotes (const juce::Array<int>& ids);         // mutes (non-destructive)
    void quantizePitch (const juce::Array<int>& ids, int key, uint16_t scaleMask, float strength);
    void quantizeTime (const juce::Array<int>& ids, double bpm, double gridBeats, float strength);
    void autoCorrect (int key, uint16_t scaleMask, float strength, float drift);
    void resetEdits (const juce::Array<int>& ids);

    juce::UndoManager& getUndoManager() noexcept { return undo; }
    bool exportMidi (const juce::File& f, double bpm) const;

    // State
    juce::ValueTree saveState() const;
    void loadState (const juce::ValueTree& v);
    juce::String missingAsset;      // non-empty if the referenced take could not be found

    mutable std::atomic<float> playbackPositionSec { -1.0f };   // for the GUI play cursor
    std::atomic<float> timingStrength { 1.0f };                 // 0..1, applied at render time
    void requestRender() { scheduleRender(); }

    static const juce::Identifier nNote, pStart, pEnd, pSrcStart, pSrcEnd, pPitch, pOffset, pDrift, pMod, pFormant,
                                  pTransition, pGain, pMuted, pId, pVibC, pVibHz, pDriftCps, pFormHz;

private:
    void timerCallback() override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { scheduleRender(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { scheduleRender(); }
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { scheduleRender(); }

    void startAnalysis (bool keepNotes);
    void scheduleRender() { renderDirty = true; }
    void startRender();
    void notesToTree (const std::vector<Note>& ns);
    static Note fromTree (const juce::ValueTree& t);
    static juce::ValueTree toTree (const Note& n);
    juce::ValueTree findNote (int id) const;
    juce::File cacheFileFor (const juce::String& uuid) const;
    void saveTake();

    juce::ValueTree tree { "NOTES" };
    juce::UndoManager undo { 0, 200 };
    Analysis current;
    juce::AudioBuffer<float> original;
    double srcRate = 44100.0, hostStartSec = 0.0;
    juce::String takeId;
    juce::File takeFile;
    int nextId = 1;

    // audio thread capture buffer (preallocated)
    std::vector<float> captureBuf;
    std::atomic<bool> armed { false }, captureReady { false };
    std::atomic<int> capturedSamples { 0 };
    std::atomic<double> captureHostStart { 0.0 };
    double sampleRate = 44100.0;

    PublishedSlot<RenderedAudio> rendered;

    juce::ThreadPool pool { 1 };
    std::atomic<bool> cancel { false }, busy { false };
    bool renderDirty = false;
    std::unique_ptr<Analysis> pendingAnalysis;
    std::unique_ptr<RenderedAudio> pendingRender;
    juce::CriticalSection pendingLock;
    bool keepNotesOnAnalysis = false;
    std::vector<Note> savedNotes;
};
}
