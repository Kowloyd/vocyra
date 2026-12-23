#include "PluginProcessor.h"
#include "GUI/PluginEditor.h"

namespace vocyra
{
namespace
{
    constexpr int kChunk = 128;     // processing granularity: modulation rate + sample-accurate MIDI splitting

    // scratch channel map
    enum Ch { E1L = 0, E1R, E2L, E2R, E3L, E3R, E4L, E4R, HmL, HmR, HsL, HsR, VcL, VcR, FxL, FxR, AuxL, AuxR,
              A1L, A1R, A2L, A2R, DirL, DirR, DryL, DryR, SynL, SynR, NumCh };

    // ---------------------------------------------------------------- pattern (de)serialisation
    juce::ValueTree arpToTree (const seq::ArpPattern& p)
    {
        juce::ValueTree v (ids::arpSteps);
        for (const auto& s : p.steps)
        {
            juce::ValueTree t ("S");
            t.setProperty ("on", s.on, nullptr); t.setProperty ("acc", s.accent, nullptr); t.setProperty ("pitch", s.pitch, nullptr);
            t.setProperty ("gate", s.gate, nullptr); t.setProperty ("vel", s.velocity, nullptr); t.setProperty ("form", s.formant, nullptr);
            t.setProperty ("vowel", s.vowel, nullptr); t.setProperty ("pan", s.pan, nullptr); t.setProperty ("breath", s.breath, nullptr);
            t.setProperty ("vib", s.vibrato, nullptr); t.setProperty ("send", s.send, nullptr); t.setProperty ("prob", s.probability, nullptr);
            v.appendChild (t, nullptr);
        }
        return v;
    }
    seq::ArpPattern arpFromTree (const juce::ValueTree& v)
    {
        seq::ArpPattern p;
        for (int i = 0; i < juce::jmin (kMaxSteps, v.getNumChildren()); ++i)
        {
            const auto t = v.getChild (i); auto& s = p.steps[(size_t) i];
            s.on = t.getProperty ("on", true); s.accent = t["acc"]; s.pitch = t["pitch"];
            s.gate = (float) (double) t.getProperty ("gate", 1.0); s.velocity = (float) (double) t.getProperty ("vel", 1.0);
            s.formant = (float) (double) t["form"]; s.vowel = t.getProperty ("vowel", -1); s.pan = (float) (double) t["pan"];
            s.breath = (float) (double) t["breath"]; s.vibrato = (float) (double) t["vib"]; s.send = (float) (double) t["send"];
            s.probability = (float) (double) t.getProperty ("prob", 1.0);
        }
        return p;
    }
    juce::ValueTree phraseToTree (const seq::PhrasePattern& p)
    {
        juce::ValueTree v (ids::phraseSteps);
        for (const auto& s : p.steps)
        {
            juce::ValueTree t ("S");
            t.setProperty ("type", (int) s.type, nullptr); t.setProperty ("note", s.note, nullptr); t.setProperty ("slide", s.slide, nullptr);
            t.setProperty ("acc", s.accent, nullptr); t.setProperty ("skip", s.skip, nullptr); t.setProperty ("prob", s.probability, nullptr);
            t.setProperty ("ratchet", s.ratchet, nullptr); t.setProperty ("gate", s.gate, nullptr); t.setProperty ("vel", s.velocity, nullptr);
            t.setProperty ("pitch", s.pitch, nullptr); t.setProperty ("form", s.formant, nullptr); t.setProperty ("pan", s.pan, nullptr);
            t.setProperty ("vowel", s.vowel, nullptr); t.setProperty ("syl", s.syllable, nullptr); t.setProperty ("len", s.length, nullptr);
            v.appendChild (t, nullptr);
        }
        return v;
    }
    seq::PhrasePattern phraseFromTree (const juce::ValueTree& v)
    {
        auto p = seq::PhraseSequencer::defaultPattern();
        for (int i = 0; i < juce::jmin (kMaxSteps, v.getNumChildren()); ++i)
        {
            const auto t = v.getChild (i); auto& s = p.steps[(size_t) i];
            s.type = (seq::StepType) (int) t["type"]; s.note = t["note"]; s.slide = t["slide"]; s.accent = t["acc"]; s.skip = t["skip"];
            s.probability = (float) (double) t.getProperty ("prob", 1.0); s.ratchet = t.getProperty ("ratchet", 1);
            s.gate = (float) (double) t.getProperty ("gate", 0.8); s.velocity = (float) (double) t.getProperty ("vel", 0.8);
            s.pitch = (float) (double) t["pitch"]; s.formant = (float) (double) t["form"]; s.pan = (float) (double) t["pan"];
            s.vowel = t["vowel"]; s.syllable = t["syl"]; s.length = (float) (double) t.getProperty ("len", 1.0);
        }
        return p;
    }
    juce::ValueTree motionToTree (const seq::MotionCurves& c)
    {
        juce::ValueTree v (ids::motion);
        for (int k = 0; k < kNumMotionCurves; ++k)
        {
            juce::ValueTree t ("CURVE");
            juce::StringArray pts;
            for (int i = 0; i < c.count[(size_t) k]; ++i) pts.add (juce::String (c.pts[(size_t) k][(size_t) i].x, 4) + ":" + juce::String (c.pts[(size_t) k][(size_t) i].y, 4));
            t.setProperty ("pts", pts.joinIntoString (" "), nullptr);
            v.appendChild (t, nullptr);
        }
        return v;
    }
    seq::MotionCurves motionFromTree (const juce::ValueTree& v)
    {
        auto c = seq::MotionCurves::defaults();
        for (int k = 0; k < juce::jmin (kNumMotionCurves, v.getNumChildren()); ++k)
        {
            auto pts = juce::StringArray::fromTokens (v.getChild (k)["pts"].toString(), " ", "");
            c.count[(size_t) k] = juce::jmin (16, pts.size());
            for (int i = 0; i < c.count[(size_t) k]; ++i)
                c.pts[(size_t) k][(size_t) i] = { pts[i].upToFirstOccurrenceOf (":", false, false).getFloatValue(),
                                                  pts[i].fromFirstOccurrenceOf (":", false, false).getFloatValue() };
        }
        return c;
    }
}

// ============================================================================ construction
VocyraProcessor::VocyraProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)
                        .withOutput ("Main",      juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Aux 1",     juce::AudioChannelSet::stereo(), false)
                        .withOutput ("Aux 2",     juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", Params::createLayout())
{
    // Params / modules above are constructed after apvts thanks to member order; Params binds in its constructor.
    const auto chIds = choices::mixChannelIds();
    for (int c = 0; c < kNumMixChannels; ++c)
    {
        const juce::String p = "mx_" + chIds[c] + "_";
        mixH[(size_t) c] = { &params.h (p + "level"), &params.h (p + "pan"), &params.h (p + "mute"), &params.h (p + "solo"),
                             &params.h (p + "phase"), &params.h (p + "send"), &params.h (p + "out") };
    }
    for (int e = 0; e < kNumEngines; ++e) engineSend[(size_t) e] = &params.h ("e" + juce::String (e + 1) + "_send");
    hMode = &params.h ("mode"); hPower = &params.h ("power"); hRouting = &params.h ("mx_routing"); hDryWet = &params.h ("mx_drywet");
    hMaster = &params.h ("master"); hLimit = &params.h ("master_limit"); hWidth = &params.h ("master_width");
    hCutoff = &params.h ("sy_cutoff"); hReso = &params.h ("sy_reso"); hEdPlayback = &params.h ("ed_playback");
    hE3Freeze = &params.h ("e3_freeze"); hE4Freeze = &params.h ("e4_freeze"); hE4Source = &params.h ("e4_source");
    hE3Pos = &params.h ("e3_pos"); hVowel = &params.h ("vowel"); hVowelSet = &params.h ("vowelSet"); hArMidiOut = &params.h ("ar_midiOut");
    hVcOn = &params.h ("vc_on"); hE1Type = &params.h ("e1_type");

    presets = std::make_unique<PresetManager> (
        [this] { return getFullState(); },
        [this] (const juce::ValueTree& v) { applyFullState (v); },
        [this] { resetToInit(); },
        [this] (const juce::String& id, float value)
        {
            if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value));
            else jassertfalse;   // factory preset references an unknown parameter
        });

    startTimerHz (20);
}

