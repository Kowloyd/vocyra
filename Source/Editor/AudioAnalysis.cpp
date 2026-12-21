#include "AudioAnalysis.h"
#include "../DSP/PitchDetector.h"

namespace vocyra::editor
{
namespace
{
    float median (std::vector<float> v)
    {
        if (v.empty()) return 0.0f;
        std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
        return v[v.size() / 2];
    }
}

float AudioAnalysis::pitchAt (const Analysis& a, double seconds) noexcept
{
    if (a.frames.empty()) return 0.0f;
    const double f = seconds * a.sampleRate / kHop;
    const int i = (int) std::floor (f);
    if (i < 0 || i + 1 >= (int) a.frames.size()) return 0.0f;
    const float p0 = a.frames[(size_t) i].midi, p1 = a.frames[(size_t) i + 1].midi;
    if (p0 <= 0.0f || p1 <= 0.0f) return juce::jmax (p0, p1);
    return p0 + (p1 - p0) * (float) (f - i);
}

Analysis AudioAnalysis::run (const float* x, int n, double sr, const std::atomic<bool>& cancel)
{
    Analysis a;
    a.sampleRate = sr;
    if (n < 4096) return a;

    dsp::PitchDetector yin;
    const int window = 2048;
    yin.prepare (sr, window, kHop);
    yin.setRange (60.0f, 1200.0f);
    yin.setThreshold (0.12f);

    const int numFrames = n / kHop;
    a.frames.resize ((size_t) numFrames);
    a.overview.resize ((size_t) numFrames);
    std::vector<float> frame ((size_t) window, 0.0f);

    for (int f = 0; f < numFrames; ++f)
    {
        if ((f & 255) == 0 && cancel.load()) return {};
        const int centre = f * kHop;
        const int start = centre - window / 2;
        for (int i = 0; i < window; ++i)
        {
            const int k = start + i;
            frame[(size_t) i] = (k >= 0 && k < n) ? x[k] : 0.0f;
        }
        const auto r = yin.analyse (frame.data(), window);
        a.frames[(size_t) f] = { r.voiced && r.rms > 0.004f ? hzToMidi (r.hz) : 0.0f, r.rms, r.confidence };

        float mn = 0.0f, mx = 0.0f;
        for (int i = 0; i < kHop && centre + i < n; ++i) { mn = juce::jmin (mn, x[centre + i]); mx = juce::jmax (mx, x[centre + i]); }
        a.overview[(size_t) f] = { mn, mx };
    }

    // 5-point median on voiced frames (removes octave glitches), fill single-frame gaps
    {
        std::vector<PitchFrame> sm = a.frames;
        for (int f = 2; f + 2 < numFrames; ++f)
        {
            std::vector<float> w;
            for (int k = -2; k <= 2; ++k) if (a.frames[(size_t) (f + k)].midi > 0.0f) w.push_back (a.frames[(size_t) (f + k)].midi);
            if (a.frames[(size_t) f].midi > 0.0f && w.size() >= 3) sm[(size_t) f].midi = median (w);
            else if (a.frames[(size_t) f].midi <= 0.0f && a.frames[(size_t) f - 1].midi > 0.0f && a.frames[(size_t) f + 1].midi > 0.0f)
                sm[(size_t) f].midi = 0.5f * (a.frames[(size_t) f - 1].midi + a.frames[(size_t) f + 1].midi);
        }
        a.frames.swap (sm);
    }

    // ---------------------------------------------------------------- segmentation
    const double frameSec = (double) kHop / sr;
    const int minFrames = juce::jmax (3, (int) (0.06 / frameSec));
    const int stableFrames = juce::jmax (2, (int) (0.05 / frameSec));
    int nextId = 1;
    int f = 0;
    while (f < numFrames)
    {
        while (f < numFrames && a.frames[(size_t) f].midi <= 0.0f) ++f;
        if (f >= numFrames) break;
        int s = f;
        std::vector<float> seg;
        int devCount = 0;
        float prevRms = a.frames[(size_t) f].rms;
        for (; f < numFrames && a.frames[(size_t) f].midi > 0.0f; ++f)
        {
            const float p = a.frames[(size_t) f].midi;
            const float ref = seg.empty() ? p : median (std::vector<float> (seg.end() - juce::jmin ((int) seg.size(), 12), seg.end()));
            const bool onset = a.frames[(size_t) f].rms > prevRms * 2.0f && f - s > minFrames;
            prevRms = 0.8f * prevRms + 0.2f * a.frames[(size_t) f].rms;
            devCount = std::abs (p - ref) > 0.75f ? devCount + 1 : 0;
            if ((devCount >= stableFrames || onset) && (int) seg.size() >= minFrames)
            {
                const int cut = onset ? f : f - devCount + 1;
                Note nt; nt.id = nextId++;
                nt.srcStart = s * frameSec; nt.srcEnd = cut * frameSec;
                nt.origPitch = median (std::vector<float> (seg.begin(), seg.begin() + juce::jmin ((int) seg.size(), cut - s)));
                a.notes.push_back (nt);
                s = cut; seg.clear(); devCount = 0;
                for (int k = cut; k <= f; ++k) seg.push_back (a.frames[(size_t) k].midi);
                continue;
            }
            seg.push_back (p);
        }
        if ((int) seg.size() >= minFrames)
        {
            Note nt; nt.id = nextId++;
            nt.srcStart = s * frameSec; nt.srcEnd = f * frameSec;
            nt.origPitch = median (seg);
            a.notes.push_back (nt);
        }
    }

    // ---------------------------------------------------------------- per-note statistics
    for (auto& nt : a.notes)
    {
        nt.start = nt.srcStart; nt.end = nt.srcEnd;
        const int f0 = (int) (nt.srcStart / frameSec), f1 = (int) (nt.srcEnd / frameSec);
        // linear drift fit (least squares) in cents/second
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int cnt = 0;
        for (int k = f0; k < f1; ++k)
        {
            const float p = a.frames[(size_t) k].midi; if (p <= 0.0f) continue;
            const double t = (k - f0) * frameSec, y = (p - nt.origPitch) * 100.0;
            sx += t; sy += y; sxx += t * t; sxy += t * y; ++cnt;
        }
        const double den = cnt * sxx - sx * sx;
        const double slope = (cnt > 2 && std::abs (den) > 1.0e-12) ? (cnt * sxy - sx * sy) / den : 0.0;
        nt.driftCentsPerSec = (float) slope;
        // vibrato: zero crossings of the detrended curve, and RMS depth
        int zc = 0; double rmsDev = 0; float prev = 0.0f;
        const double icpt = cnt > 0 ? (sy - slope * sx) / cnt : 0.0;
        for (int k = f0; k < f1; ++k)
        {
            const float p = a.frames[(size_t) k].midi; if (p <= 0.0f) continue;
            const float d = (float) ((p - nt.origPitch) * 100.0 - (icpt + slope * (k - f0) * frameSec));
            if ((d >= 0.0f) != (prev >= 0.0f)) ++zc;
            prev = d; rmsDev += (double) d * d;
        }
        const double dur = juce::jmax (1.0e-3, nt.srcEnd - nt.srcStart);
        nt.vibratoHz = (float) (zc * 0.5 / dur);
        nt.vibratoCents = cnt > 0 ? (float) std::sqrt (rmsDev / cnt) * 1.414f : 0.0f;
        if (nt.vibratoHz < 3.5f || nt.vibratoHz > 9.0f) nt.vibratoCents *= 0.5f;   // probably not vibrato
        // spectral-centroid proxy through zero-crossing density of the waveform
        int zx = 0; const int s0 = (int) (nt.srcStart * sr), s1 = juce::jmin (n - 1, (int) (nt.srcEnd * sr));
        for (int i = s0 + 1; i < s1; ++i) if ((x[i] >= 0.0f) != (x[i - 1] >= 0.0f)) ++zx;
        nt.formantHz = (float) (zx * 0.5 / dur);
    }
    a.valid = true;
    return a;
}

bool AudioAnalysis::split (std::vector<Note>& notes, int index, double t, int& nextId)
{
    if (index < 0 || index >= (int) notes.size()) return false;
    auto& nt = notes[(size_t) index];
    if (t <= nt.start + 0.02 || t >= nt.end - 0.02) return false;
    const double frac = (t - nt.start) / (nt.end - nt.start);
    Note b = nt;
    b.id = nextId++;
    const double srcCut = nt.srcStart + frac * (nt.srcEnd - nt.srcStart);
    nt.end = t; nt.srcEnd = srcCut;
    b.start = t; b.srcStart = srcCut;
    b.transitionMs = 10.0f;
    notes.insert (notes.begin() + index + 1, b);
    return true;
}

bool AudioAnalysis::join (std::vector<Note>& notes, int index)
{
    if (index < 0 || index + 1 >= (int) notes.size()) return false;
    auto& a = notes[(size_t) index];
    const auto& b = notes[(size_t) index + 1];
    const double da = a.srcEnd - a.srcStart, db = b.srcEnd - b.srcStart;
    a.origPitch = (float) ((a.origPitch * da + b.origPitch * db) / juce::jmax (1.0e-6, da + db));
    a.end = b.end; a.srcEnd = b.srcEnd;
    notes.erase (notes.begin() + index + 1);
    return true;
}
}
