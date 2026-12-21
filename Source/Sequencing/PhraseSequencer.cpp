#include "PhraseSequencer.h"

namespace vocyra::seq
{
PhraseSequencer::PhraseSequencer (const Params& p) : P (p)
{
    on = &P.h ("ps_on"); steps = &P.h ("ps_steps"); rate = &P.h ("ps_rate"); swing = &P.h ("ps_swing");
    transpose = &P.h ("ps_transpose"); hold = &P.h ("ps_hold"); retrig = &P.h ("ps_retrig"); variation = &P.h ("ps_variation");
    reverse = &P.h ("ps_reverse"); sync = &P.h ("ps_sync"); midiTrig = &P.h ("ps_midiTrig"); vowelTime = &P.h ("ps_vowelTime");
    vowelSmooth = &P.h ("ps_vowelSmooth"); vowelLen = &P.h ("ps_vowelLen"); syllLen = &P.h ("ps_syllLen");
    humanize = &P.h ("ps_humanize"); timing = &P.h ("ps_timing");

    pattern.publish (defaultPattern());
}

PhrasePattern PhraseSequencer::defaultPattern()
{
    // a musical default phrase: chant syllables over a minor figure
    static const int notes[] { 0, 0, 3, 5, 7, 5, 3, 0, 0, 7, 10, 12, 10, 7, 5, 3 };
    static const int sylls[] { 1, 5, 2, 6, 12, 7, 3, 1, 8, 9, 4, 13, 10, 6, 14, 11 };
    PhrasePattern def;
    for (int i = 0; i < kMaxSteps; ++i)
    {
        auto& s = def.steps[(size_t) i];
        s.note = notes[i % 16];
        s.syllable = sylls[i % 16];
        s.vowel = i % 5;
        s.accent = (i % 4) == 0;
        s.type = (i % 8 == 7) ? StepType::Rest : StepType::Note;
    }
    return def;
}

void PhraseSequencer::prepare (double sampleRate)
{
    sr = sampleRate;
    offs.reserve (256);
    scratch.ensureSize (4096);
    reset();
}

void PhraseSequencer::reset()
{
    offs.clear();
    freeBeat = 0.0;
    keyDown = false; triggerKey = -1; lastNote = -1; lastCycleStep = -1;
}

void PhraseSequencer::trigger (int idx, int offset, double samplesPerBeat, double stepBeats, juce::MidiBuffer& out, synth::SynthEngine& synth) noexcept
{
    const auto& s = pat.steps[(size_t) idx];
    currentStep.store (idx);
    modValue = juce::jlimit (0.0f, 1.0f, ((float) s.note + 24.0f) / 48.0f);

    if (s.skip || s.type == StepType::Rest) return;
    if (rng.uni() > s.probability) return;

    const double stepSamples = stepBeats * s.length * samplesPerBeat;
    const int64_t len = (int64_t) juce::jmax (16.0, stepSamples * s.gate * P.get (*syllLen) * 0.01);
    const int jitter = (int) ((P.get (*timing) + P.get (*humanize) * 0.2f * rng.bi()) * 0.001f * (float) sr);
    const int at = juce::jlimit (0, blockLen - 1, offset + jitter);

    if (s.type == StepType::Tie)
    {
        for (auto& o : offs) if (o.note == lastNote) o.at = juce::jmax<int64_t> (o.at, (int64_t) at + len);
        return;
    }

    int base = (P.on (*midiTrig) && triggerKey >= 0 ? triggerKey : 60) + P.idx (*transpose) + s.note;
    if (rng.uni() < P.get (*variation) * 0.01f) base += rng.uni() < 0.5f ? 12 : -12;
    base = juce::jlimit (0, 127, base);

    const int ratchets = juce::jlimit (1, 4, s.ratchet);
    const int64_t sub = (int64_t) (stepSamples / ratchets);
    for (int r = 0; r < ratchets; ++r)
    {
        const int pos = (int) juce::jmin<int64_t> (blockLen - 1, at + sub * r);
        synth::NoteExtras ex;
        ex.valid = true;
        ex.syllable = s.syllable;
        ex.vowel = s.vowel;
        ex.vowelTime = P.on (*vowelSmooth) ? P.get (*vowelTime) * (2.0f - P.get (*vowelLen) * 0.01f) : 1.0f;
        ex.pan = s.pan; ex.formant = s.formant + s.pitch;
        ex.slide = s.slide;
        synth.setNoteExtras (base, ex);

        // slide: overlap (legato) by delaying the previous note-off past this note-on
        for (size_t i = 0; i < offs.size(); ++i)
            if (offs[i].note == base) { out.addEvent (juce::MidiMessage::noteOff (1, base), pos); offs.erase (offs.begin() + (long) i); break; }
        if (s.slide) for (auto& o : offs) o.at = juce::jmax<int64_t> (o.at, (int64_t) pos + 32);

        const float vel = juce::jlimit (0.05f, 1.0f, s.velocity + (s.accent ? 0.2f : 0.0f));
        out.addEvent (juce::MidiMessage::noteOn (1, base, vel), pos);
        offs.push_back ({ base, (int64_t) pos + (ratchets > 1 ? juce::jmax<int64_t> (16, sub * 7 / 10) : len) });
    }
    lastNote = base;
}

void PhraseSequencer::process (juce::MidiBuffer& midi, int numSamples, const BlockTime& t, synth::SynthEngine& synth) noexcept
{
    pattern.fetch (pat, patVersion);
    blockLen = numSamples;

    if (! P.on (*on))
    {
        for (auto& o : offs) midi.addEvent (juce::MidiMessage::noteOff (1, o.note), 0);
        offs.clear();
        return;
    }

    auto& out = scratch;
    out.clear();
    const bool trig = P.on (*midiTrig);
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (trig && msg.isNoteOn())
        {
            if (! keyDown && P.on (*retrig)) { freeBeat = 0.0; lastCycleStep = -1; }
            keyDown = true; triggerKey = msg.getNoteNumber();
        }
        else if (trig && msg.isNoteOff())
        {
            if (msg.getNoteNumber() == triggerKey) keyDown = false;
        }
        else if (! (trig && msg.isNoteOnOrOff())) out.addEvent (msg, meta.samplePosition);
    }

