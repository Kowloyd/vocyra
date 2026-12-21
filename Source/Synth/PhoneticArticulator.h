#pragma once

#include "Formants.h"

namespace vocyra::synth
{
/**
    Parametric (Klatt-style) consonant articulation.

    This is deliberately NOT vowel-formant-only fakery and NOT text-to-speech:
    each syllable onset is built from the acoustic cues that make consonants
    perceptible in synthesis research:
      - stop closure (silence or voice bar) + release burst at the place-of-
        articulation frequency + aspiration for voiceless stops (P T K)
      - nasal murmur with low-pass voicing and an anti-resonance (M N)
      - frication noise bands (S) / aspiration through the vocal tract (H)
      - formant transitions from the consonant locus into the vowel (L R and all stops)
    The result is "synthetic articulation": rhythmic chant syllables with
    recognisable onsets, not intelligible speech. Recorded phoneme assets can be
    layered later through the Granular engine (see docs/ARCHITECTURE.md).
*/
class PhoneticArticulator
{
public:
    enum Consonant { None = 0, B, D, G, K, L, M, N, R, P, T, S, H, Count };

    struct Syllable { Consonant consonant = None; int vowel = 0; };

    // Syllables exposed in the sequencer: BA DA GA KA LA MA NA RA PA TA SA HA HE HO
    static const std::array<Syllable, 14>& syllables()
    {
        static const std::array<Syllable, 14> s {{
            { B, 0 }, { D, 0 }, { G, 0 }, { K, 0 }, { L, 0 }, { M, 0 }, { N, 0 },
            { R, 0 }, { P, 0 }, { T, 0 }, { S, 0 }, { H, 0 }, { H, 1 }, { H, 3 } }};
        return s;
    }
    static juce::StringArray syllableNames()
    {
        return { "-", "BA", "DA", "GA", "KA", "LA", "MA", "NA", "RA", "PA", "TA", "SA", "HA", "HE", "HO" };
    }

    struct Output
    {
        float voicedGain = 1.0f;   // multiplies the glottal source
        float noise      = 0.0f;   // noise to inject BEFORE the formant bank (aspiration)
        float burst      = 0.0f;   // noise to add AFTER the formant bank (burst / frication)
        float locusMix   = 0.0f;   // 0 = vowel formants, 1 = locus formants
        float nasalLP    = 0.0f;   // amount of nasal murmur colouring
    };

    void prepare (double sampleRate) { sr = sampleRate; burstFilter.reset(); }

    void trigger (Consonant c, float intensity, float articulation) noexcept
    {
        cons = c;
        amount = juce::jlimit (0.0f, 1.0f, intensity);
        const float speed = juce::jmap (articulation, 1.6f, 0.6f);   // articulation 0 = lazy, 1 = crisp
        t = 0;
        const auto msToS = [this] (float ms) { return (int) (ms * 0.001f * (float) sr); };
        closure = transition = burstLen = aspir = fric = 0;
        switch (c)
        {
            case B: case D: case G: closure = msToS (35 * speed); burstLen = msToS (8);  transition = msToS (45 * speed); break;
            case P: case T: case K: closure = msToS (45 * speed); burstLen = msToS (12); aspir = msToS (40 * speed); transition = msToS (50 * speed); break;
            case M: case N:         closure = msToS (60 * speed); transition = msToS (40 * speed); break;
            case L: case R:         transition = msToS (70 * speed); break;
            case S:                 fric = msToS (110 * speed); transition = msToS (30 * speed); break;
            case H:                 aspir = msToS (70 * speed); transition = msToS (20 * speed); break;
            default: break;
        }
        float bf = 1500.0f, bq = 1.0f;
        switch (c)
        {
            case B: case P: case M: bf = 800.0f;  bq = 0.7f; break;
            case D: case T: case N: bf = 4000.0f; bq = 1.2f; break;
            case G: case K:         bf = 2100.0f; bq = 2.5f; break;
            case S:                 bf = 6500.0f; bq = 1.5f; break;
            default: break;
        }
        burstFilter.set (bf, bq, sr);
    }

    // Formant locus (start of the transition) for this consonant
    Vowel locus (const Vowel& v) const noexcept
    {
        Vowel l = v;
        switch (cons)
        {
            case B: case P: case M: l.freq[0] = 250; l.freq[1] = 900;  l.freq[2] = 2300; break;
            case D: case T: case N: case S: l.freq[0] = 280; l.freq[1] = 1800; l.freq[2] = 2700; break;
            case G: case K:         l.freq[0] = 280; l.freq[1] = 2300; l.freq[2] = 2450; break;
            case L:                 l.freq[0] = 350; l.freq[1] = 1100; l.freq[2] = 2900; break;
            case R:                 l.freq[0] = 350; l.freq[1] = 1200; l.freq[2] = 1600; break;
            default: break;
        }
        return l;
    }

    bool active() const noexcept { return cons != None && t < closure + burstLen + aspir + fric + transition; }

    inline Output process (float whiteNoise) noexcept
    {
        Output o;
        if (cons == None) return o;
        const int a = closure, b = a + burstLen, c = b + aspir + fric, d = c + transition;
        const bool voicedCons = (cons == B || cons == D || cons == G || cons == M || cons == N || cons == L || cons == R);

        if (t < a)                       // closure
        {
            o.voicedGain = (cons == M || cons == N) ? 0.55f : (voicedCons ? 0.08f : 0.0f);
            o.nasalLP    = (cons == M || cons == N) ? 1.0f : 0.0f;
            o.locusMix   = 1.0f;
        }
        else if (t < b)                  // burst
        {
            const float e = 1.0f - (float) (t - a) / (float) juce::jmax (1, burstLen);
            o.burst = burstFilter.process (whiteNoise, dsp::SVF::BPNorm) * e * 2.5f;
            o.voicedGain = voicedCons ? 0.4f : 0.0f;
            o.locusMix = 1.0f;
        }
        else if (t < c)                  // aspiration / frication
        {
            const float k = (float) (t - b) / (float) juce::jmax (1, aspir + fric);
            if (cons == S) o.burst = burstFilter.process (whiteNoise, dsp::SVF::BPNorm) * (0.9f - 0.4f * k);
            else           o.noise = whiteNoise * 0.9f * (1.0f - k * 0.5f);
            o.voicedGain = cons == S ? 0.0f : k * 0.3f;
            o.locusMix = 1.0f;
        }
        else if (t < d)                  // formant transition into the vowel
        {
            const float k = (float) (t - c) / (float) juce::jmax (1, transition);
            o.locusMix = 1.0f - k * k * (3.0f - 2.0f * k);
            o.voicedGain = 0.4f + 0.6f * k;
        }
        else
        {
            cons = None;
        }
        // scale everything by the consonant intensity
        o.voicedGain = 1.0f + (o.voicedGain - 1.0f) * amount;
        o.noise *= amount; o.burst *= amount; o.locusMix *= amount; o.nasalLP *= amount;
        ++t;
        return o;
    }

private:
    double sr = 44100.0;
    Consonant cons = None;
    float amount = 1.0f;
    int t = 0, closure = 0, transition = 0, burstLen = 0, aspir = 0, fric = 0;
    dsp::SVF burstFilter;
};
}
