#include "Vocoder.h"

namespace vocyra::dsp
{
Vocoder::Vocoder (const Params& p) : P (p)
{
    on = &P.h ("vc_on"); mode = &P.h ("vc_mode"); bandsP = &P.h ("vc_bands"); low = &P.h ("vc_low"); high = &P.h ("vc_high");
    emph = &P.h ("vc_emph"); formEmph = &P.h ("vc_formEmph"); att = &P.h ("vc_attack"); rel = &P.h ("vc_release");
    sens = &P.h ("vc_sens"); gate = &P.h ("vc_gate"); smooth = &P.h ("vc_smooth"); carrier = &P.h ("vc_carrier");
    carLevel = &P.h ("vc_carLevel"); modLevel = &P.h ("vc_modLevel"); unvoiced = &P.h ("vc_unvoiced"); mix = &P.h ("vc_mix");
    width = &P.h ("vc_width");
}

bool Vocoder::isSpectralActive() const noexcept { return P.on (*on) && P.idx (*mode) == 1; }

void Vocoder::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    carL.assign ((size_t) maxBlock, 0.0f);
    carR.assign ((size_t) maxBlock, 0.0f);
    sibHP.setHighPass (5000.0f, 0.7f, sr);
    sibEnv.set (1.0f, 40.0f, sr);

    fft = std::make_unique<juce::dsp::FFT> (kOrder);
    win.resize ((size_t) kN);
    for (int i = 0; i < kN; ++i) win[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) kN));  // sqrt-Hann
    for (auto* v : { &inMod, &inCL, &inCR, &olaL, &olaR }) v->assign ((size_t) kN, 0.0f);
    for (auto* v : { &fMod, &fCL, &fCR, &scratch }) v->assign ((size_t) kN * 2, 0.0f);
    envMod.assign ((size_t) kN / 2 + 1, 0.0f);
    envCar.assign ((size_t) kN / 2 + 1, 0.0f);

    uint32_t seed = 99u;
    for (auto& o : oscs) for (auto& s : o.saw) s.phase = (double) FastRandom (seed += 31u).uni();
    lastBands = -1;
    reset();
}

void Vocoder::reset()
{
    for (auto& b : bands) { b.m1.reset(); b.m2.reset(); b.cl1.reset(); b.cl2.reset(); b.cr1.reset(); b.cr2.reset(); b.env.reset(); }
    envs.fill (0.0f);
    std::fill (olaL.begin(), olaL.end(), 0.0f);
    std::fill (olaR.begin(), olaR.end(), 0.0f);
    inPos = outPos = 0;
}

void Vocoder::rebuildBands() noexcept
{
    const int m = P.idx (*mode);
    const int nb = choices::bandsFromIndex (P.idx (*bandsP));
    const float lo = P.get (*low), hi = juce::jmax (lo * 2.0f, P.get (*high));
    const float em = P.get (*emph), fe = P.get (*formEmph) * 0.01f;
    if (m == lastMode && nb == lastBands && lo == lastLow && hi == lastHigh && em == lastEmph && fe == lastFormEmph) return;
    lastMode = m; lastBands = nb; lastLow = lo; lastHigh = hi; lastEmph = em; lastFormEmph = fe;
    numBands = nb;

    for (int b = 0; b < nb; ++b)
    {
        const float u = nb > 1 ? (float) b / (float) (nb - 1) : 0.5f;
        float f;
        if (m == 2)
        {
            // Formant mode: 60 % of bands inside 250..3500 Hz
            const float fl = juce::jmax (lo, 250.0f), fh = juce::jmin (hi, 3500.0f);
            if (u < 0.2f)       f = lo * std::pow (fl / lo, u / 0.2f);
            else if (u < 0.8f)  f = fl * std::pow (fh / fl, (u - 0.2f) / 0.6f);
            else                f = fh * std::pow (hi / fh, (u - 0.8f) / 0.2f);
        }
        else f = lo * std::pow (hi / lo, u);

        // constant-Q from band density
        const float q = juce::jlimit (2.0f, 40.0f, (float) nb / (std::log2 (hi / lo) * 1.2f)) * (m == 2 ? 1.3f : 1.0f);
        auto& bd = bands[(size_t) b];
        bd.freq = f;
        for (auto* s : { &bd.m1, &bd.m2, &bd.cl1, &bd.cl2, &bd.cr1, &bd.cr2 }) s->set (f, q, sr);
        float g = dbToGain (em * (u - 0.5f) * 2.0f);
        if (f > 250.0f && f < 3500.0f) g *= 1.0f + fe * 1.5f;
        bd.gain = g * std::sqrt (q) * 0.9f;
    }
}

