// VOCYRA unit tests (juce::UnitTest). Build with -DVOCYRA_BUILD_TESTS=ON, run ./VocyraTests
// The tests use the real DSP / sequencing / editor sources of the plug-in (no GUI, no plug-in wrapper).

#include "Core/Params.h"
#include "DSP/PitchDetector.h"
#include "DSP/Psola.h"
#include "DSP/Scales.h"
#include "DSP/Vocoder.h"
#include "DSP/Effects.h"
#include "Synth/SynthEngine.h"
#include "Sequencing/Arpeggiator.h"
#include "Sequencing/PhraseSequencer.h"
#include "Sequencing/Modulation.h"
#include "Editor/AudioAnalysis.h"
#include "Editor/OfflineRenderer.h"
#include "Presets/PresetManager.h"

using namespace vocyra;

namespace
{
constexpr double kSR = 48000.0;

// Minimal processor hosting the real parameter layout
struct TestHost : juce::AudioProcessor
{
    TestHost() : apvts (*this, nullptr, "PARAMS", Params::createLayout()), params (apvts) {}
    void set (const juce::String& id, float realValue)
    {
        auto* p = apvts.getParameter (id);
        jassert (p != nullptr);
        if (p != nullptr) p->setValueNotifyingHost (p->convertTo0to1 (realValue));
    }

