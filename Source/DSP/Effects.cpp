#include "Effects.h"
#include "../Synth/Formants.h"

namespace vocyra::dsp
{
juce::StringArray fxParamNames (int t)
{
    switch ((FxType) t)
    {
        case FxType::Compressor:     return { "Threshold", "Ratio", "Attack", "Release" };
        case FxType::MultibandComp:  return { "Low", "Mid", "High", "Crossover" };
        case FxType::Limiter:        return { "Ceiling", "Release", "-", "-" };
        case FxType::Gate:           return { "Threshold", "Range", "Release", "-" };
        case FxType::Deesser:        return { "Frequency", "Amount", "-", "-" };
        case FxType::ParametricEQ:   return { "Low", "Mid", "High", "Mid Freq" };
        case FxType::ResonantFilter: return { "Cutoff", "Resonance", "LP/BP/HP", "Drive" };
        case FxType::FormantEQ:      return { "Vowel", "Intensity", "Shift", "-" };
        case FxType::Chorus:         return { "Rate", "Depth", "Delay", "Spread" };
        case FxType::Flanger:        return { "Rate", "Depth", "Feedback", "Delay" };
        case FxType::Phaser:         return { "Rate", "Depth", "Feedback", "Centre" };
        case FxType::Ensemble:       return { "Rate", "Depth", "Delay", "Spread" };
        case FxType::Tremolo:        return { "Rate", "Depth", "Shape", "Stereo" };
        case FxType::AutoPan:        return { "Rate", "Depth", "Shape", "-" };
        case FxType::RoomReverb:
        case FxType::HallReverb:
        case FxType::PlateReverb:    return { "Size", "Damping", "Width", "Pre-delay" };
        case FxType::ShimmerReverb:  return { "Size", "Shimmer", "Damping", "Width" };
        case FxType::Convolution:    return { "Pre-delay", "Width", "-", "-" };
        case FxType::StereoDelay:
        case FxType::PingPongDelay:  return { "Time", "Feedback", "Tone", "Sync" };
        case FxType::TapeDelay:      return { "Time", "Feedback", "Wow", "Saturation" };
        case FxType::MultiTapDelay:  return { "Time", "Feedback", "Spread", "Tone" };
        case FxType::Saturation:     return { "Drive", "Tone", "Output", "-" };
        case FxType::Distortion:     return { "Drive", "Tone", "Soft/Hard/Fold", "Output" };
        case FxType::BitCrusher:     return { "Bits", "Downsample", "-", "-" };
        case FxType::RingMod:        return { "Frequency", "-", "-", "-" };
        case FxType::FreqShifter:    return { "Shift", "Feedback", "-", "-" };
        case FxType::Glitch:         return { "Slice", "Probability", "Repeats", "-" };
        case FxType::Reverse:        return { "Length", "-", "-", "-" };
        case FxType::GranularFX:     return { "Grain Size", "Density", "Pitch", "Spread" };
        case FxType::SpectralFreeze: return { "Freeze", "Blur", "-", "-" };
        case FxType::PitchShifter:   return { "Pitch", "Fine", "Window", "Feedback" };
        case FxType::SpectralDelay:  return { "Time", "Tilt", "Feedback", "Damping" };
        case FxType::TextureGenerator: return { "Density", "Grain Size", "Harmonics", "Air" };
        default: break;
    }
    return { "-", "-", "-", "-" };
}

// ============================================================================ FxUnit
void FxUnit::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    dryL.assign ((size_t) maxBlock, 0.0f);
    dryR.assign ((size_t) maxBlock, 0.0f);
    for (auto& d : modDl) d.prepare ((int) (0.06 * sr));
    for (auto& d : preDl) d.prepare ((int) (0.25 * sr));
    for (auto& d : shimmerDl) d.prepare (4096);
    for (auto& d : dl) d.prepare ((int) (2.1 * sr));
    loopL.assign ((size_t) (2.0 * sr), 0.0f);
    loopR.assign ((size_t) (2.0 * sr), 0.0f);

    reverb.setSampleRate (sr);
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
    convolution.prepare (spec);
    if (! convolutionReady)
    {
        // default IR: 2.2 s stereo exponentially decaying noise (replaced by a user IR when loaded)
        const int len = (int) (2.2 * sr);
        juce::AudioBuffer<float> ir (2, len);
        FastRandom r (77u);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < len; ++i)
                ir.setSample (c, i, r.bi() * std::exp (-6.0f * (float) i / (float) len));
        convolution.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::yes,
                                         juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
        convolutionReady = true;
    }

    sfft = std::make_unique<juce::dsp::FFT> (kSO);
    sWin.resize ((size_t) kSN);
    for (int i = 0; i < kSN; ++i) sWin[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) kSN));
    for (int c = 0; c < 2; ++c) { sIn[c].assign ((size_t) kSN, 0.0f); sOla[c].assign ((size_t) kSN, 0.0f); sMag[c].assign ((size_t) kSN / 2 + 1, 0.0f); }
    sBuf.assign ((size_t) kSN * 2, 0.0f);
    sTmp.assign ((size_t) kSN * 2, 0.0f);

    // 4x oversampling (2 stages), polyphase IIR half-band: minimal added latency
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) maxBlock);

    for (auto& d : psDl) d.prepare (8192);

    dfft = std::make_unique<juce::dsp::FFT> (kDO);
    dWin.resize ((size_t) kDN);
    for (int i = 0; i < kDN; ++i) dWin[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) kDN));
    for (int c = 0; c < 2; ++c)
    {
        dIn[c].assign ((size_t) kDN, 0.0f);
        dOla[c].assign ((size_t) kDN, 0.0f);
        dHist[c].assign ((size_t) kDFrames * (size_t) (kDN / 2 + 1) * 2, 0.0f);
    }
    dTmp.assign ((size_t) kDN * 2, 0.0f);
    dSpec.assign ((size_t) kDN * 2, 0.0f);
    reset();
}

void FxUnit::loadImpulse (juce::AudioBuffer<float>&& ir, double irRate)
{
    convolution.loadImpulseResponse (std::move (ir), irRate, juce::dsp::Convolution::Stereo::yes,
                                     juce::dsp::Convolution::Trim::yes, juce::dsp::Convolution::Normalise::yes);
}