void Vocoder::generateCarrier (const CarrierInputs& c, int n) noexcept
{
    std::fill (carL.begin(), carL.begin() + n, 0.0f);
    std::fill (carR.begin(), carR.begin() + n, 0.0f);
    const int type = P.idx (*carrier);
    const float lvl = dbToGain (P.get (*carLevel));
    const float w = P.get (*width) * 0.01f;

    auto copyIn = [&] (const float* l, const float* r)
    {
        if (l == nullptr) return;
        for (int i = 0; i < n; ++i) { carL[(size_t) i] = l[i] * lvl; carR[(size_t) i] = (r ? r[i] : l[i]) * lvl; }
    };
    if (type == 5) { copyIn (c.extL, c.extR); return; }
    if (type == 6) { copyIn (c.choirL, c.choirR); return; }
    if (type == 7) { copyIn (c.synthL, c.synthR); return; }
    if (type == 4)
    {
        for (int i = 0; i < n; ++i) { carL[(size_t) i] = rng.bi() * lvl * 0.5f; carR[(size_t) i] = rng.bi() * lvl * 0.5f; }
        return;
    }

    float hz[16], gain[16]; int count = juce::jmin (16, c.numNotes);
    for (int k = 0; k < count; ++k) { hz[k] = c.noteHz[k]; gain[k] = c.noteGain[k]; }
    if (count == 0 && c.fallbackHz > 0.0f) { hz[0] = c.fallbackHz; gain[0] = 0.8f; count = 1; }

    static const float detune[7] { -0.11f, -0.063f, -0.02f, 0.0f, 0.02f, 0.063f, 0.11f };
    for (int k = 0; k < count; ++k)
    {
        auto& o = oscs[(size_t) k];
        const float g = gain[k] * lvl / std::sqrt ((float) juce::jmax (1, count));
        switch (type)
        {
            case 0: // Analog: one saw with slow drift
            {
                o.saw[3].setFrequency (hz[k] * (1.0f + 0.002f * rng.bi()), sr);
                for (int i = 0; i < n; ++i) { const float y = o.saw[3].process (BlepOsc::Saw) * g; carL[(size_t) i] += y; carR[(size_t) i] += y; }
                break;
            }
            case 1: // Wavetable: morphing triangle -> saw -> pulse (morph follows the XY pad / vowel)
            {
                o.tri.setFrequency (hz[k], sr); o.saw[3].setFrequency (hz[k], sr); o.pulse.setFrequency (hz[k], sr);
                for (int i = 0; i < n; ++i)
                {
                    wtMorph += 0.00001f; if (wtMorph > 2.0f) wtMorph -= 2.0f;
                    const float m = wtMorph < 1.0f ? wtMorph : 2.0f - wtMorph;
                    const float t = o.tri.process (BlepOsc::Triangle), s = o.saw[3].process (BlepOsc::Saw), p = o.pulse.process (BlepOsc::Pulse);
                    const float y = (m < 0.5f ? t + (s - t) * m * 2.0f : s + (p - s) * (m - 0.5f) * 2.0f) * g;
                    carL[(size_t) i] += y; carR[(size_t) i] += y;
                }
                break;
            }
            case 2: // Supersaw: 7 detuned saws spread in stereo
            {
                for (int s = 0; s < 7; ++s) o.saw[(size_t) s].setFrequency (hz[k] * (1.0f + detune[s] * 0.15f), sr);
                for (int i = 0; i < n; ++i)
                {
                    float l = 0.0f, r = 0.0f;
                    for (int s = 0; s < 7; ++s)
                    {
                        const float y = o.saw[(size_t) s].process (BlepOsc::Saw);
                        const float p = (float) (s - 3) / 3.0f * w;
                        l += y * (1.0f - p); r += y * (1.0f + p);
                    }
                    carL[(size_t) i] += l * g * 0.3f; carR[(size_t) i] += r * g * 0.3f;
                }
                break;
            }
            case 3: // Pulse
            {
                o.pulse.width = 0.3f;
                o.pulse.setFrequency (hz[k], sr);
                for (int i = 0; i < n; ++i) { const float y = o.pulse.process (BlepOsc::Pulse) * g; carL[(size_t) i] += y; carR[(size_t) i] += y; }
                break;
            }
            default: break;
        }
    }
}

void Vocoder::process (const float* modulator, const CarrierInputs& c, float* outL, float* outR, int n) noexcept
{
    if (! P.on (*on)) return;
    rebuildBands();
    generateCarrier (c, n);
    if (P.idx (*mode) == 1) processSpectral (modulator, outL, outR, n);
    else                    processFilterBank (modulator, outL, outR, n);
}

