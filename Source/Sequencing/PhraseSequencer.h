#pragma once

#include "../Core/Params.h"
#include "../Synth/SynthEngine.h"
#include "PatternData.h"

namespace vocyra::seq
{
/**
    Vocal phrase & articulation sequencer: up to 32 steps with variable step
    length, note/rest/tie, slide, accent, probability, ratchets, skip, per-step
    vowel and phonetic syllable (BA DA GA ... HO) rendered by the synth's
    PhoneticArticulator.
*/
class PhraseSequencer
{
public:
    explicit PhraseSequencer (const Params& p);

    void prepare (double sampleRate);
    void reset();
    void process (juce::MidiBuffer& midi, int numSamples, const BlockTime& t, synth::SynthEngine& synth) noexcept;

    static PhrasePattern defaultPattern();
    PatternStore<PhrasePattern> pattern;
    std::atomic<int> currentStep { -1 };
    float modValue = 0.0f;

private:
    void trigger (int stepIdx, int offset, double samplesPerBeat, double stepBeats, juce::MidiBuffer& out, synth::SynthEngine& synth) noexcept;

    const Params& P;
    double sr = 44100.0;
    PhrasePattern pat;
    uint32_t patVersion = 0;

    double freeBeat = 0.0;
    int64_t lastCycleStep = -1;
    int  triggerKey = -1;
    bool keyDown = false;
    int  lastNote = -1;
    FastRandom rng { 0x9A11u };

    struct PendingOff { int note; int64_t at; };
    std::vector<PendingOff> offs;
    juce::MidiBuffer scratch;
    int blockLen = 512;

    const Params::Handle *on, *steps, *rate, *swing, *transpose, *hold, *retrig, *variation, *reverse, *sync, *midiTrig,
                         *vowelTime, *vowelSmooth, *vowelLen, *syllLen, *humanize, *timing;
};
}