VocyraProcessor::~VocyraProcessor() { stopTimer(); }

const juce::String VocyraProcessor::getProgramName (int index)
{
    const auto& f = factoryPresets();
    return juce::isPositiveAndBelow (index, (int) f.size()) ? juce::String (f[(size_t) index].name) : juce::String ("Init");
}

bool VocyraProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    const auto in = l.getMainInputChannelSet();
    if (! in.isDisabled() && in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    for (int b = 1; b < l.outputBuses.size(); ++b)
    {
        const auto o = l.getChannelSet (false, b);
        if (! o.isDisabled() && o != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

// ============================================================================ prepare
void VocyraProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (samplesPerBlock, kChunk);

    voice.prepare (sr, kChunk);
    harmony.prepare (sr, kChunk);
    vocoder.prepare (sr, kChunk);
    fx.prepare (sr, kChunk);
    synthEngine.prepare (sr, kChunk);
    arp.prepare (sr);
    phrase.prepare (sr);
    modulation.prepare (sr);
    sources.live.prepare (sr);
    spectral.prepare (sr);
    noteEditor.prepare (sr);

    scratch.setSize (NumCh, kChunk);
    for (auto* v : { &monoIn, &vpOut, &editorPlay }) v->assign ((size_t) kChunk, 0.0f);
    specFrame.assign ((size_t) synth::SpectralAnalyzer::kSize, 0.0f);
    for (auto& d : latencyDelay) d.prepare (voice.latencySamples() + 16);
    for (auto& d : compDelay) d.prepare (dsp::Vocoder::spectralLatency + 16);
    for (auto& f : busFilter) for (auto& s : f) s.reset();
    generated.ensureSize (8192);
    held.reserve (128);
    meterSmoothL.setTime (300.0f, sr / kChunk);
    meterSmoothR.setTime (300.0f, sr / kChunk);
    // Report the latency before the first block: hosts read it right after prepareToPlay.
    lastMode = params.idx (*hMode);
    baseLatency = lastMode == 1 ? 0 : voice.latencySamples();
    extraLatency = vocoder.isSpectralActive() ? dsp::Vocoder::spectralLatency : 0;
    currentLatency = baseLatency + extraLatency;
    setLatencySamples (currentLatency);
}

seq::BlockTime VocyraProcessor::readPlayHead (int)
{
    seq::BlockTime t;
    t.bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) { t.bpm = *b; t.hostSync = true; }
            if (auto q = pos->getPpqPosition()) t.ppqStart = *q; else t.hostSync = false;
        }
    t.ppqPerSample = t.bpm / 60.0 / sr;
    hostBpm.store (t.bpm);
    return t;
}

