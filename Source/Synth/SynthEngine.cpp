#include "SynthEngine.h"

namespace vocyra::synth
{
namespace { constexpr int kSub = 32; }   // control-rate sub-block

SynthEngine::SynthEngine (const Params& p, SharedSources& s) : P (p), src (s)
{
    hPoly = &P.h ("poly"); hVoiceMode = &P.h ("voiceMode"); hUniVoices = &P.h ("unisonVoices"); hUniDetune = &P.h ("unisonDetune");
    hGlide = &P.h ("glide"); hLegato = &P.h ("legato"); hBend = &P.h ("bendRange"); hMpe = &P.h ("mpe"); hCpu = &P.h ("cpu");
    hVowelSet = &P.h ("vowelSet"); hVowel = &P.h ("vowel"); hPitch = &P.h ("sy_pitch"); hFormant = &P.h ("sy_formant");
    hPan = &P.h ("sy_pan"); hMorphOn = &P.h ("morphOn"); hMorph = &P.h ("morph");

    for (int e = 0; e < kNumEngines; ++e)
    {
        const juce::String p_ = "e" + juce::String (e + 1) + "_";
        eh[(size_t) e] = { &P.h (p_ + "on"), &P.h (p_ + "level"), &P.h (p_ + "pan"), &P.h (p_ + "attack"), &P.h (p_ + "decay"),
                           &P.h (p_ + "sustain"), &P.h (p_ + "release"), &P.h (p_ + "octave"), &P.h (p_ + "semi"),
                           &P.h (p_ + "fine"), &P.h (p_ + "formant"), &P.h (p_ + "width") };
    }
    e1Vowel = &P.h ("e1_vowel"); e1Follow = &P.h ("e1_followVowel"); e1Bw = &P.h ("e1_bw"); e1Reso = &P.h ("e1_reso");
    e1Tilt = &P.h ("e1_tilt"); e1Char = &P.h ("e1_character"); e1Type = &P.h ("e1_type"); e1Breath = &P.h ("e1_breath");
    e2Size = &P.h ("e2_size"); e2Gender = &P.h ("e2_gender"); e2Spread = &P.h ("e2_spread"); e2PitchVar = &P.h ("e2_pitchVar");
    e2FormVar = &P.h ("e2_formVar"); e2Detune = &P.h ("e2_detune"); e2Human = &P.h ("e2_humanize"); e2Density = &P.h ("e2_density");
    e2Vowel = &P.h ("e2_vowel");
    e3Source = &P.h ("e3_source"); e3Size = &P.h ("e3_size"); e3Density = &P.h ("e3_density"); e3Pos = &P.h ("e3_pos");
    e3PosRand = &P.h ("e3_posRand"); e3PitchRand = &P.h ("e3_pitchRand"); e3Env = &P.h ("e3_env"); e3Rev = &P.h ("e3_reverse");
    e3Texture = &P.h ("e3_texture"); e3Preserve = &P.h ("e3_preserve"); e3Spread = &P.h ("e3_spread"); e3Root = &P.h ("e3_root");
    e4Shift = &P.h ("e4_shift"); e4Blur = &P.h ("e4_blur"); e4Morph = &P.h ("e4_morph"); e4Low = &P.h ("e4_lowCut");
    e4High = &P.h ("e4_highCut"); e4Harm = &P.h ("e4_harmonic"); e4Inharm = &P.h ("e4_inharm"); e4Motion = &P.h ("e4_motion");
    e4Preserve = &P.h ("e4_preserve"); e4Texture = &P.h ("e4_texture");
    psConsonant = &P.h ("ps_consonant"); psArtic = &P.h ("ps_artic");
    vibDepth = &P.h ("vp_vibDepth"); vibRate = &P.h ("vp_vibRate"); breathP = &P.h ("vp_breath");
}

void SynthEngine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    uint32_t seed = 1234567u;
    for (auto& v : voices)
    {
        for (auto& e : v.env) e.setSampleRate (sr);
        v.artic.prepare (sr);
        v.rng = FastRandom (seed += 7919u);
        v.nasal.set (300.0f, 0.7f, sr);
    }
    monoStack.reserve (128);
    reset();
}

