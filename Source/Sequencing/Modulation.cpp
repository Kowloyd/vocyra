#include "Modulation.h"

namespace vocyra::seq
{
ModulationSystem::ModulationSystem (Params& p) : P (p)
{
    for (int i = 0; i < kNumModSlots; ++i)
    {
        const juce::String s = "mm" + juce::String (i + 1) + "_";
        slots[(size_t) i] = { &P.h (s + "on"), &P.h (s + "src"), &P.h (s + "dst"), &P.h (s + "amt"), &P.h (s + "pol"), &P.h (s + "curve") };
    }
    for (int i = 0; i < kNumLfos; ++i)
    {
        const juce::String s = "lfo" + juce::String (i + 1) + "_";
        lfoH[(size_t) i] = { &P.h (s + "rate"), &P.h (s + "shape"), &P.h (s + "sync"), &P.h (s + "syncRate") };
    }
    for (int i = 0; i < kNumModEnvs; ++i)
    {
        const juce::String s = "menv" + juce::String (i + 1) + "_";
        envH[(size_t) i] = { &P.h (s + "attack"), &P.h (s + "decay"), &P.h (s + "sustain"), &P.h (s + "release") };
    }
    rndRate = &P.h ("rnd_rate"); rndSmooth = &P.h ("rnd_smooth"); stepRate = &P.h ("mstep_rate"); stepLen = &P.h ("mstep_len");
    xyX = &P.h ("xyX"); xyY = &P.h ("xyY");
    moOn = &P.h ("mo_on"); moBars = &P.h ("mo_bars"); moSync = &P.h ("mo_sync"); moFormant = &P.h ("mo_formant");
    moVib = &P.h ("mo_vibrato"); moPitch = &P.h ("mo_pitch"); moArtic = &P.h ("mo_artic"); moStereo = &P.h ("mo_stereo");
    moBreath = &P.h ("mo_breath"); moDyn = &P.h ("mo_dyn");

    // destinations driven directly by Vocal Motion
    const auto& ids = Params::modDestinationIds();
    for (auto* id : { "sy_formant", "vp_formant", "vp_vibDepth", "sy_pitch", "ps_artic", "sy_pan", "master_width", "vp_breath", "master" })
        destIndexCache.push_back (ids.indexOf (id));

    for (auto& a : slotActivity) a.store (0.0f);
    for (auto& v : sourceValue) v.store (0.0f);
    for (auto& v : destActivity) v.store (0.0f);
    motion.publish (curves);
    steps.publish (stepPat);
}

void ModulationSystem::prepare (double sampleRate)
{
    sr = sampleRate;
    for (auto& e : envs) e.setSampleRate (sr);
    reset();
}

void ModulationSystem::reset()
{
    lfoPhase.fill (0.0f); lfoHeld.fill (0.0f); lfoSmooth.fill (0.0f);
    for (auto& e : envs) e.reset();
    rndPhase = rndTarget = rndValue = freeBeats = 0.0f;
    std::fill (P.modOffsets.begin(), P.modOffsets.end(), 0.0f);
}

float ModulationSystem::lfoValue (int shape, float ph, int i) noexcept
{
    switch (shape)
    {
        case 0: return std::sin (ph * kTwoPi);
        case 1: return ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f;
        case 2: return ph * 2.0f - 1.0f;
        case 3: return 1.0f - ph * 2.0f;
        case 4: return ph < 0.5f ? 1.0f : -1.0f;
        case 5: return lfoHeld[(size_t) i];
        case 6: return lfoSmooth[(size_t) i];
        default: return 0.0f;
    }
}

void ModulationSystem::process (const BlockTime& t, int n, const Inputs& in) noexcept
{
    motion.fetch (curves, motionVer);
    steps.fetch (stepPat, stepsVer);
    const float dt = (float) n / (float) sr;
    const double beatsNow = t.playing && t.hostSync ? t.ppqStart : (double) freeBeats;
    freeBeats += (float) ((t.bpm > 0 ? t.bpm : 120.0) / 60.0 * dt);

    // ---------------------------------------------------------------- LFOs
    for (int i = 0; i < kNumLfos; ++i)
    {
        const auto& h = lfoH[(size_t) i];
        float ph;
        if (P.on (*h.sync))
        {
            const double len = choices::rateToBeats (P.idx (*h.syncRate)) * 4.0;   // LFO cycle = rate x 4 (1/4 -> 1 bar)
            ph = (float) std::fmod (beatsNow / len, 1.0);
        }
        else
        {
            ph = lfoPhase[(size_t) i] + P.get (*h.rate) * dt;
            ph -= std::floor (ph);
        }
        if (ph < lfoPhase[(size_t) i]) lfoHeld[(size_t) i] = rng.bi();        // wrapped: new S&H value
        lfoPhase[(size_t) i] = ph;
        lfoSmooth[(size_t) i] += (lfoHeld[(size_t) i] - lfoSmooth[(size_t) i]) * juce::jmin (1.0f, dt * P.get (*h.rate) * 4.0f);
        src[(size_t) ModSource::Lfo1 + (size_t) i] = lfoValue (P.idx (*h.shape), ph, i);
    }

    // ---------------------------------------------------------------- Envelopes (global, retriggered by any note-on)
    for (int e = 0; e < kNumModEnvs; ++e)
    {
        const auto& h = envH[(size_t) e];
        envs[(size_t) e].setParameters ({ P.get (*h.a) * 0.001f, P.get (*h.d) * 0.001f, P.get (*h.s) * 0.01f, P.get (*h.r) * 0.001f });
        if (in.noteOnCounter != lastNoteCounter) envs[(size_t) e].noteOn();
        if (lastGate && ! in.gate) envs[(size_t) e].noteOff();
        float v = 0.0f;
        for (int s = 0; s < n; ++s) v = envs[(size_t) e].getNextSample();
        src[(size_t) ModSource::Env1 + (size_t) e] = v;
    }
    lastNoteCounter = in.noteOnCounter;
    lastGate = in.gate;

    // ---------------------------------------------------------------- Random
    rndPhase += P.get (*rndRate) * dt;
    if (rndPhase >= 1.0f) { rndPhase -= std::floor (rndPhase); rndTarget = rng.bi(); }
    const float smooth = P.get (*rndSmooth) * 0.01f;
    rndValue += (rndTarget - rndValue) * (smooth <= 0.0f ? 1.0f : juce::jmin (1.0f, dt * P.get (*rndRate) * 6.0f / smooth));
    src[(size_t) ModSource::Random] = rndValue;

    // ---------------------------------------------------------------- Step sequencer source
    {
        const int len = juce::jlimit (1, 16, P.idx (*stepLen));
        const int idx = (int) std::fmod (beatsNow / choices::rateToBeats (P.idx (*stepRate)), (double) len);
        src[(size_t) ModSource::StepSeq] = stepPat.v[(size_t) juce::jlimit (0, 15, idx)];
    }

    // ---------------------------------------------------------------- Performance & followers
    src[(size_t) ModSource::Velocity]        = in.velocity;
    src[(size_t) ModSource::ModWheel]        = in.modWheel;
    src[(size_t) ModSource::Aftertouch]      = in.aftertouch;
    src[(size_t) ModSource::PolyAftertouch]  = in.polyAT;
    src[(size_t) ModSource::MpePressure]     = in.mpePressure;
    src[(size_t) ModSource::MpeSlide]        = in.mpeSlide;
    src[(size_t) ModSource::MpePitch]        = in.mpePitch;
    src[(size_t) ModSource::Arp]             = in.arp;
    src[(size_t) ModSource::Phrase]          = in.phrase;
    src[(size_t) ModSource::EnvFollower]     = juce::jlimit (0.0f, 1.0f, in.envFollower * 4.0f);
    src[(size_t) ModSource::PitchFollower]   = in.pitchFollower;
    src[(size_t) ModSource::FormantFollower] = in.formantFollower;
    src[(size_t) ModSource::XyX]             = P.get (*xyX);
    src[(size_t) ModSource::XyY]             = P.get (*xyY);

    // ---------------------------------------------------------------- Vocal Motion curves
    {
        const double lenBeats = 4.0 * juce::jlimit (1, 16, P.idx (*moBars));
        const float ph = (float) std::fmod ((P.on (*moSync) ? beatsNow : (double) freeBeats) / lenBeats, 1.0);
        motionPhase.store (ph);
        for (int c = 0; c < kNumMotionCurves; ++c)
            src[(size_t) ModSource::Motion1 + (size_t) c] = curves.eval (c, ph);
    }

    // ---------------------------------------------------------------- Matrix
    std::fill (P.modOffsets.begin(), P.modOffsets.end(), 0.0f);
    static const bool bipolarSource[] = { false, true, true, true, true, false, false, false, false, false, false,
                                          false, false, true, true, false, false, false, false, false, false,
                                          false, false, false, false, false, false };
    for (int i = 0; i < kNumModSlots; ++i)
    {
        const auto& s = slots[(size_t) i];
        const int si = P.idx (*s.src), di = P.idx (*s.dst);
        if (! P.on (*s.on) || si <= 0 || di <= 0 || si >= (int) ModSource::Count || di >= (int) P.modOffsets.size())
        {
            slotActivity[(size_t) i].store (0.0f);
            continue;
        }
        float v = src[(size_t) si];
        const bool bip = bipolarSource[si];
        // curve on the unipolar magnitude
        float u = bip ? (v + 1.0f) * 0.5f : v;
        switch (P.idx (*s.curve))
        {
            case 1: u = u * u; break;
            case 2: u = std::sqrt (juce::jmax (0.0f, u)); break;
            case 3: u = u * u * (3.0f - 2.0f * u); break;
            case 4: u = std::floor (u * 8.0f) / 8.0f; break;
            default: break;
        }
        switch (P.idx (*s.pol))
        {
            case 0: v = u; break;                         // unipolar 0..1
            case 1: v = u * 2.0f - 1.0f; break;           // bipolar -1..1
            case 2: v = 1.0f - u; break;                  // inverted
            default: break;
        }
        const float out = v * P.get (*s.amt) * 0.01f;
        P.modOffsets[(size_t) di] += out;
        slotActivity[(size_t) i].store (out);
    }

    if (P.on (*moOn))
    {
        const auto add = [this] (int cacheIdx, float amount)
        {
            const int d = destIndexCache[(size_t) cacheIdx];
            if (d > 0) P.modOffsets[(size_t) d] += amount;
        };
        const float m1 = src[(size_t) ModSource::Motion1] - 0.5f, m2 = src[(size_t) ModSource::Motion2] - 0.5f;
        const float m3 = src[(size_t) ModSource::Motion3] - 0.5f, m4 = src[(size_t) ModSource::Motion4] - 0.5f;
        add (0, m1 * P.get (*moFormant) * 0.004f);
        add (1, m1 * P.get (*moFormant) * 0.004f);
        add (2, m2 * P.get (*moVib) * 0.008f);
        add (3, m3 * P.get (*moPitch) * 0.002f);
        add (4, m4 * P.get (*moArtic) * 0.008f);
        add (5, m3 * P.get (*moStereo) * 0.008f);
        add (6, m2 * P.get (*moStereo) * 0.004f);
        add (7, m4 * P.get (*moBreath) * 0.008f);
        add (8, m1 * P.get (*moDyn) * 0.003f);
    }

    for (size_t i = 0; i < src.size(); ++i) sourceValue[i].store (src[i]);
    for (size_t i = 0; i < P.modOffsets.size() && i < destActivity.size(); ++i) destActivity[i].store (P.modOffsets[i]);
}
}