// ============================================================================ process
void VocyraProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int mode = params.idx (*hMode);

    // Latency = PSOLA history (Process / Hybrid only) + Spectral vocoder STFT (when active).
    // Instrument mode without the Spectral vocoder reports zero latency.
    {
        const int base = mode == 1 ? 0 : voice.latencySamples();
        const int extra = vocoder.isSpectralActive() ? dsp::Vocoder::spectralLatency : 0;
        if (mode != lastMode || base != baseLatency || extra != extraLatency)
        {
            if (base != baseLatency || mode != lastMode) for (auto& d : latencyDelay) d.clear();
            if (extra != extraLatency) for (auto& d : compDelay) d.clear();
            baseLatency = base; extraLatency = extra; lastMode = mode;
            currentLatency = base + extra;
            setLatencySamples (currentLatency);
        }
    }

    auto t = readPlayHead (numSamples);
    double hostSeconds = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto s = pos->getTimeInSeconds()) hostSeconds = *s;

    // ---------------------------------------------------------------- MIDI: learn, program change, arp, phrase
    generated.clear();
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (midiLearn.handle (msg)) continue;
        if (msg.isProgramChange()) { pendingProgram.store (msg.getProgramChangeNumber()); triggerAsyncUpdate(); continue; }
        generated.addEvent (msg, meta.samplePosition);
    }
    // Preset audition: a 1.6 s A-minor chord, injected before the arp / phrase so their presets demonstrate too
    if (auditionRequest.exchange (false))
    {
        if (auditionLeft > 0) for (int nn : { 57, 60, 64 }) generated.addEvent (juce::MidiMessage::noteOff (1, nn), 0);
        for (int nn : { 57, 60, 64 }) generated.addEvent (juce::MidiMessage::noteOn (1, nn, 0.8f), 0);
        auditionLeft = (int) (1.6 * sr);
    }
    else if (auditionLeft > 0)
    {
        if (auditionLeft <= numSamples)
            for (int nn : { 57, 60, 64 }) generated.addEvent (juce::MidiMessage::noteOff (1, nn), juce::jmax (0, auditionLeft - 1));
        auditionLeft -= numSamples;
    }
    arp.process (generated, numSamples, t, synthEngine);
    phrase.process (generated, numSamples, t, synthEngine);

    if (! params.on (*hPower))
    {
        buffer.clear();
        midi.clear();
        return;
    }

    for (int start = 0; start < numSamples; start += kChunk)
    {
        const int n = juce::jmin (kChunk, numSamples - start);
        auto ct = t;
        ct.ppqStart += start * t.ppqPerSample;
        editorHostSeconds = hostSeconds + start / sr;
        processChunk (buffer, start, n, generated, ct, mode);
    }

    activeVoices.store (synthEngine.activeVoiceCount());
    effectivePoly.store (synthEngine.effectivePolyphony());

    if (params.on (*hArMidiOut)) midi.swapWith (generated);   // MIDI out where the host/format supports it
    else midi.clear();
}

