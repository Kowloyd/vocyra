#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

// Explicit standard headers (Apple libc++ has fewer transitive includes than libstdc++)
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <numeric>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vocyra
{
    constexpr int kMaxVoices         = 32;   // hard ceiling, actual polyphony is a parameter
    constexpr int kNumEngines        = 4;
    constexpr int kNumHarmonyVoices  = 8;
    constexpr int kNumFxSlots        = 8;
    constexpr int kNumModSlots       = 32;
    constexpr int kNumLfos           = 4;
    constexpr int kNumModEnvs        = 2;
    constexpr int kNumMotionCurves   = 4;
    constexpr int kMaxSteps          = 32;
    constexpr int kNumMixChannels    = 8;    // VoiceProc, Harmony, Vocoder, E1..E4, Dry
    constexpr int kStateVersion      = 1;    // bump when the preset/state schema changes

    constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
    constexpr float kPi    = juce::MathConstants<float>::pi;

    inline float midiToHz (float note) noexcept       { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
    inline float hzToMidi (float hz) noexcept         { return 69.0f + 12.0f * std::log2 (juce::jmax (1.0e-3f, hz) / 440.0f); }
    inline float semisToRatio (float s) noexcept      { return std::exp2 (s / 12.0f); }
    inline float dbToGain (float db) noexcept         { return db <= -100.0f ? 0.0f : std::pow (10.0f, db * 0.05f); }

    // Equal-power pan, p in [-1, 1]
    inline void panGains (float p, float& l, float& r) noexcept
    {
        const float a = (juce::jlimit (-1.0f, 1.0f, p) + 1.0f) * 0.25f * kPi;
        l = std::cos (a);
        r = std::sin (a);
    }

    // Small, fast, allocation-free RNG for the audio thread
    struct FastRandom
    {
        uint32_t state = 0x12345678u;
        explicit FastRandom (uint32_t seed = 0x12345678u) : state (seed ? seed : 1u) {}
        inline uint32_t next() noexcept { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
        inline float uni() noexcept     { return (float) (next() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
        inline float bi() noexcept      { return uni() * 2.0f - 1.0f; }                            // [-1,1)
    };

    namespace ids
    {
        // ValueTree identifiers for non-parameter state (patterns, notes, curves, mappings)
        static const juce::Identifier root        { "VOCYRA" };
        static const juce::Identifier version     { "version" };
        static const juce::Identifier extra       { "EXTRA" };
        static const juce::Identifier arpSteps    { "ARP_STEPS" };
        static const juce::Identifier phraseSteps { "PHRASE_STEPS" };
        static const juce::Identifier modSteps    { "MOD_STEPS" };
        static const juce::Identifier motion      { "MOTION" };
        static const juce::Identifier customVowel { "CUSTOM_VOWELS" };
        static const juce::Identifier midiMap     { "MIDI_MAP" };
        static const juce::Identifier editor      { "NOTE_EDITOR" };
        static const juce::Identifier samples     { "SAMPLES" };
        static const juce::Identifier presetInfo  { "PRESET" };
        static const juce::Identifier ui          { "UI" };
    }
}
