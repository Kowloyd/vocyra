#pragma once

#include "../Core/Params.h"
#include "DspUtils.h"

namespace vocyra::dsp
{
// Indices into choices::fxTypes()
enum class FxType : int
{
    Empty = 0, Compressor, MultibandComp, Limiter, Gate, Deesser, ParametricEQ, ResonantFilter, FormantEQ,
    Chorus, Flanger, Phaser, Ensemble, Tremolo, AutoPan,
    RoomReverb, HallReverb, PlateReverb, ShimmerReverb, Convolution,
    StereoDelay, PingPongDelay, TapeDelay, MultiTapDelay,
    Saturation, Distortion, BitCrusher, RingMod, FreqShifter, Glitch, Reverse, GranularFX, SpectralFreeze,
    PitchShifter, SpectralDelay, TextureGenerator, Count
};

// Labels of the four generic controls per effect type (for the GUI)
juce::StringArray fxParamNames (int type);

/** One effect slot. All state for every type is pre-allocated: switching type never allocates. */
class FxUnit
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (float* l, float* r, int n, int type, const float* p, float mix, double bpm) noexcept;
    void loadImpulse (juce::AudioBuffer<float>&& ir, double irRate);   // message thread

private:
    void dynamics (float* l, float* r, int n, int type, const float* p) noexcept;
    void modulation (float* l, float* r, int n, int type, const float* p) noexcept;
    void delays (float* l, float* r, int n, int type, const float* p, double bpm) noexcept;
    void creative (float* l, float* r, int n, int type, const float* p) noexcept;
    void spectralFreeze (float* l, float* r, int n, const float* p) noexcept;
    void pitchShifter (float* l, float* r, int n, const float* p) noexcept;
    void spectralDelay (float* l, float* r, int n, const float* p) noexcept;
    void textureGenerator (float* l, float* r, int n, const float* p) noexcept;
    void saturate (float* l, float* r, int n, int type, const float* p) noexcept;   // runs at 4x oversampling

    double sr = 44100.0;
    int lastType = -1;
    std::vector<float> dryL, dryR;
    FastRandom rng { 0xF00Du };

    // dynamics
    EnvFollower env, envL3[3];
    float gainSm = 1.0f;
    Biquad xLo[2], xHi[2], bandLP[2], bandHP[2];
    // filters / eq
    Biquad eq[3][2];
    SVF svf[2];
    std::array<SVF, 10> formantBank;
    // modulation
    DelayLine modDl[2];
    std::array<float, 4> lfo {};
    std::array<std::array<Biquad, 6>, 2> allpass {};
    float phaserFb[2] {};
    // reverb
    juce::Reverb reverb;   // Freeverb (processStereo)
    DelayLine preDl[2], shimmerDl[2];
    float shimmerPh = 0.0f;
    juce::dsp::Convolution convolution;
    bool convolutionReady = false;
    // delay
    DelayLine dl[2];
    Biquad fbTone[2];
    float wowPh = 0.0f;
    // creative
    float crushHold[2] {}; int crushCount = 0;
    float ringPh = 0.0f;
    std::array<std::array<float, 2>, 2> hilbState {};
    std::array<float, 32> hb {};
    float shiftPh = 0.0f;
    std::vector<float> loopL, loopR; int loopPos = 0, loopLen = 0, loopRepeat = 0, loopWrite = 0; bool looping = false;
    struct Grain { bool on = false; double pos = 0, inc = 1; int len = 0, age = 0; float pl = 1, pr = 1; };
    std::array<Grain, 24> grains; float grainTimer = 0.0f;
    // spectral freeze
    static constexpr int kSO = 11, kSN = 1 << kSO, kSH = kSN / 4;
    std::unique_ptr<juce::dsp::FFT> sfft;
    std::vector<float> sWin, sIn[2], sOla[2], sBuf, sTmp, sMag[2];
    int sPos = 0, sHopCount = 0; bool sFrozen = false;

    // oversampling for Saturation / Distortion (4x, polyphase IIR half-band: low latency)
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;

    // pitch shifter: dual-tap rotating delay per channel
    DelayLine psDl[2];
    float psPhase = 0.0f;

    // spectral delay: STFT with per-bin delays and feedback (ring of past spectra)
    static constexpr int kDO = 11, kDN = 1 << kDO, kDH = kDN / 4, kDFrames = 96;
    std::unique_ptr<juce::dsp::FFT> dfft;
    std::vector<float> dWin, dIn[2], dOla[2], dTmp, dSpec;
    std::vector<float> dHist[2];          // kDFrames x (kDN/2+1) complex = interleaved re/im
    int dPos = 0, dHopCount = 0, dFrame = 0;

    // texture generator
    std::array<Grain, 24> tGrains;
    float tTimer = 0.0f, tEnv = 0.0f;
    SVF tNoise[2];
};

class FxRack
{
public:
    explicit FxRack (const Params& p);
    void prepare (double sampleRate, int maxBlock);
    void reset();
    // main = signal passing through the chain, aux = send signal (enters the "space" stage)
    void process (float* l, float* r, const float* auxL, const float* auxR, int n, double bpm) noexcept;
    FxUnit& unit (int i) { return units[(size_t) i]; }

private:
    const Params& P;
    std::array<FxUnit, kNumFxSlots> units;
    std::vector<float> tmpL, tmpR, accL, accR;
    struct SlotH { const Params::Handle *type, *on, *p1, *p2, *p3, *p4, *mix; };
    std::array<SlotH, kNumFxSlots> sh {};
    const Params::Handle* routing = nullptr;
};
}