void Vocoder::processFilterBank (const float* mod, float* outL, float* outR, int n) noexcept
{
    const float modGain = dbToGain (P.get (*modLevel) + P.get (*sens));
    const float gateLin = dbToGain (P.get (*gate));
    const float sm = P.get (*smooth) * 0.01f;
    const float wet = P.get (*mix) * 0.01f;
    const float sib = P.get (*unvoiced) * 0.01f;
    for (int b = 0; b < numBands; ++b) bands[(size_t) b].env.set (P.get (*att), P.get (*rel), sr);

    for (int i = 0; i < n; ++i)
    {
        const float m = mod[i] * modGain;
        for (int b = 0; b < numBands; ++b)
        {
            auto& bd = bands[(size_t) b];
            const float e = bd.env.process (bd.m2.process (bd.m1.process (m, SVF::BPNorm), SVF::BPNorm));
            envs[(size_t) b] = e > gateLin ? e : 0.0f;
        }
        if (sm > 0.0f)
            for (int b = 1; b < numBands - 1; ++b)
                envs[(size_t) b] = envs[(size_t) b] * (1.0f - sm) + 0.5f * sm * (envs[(size_t) b - 1] + envs[(size_t) b + 1]);

        float l = 0.0f, r = 0.0f;
        const float cl = carL[(size_t) i], cr = carR[(size_t) i];
        for (int b = 0; b < numBands; ++b)
        {
            auto& bd = bands[(size_t) b];
            const float g = envs[(size_t) b] * bd.gain;
            l += bd.cl2.process (bd.cl1.process (cl, SVF::BPNorm), SVF::BPNorm) * g;
            r += bd.cr2.process (bd.cr1.process (cr, SVF::BPNorm), SVF::BPNorm) * g;
        }
        // sibilance: pass the modulator's high band through (consonant intelligibility)
        const float hi = sibHP.process (m);
        sibEnv.process (hi);
        const float s = hi * sib;
        outL[i] += (l * 4.0f + s) * wet;
        outR[i] += (r * 4.0f + s) * wet;
    }
}

void Vocoder::processSpectral (const float* mod, float* outL, float* outR, int n) noexcept
{
    const float modGain = dbToGain (P.get (*modLevel) + P.get (*sens));
    const float wet = P.get (*mix) * 0.01f;
    const int smoothBins = 2 + (int) (P.get (*smooth) * 0.3f);
    const float gateLin = dbToGain (P.get (*gate));

    for (int i = 0; i < n; ++i)
    {
        inMod[(size_t) inPos] = mod[i] * modGain;
        inCL[(size_t) inPos] = carL[(size_t) i];
        inCR[(size_t) inPos] = carR[(size_t) i];
        outL[i] += olaL[(size_t) inPos] * wet;
        outR[i] += olaR[(size_t) inPos] * wet;
        olaL[(size_t) inPos] = 0.0f; olaR[(size_t) inPos] = 0.0f;
        inPos = (inPos + 1) & (kN - 1);

        if (++outPos < kHop) continue;
        outPos = 0;

        // --- one STFT frame (the ring holds the last kN samples, oldest at inPos)
        using C = juce::dsp::Complex<float>;
        auto load = [&] (const std::vector<float>& src, std::vector<float>& dst)
        {
            for (int k = 0; k < kN; ++k) { scratch[(size_t) 2 * k] = src[(size_t) ((inPos + k) & (kN - 1))] * win[(size_t) k]; scratch[(size_t) 2 * k + 1] = 0.0f; }
            fft->perform (reinterpret_cast<const C*> (scratch.data()), reinterpret_cast<C*> (dst.data()), false);
        };
        load (inMod, fMod); load (inCL, fCL); load (inCR, fCR);

        const int nb = kN / 2 + 1;
        auto mag = [] (const std::vector<float>& f, int k) { return std::hypot (f[(size_t) 2 * k], f[(size_t) 2 * k + 1]); };
        for (int k = 0; k < nb; ++k)
        {
            float a = 0.0f, c = 0.0f; int cnt = 0;
            for (int j = juce::jmax (0, k - smoothBins); j <= juce::jmin (nb - 1, k + smoothBins); ++j)
            { a += mag (fMod, j); c += 0.5f * (mag (fCL, j) + mag (fCR, j)); ++cnt; }
            envMod[(size_t) k] = a / (float) cnt;
            envCar[(size_t) k] = c / (float) cnt;
        }
        for (int k = 0; k < kN; ++k)
        {
            const int kk = k <= kN / 2 ? k : kN - k;
            float g = envMod[(size_t) kk] / (envCar[(size_t) kk] + 1.0e-4f);
            if (envMod[(size_t) kk] < gateLin * 4.0f) g = 0.0f;
            g = juce::jmin (g, 40.0f);
            fCL[(size_t) 2 * k] *= g; fCL[(size_t) 2 * k + 1] *= g;
            fCR[(size_t) 2 * k] *= g; fCR[(size_t) 2 * k + 1] *= g;
        }
        scratch = fCL;
        fft->perform (reinterpret_cast<const C*> (scratch.data()), reinterpret_cast<C*> (fCL.data()), true);
        scratch = fCR;
        fft->perform (reinterpret_cast<const C*> (scratch.data()), reinterpret_cast<C*> (fCR.data()), true);
        // sqrt-Hann analysis * sqrt-Hann synthesis at 75 % overlap sums to 2 -> scale 0.5
        for (int k = 0; k < kN; ++k)
        {
            const size_t idx = (size_t) ((inPos + k) & (kN - 1));
            olaL[idx] += fCL[(size_t) 2 * k] * win[(size_t) k] * 0.5f;
            olaR[idx] += fCR[(size_t) 2 * k] * win[(size_t) k] * 0.5f;
        }
    }
}
}
