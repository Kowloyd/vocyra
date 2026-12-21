#include "VoiceProcessor.h"

namespace vocyra::dsp
{
namespace { constexpr int kCtrl = 64; }

VoiceProcessor::VoiceProcessor (const Params& p) : P (p)
{
    on = &P.h ("vp_on"); key = &P.h ("vp_key"); scale = &P.h ("vp_scale"); mask = &P.h ("vp_customMask");
    corr = &P.h ("vp_correction"); strength = &P.h ("vp_strength"); retune = &P.h ("vp_retune"); humanize = &P.h ("vp_humanize");
    drift = &P.h ("vp_drift"); transition = &P.h ("vp_transition"); shift = &P.h ("vp_shift"); fine = &P.h ("vp_fine");
    formant = &P.h ("vp_formant"); preserve = &P.h ("vp_preserve"); throatP = &P.h ("vp_throat"); size = &P.h ("vp_size");
    vibRate = &P.h ("vp_vibRate"); vibDepth = &P.h ("vp_vibDepth"); vibDelay = &P.h ("vp_vibDelay"); vibVar = &P.h ("vp_vibVar");
    breath = &P.h ("vp_breath"); brightP = &P.h ("vp_bright"); reso = &P.h ("vp_reso");
    compOn = &P.h ("vp_compOn"); compThresh = &P.h ("vp_compThresh"); compRatio = &P.h ("vp_compRatio");
    gateOn = &P.h ("vp_gateOn"); gateThresh = &P.h ("vp_gateThresh"); gateRatio = &P.h ("vp_gateRatio");
    deessOn = &P.h ("vp_deessOn"); deess = &P.h ("vp_deess"); transient = &P.h ("vp_transient"); sat = &P.h ("vp_sat");
    mix = &P.h ("vp_mix");
}

void VoiceProcessor::prepare (double sampleRate, int)
{
    sr = sampleRate;
    yin.prepare (sr * 0.5, 1024, 128);     // detection at half rate: 4x cheaper, still accurate to ~1100 Hz
    yin.setRange (70.0f, 1100.0f);
    analyzer.prepare (sr);
    shifter.prepare (sr, analyzer);

    const int ringLen = analyzer.latencySamples() / kCtrl + 8;
    ratioRing.assign ((size_t) ringLen, 1.0f);
    formantRing.assign ((size_t) ringLen, 1.0f);

    envGate.set (1.0f, 120.0f, sr);
    envComp.set (8.0f, 120.0f, sr);
    envDeess.set (1.0f, 60.0f, sr);
    envFast.set (0.5f, 30.0f, sr);
    envSlow.set (25.0f, 200.0f, sr);
    envBreath.set (10.0f, 150.0f, sr);
    hpBreath.setHighPass (2500.0f, 0.7f, sr);
    deessHP.setHighPass (5500.0f, 0.7f, sr);
    reset();
}

void VoiceProcessor::reset()
{
    analyzer.reset();
    shifter.reset();
    std::fill (ratioRing.begin(), ratioRing.end(), 1.0f);
    std::fill (formantRing.begin(), formantRing.end(), 1.0f);
    ctrlWrite = 0;
    targetSm = 0.0f; lastTarget = -1.0f; stability = 0.0f; devLow = 0.0f; transitionPos = 1.0f;
    throat.reset(); presence.reset(); bright.reset(); hpBreath.reset(); deessHP.reset();
    envGate.reset(); envComp.reset(); envDeess.reset(); envFast.reset(); envSlow.reset(); envBreath.reset();
    compGainSm = gateGainSm = 1.0f;
}

void VoiceProcessor::updateFilters() noexcept
{
    throat.setPeak (520.0f, 0.9f, (P.get (*throatP) - 50.0f) * 0.2f, sr);
    presence.setPeak (3000.0f, 1.2f, P.get (*reso) * 0.1f, sr);
    bright.setHighShelf (6000.0f, P.get (*brightP), sr);
}

float VoiceProcessor::computeTargetCents (float detCents, int len) noexcept
{
    const int mode = P.idx (*corr);              // Natural Soft Hard Robotic Manual
    if (mode == 4) { targetMidi.store (detCents * 0.01f); return detCents; }

    const float detMidi = detCents * 0.01f;
    const uint16_t m = scaleMask (P.idx (*scale), P.idx (*mask));
    const int k = P.idx (*key);

    int note = quantizeToScale (detMidi, k, m);
    if (lastTarget >= 0.0f && std::abs (detMidi - lastTarget) < 0.62f && inScale ((int) lastTarget, k, m))
        note = (int) lastTarget;                                    // hysteresis: avoid flicker between notes

    const float dt = (float) len / (float) sr;
    if ((float) note != lastTarget)
    {
        transitionFrom = lastTarget < 0.0f ? (float) note : (transitionPos >= 1.0f ? lastTarget : transitionFrom);
        transitionPos = 0.0f;
        stability = 0.0f;
        lastTarget = (float) note;
    }
    const float transMs = P.get (*transition);
    transitionPos = transMs <= 0.5f ? 1.0f : juce::jmin (1.0f, transitionPos + dt / (transMs * 0.001f));
    const float tp = transitionPos * transitionPos * (3.0f - 2.0f * transitionPos);
    const float target = (transitionFrom + ((float) note - transitionFrom) * tp) * 100.0f;
    stability = juce::jmin (1.0f, stability + dt / 0.35f);

    float retuneMs = P.get (*retune);
    float human = P.get (*humanize) * 0.01f;
    float str = P.get (*strength) * 0.01f;
    if (mode == 1) retuneMs *= 2.5f;
    if (mode == 2) { retuneMs = 0.0f; human *= 0.3f; }
    if (mode == 3) { retuneMs = 0.0f; human = 0.0f; str = 1.0f; }

    // humanize: slow down correction on sustained notes so natural movement survives
    const float effRetune = retuneMs * (1.0f + 6.0f * human * stability);
    const float corrNow = target - detCents;
    const float a = effRetune <= 0.5f ? 1.0f : 1.0f - std::exp (-dt / (effRetune * 0.001f));
    targetSm += (corrNow - targetSm) * a;

    // drift correction: remove the slow component of the residual deviation
    const float residual = -(corrNow - targetSm * str);
    devLow += (residual - devLow) * (1.0f - std::exp (-dt * kTwoPi * 1.5f));
    const float driftFix = -P.get (*drift) * 0.01f * (1.0f - str) * devLow;

    targetMidi.store ((float) note);
    return detCents + targetSm * str + driftFix;
}

void VoiceProcessor::process (const float* in, float* out, int n) noexcept
{
    const bool enabled = P.on (*on);
    updateFilters();

    const int L = analyzer.latencySamples();
    const int ringLen = (int) ratioRing.size();
    const int delayBlocks = L / kCtrl;

    float peak = 0.0f;
    for (int pos = 0; pos < n; pos += kCtrl)
    {
        const int len = juce::jmin (kCtrl, n - pos);
        const float* x = in + pos;

        // --------------------------------------------------- detection (2x decimated)
        for (int i = 0; i < len; ++i)
        {
            peak = juce::jmax (peak, std::abs (x[i]));
            decimPhase ^= 1;
            if (decimPhase != 0) yin.push (0.5f * (x[i] + decimPrev));
            decimPrev = x[i];
            // zero-crossing rate -> crude formant / brightness follower
            if ((x[i] >= 0.0f) != (prevSample >= 0.0f)) zcRate += 1.0f;
            prevSample = x[i];
            envFollow = envBreath.process (x[i]);
        }
        const auto& r = yin.latest();
        voiced = r.voiced && r.rms > 0.003f;
        currentDetectedHz = voiced ? r.hz : 0.0f;
        analyzer.setPitch (r.hz, voiced);
        analyzer.push (x, len);

        // --------------------------------------------------- control (computed now, applied after latency)
        float ratio = semisToRatio (P.get (*shift) + P.get (*fine) * 0.01f);
        const float dt = (float) len / (float) sr;
        if (voiced)
        {
            const float detCents = hzToMidi (r.hz) * 100.0f;
            detectedMidi.store (detCents * 0.01f);
            const float outCents = computeTargetCents (detCents, len);

            // vibrato generation
            vibOnset += dt;
            const float delayS = P.get (*vibDelay) * 0.001f;
            const float onsetGain = juce::jlimit (0.0f, 1.0f, (vibOnset - delayS) / 0.3f);
            const float var = P.get (*vibVar) * 0.01f;
            vibVarState += (rng.bi() - vibVarState) * 0.02f;
            const float rate = P.get (*vibRate) * (1.0f + var * 0.25f * vibVarState);
            vibPhase += kTwoPi * rate * dt;
            if (vibPhase > kTwoPi) vibPhase -= kTwoPi;
            const float vibCents = P.get (*vibDepth) * (1.0f + var * 0.3f * vibVarState) * onsetGain * std::sin (vibPhase);

            ratio *= std::exp2 ((outCents - detCents + vibCents) / 1200.0f);
            pitchFollow = juce::jlimit (0.0f, 1.0f, (detCents * 0.01f - 36.0f) / 48.0f);
        }
        else
        {
            vibOnset = 0.0f;
            stability = 0.0f;
        }
        // formant factor: explicit shift, follow pitch when not preserving, tract size
        const float pitchSemis = 12.0f * std::log2 (ratio);
        const float preserveAmt = P.get (*preserve) * 0.01f;
        const float fSemis = P.get (*formant) + (1.0f - preserveAmt) * pitchSemis;
        const float fFactor = semisToRatio (fSemis) * (100.0f / juce::jmax (50.0f, P.get (*size)));

        ratioRing[(size_t) (ctrlWrite % ringLen)] = enabled ? ratio : 1.0f;
        formantRing[(size_t) (ctrlWrite % ringLen)] = enabled ? fFactor : 1.0f;
        const int64_t readIdx = juce::jmax<int64_t> (0, ctrlWrite - delayBlocks);
        shifter.setRatio (ratioRing[(size_t) (readIdx % ringLen)], formantRing[(size_t) (readIdx % ringLen)]);
        ++ctrlWrite;

        shifter.process (out + pos, len, analyzer.writePos() - len);
    }

    zcRate *= 0.5f;
    formantFollow = juce::jlimit (0.0f, 1.0f, zcRate / (float) juce::jmax (1, n) * 4.0f);
    inputLevel.store (peak);
    if (! voiced) pitchFollow *= 0.999f;
    if (! enabled) return;

    // ------------------------------------------------------- tone + breath + dynamics
    const float br = P.get (*breath) * 0.01f;
    const bool doGate = P.on (*gateOn), doComp = P.on (*compOn), doDeess = P.on (*deessOn);
    const float gThresh = P.get (*gateThresh), gRatio = P.get (*gateRatio);
    const float cThresh = P.get (*compThresh), cRatio = P.get (*compRatio);
    const float makeup = dbToGain ((-cThresh) * (1.0f - 1.0f / cRatio) * 0.5f);
    const float deAmt = P.get (*deess) * 0.01f;
    const float trans = P.get (*transient) * 0.01f;
    const float drive = 1.0f + P.get (*sat) * 0.09f;
    const float satMix = P.get (*sat) * 0.01f;
    const float wet = P.get (*mix) * 0.01f;

    for (int i = 0; i < n; ++i)
    {
        float y = out[i];
        const float dry = y;
        y = bright.process (presence.process (throat.process (y)));

        if (br > 0.0f)
        {
            const float e = envBreath.env;
            y += hpBreath.process (rng.bi()) * e * br * 0.6f;
        }
        if (doGate)
        {
            const float lvl = 20.0f * std::log10 (envGate.process (y) + 1.0e-9f);
            const float under = juce::jmax (0.0f, gThresh - lvl);
            const float g = dbToGain (-under * (gRatio - 1.0f));
            gateGainSm += (g - gateGainSm) * (g < gateGainSm ? 0.002f : 0.02f);
            y *= gateGainSm;
        }
        if (doDeess)
        {
            const float hi = deessHP.process (y);
            const float e = envDeess.process (hi);
            const float over = juce::jmax (0.0f, 20.0f * std::log10 (e + 1.0e-9f) + 30.0f);
            const float g = dbToGain (-over * deAmt);
            y = (y - hi) + hi * g;
        }
        if (trans != 0.0f)
        {
            const float diff = envFast.process (y) - envSlow.process (y);
            y *= 1.0f + juce::jlimit (-0.9f, 2.0f, trans * diff * 8.0f);
        }
        if (doComp)
        {
            const float lvl = 20.0f * std::log10 (envComp.process (y) + 1.0e-9f);
            const float over = juce::jmax (0.0f, lvl - cThresh);
            const float g = dbToGain (-over * (1.0f - 1.0f / cRatio));
            compGainSm += (g - compGainSm) * 0.05f;
            y *= compGainSm * makeup;
        }
        if (satMix > 0.0f)
            y = y + (softClip (y * drive) / std::tanh (drive) - y) * satMix;

        out[i] = dry + (y - dry) * wet;
    }
}
}
