#include "Psola.h"

namespace vocyra::dsp
{
// ============================================================================ Analyzer
void PsolaAnalyzer::prepare (double sampleRate)
{
    sr = sampleRate;
    ring.assign ((size_t) kRing, 0.0f);
    maxT        = (float) (sr / 75.0);          // lowest supported voice ~75 Hz
    unvoicedHop = (float) (sr / 250.0);
    look        = (int) std::ceil (2.0f * maxT);  // max half-grain (formant factor down to 0.5)
    latency     = look + (int) std::ceil (1.6f * maxT) + 64;
    reset();
}

void PsolaAnalyzer::reset()
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    written = marksWritten = 0;
    lastMark = 0.0;
    period = unvoicedHop;
    isVoiced = false;
}

void PsolaAnalyzer::setPitch (float hz, bool voiced) noexcept
{
    isVoiced = voiced && hz > 40.0f;
    if (isVoiced) period = juce::jlimit (16.0f, maxT, (float) (sr / hz));
}

void PsolaAnalyzer::push (const float* x, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) (written & (kRing - 1))] = x[i];
        ++written;

        const float T = isVoiced ? period : unvoicedHop;
        const double candidate = lastMark + T;
        const float  radius = isVoiced ? T * 0.25f : 0.0f;

        if ((double) written - candidate > (double) radius + 2.0)
        {
            double pos = candidate;
            if (isVoiced)
            {
                // snap the epoch to the strongest peak near the expected position
                const int64_t lo = (int64_t) (candidate - radius), hi = (int64_t) (candidate + radius);
                float best = -1.0f;
                for (int64_t p = lo; p <= hi; ++p)
                {
                    const float v = std::abs (sample (p));
                    if (v > best) { best = v; pos = (double) p; }
                }
                pos = juce::jmax (pos, lastMark + T * 0.5);
            }
            Mark& m = marks[(size_t) (marksWritten & (kMarkRing - 1))];
            m.pos = (int64_t) pos;
            m.period = T;
            m.voiced = isVoiced;
            ++marksWritten;
            lastMark = pos;
        }
    }
}

// ============================================================================ Shifter
void PsolaShifter::prepare (double, const PsolaAnalyzer& analyzer)
{
    an = &analyzer;
    acc.assign ((size_t) kAcc, 0.0f);
    wsum.assign ((size_t) kAcc, 0.0f);
    reset();
}

void PsolaShifter::reset()
{
    std::fill (acc.begin(), acc.end(), 0.0f);
    std::fill (wsum.begin(), wsum.end(), 0.0f);
    started = false;
    cursor = 0;
    nextSynth = 0.0;
}

void PsolaShifter::insertGrain() noexcept
{
    const double s = nextSynth;
    const int64_t count = an->markCount();
    if (count == 0) { nextSynth += 128.0; return; }

    // nearest analysis mark to synthesis time (time scale 1:1)
    cursor = juce::jlimit (an->oldestMark(), count - 1, cursor);
    while (cursor + 1 < count && std::abs ((double) an->mark (cursor + 1).pos - s) <= std::abs ((double) an->mark (cursor).pos - s))
        ++cursor;
    const auto& mk = an->mark (cursor);

    const float T = mk.period;
    const float f = juce::jlimit (0.5f, 2.0f, formant);
    const float step = mk.voiced ? T / juce::jlimit (0.25f, 4.0f, ratio) : T;
    const float half = juce::jlimit (8.0f, (float) an->lookahead(), juce::jmax (T / f, step));
    const int   ih = (int) half;
    const int64_t centre = (int64_t) s;

    for (int j = -ih; j <= ih; ++j)
    {
        if (centre + j < outPos) continue;   // never write into already-emitted samples
        const float w = 0.5f + 0.5f * std::cos (kPi * (float) j / half);
        const float v = an->readInterp ((double) mk.pos + (double) j * f);
        const size_t idx = (size_t) ((centre + j) & (kAcc - 1));
        acc[idx]  += w * v;
        wsum[idx] += w;
    }
    nextSynth += juce::jmax (8.0f, step);
}

void PsolaShifter::process (float* out, int n, int64_t inputStart) noexcept
{
    const int64_t L = an->latencySamples();
    const int64_t look = an->lookahead();
    const int64_t base = inputStart - L;

    if (! started)
    {
        nextSynth = (double) (base + 1);
        cursor = an->oldestMark();
        started = true;
    }

    for (int i = 0; i < n; ++i)
    {
        const int64_t t = base + i;
        outPos = t;
        while (nextSynth <= (double) (t + look))
            insertGrain();

        const size_t idx = (size_t) (t & (kAcc - 1));
        const float ws = wsum[idx];
        out[i] = t < 0 ? 0.0f : acc[idx] / juce::jmax (0.35f, ws);
        acc[idx] = 0.0f;
        wsum[idx] = 0.0f;
    }
}
}