void FxUnit::reset()
{
    env.reset(); for (auto& e : envL3) e.reset();
    gainSm = 1.0f;
    for (auto& d : modDl) d.clear();
    for (auto& d : preDl) d.clear();
    for (auto& d : shimmerDl) d.clear();
    for (auto& d : dl) d.clear();
    for (auto& c : allpass) for (auto& b : c) b.reset();
    for (auto& e : eq) for (auto& b : e) b.reset();
    for (auto& s : svf) s.reset();
    for (auto& s : formantBank) s.reset();
    for (auto& b : fbTone) b.reset();
    reverb.reset();
    convolution.reset();
    phaserFb[0] = phaserFb[1] = 0.0f;
    std::fill (loopL.begin(), loopL.end(), 0.0f);
    std::fill (loopR.begin(), loopR.end(), 0.0f);
    looping = false; loopWrite = 0;
    for (auto& g : grains) g.on = false;
    for (int c = 0; c < 2; ++c) { std::fill (sOla[c].begin(), sOla[c].end(), 0.0f); std::fill (sIn[c].begin(), sIn[c].end(), 0.0f); }
    sFrozen = false;
    hb.fill (0.0f);
    if (oversampler) oversampler->reset();
    for (auto& d : psDl) d.clear();
    psPhase = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        std::fill (dIn[c].begin(), dIn[c].end(), 0.0f);
        std::fill (dOla[c].begin(), dOla[c].end(), 0.0f);
        std::fill (dHist[c].begin(), dHist[c].end(), 0.0f);
    }
    dPos = dHopCount = dFrame = 0;
    for (auto& g : tGrains) g.on = false;
    tTimer = 0.0f; tEnv = 0.0f;
    for (auto& f : tNoise) f.reset();
}

void FxUnit::process (float* l, float* r, int n, int type, const float* p, float mix, double bpm) noexcept
{
    if (type <= 0 || type >= (int) FxType::Count || mix <= 0.0f) return;
    if (type != lastType) { reset(); lastType = type; }

    std::copy (l, l + n, dryL.begin());
    std::copy (r, r + n, dryR.begin());

    if (type <= (int) FxType::FormantEQ)              dynamics (l, r, n, type, p);
    else if (type <= (int) FxType::AutoPan)           modulation (l, r, n, type, p);
    else if (type <= (int) FxType::MultiTapDelay)     delays (l, r, n, type, p, bpm);
    else if (type == (int) FxType::SpectralFreeze)    spectralFreeze (l, r, n, p);
    else if (type == (int) FxType::PitchShifter)      pitchShifter (l, r, n, p);
    else if (type == (int) FxType::SpectralDelay)     spectralDelay (l, r, n, p);
    else if (type == (int) FxType::TextureGenerator)  textureGenerator (l, r, n, p);
    else if (type == (int) FxType::Saturation || type == (int) FxType::Distortion) saturate (l, r, n, type, p);
    else                                              creative (l, r, n, type, p);

    if (mix < 1.0f)
        for (int i = 0; i < n; ++i)
        {
            l[i] = dryL[(size_t) i] + (l[i] - dryL[(size_t) i]) * mix;
            r[i] = dryR[(size_t) i] + (r[i] - dryR[(size_t) i]) * mix;
        }
}

