#include "PresetManager.h"

// Factory bank. Every preset is a deliberate sound design: values are applied on top
// of the Init state (parameter defaults). Choice parameters use their index, booleans 0/1.
//
// This first bank holds 64 curated presets across the eight categories of the spec.
// The format and browser scale to the ~500-preset target; the remaining presets are
// sound-design work, not code, and must not be filled with duplicates.

namespace vocyra
{
juce::StringArray presetCategories()
{
    return { "Vocal Processor", "Auto-Tune & Pitch FX", "Vocoder", "Vocal Synth", "Choir & Harmony",
             "Cinematic", "Experimental", "Arpeggiator & Phrases" };
}

const std::vector<FactoryPreset>& factoryPresets()
{
    // Mode: 0 Process, 1 Synth, 2 Hybrid. Correction: 0 Natural 1 Soft 2 Hard 3 Robotic 4 Manual.
    // FX types: 1 Comp 6 PEQ 9 Chorus 12 Ensemble 15 Room 16 Hall 17 Plate 18 Shimmer 20 Stereo Dly 21 PingPong 22 Tape ...
    static const std::vector<FactoryPreset> bank {
        // ------------------------------------------------------------------ Cinematic (the reference GUI preset first)
        { "Cinematic Choir Motion", "Cinematic", {
            { "mode", 2 }, { "vp_key", 9 }, { "vp_scale", 1 }, { "vp_correction", 0 }, { "vp_strength", 75 }, { "vp_retune", 30 },
            { "vp_humanize", 42 }, { "vp_formant", 2 }, { "vp_preserve", 72 }, { "vp_throat", 40 }, { "vp_size", 110 },
            { "vp_vibRate", 5.8f }, { "vp_vibDepth", 28 }, { "e1_on", 1 }, { "e2_on", 1 }, { "e2_size", 8 }, { "e2_spread", 80 },
            { "e2_level", -4 }, { "e1_level", -8 }, { "vowelSet", 0 }, { "mo_on", 1 }, { "mo_bars", 4 }, { "glide", 120 },
            { "fx4_type", 16 }, { "fx4_mix", 35 }, { "fx5_type", 18 }, { "fx5_on", 1 }, { "fx5_mix", 20 }, { "fx_routing", 2 } } },
        { "Hall of Voices", "Cinematic", {
            { "mode", 1 }, { "e1_on", 0 }, { "e2_on", 1 }, { "e2_size", 12 }, { "e2_gender", 0.35f }, { "e2_attack", 900 },
            { "e2_release", 3500 }, { "e2_spread", 95 }, { "e2_humanize", 60 }, { "fx4_type", 16 }, { "fx4_p1", 85 }, { "fx4_mix", 45 } } },
        { "Frozen Cathedral", "Cinematic", {
            { "mode", 2 }, { "e4_on", 1 }, { "e1_on", 0 }, { "e4_source", 0 }, { "e4_blur", 70 }, { "e4_motion", 45 },
            { "e4_attack", 1500 }, { "e4_release", 6000 }, { "fx4_type", 18 }, { "fx4_mix", 40 }, { "fx4_p2", 60 } } },
        { "Distant Requiem", "Cinematic", {
            { "mode", 1 }, { "e2_on", 1 }, { "e1_on", 0 }, { "e2_vowel", 3 }, { "e2_gender", 0.2f }, { "e2_size", 10 },
            { "sy_cutoff", 3500 }, { "e2_attack", 1200 }, { "fx4_type", 16 }, { "fx4_mix", 55 }, { "fx3_type", 22 }, { "fx3_mix", 25 } } },
        { "Epic Unison Pad", "Cinematic", {
            { "mode", 1 }, { "voiceMode", 2 }, { "unisonVoices", 6 }, { "unisonDetune", 22 }, { "e1_on", 1 }, { "e1_vowel", 0 },
            { "e1_attack", 600 }, { "e1_release", 2500 }, { "e1_type", 3 }, { "fx4_type", 16 }, { "fx4_mix", 40 } } },
        { "Breathing Strings of Air", "Cinematic", {
            { "mode", 1 }, { "e3_on", 1 }, { "e1_on", 0 }, { "e3_source", 1 }, { "e3_size", 220 }, { "e3_density", 40 },
            { "e3_spread", 90 }, { "e3_attack", 800 }, { "e3_release", 3000 }, { "fx4_type", 17 }, { "fx4_mix", 40 } } },
        { "Trailer Voices Rise", "Cinematic", {
            { "mode", 2 }, { "hm_on", 1 }, { "hm_mode", 1 }, { "h1_on", 1 }, { "h2_on", 1 }, { "h3_on", 1 }, { "h3_interval", 7 },
            { "h4_on", 1 }, { "h4_interval", -7 }, { "mm3_on", 1 }, { "mm3_src", 5 }, { "mm3_dst", 11 }, { "mm3_amt", 60 },
            { "e2_on", 1 }, { "fx4_type", 16 }, { "fx4_mix", 40 } } },
        { "Nocturne Formants", "Cinematic", {
            { "mode", 1 }, { "e1_on", 1 }, { "e1_followVowel", 1 }, { "mm3_on", 1 }, { "mm3_src", 3 }, { "mm3_dst", 4 },
            { "mm3_amt", 70 }, { "lfo3_rate", 0.07f }, { "e1_attack", 900 }, { "e1_release", 4000 }, { "fx4_type", 16 }, { "fx4_mix", 45 } } },

        // ------------------------------------------------------------------ Vocal Processor
        { "Natural Lead Polish", "Vocal Processor", {
            { "mode", 0 }, { "vp_correction", 0 }, { "vp_strength", 55 }, { "vp_retune", 60 }, { "vp_humanize", 60 },
            { "vp_formant", 0 }, { "vp_vibDepth", 0 }, { "vp_compThresh", -20 }, { "vp_compRatio", 3 }, { "vp_deess", 40 } } },
        { "Radio Ready", "Vocal Processor", {
            { "mode", 0 }, { "vp_strength", 70 }, { "vp_retune", 35 }, { "vp_formant", 0 }, { "vp_vibDepth", 0 }, { "vp_bright", 4 },
            { "vp_reso", 45 }, { "vp_compThresh", -26 }, { "vp_compRatio", 5 }, { "vp_sat", 15 }, { "fx2_p3", 62 } } },
        { "Warm Intimate", "Vocal Processor", {
            { "mode", 0 }, { "vp_strength", 40 }, { "vp_retune", 90 }, { "vp_formant", -0.5f }, { "vp_vibDepth", 0 }, { "vp_throat", 65 },
            { "vp_bright", -2 }, { "vp_breath", 18 }, { "vp_compRatio", 2.5f }, { "fx4_type", 15 }, { "fx4_mix", 15 } } },
        { "Podcast Clean", "Vocal Processor", {
            { "mode", 0 }, { "vp_correction", 4 }, { "vp_formant", 0 }, { "vp_vibDepth", 0 }, { "vp_gateOn", 1 }, { "vp_gateThresh", -50 },
            { "vp_compThresh", -24 }, { "vp_compRatio", 4 }, { "vp_deess", 50 }, { "fx3_on", 0 }, { "fx4_on", 0 }, { "fx5_on", 0 } } },
        { "Airy Pop Double", "Vocal Processor", {
            { "mode", 0 }, { "vp_formant", 0 }, { "vp_vibDepth", 0 }, { "hm_on", 1 }, { "hm_mode", 0 }, { "h1_on", 1 }, { "h1_interval", 0 },
            { "h1_fine", -9 }, { "h1_pan", -0.7f }, { "h2_on", 1 }, { "h2_interval", 0 }, { "h2_fine", 9 }, { "h2_pan", 0.7f },
            { "h1_delay", 18 }, { "h2_delay", 27 }, { "hm_mix", 45 }, { "vp_bright", 3 } } },
        { "Gritty Rock Voice", "Vocal Processor", {
            { "mode", 0 }, { "vp_strength", 35 }, { "vp_formant", 0 }, { "vp_vibDepth", 0 }, { "vp_sat", 55 }, { "vp_transient", 30 },
            { "vp_compThresh", -22 }, { "vp_compRatio", 6 }, { "fx3_type", 24 }, { "fx3_p1", 40 }, { "fx3_mix", 60 } } },
        { "Deep Narrator", "Vocal Processor", {
            { "mode", 0 }, { "vp_correction", 4 }, { "vp_formant", -2.5f }, { "vp_size", 125 }, { "vp_throat", 70 }, { "vp_vibDepth", 0 },
            { "vp_compRatio", 3 }, { "fx4_type", 15 }, { "fx4_mix", 10 } } },
        { "Breathy Whisper Lift", "Vocal Processor", {
            { "mode", 0 }, { "vp_correction", 4 }, { "vp_formant", 1 }, { "vp_breath", 45 }, { "vp_bright", 5 }, { "vp_vibDepth", 0 },
            { "vp_deess", 20 }, { "fx4_type", 17 }, { "fx4_mix", 25 } } },

        // ------------------------------------------------------------------ Auto-Tune & Pitch FX
        { "Hard Tune Classic", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 2 }, { "vp_strength", 100 }, { "vp_retune", 0 }, { "vp_formant", 0 }, { "vp_vibDepth", 0 } } },
        { "Robot Pop", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 3 }, { "vp_scale", 0 }, { "vp_key", 0 }, { "vp_formant", 0 }, { "vp_vibDepth", 0 },
            { "fx3_type", 9 }, { "fx3_mix", 30 } } },
        { "Soft Glide Tune", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 1 }, { "vp_strength", 85 }, { "vp_retune", 45 }, { "vp_transition", 120 }, { "vp_formant", 0 } } },
        { "Chipmunk Up", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 4 }, { "vp_shift", 12 }, { "vp_formant", 0 }, { "vp_preserve", 0 }, { "vp_vibDepth", 0 } } },
        { "Octave Down Monster", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 4 }, { "vp_shift", -12 }, { "vp_formant", -4 }, { "vp_preserve", 100 }, { "vp_vibDepth", 0 },
            { "vp_sat", 30 } } },
        { "Gender Flip Up", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 0 }, { "vp_shift", 5 }, { "vp_formant", 3 }, { "vp_preserve", 100 }, { "vp_size", 88 } } },
        { "Gender Flip Down", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 0 }, { "vp_shift", -5 }, { "vp_formant", -3 }, { "vp_preserve", 100 }, { "vp_size", 115 } } },
        { "Opera Vibrato", "Auto-Tune & Pitch FX", {
            { "mode", 0 }, { "vp_correction", 0 }, { "vp_strength", 60 }, { "vp_vibRate", 5.4f }, { "vp_vibDepth", 65 },
            { "vp_vibDelay", 350 }, { "vp_vibVar", 30 }, { "fx4_type", 16 }, { "fx4_mix", 30 } } },

        // ------------------------------------------------------------------ Vocoder
        { "Classic Robot Choir", "Vocoder", {
            { "mode", 2 }, { "vc_on", 1 }, { "vc_mode", 0 }, { "vc_bands", 2 }, { "vc_carrier", 2 }, { "vp_on", 1 }, { "mx_vp_level", -60 },
            { "e1_on", 0 }, { "fx3_type", 12 }, { "fx3_mix", 40 } } },
        { "Spectral Silk", "Vocoder", {
            { "mode", 2 }, { "vc_on", 1 }, { "vc_mode", 1 }, { "vc_carrier", 1 }, { "vc_smooth", 40 }, { "mx_vp_level", -60 }, { "e1_on", 0 } } },
        { "Formant Talker", "Vocoder", {
            { "mode", 2 }, { "vc_on", 1 }, { "vc_mode", 2 }, { "vc_bands", 4 }, { "vc_carrier", 3 }, { "vc_formEmph", 70 }, { "mx_vp_level", -60 }, { "e1_on", 0 } } },
        { "Whisper Noise Vox", "Vocoder", {
            { "mode", 0 }, { "vc_on", 1 }, { "vc_carrier", 4 }, { "vc_bands", 3 }, { "vc_unvoiced", 60 }, { "mx_vp_level", -60 } } },
        { "Auto Robot (no MIDI)", "Vocoder", {
            { "mode", 0 }, { "vc_on", 1 }, { "vc_carrier", 0 }, { "vc_bands", 1 }, { "mx_vp_level", -60 }, { "vp_correction", 2 } } },
        { "Synth Choir Carrier", "Vocoder", {
            { "mode", 2 }, { "vc_on", 1 }, { "vc_carrier", 6 }, { "e2_on", 1 }, { "e1_on", 0 }, { "mx_e2_level", -60 }, { "mx_vp_level", -60 } } },
        { "64-Band Precision", "Vocoder", {
            { "mode", 2 }, { "vc_on", 1 }, { "vc_bands", 4 }, { "vc_attack", 1.5f }, { "vc_release", 25 }, { "vc_carrier", 2 },
            { "mx_vp_level", -60 }, { "e1_on", 0 } } },
        { "Lo-Fi 16 Band", "Vocoder", {
            { "mode", 2 }, { "vc_on", 1 }, { "vc_bands", 0 }, { "vc_carrier", 3 }, { "mx_vp_level", -60 }, { "e1_on", 0 },
            { "fx3_type", 26 }, { "fx3_p1", 55 }, { "fx3_mix", 70 } } },

        // ------------------------------------------------------------------ Vocal Synth
        { "Formant Lead Aah", "Vocal Synth", {
            { "mode", 1 }, { "e1_on", 1 }, { "e1_vowel", 0 }, { "e1_followVowel", 0 }, { "e1_type", 1 }, { "glide", 60 }, { "vp_vibDepth", 30 } } },
        { "Vowel Morph Pad", "Vocal Synth", {
            { "mode", 1 }, { "e1_on", 1 }, { "e1_attack", 500 }, { "e1_release", 2000 }, { "mm3_on", 1 }, { "mm3_src", 1 }, { "mm3_dst", 4 },
            { "mm3_amt", 100 }, { "mm3_pol", 0 }, { "lfo1_rate", 0.15f } } },
        { "Synthetic Throat Bass", "Vocal Synth", {
            { "mode", 1 }, { "voiceMode", 1 }, { "e1_on", 1 }, { "e1_octave", -2 }, { "e1_vowel", 3 }, { "e1_followVowel", 0 },
            { "e1_type", 3 }, { "e1_character", 70 }, { "legato", 1 }, { "glide", 40 } } },
        { "Granular Vox Cloud", "Vocal Synth", {
            { "mode", 1 }, { "e1_on", 0 }, { "e3_on", 1 }, { "e3_size", 140 }, { "e3_density", 55 }, { "e3_posRand", 30 },
            { "e3_attack", 400 }, { "e3_release", 2500 } } },
        { "Spectral Glass Voice", "Vocal Synth", {
            { "mode", 1 }, { "e1_on", 0 }, { "e4_on", 1 }, { "e4_source", 2 }, { "e4_harmonic", 70 }, { "e4_inharm", 25 } } },
        { "Four Engine Stack", "Vocal Synth", {
            { "mode", 1 }, { "e1_on", 1 }, { "e2_on", 1 }, { "e3_on", 1 }, { "e4_on", 1 }, { "e4_source", 2 }, { "cpu", 2 },
            { "e1_level", -10 }, { "e2_level", -8 }, { "e3_level", -12 }, { "e4_level", -12 } } },
        { "Morph Journey", "Vocal Synth", {
            { "mode", 1 }, { "morphOn", 1 }, { "e1_on", 1 }, { "e2_on", 1 }, { "e3_on", 1 }, { "e4_on", 1 }, { "e4_source", 2 },
            { "mm3_on", 1 }, { "mm3_src", 21 }, { "mm3_dst", 29 }, { "mm3_amt", 100 }, { "mm3_pol", 0 }, { "mo_on", 1 } } },
        { "Child Voice Lead", "Vocal Synth", {
            { "mode", 1 }, { "e1_on", 1 }, { "e1_type", 2 }, { "e1_followVowel", 0 }, { "e1_vowel", 2 }, { "vp_vibDepth", 20 } } },

        // ------------------------------------------------------------------ Choir & Harmony
        { "Thirds & Fifths", "Choir & Harmony", {
            { "mode", 0 }, { "hm_on", 1 }, { "hm_mode", 1 }, { "h1_on", 1 }, { "h1_interval", 2 }, { "h2_on", 1 }, { "h2_interval", 4 } } },
        { "Gospel Stack", "Choir & Harmony", {
            { "mode", 0 }, { "hm_on", 1 }, { "hm_mode", 2 }, { "hm_chord", 3 }, { "h1_on", 1 }, { "h1_interval", 1 }, { "h2_on", 1 },
            { "h2_interval", 2 }, { "h3_on", 1 }, { "h3_interval", -1 }, { "h4_on", 1 }, { "h4_interval", -2 }, { "fx4_type", 17 } } },
        { "MIDI Harmony Live", "Choir & Harmony", {
            { "mode", 0 }, { "hm_on", 1 }, { "hm_mode", 3 }, { "hm_voiceLead", 1 }, { "h1_on", 1 }, { "h2_on", 1 }, { "h3_on", 1 },
            { "h4_on", 1 }, { "hm_mix", 80 } } },
        { "Octave Choir", "Choir & Harmony", {
            { "mode", 0 }, { "hm_on", 1 }, { "hm_mode", 0 }, { "h1_on", 1 }, { "h1_interval", 12 }, { "h1_formant", 1 },
            { "h2_on", 1 }, { "h2_interval", -12 }, { "h2_formant", -1 } } },
        { "Eight Voice Wall", "Choir & Harmony", {
            { "mode", 0 }, { "hm_on", 1 }, { "hm_mode", 1 }, { "h1_on", 1 }, { "h2_on", 1 }, { "h3_on", 1 }, { "h4_on", 1 }, { "h5_on", 1 },
            { "h6_on", 1 }, { "h7_on", 1 }, { "h8_on", 1 }, { "hm_mix", 60 }, { "fx4_type", 16 }, { "fx4_mix", 35 } } },
        { "Female Ensemble", "Choir & Harmony", {
            { "mode", 1 }, { "e1_on", 0 }, { "e2_on", 1 }, { "e2_gender", 1 }, { "e2_size", 8 }, { "e2_vowel", 0 } } },
        { "Male Monks", "Choir & Harmony", {
            { "mode", 1 }, { "e1_on", 0 }, { "e2_on", 1 }, { "e2_gender", 0 }, { "e2_size", 10 }, { "e2_vowel", 3 },
            { "e2_octave", -1 }, { "fx4_type", 16 }, { "fx4_mix", 50 } } },
        { "Harmony + Choir Pad", "Choir & Harmony", {
            { "mode", 2 }, { "hm_on", 1 }, { "h1_on", 1 }, { "h2_on", 1 }, { "e2_on", 1 }, { "e1_on", 0 }, { "e2_level", -10 } } },

        // ------------------------------------------------------------------ Experimental
        { "Glitch Speaker", "Experimental", {
            { "mode", 0 }, { "fx3_type", 29 }, { "fx3_on", 1 }, { "fx3_p2", 60 }, { "fx3_mix", 100 }, { "vp_correction", 3 } } },
        { "Reverse Ghosts", "Experimental", {
            { "mode", 0 }, { "fx3_type", 30 }, { "fx3_on", 1 }, { "fx3_mix", 60 }, { "fx4_type", 18 }, { "fx4_mix", 40 } } },
        { "Ring Mod Oracle", "Experimental", {
            { "mode", 0 }, { "fx3_type", 27 }, { "fx3_on", 1 }, { "fx3_p1", 35 }, { "fx3_mix", 70 }, { "vp_formant", -3 } } },
        { "Frequency Drift", "Experimental", {
            { "mode", 0 }, { "fx3_type", 28 }, { "fx3_on", 1 }, { "fx3_p1", 56 }, { "fx3_p2", 40 }, { "fx3_mix", 60 } } },
        { "Grain Storm", "Experimental", {
            { "mode", 0 }, { "fx3_type", 31 }, { "fx3_on", 1 }, { "fx3_p1", 30 }, { "fx3_p2", 80 }, { "fx3_p3", 75 }, { "fx3_mix", 70 } } },
        { "Spectral Hold", "Experimental", {
            { "mode", 0 }, { "fx3_type", 32 }, { "fx3_on", 1 }, { "fx3_p1", 0 }, { "fx3_mix", 80 },
            { "mm3_on", 1 }, { "mm3_src", 8 }, { "mm3_dst", 20 }, { "mm3_amt", 100 }, { "mm3_pol", 0 } } },
        { "Inharmonic Bells Voice", "Experimental", {
            { "mode", 2 }, { "e4_on", 1 }, { "e1_on", 0 }, { "e4_inharm", 80 }, { "e4_harmonic", 50 }, { "e4_release", 4000 } } },
        { "Crushed Transmission", "Experimental", {
            { "mode", 0 }, { "fx3_type", 26 }, { "fx3_on", 1 }, { "fx3_p1", 75 }, { "fx3_p2", 40 }, { "fx3_mix", 80 }, { "vp_bright", 6 } } },

        // ------------------------------------------------------------------ Arpeggiator & Phrases
        { "Chant Machine", "Arpeggiator & Phrases", {
            { "mode", 1 }, { "ps_on", 1 }, { "ps_rate", 6 }, { "e1_on", 1 }, { "e1_followVowel", 0 }, { "e1_attack", 5 }, { "e1_release", 120 } } },
        { "Syllable Groove", "Arpeggiator & Phrases", {
            { "mode", 1 }, { "ps_on", 1 }, { "ps_swing", 30 }, { "ps_consonant", 90 }, { "e1_on", 1 }, { "e1_followVowel", 0 },
            { "fx4_type", 21 }, { "fx4_on", 1 }, { "fx4_mix", 25 } } },
        { "Vowel Arp Up", "Arpeggiator & Phrases", {
            { "mode", 1 }, { "ar_on", 1 }, { "ar_mode", 0 }, { "ar_rate", 6 }, { "ar_octaves", 2 }, { "e1_on", 1 }, { "e1_followVowel", 0 } } },
        { "Choir Arp Converge", "Arpeggiator & Phrases", {
            { "mode", 1 }, { "ar_on", 1 }, { "ar_mode", 7 }, { "ar_rate", 7 }, { "e2_on", 1 }, { "e1_on", 0 }, { "e2_attack", 5 } } },
        { "Random Oracle Arp", "Arpeggiator & Phrases", {
            { "mode", 1 }, { "ar_on", 1 }, { "ar_mode", 3 }, { "ar_prob", 75 }, { "ar_octaves", 3 }, { "e1_on", 1 }, { "e4_on", 1 }, { "e4_source", 2 } } },
        { "Latched Pulse Voices", "Arpeggiator & Phrases", {
            { "mode", 1 }, { "ar_on", 1 }, { "ar_latch", 1 }, { "ar_mode", 5 }, { "ar_rate", 6 }, { "ar_gate", 40 }, { "e1_on", 1 } } },
        { "Ratchet Chorus", "Arpeggiator & Phrases", {
            { "mode", 1 }, { "ps_on", 1 }, { "ps_rate", 4 }, { "e2_on", 1 }, { "e1_on", 0 }, { "e2_attack", 5 }, { "e2_release", 300 } } },
        { "Phrase Over Voice", "Arpeggiator & Phrases", {
            { "mode", 2 }, { "ps_on", 1 }, { "e1_on", 1 }, { "e1_level", -10 }, { "vp_correction", 0 } } },
    };
    return bank;
}
}
