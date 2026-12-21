#pragma once

#include "../Core/Common.h"

namespace vocyra::dsp
{
/**
    YIN monophonic pitch detector (de Cheveigné & Kawahara 2002) with
    parabolic interpolation. Used both in real time (streaming, hop based)
    and offline by the note editor analysis.
*/
class PitchDetector
{
public:
    struct Result { float hz = 0.0f; float confidence = 0.0f; float rms = 0.0f; bool voiced = false; };

    void prepare (double sampleRate, int windowSize = 2048, int hopSize = 256);
    void setRange (float minHz, float maxHz) noexcept { minF = minHz; maxF = maxHz; }
    void setThreshold (float t) noexcept { threshold = t; }

    // Streaming: push samples, returns true when a new estimate is available
    bool push (float x) noexcept;
    const Result& latest() const noexcept { return last; }

    // One-shot analysis of a contiguous frame (size >= window)
    Result analyse (const float* frame, int n) noexcept;

    int getWindowSize() const noexcept { return window; }
    int getHopSize() const noexcept    { return hop; }

private:
    double sr = 44100.0;
    int window = 2048, hop = 256, writePos = 0, sinceHop = 0;
    float minF = 70.0f, maxF = 1100.0f, threshold = 0.15f;
    std::vector<float> ring, frame, diff;
    Result last;
    float prevHz = 0.0f;
};
}
