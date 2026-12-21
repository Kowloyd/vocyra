#pragma once

#include "../Core/Common.h"

namespace vocyra::editor
{
constexpr int kHop = 256;   // analysis hop (samples)

struct PitchFrame
{
    float midi = 0.0f;       // 0 when unvoiced
    float rms = 0.0f;
    float confidence = 0.0f;
};

struct Note
{
    int    id = 0;
    double srcStart = 0.0, srcEnd = 0.0;   // seconds in the captured (original) audio
    double start = 0.0, end = 0.0;         // seconds after time edits
    float  origPitch = 60.0f;              // detected (median) pitch, MIDI
    float  pitchOffset = 0.0f;             // semitone edit
    float  drift = 0.0f;                   // 0..1 pitch-drift correction
    float  modulation = 1.0f;              // 0 = flat, 1 = original, 2 = exaggerated (vibrato/modulation)
    float  formant = 0.0f;                 // semitones
    float  transitionMs = 40.0f;           // glide into this note
    float  gainDb = 0.0f;
    bool   muted = false;
    // analysis results
    float  vibratoCents = 0.0f, vibratoHz = 0.0f, driftCentsPerSec = 0.0f, formantHz = 0.0f;

    float targetPitch() const noexcept { return origPitch + pitchOffset; }
};

struct Analysis
{
    double sampleRate = 44100.0;
    std::vector<PitchFrame> frames;          // one per kHop samples
    std::vector<std::pair<float, float>> overview;   // waveform min/max per kHop
    std::vector<Note> notes;
    bool valid = false;
};

// Immutable rendered result shared with the audio thread
struct RenderedAudio
{
    juce::AudioBuffer<float> edited;         // mono, after edits
    juce::AudioBuffer<float> original;       // mono, untouched (A/B)
    double sampleRate = 44100.0;
    double hostStartSeconds = 0.0;           // timeline position of the capture start
};

/** Lock-free publish of immutable objects to the audio thread with deferred deletion. */
template <typename T>
class PublishedSlot
{
public:
    ~PublishedSlot() { delete current.load(); }
    void publish (std::unique_ptr<T> obj)
    {
        auto* old = current.exchange (obj.release(), std::memory_order_acq_rel);
        if (old != nullptr) retired.push_back ({ std::unique_ptr<T> (old), juce::Time::getMillisecondCounter() });
        collect();
    }
    void collect()
    {
        const auto now = juce::Time::getMillisecondCounter();
        retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const auto& r) { return now - r.second > 3000; }), retired.end());
    }
    const T* get() const noexcept { return current.load (std::memory_order_acquire); }
private:
    std::atomic<T*> current { nullptr };
    std::vector<std::pair<std::unique_ptr<T>, juce::uint32>> retired;
};
}