void VocyraProcessor::processChunk (juce::AudioBuffer<float>& io, int start, int n, juce::MidiBuffer& midiBuf,
                                    const seq::BlockTime& t, int mode)
{
    for (int c = 0; c < NumCh; ++c) scratch.clear (c, 0, n);
    const bool runVoice = mode != 1;
    const bool runSynth = mode != 0;

    // ---------------------------------------------------------------- inputs
    auto mainIn = getBusBuffer (io, true, 0);
    const int inCh = mainIn.getNumChannels();
    const float* inL = inCh > 0 ? mainIn.getReadPointer (0, start) : nullptr;
    const float* inR = inCh > 1 ? mainIn.getReadPointer (1, start) : inL;
    for (int i = 0; i < n; ++i) monoIn[(size_t) i] = inL ? 0.5f * (inL[i] + inR[i]) : 0.0f;

    const float* scL = nullptr; const float* scR = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (io, true, 1);
        if (sc.getNumChannels() > 0) { scL = sc.getReadPointer (0, start); scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1, start) : scL; }
    }

    // Note editor: capture the raw take, optionally replace the live input with the edited (B) / original (A) take
    const bool rolling = t.playing || ! t.hostSync;
    noteEditor.captureBlock (monoIn.data(), n, rolling, editorHostSeconds);
    const int pb = params.idx (*hEdPlayback);
    if (pb > 0 && noteEditor.playbackBlock (editorPlay.data(), n, t.playing, editorHostSeconds, pb == 2))
        std::copy (editorPlay.begin(), editorPlay.begin() + n, monoIn.begin());

    sources.live.frozen = params.on (*hE3Freeze);
    sources.live.push (monoIn.data(), n);

    // ---------------------------------------------------------------- modulation (chunk rate)
    {
        seq::ModulationSystem::Inputs mi;
        mi.velocity = synthEngine.lastVelocity; mi.modWheel = synthEngine.modWheel; mi.aftertouch = synthEngine.aftertouch;
        mi.polyAT = synthEngine.mpePressure; mi.mpePressure = synthEngine.mpePressure; mi.mpeSlide = synthEngine.mpeSlide;
        mi.mpePitch = synthEngine.mpePitch; mi.arp = arp.modValue; mi.phrase = phrase.modValue;
        mi.envFollower = voice.envFollow; mi.pitchFollower = voice.pitchFollow; mi.formantFollower = voice.formantFollow;
        mi.gate = synthEngine.anyNoteHeld() || ! held.empty(); mi.noteOnCounter = synthEngine.noteOnCounter;
        modulation.process (t, n, mi);
    }
    updateSpectralSources (n);

    // ---------------------------------------------------------------- voice processor + harmony
    if (runVoice)
    {
        voice.process (monoIn.data(), vpOut.data(), n);
        harmony.process (scratch.getWritePointer (HmL), scratch.getWritePointer (HmR),
                         scratch.getWritePointer (HsL), scratch.getWritePointer (HsR), n);
    }
    else std::fill (vpOut.begin(), vpOut.begin() + n, 0.0f);

    // ---------------------------------------------------------------- MIDI (sample accurate inside the chunk) + synth
    std::array<synth::StereoBus, kNumEngines> buses;
    for (int e = 0; e < kNumEngines; ++e) buses[(size_t) e] = { scratch.getWritePointer (E1L + 2 * e), scratch.getWritePointer (E1R + 2 * e) };

    int seg = 0;
    for (const auto meta : midiBuf)
    {
        const int pos = meta.samplePosition - start;
        if (pos < 0) continue;
        if (pos >= n) break;
        const auto msg = meta.getMessage();
        if (runSynth && pos > seg) { synthEngine.render (buses, seg, pos - seg); seg = pos; }
        if (runSynth) synthEngine.handleMidi (msg);

        if (msg.isNoteOn())
        {
            held.push_back ({ msg.getNoteNumber(), msg.getFloatVelocity() });
            harmony.noteOn (msg.getNoteNumber());
            if (! runSynth) { synthEngine.lastVelocity = msg.getFloatVelocity(); ++synthEngine.noteOnCounter; }
        }
        else if (msg.isNoteOff())
        {
            held.erase (std::remove_if (held.begin(), held.end(), [&] (const HeldNote& h) { return h.note == msg.getNoteNumber(); }), held.end());
            harmony.noteOff (msg.getNoteNumber());
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) { held.clear(); harmony.allNotesOff(); }
        else if (! runSynth) synthEngine.handleMidi (msg);   // keep CC / wheel state for modulation in Process mode
    }
    if (runSynth && seg < n) synthEngine.render (buses, seg, n - seg);

    // global synth filter per engine bus
    const float cutoff = params.get (*hCutoff);
    if (runSynth && cutoff < 19500.0f)
    {
        const float q = 0.6f + params.get (*hReso) * 0.12f;
        for (int e = 0; e < kNumEngines; ++e)
            for (int c = 0; c < 2; ++c)
            {
                auto& f = busFilter[(size_t) e][(size_t) c];
                f.set (cutoff, q, sr);
                float* d = scratch.getWritePointer (E1L + 2 * e + c);
                for (int i = 0; i < n; ++i) d[i] = f.process (d[i], dsp::SVF::LP);
            }
    }

    // ---------------------------------------------------------------- latency alignment (Process / Hybrid)
    {
        const float L = (float) baseLatency;
        float* dryL = scratch.getWritePointer (DryL); float* dryR = scratch.getWritePointer (DryR);
        for (int i = 0; i < n; ++i)
        {
            const float xl = inL ? inL[i] : 0.0f, xr = inR ? inR[i] : 0.0f;
            if (L > 0.0f)
            {
                latencyDelay[8].push (xl); latencyDelay[9].push (xr);
                dryL[i] = latencyDelay[8].read (L); dryR[i] = latencyDelay[9].read (L);   // x[t - L], aligned with the PSOLA output
            }
            else { dryL[i] = xl; dryR[i] = xr; }
        }
        if (L > 0.0f && runSynth)
            for (int c = 0; c < 2 * kNumEngines; ++c)
            {
                float* d = scratch.getWritePointer (E1L + c);
                for (int i = 0; i < n; ++i) { latencyDelay[(size_t) c].push (d[i]); d[i] = latencyDelay[(size_t) c].read (L); }
            }
        for (int e = 0; e < kNumEngines; ++e)
        {
            scratch.addFrom (SynL, 0, scratch, E1L + 2 * e, 0, n);
            scratch.addFrom (SynR, 0, scratch, E1R + 2 * e, 0, n);
        }
    }

    // ---------------------------------------------------------------- vocoder
    if (params.on (*hVcOn))
    {
        const int routing = params.idx (*hRouting);
        // Parallel: modulator = (latency-aligned) dry input. Serial / Hybrid: modulator = processed voice.
        float* modBuf = editorPlay.data();
        const float* dl = scratch.getReadPointer (DryL); const float* dr = scratch.getReadPointer (DryR);
        for (int i = 0; i < n; ++i)
            modBuf[i] = (routing == 0 || ! runVoice) ? (runVoice ? 0.5f * (dl[i] + dr[i]) : monoIn[(size_t) i]) : vpOut[(size_t) i];

        float hz[16], gain[16];
        int count = 0;
        if (runSynth) count = synthEngine.getActiveNotes (hz, gain, 16);
        else for (const auto& h : held) if (count < 16) { hz[count] = midiToHz ((float) h.note); gain[count] = h.vel; ++count; }

        dsp::Vocoder::CarrierInputs ci;
        ci.extL = scL; ci.extR = scR;
        ci.choirL = scratch.getReadPointer (E2L); ci.choirR = scratch.getReadPointer (E2R);
        ci.synthL = scratch.getReadPointer (SynL); ci.synthR = scratch.getReadPointer (SynR);
        ci.noteHz = hz; ci.noteGain = gain; ci.numNotes = count;
        ci.fallbackHz = voice.currentDetectedHz;
        vocoder.process (modBuf, ci, scratch.getWritePointer (VcL), scratch.getWritePointer (VcR), n);
    }

    mixAndOutput (io, start, n, mode);
}