void SynthEngine::reset()
{
    for (auto& v : voices)
    {
        v.active = false; v.released = false; v.sustained = false; v.note = -1;
        for (auto& e : v.env) e.reset();
        v.bank.reset(); v.choirL.reset(); v.choirR.reset(); v.tilt.reset();
        for (auto& g : v.grains) g.on = false;
    }
    monoStack.clear();
    channelBend.fill (0.0f);
    sustain = false;
}

// --------------------------------------------------------------------------------- MIDI
void SynthEngine::handleMidi (const juce::MidiMessage& m) noexcept
{
    const int ch = m.getChannel();
    const bool mpe = P.on (*hMpe);

    if (m.isNoteOn())            noteOn (ch, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())      noteOff (ch, m.getNoteNumber());
    else if (m.isPitchWheel())
    {
        const float b = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * (float) P.idx (*hBend);
        if (mpe && ch != 1)
        {
            for (auto& v : voices) if (v.active && v.channel == ch) v.bend = b;
            mpePitch = b / 48.0f;
        }
        else channelBend[(size_t) juce::jlimit (0, 16, ch)] = b;
    }
    else if (m.isChannelPressure())
    {
        const float p = (float) m.getChannelPressureValue() / 127.0f;
        if (mpe && ch != 1) { for (auto& v : voices) if (v.active && v.channel == ch) v.pressure = p; mpePressure = p; }
        else aftertouch = p;
    }
    else if (m.isAftertouch())
    {
        const float p = (float) m.getAfterTouchValue() / 127.0f;
        for (auto& v : voices) if (v.active && v.note == m.getNoteNumber()) v.pressure = p;
        mpePressure = juce::jmax (mpePressure * 0.9f, p);
    }
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        const float val = (float) m.getControllerValue() / 127.0f;
        if (cc == 1)       modWheel = val;
        else if (cc == 11) expression = val;
        else if (cc == 74)
        {
            if (mpe && ch != 1) for (auto& v : voices) if (v.active && v.channel == ch) v.slide = val;
            mpeSlide = val;
        }
        else if (cc == 64)
        {
            sustain = val >= 0.5f;
            if (! sustain)
                for (auto& v : voices) if (v.active && v.sustained) { v.sustained = false; releaseVoice (v); }
        }
        else if (cc == 120 || cc == 123)
        {
            for (auto& v : voices) if (v.active) releaseVoice (v);
            monoStack.clear();
        }
    }
}

SynthEngine::Voice* SynthEngine::findFreeVoice() noexcept
{
    const int limit = juce::jmin (effectivePoly, kMaxVoices);
    for (int i = 0; i < limit; ++i) if (! voices[(size_t) i].active) return &voices[(size_t) i];

    // steal: prefer released voices with the lowest level, then the oldest
    Voice* best = nullptr; float bestScore = 1.0e9f;
    for (int i = 0; i < limit; ++i)
    {
        auto& v = voices[(size_t) i];
        const float score = (v.released ? 0.0f : 1.0e6f) + (float) (v.age % 1000000u);
        if (score < bestScore) { bestScore = score; best = &v; }
    }
    return best;
}

