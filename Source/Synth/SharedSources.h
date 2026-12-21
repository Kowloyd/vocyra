#pragma once

#include "Formants.h"
#include "../DSP/PitchDetector.h"

namespace vocyra::synth
{
// ---------------------------------------------------------------------------
// User sample for the Granular / Spectral engines. Loaded on the message thread,
// published lock-free to the audio thread; old assets are retired, not deleted,
// until the audio thread can no longer see them.
struct SampleData
{
    juce::AudioBuffer<float> mono;
    double sampleRate = 44100.0;
    juce::String path;       // stored in presets as an asset reference
};

class SampleSlot
{
public:
    ~SampleSlot() { delete current.load(); }

    void publish (std::unique_ptr<SampleData> d)       // message thread
    {
        auto* old = current.exchange (d.release());
        if (old != nullptr) retired.push_back ({ std::unique_ptr<SampleData> (old), juce::Time::getMillisecondCounter() });
        collectGarbage();
    }
    void collectGarbage()                              // message thread (timer)
    {
        const auto now = juce::Time::getMillisecondCounter();
        retired.erase (std::remove_if (retired.begin(), retired.end(),
                                       [now] (const auto& r) { return now - r.second > 2000; }), retired.end());
    }
    const SampleData* get() const noexcept { return current.load (std::memory_order_acquire); }  // audio thread

private:
    std::atomic<SampleData*> current { nullptr };
    std::vector<std::pair<std::unique_ptr<SampleData>, juce::uint32>> retired;
};

// ---------------------------------------------------------------------------
// Rolling capture of the live input (granular "Live Capture" source). Audio thread only.
struct LiveCapture
{
    std::vector<float> ring;
    int64_t written = 0;
    bool frozen = false;

    void prepare (double sr) { ring.assign ((size_t) juce::nextPowerOfTwo ((int) (sr * 8.0)), 0.0f); written = 0; }
    void push (const float* x, int n) noexcept
    {
        if (frozen || ring.empty()) return;
        const int64_t mask = (int64_t) ring.size() - 1;
        for (int i = 0; i < n; ++i) ring[(size_t) ((written + i) & mask)] = x[i];
        written += n;
    }
    int length() const noexcept { return (int) juce::jmin<int64_t> (written, (int64_t) ring.size()); }
    // position 0 = oldest available, 1 = newest
    inline float read (double pos01Samples) const noexcept
    {
        const int len = length();
        if (len < 4) return 0.0f;
        const int64_t mask = (int64_t) ring.size() - 1;
        const double p = (double) (written - len) + juce::jlimit (0.0, (double) len - 2.0, pos01Samples);
        const int64_t i = (int64_t) std::floor (p);
        const float f = (float) (p - (double) i);
        const float a = ring[(size_t) (i & mask)], b = ring[(size_t) ((i + 1) & mask)];
        return a + f * (b - a);
    }
};

// ---------------------------------------------------------------------------
// Harmonic + envelope model of a frozen vocal spectrum (Voice Freeze / Spectral engine)
struct SpectralSnapshot
{
    static constexpr int kHarmonics = 64;
    static constexpr int kEnvBins   = 512;
    float f0 = 0.0f;
    float nyquist = 22050.0f;
    std::array<float, kHarmonics> amp {};     // linear amplitude of harmonic h+1
    std::array<float, kEnvBins>   env {};     // smoothed spectral envelope (linear), 0..nyquist
    bool valid = false;