void VocyraProcessor::updateSpectralSources (int n) noexcept
{
    // Voice Freeze: capture the live input into the frozen spectral snapshot (A)
    const bool freeze = params.on (*hE4Freeze);
    const int source = params.idx (*hE4Source);
    const auto grabLive = [this]
    {
        const int len = sources.live.length();
        if (len < synth::SpectralAnalyzer::kSize) return false;
        for (int i = 0; i < synth::SpectralAnalyzer::kSize; ++i)
            specFrame[(size_t) i] = sources.live.read ((double) (len - synth::SpectralAnalyzer::kSize + i));
        return true;
    };
    if ((freeze && ! lastE4Freeze) || freezeRequest.exchange (false))
        if (grabLive()) spectral.analyse (specFrame.data(), sources.frozen);
    if (! freeze && lastE4Freeze && source == 0) sources.frozen.valid = false;
    lastE4Freeze = freeze;

    // Secondary snapshot (B): live spectrum, sample spectrum or synthetic formant spectrum
    spectralCounter += n;
    if (spectralCounter < 2048) return;
    spectralCounter = 0;
    if (source == 0)
    {
        if (grabLive()) spectral.analyse (specFrame.data(), sources.secondary);
    }
    else if (source == 1)
    {
        if (const auto* s = sources.sample.get(); s != nullptr && s->mono.getNumSamples() > synth::SpectralAnalyzer::kSize)
        {
            const int len = s->mono.getNumSamples();
            const int pos = (int) (params.get (*hE3Pos) * (float) (len - synth::SpectralAnalyzer::kSize));
            spectral.analyse (s->mono.getReadPointer (0, pos), sources.secondary);
        }
    }
    else
    {
        const float v = params.get (*hVowel);
        if (std::abs (v - lastVowelForSpectrum) > 0.002f)
        {
            const auto vw = synth::VowelPath::at (params.idx (*hVowelSet), v, synth::vowelTable ((synth::VoiceType) params.idx (*hE1Type)), &sources.customVowels);
            synth::SpectralAnalyzer::fromVowel (vw, (float) sr * 0.5f, sources.secondary);
            if (! freeze) sources.frozen = sources.secondary;
            lastVowelForSpectrum = v;
        }
    }
}

