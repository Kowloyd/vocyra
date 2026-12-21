#pragma once

#include "../Core/Params.h"
#include "../Synth/SynthEngine.h"
#include "PatternData.h"

namespace vocyra::seq
{
class Arpeggiator
{
public:
    explicit Arpeggiator (const Params& p);

    void prepare (double sampleRate);
    void reset();

    // Consumes note events from `midi` and replaces them with arpeggiated notes.
    // Non-note events pass through untouched. Extras go to the synth.
    void process (juce::MidiBuffer& midi, int numSamples, const BlockTime& t, synth::SynthEngine& synth) noexcept;

    PatternStore<ArpPattern> pattern;
    std::atomic<int> currentStep { -1 };     // GUI
    float modValue = 0.0f;                   // "Arpeggiator" modulation source (0..1, per step)

private:
    void buildSequence() noexcept;
    void emitStep (int64_t k, int offset, juce::MidiBuffer& out, synth::SynthEngine& synth, double samplesPerStep) noexcept;
    void flushOffs (juce::MidiBuffer& out, int numSamples) noexcept;

    const Params& P;
    double sr = 44100.0;
    StepClock clock;
    ArpPattern pat;
    uint32_t patVersion = 0;

    std::vector<int> held, order, latched, seq;   // order = as played
    bool physicalDown = false;
    int  stepIndex = 0, seqIndex = 0;
    bool wasOn = false;
    FastRandom rng { 0xA4B9u };

    struct PendingOff { int note; int64_t samplesLeft; };
    std::vector<PendingOff> offs;
    std::vector<int> tmpSeq;
    juce::MidiBuffer scratch;
    int blockLen = 512;

    const Params::Handle *on, *mode, *rate, *swing, *gate, *octaves, *length, *velocity, *accent, *prob, *humanize,
                         *steps, *hold, *latch, *retrig, *sync, *freeBpm;
};
}
