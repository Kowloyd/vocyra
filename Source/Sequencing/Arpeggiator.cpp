#include "Arpeggiator.h"

namespace vocyra::seq
{
Arpeggiator::Arpeggiator (const Params& p) : P (p)
{
    on = &P.h ("ar_on"); mode = &P.h ("ar_mode"); rate = &P.h ("ar_rate"); swing = &P.h ("ar_swing"); gate = &P.h ("ar_gate");
    octaves = &P.h ("ar_octaves"); length = &P.h ("ar_length"); velocity = &P.h ("ar_velocity"); accent = &P.h ("ar_accent");
    prob = &P.h ("ar_prob"); humanize = &P.h ("ar_humanize"); steps = &P.h ("ar_steps"); hold = &P.h ("ar_hold");
    latch = &P.h ("ar_latch"); retrig = &P.h ("ar_retrig"); sync = &P.h ("ar_sync"); freeBpm = &P.h ("ar_freeBpm");
}

void Arpeggiator::prepare (double sampleRate)
{
    sr = sampleRate;
    clock.sampleRate = sr;
    for (auto* v : { &held, &order, &latched, &seq }) v->reserve (128);
    offs.reserve (256);
    tmpSeq.reserve (128);
    scratch.ensureSize (4096);
    reset();
}

void Arpeggiator::reset()
{
    held.clear(); order.clear(); latched.clear(); seq.clear(); offs.clear();
    physicalDown = false; stepIndex = seqIndex = 0;
    clock.resetFree();
}

void Arpeggiator::buildSequence() noexcept
{
    const bool useLatch = P.on (*latch) || P.on (*hold);
    const auto& src = useLatch ? latched : order;
    seq.clear();
    if (src.empty()) return;

    std::array<int, 128> sorted {}; int n = 0;
    for (int note : src) if (std::find (sorted.begin(), sorted.begin() + n, note) == sorted.begin() + n) sorted[(size_t) n++] = note;
    std::array<int, 128> played = sorted;                 // keep "as played" order
    std::sort (sorted.begin(), sorted.begin() + n);

    const int oct = juce::jlimit (1, 4, P.idx (*octaves));
    auto expand = [&] (const std::array<int, 128>& base, bool octaveFirst)
    {
        if (octaveFirst) { for (int i = 0; i < n; ++i) for (int o = 0; o < oct; ++o) seq.push_back (base[(size_t) i] + 12 * o); }
        else             { for (int o = 0; o < oct; ++o) for (int i = 0; i < n; ++i) seq.push_back (base[(size_t) i] + 12 * o); }
    };

    switch (P.idx (*mode))
    {
        case 0: case 3: case 5: case 9: expand (sorted, false); break;                 // Up, Random, Chord, Custom
        case 1: expand (sorted, false); std::reverse (seq.begin(), seq.end()); break;   // Down
        case 2:                                                                          // Up/Down
        {
            expand (sorted, false);
            for (int i = (int) seq.size() - 2; i > 0; --i) seq.push_back (seq[(size_t) i]);
            break;
        }
        case 4: expand (played, false); break;                                          // As played
        case 6: expand (sorted, true); break;                                           // Octave
        case 7: case 8:                                                                  // Converge / Diverge
        {
            expand (sorted, false);
            auto& tmp = tmpSeq; tmp.clear();
            int lo = 0, hi = (int) seq.size() - 1;
            while (lo <= hi) { tmp.push_back (seq[(size_t) lo++]); if (lo <= hi) tmp.push_back (seq[(size_t) hi--]); }
            if (P.idx (*mode) == 8) std::reverse (tmp.begin(), tmp.end());
            seq.swap (tmp);
            break;
        }
        default: expand (sorted, false); break;
    }
}

void Arpeggiator::emitStep (int64_t k, int offset, juce::MidiBuffer& out, synth::SynthEngine& synth, double samplesPerStep) noexcept
{
    const int nSteps = juce::jlimit (1, kMaxSteps, P.idx (*steps));
    stepIndex = (int) (k % nSteps);
    currentStep.store (stepIndex);
    modValue = nSteps > 1 ? (float) stepIndex / (float) (nSteps - 1) : 0.0f;
    if (seq.empty()) return;

    const auto& s = pat.steps[(size_t) stepIndex];
    if (! s.on) return;
    if (rng.uni() > P.get (*prob) * 0.01f * s.probability) return;

    const int m = P.idx (*mode);
    const int fixedVel = P.idx (*velocity);
    float vel = (fixedVel > 0 ? (float) fixedVel / 127.0f : 0.8f) * s.velocity;
    if (s.accent) vel += P.get (*accent) * 0.004f;
    vel = juce::jlimit (0.05f, 1.0f, vel);

    const float fixedLen = P.get (*length);
    const int64_t lenSamples = juce::jmax<int64_t> (16, (int64_t) (fixedLen > 0.0f ? fixedLen * 0.001f * sr
                                                                                    : samplesPerStep * P.get (*gate) * 0.01f * s.gate));
    const int human = (int) (P.get (*humanize) * 0.01f * 0.012 * sr * rng.uni());
    const int at = juce::jmin (offset + human, blockLen - 1);

    std::array<int, 16> notes {}; int count = 0;
    if (m == 5) { for (int x : seq) if (count < 16) notes[(size_t) count++] = x; }        // Chord
    else if (m == 3) notes[(size_t) count++] = seq[(size_t) (rng.next() % seq.size())];  // Random
    else { notes[(size_t) count++] = seq[(size_t) (seqIndex % (int) seq.size())]; ++seqIndex; }

    for (int c = 0; c < count; ++c)
    {
        const int note = juce::jlimit (0, 127, notes[(size_t) c] + s.pitch);
        // close a still-sounding instance of the same note first
        for (size_t i = 0; i < offs.size(); ++i)
            if (offs[i].note == note) { out.addEvent (juce::MidiMessage::noteOff (1, note), at); offs.erase (offs.begin() + (long) i); break; }

        synth::NoteExtras ex;
        ex.valid = true; ex.vowel = s.vowel; ex.pan = s.pan; ex.formant = s.formant; ex.breath = s.breath; ex.vibrato = s.vibrato;
        synth.setNoteExtras (note, ex);
        out.addEvent (juce::MidiMessage::noteOn (1, note, vel), at);
        offs.push_back ({ note, (int64_t) at + lenSamples });
    }
}

void Arpeggiator::flushOffs (juce::MidiBuffer& out, int numSamples) noexcept
{
    for (size_t i = 0; i < offs.size();)
    {
        if (offs[i].samplesLeft < numSamples)
        {
            out.addEvent (juce::MidiMessage::noteOff (1, offs[i].note), (int) juce::jmax<int64_t> (0, offs[i].samplesLeft));
            offs.erase (offs.begin() + (long) i);
        }
        else { offs[i].samplesLeft -= numSamples; ++i; }
    }
}

void Arpeggiator::process (juce::MidiBuffer& midi, int numSamples, const BlockTime& t, synth::SynthEngine& synth) noexcept
{
    pattern.fetch (pat, patVersion);
    const bool enabled = P.on (*on);

    if (! enabled)
    {
        if (wasOn)
        {
            for (auto& o : offs) midi.addEvent (juce::MidiMessage::noteOff (1, o.note), 0);
            offs.clear(); latched.clear(); order.clear(); held.clear();
        }
        wasOn = false;
        return;
    }
    wasOn = true;

    auto& out = scratch;
    out.clear();
    blockLen = numSamples;
    const bool useLatch = P.on (*latch), useHold = P.on (*hold);
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
        {
            const int n = msg.getNoteNumber();
            if (! physicalDown)
            {
                if (useLatch) latched.clear();
                if (P.on (*retrig)) { seqIndex = 0; clock.resetFree(); }
            }
            physicalDown = true;
            held.push_back (n);
            order.push_back (n);
            if (useLatch || useHold) latched.push_back (n);
        }
        else if (msg.isNoteOff())
        {
            const int n = msg.getNoteNumber();
            held.erase (std::remove (held.begin(), held.end(), n), held.end());
            order.erase (std::remove (order.begin(), order.end(), n), order.end());
            if (held.empty()) physicalDown = false;
        }
        else out.addEvent (msg, meta.samplePosition);
    }
    if (! useLatch && ! useHold) latched.clear();
    buildSequence();

    const double stepBeats = choices::rateToBeats (P.idx (*rate));
    const double bpm = (P.on (*sync) && t.hostSync && t.bpm > 0.0) ? t.bpm : (double) P.get (*freeBpm);
    const double samplesPerStep = stepBeats * 60.0 / bpm * sr;

    clock.forEachStep (t, stepBeats, P.get (*swing) * 0.01f, numSamples, P.on (*sync), (double) P.get (*freeBpm),
                       [&] (int offset, int64_t k) { emitStep (k, offset, out, synth, samplesPerStep); });
    flushOffs (out, numSamples);
    midi.swapWith (out);
}
}
