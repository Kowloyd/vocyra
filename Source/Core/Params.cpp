#include "Params.h"

namespace vocyra
{
juce::StringArray choices::modSources()
{
    return { "None", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Env 1", "Env 2", "Velocity", "Mod Wheel", "Aftertouch",
             "Poly Aftertouch", "MPE Pressure", "MPE Slide", "MPE Pitch", "Random", "Step Seq", "Arpeggiator",
             "Phrase Seq", "Envelope Follower", "Pitch Follower", "Formant Follower",
             "Motion 1", "Motion 2", "Motion 3", "Motion 4", "XY Pad X", "XY Pad Y" };
}

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;
    using API = juce::AudioParameterInt;

    struct Builder
    {
        Layout& layout;

        void f (const juce::String& id, const juce::String& name, float lo, float hi, float def,
                const juce::String& label = {}, float centre = -1.0f, float step = 0.0f)
        {
            juce::NormalisableRange<float> r (lo, hi, step);
            if (centre > lo && centre < hi) r.setSkewForCentre (centre);
            layout.add (std::make_unique<APF> (juce::ParameterID { id, 1 }, name, r, def,
                                               juce::AudioParameterFloatAttributes().withLabel (label)));
        }
        void pct (const juce::String& id, const juce::String& name, float def)  { f (id, name, 0.0f, 100.0f, def, "%"); }
        void ms  (const juce::String& id, const juce::String& name, float lo, float hi, float def, float centre)
                                                                                 { f (id, name, lo, hi, def, "ms", centre); }
        void db  (const juce::String& id, const juce::String& name, float lo, float hi, float def) { f (id, name, lo, hi, def, "dB"); }
        void st  (const juce::String& id, const juce::String& name, float lo, float hi, float def) { f (id, name, lo, hi, def, "st"); }
        void b   (const juce::String& id, const juce::String& name, bool def)
        {
            layout.add (std::make_unique<APB> (juce::ParameterID { id, 1 }, name, def));
        }
        void c   (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
        {
            layout.add (std::make_unique<APC> (juce::ParameterID { id, 1 }, name, items, def));
        }
        void i   (const juce::String& id, const juce::String& name, int lo, int hi, int def)
        {
            layout.add (std::make_unique<API> (juce::ParameterID { id, 1 }, name, lo, hi, def));
        }
        void adsr (const juce::String& p, float a, float d, float s, float r)
        {
            ms (p + "attack",  "Attack",  0.0f, 10000.0f, a, 300.0f);
            ms (p + "decay",   "Decay",   1.0f, 10000.0f, d, 400.0f);
            pct (p + "sustain", "Sustain", s);
            ms (p + "release", "Release", 1.0f, 15000.0f, r, 600.0f);
        }
    };
}

Layout Params::createLayout()
{
    Layout layout;
    Builder B { layout };

    // ---------------------------------------------------------------- Global / performance
    B.b ("power", "Power", true);
    B.c ("mode", "Mode", choices::modes(), 0);
    B.c ("poly", "Polyphony", choices::polyphony(), 5);
    B.c ("voiceMode", "Voice Mode", choices::voiceModes(), 0);
    B.i ("unisonVoices", "Unison Voices", 2, 8, 4);
    B.f ("unisonDetune", "Unison Detune", 0.0f, 100.0f, 18.0f, "ct");
    B.ms ("glide", "Glide", 0.0f, 3000.0f, 80.0f, 250.0f);
    B.b ("legato", "Legato", false);
    B.i ("bendRange", "Pitch Bend Range", 1, 48, 2);
    B.b ("mpe", "MPE", false);
    B.c ("cpu", "CPU Budget", choices::cpuBudget(), 1);
    B.c ("vowelSet", "Vowel Set", choices::vowelSets(), 0);
    B.f ("vowel", "Vowel Position", 0.0f, 1.0f, 0.5f);
    B.f ("xyX", "XY Pad X", 0.0f, 1.0f, 0.5f);
    B.f ("xyY", "XY Pad Y", 0.0f, 1.0f, 0.5f);
    B.st ("sy_pitch", "Synth Pitch", -24.0f, 24.0f, 0.0f);
    B.st ("sy_formant", "Synth Formant", -12.0f, 12.0f, 0.0f);
    B.f ("sy_pan", "Synth Pan", -1.0f, 1.0f, 0.0f);
    B.f ("sy_cutoff", "Synth Filter", 40.0f, 20000.0f, 20000.0f, "Hz", 1200.0f);
    B.pct ("sy_reso", "Synth Resonance", 10.0f);
    B.b ("morphOn", "Vocal Morph", false);
    B.f ("morph", "Morph Position", 0.0f, 3.0f, 0.0f);

    // ---------------------------------------------------------------- Voice processor
    B.b ("vp_on", "Voice On", true);
    B.c ("vp_key", "Key", choices::keys(), 9);
    B.c ("vp_scale", "Scale", choices::scaleTypes(), 1);
    B.i ("vp_customMask", "Custom Scale", 0, 4095, 4095);
    B.c ("vp_correction", "Correction", choices::correction(), 0);
    B.pct ("vp_strength", "Strength", 75.0f);
    B.ms ("vp_retune", "Retune", 0.0f, 400.0f, 30.0f, 60.0f);
    B.pct ("vp_humanize", "Humanize", 42.0f);
    B.pct ("vp_drift", "Drift Correction", 30.0f);
    B.ms ("vp_transition", "Transition", 0.0f, 300.0f, 40.0f, 80.0f);
    B.st ("vp_shift", "Pitch Shift", -24.0f, 24.0f, 0.0f);
    B.f ("vp_fine", "Fine Pitch", -100.0f, 100.0f, 0.0f, "ct");
    B.st ("vp_formant", "Formant Shift", -12.0f, 12.0f, 2.0f);
    B.pct ("vp_preserve", "Formant Preserve", 72.0f);
    B.pct ("vp_throat", "Throat", 40.0f);
    B.f ("vp_size", "Size", 50.0f, 200.0f, 110.0f, "%", 100.0f);
    B.f ("vp_vibRate", "Vibrato Rate", 0.1f, 12.0f, 5.8f, "Hz", 5.0f);
    B.pct ("vp_vibDepth", "Vibrato Depth", 28.0f);
    B.ms ("vp_vibDelay", "Vibrato Delay", 0.0f, 2000.0f, 250.0f, 400.0f);
    B.pct ("vp_vibVar", "Vibrato Variation", 20.0f);
    B.pct ("vp_breath", "Breath", 10.0f);
    B.db ("vp_bright", "Brightness", -12.0f, 12.0f, 0.0f);
    B.pct ("vp_reso", "Resonance", 20.0f);
    B.b ("vp_compOn", "Compressor", true);
    B.db ("vp_compThresh", "Comp Threshold", -60.0f, 0.0f, -18.0f);
    B.f ("vp_compRatio", "Comp Ratio", 1.0f, 20.0f, 3.0f, ":1", 4.0f);
    B.b ("vp_gateOn", "Gate", false);
    B.db ("vp_gateThresh", "Gate Threshold", -90.0f, 0.0f, -55.0f);
    B.f ("vp_gateRatio", "Expander Ratio", 1.0f, 20.0f, 4.0f, ":1", 4.0f);
    B.b ("vp_deessOn", "De-esser", true);
    B.pct ("vp_deess", "De-ess Amount", 35.0f);
    B.f ("vp_transient", "Transient", -100.0f, 100.0f, 0.0f, "%");
    B.pct ("vp_sat", "Saturation", 0.0f);
    B.pct ("vp_mix", "Voice Mix", 100.0f);

    // ---------------------------------------------------------------- Vocoder
    B.b ("vc_on", "Vocoder On", false);
    B.c ("vc_mode", "Vocoder Mode", choices::vocoderModes(), 0);
    B.c ("vc_bands", "Bands", choices::bandCounts(), 2);
    B.f ("vc_low", "Low Freq", 40.0f, 1000.0f, 100.0f, "Hz", 200.0f);
    B.f ("vc_high", "High Freq", 2000.0f, 18000.0f, 10000.0f, "Hz", 7000.0f);
    B.db ("vc_emph", "Band Emphasis", -12.0f, 12.0f, 3.0f);
    B.pct ("vc_formEmph", "Formant Emphasis", 30.0f);
    B.ms ("vc_attack", "Attack", 0.1f, 200.0f, 4.0f, 10.0f);
    B.ms ("vc_release", "Release", 1.0f, 1000.0f, 60.0f, 100.0f);
    B.db ("vc_sens", "Sensitivity", -24.0f, 24.0f, 0.0f);
    B.db ("vc_gate", "Gate", -90.0f, -20.0f, -70.0f);
    B.pct ("vc_smooth", "Spectral Smoothing", 20.0f);
    B.c ("vc_carrier", "Carrier", choices::carriers(), 2);
    B.db ("vc_carLevel", "Carrier Level", -48.0f, 12.0f, 0.0f);
    B.db ("vc_modLevel", "Modulator Level", -48.0f, 12.0f, 0.0f);
    B.pct ("vc_unvoiced", "Sibilance", 30.0f);
    B.pct ("vc_mix", "Vocoder Mix", 100.0f);
    B.pct ("vc_width", "Vocoder Width", 60.0f);

    // ---------------------------------------------------------------- Vocal synth engines
    for (int e = 1; e <= kNumEngines; ++e)
    {
        const juce::String p = "e" + juce::String (e) + "_";
        B.b (p + "on", "Engine " + juce::String (e) + " On", e == 1);
        B.db (p + "level", "Level", -60.0f, 6.0f, -6.0f);
        B.f (p + "pan", "Pan", -1.0f, 1.0f, 0.0f);
        B.adsr (p, e == 2 ? 400.0f : 15.0f, 300.0f, 80.0f, e == 2 ? 1200.0f : 350.0f);
        B.i (p + "octave", "Octave", -3, 3, 0);
        B.st (p + "semi", "Semitone", -12.0f, 12.0f, 0.0f);
        B.f (p + "fine", "Fine", -100.0f, 100.0f, 0.0f, "ct");
        B.st (p + "formant", "Formant", -12.0f, 12.0f, 0.0f);
        B.pct (p + "width", "Width", 50.0f);
        B.pct (p + "send", "FX Send", 0.0f);
    }
    // Formant synth
    B.f ("e1_vowel", "Vowel", 0.0f, 4.0f, 0.0f);
    B.b ("e1_followVowel", "Follow Global Vowel", true);
    B.f ("e1_bw", "Bandwidth", 0.25f, 4.0f, 1.0f, "x", 1.0f);
    B.pct ("e1_reso", "Resonance", 50.0f);
    B.db ("e1_tilt", "Spectral Tilt", -12.0f, 12.0f, 0.0f);
    B.pct ("e1_character", "Character", 35.0f);
    B.c ("e1_type", "Voice Type", choices::voiceTypes(), 1);
    B.pct ("e1_breath", "Breath", 8.0f);
    // Choir
    B.i ("e2_size", "Choir Size", 2, 12, 6);
    B.f ("e2_gender", "Male/Female", 0.0f, 1.0f, 0.5f);
    B.pct ("e2_spread", "Voice Spread", 70.0f);
    B.f ("e2_pitchVar", "Pitch Variation", 0.0f, 50.0f, 8.0f, "ct");
    B.pct ("e2_formVar", "Formant Variation", 25.0f);
    B.f ("e2_detune", "Detune", 0.0f, 50.0f, 10.0f, "ct");
    B.pct ("e2_humanize", "Humanize", 40.0f);
    B.pct ("e2_density", "Ensemble Density", 60.0f);
    B.f ("e2_vowel", "Choir Vowel", 0.0f, 4.0f, 0.0f);
    // Granular
    B.c ("e3_source", "Grain Source", choices::grainSources(), 0);
    B.ms ("e3_size", "Grain Size", 5.0f, 1000.0f, 80.0f, 100.0f);
    B.f ("e3_density", "Grain Density", 1.0f, 200.0f, 30.0f, "Hz", 30.0f);
    B.f ("e3_pos", "Grain Position", 0.0f, 1.0f, 0.3f);
    B.pct ("e3_posRand", "Position Random", 10.0f);
    B.st ("e3_pitchRand", "Pitch Random", 0.0f, 24.0f, 0.0f);
    B.pct ("e3_env", "Grain Envelope", 50.0f);
    B.pct ("e3_reverse", "Reverse", 0.0f);
    B.b ("e3_freeze", "Freeze", false);
    B.pct ("e3_texture", "Texture", 30.0f);
    B.b ("e3_preserve", "Formant Preserve", true);
    B.pct ("e3_spread", "Stereo Spread", 60.0f);
    B.i ("e3_root", "Root Note", 24, 96, 60);
    // Spectral
    B.c ("e4_source", "Spectral Source", choices::spectralSources(), 0);
    B.b ("e4_freeze", "Voice Freeze", false);
    B.st ("e4_shift", "Spectral Shift", -24.0f, 24.0f, 0.0f);
    B.pct ("e4_blur", "Spectral Blur", 30.0f);
    B.f ("e4_morph", "Spectral Morph", 0.0f, 1.0f, 0.0f);
    B.f ("e4_lowCut", "Spectral Low Cut", 20.0f, 2000.0f, 60.0f, "Hz", 200.0f);
    B.f ("e4_highCut", "Spectral High Cut", 1000.0f, 20000.0f, 16000.0f, "Hz", 6000.0f);
    B.pct ("e4_harmonic", "Harmonic Enhance", 20.0f);
    B.f ("e4_inharm", "Inharmonicity", -100.0f, 100.0f, 0.0f, "%");
    B.pct ("e4_motion", "Spectral Motion", 20.0f);
    B.b ("e4_preserve", "Formant Preserve", true);
    B.pct ("e4_texture", "Texture", 30.0f);

    // ---------------------------------------------------------------- Harmony
    B.b ("hm_on", "Harmony On", false);
    B.c ("hm_mode", "Harmony Mode", choices::harmonyModes(), 1);
    B.b ("hm_voiceLead", "Voice Leading", true);
    B.c ("hm_chord", "Chord", choices::chords(), 1);
    B.c ("hm_chordRoot", "Chord Root", choices::keys(), 9);
    B.pct ("hm_mix", "Harmony Mix", 70.0f);
    B.st ("hm_formant", "Harmony Formant", -12.0f, 12.0f, 0.0f);
    static const int defIntervals[] { 3, 5, -4, 7, -7, 2, 9, -2 };   // in scale steps for Scale mode / semis for Fixed
    for (int v = 1; v <= kNumHarmonyVoices; ++v)
    {
        const juce::String p = "h" + juce::String (v) + "_";
        B.b (p + "on", "Harmony " + juce::String (v) + " On", v <= 2);
        B.i (p + "interval", "Interval", -24, 24, defIntervals[v - 1]);
        B.f (p + "fine", "Fine", -50.0f, 50.0f, 0.0f, "ct");
        B.st (p + "formant", "Formant", -12.0f, 12.0f, 0.0f);
        B.db (p + "level", "Level", -60.0f, 6.0f, -6.0f);
        B.f (p + "pan", "Pan", -1.0f, 1.0f, (v % 2 == 0 ? 1.0f : -1.0f) * 0.15f * (float) ((v + 1) / 2));
        B.ms (p + "delay", "Delay", 0.0f, 250.0f, 8.0f * (float) v, 40.0f);
        B.pct (p + "humanize", "Humanize", 30.0f);
        B.pct (p + "vibrato", "Vibrato", 15.0f);
        B.adsr (p, 20.0f, 100.0f, 100.0f, 150.0f);
        B.pct (p + "send", "FX Send", 30.0f);
    }

    // ---------------------------------------------------------------- Arpeggiator
    B.b ("ar_on", "Arp On", false);
    B.c ("ar_mode", "Arp Mode", choices::arpModes(), 0);
    B.c ("ar_rate", "Arp Rate", choices::rates(), 6);
    B.pct ("ar_swing", "Swing", 0.0f);
    B.f ("ar_gate", "Gate", 5.0f, 200.0f, 75.0f, "%");
    B.i ("ar_octaves", "Octaves", 1, 4, 1);
    B.ms ("ar_length", "Note Length", 0.0f, 2000.0f, 0.0f, 200.0f);
    B.i ("ar_velocity", "Velocity", 0, 127, 0);
    B.pct ("ar_accent", "Accent", 30.0f);
    B.pct ("ar_prob", "Probability", 100.0f);
    B.pct ("ar_humanize", "Humanize", 0.0f);
    B.i ("ar_steps", "Steps", 1, kMaxSteps, 16);
    B.b ("ar_hold", "Hold", false);
    B.b ("ar_latch", "Latch", false);
    B.b ("ar_retrig", "Retrigger", true);
    B.b ("ar_sync", "DAW Sync", true);
    B.f ("ar_freeBpm", "Free Tempo", 40.0f, 300.0f, 120.0f, "BPM");
    B.b ("ar_midiOut", "MIDI Out", false);

    // ---------------------------------------------------------------- Phrase sequencer
    B.b ("ps_on", "Phrase On", false);
    B.i ("ps_steps", "Steps", 1, kMaxSteps, 16);
    B.c ("ps_rate", "Phrase Rate", choices::rates(), 6);
    B.pct ("ps_swing", "Swing", 0.0f);
    B.i ("ps_transpose", "Transpose", -24, 24, 0);
    B.b ("ps_hold", "Hold", false);
    B.b ("ps_retrig", "Retrigger", true);
    B.pct ("ps_variation", "Variation", 0.0f);
    B.b ("ps_reverse", "Reverse", false);
    B.b ("ps_sync", "DAW Sync", true);
    B.b ("ps_midiTrig", "MIDI Trigger", true);
    B.ms ("ps_vowelTime", "Vowel Transition", 0.0f, 500.0f, 60.0f, 80.0f);
    B.b ("ps_vowelSmooth", "Smooth Vowels", true);
    B.pct ("ps_consonant", "Consonant", 70.0f);
    B.pct ("ps_vowelLen", "Vowel Length", 80.0f);
    B.pct ("ps_syllLen", "Syllable Length", 90.0f);
    B.pct ("ps_artic", "Articulation", 50.0f);
    B.pct ("ps_humanize", "Humanize", 10.0f);
    B.f ("ps_timing", "Timing Offset", -50.0f, 50.0f, 0.0f, "ms");

    // ---------------------------------------------------------------- Effects
    B.c ("fx_routing", "FX Routing", choices::fxRouting(), 0);
    static const int defFx[] { 1, 6, 9, 20, 16, 0, 0, 0 };
    for (int s = 1; s <= kNumFxSlots; ++s)
    {
        const juce::String p = "fx" + juce::String (s) + "_";
        B.c (p + "type", "FX " + juce::String (s) + " Type", choices::fxTypes(), defFx[s - 1]);
        B.b (p + "on", "FX " + juce::String (s) + " On", defFx[s - 1] != 0 && s != 3);   // chorus is loaded but off
        // musical defaults for the default chain (comp -> EQ -> chorus -> delay -> hall)
        static const float defP[8][4] { { 70, 15, 10, 20 }, { 52, 50, 56, 60 }, { 40, 35, 40, 70 }, { 62, 30, 45, 0 },
                                        { 55, 45, 70, 15 }, { 50, 50, 50, 50 }, { 50, 50, 50, 50 }, { 50, 50, 50, 50 } };
        B.pct (p + "p1", "FX " + juce::String (s) + " A", defP[s - 1][0]);
        B.pct (p + "p2", "FX " + juce::String (s) + " B", defP[s - 1][1]);
        B.pct (p + "p3", "FX " + juce::String (s) + " C", defP[s - 1][2]);
        B.pct (p + "p4", "FX " + juce::String (s) + " D", defP[s - 1][3]);
        B.pct (p + "mix", "FX " + juce::String (s) + " Mix", defFx[s - 1] >= 15 ? 25.0f : 100.0f);
    }

    // ---------------------------------------------------------------- Modulation
    for (int l = 1; l <= kNumLfos; ++l)
    {
        const juce::String p = "lfo" + juce::String (l) + "_";
        B.f (p + "rate", "LFO " + juce::String (l) + " Rate", 0.01f, 40.0f, 0.5f * (float) l, "Hz", 2.0f);
        B.c (p + "shape", "LFO " + juce::String (l) + " Shape", choices::lfoShapes(), 0);
        B.b (p + "sync", "LFO " + juce::String (l) + " Sync", false);
        B.c (p + "syncRate", "LFO " + juce::String (l) + " Sync Rate", choices::rates(), 2);
    }
    for (int e = 1; e <= kNumModEnvs; ++e)
        B.adsr ("menv" + juce::String (e) + "_", 10.0f, 400.0f, 50.0f, 400.0f);
    B.f ("rnd_rate", "Random Rate", 0.05f, 40.0f, 2.0f, "Hz", 2.0f);
    B.pct ("rnd_smooth", "Random Smooth", 50.0f);
    B.c ("mstep_rate", "Step Seq Rate", choices::rates(), 6);
    B.i ("mstep_len", "Step Seq Length", 1, 16, 16);

    const auto srcNames = choices::modSources();
    const auto dstNames = modDestinationNames();
    for (int m = 1; m <= kNumModSlots; ++m)
    {
        const juce::String p = "mm" + juce::String (m) + "_";
        const juce::String n = "Mod " + juce::String (m) + " ";
        // defaults: 1 Mod Wheel -> Vowel, 31 XY X -> Vowel, 32 XY Y -> Formant (slot 2 prepared: LFO 1 -> Fine Pitch, off)
        const bool on = m == 1 || m >= 31;
        const int src = m == 1 ? (int) ModSource::ModWheel : m == 2 ? (int) ModSource::Lfo1
                      : m == 31 ? (int) ModSource::XyX : m == 32 ? (int) ModSource::XyY : 0;
        const int dst = m == 1 ? 4 : m == 2 ? 2 : m == 31 ? 4 : m == 32 ? 3 : 0;
        const float amt = m == 1 ? 25.0f : m == 2 ? 8.0f : m == 31 ? 50.0f : m == 32 ? 30.0f : 0.0f;
        B.b (p + "on", n + "On", on);
        B.c (p + "src", n + "Source", srcNames, src);
        B.c (p + "dst", n + "Destination", dstNames, dst);
        B.f (p + "amt", n + "Amount", -100.0f, 100.0f, amt, "%");
        B.c (p + "pol", n + "Polarity", choices::polarity(), m == 1 ? 0 : 1);   // unipolar for the wheel, bipolar for XY (centre = no offset)
        B.c (p + "curve", n + "Curve", choices::curves(), 0);
    }

    // ---------------------------------------------------------------- Vocal motion
    B.b ("mo_on", "Vocal Motion", false);
    B.i ("mo_bars", "Motion Length", 1, 16, 2);
    B.b ("mo_sync", "Motion Sync", true);
    B.pct ("mo_formant", "Motion Formant", 40.0f);
    B.pct ("mo_vibrato", "Motion Vibrato", 30.0f);
    B.pct ("mo_pitch", "Motion Pitch", 10.0f);
    B.pct ("mo_artic", "Motion Articulation", 20.0f);
    B.pct ("mo_stereo", "Motion Stereo", 30.0f);
    B.pct ("mo_breath", "Motion Breath", 20.0f);
    B.pct ("mo_dyn", "Motion Dynamics", 20.0f);

    // ---------------------------------------------------------------- Mixer
    B.c ("mx_routing", "Routing", choices::mixRouting(), 0);
    const auto chIds = choices::mixChannelIds();
    const auto chNames = choices::mixChannelNames();
    for (int c = 0; c < kNumMixChannels; ++c)
    {
        const juce::String p = "mx_" + chIds[c] + "_";
        const juce::String n = chNames[c] + " ";
        B.db (p + "level", n + "Level", -60.0f, 6.0f, chIds[c] == "dry" ? -60.0f : 0.0f);
        B.f (p + "pan", n + "Pan", -1.0f, 1.0f, 0.0f);
        B.b (p + "mute", n + "Mute", false);
        B.b (p + "solo", n + "Solo", false);
        B.b (p + "phase", n + "Phase Invert", false);
        B.pct (p + "send", n + "FX Send", 100.0f);
        B.c (p + "out", n + "Output", choices::outputs(), 0);
    }
    B.pct ("mx_drywet", "Dry/Wet", 100.0f);

    // ---------------------------------------------------------------- Note editor
    B.c ("ed_playback", "Editor Playback", choices::editorPlayback(), 0);
    B.pct ("ed_timeStrength", "Timing Strength", 100.0f);

    // ---------------------------------------------------------------- Master
    B.db ("master", "Master", -60.0f, 6.0f, 0.0f);
    B.b ("master_limit", "Master Limiter", true);
    B.f ("master_width", "Stereo Width", 0.0f, 200.0f, 100.0f, "%");

    return layout;
}

const juce::StringArray& Params::modDestinationIds()
{
    static const juce::StringArray ids {
        "none", "sy_pitch", "vp_fine", "sy_formant", "vowel", "e1_reso", "e3_pos", "e3_density",
        "e4_shift", "e4_blur", "e4_morph", "sy_cutoff", "vp_vibDepth", "master_width", "sy_pan",
        "fx1_mix", "fx1_p1", "fx2_mix", "fx2_p1", "fx3_mix", "fx3_p1", "fx4_mix", "fx4_p1",
        "hm_mix", "hm_formant", "e1_level", "e2_level", "e3_level", "e4_level", "morph",
        "vc_mix", "vc_formEmph", "vp_formant", "vp_shift", "e2_spread", "e3_size", "vp_breath",
        "ps_artic", "ps_consonant", "master"
    };
    return ids;
}

juce::StringArray Params::modDestinationNames()
{
    return { "None", "Pitch", "Fine Pitch", "Formant", "Vowel", "Resonance", "Grain Position", "Grain Density",
             "Spectral Shift", "Spectral Blur", "Spectral Morph", "Filter", "Vibrato", "Stereo Width", "Pan",
             "FX1 Mix", "FX1 Param", "FX2 Mix", "FX2 Param", "FX3 Mix", "FX3 Param", "FX4 Mix", "FX4 Param",
             "Harmony Mix", "Harmony Formant", "Formant Level", "Choir Level", "Granular Level", "Spectral Level", "Vocal Morph",
             "Vocoder Mix", "Vocoder Formant", "Voice Formant", "Voice Pitch", "Choir Spread", "Grain Size", "Breath",
             "Articulation", "Consonant", "Dynamics" };
}

void Params::bind (juce::AudioProcessorValueTreeState& state)
{
    handles.clear();
    const auto& destIds = modDestinationIds();
    modOffsets.assign ((size_t) destIds.size(), 0.0f);

    for (auto* p : state.processor.getParameters())
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            Handle hd;
            hd.param = rp;
            hd.raw = state.getRawParameterValue (rp->getParameterID());
            hd.modIndex = destIds.indexOf (rp->getParameterID());
            if (hd.modIndex == 0) hd.modIndex = -1;
            handles[rp->getParameterID()] = hd;
        }
    }
    dummy.raw = &dummyValue;
}

const Params::Handle& Params::h (const juce::String& id) const
{
    auto it = handles.find (id);
    jassert (it != handles.end());   // unknown parameter id
    return it != handles.end() ? it->second : dummy;
}
}