void SynthEngine::startVoice (Voice& v, int channel, int note, float velocity, float detune, float pan, bool legato) noexcept
{
    const auto& ex = extras[(size_t) note];
    v.ex = ex.valid ? ex : NoteExtras {};
    extras[(size_t) note].valid = false;

    const float glideMs = P.get (*hGlide);
    const bool doGlide = (glideMs > 0.5f) && (v.ex.slide || legato || ! P.on (*hLegato));

    v.note = note; v.channel = channel; v.velocity = velocity;
    v.target = (float) note;
    v.pitch = doGlide ? lastPitch : (float) note;
    v.detune = detune; v.uniPan = pan;
    v.released = false; v.sustained = false;
    v.age = ++ageCounter;
    v.bend = 0.0f; v.pressure = 0.0f; v.slide = 0.5f;

    if (! legato)
    {
        updateEnvelopeParams();
        for (int e = 0; e < kNumEngines; ++e)
        {
            v.env[(size_t) e].setParameters (envP[(size_t) e]);
            v.env[(size_t) e].reset();
            v.env[(size_t) e].noteOn();
        }
        v.locusMix = 0.0f;
        v.saw.phase = v.pulse.phase = v.rng.uni();
        for (size_t k = 0; k < v.choir.size(); ++k)
        {
            v.choir[k].phase = v.rng.uni();
            v.cdet[k] = v.rng.bi();
            v.cpan[k] = v.rng.bi();
            v.drift[k] = v.driftTarget[k] = 0.0f;
        }
        for (size_t h = 0; h < v.hc.size(); ++h)
        {
            const float ph = v.rng.uni() * kTwoPi;
            v.hc[h] = std::cos (ph); v.hs[h] = std::sin (ph);
            v.ampSm[h] = 0.0f; v.jitter[h] = 0.0f; v.motionPh[h] = v.rng.uni() * kTwoPi;
        }
        for (auto& g : v.grains) g.on = false;
        v.grainTimer = 0.0;
        v.bank.reset(); v.choirL.reset(); v.choirR.reset();
        v.vowelPos = v.ex.vowel >= 0 ? (float) v.ex.vowel : P.get (*e1Vowel);

        if (v.ex.syllable > 0)
        {
            const auto& syl = PhoneticArticulator::syllables()[(size_t) juce::jlimit (0, 13, v.ex.syllable - 1)];
            v.artic.trigger (syl.consonant, P.get (*psConsonant) * 0.01f, P.get (*psArtic) * 0.01f);
            if (v.ex.vowel < 0) v.ex.vowel = syl.vowel;
            v.vowelPos = (float) v.ex.vowel;
        }
        else v.artic.trigger (PhoneticArticulator::None, 0.0f, 0.5f);
    }
    v.active = true;
    lastPitch = (float) note;
    lastVelocity = velocity;
    ++noteOnCounter;
}

void SynthEngine::noteOn (int channel, int note, float velocity) noexcept
{
    computeBudget();
    const int mode = P.idx (*hVoiceMode);

    if (mode == 1) // Mono
    {
        monoStack.erase (std::remove (monoStack.begin(), monoStack.end(), note), monoStack.end());
        monoStack.push_back (note);
        auto& v = voices[0];
        const bool legato = v.active && ! v.released && P.on (*hLegato);
        lastPitch = v.active ? v.pitch : lastPitch;
        startVoice (v, channel, note, velocity, 0.0f, 0.0f, legato);
        return;
    }

    if (mode == 2) // Unison
    {
        const int n = juce::jlimit (2, 8, P.idx (*hUniVoices));
        const float det = P.get (*hUniDetune);
        for (int i = 0; i < n; ++i)
        {
            const float t = n > 1 ? (float) i / (float) (n - 1) * 2.0f - 1.0f : 0.0f;
            if (auto* v = findFreeVoice())
                startVoice (*v, channel, note, velocity, t * det * 0.01f, t * 0.8f, false);
        }
        return;
    }

    if (auto* v = findFreeVoice())
        startVoice (*v, channel, note, velocity, 0.0f, 0.0f, false);
}

void SynthEngine::releaseVoice (Voice& v) noexcept
{
    if (v.released) return;
    v.released = true;
    for (auto& e : v.env) e.noteOff();
}

void SynthEngine::noteOff (int channel, int note) noexcept
{
    if (P.idx (*hVoiceMode) == 1)
    {
        monoStack.erase (std::remove (monoStack.begin(), monoStack.end(), note), monoStack.end());
        auto& v = voices[0];
        if (v.active && v.note == note)
        {
            if (! monoStack.empty())
            {
                lastPitch = v.pitch;
                startVoice (v, channel, monoStack.back(), v.velocity, 0.0f, 0.0f, P.on (*hLegato));
            }
            else if (sustain) v.sustained = true;
            else releaseVoice (v);
        }
        return;
    }
    const bool mpe = P.on (*hMpe);
    for (auto& v : voices)
    {
        if (v.active && ! v.released && v.note == note && (! mpe || v.channel == channel))
        {
            if (sustain) v.sustained = true;
            else releaseVoice (v);
        }
    }
}

void SynthEngine::updateEnvelopeParams() noexcept
{
    for (int e = 0; e < kNumEngines; ++e)
    {
        const auto& h = eh[(size_t) e];
        envP[(size_t) e] = { P.get (*h.a) * 0.001f, P.get (*h.d) * 0.001f, P.get (*h.s) * 0.01f, P.get (*h.r) * 0.001f };
        for (auto& v : voices) if (! v.active || v.released) v.env[(size_t) e].setParameters (envP[(size_t) e]);
    }
}

