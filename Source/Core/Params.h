#pragma once

#include "Common.h"
#include <unordered_map>

namespace vocyra
{
namespace choices
{
    inline juce::StringArray modes()          { return { "Process", "Synth", "Hybrid" }; }
    inline juce::StringArray polyphony()      { return { "1", "2", "4", "8", "12", "16", "24", "32" }; }
    inline int polyFromIndex (int i)          { static const int v[] { 1, 2, 4, 8, 12, 16, 24, 32 }; return v[juce::jlimit (0, 7, i)]; }
    inline juce::StringArray voiceModes()     { return { "Poly", "Mono", "Unison" }; }
    inline juce::StringArray keys()           { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }
    inline juce::StringArray scaleTypes()     { return { "Major", "Minor", "Chromatic", "Harmonic Minor", "Melodic Minor", "Dorian",
                                                         "Phrygian", "Lydian", "Mixolydian", "Locrian", "Major Pentatonic",
                                                         "Minor Pentatonic", "Blues", "Custom" }; }
    inline juce::StringArray correction()     { return { "Natural", "Soft", "Hard", "Robotic", "Manual" }; }
    inline juce::StringArray vowelSets()      { return { "A-E-I-O-U", "A-O-U", "E-I-A", "U-O-A-E-I", "Custom" }; }
    inline juce::StringArray voiceTypes()     { return { "Male", "Female", "Child", "Synthetic" }; }
    inline juce::StringArray vocoderModes()   { return { "Classic", "Spectral", "Formant" }; }
    inline juce::StringArray bandCounts()     { return { "16", "24", "32", "48", "64" }; }
    inline int bandsFromIndex (int i)         { static const int v[] { 16, 24, 32, 48, 64 }; return v[juce::jlimit (0, 4, i)]; }
    inline juce::StringArray carriers()       { return { "Analog", "Wavetable", "Supersaw", "Pulse", "Noise", "External", "Internal Synth", "Vocal Synth" }; }
    inline juce::StringArray grainSources()   { return { "Sample", "Live Capture" }; }
    inline juce::StringArray spectralSources(){ return { "Live Freeze", "Sample", "Formant Engine" }; }
    inline juce::StringArray harmonyModes()   { return { "Fixed", "Scale", "Chord", "MIDI" }; }
    inline juce::StringArray chords()         { return { "Major", "Minor", "7", "Maj7", "m7", "Sus2", "Sus4", "Dim", "Aug", "Add9" }; }
    inline juce::StringArray arpModes()       { return { "Up", "Down", "Up/Down", "Random", "As Played", "Chord", "Octave", "Converge", "Diverge", "Custom" }; }
    inline juce::StringArray rates()          { return { "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64" }; }
    inline double rateToBeats (int i)         { static const double v[] { 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 0.0625 }; return v[juce::jlimit (0, 9, i)]; }
    inline juce::StringArray fxTypes()        { return { "Empty", "Compressor", "Multiband Comp", "Limiter", "Gate", "De-esser",
                                                         "Parametric EQ", "Resonant Filter", "Formant EQ",
                                                         "Chorus", "Flanger", "Phaser", "Ensemble", "Tremolo", "Auto-Pan",
                                                         "Room Reverb", "Hall Reverb", "Plate Reverb", "Shimmer Reverb", "Convolution",
                                                         "Stereo Delay", "Ping-Pong Delay", "Tape Delay", "Multi-Tap Delay",
                                                         "Saturation", "Distortion", "Bit Crusher", "Ring Mod", "Freq Shifter",
                                                         "Glitch", "Reverse", "Granular FX", "Spectral Freeze",
                                                         "Pitch Shifter", "Spectral Delay", "Texture Generator" }; }   // new types are appended: indices of saved presets stay valid
    inline juce::StringArray fxRouting()      { return { "Serial", "Parallel", "Hybrid" }; }
    inline juce::StringArray lfoShapes()      { return { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Smooth Random" }; }
    inline juce::StringArray polarity()       { return { "Unipolar", "Bipolar", "Inverted" }; }
    inline juce::StringArray curves()         { return { "Linear", "Exponential", "Logarithmic", "S-Curve", "Stepped" }; }
    inline juce::StringArray mixRouting()     { return { "Parallel", "Serial", "Hybrid" }; }
    inline juce::StringArray outputs()        { return { "Main", "Aux 1", "Aux 2" }; }
    inline juce::StringArray cpuBudget()      { return { "Eco", "Normal", "High" }; }
    inline juce::StringArray editorPlayback() { return { "Live Input", "Edited (B)", "Original (A)" }; }
    inline juce::StringArray mixChannelNames(){ return { "Voice", "Harmony", "Vocoder", "Formant", "Choir", "Granular", "Spectral", "Dry" }; }
    inline juce::StringArray mixChannelIds()  { return { "vp", "hm", "vc", "e1", "e2", "e3", "e4", "dry" }; }

    juce::StringArray modSources();
}

// Index of every modulation source (keep in sync with choices::modSources()).
enum class ModSource : int
{
    None = 0, Lfo1, Lfo2, Lfo3, Lfo4, Env1, Env2, Velocity, ModWheel, Aftertouch, PolyAftertouch,
    MpePressure, MpeSlide, MpePitch, Random, StepSeq, Arp, Phrase, EnvFollower, PitchFollower,
    FormantFollower, Motion1, Motion2, Motion3, Motion4, XyX, XyY, Count
};

class Params
{
public:
    struct Handle
    {
        std::atomic<float>*         raw   = nullptr;
        juce::RangedAudioParameter* param = nullptr;
        int                         modIndex = -1;    // index into the destination table, -1 = not modulatable
        inline float base() const noexcept { return raw->load (std::memory_order_relaxed); }
    };

    Params() = default;
    explicit Params (juce::AudioProcessorValueTreeState& state) { bind (state); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Modulation destinations are real parameters; the matrix adds normalised offsets.
    static const juce::StringArray& modDestinationIds();
    static juce::StringArray        modDestinationNames();

    void bind (juce::AudioProcessorValueTreeState& state);

    const Handle& h (const juce::String& id) const;

    // Value with modulation applied (audio thread safe, no allocation)
    inline float get (const Handle& hd) const noexcept
    {
        const float v = hd.base();
        if (hd.modIndex < 0) return v;
        const float off = modOffsets[(size_t) hd.modIndex];
        if (off == 0.0f) return v;
        const float n = juce::jlimit (0.0f, 1.0f, hd.param->convertTo0to1 (v) + off);
        return hd.param->convertFrom0to1 (n);
    }
    inline bool on  (const Handle& hd) const noexcept { return hd.base() > 0.5f; }
    inline int  idx (const Handle& hd) const noexcept { return (int) std::lround (hd.base()); }

    std::vector<float> modOffsets;     // written by ModMatrix on the audio thread only

private:
    std::unordered_map<juce::String, Handle> handles;
    Handle dummy;
    std::atomic<float> dummyValue { 0.0f };
};
}