// ---------------------------------------------------------------------------- dynamics & EQ
void FxUnit::dynamics (float* l, float* r, int n, int type, const float* p) noexcept
{
    switch ((FxType) type)
    {
        case FxType::Compressor:
        {
            const float thr = -60.0f + p[0] * 0.6f, ratio = 1.0f + p[1] * 0.19f;
            env.set (0.1f + p[2], 10.0f + p[3] * 10.0f, sr);
            const float makeup = dbToGain (-thr * (1.0f - 1.0f / ratio) * 0.5f);
            for (int i = 0; i < n; ++i)
            {
                const float e = env.process (juce::jmax (std::abs (l[i]), std::abs (r[i])));
                const float over = juce::jmax (0.0f, 20.0f * std::log10 (e + 1.0e-9f) - thr);
                const float g = dbToGain (-over * (1.0f - 1.0f / ratio)) * makeup;
                l[i] *= g; r[i] *= g;
            }
            break;
        }
        case FxType::MultibandComp:
        {
            const float xo = 1000.0f * std::pow (6.0f, p[3] * 0.01f);
            for (int c = 0; c < 2; ++c) { bandLP[c].setLowPass (250.0f, 0.707f, sr); bandHP[c].setHighPass (xo, 0.707f, sr); }
            for (auto& e : envL3) e.set (5.0f, 120.0f, sr);
            const float amt[3] { p[0] * 0.01f, p[1] * 0.01f, p[2] * 0.01f };
            for (int i = 0; i < n; ++i)
            {
                float* ch[2] { l + i, r + i };
                float bandsOut[2][3];
                for (int c = 0; c < 2; ++c)
                {
                    const float x = *ch[c];
                    const float lo = bandLP[c].process (x), hi = bandHP[c].process (x);
                    bandsOut[c][0] = lo; bandsOut[c][2] = hi; bandsOut[c][1] = x - lo - hi;
                }
                for (int b = 0; b < 3; ++b)
                {
                    const float e = envL3[b].process (juce::jmax (std::abs (bandsOut[0][b]), std::abs (bandsOut[1][b])));
                    const float over = juce::jmax (0.0f, 20.0f * std::log10 (e + 1.0e-9f) + 30.0f);
                    const float g = dbToGain (-over * 0.8f * amt[b] + amt[b] * 6.0f);
                    bandsOut[0][b] *= g; bandsOut[1][b] *= g;
                }
                *ch[0] = bandsOut[0][0] + bandsOut[0][1] + bandsOut[0][2];
                *ch[1] = bandsOut[1][0] + bandsOut[1][1] + bandsOut[1][2];
            }
            break;
        }
        case FxType::Limiter:
        {
            const float ceil = dbToGain (-12.0f + p[0] * 0.12f);
            const float rel = std::exp (-1.0f / (0.001f * (10.0f + p[1] * 5.0f) * (float) sr));
            for (int i = 0; i < n; ++i)
            {
                const float pk = juce::jmax (std::abs (l[i]), std::abs (r[i]));
                const float g = pk > ceil ? ceil / pk : 1.0f;
                gainSm = g < gainSm ? g : g + (gainSm - g) * rel;
                l[i] *= gainSm; r[i] *= gainSm;
            }
            break;
        }
        case FxType::Gate:
        {
            const float thr = -80.0f + p[0] * 0.8f, range = dbToGain (-p[1] * 0.8f);
            env.set (0.5f, 10.0f + p[2] * 5.0f, sr);
            for (int i = 0; i < n; ++i)
            {
                const float e = env.process (juce::jmax (std::abs (l[i]), std::abs (r[i])));
                const float g = 20.0f * std::log10 (e + 1.0e-9f) > thr ? 1.0f : range;
                gainSm += (g - gainSm) * 0.01f;
                l[i] *= gainSm; r[i] *= gainSm;
            }
            break;
        }
        case FxType::Deesser:
        {
            const float f = 3000.0f + p[0] * 70.0f;
            xHi[0].setHighPass (f, 0.7f, sr); xHi[1].setHighPass (f, 0.7f, sr);
            env.set (0.5f, 50.0f, sr);
            for (int i = 0; i < n; ++i)
            {
                const float hl = xHi[0].process (l[i]), hr = xHi[1].process (r[i]);
                const float e = env.process (juce::jmax (std::abs (hl), std::abs (hr)));
                const float over = juce::jmax (0.0f, 20.0f * std::log10 (e + 1.0e-9f) + 35.0f);
                const float g = dbToGain (-over * p[1] * 0.01f);
                l[i] += hl * (g - 1.0f); r[i] += hr * (g - 1.0f);
            }
            break;
        }
        case FxType::ParametricEQ:
        {
            const float midF = 200.0f * std::pow (40.0f, p[3] * 0.01f);
            for (int c = 0; c < 2; ++c)
            {
                eq[0][c].setLowShelf (120.0f, (p[0] - 50.0f) * 0.24f, sr);
                eq[1][c].setPeak (midF, 1.0f, (p[1] - 50.0f) * 0.24f, sr);
                eq[2][c].setHighShelf (8000.0f, (p[2] - 50.0f) * 0.24f, sr);
            }
            for (int i = 0; i < n; ++i)
            {
                l[i] = eq[2][0].process (eq[1][0].process (eq[0][0].process (l[i])));
                r[i] = eq[2][1].process (eq[1][1].process (eq[0][1].process (r[i])));
            }
            break;
        }
        case FxType::ResonantFilter:
        {
            const float f = 40.0f * std::pow (450.0f, p[0] * 0.01f), q = 0.5f + p[1] * 0.145f;
            const auto t = p[2] < 33.0f ? SVF::LP : (p[2] < 66.0f ? SVF::BP : SVF::HP);
            const float drive = 1.0f + p[3] * 0.1f;
            svf[0].set (f, q, sr); svf[1].set (f, q, sr);
            for (int i = 0; i < n; ++i)
            {
                l[i] = softClip (svf[0].process (l[i] * drive, t)) / drive * 1.5f;
                r[i] = softClip (svf[1].process (r[i] * drive, t)) / drive * 1.5f;
            }
            break;
        }
        case FxType::FormantEQ:
        {
            const auto v = synth::vowelAt (synth::vowelTable (synth::VoiceType::Female), p[0] * 0.04f);
            const float shift = semisToRatio ((p[2] - 50.0f) * 0.24f), inten = p[1] * 0.01f;
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 5; ++k)
                    formantBank[(size_t) (c * 5 + k)].set (v.freq[(size_t) k] * shift, v.freq[(size_t) k] / v.bw[(size_t) k], sr);
            for (int i = 0; i < n; ++i)
            {
                float yl = 0.0f, yr = 0.0f;
                for (int k = 0; k < 5; ++k)
                {
                    const float g = dbToGain (v.gainDb[(size_t) k]);
                    yl += formantBank[(size_t) k].process (l[i], SVF::BPNorm) * g;
                    yr += formantBank[(size_t) (5 + k)].process (r[i], SVF::BPNorm) * g;
                }
                l[i] += (yl * 2.0f - l[i]) * inten; r[i] += (yr * 2.0f - r[i]) * inten;
            }
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------------------- modulation
void FxUnit::modulation (float* l, float* r, int n, int type, const float* p) noexcept
{
    const float rateHz = 0.03f * std::pow (300.0f, p[0] * 0.01f);   // 0.03..9 Hz
    const float inc = rateHz / (float) sr;
    switch ((FxType) type)
    {
        case FxType::Chorus:
        case FxType::Ensemble:
        {
            const bool ens = type == (int) FxType::Ensemble;
            const float base = (5.0f + p[2] * 0.25f) * 0.001f * (float) sr;
            const float depth = p[1] * 0.01f * (ens ? 3.0f : 4.0f) * 0.001f * (float) sr;
            const float spread = p[3] * 0.01f;
            for (int i = 0; i < n; ++i)
            {
                lfo[0] += inc; if (lfo[0] >= 1.0f) lfo[0] -= 1.0f;
                modDl[0].push (l[i]); modDl[1].push (r[i]);
                float yl = 0.0f, yr = 0.0f;
                const int voicesN = ens ? 3 : 1;
                for (int v = 0; v < voicesN; ++v)
                {
                    const float ph = lfo[0] + (float) v / 3.0f;
                    const float ml = std::sin (kTwoPi * ph), mr = std::sin (kTwoPi * (ph + 0.25f * spread));
                    yl += modDl[0].read (base + depth * (0.5f + 0.5f * ml));
                    yr += modDl[1].read (base + depth * (0.5f + 0.5f * mr));
                }
                l[i] = 0.6f * l[i] + 0.6f * yl / (float) voicesN;
                r[i] = 0.6f * r[i] + 0.6f * yr / (float) voicesN;
            }
            break;
        }
        case FxType::Flanger:
        {
            const float base = (0.5f + p[3] * 0.075f) * 0.001f * (float) sr;
            const float depth = p[1] * 0.01f * base;
            const float fb = (p[2] - 50.0f) * 0.018f;
            for (int i = 0; i < n; ++i)
            {
                lfo[0] += inc; if (lfo[0] >= 1.0f) lfo[0] -= 1.0f;
                const float m = 0.5f + 0.5f * std::sin (kTwoPi * lfo[0]);
                const float dlL = modDl[0].read (base + depth * m), dlR = modDl[1].read (base + depth * (1.0f - m));
                modDl[0].push (l[i] + dlL * fb); modDl[1].push (r[i] + dlR * fb);
                l[i] = 0.7f * (l[i] + dlL); r[i] = 0.7f * (r[i] + dlR);
            }
            break;
        }
        case FxType::Phaser:
        {
            const float centre = 200.0f * std::pow (10.0f, p[3] * 0.01f);
            const float depth = p[1] * 0.01f, fb = p[2] * 0.008f;
            for (int i = 0; i < n; i += 16)
            {
                lfo[0] += inc * 16.0f; if (lfo[0] >= 1.0f) lfo[0] -= 1.0f;
                const float m = std::sin (kTwoPi * lfo[0]);
                for (int c = 0; c < 2; ++c)
                {
                    const float f = centre * std::pow (4.0f, depth * (c == 0 ? m : -m));
                    for (int s = 0; s < 6; ++s) allpass[(size_t) c][(size_t) s].setAllPass (f * (1.0f + 0.35f * (float) s), 0.7f, sr);
                }
                for (int j = i; j < juce::jmin (n, i + 16); ++j)
                {
                    float* ch[2] { l + j, r + j };
                    for (int c = 0; c < 2; ++c)
                    {
                        float y = *ch[c] + phaserFb[c] * fb;
                        for (auto& a : allpass[(size_t) c]) y = a.process (y);
                        phaserFb[c] = y;
                        *ch[c] = 0.6f * (*ch[c] + y);
                    }
                }
            }
            break;
        }
        case FxType::Tremolo:
        case FxType::AutoPan:
        {
            const float rate = 0.1f * std::pow (200.0f, p[0] * 0.01f);
            const float depth = p[1] * 0.01f, shape = p[2] * 0.01f, stereo = p[3] * 0.01f;
            const bool pan = type == (int) FxType::AutoPan;
            for (int i = 0; i < n; ++i)
            {
                lfo[1] += rate / (float) sr; if (lfo[1] >= 1.0f) lfo[1] -= 1.0f;
                auto wave = [shape] (float ph) { const float s = std::sin (kTwoPi * ph); return std::tanh (s * (1.0f + shape * 12.0f)) / std::tanh (1.0f + shape * 12.0f); };
                const float a = wave (lfo[1]);
                if (pan)
                {
                    float gl, gr; panGains (a * depth, gl, gr);
                    l[i] *= gl * 1.41f; r[i] *= gr * 1.41f;
                }
                else
                {
                    const float b = wave (lfo[1] + 0.5f * stereo);
                    l[i] *= 1.0f - depth * (0.5f + 0.5f * a);
                    r[i] *= 1.0f - depth * (0.5f + 0.5f * b);
                }
            }
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------------------- delays & reverbs
void FxUnit::delays (float* l, float* r, int n, int type, const float* p, double bpm) noexcept
{
    const auto t = (FxType) type;
    if (t >= FxType::RoomReverb && t <= FxType::ShimmerReverb)
    {
        juce::Reverb::Parameters rp;
        const float s = p[0] * 0.01f;
        rp.roomSize = t == FxType::RoomReverb ? 0.3f + 0.35f * s : (t == FxType::HallReverb ? 0.7f + 0.29f * s : 0.5f + 0.45f * s);
        rp.damping  = t == FxType::ShimmerReverb ? p[2] * 0.01f : (t == FxType::PlateReverb ? p[1] * 0.006f : p[1] * 0.01f);
        rp.width    = (t == FxType::ShimmerReverb ? p[3] : p[2]) * 0.01f;
        rp.wetLevel = 1.0f; rp.dryLevel = 0.0f;
        reverb.setParameters (rp);

        const float pre = t == FxType::ShimmerReverb ? 0.0f : p[3] * 0.002f * (float) sr;
        const float shimmer = t == FxType::ShimmerReverb ? p[1] * 0.0035f : 0.0f;   // feedback amount (max 0.35)
        const float W = 2048.0f;
        for (int i = 0; i < n; ++i)
        {
            preDl[0].push (l[i]); preDl[1].push (r[i]);
            float il = preDl[0].read (pre), ir = preDl[1].read (pre);
            if (shimmer > 0.0f)
            {
                // octave-up pitch shift of the reverb tail fed back into the reverb input
                shimmerPh += 1.0f / W; if (shimmerPh >= 1.0f) shimmerPh -= 1.0f;
                const float ph2 = shimmerPh + 0.5f >= 1.0f ? shimmerPh - 0.5f : shimmerPh + 0.5f;
                const float w1 = 1.0f - std::abs (shimmerPh * 2.0f - 1.0f), w2 = 1.0f - std::abs (ph2 * 2.0f - 1.0f);
                const float sl = shimmerDl[0].read ((1.0f - shimmerPh) * W) * w1 + shimmerDl[0].read ((1.0f - ph2) * W) * w2;
                const float sr_ = shimmerDl[1].read ((1.0f - shimmerPh) * W) * w1 + shimmerDl[1].read ((1.0f - ph2) * W) * w2;
                // soft-limited injection keeps the reverb -> octave-up -> reverb loop stable at any setting
                il += softClip (sl * shimmer); ir += softClip (sr_ * shimmer);
            }
            l[i] = il; r[i] = ir;
        }
        reverb.processStereo (l, r, n);
        if (shimmer > 0.0f) for (int i = 0; i < n; ++i) { shimmerDl[0].push (softClip (l[i] * 0.5f)); shimmerDl[1].push (softClip (r[i] * 0.5f)); }
        return;
    }
    if (t == FxType::Convolution)
    {
        const float pre = p[0] * 0.002f * (float) sr;
        for (int i = 0; i < n; ++i) { preDl[0].push (l[i]); preDl[1].push (r[i]); l[i] = preDl[0].read (pre); r[i] = preDl[1].read (pre); }
        float* chans[2] { l, r };
        juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
        convolution.process (juce::dsp::ProcessContextReplacing<float> (block));
        const float w = p[1] * 0.02f;
        for (int i = 0; i < n; ++i) { const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (l[i] - r[i]) * w; l[i] = m + s; r[i] = m - s; }
        return;
    }

    // time: synced divisions (Sync > 50 %) or free 1..2000 ms
    float timeS;
    const bool synced = (t == FxType::StereoDelay || t == FxType::PingPongDelay) && p[3] > 50.0f;
    if (synced)
    {
        const int idx = juce::jlimit (0, 9, (int) (p[0] * 0.0999f));
        timeS = (float) (choices::rateToBeats (idx) * 60.0 / juce::jmax (30.0, bpm));
    }
    else timeS = 0.001f * std::pow (2000.0f, p[0] * 0.01f);
    const float d = juce::jlimit (1.0f, 2.0f * (float) sr, timeS * (float) sr);
    const float fb = p[1] * 0.0095f;
    const float toneP = t == FxType::MultiTapDelay ? p[3] : (t == FxType::TapeDelay ? 40.0f : p[2]);
    fbTone[0].setLowPass (500.0f * std::pow (36.0f, toneP * 0.01f), 0.6f, sr);
    fbTone[1].setLowPass (500.0f * std::pow (36.0f, toneP * 0.01f), 0.6f, sr);

    for (int i = 0; i < n; ++i)
    {
        const float xl = l[i], xr = r[i];
        switch (t)
        {
            case FxType::StereoDelay:
            {
                const float yl = dl[0].read (d), yr = dl[1].read (d * 1.02f);
                dl[0].push (xl + fbTone[0].process (yl) * fb);
                dl[1].push (xr + fbTone[1].process (yr) * fb);
                l[i] = yl; r[i] = yr;
                break;
            }
            case FxType::PingPongDelay:
            {
                const float yl = dl[0].read (d), yr = dl[1].read (d);
                dl[0].push (0.5f * (xl + xr) + fbTone[0].process (yr) * fb);
                dl[1].push (fbTone[1].process (yl) * fb);
                l[i] = yl; r[i] = yr;
                break;
            }
            case FxType::TapeDelay:
            {
                wowPh += 0.7f / (float) sr; if (wowPh >= 1.0f) wowPh -= 1.0f;
                const float wow = 1.0f + p[2] * 0.0003f * std::sin (kTwoPi * wowPh) + p[2] * 0.00005f * rng.bi();
                const float drive = 1.0f + p[3] * 0.05f;
                const float yl = dl[0].read (d * wow), yr = dl[1].read (d * wow * 1.003f);
                dl[0].push (xl + softClip (fbTone[0].process (yl) * fb * drive) / drive);
                dl[1].push (xr + softClip (fbTone[1].process (yr) * fb * drive) / drive);
                l[i] = yl; r[i] = yr;
                break;
            }
            case FxType::MultiTapDelay:
            {
                const float spread = p[2] * 0.01f;
                float yl = 0.0f, yr = 0.0f;
                static const float taps[4] { 0.25f, 0.5f, 0.75f, 1.0f };
                for (int k = 0; k < 4; ++k)
                {
                    const float v = dl[0].read (d * taps[k]) * (1.0f - 0.15f * (float) k);
                    const float pan = (k % 2 == 0 ? -1.0f : 1.0f) * spread;
                    yl += v * (1.0f - pan) * 0.5f; yr += v * (1.0f + pan) * 0.5f;
                }
                dl[0].push (0.5f * (xl + xr) + fbTone[0].process (dl[0].read (d)) * fb);
                l[i] = yl; r[i] = yr;
                break;
            }
            default: break;
        }
    }
}

// ---------------------------------------------------------------------------- creative
void FxUnit::creative (float* l, float* r, int n, int type, const float* p) noexcept
{
    const auto t = (FxType) type;
    const int loopSize = (int) loopL.size();

    switch (t)
    {
        case FxType::BitCrusher:
        {
            const float levels = std::exp2 (16.0f - p[0] * 0.14f);
            const int down = 1 + (int) (p[1] * 0.31f);
            for (int i = 0; i < n; ++i)
            {
                if (++crushCount >= down)
                {
                    crushCount = 0;
                    crushHold[0] = std::round (l[i] * levels) / levels;
                    crushHold[1] = std::round (r[i] * levels) / levels;
                }
                l[i] = crushHold[0]; r[i] = crushHold[1];
            }
            break;
        }
        case FxType::RingMod:
        {
            const float f = 20.0f * std::pow (100.0f, p[0] * 0.01f);
            for (int i = 0; i < n; ++i)
            {
                ringPh += f / (float) sr; if (ringPh >= 1.0f) ringPh -= 1.0f;
                const float m = std::sin (kTwoPi * ringPh);
                l[i] *= m; r[i] *= m;
            }
            break;
        }
        case FxType::FreqShifter:
        {
            // Hilbert transformer: two 4-stage all-pass chains with ~90 deg phase difference (Niemitalo)
            static const float ca[4] { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f };
            static const float cb[4] { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
            const float shift = (p[0] - 50.0f) * 20.0f, fb = p[1] * 0.009f;
            for (int i = 0; i < n; ++i)
            {
                const float x = 0.5f * (l[i] + r[i]) + hilbState[0][0] * fb;
                float a = x, b = x;
                for (int k = 0; k < 4; ++k)
                {
                    // second-order all-pass in z^-2: y = c^2 (x + y[n-2]) - x[n-2]
                    float* sa = hb.data() + k * 4;          // x1 x2 y1 y2, path A
                    float* sb = hb.data() + 16 + k * 4;     // path B
                    const float ya = ca[k] * ca[k] * (a + sa[3]) - sa[1];
                    sa[1] = sa[0]; sa[0] = a; sa[3] = sa[2]; sa[2] = ya; a = ya;
                    const float yb = cb[k] * cb[k] * (b + sb[3]) - sb[1];
                    sb[1] = sb[0]; sb[0] = b; sb[3] = sb[2]; sb[2] = yb; b = yb;
                }
                const float bd = hilbState[1][0]; hilbState[1][0] = b;   // one-sample delay on path B
                shiftPh += shift / (float) sr; shiftPh -= std::floor (shiftPh);
                const float y = a * std::cos (kTwoPi * shiftPh) - bd * std::sin (kTwoPi * shiftPh);
                hilbState[0][0] = y;
                l[i] = y; r[i] = y;
            }
            break;
        }
        case FxType::Glitch:
        case FxType::Reverse:
        case FxType::GranularFX:
        {
            for (int i = 0; i < n; ++i)
            {
                loopL[(size_t) loopWrite] = l[i]; loopR[(size_t) loopWrite] = r[i];
                loopWrite = (loopWrite + 1) % loopSize;

                if (t == FxType::Glitch)
                {
                    const int slice = (int) ((0.03f + p[0] * 0.0047f) * (float) sr);
                    if (! looping && (loopWrite % slice) == 0 && rng.uni() < p[1] * 0.01f)
                    {
                        looping = true; loopLen = slice; loopPos = 0; loopRepeat = 1 + (int) (p[2] * 0.07f);
                    }
                    if (looping)
                    {
                        const int start = (loopWrite - loopLen * 2 + loopSize * 4) % loopSize;
                        const int idx = (start + loopPos) % loopSize;
                        const float fade = juce::jmin (1.0f, (float) juce::jmin (loopPos, loopLen - loopPos) / 64.0f);
                        l[i] = loopL[(size_t) idx] * fade; r[i] = loopR[(size_t) idx] * fade;
                        if (++loopPos >= loopLen) { loopPos = 0; if (--loopRepeat <= 0) looping = false; }
                    }
                }
                else if (t == FxType::Reverse)
                {
                    const int len = (int) ((0.1f + p[0] * 0.009f) * (float) sr);
                    const int phase = loopWrite % len;
                    const int idx = (loopWrite - 2 * phase - 1 + loopSize * 4) % loopSize;   // previous chunk, backwards
                    const float fade = juce::jmin (1.0f, (float) juce::jmin (phase, len - phase) / 256.0f);
                    l[i] = loopL[(size_t) idx] * fade; r[i] = loopR[(size_t) idx] * fade;
                }
                else // granular FX
                {
                    const float size = (0.02f + p[0] * 0.0028f) * (float) sr;
                    const float dens = 2.0f + p[1] * 0.58f;
                    const float pitch = std::exp2 ((p[2] - 50.0f) * 0.24f / 12.0f);
                    grainTimer -= 1.0f;
                    if (grainTimer <= 0.0f)
                    {
                        grainTimer += (float) sr / dens * (0.7f + 0.6f * rng.uni());
                        for (auto& g : grains)
                            if (! g.on)
                            {
                                g.on = true; g.age = 0; g.len = (int) size; g.inc = pitch;
                                g.pos = (double) ((loopWrite - (int) (size * 2.2f) - (int) (rng.uni() * 0.2f * (float) sr) + loopSize * 4) % loopSize);
                                const float pan = rng.bi() * p[3] * 0.01f;
                                g.pl = std::sqrt (0.5f * (1.0f - pan)); g.pr = std::sqrt (0.5f * (1.0f + pan));
                                break;
                            }
                    }
                    float yl = 0.0f, yr = 0.0f;
                    for (auto& g : grains)
                    {
                        if (! g.on) continue;
                        const float w = std::sin (kPi * (float) g.age / (float) g.len);
                        const int ip = ((int) g.pos) % loopSize;
                        yl += loopL[(size_t) ip] * w * g.pl; yr += loopR[(size_t) ip] * w * g.pr;
                        g.pos += g.inc; if (g.pos >= loopSize) g.pos -= loopSize;
                        if (++g.age >= g.len) g.on = false;
                    }
                    l[i] = yl; r[i] = yr;
                }
            }
            break;
        }
        default: break;
    }
}

void FxUnit::spectralFreeze (float* l, float* r, int n, const float* p) noexcept
{
    using C = juce::dsp::Complex<float>;
    const bool freeze = p[0] > 50.0f;
    const float blur = p[1] * 0.01f;
    float* ch[2] { l, r };
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < 2; ++c)
        {
            sIn[c][(size_t) sPos] = ch[c][i];
            ch[c][i] = sOla[c][(size_t) sPos];
            sOla[c][(size_t) sPos] = 0.0f;
        }
        sPos = (sPos + 1) & (kSN - 1);
        if (++sHopCount < kSH) continue;
        sHopCount = 0;

        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < kSN; ++k) { sTmp[(size_t) 2 * k] = sIn[c][(size_t) ((sPos + k) & (kSN - 1))] * sWin[(size_t) k]; sTmp[(size_t) 2 * k + 1] = 0.0f; }
            sfft->perform (reinterpret_cast<const C*> (sTmp.data()), reinterpret_cast<C*> (sBuf.data()), false);
            for (int k = 0; k <= kSN / 2; ++k)
            {
                const float re = sBuf[(size_t) 2 * k], im = sBuf[(size_t) 2 * k + 1];
                if (! (freeze && sFrozen)) sMag[c][(size_t) k] = std::hypot (re, im);   // capture until frozen
                float mag = sMag[c][(size_t) k];
                float ph = std::atan2 (im, re);
                if (freeze)
                {
                    ph = rng.uni() * kTwoPi;                                   // random phase = smooth, static texture
                    mag *= 1.0f + blur * 0.5f * rng.bi();                       // blur = spectral shimmer
                }
                sBuf[(size_t) 2 * k] = mag * std::cos (ph); sBuf[(size_t) 2 * k + 1] = mag * std::sin (ph);
                if (k > 0 && k < kSN / 2) { sBuf[(size_t) 2 * (kSN - k)] = sBuf[(size_t) 2 * k]; sBuf[(size_t) 2 * (kSN - k) + 1] = -sBuf[(size_t) 2 * k + 1]; }
            }
            sfft->perform (reinterpret_cast<const C*> (sBuf.data()), reinterpret_cast<C*> (sTmp.data()), true);
            for (int k = 0; k < kSN; ++k)
                sOla[c][(size_t) ((sPos + k) & (kSN - 1))] += sTmp[(size_t) 2 * k] * sWin[(size_t) k] * 0.5f;
        }
        sFrozen = freeze;
    }
}

// ---------------------------------------------------------------------------- saturation / distortion at 4x oversampling
void FxUnit::saturate (float* l, float* r, int n, int type, const float* p) noexcept
{
    const auto t = (FxType) type;
    const float drive = 1.0f + p[0] * (t == FxType::Distortion ? 0.5f : 0.15f);
    const float out = dbToGain (((t == FxType::Distortion ? p[3] : p[2]) - 50.0f) * 0.24f);
    const int kind = t == FxType::Distortion ? (p[2] < 33.0f ? 0 : (p[2] < 66.0f ? 1 : 2)) : 0;
    const float tone = 800.0f * std::pow (20.0f, p[1] * 0.01f);
    const double osRate = sr * (double) oversampler->getOversamplingFactor();
    svf[0].set (tone, 0.7f, osRate); svf[1].set (tone, 0.7f, osRate);
    const float norm = kind == 0 ? 1.0f / std::tanh (drive) : 1.0f;

    float* chans[2] { l, r };
    juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    for (size_t c = 0; c < 2; ++c)
    {
        float* d = up.getChannelPointer (c);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            float x = d[i] * drive;
            if (kind == 0) x = std::tanh (x);
            else if (kind == 1) x = juce::jlimit (-1.0f, 1.0f, x);
            else { for (int k = 0; k < 8 && std::abs (x) > 1.0f; ++k) x = x > 0.0f ? 2.0f - x : -2.0f - x; }
            d[i] = svf[c].process (x, SVF::LP) * out * norm;
        }
    }
    oversampler->processSamplesDown (block);
}

// ---------------------------------------------------------------------------- pitch shifter (rotating dual tap)
void FxUnit::pitchShifter (float* l, float* r, int n, const float* p) noexcept
{
    const float semis = std::round ((p[0] - 50.0f) * 0.24f) + (p[1] - 50.0f) * 0.01f;   // -12..+12 st, +-0.5 st fine
    const float ratio = semisToRatio (semis);
    const float window = (0.02f + p[2] * 0.0008f) * (float) sr;                             // 20..100 ms
    const float fb = p[3] * 0.006f;
    const float inc = (1.0f - ratio) / window;                                             // delay change per sample, normalised
    float* ch[2] { l, r };
    for (int i = 0; i < n; ++i)
    {
        psPhase += inc;
        psPhase -= std::floor (psPhase);
        const float ph2 = psPhase + 0.5f >= 1.0f ? psPhase - 0.5f : psPhase + 0.5f;
        const float w1 = std::sin (kPi * psPhase), w2 = std::sin (kPi * ph2);   // equal-power crossfade
        for (int c = 0; c < 2; ++c)
        {
            const float y = psDl[c].read (psPhase * window + 1.0f) * w1 + psDl[c].read (ph2 * window + 1.0f) * w2;
            psDl[c].push (ch[c][i] + y * fb);
            ch[c][i] = y;
        }
    }
}

// ---------------------------------------------------------------------------- spectral delay
void FxUnit::spectralDelay (float* l, float* r, int n, const float* p) noexcept
{
    using C = juce::dsp::Complex<float>;
    const int nb = kDN / 2 + 1;
    const float maxFrames = 2.0f + p[0] * 0.01f * (float) (kDFrames - 3);      // up to ~1 s at 44.1 kHz
    const float tilt = (p[1] - 50.0f) * 0.02f;                                 // -1 = highs first, +1 = highs last
    const float fb = p[2] * 0.0085f;
    const float damp = p[3] * 0.01f;
    float* ch[2] { l, r };

    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < 2; ++c)
        {
            dIn[c][(size_t) dPos] = ch[c][i];
            ch[c][i] = dOla[c][(size_t) dPos];
            dOla[c][(size_t) dPos] = 0.0f;
        }
        dPos = (dPos + 1) & (kDN - 1);
        if (++dHopCount < kDH) continue;
        dHopCount = 0;

        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < kDN; ++k)
            {
                dTmp[(size_t) 2 * k] = dIn[c][(size_t) ((dPos + k) & (kDN - 1))] * dWin[(size_t) k];
                dTmp[(size_t) 2 * k + 1] = 0.0f;
            }
            dfft->perform (reinterpret_cast<const C*> (dTmp.data()), reinterpret_cast<C*> (dSpec.data()), false);

            float* cur = dHist[c].data() + (size_t) dFrame * (size_t) nb * 2;
            for (int k = 0; k < nb; ++k)
            {
                // each bin gets a frequency-dependent delay (in STFT frames) with its own feedback loop
                const float f = (float) k / (float) (nb - 1);
                const float shape = juce::jlimit (0.0f, 1.0f, 0.5f + tilt * (f - 0.5f) * 2.0f);
                const int d = juce::jlimit (1, kDFrames - 1, (int) std::lround (1.0f + shape * (maxFrames - 1.0f)));
                const int srcFrame = (dFrame - d + kDFrames) % kDFrames;
                const float* old = dHist[c].data() + (size_t) srcFrame * (size_t) nb * 2;
                const float g = fb * (1.0f - damp * f);
                const float re = old[2 * k], im = old[2 * k + 1];
                cur[2 * k]     = dSpec[(size_t) 2 * k] + re * g;       // history = input + feedback
                cur[2 * k + 1] = dSpec[(size_t) 2 * k + 1] + im * g;
                dSpec[(size_t) 2 * k] = re;                            // output = delayed bin
                dSpec[(size_t) 2 * k + 1] = im;
            }
            for (int k = 1; k < kDN / 2; ++k)
            {
                dSpec[(size_t) 2 * (kDN - k)] = dSpec[(size_t) 2 * k];
                dSpec[(size_t) 2 * (kDN - k) + 1] = -dSpec[(size_t) 2 * k + 1];
            }
            dfft->perform (reinterpret_cast<const C*> (dSpec.data()), reinterpret_cast<C*> (dTmp.data()), true);
            for (int k = 0; k < kDN; ++k)
                dOla[c][(size_t) ((dPos + k) & (kDN - 1))] += dTmp[(size_t) 2 * k] * dWin[(size_t) k] * 0.5f;
        }
        dFrame = (dFrame + 1) % kDFrames;
    }
}