void SynthEngine::computeBudget() noexcept
{
    // Intelligent voice budget: polyphony is reduced when expensive engines are stacked,
    // instead of multiplying every engine's maximum voice count.
    float cost = 0.0f;
    if (P.on (*eh[0].on)) cost += 1.0f;
    if (P.on (*eh[1].on)) cost += 0.35f * (float) P.idx (*e2Size) + 0.6f;
    if (P.on (*eh[2].on)) cost += 0.5f + P.get (*e3Density) * P.get (*e3Size) * 0.00003f;
    if (P.on (*eh[3].on)) cost += 2.0f;
    static const float budget[] { 14.0f, 40.0f, 120.0f };
    const float b = budget[juce::jlimit (0, 2, P.idx (*hCpu))];
    const int requested = choices::polyFromIndex (P.idx (*hPoly));
    effectivePoly = juce::jlimit (1, requested, cost > 0.0f ? (int) (b / cost) : requested);
}

int SynthEngine::activeVoiceCount() const noexcept
{
    int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n;
}

bool SynthEngine::anyNoteHeld() const noexcept
{
    for (auto& v : voices) if (v.active && ! v.released) return true;
    return false;
}

int SynthEngine::getActiveNotes (float* hz, float* gain, int maxNotes) const noexcept
{
    int n = 0;
    for (auto& v : voices)
    {
        if (! v.active || n >= maxNotes) continue;
        hz[n] = midiToHz (v.pitch + v.bend + channelBend[(size_t) juce::jlimit (0, 16, v.channel)] + P.get (*hPitch) + v.detune);
        gain[n] = v.velocity * (v.released ? 0.5f : 1.0f);
        ++n;
    }
    return n;
}

// --------------------------------------------------------------------------------- Render
void SynthEngine::render (std::array<StereoBus, kNumEngines>& buses, int start, int n) noexcept
{
    bool anyEngine = false;
    for (auto& h : eh) anyEngine |= P.on (*h.on);
    if (! anyEngine) return;

    updateEnvelopeParams();
    for (auto& v : voices)
        if (v.active) renderVoice (v, buses, start, n);

    vibPhase += kTwoPi * P.get (*vibRate) * (float) n / (float) sr;
    if (vibPhase > kTwoPi) vibPhase -= kTwoPi;
}

