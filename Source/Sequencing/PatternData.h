#pragma once

#include "../Core/Common.h"

namespace vocyra::seq
{
// Per-step data of the arpeggiator (all optional per-step controls)
struct ArpStep
{
    bool  on = true;
    bool  accent = false;
    int   pitch = 0;          // semitone offset
    float gate = 1.0f;        // multiplier of the global gate
    float velocity = 1.0f;    // multiplier
    float formant = 0.0f;     // semitones
    int   vowel = -1;         // -1 = no change
    float pan = 0.0f;
    float breath = 0.0f;
    float vibrato = 0.0f;
    float send = 0.0f;
    float probability = 1.0f;
};

enum class StepType { Note = 0, Rest, Tie };

struct PhraseStep
{
    StepType type = StepType::Note;
    int   note = 0;           // semitones relative to the trigger / root
    bool  slide = false, accent = false, skip = false;
    float probability = 1.0f;
    int   ratchet = 1;        // 1..4
    float gate = 0.8f;
    float velocity = 0.8f;
    float pitch = 0.0f;       // fine pitch in semitones (applied via note extras formant/pitch)
    float formant = 0.0f;
    float pan = 0.0f;
    int   vowel = 0;          // 0..4 A E I O U
    int   syllable = 0;       // 0 = vowel only, 1..14 = BA..HO
    float length = 1.0f;      // variable step length (multiplier, 0.25..4)
};

struct ArpPattern    { std::array<ArpStep, kMaxSteps> steps {}; };
struct PhrasePattern { std::array<PhraseStep, kMaxSteps> steps {}; };

/**
    Message thread edits a copy, publishes it; the audio thread picks it up with
    a try-lock at block start (never blocks, never allocates).
*/
template <typename T>
class PatternStore
{
public:
    void publish (const T& p)                 // message thread
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        shared = p;
        version.fetch_add (1, std::memory_order_release);
    }
    T get() const                             // message thread
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return shared;
    }
    bool fetch (T& dst, uint32_t& seen) noexcept   // audio thread
    {
        const auto v = version.load (std::memory_order_acquire);
        if (v == seen) return false;
        const juce::SpinLock::ScopedTryLockType tl (lock);
        if (! tl.isLocked()) return false;
        dst = shared;
        seen = v;
        return true;
    }

private:
    T shared;
    mutable juce::SpinLock lock;
    std::atomic<uint32_t> version { 1 };
};

// Musical time for one block, derived from the host play-head (or free running)
struct BlockTime
{
    bool   playing = false;
    bool   hostSync = false;
    double ppqStart = 0.0;       // beats at sample 0
    double ppqPerSample = 0.0;
    double bpm = 120.0;
};

/** Finds step boundaries in a block for a given step length (in beats), with swing. */
struct StepClock
{
    double freeBeats = 0.0;

    template <typename Fn>
    void forEachStep (const BlockTime& t, double stepBeats, float swing, int numSamples, bool sync, double freeBpm, Fn&& fn)
    {
        const bool useHost = sync && t.hostSync && t.playing;
        // host stopped (or no sync): run free, at host tempo if known, otherwise at the free tempo
        const double bpm = (sync && t.hostSync && t.bpm > 0.0) ? t.bpm : freeBpm;
        const double ppqPerSample = useHost ? t.ppqPerSample : bpm / 60.0 / sampleRate;
        const double start = useHost ? t.ppqStart : freeBeats;
        const double end = start + ppqPerSample * numSamples;

        const auto firstK = (int64_t) std::ceil (start / stepBeats - 1.0e-9);
        for (int64_t k = juce::jmax<int64_t> (firstK - 1, 0); ; ++k)
        {
            double beat = (double) k * stepBeats;
            if (k & 1) beat += (double) swing * stepBeats * 0.5;
            if (beat >= end) break;
            if (beat < start) continue;
            const int offset = juce::jlimit (0, numSamples - 1, (int) ((beat - start) / ppqPerSample));
            fn (offset, k);
        }
        if (! useHost) freeBeats = end;
    }
    void resetFree() noexcept { freeBeats = 0.0; }
    double sampleRate = 44100.0;
};
}
