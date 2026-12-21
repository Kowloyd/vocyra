#include "HarmonyEngine.h"

namespace vocyra::dsp
{
namespace { constexpr int kCtrl = 64; }

HarmonyEngine::HarmonyEngine (const Params& p, VoiceProcessor& v) : P (p), vp (v)
{
    on = &P.h ("hm_on"); mode = &P.h ("hm_mode"); lead = &P.h ("hm_voiceLead"); chord = &P.h ("hm_chord");
    chordRoot = &P.h ("hm_chordRoot"); mixP = &P.h ("hm_mix"); formantAll = &P.h ("hm_formant");
    key = &P.h ("vp_key"); scale = &P.h ("vp_scale"); mask = &P.h ("vp_customMask");
    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const juce::String p_ = "h" + juce::String (i + 1) + "_";
        vh[(size_t) i] = { &P.h (p_ + "on"), &P.h (p_ + "interval"), &P.h (p_ + "fine"), &P.h (p_ + "formant"),
                           &P.h (p_ + "level"), &P.h (p_ + "pan"), &P.h (p_ + "delay"), &P.h (p_ + "humanize"),
                           &P.h (p_ + "vibrato"), &P.h (p_ + "attack"), &P.h (p_ + "decay"), &P.h (p_ + "sustain"),
                           &P.h (p_ + "release"), &P.h (p_ + "send") };
    }
    for (auto& n : voiceNote) n.store (0.0f);
}

void HarmonyEngine::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    const int ringLen = vp.analyzer.latencySamples() / kCtrl + 8;
    for (auto& v : voices)
    {
        v.shifter.prepare (sr, vp.analyzer);
        v.delay.prepare ((int) (0.3 * sr));
        v.env.setSampleRate (sr);
        v.ratioRing.assign ((size_t) ringLen, 1.0f);
    }
    tmp.assign ((size_t) maxBlock, 0.0f);
    held.reserve (128);
    reset();
}

void HarmonyEngine::reset()
{
    for (auto& v : voices) { v.shifter.reset(); v.delay.clear(); v.env.reset(); v.midiNote = -1; }
    held.clear();
    ctrlWrite = 0;
}

void HarmonyEngine::noteOn (int note) noexcept
{
    held.erase (std::remove (held.begin(), held.end(), note), held.end());
    held.push_back (note);
    assignMidiNotes();
}

void HarmonyEngine::noteOff (int note) noexcept
{
    held.erase (std::remove (held.begin(), held.end(), note), held.end());
    assignMidiNotes();
}

void HarmonyEngine::assignMidiNotes() noexcept
{
    std::array<int, kNumHarmonyVoices> enabled {};
    int nEnabled = 0;
    for (int i = 0; i < kNumHarmonyVoices; ++i) if (P.on (*vh[(size_t) i].on)) enabled[(size_t) nEnabled++] = i;

    std::vector<int> notes (held.end() - juce::jmin ((int) held.size(), nEnabled), held.end());   // newest notes win
    std::sort (notes.begin(), notes.end());

    std::array<int, kNumHarmonyVoices> assigned; assigned.fill (-1);
    if (P.on (*lead))
    {
        // greedy minimal-movement voice leading: each note goes to the free voice whose previous note is closest
        std::array<bool, kNumHarmonyVoices> used {};
        for (int note : notes)
        {
            int best = -1, bestDist = 1000;
            for (int k = 0; k < nEnabled; ++k)
            {
                const int vi = enabled[(size_t) k];
                if (used[(size_t) vi]) continue;
                const int prev = voices[(size_t) vi].midiNote;
                const int d = prev < 0 ? 500 + k : std::abs (prev - note);
                if (d < bestDist) { bestDist = d; best = vi; }
            }
            if (best >= 0) { used[(size_t) best] = true; assigned[(size_t) best] = note; }
        }
    }
    else
    {
        for (size_t k = 0; k < notes.size(); ++k) assigned[(size_t) enabled[k]] = notes[k];
    }

    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        auto& v = voices[(size_t) i];
        if (assigned[(size_t) i] >= 0)
        {
            if (v.midiNote < 0) v.env.noteOn();
            v.midiNote = assigned[(size_t) i];
        }
        else if (v.midiNote >= 0)
        {
            v.env.noteOff();
            v.midiNote = -1;
        }
    }
}