void SynthEngine::renderVoice (Voice& v, std::array<StereoBus, kNumEngines>& buses, int start, int n) noexcept
{
    const float glideMs = P.get (*hGlide);
    const float glideCoeff = glideMs <= 0.5f ? 0.0f : std::exp (-1.0f / (0.001f * glideMs * (float) sr / (float) kSub));

    // Vocal morph weights (equal-power between adjacent engines)
    std::array<float, kNumEngines> morphW { 1, 1, 1, 1 };
    if (P.on (*hMorphOn))
    {
        const float m = P.get (*hMorph);
        for (int e = 0; e < kNumEngines; ++e)
        {
            const float d = std::abs (m - (float) e);
            morphW[(size_t) e] = d < 1.0f ? std::cos (d * kPi * 0.5f) : 0.0f;
        }
    }

    std::array<float, kNumEngines> gl {}, gr {};
    std::array<bool, kNumEngines> on {};
    const bool mpe = P.on (*hMpe);
    const float pressureGain = mpe ? (0.4f + 0.6f * v.pressure) : 1.0f;
    for (int e = 0; e < kNumEngines; ++e)
    {
        const auto& h = eh[(size_t) e];
        on[(size_t) e] = P.on (*h.on) && morphW[(size_t) e] > 0.0f;
        const float lvl = dbToGain (P.get (*h.level)) * morphW[(size_t) e] * (0.3f + 0.7f * v.velocity) * expression * pressureGain;
        panGains (P.get (*h.pan) + P.get (*hPan) + v.uniPan + v.ex.pan, gl[(size_t) e], gr[(size_t) e]);
        gl[(size_t) e] *= lvl; gr[(size_t) e] *= lvl;
    }

    const auto& table = vowelTable ((VoiceType) P.idx (*e1Type));
    const float vibCents = P.get (*vibDepth) * 0.01f * v.ex.vibrato * 80.0f;
    const float formantSemis = P.get (*hFormant) + v.ex.formant + (mpe ? (v.slide - 0.5f) * 6.0f : 0.0f);

    // granular source
    const auto* sample = src.sample.get();
    const bool liveGrain = P.idx (*e3Source) == 1;
    const int srcLen = liveGrain ? src.live.length() : (sample ? sample->mono.getNumSamples() : 0);
    const float* srcData = (! liveGrain && sample) ? sample->mono.getReadPointer (0) : nullptr;
    const double srcRate = (! liveGrain && sample) ? sample->sampleRate : sr;

    for (int pos = 0; pos < n; pos += kSub)
    {
        const int len = juce::jmin (kSub, n - pos);
        const int o = start + pos;

        v.pitch = v.target + (v.pitch - v.target) * glideCoeff;
        const float baseMidi = v.pitch + v.bend + channelBend[(size_t) juce::jlimit (0, 16, v.channel)]
                             + P.get (*hPitch) + v.detune + vibCents * 0.01f * std::sin (vibPhase);

        // ---------------------------------------------------------------- E1 Formant synth
        if (on[0])
        {
            const auto& h = eh[0];
            const float midi = baseMidi + 12.0f * (float) P.idx (*h.oct) + P.get (*h.semi) + P.get (*h.fine) * 0.01f;
            const float f0 = midiToHz (midi);
            v.saw.setFrequency (f0, sr); v.pulse.setFrequency (f0, sr);
            const float character = P.get (*e1Char) * 0.01f;
            v.pulse.width = 0.5f - 0.35f * character;

            const float vt = juce::jmax (1.0f, v.ex.vowelTime) * 0.001f * (float) sr / (float) kSub;
            const float vowelTarget = v.ex.vowel >= 0 ? (float) v.ex.vowel
                                    : (P.on (*e1Follow) ? P.get (*hVowel) * 4.0f : P.get (*e1Vowel));
            v.vowelPos += (vowelTarget - v.vowelPos) / vt;

            Vowel vw = (P.on (*e1Follow) && v.ex.vowel < 0)
                         ? VowelPath::at (P.idx (*hVowelSet), P.get (*hVowel), table, &src.customVowels)
                         : vowelAt (table, v.vowelPos);
            // consonant formant transition: locus mix is control-rate (evaluated per 32-sample sub-block)
            if (v.locusMix > 0.001f) vw = lerp (vw, v.artic.locus (vw), v.locusMix);
            const float fScale = semisToRatio (P.get (*h.formant) + formantSemis);
            v.bank.set (vw, fScale, P.get (*e1Bw), P.get (*e1Reso) * 0.01f, sr);
            v.tilt.setHighShelf (1800.0f, P.get (*e1Tilt), sr);

            const float breath = (P.get (*e1Breath) * 0.01f + P.get (*breathP) * 0.002f + v.ex.breath) * 0.5f;

            auto& env = v.env[0];
            float lastLocus = 0.0f;
            for (int i = 0; i < len; ++i)
            {
                const float noise = v.rng.bi();
                const auto a = v.artic.process (noise);
                float glot = (1.0f - character) * v.saw.process (dsp::BlepOsc::Saw) + character * v.pulse.process (dsp::BlepOsc::Pulse);
                float x = glot * a.voicedGain + noise * (breath + a.noise);
                if (a.nasalLP > 0.0f) x += (v.nasal.process (x, dsp::SVF::LP) - x) * a.nasalLP;
                float y = v.bank.process (x) * 0.6f + a.burst;
                y = v.tilt.process (y);
                const float e = env.getNextSample();
                buses[0].l[o + i] += y * e * gl[0];
                buses[0].r[o + i] += y * e * gr[0];
                lastLocus = a.locusMix;
            }
            v.locusMix = lastLocus;
        }

        // ---------------------------------------------------------------- E2 Choir
        if (on[1])
        {
            const auto& h = eh[1];
            const float midi = baseMidi + 12.0f * (float) P.idx (*h.oct) + P.get (*h.semi) + P.get (*h.fine) * 0.01f;
            const int size = juce::jlimit (2, 12, P.idx (*e2Size));
            const float spread = P.get (*e2Spread) * 0.01f;
            const float pitchVar = P.get (*e2PitchVar), detune = P.get (*e2Detune);
            const float human = P.get (*e2Human) * 0.01f;
            const float gender = P.get (*e2Gender);
            const float formVar = P.get (*e2FormVar) * 0.01f;
            const float density = P.get (*e2Density) * 0.01f;
            const float driftRate = 0.002f + 0.02f * human;

            for (int k = 0; k < size; ++k)
            {
                auto& d = v.drift[(size_t) k];
                if (v.rng.uni() < 0.02f) v.driftTarget[(size_t) k] = v.rng.bi();
                d += (v.driftTarget[(size_t) k] - d) * driftRate;
                const float cents = v.cdet[(size_t) k] * detune + d * pitchVar;
                v.choir[(size_t) k].setFrequency (midiToHz (midi + cents * 0.01f), sr);
            }
            const float vpos = v.ex.vowel >= 0 ? (float) v.ex.vowel : (P.get (*e2Vowel) + P.get (*hVowel) * 4.0f);
            const auto vm = vowelAt (vowelTable (VoiceType::Male), std::fmod (vpos, 4.0001f));
            const auto vf = vowelAt (vowelTable (VoiceType::Female), std::fmod (vpos, 4.0001f));
            const auto vw = lerp (vm, vf, gender);
            const float fScale = semisToRatio (P.get (*h.formant) + formantSemis);
            v.choirL.set (vw, fScale * (1.0f + formVar * 0.05f * v.drift[0]), 1.2f, 0.4f, sr);
            v.choirR.set (vw, fScale * (1.0f + formVar * 0.05f * v.drift[1]), 1.2f, 0.4f, sr);

            const float norm = 1.0f / std::sqrt ((float) size);
            auto& env = v.env[1];
            for (int i = 0; i < len; ++i)
            {
                float sl = 0.0f, sr_ = 0.0f;
                for (int k = 0; k < size; ++k)
                {
                    const float s = v.choir[(size_t) k].process (dsp::BlepOsc::Saw) * (1.0f - density * 0.3f * std::abs (v.drift[(size_t) k]));
                    const float p = v.cpan[(size_t) k] * spread;
                    sl += s * (1.0f - p) * 0.5f; sr_ += s * (1.0f + p) * 0.5f;
                }
                const float noise = v.rng.bi() * density * 0.15f;
                const float yl = v.choirL.process ((sl + noise) * norm) * 0.7f;
                const float yr = v.choirR.process ((sr_ + noise) * norm) * 0.7f;
                const float e = env.getNextSample();
                buses[1].l[o + i] += yl * e * gl[1] * 1.41f;
                buses[1].r[o + i] += yr * e * gr[1] * 1.41f;
            }
        }

        // ---------------------------------------------------------------- E3 Granular
        if (on[2])
        {
            auto& env = v.env[2];
            if (srcLen < 64) { for (int i = 0; i < len; ++i) env.getNextSample(); }
            else
            {
                const auto& h = eh[2];
                const float midi = baseMidi + 12.0f * (float) P.idx (*h.oct) + P.get (*h.semi) + P.get (*h.fine) * 0.01f;
                const float f0 = midiToHz (midi);
                const bool preserve = P.on (*e3Preserve);
                const float ratio = f0 / midiToHz ((float) P.idx (*e3Root)) * (float) (srcRate / sr);
                const float sizeS = P.get (*e3Size) * 0.001f * (float) sr;
                const float dens = P.get (*e3Density);
                const float texture = P.get (*e3Texture) * 0.01f;
                const float interval = preserve ? (float) sr / f0 : (float) sr / dens;
                const float posBase = P.get (*e3Pos), posRand = P.get (*e3PosRand) * 0.01f;
                const float pitchRand = P.get (*e3PitchRand), rev = P.get (*e3Rev) * 0.01f;
                const float spread = P.get (*e3Spread) * 0.01f;
                const float shape = P.get (*e3Env) * 0.01f;
                const float overlap = preserve ? 2.0f : juce::jmax (1.0f, sizeS / juce::jmax (1.0f, interval));
                const float norm = 1.0f / std::sqrt (overlap);

                for (int i = 0; i < len; ++i)
                {
                    v.grainTimer -= 1.0;
                    if (v.grainTimer <= 0.0)
                    {
                        v.grainTimer += interval * (1.0f + texture * v.rng.bi() * (preserve ? 0.05f : 0.5f));
                        for (auto& g : v.grains)
                        {
                            if (g.on) continue;
                            g.on = true; g.age = 0;
                            g.len = preserve ? (int) (2.0f * interval * (1.0f + texture)) : (int) (sizeS * (1.0f + texture * 0.5f * v.rng.bi()));
                            g.len = juce::jmax (16, g.len);
                            const double p = juce::jlimit (0.0, 1.0, (double) (posBase + posRand * v.rng.bi() * 0.5f));
                            g.pos = p * (double) (srcLen - 1);
                            g.inc = preserve ? (srcRate / sr) : (double) ratio * std::exp2 (pitchRand * v.rng.bi() / 12.0);
                            if (v.rng.uni() < rev) { g.inc = -g.inc; }
                            const float pan = spread * v.rng.bi();
                            g.panL = std::sqrt (0.5f * (1.0f - pan)); g.panR = std::sqrt (0.5f * (1.0f + pan));
                            g.gain = 1.0f - texture * 0.3f * v.rng.uni();
                            break;
                        }
                    }
                    float l = 0.0f, r = 0.0f;
                    for (auto& g : v.grains)
                    {
                        if (! g.on) continue;
                        const float ph = (float) g.age / (float) g.len;
                        // Tukey-like window: shape 0 = Hann, 1 = almost rectangular
                        const float edge = juce::jmax (0.02f, 0.5f * (1.0f - shape));
                        float w = 1.0f;
                        if (ph < edge)              w = 0.5f - 0.5f * std::cos (kPi * ph / edge);
                        else if (ph > 1.0f - edge)  w = 0.5f - 0.5f * std::cos (kPi * (1.0f - ph) / edge);
                        double rp = g.pos;
                        if (rp < 0.0) rp += srcLen; else if (rp >= srcLen) rp -= srcLen;
                        const float s = (liveGrain ? src.live.read (rp) : dsp::readHermite (srcData, srcLen, rp)) * w * g.gain;
                        l += s * g.panL; r += s * g.panR;
                        g.pos += g.inc;
                        if (++g.age >= g.len) g.on = false;
                    }
                    const float e = env.getNextSample();
                    buses[2].l[o + i] += l * norm * e * gl[2];
                    buses[2].r[o + i] += r * norm * e * gr[2];
                }
            }
        }

        // ---------------------------------------------------------------- E4 Spectral (harmonic resynthesis)
        if (on[3])
        {
            auto& env = v.env[3];
            const auto& A = src.frozen;
            const auto& B = src.secondary;
            if (! A.valid && ! B.valid) { for (int i = 0; i < len; ++i) env.getNextSample(); }
            else
            {
                const auto& h = eh[3];
                const float midi = baseMidi + 12.0f * (float) P.idx (*h.oct) + P.get (*h.semi) + P.get (*h.fine) * 0.01f + P.get (*e4Shift);
                const float f0 = midiToHz (midi);
                const float morph = A.valid && B.valid ? P.get (*e4Morph) : (A.valid ? 0.0f : 1.0f);
                const float inh = P.get (*e4Inharm) * 0.0008f;
                const bool preserve = P.on (*e4Preserve);
                const float fRatio = semisToRatio (P.get (*h.formant) + formantSemis);
                const float lowCut = P.get (*e4Low), highCut = P.get (*e4High);
                const float harm = P.get (*e4Harm) * 0.01f, motion = P.get (*e4Motion) * 0.01f, texture = P.get (*e4Texture) * 0.01f;
                const float blurMs = 5.0f + P.get (*e4Blur) * 15.0f;
                const float smooth = std::exp (-(float) len / (0.001f * blurMs * (float) sr));
                static const int maxH[] { 16, 32, 64 };
                const int nH = juce::jmin (maxH[juce::jlimit (0, 2, P.idx (*hCpu))], SpectralSnapshot::kHarmonics);
                const float nyq = (float) sr * 0.47f;

                // per-sub-block amplitude targets and oscillator increments
                std::array<float, SpectralSnapshot::kHarmonics> rotC {}, rotS {}, ampStart {}, ampStep {};
                int count = 0;
                for (int k = 0; k < nH; ++k)
                {
                    v.jitter[(size_t) k] += (v.rng.bi() * texture * 0.15f - v.jitter[(size_t) k] * 0.05f);
                    const float hn = (float) (k + 1);
                    const float hz = f0 * hn * std::pow (hn, inh) * semisToRatio (v.jitter[(size_t) k] * 0.25f);
                    if (hz >= nyq) break;
                    float a;
                    if (preserve)
                        a = (1.0f - morph) * (A.valid ? A.envelopeAt (hz / fRatio) : 0.0f) + morph * (B.valid ? B.envelopeAt (hz / fRatio) : 0.0f);
                    else
                        a = (1.0f - morph) * A.amp[(size_t) k] + morph * B.amp[(size_t) k];
                    a = std::pow (juce::jmax (0.0f, a), 1.0f - 0.6f * harm);
                    if (hz < lowCut)  a *= hz / lowCut;
                    if (hz > highCut) a *= highCut / hz;
                    v.motionPh[(size_t) k] += kTwoPi * (0.05f + 0.07f * (float) (k % 7)) * (float) len / (float) sr;
                    a *= 1.0f + motion * 0.6f * std::sin (v.motionPh[(size_t) k]);
                    a /= std::sqrt (hn);

                    const float target = a;
                    const float startA = v.ampSm[(size_t) k];
                    const float endA = target + (startA - target) * smooth;
                    v.ampSm[(size_t) k] = endA;
                    ampStart[(size_t) k] = startA;
                    ampStep[(size_t) k] = (endA - startA) / (float) len;
                    const float w = kTwoPi * hz / (float) sr;
                    rotC[(size_t) k] = std::cos (w); rotS[(size_t) k] = std::sin (w);
                    count = k + 1;
                }
                // renormalise oscillators (coupled form drifts slowly)
                for (int k = 0; k < count; ++k)
                {
                    const float m = 1.0f / std::sqrt (v.hc[(size_t) k] * v.hc[(size_t) k] + v.hs[(size_t) k] * v.hs[(size_t) k] + 1.0e-12f);
                    v.hc[(size_t) k] *= m; v.hs[(size_t) k] *= m;
                }
                const float width = P.get (*h.width) * 0.01f;
                for (int i = 0; i < len; ++i)
                {
                    float l = 0.0f, r = 0.0f;
                    for (int k = 0; k < count; ++k)
                    {
                        const float c = v.hc[(size_t) k], s = v.hs[(size_t) k];
                        v.hc[(size_t) k] = c * rotC[(size_t) k] - s * rotS[(size_t) k];
                        v.hs[(size_t) k] = c * rotS[(size_t) k] + s * rotC[(size_t) k];
                        const float a = ampStart[(size_t) k] + ampStep[(size_t) k] * (float) i;
                        const float y = s * a;
                        // odd harmonics lean left, even lean right (stereo width)
                        const float side = (k & 1) ? width : -width;
                        l += y * (1.0f - side * 0.5f); r += y * (1.0f + side * 0.5f);
                    }
                    const float e = env.getNextSample();
                    buses[3].l[o + i] += l * 0.25f * e * gl[3];
                    buses[3].r[o + i] += r * 0.25f * e * gr[3];
                }
            }
        }

        // keep envelopes of disabled engines advancing so voices finish correctly
        for (int e = 0; e < kNumEngines; ++e)
            if (! on[(size_t) e] && v.env[(size_t) e].isActive())
                for (int i = 0; i < len; ++i) v.env[(size_t) e].getNextSample();
    }

    bool anyActive = false;
    for (int e = 0; e < kNumEngines; ++e)
        if (on[(size_t) e] && v.env[(size_t) e].isActive()) anyActive = true;
    if (! anyActive && v.released) { v.active = false; v.note = -1; }
    if (! anyActive && ! v.released)
    {
        // every engine is switched off while the note is held: keep the voice but silent
        bool anyOn = false; for (auto b : on) anyOn |= b;
        if (! anyOn) { v.active = false; v.note = -1; }
    }
}
}