// ---------------------------------------------------------------------------- texture generator
void FxUnit::textureGenerator (float* l, float* r, int n, const float* p) noexcept
{
    // Input-driven ambience: long, harmonically pitched grains taken from the recent input,
    // plus breathy band-limited noise that follows the input envelope.
    const int loopSize = (int) loopL.size();
    const float dens = 1.0f + p[0] * 0.3f;                                // 1..31 grains/s
    const float size = (0.08f + p[1] * 0.0072f) * (float) sr;             // 80..800 ms
    const float harm = p[2] * 0.01f;
    const float air = p[3] * 0.01f;
    static const float intervals[] { 0.0f, 12.0f, 7.0f, 19.0f, -12.0f, 24.0f };
    tNoise[0].set (3500.0f, 0.8f, sr); tNoise[1].set (5200.0f, 0.8f, sr);

    for (int i = 0; i < n; ++i)
    {
        loopL[(size_t) loopWrite] = l[i]; loopR[(size_t) loopWrite] = r[i];
        loopWrite = (loopWrite + 1) % loopSize;
        const float a = 0.5f * (std::abs (l[i]) + std::abs (r[i]));
        tEnv += (a - tEnv) * (a > tEnv ? 0.01f : 0.0005f);

        tTimer -= 1.0f;
        if (tTimer <= 0.0f)
        {
            tTimer += (float) sr / dens * (0.6f + 0.8f * rng.uni());
            for (auto& g : tGrains)
                if (! g.on)
                {
                    const int pick = (int) (rng.uni() * (1.0f + harm * 5.0f)) % 6;
                    g.on = true; g.age = 0; g.len = juce::jmax (64, (int) (size * (0.7f + 0.6f * rng.uni())));
                    g.inc = std::exp2 (intervals[pick] / 12.0f);
                    const int back = (int) (size * 2.0f * (float) juce::jmax (1.0, g.inc)) + (int) (rng.uni() * 0.5f * (float) sr);
                    g.pos = (double) ((loopWrite - back + loopSize * 4) % loopSize);
                    const float pan = rng.bi() * 0.9f;
                    g.pl = std::sqrt (0.5f * (1.0f - pan)); g.pr = std::sqrt (0.5f * (1.0f + pan));
                    break;
                }
        }
        float yl = 0.0f, yr = 0.0f;
        for (auto& g : tGrains)
        {
            if (! g.on) continue;
            const float w = std::sin (kPi * (float) g.age / (float) g.len);
            const float wh = w * w;
            const int ip = ((int) g.pos) % loopSize;
            yl += loopL[(size_t) ip] * wh * g.pl;
            yr += loopR[(size_t) ip] * wh * g.pr;
            g.pos += g.inc; if (g.pos >= loopSize) g.pos -= loopSize;
            if (++g.age >= g.len) g.on = false;
        }
        const float nl = tNoise[0].process (rng.bi(), SVF::BPNorm), nr = tNoise[1].process (rng.bi(), SVF::BPNorm);
        l[i] = yl * 0.5f + nl * tEnv * air * 2.0f;
        r[i] = yr * 0.5f + nr * tEnv * air * 2.0f;
    }
}