    const bool running = ! trig || keyDown || (P.on (*hold) && triggerKey >= 0);
    const int n = juce::jlimit (1, kMaxSteps, P.idx (*steps));
    const double stepBeats = choices::rateToBeats (P.idx (*rate));
    const bool hostRun = P.on (*sync) && t.hostSync && t.playing && ! trig;
    const double bpm = (t.hostSync && t.bpm > 0.0) ? t.bpm : 120.0;
    const double samplesPerBeat = 60.0 / bpm * sr;
    const double pps = 1.0 / samplesPerBeat;

    // variable step lengths: cumulative layout of one cycle
    std::array<double, kMaxSteps + 1> startBeat {};
    for (int i = 0; i < n; ++i)
        startBeat[(size_t) i + 1] = startBeat[(size_t) i] + stepBeats * juce::jlimit (0.25, 4.0, (double) pat.steps[(size_t) i].length);
    const double cycle = startBeat[(size_t) n];
    const float sw = P.get (*swing) * 0.01f;
    const bool rev = P.on (*reverse);

    if (running && cycle > 0.0)
    {
        const double b0 = hostRun ? t.ppqStart : freeBeat;
        const double b1 = b0 + pps * numSamples;
        for (int64_t c = (int64_t) std::floor (b0 / cycle); (double) c * cycle < b1; ++c)
        {
            for (int i = 0; i < n; ++i)
            {
                double sb = (double) c * cycle + startBeat[(size_t) i];
                if (i & 1) sb += sw * stepBeats * 0.5;
                if (sb < b0 || sb >= b1) continue;
                const int64_t id = c * n + i;
                if (id == lastCycleStep) continue;
                lastCycleStep = id;
                const int idx = rev ? n - 1 - i : i;
                trigger (idx, (int) ((sb - b0) / pps), samplesPerBeat, stepBeats, out, synth);
            }
        }
        if (! hostRun) freeBeat = b1;
    }
    else if (! running)
    {
        currentStep.store (-1);
    }

    for (size_t i = 0; i < offs.size();)
    {
        if (offs[i].at < numSamples || ! running)
        {
            out.addEvent (juce::MidiMessage::noteOff (1, offs[i].note), (int) juce::jlimit<int64_t> (0, numSamples - 1, offs[i].at));
            offs.erase (offs.begin() + (long) i);
        }
        else { offs[i].at -= numSamples; ++i; }
    }
    midi.swapWith (out);
}
}
