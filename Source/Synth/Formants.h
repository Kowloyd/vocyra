#pragma once

#include "../DSP/DspUtils.h"

namespace vocyra::synth
{
struct Vowel
{
    std::array<float, 5> freq {}, bw {}, gainDb {};
};

enum class VoiceType { Male = 0, Female, Child, Synthetic };

// Measured formant data (Csound/IRCAM tenor + soprano tables), vowels A E I O U
inline const std::array<Vowel, 5>& vowelTable (VoiceType t)
{
    static const std::array<Vowel, 5> male {{
        { { 650, 1080, 2650, 2900, 3250 }, { 80, 90, 120, 130, 140 }, { 0, -6, -7, -8, -22 } },
        { { 400, 1700, 2600, 3200, 3580 }, { 70, 80, 100, 120, 120 }, { 0, -14, -12, -14, -20 } },
        { { 290, 1870, 2800, 3250, 3540 }, { 40, 90, 100, 120, 120 }, { 0, -15, -18, -20, -30 } },
        { { 400,  800, 2600, 2800, 3000 }, { 40, 80, 100, 120, 120 }, { 0, -10, -12, -12, -26 } },
        { { 350,  600, 2700, 2900, 3300 }, { 40, 60, 100, 120, 120 }, { 0, -20, -17, -14, -26 } } }};
    static const std::array<Vowel, 5> female {{
        { { 800, 1150, 2900, 3900, 4950 }, { 80, 90, 120, 130, 140 }, { 0, -6, -32, -20, -50 } },
        { { 350, 2000, 2800, 3600, 4950 }, { 60, 100, 120, 150, 200 }, { 0, -20, -15, -40, -56 } },
        { { 270, 2140, 2950, 3900, 4950 }, { 60, 90, 100, 120, 120 }, { 0, -12, -26, -26, -44 } },
        { { 450,  800, 2830, 3800, 4950 }, { 70, 80, 100, 130, 135 }, { 0, -11, -22, -22, -50 } },
        { { 325,  700, 2700, 3800, 4950 }, { 50, 60, 170, 180, 200 }, { 0, -16, -35, -40, -60 } } }};
    static const std::array<Vowel, 5> child = [] {
        auto c = female;
        for (auto& v : c) for (auto& f : v.freq) f *= 1.16f;
        return c;
    }();
    static const std::array<Vowel, 5> synthetic = [] {
        auto s = male;
        for (auto& v : s) { for (auto& b : v.bw) b *= 0.45f; v.gainDb[1] *= 0.5f; v.gainDb[2] *= 0.5f; }
        return s;
    }();
    switch (t)
    {
        case VoiceType::Male:      return male;
        case VoiceType::Female:    return female;
        case VoiceType::Child:     return child;
        case VoiceType::Synthetic: return synthetic;
    }
    return male;
}

inline Vowel lerp (const Vowel& a, const Vowel& b, float t) noexcept
{
    Vowel v;
    for (size_t i = 0; i < 5; ++i)
    {
        v.freq[i]   = a.freq[i] * std::pow (b.freq[i] / a.freq[i], t);   // log-frequency interpolation
        v.bw[i]     = a.bw[i] + (b.bw[i] - a.bw[i]) * t;
        v.gainDb[i] = a.gainDb[i] + (b.gainDb[i] - a.gainDb[i]) * t;
    }
    return v;
}

// Continuous vowel position 0..4 across A-E-I-O-U
inline Vowel vowelAt (const std::array<Vowel, 5>& table, float pos) noexcept
{
    pos = juce::jlimit (0.0f, 4.0f, pos);
    const int i = juce::jmin (3, (int) pos);
    return lerp (table[(size_t) i], table[(size_t) i + 1], pos - (float) i);
}

// Global vowel set: maps 0..1 along a vowel path, returns a continuous index pair
struct VowelPath
{
    static Vowel at (int set, float pos, const std::array<Vowel, 5>& table, const std::array<Vowel, 5>* custom) noexcept
    {
        static const std::vector<int> paths[] = { { 0, 1, 2, 3, 4 }, { 0, 3, 4 }, { 1, 2, 0 }, { 4, 3, 0, 1, 2 }, { 0, 1, 2, 3, 4 } };
        const auto& p = paths[juce::jlimit (0, 4, set)];
        const auto& tab = (set == 4 && custom != nullptr) ? *custom : table;
        const float x = juce::jlimit (0.0f, 1.0f, pos) * (float) (p.size() - 1);
        const int i = juce::jmin ((int) p.size() - 2, (int) x);
        return lerp (tab[(size_t) p[(size_t) i]], tab[(size_t) p[(size_t) i + 1]], x - (float) i);
    }
};

/** Five parallel resonators (cascade-free, Klatt-style parallel branch). */
struct FormantBank
{
    std::array<dsp::SVF, 5> f;
    std::array<float, 5> g {};

    void set (const Vowel& v, float scale, float bwScale, float resonance, double sr) noexcept
    {
        for (size_t i = 0; i < 5; ++i)
        {
            const float fr = juce::jlimit (60.0f, (float) sr * 0.45f, v.freq[i] * scale);
            const float bw = juce::jmax (20.0f, v.bw[i] * bwScale * (1.5f - resonance));
            f[i].set (fr, fr / bw, sr);
            g[i] = dbToGain (v.gainDb[i]);
        }
    }
    inline float process (float x) noexcept
    {
        float y = 0.0f;
        for (size_t i = 0; i < 5; ++i) y += g[i] * f[i].process (x, dsp::SVF::BPNorm);
        return y;
    }
    void reset() noexcept { for (auto& s : f) s.reset(); }
};
}