    const juce::String getName() const override { return "VocyraTestHost"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    juce::AudioProcessorValueTreeState apvts;
    Params params;
};

std::vector<float> saw (float hz, int n, double sr = kSR)
{
    std::vector<float> v ((size_t) n);
    double ph = 0.0;
    for (auto& s : v) { s = (float) (2.0 * ph - 1.0) * 0.5f; ph += hz / sr; if (ph >= 1.0) ph -= 1.0; }
    return v;
}

float detect (const float* x, int n, double sr = kSR)
{
    dsp::PitchDetector d;
    d.prepare (sr, 2048, 256);
    d.setRange (60.0f, 1200.0f);
    const auto r = d.analyse (x, juce::jmin (n, 2048));
    return r.voiced ? r.hz : 0.0f;
}

bool finiteAndBounded (const float* x, int n, float limit = 50.0f)
{
    for (int i = 0; i < n; ++i) if (! std::isfinite (x[i]) || std::abs (x[i]) > limit) return false;
    return true;
}

float rms (const float* x, int n)
{
    double s = 0.0;
    for (int i = 0; i < n; ++i) s += (double) x[i] * x[i];
    return (float) std::sqrt (s / juce::jmax (1, n));
}
}

// ============================================================================ parameters & presets
struct ParamsTests : juce::UnitTest
{
    ParamsTests() : juce::UnitTest ("Parameters and factory presets", "VOCYRA") {}
    void runTest() override
    {
        TestHost host;
        beginTest ("every modulation destination is a real parameter");
        for (const auto& id : Params::modDestinationIds())
            if (id != "none") expect (host.apvts.getParameter (id) != nullptr, "missing destination " + id);
        expectEquals (Params::modDestinationIds().size(), Params::modDestinationNames().size());
        expectEquals (choices::modSources().size(), (int) ModSource::Count);

        beginTest ("factory presets reference existing parameters with in-range values");
        int checked = 0;
        for (const auto& preset : factoryPresets())
            for (const auto& [id, value] : preset.values)
            {
                auto* p = dynamic_cast<juce::RangedAudioParameter*> (host.apvts.getParameter (id));
                expect (p != nullptr, juce::String (preset.name) + ": unknown parameter " + id);
                if (p == nullptr) continue;
                const auto& r = p->getNormalisableRange();
                expect (value >= r.start - 1.0e-4f && value <= r.end + 1.0e-4f,
                        juce::String (preset.name) + ": " + id + " out of range (" + juce::String (value) + ")");
                ++checked;
            }
        expectGreaterThan (checked, 300);

        beginTest ("factory preset names are unique");
        juce::StringArray names;
        for (const auto& preset : factoryPresets())
        {
            expect (! names.contains (preset.name), juce::String ("duplicate preset name ") + preset.name);
            names.add (preset.name);
        }
    }
};

// ============================================================================ scales
struct ScaleTests : juce::UnitTest
{
    ScaleTests() : juce::UnitTest ("Scales", "VOCYRA") {}
    void runTest() override
    {
        beginTest ("A minor quantisation");
        const auto m = dsp::scaleMask (1, 0);                    // natural minor
        expectEquals (dsp::quantizeToScale (60.4f, 9, m), 60);   // C is in A minor
        expectEquals (dsp::quantizeToScale (60.9f, 9, m), 60);   // just below C#: C is nearest
        expectEquals (dsp::quantizeToScale (61.2f, 9, m), 62);   // just above C#: D is nearest
        expect (! dsp::inScale (61, 9, m));
        beginTest ("scale steps");
        expectEquals (dsp::scaleStep (57, 2, 9, m), 60);         // A + 2 degrees = C
        expectEquals (dsp::scaleStep (57, -1, 9, m), 55);        // A - 1 degree = G
        expectEquals (dsp::scaleStep (57, 7, 9, m), 69);         // octave
    }
};

// ============================================================================ pitch detection & PSOLA
struct PitchTests : juce::UnitTest
{
    PitchTests() : juce::UnitTest ("YIN pitch detection and TD-PSOLA", "VOCYRA") {}
    void runTest() override
    {
        beginTest ("YIN detects sawtooth pitch within 1 %");
        for (float hz : { 110.0f, 196.0f, 330.0f, 660.0f })
        {
            const auto x = saw (hz, 4096);
            const float d = detect (x.data(), (int) x.size());
            expectWithinAbsoluteError (d, hz, hz * 0.01f);
        }

        beginTest ("PSOLA shifts pitch by the requested ratio");
        for (float ratio : { 1.0f, 1.5f, 0.75f })
        {
            const float hz = 200.0f;
            const int total = (int) (kSR * 1.0);
            const auto in = saw (hz, total);
            std::vector<float> out ((size_t) total, 0.0f);
            dsp::PsolaAnalyzer an; an.prepare (kSR);
            dsp::PsolaShifter sh; sh.prepare (kSR, an);
            sh.setRatio (ratio, 1.0f);
            for (int pos = 0; pos < total; pos += 64)
            {
                const int len = juce::jmin (64, total - pos);
                an.setPitch (hz, true);
                an.push (in.data() + pos, len);
                sh.process (out.data() + pos, len, an.writePos() - len);
            }
            expect (finiteAndBounded (out.data(), total, 4.0f));
            const float d = detect (out.data() + total / 2, total / 2);
            expectWithinAbsoluteError (d, hz * ratio, hz * ratio * 0.03f);
        }
    }
};

// ============================================================================ effects
struct FxTests : juce::UnitTest
{
    FxTests() : juce::UnitTest ("Effects (all types)", "VOCYRA") {}
    void runTest() override
    {
        beginTest ("every FX type stays finite and bounded on noise and impulses");
        const int block = 128, blocks = (int) (kSR * 1.5) / block;
        FastRandom rng (5u);
        for (int type = 1; type < (int) dsp::FxType::Count; ++type)
        {
            dsp::FxUnit u;
            u.prepare (kSR, block);
            const float p[4] { 70.0f, 60.0f, 40.0f, 30.0f };
            std::vector<float> l ((size_t) block), r ((size_t) block);
            bool ok = true;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < block; ++i) { l[(size_t) i] = rng.bi() * 0.3f; r[(size_t) i] = (b % 40 == 0 && i == 0) ? 1.0f : rng.bi() * 0.3f; }
                u.process (l.data(), r.data(), block, type, p, 1.0f, 120.0);
                ok = ok && finiteAndBounded (l.data(), block, 30.0f) && finiteAndBounded (r.data(), block, 30.0f);
            }
            expect (ok, "FX type " + choices::fxTypes()[type] + " produced NaN/Inf or exploded");
        }
        expectEquals (choices::fxTypes().size(), (int) dsp::FxType::Count);
    }
};

