#pragma once

#include "VoiceProcessor.h"

namespace vocyra::dsp
{
/**
    Eight-voice harmony generator. All voices read the Voice Processor's shared
    PSOLA analysis (no duplicated pitch tracking or history buffers).
    Modes: Fixed intervals, Scale-based, Chord-based, MIDI-controlled (with
    automatic minimal-movement voice leading).
*/
class HarmonyEngine
{
public:
    HarmonyEngine (const Params& p, VoiceProcessor& vp);

    void prepare (double sampleRate, int maxBlock);
    void reset();

    void noteOn (int note) noexcept;
    void noteOff (int note) noexcept;
    void allNotesOff() noexcept { held.clear(); }

    // Renders after the voice processor has pushed the same input block.
    void process (float* outL, float* outR, float* sendL, float* sendR, int n) noexcept;

    std::array<std::atomic<float>, kNumHarmonyVoices> voiceNote {};   // for GUI (0 = silent)

private:
    void assignMidiNotes() noexcept;
    float semisFor (int voice, float leadMidi) noexcept;

    const Params& P;
    VoiceProcessor& vp;
    double sr = 44100.0;

    struct Voice
    {
        PsolaShifter shifter;
        DelayLine delay;
        juce::ADSR env;
        std::vector<float> ratioRing;
        float drift = 0.0f, driftTarget = 0.0f, vibPh = 0.0f;
        int midiNote = -1;
        float lastSemis = 0.0f;
    };
    std::array<Voice, kNumHarmonyVoices> voices;
    std::vector<int> held;
    std::vector<float> tmp;
    int64_t ctrlWrite = 0;
    bool gateWasOpen = false;
    FastRandom rng { 0xA11CEu };

    const Params::Handle *on, *mode, *lead, *chord, *chordRoot, *mixP, *formantAll, *key, *scale, *mask;
    struct VH { const Params::Handle *on, *interval, *fine, *formant, *level, *pan, *delay, *humanize, *vibrato, *a, *d, *s, *r, *send; };
    std::array<VH, kNumHarmonyVoices> vh {};
};
}
