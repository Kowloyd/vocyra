#pragma once

#include "../Core/Common.h"

namespace vocyra::dsp
{
// 12-bit pitch-class masks, bit 0 = root
inline uint16_t scaleMask (int scaleType, int customMask) noexcept
{
    static const uint16_t masks[] = {
        0b101010110101, // Major          (C D E F G A B)
        0b010110101101, // Natural minor  (C D Eb F G Ab Bb)
        0b111111111111, // Chromatic
        0b100110101101, // Harmonic minor
        0b101010101101, // Melodic minor (asc)
        0b011010101101, // Dorian
        0b010110101011, // Phrygian
        0b101011010101, // Lydian
        0b011010110101, // Mixolydian
        0b010101101011, // Locrian
        0b001010010101, // Major pentatonic
        0b010010101001, // Minor pentatonic
        0b010011101001, // Blues
    };
    if (scaleType >= 0 && scaleType < (int) (sizeof (masks) / sizeof (masks[0])))
        return masks[scaleType];
    return (uint16_t) (customMask & 0xFFF ? customMask & 0xFFF : 0xFFF);
}

inline bool inScale (int midiNote, int key, uint16_t mask) noexcept
{
    const int pc = ((midiNote - key) % 12 + 12) % 12;
    return (mask >> pc) & 1;
}

// Nearest allowed note (float MIDI in, integer MIDI out)
inline int quantizeToScale (float midi, int key, uint16_t mask) noexcept
{
    const int base = (int) std::lround (midi);
    int best = base; float bestDist = 1.0e9f;
    for (int d = -6; d <= 6; ++d)
    {
        const int n = base + d;
        if (! inScale (n, key, mask)) continue;
        const float dist = std::abs ((float) n - midi);
        if (dist < bestDist) { bestDist = dist; best = n; }
    }
    return best;
}

// Move `steps` scale degrees from an in-scale (or nearest) note
inline int scaleStep (int midiNote, int steps, int key, uint16_t mask) noexcept
{
    int n = quantizeToScale ((float) midiNote, key, mask);
    const int dir = steps >= 0 ? 1 : -1;
    for (int s = 0; s != steps; s += dir)
    {
        int guard = 0;
        do { n += dir; } while (! inScale (n, key, mask) && ++guard < 12);
    }
    return n;
}

// Chord intervals (semitones above root)
inline const std::vector<int>& chordIntervals (int chord)
{
    static const std::vector<int> c[] = {
        { 0, 4, 7 }, { 0, 3, 7 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 },
        { 0, 2, 7 }, { 0, 5, 7 }, { 0, 3, 6 }, { 0, 4, 8 }, { 0, 4, 7, 14 }
    };
    return c[juce::jlimit (0, 9, chord)];
}
}
