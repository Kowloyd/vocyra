#pragma once

#include "../Core/Params.h"
#include "PatternData.h"

namespace vocyra::seq
{
struct MotionCurves
{
    struct Point { float x = 0.0f, y = 0.5f; };
    std::array<std::array<Point, 16>, kNumMotionCurves> pts {};
    std::array<int, kNumMotionCurves> count { 0, 0, 0, 0 };

    static MotionCurves defaults()
    {
        MotionCurves c;
        for (int k = 0; k < kNumMotionCurves; ++k)
        {
            c.count[(size_t) k] = 9;
            for (int i = 0; i < 9; ++i)
            {
                const float x = (float) i / 8.0f;
                const float y = 0.5f + 0.45f * std::sin (kTwoPi * x * (float) (k + 1) * 0.5f + (float) k);
                c.pts[(size_t) k][(size_t) i] = { x, y };
            }
        }
        return c;
    }
    float eval (int curve, float x) const noexcept
    {
        const auto& p = pts[(size_t) curve];
        const int n = count[(size_t) curve];
        if (n <= 0) return 0.5f;
        if (x <= p[0].x) return p[0].y;
        for (int i = 1; i < n; ++i)
            if (x <= p[(size_t) i].x)
            {
                const float t = (x - p[(size_t) i - 1].x) / juce::jmax (1.0e-6f, p[(size_t) i].x - p[(size_t) i - 1].x);
                const float s = t * t * (3.0f - 2.0f * t);
                return p[(size_t) i - 1].y + (p[(size_t) i].y - p[(size_t) i - 1].y) * s;
            }
        return p[(size_t) n - 1].y;
    }
};

struct ModStepPattern { std::array<float, 16> v { 0.0f, 0.5f, 1.0f, 0.5f, 0.25f, 0.75f, 0.0f, 1.0f, 0.6f, 0.3f, 0.9f, 0.1f, 0.5f, 0.8f, 0.2f, 0.7f }; };

/** All modulation sources plus the 32-slot matrix and the Vocal Motion engine. */
class ModulationSystem
{
public:
    explicit ModulationSystem (Params& p);

    void prepare (double sampleRate);
    void reset();

    struct Inputs
    {
        float velocity = 0, modWheel = 0, aftertouch = 0, polyAT = 0, mpePressure = 0, mpeSlide = 0, mpePitch = 0;
        float arp = 0, phrase = 0, envFollower = 0, pitchFollower = 0, formantFollower = 0;
        bool  gate = false; int noteOnCounter = 0;
    };

    // Computes all sources for this sub-block and writes Params::modOffsets
    void process (const BlockTime& t, int numSamples, const Inputs& in) noexcept;

    PatternStore<MotionCurves>   motion;
    PatternStore<ModStepPattern> steps;

    std::array<std::atomic<float>, kNumModSlots> slotActivity {};      // GUI feedback (-1..1)
    std::array<std::atomic<float>, (size_t) ModSource::Count> sourceValue {};
    std::atomic<float> motionPhase { 0.0f };
    std::array<std::atomic<float>, 64> destActivity {};               // normalised offset per destination (GUI)

private:
    float lfoValue (int shape, float phase, int i) noexcept;

    Params& P;
    double sr = 44100.0;
    std::array<float, (size_t) ModSource::Count> src {};
    std::array<float, kNumLfos> lfoPhase {}, lfoHeld {}, lfoSmooth {};
    std::array<juce::ADSR, kNumModEnvs> envs;
    int lastNoteCounter = 0;
    bool lastGate = false;
    float rndPhase = 0.0f, rndTarget = 0.0f, rndValue = 0.0f, freeBeats = 0.0f;
    FastRandom rng { 0x1F00Du };
    MotionCurves curves = MotionCurves::defaults();
    ModStepPattern stepPat;
    uint32_t motionVer = 0, stepsVer = 0;

    struct Slot { const Params::Handle *on, *src, *dst, *amt, *pol, *curve; };
    std::array<Slot, kNumModSlots> slots {};
    struct LfoH { const Params::Handle *rate, *shape, *sync, *syncRate; };
    std::array<LfoH, kNumLfos> lfoH {};
    struct EnvH { const Params::Handle *a, *d, *s, *r; };
    std::array<EnvH, kNumModEnvs> envH {};
    const Params::Handle *rndRate, *rndSmooth, *stepRate, *stepLen, *xyX, *xyY;
    const Params::Handle *moOn, *moBars, *moSync, *moFormant, *moVib, *moPitch, *moArtic, *moStereo, *moBreath, *moDyn;
    std::vector<int> destIndexCache;
};
}
