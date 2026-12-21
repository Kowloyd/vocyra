#pragma once

#include "../Core/Params.h"
#include "PitchDetector.h"
#include "Psola.h"
#include "DspUtils.h"
#include "Scales.h"

namespace vocyra::dsp
{
/**
    VOICE PROCESSOR
    mono vocal in -> YIN detection (2x decimated) -> scale correction (speed,
    strength, humanize, drift, transition) + shift + vibrato -> TD-PSOLA with
    independent formant factor -> tract EQ (throat, size, resonance, brightness)
    -> breath -> dynamics (expander/gate, de-esser, compressor, transient, saturation)

    The PsolaAnalyzer is public so the Harmony engine can reuse the analysis.
*/
class VoiceProcessor
{
public:
    explicit VoiceProcessor (const Params& p);

    void prepare (double sampleRate, int maxBlock);
    void reset();

    // in: mono input. out: processed mono (latency = latencySamples()).
    void process (const float* in, float* out, int n) noexcept;

    int latencySamples() const noexcept { return analyzer.latencySamples(); }

    PsolaAnalyzer analyzer;

    // live analysis (audio thread writes, GUI/mod matrix read)
    std::atomic<float> detectedMidi { 0.0f }, targetMidi { 0.0f }, inputLevel { 0.0f };
    float envFollow = 0.0f, pitchFollow = 0.0f, formantFollow = 0.0f;   // 0..1, mod sources
    bool  voiced = false;
    float currentDetectedHz = 0.0f;

private:
    float computeTargetCents (float detCents, int subBlockLen) noexcept;
    void  updateFilters() noexcept;

    const Params& P;
    double sr = 44100.0;
    PitchDetector yin;
    PsolaShifter  shifter;
    float decimPrev = 0.0f; int decimPhase = 0;

    // control-rate state
    float targetSm = 0.0f, lastTarget = -1.0f, stability = 0.0f, devLow = 0.0f, transitionPos = 1.0f, transitionFrom = 0.0f;
    float vibPhase = 0.0f, vibOnset = 0.0f, vibVarState = 0.0f;
    FastRandom rng { 0xBADC0DEu };

    // ratios are computed "now" but applied L samples later (PSOLA latency)
    std::vector<float> ratioRing, formantRing;
    int64_t ctrlWrite = 0;

    Biquad throat, presence, bright, hpBreath, deessHP;
    EnvFollower envGate, envComp, envDeess, envFast, envSlow, envBreath;
    float zcRate = 0.0f, prevSample = 0.0f;
    float compGainSm = 1.0f, gateGainSm = 1.0f;

    const Params::Handle *on, *key, *scale, *mask, *corr, *strength, *retune, *humanize, *drift, *transition, *shift, *fine,
                         *formant, *preserve, *throatP, *size, *vibRate, *vibDepth, *vibDelay, *vibVar, *breath, *brightP, *reso,
                         *compOn, *compThresh, *compRatio, *gateOn, *gateThresh, *gateRatio, *deessOn, *deess, *transient, *sat, *mix;
};
}