// ============================================================================ synth engines
struct SynthTests : juce::UnitTest
{
    SynthTests() : juce::UnitTest ("Vocal synth engines", "VOCYRA") {}
    void runTest() override
    {
        for (int e = 1; e <= kNumEngines; ++e)
        {
            beginTest ("engine " + juce::String (e) + " renders audible, finite audio");
            TestHost host;
            for (int k = 1; k <= kNumEngines; ++k) host.set ("e" + juce::String (k) + "_on", k == e ? 1.0f : 0.0f);
            host.set ("e3_source", 1.0f);      // granular: live capture

            synth::SharedSources src;
            src.live.prepare (kSR);
            const auto noise = saw (180.0f, (int) kSR);
            src.live.push (noise.data(), (int) noise.size());
            synth::SpectralAnalyzer::fromVowel (synth::vowelAt (synth::vowelTable (synth::VoiceType::Female), 0.0f), (float) kSR * 0.5f, src.frozen);

            synth::SynthEngine engine (host.params, src);
            engine.prepare (kSR, 512);
            engine.handleMidi (juce::MidiMessage::noteOn (1, 60, 0.9f));

            const int n = 512, blocks = (int) (kSR * 0.6) / n;
            juce::AudioBuffer<float> buf (2 * kNumEngines, n);
            float energy = 0.0f; bool ok = true;
            for (int b = 0; b < blocks; ++b)
            {
                buf.clear();
                std::array<synth::StereoBus, kNumEngines> buses;
                for (int k = 0; k < kNumEngines; ++k) buses[(size_t) k] = { buf.getWritePointer (2 * k), buf.getWritePointer (2 * k + 1) };
                engine.render (buses, 0, n);
                ok = ok && finiteAndBounded (buf.getReadPointer (2 * (e - 1)), n, 20.0f);
                energy += rms (buf.getReadPointer (2 * (e - 1)), n);
            }
            expect (ok, "non-finite or exploding output");
            expectGreaterThan (energy / (float) blocks, 1.0e-4f);
            expect (engine.activeVoiceCount() > 0);
        }
    }
};

// ============================================================================ vocoder
struct VocoderTests : juce::UnitTest
{
    VocoderTests() : juce::UnitTest ("Vocoder", "VOCYRA") {}
    void runTest() override
    {
        for (int mode = 0; mode < 3; ++mode)
        {
            beginTest ("mode " + choices::vocoderModes()[mode]);
            TestHost host;
            host.set ("vc_on", 1.0f);
            host.set ("vc_mode", (float) mode);
            host.set ("vc_carrier", 2.0f);    // supersaw
            dsp::Vocoder v (host.params);
            v.prepare (kSR, 128);
            const auto mod = saw (150.0f, (int) kSR);
            float hz[1] { 220.0f }, gain[1] { 1.0f };
            dsp::Vocoder::CarrierInputs c; c.noteHz = hz; c.noteGain = gain; c.numNotes = 1;
            std::vector<float> l (128), r (128);
            float energy = 0.0f; bool ok = true;
            for (int pos = 0; pos + 128 <= (int) mod.size(); pos += 128)
            {
                std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f);
                v.process (mod.data() + pos, c, l.data(), r.data(), 128);
                ok = ok && finiteAndBounded (l.data(), 128) && finiteAndBounded (r.data(), 128);
                if (pos > (int) kSR / 2) energy += rms (l.data(), 128);
            }
            expect (ok);
            expectGreaterThan (energy, 1.0e-3f);
        }
        expectEquals (dsp::Vocoder::spectralLatency, 1024);
    }
};

// ============================================================================ sequencers & modulation
struct SequencerTests : juce::UnitTest
{
    SequencerTests() : juce::UnitTest ("Arpeggiator, phrase sequencer, modulation", "VOCYRA") {}

    static int countNoteOns (const juce::MidiBuffer& m)
    {
        int c = 0;
        for (const auto meta : m) if (meta.getMessage().isNoteOn()) ++c;
        return c;
    }

    void runTest() override
    {
        beginTest ("arpeggiator: 1/16 at 120 BPM free-running = 8 notes per second");
        {
            TestHost host;
            host.set ("ar_on", 1.0f); host.set ("ar_rate", 6.0f); host.set ("ar_sync", 0.0f); host.set ("ar_freeBpm", 120.0f);
            synth::SharedSources src;
            synth::SynthEngine engine (host.params, src); engine.prepare (kSR, 512);
            seq::Arpeggiator arp (host.params); arp.prepare (kSR);
            seq::BlockTime t; t.bpm = 120.0; t.ppqPerSample = 2.0 / kSR;
            int notes = 0;
            for (int b = 0; b < (int) kSR / 500; ++b)
            {
                juce::MidiBuffer m;
                if (b == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0); m.addEvent (juce::MidiMessage::noteOn (1, 64, 0.8f), 0); }
                arp.process (m, 500, t, engine);
                notes += countNoteOns (m);
            }
            expect (notes >= 7 && notes <= 9, "got " + juce::String (notes) + " notes");
        }

