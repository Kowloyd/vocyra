#pragma once

#include "EditorTypes.h"

namespace vocyra::editor
{
/**
    Non-destructive render of the edited take.
    The original audio is never modified: every edit (pitch, drift, modulation,
    formant, transitions, timing, length, gain, mute) is re-applied from the
    original via offline TD-PSOLA with a piecewise-linear time map, so time
    stretching and pitch shifting share one artefact-minimising algorithm.
*/
struct OfflineRenderer
{
    struct Settings
    {
        float timingStrength = 1.0f;    // 0..1, scales timing edits
    };

    static void render (const float* src, int srcLen, const Analysis& a, const std::vector<Note>& notes,
                        const Settings& s, juce::AudioBuffer<float>& out, const std::atomic<bool>& cancel);
};
}