// ============================================================================ FxRack
FxRack::FxRack (const Params& p) : P (p)
{
    for (int s = 0; s < kNumFxSlots; ++s)
    {
        const juce::String x = "fx" + juce::String (s + 1) + "_";
        sh[(size_t) s] = { &P.h (x + "type"), &P.h (x + "on"), &P.h (x + "p1"), &P.h (x + "p2"), &P.h (x + "p3"), &P.h (x + "p4"), &P.h (x + "mix") };
    }
    routing = &P.h ("fx_routing");
}

void FxRack::prepare (double sampleRate, int maxBlock)
{
    for (auto& u : units) u.prepare (sampleRate, maxBlock);
    for (auto* v : { &tmpL, &tmpR, &accL, &accR }) v->assign ((size_t) maxBlock, 0.0f);
}

void FxRack::reset() { for (auto& u : units) u.reset(); }

void FxRack::process (float* l, float* r, const float* auxL, const float* auxR, int n, double bpm) noexcept
{
    auto runSlot = [&] (int s, float* bl, float* br, float mixOverride = -1.0f)
    {
        const auto& h = sh[(size_t) s];
        if (! P.on (*h.on)) return;
        const float pr[4] { P.get (*h.p1), P.get (*h.p2), P.get (*h.p3), P.get (*h.p4) };
        units[(size_t) s].process (bl, br, n, P.idx (*h.type), pr, mixOverride >= 0.0f ? mixOverride : P.get (*h.mix) * 0.01f, bpm);
    };
    auto active = [&] (int s) { return P.on (*sh[(size_t) s].on) && P.idx (*sh[(size_t) s].type) > 0; };

    switch (P.idx (*routing))
    {
        case 0: // Serial: aux joins at the input
        {
            for (int i = 0; i < n; ++i) { l[i] += auxL[i]; r[i] += auxR[i]; }
            for (int s = 0; s < kNumFxSlots; ++s) runSlot (s, l, r);
            break;
        }
        case 1: // Parallel: every slot gets the same input, outputs are averaged
        {
            for (int i = 0; i < n; ++i) { l[i] += auxL[i]; r[i] += auxR[i]; }
            std::fill (accL.begin(), accL.begin() + n, 0.0f); std::fill (accR.begin(), accR.begin() + n, 0.0f);
            int count = 0;
            for (int s = 0; s < kNumFxSlots; ++s)
            {
                if (! active (s)) continue;
                std::copy (l, l + n, tmpL.begin()); std::copy (r, r + n, tmpR.begin());
                runSlot (s, tmpL.data(), tmpR.data());
                for (int i = 0; i < n; ++i) { accL[(size_t) i] += tmpL[(size_t) i]; accR[(size_t) i] += tmpR[(size_t) i]; }
                ++count;
            }
            if (count > 0)
            {
                const float g = 1.0f / std::sqrt ((float) count);
                for (int i = 0; i < n; ++i) { l[i] = accL[(size_t) i] * g; r[i] = accR[(size_t) i] * g; }
            }
            break;
        }
        default: // Hybrid: slots 1-4 are inserts in series, 5-8 are parallel "space" returns fed by chain + aux
        {
            for (int s = 0; s < 4; ++s) runSlot (s, l, r);
            std::fill (accL.begin(), accL.begin() + n, 0.0f); std::fill (accR.begin(), accR.begin() + n, 0.0f);
            for (int s = 4; s < kNumFxSlots; ++s)
            {
                if (! active (s)) continue;
                for (int i = 0; i < n; ++i) { tmpL[(size_t) i] = l[i] + auxL[i]; tmpR[(size_t) i] = r[i] + auxR[i]; }
                runSlot (s, tmpL.data(), tmpR.data(), 1.0f);           // 100 % wet return...
                const float ret = P.get (*sh[(size_t) s].mix) * 0.01f;  // ...scaled by the slot's mix (return level)
                for (int i = 0; i < n; ++i) { accL[(size_t) i] += tmpL[(size_t) i] * ret; accR[(size_t) i] += tmpR[(size_t) i] * ret; }
            }
            for (int i = 0; i < n; ++i) { l[i] += accL[(size_t) i]; r[i] += accR[(size_t) i]; }
            break;
        }
    }
}
}