float HarmonyEngine::semisFor (int i, float leadMidi) noexcept
{
    const auto& h = vh[(size_t) i];
    const int interval = P.idx (*h.interval);
    const int k = P.idx (*key);
    const uint16_t m = scaleMask (P.idx (*scale), P.idx (*mask));
    const int leadNote = quantizeToScale (leadMidi, k, m);

    switch (P.idx (*mode))
    {
        case 0: return (float) interval;                                       // Fixed (semitones)
        case 1: return (float) (scaleStep (leadNote, interval, k, m) - leadNote); // Scale (degrees)
        case 2:                                                                 // Chord (chord-tone steps)
        {
            const auto& iv = chordIntervals (P.idx (*chord));
            const int root = P.idx (*chordRoot);
            int tones[64]; int count = 0, leadIdx = 0;
            for (int oct = -3; oct <= 3 && count < 60; ++oct)
                for (int s : iv)
                {
                    const int note = 12 * ((leadNote / 12) + oct) + root + (s % 12);
                    if (count < 64) tones[count++] = note;
                }
            std::sort (tones, tones + count);
            count = (int) (std::unique (tones, tones + count) - tones);
            int bestD = 1000;
            for (int t = 0; t < count; ++t)
                if (std::abs (tones[t] - leadNote) < bestD) { bestD = std::abs (tones[t] - leadNote); leadIdx = t; }
            const int idx = juce::jlimit (0, count - 1, leadIdx + interval);
            return (float) (tones[idx] - leadNote);
        }
        case 3:                                                                 // MIDI
            return voices[(size_t) i].midiNote >= 0 ? (float) voices[(size_t) i].midiNote - leadMidi : voices[(size_t) i].lastSemis;
        default: break;
    }
    return 0.0f;
}

void HarmonyEngine::process (float* outL, float* outR, float* sendL, float* sendR, int n) noexcept
{
    if (! P.on (*on))
    {
        for (auto& note : voiceNote) note.store (0.0f);
        return;
    }

    const int ringLen = (int) voices[0].ratioRing.size();
    const int delayBlocks = vp.analyzer.latencySamples() / kCtrl;
    const bool midiMode = P.idx (*mode) == 3;
    const float mixGain = P.get (*mixP) * 0.01f;
    const float leadMidi = vp.voiced ? hzToMidi (vp.currentDetectedHz) : -1.0f;

    // input-gated envelopes for non-MIDI modes
    if (! midiMode)
    {
        const bool open = vp.voiced || vp.envFollow > 0.01f;
        if (open != gateWasOpen)
            for (auto& v : voices) { if (open) v.env.noteOn(); else v.env.noteOff(); }
        gateWasOpen = open;
    }

    for (int i = 0; i < kNumHarmonyVoices; ++i)
    {
        const auto& h = vh[(size_t) i];
        auto& v = voices[(size_t) i];
        if (! P.on (*h.on)) { voiceNote[(size_t) i].store (0.0f); continue; }

        v.env.setParameters ({ P.get (*h.a) * 0.001f, P.get (*h.d) * 0.001f, P.get (*h.s) * 0.01f, P.get (*h.r) * 0.001f });
        const float human = P.get (*h.humanize) * 0.01f;
        const float vib = P.get (*h.vibrato) * 0.01f;
        const float fFactor = semisToRatio (P.get (*h.formant) + P.get (*formantAll));
        const float lvl = dbToGain (P.get (*h.level)) * mixGain;
        float pl, pr; panGains (P.get (*h.pan), pl, pr);
        const float send = P.get (*h.send) * 0.01f;
        const float delaySamples = P.get (*h.delay) * 0.001f * (float) sr;

        int64_t cw = ctrlWrite;
        const int64_t blockStart = vp.analyzer.writePos() - n;
        for (int pos = 0; pos < n; pos += kCtrl)
        {
            const int len = juce::jmin (kCtrl, n - pos);
            const float dt = (float) len / (float) sr;
            float semis = v.lastSemis;
            if (leadMidi > 0.0f) { semis = semisFor (i, leadMidi); v.lastSemis = semis; }

            if (rng.uni() < 0.03f) v.driftTarget = rng.bi();
            v.drift += (v.driftTarget - v.drift) * 0.05f;
            v.vibPh += kTwoPi * (5.2f + 0.3f * (float) i) * dt;
            if (v.vibPh > kTwoPi) v.vibPh -= kTwoPi;
            const float cents = P.get (*h.fine) + human * 18.0f * v.drift + vib * 35.0f * std::sin (v.vibPh);

            v.ratioRing[(size_t) (cw % ringLen)] = std::exp2 ((semis * 100.0f + cents) / 1200.0f);
            const int64_t rd = juce::jmax<int64_t> (0, cw - delayBlocks);
            v.shifter.setRatio (v.ratioRing[(size_t) (rd % ringLen)], fFactor);
            ++cw;
            v.shifter.process (tmp.data() + pos, len, blockStart + pos);
        }
        voiceNote[(size_t) i].store (leadMidi > 0.0f ? leadMidi + v.lastSemis : 0.0f);

        // humanised timing: small random extra delay
        const float timing = delaySamples + human * 0.004f * (float) sr * (0.5f + 0.5f * v.drift);
        for (int s = 0; s < n; ++s)
        {
            v.delay.push (tmp[(size_t) s]);
            const float y = v.delay.read (timing) * v.env.getNextSample() * lvl;
            outL[s] += y * pl; outR[s] += y * pr;
            sendL[s] += y * pl * send; sendR[s] += y * pr * send;
        }
    }
    ctrlWrite += (n + kCtrl - 1) / kCtrl;
}
}