void VocyraProcessor::applyCompensation (int n) noexcept
{
    // Runs after the vocoder has consumed the (uncompensated) signals it needs.
    const float d = (float) extraLatency;
    float* bufs[15] { vpOut.data(),
                      scratch.getWritePointer (HmL), scratch.getWritePointer (HmR),
                      scratch.getWritePointer (HsL), scratch.getWritePointer (HsR),
                      scratch.getWritePointer (E1L), scratch.getWritePointer (E1R), scratch.getWritePointer (E2L), scratch.getWritePointer (E2R),
                      scratch.getWritePointer (E3L), scratch.getWritePointer (E3R), scratch.getWritePointer (E4L), scratch.getWritePointer (E4R),
                      scratch.getWritePointer (DryL), scratch.getWritePointer (DryR) };
    for (size_t k = 0; k < compDelay.size(); ++k)
    {
        auto& dl = compDelay[k];
        float* b = bufs[k];
        for (int i = 0; i < n; ++i) { dl.push (b[i]); b[i] = dl.read (d); }
    }
}

void VocyraProcessor::mixAndOutput (juce::AudioBuffer<float>& io, int start, int n, int mode)
{
    if (extraLatency > 0) applyCompensation (n);

    const int routing = params.idx (*hRouting);
    const bool vocoderOn = params.on (*hVcOn);
    bool anySolo = false;
    for (auto& m : mixH) anySolo |= params.on (*m.solo);

    const bool aux1 = getBusCount (false) > 1 && getBus (false, 1)->isEnabled();
    const bool aux2 = getBusCount (false) > 2 && getBus (false, 2)->isEnabled();

    float* fxL = scratch.getWritePointer (FxL);  float* fxR = scratch.getWritePointer (FxR);
    float* dirL = scratch.getWritePointer (DirL); float* dirR = scratch.getWritePointer (DirR);
    float* auxL = scratch.getWritePointer (AuxL); float* auxR = scratch.getWritePointer (AuxR);

    // channel sources: 0 voice (mono), 1 harmony, 2 vocoder, 3..6 engines, 7 dry
    for (int c = 0; c < kNumMixChannels; ++c)
    {
        const auto& m = mixH[(size_t) c];
        if (params.on (*m.mute) || (anySolo && ! params.on (*m.solo))) continue;
        if ((c == 0 || c == 1) && mode == 1) continue;
        if ((c >= 3 && c <= 6) && mode == 0) continue;

        float g = dbToGain (params.get (*m.level));
        if (params.on (*m.phase)) g = -g;
        if (c == 0 && routing == 2 && vocoderOn) g = 0.0f;     // Hybrid: the vocoder replaces the voice in the mix
        if (g == 0.0f) continue;

        const float pan = params.get (*m.pan);
        const float send = params.get (*m.send) * 0.01f;
        const int out = params.idx (*m.out);

        const float* l = nullptr; const float* r = nullptr;
        float pl = 1.0f, pr = 1.0f;
        if (c == 0) { l = r = vpOut.data(); panGains (pan, pl, pr); pl *= 1.41f; pr *= 1.41f; }
        else
        {
            const int base = c == 1 ? HmL : (c == 2 ? VcL : (c == 7 ? DryL : E1L + 2 * (c - 3)));
            l = scratch.getReadPointer (base); r = scratch.getReadPointer (base + 1);
            pl = juce::jmin (1.0f, 1.0f - pan); pr = juce::jmin (1.0f, 1.0f + pan);   // balance
        }
        pl *= g; pr *= g;

        float* oL; float* oR;
        if (out == 1 && aux1)      { oL = scratch.getWritePointer (A1L); oR = scratch.getWritePointer (A1R); }
        else if (out == 2 && aux2) { oL = scratch.getWritePointer (A2L); oR = scratch.getWritePointer (A2R); }
        else                       { oL = nullptr; oR = nullptr; }

        for (int i = 0; i < n; ++i)
        {
            const float xl = l[i] * pl, xr = r[i] * pr;
            if (oL != nullptr) { oL[i] += xl; oR[i] += xr; continue; }
            fxL[i] += xl * send; fxR[i] += xr * send;
            dirL[i] += xl * (1.0f - send); dirR[i] += xr * (1.0f - send);
        }
        // per-engine aux sends feed the FX "space" stage
        if (c >= 3 && c <= 6)
        {
            const float s = params.get (*engineSend[(size_t) (c - 3)]) * 0.01f;
            if (s > 0.0f) for (int i = 0; i < n; ++i) { auxL[i] += l[i] * pl * s; auxR[i] += r[i] * pr * s; }
        }
    }
    if (mode != 1)
    {
        scratch.addFrom (AuxL, 0, scratch, HsL, 0, n);
        scratch.addFrom (AuxR, 0, scratch, HsR, 0, n);
    }

    fx.process (fxL, fxR, auxL, auxR, n, hostBpm.load());

    // ---------------------------------------------------------------- master
    const float wet = mode == 1 ? 1.0f : params.get (*hDryWet) * 0.01f;
    const float* dryL = scratch.getReadPointer (DryL); const float* dryR = scratch.getReadPointer (DryR);
    const float targetGain = dbToGain (params.get (*hMaster));
    const float width = params.get (*hWidth) * 0.01f;
    const bool limit = params.on (*hLimit);
    const float ceiling = 0.966f;   // -0.3 dBFS
    const float rel = std::exp (-1.0f / (0.08f * (float) sr));

    auto mainOut = getBusBuffer (io, false, 0);
    float* outL = mainOut.getWritePointer (0, start);
    float* outR = mainOut.getNumChannels() > 1 ? mainOut.getWritePointer (1, start) : nullptr;

    float pkL = 0.0f, pkR = 0.0f, sqL = 0.0f, sqR = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        masterGainSm += (targetGain - masterGainSm) * 0.002f;
        float l = fxL[i] + dirL[i], r = fxR[i] + dirR[i];
        l = dryL[i] * (1.0f - wet) + l * wet;
        r = dryR[i] * (1.0f - wet) + r * wet;
        const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * width;
        l = (mid + side) * masterGainSm; r = (mid - side) * masterGainSm;
        if (limit)
        {
            const float pk = juce::jmax (std::abs (l), std::abs (r));
            const float g = pk > ceiling ? ceiling / pk : 1.0f;
            limiterGain = g < limiterGain ? g : g + (limiterGain - g) * rel;
            l *= limiterGain; r *= limiterGain;
        }
        l = juce::jlimit (-2.0f, 2.0f, l); r = juce::jlimit (-2.0f, 2.0f, r);
        outL[i] = l;
        if (outR) outR[i] = r;
        pkL = juce::jmax (pkL, std::abs (l)); pkR = juce::jmax (pkR, std::abs (r));
        sqL += l * l; sqR += r * r;
    }
    meter.peakL.store (juce::jmax (pkL, meter.peakL.load() * 0.92f));
    meter.peakR.store (juce::jmax (pkR, meter.peakR.load() * 0.92f));
    meter.rmsL.store (meterSmoothL.process (std::sqrt (sqL / (float) n)));
    meter.rmsR.store (meterSmoothR.process (std::sqrt (sqR / (float) n)));

    for (int b = 1; b <= 2; ++b)
    {
        if (b >= getBusCount (false) || ! getBus (false, b)->isEnabled()) continue;
        auto ab = getBusBuffer (io, false, b);
        const int src = b == 1 ? A1L : A2L;
        for (int c = 0; c < juce::jmin (2, ab.getNumChannels()); ++c)
            ab.copyFrom (c, start, scratch, src + c, 0, n);
    }
}