    float envelopeAt (float hz) const noexcept
    {
        const float x = juce::jlimit (0.0f, (float) kEnvBins - 1.001f, hz / nyquist * (float) (kEnvBins - 1));
        const int i = (int) x;
        return env[(size_t) i] + (x - (float) i) * (env[(size_t) i + 1] - env[(size_t) i]);
    }
};

class SpectralAnalyzer
{
public:
    static constexpr int kOrder = 12, kSize = 1 << kOrder;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fft = std::make_unique<juce::dsp::FFT> (kOrder);
        data.assign ((size_t) kSize * 2, 0.0f);
        window.resize ((size_t) kSize);
        for (int i = 0; i < kSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) (kSize - 1));
        yin.prepare (sr, 2048, 256);
    }

    // Analyse kSize samples (most recent material). Audio-thread safe (no allocation).
    void analyse (const float* x, SpectralSnapshot& out) noexcept
    {
        auto pr = yin.analyse (x + kSize - 2048, 2048);
        std::fill (data.begin(), data.end(), 0.0f);
        for (int i = 0; i < kSize; ++i) data[(size_t) i] = x[i] * window[(size_t) i];
        fft->performFrequencyOnlyForwardTransform (data.data(), true);

        const float binHz = (float) sr / (float) kSize;
        const int nBins = kSize / 2;
        out.nyquist = (float) sr * 0.5f;
        out.f0 = pr.voiced ? pr.hz : 100.0f;    // unvoiced material is sampled on a 100 Hz grid

        // smoothed envelope: moving max over ~f0 width then moving average
        const int widthBins = juce::jmax (2, (int) (out.f0 / binHz));
        for (int e = 0; e < SpectralSnapshot::kEnvBins; ++e)
        {
            const int centre = (int) ((float) e / (float) (SpectralSnapshot::kEnvBins - 1) * (float) (nBins - 1));
            float m = 0.0f;
            for (int k = juce::jmax (0, centre - widthBins); k <= juce::jmin (nBins - 1, centre + widthBins); ++k)
                m = juce::jmax (m, data[(size_t) k]);
            out.env[(size_t) e] = m;
        }
        float peak = 1.0e-9f;
        for (int h = 0; h < SpectralSnapshot::kHarmonics; ++h)
        {
            const float hz = out.f0 * (float) (h + 1);
            float a = 0.0f;
            if (hz < out.nyquist * 0.95f)
            {
                const int k = (int) std::lround (hz / binHz);
                for (int j = juce::jmax (1, k - 2); j <= juce::jmin (nBins - 1, k + 2); ++j) a = juce::jmax (a, data[(size_t) j]);
            }
            out.amp[(size_t) h] = a;
            peak = juce::jmax (peak, a);
        }
        for (auto& a : out.amp) a /= peak;
        float envPeak = 1.0e-9f;
        for (auto v : out.env) envPeak = juce::jmax (envPeak, v);
        for (auto& v : out.env) v /= envPeak;
        out.valid = true;
    }

    // Synthetic spectrum from formant data (Spectral engine "Formant Engine" source)
    template <typename VowelT>
    static void fromVowel (const VowelT& v, float nyquist, SpectralSnapshot& out) noexcept
    {
        out.f0 = 110.0f; out.nyquist = nyquist;
        for (int e = 0; e < SpectralSnapshot::kEnvBins; ++e)
        {
            const float hz = (float) e / (float) (SpectralSnapshot::kEnvBins - 1) * nyquist;
            float s = 0.0f;
            for (size_t i = 0; i < 5; ++i)
            {
                const float d = (hz - v.freq[i]) / juce::jmax (30.0f, v.bw[i]);
                s += dbToGain (v.gainDb[i]) / (1.0f + d * d);
            }
            out.env[(size_t) e] = s / (1.0f + hz / 3000.0f);
        }
        for (int h = 0; h < SpectralSnapshot::kHarmonics; ++h) out.amp[(size_t) h] = 1.0f / std::sqrt ((float) (h + 1));
        out.valid = true;
    }

private:
    double sr = 44100.0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> data, window;
    dsp::PitchDetector yin;
};

// Everything the voices can read from, owned by the SynthEngine
struct SharedSources
{
    SampleSlot       sample;
    LiveCapture      live;
    SpectralSnapshot frozen, secondary;     // A = frozen capture, B = live/sample (for morph)
    std::array<Vowel, 5> customVowels = vowelTable (VoiceType::Female);
};
}
