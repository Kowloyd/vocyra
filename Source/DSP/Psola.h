#pragma once

#include "../Core/Common.h"

namespace vocyra::dsp
{
/**
    TD-PSOLA (time-domain pitch-synchronous overlap-add).

    The analyser is shared: it owns the input history and the pitch marks.
    Any number of PsolaShifter instances (pitch correction, 8 harmony voices,
    voice freeze capture...) read from the same analyser, so the expensive
    part (history + epoch marking) is never duplicated.

    PSOLA preserves formants by construction; formant shifting is done by
    resampling each grain (factor f), independently from the pitch ratio.
*/
class PsolaAnalyzer
{
public:
    struct Mark { int64_t pos = 0; float period = 256.0f; bool voiced = false; };

    void prepare (double sampleRate);
    void reset();

    // Pitch estimate for the samples that are about to be pushed
    void setPitch (float hz, bool voiced) noexcept;
    void push (const float* x, int n) noexcept;

    int64_t writePos() const noexcept   { return written; }
    int64_t markCount() const noexcept  { return marksWritten; }
    int64_t oldestMark() const noexcept { return juce::jmax<int64_t> (0, marksWritten - kMarkRing + 8); }
    const Mark& mark (int64_t m) const noexcept { return marks[(size_t) (m & (kMarkRing - 1))]; }

    inline float sample (int64_t p) const noexcept
    {
        if (p < 0 || p >= written || written - p >= (int64_t) kRing) return 0.0f;
        return ring[(size_t) (p & (kRing - 1))];
    }
    inline float readInterp (double p) const noexcept
    {
        const int64_t i = (int64_t) std::floor (p);
        const float f = (float) (p - (double) i);
        return sample (i) + f * (sample (i + 1) - sample (i));
    }

    int   latencySamples() const noexcept { return latency; }
    float maxPeriod() const noexcept      { return maxT; }
    int   lookahead() const noexcept      { return look; }

    static constexpr int kRing     = 1 << 16;
    static constexpr int kMarkRing = 4096;

private:
    double sr = 44100.0;
    std::vector<float> ring;
    std::array<Mark, kMarkRing> marks {};
    int64_t written = 0, marksWritten = 0;
    double  lastMark = 0.0;
    float   period = 256.0f, unvoicedHop = 176.0f, maxT = 588.0f;
    bool    isVoiced = false;
    int     latency = 2200, look = 1200;
};

class PsolaShifter
{
public:
    void prepare (double sampleRate, const PsolaAnalyzer& analyzer);
    void reset();

    // pitchRatio: 2 = octave up. formantFactor: 2 = formants one octave up (independent).
    void setRatio (float pitchRatio, float formantFactor) noexcept { ratio = pitchRatio; formant = formantFactor; }

    // Renders n samples. inputStart = absolute analyser position of the input sample that
    // corresponds to out[0] (output is delayed by analyzer.latencySamples()).
    void process (float* out, int n, int64_t inputStart) noexcept;

private:
    void insertGrain() noexcept;

    const PsolaAnalyzer* an = nullptr;
    static constexpr int kAcc = 1 << 15;
    std::vector<float> acc, wsum;
    double  nextSynth = 0.0;
    int64_t cursor = 0, outPos = 0;
    float   ratio = 1.0f, formant = 1.0f;
    bool    started = false;
};
}
