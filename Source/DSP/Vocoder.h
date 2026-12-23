#pragma once

#include "../Core/Params.h"
#include "DspUtils.h"

namespace vocyra::dsp
{
/**
    Multi-mode vocoder.
      Classic  : 16..64 band filter-bank (4th-order band-pass, envelope followers)
      Formant  : same engine with bands concentrated in the 250-3500 Hz formant region
      Spectral : STFT cross-synthesis (carrier whitened by its own envelope, then
                 shaped by the modulator envelope), 1024-point, 75 % overlap
    Carrier: internal oscillators driven by MIDI (or by the detected voice pitch
    when no MIDI is held), noise, external sidechain, or the Vocal Synth buses.
*/
class Vocoder
{
public:
    explicit Vocoder (const Params& p);

    static constexpr int spectralLatency = 1 << 10;   // STFT size of the Spectral mode (kN)
    bool isSpectralActive() const noexcept;

    void prepare (double sampleRate, int maxBlock);
    void reset();

    struct CarrierInputs
    {
        const float* extL = nullptr;  const float* extR = nullptr;     // sidechain
        const float* choirL = nullptr; const float* choirR = nullptr;  // "Internal Synth" (choir engine)
        const float* synthL = nullptr; const float* synthR = nullptr;  // "Vocal Synth" (all four engines)
        const float* noteHz = nullptr; const float* noteGain = nullptr; int numNotes = 0;
        float fallbackHz = 0.0f;   // detected voice pitch, used when no notes are held
    };

    void process (const float* modulator, const CarrierInputs& c, float* outL, float* outR, int n) noexcept;

private:
    void rebuildBands() noexcept;
    void generateCarrier (const CarrierInputs& c, int n) noexcept;
    void processFilterBank (const float* mod, float* outL, float* outR, int n) noexcept;
    void processSpectral (const float* mod, float* outL, float* outR, int n) noexcept;

    const Params& P;
    double sr = 44100.0;

    static constexpr int kMaxBands = 64;
    struct Band { SVF m1, m2, cl1, cl2, cr1, cr2; EnvFollower env; float gain = 1.0f, freq = 1000.0f; };
    std::array<Band, kMaxBands> bands;
    std::array<float, kMaxBands> envs {};
    int numBands = 32, lastMode = -1, lastBands = -1;
    float lastLow = -1, lastHigh = -1, lastEmph = -100, lastFormEmph = -1;

    // carrier oscillators: up to 16 notes x 7 supersaw partials
    struct NoteOsc { std::array<BlepOsc, 7> saw; BlepOsc pulse, tri; };
    std::array<NoteOsc, 16> oscs;
    std::vector<float> carL, carR;
    FastRandom rng { 0x5EEDu };
    float wtMorph = 0.0f;

    // sibilance pass
    Biquad sibHP; EnvFollower sibEnv;

    // spectral mode
    static constexpr int kOrder = 10, kN = 1 << kOrder, kHop = kN / 4;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> win, inMod, inCL, inCR, olaL, olaR, fMod, fCL, fCR, scratch, envMod, envCar;
    int inPos = 0, outPos = 0;

    const Params::Handle *on, *mode, *bandsP, *low, *high, *emph, *formEmph, *att, *rel, *sens, *gate, *smooth, *carrier,
                         *carLevel, *modLevel, *unvoiced, *mix, *width;
};
}
