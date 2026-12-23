#pragma once

#include "Core/Params.h"
#include "Core/MidiLearn.h"
#include "DSP/VoiceProcessor.h"
#include "DSP/HarmonyEngine.h"
#include "DSP/Vocoder.h"
#include "DSP/Effects.h"
#include "Synth/SynthEngine.h"
#include "Sequencing/Arpeggiator.h"
#include "Sequencing/PhraseSequencer.h"
#include "Sequencing/Modulation.h"
#include "Editor/NoteEditorModel.h"
#include "Presets/PresetManager.h"

namespace vocyra
{
class VocyraProcessor : public juce::AudioProcessor,
                        private juce::AsyncUpdater,
                        private juce::Timer
{
public:
    VocyraProcessor();
    ~VocyraProcessor() override;

    // ------------------------------------------------------------ AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VOCYRA"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return juce::jmax (1, (int) factoryPresets().size()); }
    int getCurrentProgram() override { return presets ? presets->currentIndex() : 0; }
    void setCurrentProgram (int index) override { pendingProgram.store (index); triggerAsyncUpdate(); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ------------------------------------------------------------ public API for the GUI
    juce::AudioProcessorValueTreeState apvts;
    Params params { apvts };
    MidiLearn midiLearn { apvts };
    std::unique_ptr<PresetManager> presets;
    editor::NoteEditorModel noteEditor;

    seq::Arpeggiator     arp { params };
    seq::PhraseSequencer phrase { params };
    seq::ModulationSystem modulation { params };
    dsp::VoiceProcessor  voice { params };
    dsp::HarmonyEngine   harmony { params, voice };
    synth::SharedSources sources;
    synth::SynthEngine   synthEngine { params, sources };

    bool loadSample (const juce::File& f);
    bool loadImpulse (int fxSlot, const juce::File& f);
    juce::String sampleName() const;
    void captureVoiceFreeze() noexcept { freezeRequest.store (true); }
    void requestAudition() noexcept { auditionRequest.store (true); }   // preset preview: short A-minor chord

    struct Meter { std::atomic<float> peakL { 0 }, peakR { 0 }, rmsL { 0 }, rmsR { 0 }; };
    Meter meter;
    std::atomic<int> activeVoices { 0 }, effectivePoly { 16 };
    std::atomic<float> uiScale { 1.0f };
    std::atomic<double> hostBpm { 120.0 };

    juce::ValueTree getFullState();
    void applyFullState (const juce::ValueTree& state);
    void resetToInit();

private:
    void handleAsyncUpdate() override;
    void timerCallback() override;
    seq::BlockTime readPlayHead (int numSamples);
    void processChunk (juce::AudioBuffer<float>& io, int start, int n, juce::MidiBuffer& midi, const seq::BlockTime& t, int mode);
    void updateSpectralSources (int n) noexcept;
    void mixAndOutput (juce::AudioBuffer<float>& io, int start, int n, int mode);

    double sr = 44100.0;
    int maxBlock = 512;
    int currentLatency = 0, baseLatency = 0, extraLatency = 0, lastMode = -1;
    double editorHostSeconds = 0.0;

    dsp::Vocoder vocoder { params };
    dsp::FxRack  fx { params };
    synth::SpectralAnalyzer spectral;

    // Held notes for MIDI-driven modules outside the synth (vocoder carrier in Process mode, harmony MIDI mode)
    struct HeldNote { int note; float vel; };
    std::vector<HeldNote> held;

    // scratch buffers (allocated in prepareToPlay)
    juce::AudioBuffer<float> scratch;   // channels: see processor.cpp
    std::vector<float> monoIn, vpOut, editorPlay, specFrame;
    std::array<dsp::DelayLine, 2 * kNumEngines + 2> latencyDelay;   // engine buses + dry input
    // Spectral-vocoder compensation: every non-vocoder path is delayed by the vocoder's STFT latency
    // vp mono, harmony L/R, harmony send L/R, 4 engines L/R, dry L/R
    std::array<dsp::DelayLine, 15> compDelay;
    void applyCompensation (int n) noexcept;
    std::array<std::array<dsp::SVF, 2>, kNumEngines> busFilter;
    float masterGainSm = 1.0f, limiterGain = 1.0f;
    dsp::Smoother meterSmoothL, meterSmoothR;
    int spectralCounter = 0;
    bool lastE4Freeze = false;
    float lastVowelForSpectrum = -1.0f;
    std::atomic<bool> freezeRequest { false }, auditionRequest { false };
    int auditionLeft = 0;
    std::atomic<int> pendingProgram { -1 };
    juce::MidiBuffer generated;
    juce::String samplePath;
    std::array<juce::String, kNumFxSlots> irPaths;

    struct MixH { const Params::Handle *level, *pan, *mute, *solo, *phase, *send, *out; };
    std::array<MixH, kNumMixChannels> mixH {};
    std::array<const Params::Handle*, kNumEngines> engineSend {};
    const Params::Handle *hMode, *hPower, *hRouting, *hDryWet, *hMaster, *hLimit, *hWidth, *hCutoff, *hReso, *hEdPlayback,
                         *hE3Freeze, *hE4Freeze, *hE4Source, *hE3Pos, *hVowel, *hVowelSet, *hArMidiOut, *hVcOn, *hE1Type;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocyraProcessor)
};
}
