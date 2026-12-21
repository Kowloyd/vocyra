#pragma once

#include "EditorTypes.h"

namespace vocyra::editor
{
/**
    Offline monophonic analysis for the note editor:
      pitch curve (YIN, hop 256) -> median smoothing -> note segmentation
      (voicing, pitch-stability and energy-onset rules) -> per-note statistics
      (median pitch, vibrato rate/depth, drift slope, spectral-centroid formant estimate).

    Monophonic material is the primary supported workflow. Polyphonic source
    separation is a separate subsystem (see docs/ARCHITECTURE.md, Phase 3):
    this analyser does not pretend to separate overlapping notes.
*/
struct AudioAnalysis
{
    static Analysis run (const float* mono, int numSamples, double sampleRate, const std::atomic<bool>& cancel);

    // Splits note `index` at time t (seconds). Returns false if t is outside the note.
    static bool split (std::vector<Note>& notes, int index, double t, int& nextId);
    // Joins note `index` with the following note.
    static bool join (std::vector<Note>& notes, int index);

    static float pitchAt (const Analysis& a, double seconds) noexcept;   // original curve (0 = unvoiced)
};
}
