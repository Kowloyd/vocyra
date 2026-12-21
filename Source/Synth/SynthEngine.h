#pragma once

#include "../Core/Params.h"
#include "SharedSources.h"
#include "PhoneticArticulator.h"

namespace vocyra::synth
{
// Per-note articulation coming from the phrase sequencer / arpeggiator
struct NoteExtras
{
    int   syllable  = 0;      // 0 = none, 1..14 = PhoneticArticulator::syllables()[i-1]
    int   vowel     = -1;     // -1 = follow global vowel, 0..4 = A E I O U
    float vowelTime = 60.0f;  // ms
    float pan       = 0.0f;   // added pan
    float formant   = 0.0f;   // semitones
    float breath    = 0.0f;   // 0..1 extra breath
    float vibrato   = 0.0f;   // 0..1 extra vibrato
    bool  slide     = false;  // glide into this note
    bool  valid     = false;
};

struct StereoBus
{
    float* l = nullptr;
    float* r = nullptr;
};

class SynthEngine
{
public:
    SynthEngine (const Params& p, SharedSources& s);

    void prepare (double sampleRate, int maxBlock);
    void reset();

    void handleMidi (const juce::MidiMessage& m) noexcept;
    void setNoteExtras (int note, const NoteExtras& e) noexcept { extras[(size_t) (note & 127)] = e; }

    // Adds into four engine buses (each stereo), starting at `start` for `n` samples.
    void render (std::array<StereoBus, kNumEngines>& buses, int start, int n) noexcept;

    // Active note frequencies (for the vocoder's internal carrier)
    int getActiveNotes (float* hz, float* gain, int maxNotes) const noexcept;

    int  activeVoiceCount() const noexcept;
    int  effectivePolyphony() const noexcept { return effectivePoly; }
    bool anyNoteHeld() const noexcept;

    // Performance state, used as modulation sources
    float modWheel = 0.0f, aftertouch = 0.0f, lastVelocity = 0.0f, expression = 1.0f;
    float mpePressure = 0.0f, mpeSlide = 0.0f, mpePitch = 0.0f;
    int   noteOnCounter = 0;    // increments on every note-on (env retrigger)

private:
    struct Grain
    {
        bool on = false; double pos = 0, inc = 1; int len = 0, age = 0; float panL = 1, panR = 1, gain = 1;
    };

    struct Voice
    {
        bool active = false, released = false, sustained = false;
        int note = -1, channel = 1;
        float velocity = 0.0f;
        uint64_t age = 0;
        float pitch = 60.0f, target = 60.0f;
        float detune = 0.0f, uniPan = 0.0f;
        float bend = 0.0f, pressure = 0.0f, slide = 0.5f;
        NoteExtras ex;
        float vowelPos = 0.0f, locusMix = 0.0f;

        std::array<juce::ADSR, kNumEngines> env;

        // E1 formant
        dsp::BlepOsc saw, pulse;
        FormantBank bank;
        dsp::Biquad tilt;
        dsp::SVF nasal;
        PhoneticArticulator artic;

        // E2 choir
        std::array<dsp::BlepOsc, 12> choir;
        std::array<float, 12> drift {}, driftTarget {}, cpan {}, cdet {};
        FormantBank choirL, choirR;

        // E3 granular
        std::array<Grain, 48> grains;
        double grainTimer = 0.0;

        // E4 spectral (coupled-form oscillators)
        std::array<float, SpectralSnapshot::kHarmonics> hc {}, hs {}, ampSm {}, jitter {}, motionPh {};

        FastRandom rng;
    };

    void noteOn (int channel, int note, float velocity) noexcept;
    void noteOff (int channel, int note) noexcept;
    void startVoice (Voice& v, int channel, int note, float velocity, float detune, float pan, bool legato) noexcept;
    Voice* findFreeVoice() noexcept;
    void releaseVoice (Voice& v) noexcept;
    void updateEnvelopeParams() noexcept;
    void computeBudget() noexcept;

    void renderVoice (Voice& v, std::array<StereoBus, kNumEngines>& buses, int start, int n) noexcept;

    const Params& P;
    SharedSources& src;
    double sr = 44100.0;
    std::array<Voice, kMaxVoices> voices;
    std::array<NoteExtras, 128> extras {};
    std::array<juce::ADSR::Parameters, kNumEngines> envP {};
    std::array<float, 17> channelBend {};
    std::vector<int> monoStack;
    uint64_t ageCounter = 0;
    bool sustain = false;
    float lastPitch = 60.0f;
    int effectivePoly = 16;
    FastRandom rng { 0xC0FFEEu };

    // cached handles
    const Params::Handle *hPoly, *hVoiceMode, *hUniVoices, *hUniDetune, *hGlide, *hLegato, *hBend, *hMpe, *hCpu,
                         *hVowelSet, *hVowel, *hPitch, *hFormant, *hPan, *hMorphOn, *hMorph;
    struct EngineHandles { const Params::Handle *on, *level, *pan, *a, *d, *s, *r, *oct, *semi, *fine, *formant, *width; };
    std::array<EngineHandles, kNumEngines> eh {};
    const Params::Handle *e1Vowel, *e1Follow, *e1Bw, *e1Reso, *e1Tilt, *e1Char, *e1Type, *e1Breath;
    const Params::Handle *e2Size, *e2Gender, *e2Spread, *e2PitchVar, *e2FormVar, *e2Detune, *e2Human, *e2Density, *e2Vowel;
    const Params::Handle *e3Source, *e3Size, *e3Density, *e3Pos, *e3PosRand, *e3PitchRand, *e3Env, *e3Rev, *e3Texture, *e3Preserve, *e3Spread, *e3Root;
    const Params::Handle *e4Shift, *e4Blur, *e4Morph, *e4Low, *e4High, *e4Harm, *e4Inharm, *e4Motion, *e4Preserve, *e4Texture;
    const Params::Handle *psConsonant, *psArtic, *vibDepth, *vibRate, *breathP;
    float vibPhase = 0.0f;
};
}
