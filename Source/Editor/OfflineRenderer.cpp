#include "OfflineRenderer.h"
#include "AudioAnalysis.h"

namespace vocyra::editor
{
namespace
{
    struct Anchor { double out, src; };

    // output time -> source time
    double mapTime (const std::vector<Anchor>& m, double t) noexcept
    {
        if (m.size() < 2) return t;
        if (t <= m.front().out) return m.front().src + (t - m.front().out);
        for (size_t i = 1; i < m.size(); ++i)
            if (t <= m[i].out)
            {
                const double d = m[i].out - m[i - 1].out;
                const double k = d > 1.0e-9 ? (t - m[i - 1].out) / d : 0.0;
                return m[i - 1].src + k * (m[i].src - m[i - 1].src);
            }
        return m.back().src + (t - m.back().out);
    }
}

void OfflineRenderer::render (const float* src, int srcLen, const Analysis& a, const std::vector<Note>& notesIn,
                              const Settings& s, juce::AudioBuffer<float>& out, const std::atomic<bool>& cancel)
{
    const double sr = a.sampleRate;
    std::vector<Note> notes = notesIn;
    std::sort (notes.begin(), notes.end(), [] (const Note& x, const Note& y) { return x.srcStart < y.srcStart; });

    // ---------------------------------------------------------------- time map
    std::vector<Anchor> map;
    map.push_back ({ 0.0, 0.0 });
    double lastOut = 0.0, lastSrc = 0.0;
    for (const auto& nt : notes)
    {
        double o0 = nt.srcStart + (nt.start - nt.srcStart) * s.timingStrength;
        double o1 = nt.srcEnd + (nt.end - nt.srcEnd) * s.timingStrength;
        o0 = juce::jmax (o0, lastOut + 0.001); o1 = juce::jmax (o1, o0 + 0.01);
        if (nt.srcStart > lastSrc) map.push_back ({ o0, nt.srcStart });
        map.push_back ({ o1, nt.srcEnd });
        lastOut = o1; lastSrc = nt.srcEnd;
    }
    const double srcDur = (double) srcLen / sr;
    const double outDur = lastOut + (srcDur - lastSrc);
    map.push_back ({ outDur, srcDur });

    const int outLen = juce::jmax (1, (int) (outDur * sr));
    out.setSize (1, outLen, false, true, false);
    out.clear();
    std::vector<float> wsum ((size_t) outLen + 1, 0.0f);
    float* o = out.getWritePointer (0);

    // ---------------------------------------------------------------- analysis epochs (pitch marks) on the source
    struct Mark { double pos; float period; bool voiced; };
    std::vector<Mark> marks;
    marks.reserve ((size_t) srcLen / 64);
    {
        double pos = 0.0;
        while (pos < srcLen - 1)
        {
            const float midi = AudioAnalysis::pitchAt (a, pos / sr);
            const bool voiced = midi > 0.0f;
            const float T = voiced ? (float) (sr / midiToHz (midi)) : (float) (sr / 250.0);
            double best = pos;
            if (voiced && ! marks.empty())
            {
                float mx = -1.0f;
                const int lo = (int) (pos - T * 0.25f), hi = (int) (pos + T * 0.25f);
                for (int k = juce::jmax (0, lo); k <= juce::jmin (srcLen - 1, hi); ++k)
                    if (std::abs (src[k]) > mx) { mx = std::abs (src[k]); best = (double) k; }
                best = juce::jmax (best, marks.back().pos + T * 0.5);
            }
            marks.push_back ({ best, T, voiced });
            pos = best + T;
        }
    }
    if (marks.empty()) return;

    // ---------------------------------------------------------------- note lookup helpers
    auto noteAtSrc = [&notes] (double t) -> const Note*
    {
        for (const auto& nt : notes) if (t >= nt.srcStart && t < nt.srcEnd) return &nt;
        return nullptr;
    };
    auto prevNote = [&notes] (const Note* nt) -> const Note*
    {
        for (size_t i = 1; i < notes.size(); ++i) if (&notes[i] == nt) return &notes[i - 1];
        return nullptr;
    };

    // ---------------------------------------------------------------- synthesis
    double t = 0.0;     // output time in samples
    size_t cursor = 0;
    int counter = 0;
    while (t < outLen)
    {
        if ((++counter & 1023) == 0 && cancel.load()) return;
        const double srcT = mapTime (map, t / sr);
        const double srcPos = srcT * sr;
        while (cursor + 1 < marks.size() && std::abs (marks[cursor + 1].pos - srcPos) <= std::abs (marks[cursor].pos - srcPos)) ++cursor;
        const auto& mk = marks[cursor];

        float ratio = 1.0f, fFactor = 1.0f, gain = 1.0f;
        const Note* nt = noteAtSrc (srcT);
        if (nt != nullptr)
        {
            const float curve = AudioAnalysis::pitchAt (a, srcT);
            if (nt->muted) gain = 0.0f;
            else gain = dbToGain (nt->gainDb);
            fFactor = semisToRatio (nt->formant);
            if (curve > 0.0f)
            {
                // drift: remove the note's linear trend; modulation: scale the remaining deviation
                const double rel = srcT - nt->srcStart;
                const float trend = (float) (nt->driftCentsPerSec * rel * 0.01);
                const float dev = curve - nt->origPitch - trend * nt->drift;
                // transition: glide the pitch edit from the previous (adjacent) note's edit
                float offset = nt->pitchOffset;
                const double tr = nt->transitionMs * 0.001;
                if (tr > 0.0 && rel < tr)
                    if (const Note* pn = prevNote (nt); pn != nullptr && nt->srcStart - pn->srcEnd < 0.05)
                    {
                        const float k = (float) (rel / tr), sm = k * k * (3.0f - 2.0f * k);
                        offset = pn->pitchOffset + (nt->pitchOffset - pn->pitchOffset) * sm;
                    }
                const float target = nt->origPitch + offset + dev * nt->modulation;
                ratio = std::exp2 ((target - curve) / 12.0f);
            }
        }
        const float T = mk.period;
        const float step = mk.voiced ? T / juce::jlimit (0.25f, 4.0f, ratio) : T;
        const float half = juce::jlimit (8.0f, T * 4.0f, juce::jmax (T / juce::jlimit (0.5f, 2.0f, fFactor), step));
        const int ih = (int) half;
        const int centre = (int) t;
        for (int j = -ih; j <= ih; ++j)
        {
            const int idx = centre + j;
            if (idx < 0 || idx >= outLen) continue;
            const float w = 0.5f + 0.5f * std::cos (kPi * (float) j / half);
            const double sp = mk.pos + (double) j * juce::jlimit (0.5f, 2.0f, fFactor);
            const int si = (int) std::floor (sp);
            const float fr = (float) (sp - si);
            const float a0 = (si >= 0 && si < srcLen) ? src[si] : 0.0f;
            const float a1 = (si + 1 >= 0 && si + 1 < srcLen) ? src[si + 1] : 0.0f;
            o[idx] += w * (a0 + fr * (a1 - a0)) * gain;
            wsum[(size_t) idx] += w;
        }
        t += juce::jmax (8.0f, step);
    }
    for (int i = 0; i < outLen; ++i) o[i] /= juce::jmax (0.35f, wsum[(size_t) i]);
}
}
