#pragma once

#include "../Core/Common.h"

namespace vocyra::dsp
{
// ---------------------------------------------------------------------------
// One-pole smoother (time constant in ms)
struct Smoother
{
    float y = 0.0f, coeff = 0.0f;
    void setTime (float ms, double sr) noexcept
    {
        coeff = ms <= 0.0f ? 0.0f : std::exp (-1.0f / (0.001f * ms * (float) sr));
    }
    inline float process (float x) noexcept { y = x + coeff * (y - x); return y; }
    void reset (float v = 0.0f) noexcept { y = v; }
};

// ---------------------------------------------------------------------------
// Topology-preserving-transform state variable filter (Zavalishin)
struct SVF
{
    enum Type { LP, BP, HP, Notch, Peak, BPNorm };
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;

    void set (float freq, float q, double sr) noexcept
    {
        freq = juce::jlimit (10.0f, (float) sr * 0.48f, freq);
        g  = std::tan (kPi * freq / (float) sr);
        k  = 1.0f / juce::jmax (0.05f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    inline float process (float x, Type t) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        switch (t)
        {
            case LP:     return v2;
            case BP:     return v1;
            case BPNorm: return v1 * k;
            case HP:     return x - k * v1 - v2;
            case Notch:  return x - k * v1;
            case Peak:   return x - k * v1 - 2.0f * v2;
        }
        return v2;
    }
    void reset() noexcept { ic1 = ic2 = 0.0f; }
};

// ---------------------------------------------------------------------------
// RBJ biquad, used for shelves / peaking EQ
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void setPeak (float f, float q, float gainDb, double sr) noexcept
    {
        const float A = std::pow (10.0f, gainDb / 40.0f), w = kTwoPi * f / (float) sr;
        const float al = std::sin (w) / (2.0f * q), c = std::cos (w);
        norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void setHighShelf (float f, float gainDb, double sr) noexcept
    {
        const float A = std::pow (10.0f, gainDb / 40.0f), w = kTwoPi * f / (float) sr;
        const float c = std::cos (w), al = std::sin (w) * 0.5f * std::sqrt (2.0f), sA = 2 * std::sqrt (A) * al;
        norm (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
              (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
    }
    void setLowShelf (float f, float gainDb, double sr) noexcept
    {
        const float A = std::pow (10.0f, gainDb / 40.0f), w = kTwoPi * f / (float) sr;
        const float c = std::cos (w), al = std::sin (w) * 0.5f * std::sqrt (2.0f), sA = 2 * std::sqrt (A) * al;
        norm (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA),
              (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA);
    }
    void setHighPass (float f, float q, double sr) noexcept
    {
        const float w = kTwoPi * f / (float) sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        norm ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
    }
    void setLowPass (float f, float q, double sr) noexcept
    {
        const float w = kTwoPi * f / (float) sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        norm ((1 - c) * 0.5f, 1 - c, (1 - c) * 0.5f, 1 + al, -2 * c, 1 - al);
    }
    void setAllPass (float f, float q, double sr) noexcept
    {
        const float w = kTwoPi * f / (float) sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        norm (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al);
    }
    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() noexcept { z1 = z2 = 0; }

private:
    void norm (float nb0, float nb1, float nb2, float na0, float na1, float na2) noexcept
    {
        const float inv = 1.0f / na0;
        b0 = nb0 * inv; b1 = nb1 * inv; b2 = nb2 * inv; a1 = na1 * inv; a2 = na2 * inv;
    }
};

// ---------------------------------------------------------------------------
// Envelope follower with separate attack / release
struct EnvFollower
{
    float env = 0.0f, att = 0.0f, rel = 0.0f;
    void set (float attackMs, float releaseMs, double sr) noexcept
    {
        att = std::exp (-1.0f / (0.001f * juce::jmax (0.01f, attackMs)  * (float) sr));
        rel = std::exp (-1.0f / (0.001f * juce::jmax (0.01f, releaseMs) * (float) sr));
    }
    inline float process (float x) noexcept
    {
        const float a = std::abs (x);
        env = a + (a > env ? att : rel) * (env - a);
        return env;
    }
    void reset() noexcept { env = 0.0f; }
};

// ---------------------------------------------------------------------------
// PolyBLEP band-limited oscillator
struct BlepOsc
{
    enum Shape { Saw, Pulse, Triangle, Sine };
    double phase = 0.0, inc = 0.0;
    float  width = 0.5f, triState = 0.0f;

    void setFrequency (float hz, double sr) noexcept { inc = juce::jlimit (0.0, 0.49, (double) hz / sr); }

    static inline float blep (double t, double dt) noexcept
    {
        if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
    inline float process (Shape s) noexcept
    {
        float y = 0.0f;
        switch (s)
        {
            case Saw:   y = (float) (2.0 * phase - 1.0) - blep (phase, inc); break;
            case Pulse:
            {
                y = phase < width ? 1.0f : -1.0f;
                y += blep (phase, inc);
                double t2 = phase - width; if (t2 < 0.0) t2 += 1.0;
                y -= blep (t2, inc);
                break;
            }
            case Triangle:
            {
                float sq = phase < 0.5 ? 1.0f : -1.0f;
                sq += blep (phase, inc);
                double t2 = phase + 0.5; if (t2 >= 1.0) t2 -= 1.0;
                sq -= blep (t2, inc);
                triState = (float) (inc * 4.0) * sq + (1.0f - (float) inc * 0.5f) * triState;
                y = triState;
                break;
            }
            case Sine:  y = std::sin ((float) phase * kTwoPi); break;
        }
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;
        return y;
    }
};

// ---------------------------------------------------------------------------
// Fractional delay line with cubic interpolation, power-of-two ring buffer
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void prepare (int maxSamples)
    {
        int n = 1; while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1; w = 0;
    }
    inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float read (float delay) const noexcept
    {
        const float rp = (float) w - 1.0f - juce::jmax (0.0f, delay);
        const int   i  = (int) std::floor (rp);
        const float f  = rp - (float) i;
        const float y0 = buf[(size_t) ((i - 1) & mask)], y1 = buf[(size_t) (i & mask)];
        const float y2 = buf[(size_t) ((i + 1) & mask)], y3 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); }
};

// Cubic (Hermite) read from a linear buffer
inline float readHermite (const float* d, int len, double pos) noexcept
{
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - i);
    auto at = [d, len] (int k) { return (k >= 0 && k < len) ? d[k] : 0.0f; };
    const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

inline float softClip (float x) noexcept { return std::tanh (x); }
}