// ============================================================================ message thread
void VocyraProcessor::handleAsyncUpdate()
{
    const int p = pendingProgram.exchange (-1);
    if (p >= 0 && presets) presets->load (p);
}

void VocyraProcessor::timerCallback()
{
    sources.sample.collectGarbage();
}

bool VocyraProcessor::loadSample (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) return false;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));
    juce::AudioBuffer<float> tmp ((int) reader->numChannels, len);
    reader->read (&tmp, 0, len, 0, true, true);
    auto d = std::make_unique<synth::SampleData>();
    d->mono.setSize (1, len);
    d->mono.clear();
    for (int c = 0; c < tmp.getNumChannels(); ++c) d->mono.addFrom (0, 0, tmp, c, 0, len, 1.0f / (float) tmp.getNumChannels());
    d->sampleRate = reader->sampleRate;
    d->path = f.getFullPathName();
    samplePath = d->path;
    sources.sample.publish (std::move (d));
    return true;
}

juce::String VocyraProcessor::sampleName() const
{
    return samplePath.isEmpty() ? juce::String ("No sample") : juce::File (samplePath).getFileName();
}

bool VocyraProcessor::loadImpulse (int slot, const juce::File& f)
{
    if (! juce::isPositiveAndBelow (slot, kNumFxSlots)) return false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) return false;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 10.0));
    juce::AudioBuffer<float> ir (juce::jmin (2, (int) reader->numChannels), len);
    reader->read (&ir, 0, len, 0, true, ir.getNumChannels() > 1);
    fx.unit (slot).loadImpulse (std::move (ir), reader->sampleRate);
    irPaths[(size_t) slot] = f.getFullPathName();
    return true;
}

