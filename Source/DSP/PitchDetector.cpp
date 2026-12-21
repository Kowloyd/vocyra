#include "PitchDetector.h"

namespace vocyra::dsp
{
void PitchDetector::prepare (double sampleRate, int windowSize, int hopSize)
{
    sr = sampleRate;
    window = windowSize;
    hop = hopSize;
    ring.assign ((size_t) window, 0.0f);
    frame.assign ((size_t) window, 0.0f);
    diff.assign ((size_t) window / 2 + 2, 0.0f);
    writePos = sinceHop = 0;
    last = {};
    prevHz = 0.0f;
}

bool PitchDetector::push (float x) noexcept
{
    ring[(size_t) writePos] = x;
    writePos = (writePos + 1) % window;
    if (++sinceHop < hop) return false;
    sinceHop = 0;

    for (int i = 0; i < window; ++i)
        frame[(size_t) i] = ring[(size_t) ((writePos + i) % window)];

    last = analyse (frame.data(), window);
    return true;
}

PitchDetector::Result PitchDetector::analyse (const float* x, int n) noexcept
{
    Result r;
    const int W = juce::jmin (n, window) / 2;
    const int tauMin = juce::jmax (2, (int) (sr / maxF));
    const int tauMax = juce::jmin (W - 1, (int) (sr / minF));

    double energy = 0.0;
    for (int i = 0; i < 2 * W; ++i) energy += (double) x[i] * x[i];
    r.rms = (float) std::sqrt (energy / (2.0 * W));
    if (r.rms < 1.0e-4f || tauMax <= tauMin) { prevHz = 0.0f; return r; }

    // Difference function d(tau)
    diff[0] = 0.0f;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        float s = 0.0f;
        const float* a = x;
        const float* b = x + tau;
        for (int i = 0; i < W; ++i) { const float d = a[i] - b[i]; s += d * d; }
        diff[(size_t) tau] = s;
    }
    // Cumulative mean normalised difference
    float running = 0.0f;
    diff[0] = 1.0f;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        running += diff[(size_t) tau];
        diff[(size_t) tau] = running > 0.0f ? diff[(size_t) tau] * (float) tau / running : 1.0f;
    }
    // Absolute threshold
    int best = -1;
    for (int tau = tauMin; tau <= tauMax; ++tau)
    {
        if (diff[(size_t) tau] < threshold)
        {
            while (tau + 1 <= tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        // no dip under threshold: take the global minimum but mark low confidence
        float m = 1.0e9f;
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (diff[(size_t) tau] < m) { m = diff[(size_t) tau]; best = tau; }
    }
    // Parabolic interpolation
    float betterTau = (float) best;
    if (best > tauMin && best < tauMax)
    {
        const float s0 = diff[(size_t) best - 1], s1 = diff[(size_t) best], s2 = diff[(size_t) best + 1];
        const float den = 2.0f * (2.0f * s1 - s2 - s0);
        if (std::abs (den) > 1.0e-9f) betterTau += (s2 - s0) / den;
    }
    r.confidence = juce::jlimit (0.0f, 1.0f, 1.0f - diff[(size_t) best]);
    r.hz = (float) sr / betterTau;
    r.voiced = r.confidence > (1.0f - threshold * 2.0f) && r.hz >= minF && r.hz <= maxF;

    // Octave-jump guard: prefer continuity with previous estimate
    if (r.voiced && prevHz > 0.0f)
    {
        const float ratio = r.hz / prevHz;
        if (ratio > 1.9f && ratio < 2.1f && diff[(size_t) juce::jmin (tauMax, best * 2)] < threshold * 2.0f)
            r.hz *= 0.5f;
    }
    prevHz = r.voiced ? r.hz : 0.0f;
    return r;
}
}