        beginTest ("phrase sequencer triggers notes while a key is held");
        {
            TestHost host;
            host.set ("ps_on", 1.0f); host.set ("ps_rate", 6.0f); host.set ("ps_sync", 0.0f);
            synth::SharedSources src;
            synth::SynthEngine engine (host.params, src); engine.prepare (kSR, 512);
            seq::PhraseSequencer ps (host.params); ps.prepare (kSR);
            seq::BlockTime t; t.bpm = 120.0; t.ppqPerSample = 2.0 / kSR;
            int notes = 0;
            for (int b = 0; b < (int) kSR / 500; ++b)
            {
                juce::MidiBuffer m;
                if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
                ps.process (m, 500, t, engine);
                notes += countNoteOns (m);
            }
            expectGreaterThan (notes, 3);
        }

        beginTest ("modulation matrix: LFO slot writes a bounded offset");
        {
            TestHost host;
            host.set ("mm3_on", 1.0f); host.set ("mm3_src", (float) ModSource::Lfo1); host.set ("mm3_dst", 4.0f);
            host.set ("mm3_amt", 100.0f); host.set ("lfo1_rate", 5.0f);
            seq::ModulationSystem mod (host.params); mod.prepare (kSR);
            seq::BlockTime t; t.bpm = 120.0;
            float maxAbs = 0.0f;
            for (int b = 0; b < 400; ++b)
            {
                mod.process (t, 128, {});
                maxAbs = juce::jmax (maxAbs, std::abs (mod.slotActivity[2].load()));
            }
            expectGreaterThan (maxAbs, 0.5f);
            expectLessOrEqual (maxAbs, 1.0001f);
        }
    }
};

// ============================================================================ note editor analysis & render
struct EditorTests : juce::UnitTest
{
    EditorTests() : juce::UnitTest ("Note editor analysis and rendering", "VOCYRA") {}
    void runTest() override
    {
        const int half = (int) kSR / 2;
        auto a1 = saw (220.0f, half), a2 = saw (329.63f, half);     // A3, E4
        std::vector<float> x;
        x.insert (x.end(), a1.begin(), a1.end());
        x.insert (x.end(), (size_t) (kSR * 0.1), 0.0f);             // short gap
        x.insert (x.end(), a2.begin(), a2.end());
        std::atomic<bool> cancel { false };

        beginTest ("segmentation finds two notes with the right pitches");
        const auto a = editor::AudioAnalysis::run (x.data(), (int) x.size(), kSR, cancel);
        expect (a.valid);
        expectEquals ((int) a.notes.size(), 2);
        if (a.notes.size() == 2)
        {
            expectWithinAbsoluteError (a.notes[0].origPitch, 57.0f, 0.3f);
            expectWithinAbsoluteError (a.notes[1].origPitch, 64.0f, 0.3f);
        }

        beginTest ("render applies a pitch edit and leaves the original untouched");
        if (a.notes.size() == 2)
        {
            auto notes = a.notes;
            notes[0].pitchOffset = 2.0f;                                 // A3 -> B3
            const auto original = x;
            juce::AudioBuffer<float> out;
            editor::OfflineRenderer::render (x.data(), (int) x.size(), a, notes, {}, out, cancel);
            expect (x == original);
            expect (finiteAndBounded (out.getReadPointer (0), out.getNumSamples(), 4.0f));
            const float d = detect (out.getReadPointer (0) + half / 4, half / 2);
            expectWithinAbsoluteError (d, 246.94f, 246.94f * 0.03f);
        }
    }
};

static ParamsTests     paramsTests;
static ScaleTests      scaleTests;
static PitchTests      pitchTests;
static FxTests         fxTests;
static SynthTests      synthTests;
static VocoderTests    vocoderTests;
static SequencerTests  sequencerTests;
static EditorTests     editorTests;

// Prints test messages to stdout on every platform (JUCE's default logs to the debugger on Windows)
struct ConsoleRunner : juce::UnitTestRunner
{
    void logMessage (const juce::String& message) override { std::cout << message << std::endl; }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("VOCYRA");
    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        if (const auto* r = runner.getResult (i)) failures += r->failures;
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