// ============================================================================ state
juce::ValueTree VocyraProcessor::getFullState()
{
    juce::ValueTree root (ids::root);
    root.setProperty (ids::version, kStateVersion, nullptr);
    root.appendChild (apvts.copyState(), nullptr);

    juce::ValueTree extra (ids::extra);
    extra.appendChild (arpToTree (arp.pattern.get()), nullptr);
    extra.appendChild (phraseToTree (phrase.pattern.get()), nullptr);
    extra.appendChild (motionToTree (modulation.motion.get()), nullptr);
    {
        juce::ValueTree ms (ids::modSteps);
        juce::StringArray vals;
        for (auto v : modulation.steps.get().v) vals.add (juce::String (v, 3));
        ms.setProperty ("v", vals.joinIntoString (" "), nullptr);
        extra.appendChild (ms, nullptr);
    }
    {
        juce::ValueTree cv (ids::customVowel);
        for (const auto& v : sources.customVowels)
        {
            juce::ValueTree t ("V");
            juce::StringArray f;
            for (int i = 0; i < 5; ++i) f.add (juce::String (v.freq[(size_t) i]) + "," + juce::String (v.bw[(size_t) i]) + "," + juce::String (v.gainDb[(size_t) i]));
            t.setProperty ("f", f.joinIntoString (" "), nullptr);
            cv.appendChild (t, nullptr);
        }
        extra.appendChild (cv, nullptr);
    }
    extra.appendChild (midiLearn.save(), nullptr);
    {
        juce::ValueTree s (ids::samples);
        juce::ValueTree g ("ASSET"); g.setProperty ("role", "granular", nullptr); g.setProperty ("path", samplePath, nullptr);
        s.appendChild (g, nullptr);
        for (int i = 0; i < kNumFxSlots; ++i)
            if (irPaths[(size_t) i].isNotEmpty())
            {
                juce::ValueTree ir ("ASSET"); ir.setProperty ("role", "ir" + juce::String (i), nullptr); ir.setProperty ("path", irPaths[(size_t) i], nullptr);
                s.appendChild (ir, nullptr);
            }
        extra.appendChild (s, nullptr);
    }
    extra.appendChild (noteEditor.saveState(), nullptr);
    juce::ValueTree ui (ids::ui); ui.setProperty ("scale", uiScale.load(), nullptr);
    extra.appendChild (ui, nullptr);
    root.appendChild (extra, nullptr);
    return root;
}

void VocyraProcessor::applyFullState (const juce::ValueTree& stateIn)
{
    auto state = stateIn.createCopy();
    if (! state.hasType (ids::root)) return;
    PresetManager::migrate (state);

    if (auto p = state.getChildWithName (apvts.state.getType()); p.isValid())
    {
        apvts.replaceState (p);
        // APVTS skips a parameter whose stored value equals its cached (rounded) value. A bool or choice
        // left at an in-between normalised value (e.g. 0.38 set by a host) would then not be restored,
        // so every parameter is snapped explicitly to its stored value.
        for (auto* ap : getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ap))
                if (auto* raw = apvts.getRawParameterValue (rp->getParameterID()))
                {
                    const float target = rp->convertTo0to1 (raw->load());
                    if (std::abs (rp->getValue() - target) > 1.0e-6f) rp->setValueNotifyingHost (target);
                }
    }
    const auto extra = state.getChildWithName (ids::extra);
    if (auto a = extra.getChildWithName (ids::arpSteps); a.isValid()) arp.pattern.publish (arpFromTree (a));
    if (auto p = extra.getChildWithName (ids::phraseSteps); p.isValid()) phrase.pattern.publish (phraseFromTree (p));
    if (auto m = extra.getChildWithName (ids::motion); m.isValid()) modulation.motion.publish (motionFromTree (m));
    if (auto ms = extra.getChildWithName (ids::modSteps); ms.isValid())
    {
        seq::ModStepPattern sp;
        auto vals = juce::StringArray::fromTokens (ms["v"].toString(), " ", "");
        for (int i = 0; i < juce::jmin (16, vals.size()); ++i) sp.v[(size_t) i] = vals[i].getFloatValue();
        modulation.steps.publish (sp);
    }
    if (auto mm = extra.getChildWithName (ids::midiMap); mm.isValid()) midiLearn.load (mm);
    if (auto s = extra.getChildWithName (ids::samples); s.isValid())
        for (const auto& a : s)
        {
            const juce::String role = a["role"].toString(), path = a["path"].toString();
            if (path.isEmpty()) continue;
            const juce::File f (path);
            if (! f.existsAsFile()) continue;   // the preset manager reports missing assets to the GUI
            if (role == "granular") loadSample (f);
            else if (role.startsWith ("ir")) loadImpulse (role.substring (2).getIntValue(), f);
        }
    if (auto e = extra.getChildWithName (ids::editor); e.isValid()) noteEditor.loadState (e);
    if (auto ui = extra.getChildWithName (ids::ui); ui.isValid()) uiScale.store ((float) (double) ui.getProperty ("scale", 1.0));
}

void VocyraProcessor::resetToInit()
{
    for (auto* p : getParameters()) p->setValueNotifyingHost (p->getDefaultValue());
    arp.pattern.publish (seq::ArpPattern {});
    phrase.pattern.publish (seq::PhraseSequencer::defaultPattern());
    modulation.motion.publish (seq::MotionCurves::defaults());
    modulation.steps.publish (seq::ModStepPattern {});
}

void VocyraProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = getFullState().createXml()) copyXmlToBinary (*xml, dest);
}

void VocyraProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        applyFullState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* VocyraProcessor::createEditor() { return new VocyraEditor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new vocyra::VocyraProcessor(); }
