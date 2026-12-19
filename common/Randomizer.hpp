// Randomizer.hpp - sound randomizer shared by all voice plugins (the editor's
// RANDOM panel).
//
// Parameters are grouped (OSC, AMP EG, PITCH EG, ...). Each group has
//   lock      the group is never touched
//   min, max  0..100 %: knobs/values are picked only inside that window of
//             each control's own range (e.g. FILTER 40..100)
// Selectors (waves, filter type, ...) pick any choice when unlocked; the
// filter is never switched Off and modulation targets are kept. Key Track
// is never randomized.
//
// Maquina Dredrum / Plethora also randomize per oscillator / channel: each
// OSC / CHANNEL section has a ROLL button (only that one) and an on/off
// switch for whether the main RANDOM button includes it (RandSettings::oscOn). Groups' locks and ranges
// apply either way.
//
// Header-only and independent of DPF so tools/check_random can test it.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

#include "ExtraParams.hpp"
#include "OneiroiControls.hpp"

namespace maquina {

constexpr uint8_t kAnyVoice = 0xff;

struct RandGroup {
    const char* key;   // state key, stable
    const char* title; // label in the editor
    bool defLock;
    uint8_t defMin, defMax; // %
    const char* symbols[20];
    // the only voice (VoiceDef::voice) the group is for, or kAnyVoice. A voice's groups come
    // first, so its symbols can share names with other plugins' (Maquina Strings: "decay",
    // "filter_reso") without landing in their groups.
    uint8_t voice = kAnyVoice;
};

static const RandGroup kRandGroups[] = {
    // Maquina Strings (its own groups: their symbols are also other plugins'). Amp, effects and
    // the keys / octave locked: they change the playing, not the sound's colour.
    { "sstr", "STRINGS", false, 0, 100, { "register", "shape", "detune", "tone" }, kStringsVoice },
    { "svib", "VIBRATO", false, 0, 100, { "vibrato", "vib_depth", "vib_delay" }, kStringsVoice },
    { "swave", "WAVE", false, 0, 100, { "wave_bank", "wave_x", "wave_y", "wave_unison", "wave_spread" },
      kStringsVoice },
    { "swmod", "WAVE MOD", false, 0, 100, { "wave_lfo_rate", "wave_lfo_depth", "wave_env_pos" }, kStringsVoice },
    { "sblend", "BLEND", false, 0, 100, { "blend", "blend_shift", "blend_time", "blend_velo", "layer_detune" },
      kStringsVoice },
    { "sfilt", "FILTER", false, 20, 100,
      { "filter_mode", "filter_cutoff", "filter_reso", "filter_env", "filter_keytrack" }, kStringsVoice },
    { "samp", "AMP", true, 0, 100, { "attack", "decay", "sustain", "release", "velocity" }, kStringsVoice },
    { "sfx", "FX", true, 0, 100, { "fx_mode", "fx_route", "fx_amount", "fx_slow", "fx_fast", "reverb" }, kStringsVoice },
    { "skeys", "KEYS", true, 0, 100, { "keys", "wave_octave" }, kStringsVoice },
    { "slevel", "LEVELS", true, 0, 100, { "strings_level", "wave_level" }, kStringsVoice },
    // Maquina Aether (voice-scoped groups; VCA/Shimmer/Play locked by default so RANDOM preserves play mode)
    { "agen", "GENERATOR", false, 0, 100, { "algorithm", "morph", "warp", "span", "scan", "fuse" }, kAetherVoice },
    { "aproc", "PROCESSOR", false, 15, 85, { "proc_mode", "field", "time", "form", "cell", "seed", "feed", "mix" }, kAetherVoice },
    { "ashim", "SHIMMER", true, 0, 100,
      { "shimmer_on", "shimmer_mix", "shimmer_pitch", "shimmer_decay", "shimmer_tone" }, kAetherVoice },
    { "amod", "MODULATION", false, 0, 80,
      { "mod_norm", "lfo_rate", "lfo_wave", "lfo_depth", "env_depth", "at_depth",
        "mod_morph", "mod_basis", "mod_field", "mod_time", "mod_form" }, kAetherVoice },
    { "achaos", "CHAOS MOD", true, 0, 100,
      { "rng_mode", "rng_rate", "rng_chaos", "rng_slew",
        "sloth_speed", "sloth_bal", "wog_mode", "wog_rate", "wog_ego", "wog_lag" }, kAetherVoice },
    { "amatrix", "MOD MATRIX", true, 0, 100,
      { "m1_src", "m1_dst", "m1_amt", "m1_off", "m2_src", "m2_dst", "m2_amt", "m2_off",
        "m3_src", "m3_dst", "m3_amt", "m3_off", "m4_src", "m4_dst", "m4_amt", "m4_off" }, kAetherVoice },
    { "avca", "VCA / TUNE", true, 0, 100,
      { "basis", "octave", "tune_fine", "key_track", "mode", "level", "attack", "release", "glide", "velocity", "sync" },
      kAetherVoice },
    // Maquina Aether FX (voice-scoped groups)
    { "afxproc", "PROCESSOR", false, 15, 85,
      { "fx_mode", "field", "fuse", "time", "form", "cell", "seed", "feed", "mix" }, kAetherFxVoice },
    { "afxshim", "SHIMMER", true, 0, 100,
      { "shimmer_on", "shimmer_mix", "shimmer_pitch", "shimmer_decay", "shimmer_tone" }, kAetherFxVoice },
    { "afxmod", "MODULATION", false, 0, 80,
      { "mod_norm", "lfo_rate", "lfo_wave", "lfo_depth", "env_sens",
        "mod_field", "mod_time", "mod_form", "mod_cell", "mod_feed" }, kAetherFxVoice },
    { "afxin", "INPUT", true, 0, 100, { "in_gain", "input_mode", "soft_clip", "sync" }, kAetherFxVoice },
    // Maquina Spice (voice-scoped groups; tune & play locked by default)
    { "sp303osc", "OSC / FILTER", false, 15, 90, { "waveform", "filter_mode", "cutoff", "resonance" }, kSpiceVoice },
    { "sp303env", "ENVELOPE", false, 10, 90, { "env_mod", "decay", "accent", "accent_decay" }, kSpiceVoice },
    { "sp303mod", "DEVILFISH", false, 0, 80, { "slide_time", "amp_sustain", "feedback_hpf", "square_drive" }, kSpiceVoice },
    { "sp303play", "TUNE / PLAY", true, 0, 100, { "tune", "accent_vel" }, kSpiceVoice },
    // Maquina Array (Beads-inspired stereo granular / delay / reverb / wavetable processor)
    { "argrain", "GRAIN", false, 0, 100, { "time", "density", "size", "shape" }, kArrayVoice },
    { "arpitch", "PITCH", true, 0, 100, { "pitch" }, kArrayVoice },
    { "arrand", "RANDOM", false, 15, 85, { "rand_time", "rand_size", "rand_shape", "rand_pitch" }, kArrayVoice },
    { "arspace", "SPACE", false, 0, 100, { "feedback", "dry_wet", "reverb", "stereo", "quality" }, kArrayVoice },
    { "arsource", "SOURCE", true, 0, 100, { "source", "wt_bank", "seed_mode", "sync" }, kArrayVoice },
    // Maquina Nebel (Clouds Superparasites: Oliverb, Looping Delay, Beat-Repeat, etc.)
    { "nbmode", "MODE", true, 0, 100, { "mode", "quality", "sync", "reverse" }, kNebelVoice },
    { "nbcore", "TEXTURE", false, 0, 100, { "position", "size", "density", "texture" }, kNebelVoice },
    { "nbpitch", "PITCH", true, 0, 100, { "pitch" }, kNebelVoice },
    { "nbblend", "BLEND", false, 0, 100, { "dry_wet", "stereo", "feedback", "reverb" }, kNebelVoice },
    { "osc", "OSC", false, 0, 100,
      { "osc_coarse", "osc_fine", "osc_wave", "osc_pwm", "noise_freq", "noise_mix", "fm_amount", "fm_freq",
        "fm_wave", "fm_mode", "mod1_freq", "mod1_gain", "mod1_wave", "mod2_freq", "mod2_gain", "mod2_wave" } },
    { "env", "AMP EG", false, 0, 60,
      { "amp_attack", "amp_decay", "amp_slope", "amp_repeat" } },
    { "pitch", "PITCH EG", false, 0, 100, { "pitch_amount", "pitch_decay", "pitch_slope" } },
    { "transient", "TRANS", false, 0, 100, { "trans_wave", "trans_volume", "trans_freq" } },
    { "filter", "FILTER", false, 40, 100, { "filter_type", "filter_freq", "filter_reso", "filter_drive" } },
    { "lfo", "LFO", false, 0, 100,
      { "lfo_wave", "lfo_rate", "lfo_sync", "lfo_amount", "lfo_offset", "lfo_target", "lfo_retrigger" } },
    { "velocity", "VELO", true, 0, 100, { "velo_dest", "velo_amount", "velo_volume" } },
    { "mix", "PAN/RATE", true, 0, 100, { "pan", "decimation" } },
    { "drive", "DRIVE", true, 0, 100, { "drive" } },
    { "volume", "VOLUME", true, 60, 100, { "volume" } },
    // Maquina Dredrum: by function across its 3 oscillators. Decay stops
    // short of 248..255, where the firmware's decay never ends (drone).
    { "dwave", "WAVE", false, 0, 100, { "osc1_wave", "osc2_wave", "osc3_wave", "click" } },
    { "dpitch", "PITCH", false, 0, 100,
      { "osc1_pitch", "osc2_pitch", "osc3_pitch", "osc1_drop", "osc2_drop", "osc3_drop" } },
    { "ddecay", "DECAY", false, 0, 90, { "osc1_decay", "osc2_decay", "osc3_decay" } },
    { "dlevel", "LEVEL", false, 0, 100, { "osc1_level", "osc2_level", "osc3_level" } },
    // Maquina Plethora
    { "palgo", "ALGO", false, 0, 100, { "a_algo", "b_algo", "c_source" } },
    { "pxy", "X / Y", false, 0, 100, { "a_x", "a_y", "b_x", "b_y", "c_grit" } },
    { "pfilter", "FILTER", false, 20, 100,
      { "a_ftype", "a_cutoff", "a_reso", "b_ftype", "b_cutoff", "b_reso", "c_ftype", "c_cutoff", "c_reso" } },
    { "penv", "ENV", false, 0, 85, { "a_attack", "a_decay", "b_attack", "b_decay", "c_attack", "c_decay", "env_sync" } },
    { "plevel", "LEVEL", true, 0, 100, { "a_level", "b_level", "c_level" } },
    { "dtune", "TUNE", true, 0, 100,
      { "osc1_track", "osc2_track", "osc3_track", "osc1_octave", "osc2_octave", "osc3_octave", "osc1_semi",
        "osc2_semi", "osc3_semi" } },
    // Maquina Oneiroi / Oneiroi FX use the module's own randomizer (below,
    // oneiroiRandomize), not this panel. "oosc", "oloop" and "ofx" are its
    // targets (the knobs the module randomizes); the locked groups hold the
    // rest of the sound (SHIFT functions, faders, envelope), so presets
    // (isSoundParam) cover them.
    { "oosc", "OSC", false, 0, 100, { "osc_pitch", "osc_detune" } },
    { "oloop", "LOOPER", false, 0, 100, { "loop_speed", "loop_start", "loop_length" } },
    { "ofx", "EFFECTS", false, 0, 100,
      { "flt_cutoff", "flt_reso", "res_tune", "res_feedback", "echo_repeats", "echo_density", "amb_decay",
        "amb_spacetime" } },
    { "oshift", "SHIFT", true, 0, 100,
      { "osc_octave", "osc_unison", "osc2_mode", "loop_sos", "loop_filter", "flt_mode", "flt_pos",
        "res_dissonance", "echo_filter", "amb_autopan", "mod_level", "mod_speed", "mod_type" } },
    { "omix", "MIX", true, 0, 100,
      { "vol_input", "vol_looper", "vol_sine", "vol_osc2", "mix_filter", "mix_resonator", "mix_echo",
        "mix_ambience" } },
    { "oenv", "ENV", true, 0, 100, { "env_attack", "env_decay", "env_sustain", "env_release", "env_drone" } },
    // Maquina Klang / Klong / Klong FX (Model and Tune are shared by both)
    { "mmodel", "MODEL", false, 0, 100, { "model" } },
    { "ksound", "SOUND", false, 0, 100, { "harmonics", "timbre", "morph" } },
    { "kenv", "ENV MOD", false, 0, 100, { "fm_env", "timbre_env", "morph_env" } },
    { "klpg", "LPG", false, 0, 100, { "lpg_decay", "lpg_colour", "lpg_mode" } },
    { "rres", "RESONATOR", false, 0, 100, { "structure", "brightness", "damping", "position" } },
    { "rpoly", "POLY", true, 0, 100, { "polyphony" } },
    { "mtune", "TUNE", true, 0, 100, { "coarse", "fine", "key_track" } },
    // Maquina Acida (Tune and the engine locked: they change the line's key / character)
    { "afilter", "FILTER", false, 0, 100, { "cutoff", "resonance", "env_mod", "decay" } },
    { "aaccent", "ACCENT", false, 0, 100, { "accent" } },
    { "awave", "WAVE", false, 0, 100, { "waveform" } },
    { "atune", "TUNE", true, 0, 100, { "tune", "engine" } },
    // Maquina Acida FX (the on/off switches locked)
    { "xdist", "DIST", false, 0, 100, { "dist_amount", "dist_shape" } },
    { "xpcf", "PCF", false, 0, 100, { "pcf_freq", "pcf_reso", "pcf_amount", "pcf_wave", "pcf_decay", "pcf_mode" } },
    { "xcomp", "COMP", false, 0, 100, { "comp_amount", "comp_threshold" } },
    { "xdelay", "DELAY", false, 0, 100, { "delay_steps", "delay_mode", "delay_feedback", "delay_pan", "delay_send" } },
    { "xswitch", "SWITCHES", true, 0, 100, { "dist_on", "pcf_on", "comp_on", "delay_on" } },
    // Maquina BL-101 (the panel's sections; tuning, voicing, DRAW, CHOP and the
    // level locked: they change the key, the playing or the patch's character)
    { "bmod", "LFO", false, 0, 100,
      { "modulator_rate", "modulator_wave", "modulator_sync", "modulator_fast", "modulator_trig" } },
    { "bvco", "VCO", false, 0, 100, { "vco_mod", "vco_pw", "vco_pwm_src" } },
    { "bmixer", "MIXER", false, 0, 100,
      { "mix_pulse", "mix_saw", "mix_sub", "mix_sub_type", "mix_noise", "mix_noise_type" } },
    { "bvcf", "VCF", false, 20, 100, { "vcf_freq", "vcf_res", "vcf_env", "vcf_mod", "vcf_kybd" } },
    { "benv", "ENV", false, 0, 80,
      { "adsr_attack", "adsr_decay", "adsr_sustain", "adsr_release", "vca_mode", "env_trigger" } },
    { "btune", "TUNE", true, 0, 100, { "vco_range", "vco_fine", "transpose" } },
    { "bvoice", "VOICE", true, 0, 100,
      { "voice_mode", "porta_mode", "porta_time", "bend_vco", "bend_vcf", "stereo_spread", "unison_detune",
        "chord2_on", "chord2_shift", "chord3_on", "chord3_shift", "chord4_on", "chord4_shift" } },
    { "bdraw", "DRAW", true, 0, 100,
      { "draw_mode", "draw_mult", "draw_1", "draw_2", "draw_3", "draw_4", "draw_5", "draw_6", "draw_7", "draw_8",
        "draw_9", "draw_10", "draw_11", "draw_12", "draw_13", "draw_14", "draw_15", "draw_16" } },
    { "bchop", "CHOP", true, 0, 100,
      { "chop_overtone", "chop_comb", "chop_mask_sqr", "chop_mask_saw", "chop_mask_sub", "chop_mask_noise",
        "chop_bits_sqr_lo", "chop_bits_sqr_hi", "chop_bits_saw_lo", "chop_bits_saw_hi", "chop_bits_sub_lo",
        "chop_bits_sub_hi", "chop_bits_noise_lo", "chop_bits_noise_hi" } },
    { "blevel", "LEVEL", true, 60, 100, { "patch_level" } },
    // Maquina BL-101 FX
    { "fchorus", "CHORUS", false, 0, 100, { "chorus_mode" } },
    { "fdelay", "DELAY", false, 0, 100, { "dly_level", "dly_time", "dly_feedback", "dly_sync" } },
    { "freverb", "REVERB", false, 0, 100, { "rev_level", "rev_time", "rev_type", "rev_predelay" } },
    { "flofi", "LO-FI", true, 0, 100, { "lofi_mode", "lofi_amount", "lofi_mix" } },
    // Maquina LA-50 ("x*": every symbol starting with x). The first group a
    // symbol matches is its group, so EFFECTS comes before PATCH.
    { "lwg", "WG", false, 0, 100, { "u_p1_wg_*", "u_p2_wg_*", "l_p1_wg_*", "l_p2_wg_*" } },
    { "ltvf", "TVF", false, 15, 100, { "u_p1_tvf_*", "u_p2_tvf_*", "l_p1_tvf_*", "l_p2_tvf_*" } },
    { "ltva", "TVA", false, 0, 100, { "u_p1_tva_*", "u_p2_tva_*", "l_p1_tva_*", "l_p2_tva_*" } },
    { "lmod", "P-ENV/LFO", false, 0, 100, { "u_penv_*", "l_penv_*", "u_pmod_*", "l_pmod_*", "u_lfo*", "l_lfo*" } },
    { "lstruct", "STRUCTURE", true, 0, 100,
      { "u_structure", "l_structure", "u_partial_*", "l_partial_*" } },
    { "lfx", "EFFECTS", true, 0, 100,
      { "u_eq_*", "l_eq_*", "u_chorus_*", "l_chorus_*", "patch_reverb_*", "patch_output_mode" } },
    { "lpatch", "PATCH", true, 0, 100, { "patch_*" } },
    // Maquina Elektron Drum & Mono series (sentinel 0xFD = Drum, 0xFE = Mono)
    { "edmod", "MODEL", true, 0, 100, { "ed_model" }, 0xFD },
    { "edsyn", "SYNTH", false, 0, 100, { "ed_s1", "ed_s2", "ed_s3", "ed_s4", "ed_s5", "ed_s6", "ed_s7", "ed_s8" }, 0xFD },
    { "edfx", "TRACK FX", false, 0, 100, { "ed_am_*", "ed_eq_*", "ed_flt_*", "ed_srr" }, 0xFD },
    { "edrtg", "ROUTING", false, 0, 100, { "ed_dist", "ed_vol", "ed_pan", "ed_del_send", "ed_rev_send" }, 0xFD },
    { "edlfo", "LFO", false, 0, 100, { "ed_lfo_*" }, 0xFD },
    { "eddel", "DELAY", false, 0, 100, { "ed_mdel_*" }, 0xFD },
    { "edrev", "REVERB", false, 0, 100, { "ed_mrev_*" }, 0xFD },
    { "edmeq", "MASTER EQ", true, 0, 100, { "ed_meq_*" }, 0xFD },
    { "eddyn", "DYNAMIX", true, 0, 100, { "ed_mdyn_*" }, 0xFD },
    { "emmod", "MODEL", true, 0, 100, { "em_model", "em_voicing" }, 0xFE },
    { "emsyn", "SYNTH", false, 0, 100, { "em_s1", "em_s2", "em_s3", "em_s4", "em_s5", "em_s6", "em_s7", "em_s8" }, 0xFE },
    { "emamp", "AMP", false, 0, 85, { "em_amp_*" }, 0xFE },
    { "emflt", "FILTER", false, 15, 100, { "em_flt_*" }, 0xFE },
    { "emfx", "EFFECTS", false, 0, 100, { "em_fx_*" }, 0xFE },
    { "emlfo", "LFO", false, 0, 100, { "em_lfo*" }, 0xFE },
    // All-in-One Maquina Drum (16 tracks + Master FX) & Maquina Mono (6 tracks + Poly-6)
    { "mdkit1", "TRACKS 1-8", false, 0, 100, { "t1_*", "t2_*", "t3_*", "t4_*", "t5_*", "t6_*", "t7_*", "t8_*" }, kDrumAllVoice },
    { "mdkit2", "TRACKS 9-16", false, 0, 100, { "t9_*", "t10_*", "t11_*", "t12_*", "t13_*", "t14_*", "t15_*", "t16_*" }, kDrumAllVoice },
    { "mmmode", "VOICING", true, 0, 100, { "mm_voicing" }, kMonoAllVoice },
    { "mmtrk", "TRACKS 1-6", false, 0, 100, { "t1_*", "t2_*", "t3_*", "t4_*", "t5_*", "t6_*" }, kMonoAllVoice },
};
constexpr int kNumRandGroups = int(sizeof(kRandGroups) / sizeof(kRandGroups[0]));

// does the voice have any parameter of group g (cymbal/hihat: no pitch EG)
// a group's symbol pattern: exact, or "prefix*"
inline bool symbolMatches(const char* pattern, const char* symbol)
{
    const size_t n = std::strlen(pattern);
    if (n && pattern[n - 1] == '*') return std::strncmp(pattern, symbol, n - 1) == 0;
    return std::strcmp(pattern, symbol) == 0;
}

// is group g one of this voice's (its own, or a group for any voice)
inline bool randGroupFor(int g, uint8_t voice)
{
    if (kRandGroups[g].voice == 0xFD) return isElektronDrum(voice);
    if (kRandGroups[g].voice == 0xFE) return isElektronMono(voice);
    return kRandGroups[g].voice == kAnyVoice || kRandGroups[g].voice == voice;
}

inline bool randGroupUsed(const VoiceDef& d, int g)
{
    if (!randGroupFor(g, d.voice)) return false;
    for (const char* sym : kRandGroups[g].symbols)
        for (uint32_t i = 0; sym && i < d.numParams; ++i)
            if (symbolMatches(sym, d.params[i].symbol)) return true;
    return false;
}

// Maquina Dredrum / Plethora: the oscillator or channel (0..2) a parameter
// belongs to, -1 for none
inline int channelOf(const VoiceDef& d, const char* symbol)
{
    if (d.voice == kDredrumVoice) {
        if (!std::strcmp(symbol, "click")) return 2; // oscillator 3's CLICK
        if (!std::strncmp(symbol, "osc", 3) && symbol[3] >= '1' && symbol[3] <= '3' && symbol[4] == '_')
            return symbol[3] - '1';
    } else if (d.voice == kPlethoraVoice) {
        if (symbol[0] >= 'a' && symbol[0] <= 'c' && symbol[1] == '_') return symbol[0] - 'a';
    }
    return -1;
}

// the group of a voice's parameter: the first of its groups matching the symbol, -1 for none
inline int randGroupOf(const char* symbol, uint8_t voice)
{
    for (int g = 0; g < kNumRandGroups; ++g)
        if (randGroupFor(g, voice))
            for (const char* sym : kRandGroups[g].symbols)
            if (sym && symbolMatches(sym, symbol)) return g;
    return -1;
}

constexpr int kNumRandOsc = 3; // Maquina Dredrum oscillators / Plethora channels

struct RandSettings {
    bool lock[kNumRandGroups];
    uint8_t min[kNumRandGroups], max[kNumRandGroups]; // %, min <= max
    bool oscOn[kNumRandOsc] = { true, true, true };  // main RANDOM includes the oscillator
    // Maquina Oneiroi's randomizer switches (OneiroiTarget, OneiroiAmount)
    uint8_t oTarget = 0, oAmount = 0;

    RandSettings()
    {
        for (int g = 0; g < kNumRandGroups; ++g) {
            lock[g] = kRandGroups[g].defLock;
            min[g] = kRandGroups[g].defMin;
            max[g] = kRandGroups[g].defMax;
        }
    }

    // state string: "osc=0:0:100 env=0:0:60 ..." (lock:min:max); unknown keys
    // are ignored, missing ones keep their default. "dosc=1:1:0" holds
    // oscOn[0..2], "orand=target:amount:0" Oneiroi's switches (same
    // three-number shape).
    std::string toString() const
    {
        std::string out;
        for (int g = 0; g < kNumRandGroups; ++g) {
            char buf[48];
            std::snprintf(buf, sizeof buf, "%s%s=%d:%d:%d", g ? " " : "", kRandGroups[g].key, int(lock[g]),
                          int(min[g]), int(max[g]));
            out += buf;
        }
        char buf[64];
        std::snprintf(buf, sizeof buf, " dosc=%d:%d:%d orand=%d:%d:0", int(oscOn[0]), int(oscOn[1]),
                      int(oscOn[2]), int(oTarget), int(oAmount));
        return out + buf;
    }
    void fromString(const char* str)
    {
        *this = RandSettings();
        if (!str) return;
        char key[32];
        int l, lo, hi, n;
        while (std::sscanf(str, " %31[^= ]=%d:%d:%d%n", key, &l, &lo, &hi, &n) == 4) {
            str += n;
            if (!std::strcmp(key, "dosc")) {
                oscOn[0] = l != 0;
                oscOn[1] = lo != 0;
                oscOn[2] = hi != 0;
                continue;
            }
            if (!std::strcmp(key, "orand")) {
                oTarget = uint8_t(std::clamp(l, 0, 3));
                oAmount = uint8_t(std::clamp(lo, 0, 2));
                continue;
            }
            for (int g = 0; g < kNumRandGroups; ++g)
                if (!std::strcmp(kRandGroups[g].key, key)) {
                    lo = std::clamp(lo, 0, 100);
                    hi = std::clamp(hi, lo, 100);
                    lock[g] = l != 0;
                    min[g] = uint8_t(lo);
                    max[g] = uint8_t(hi);
                }
        }
    }
};

namespace rand_detail {

inline int uniform(std::mt19937& rng, int lo, int hi)
{
    return lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng);
}

inline int labelIndex(const VoiceParam& p, const char* label)
{
    for (int i = 0; i < p.numLabels; ++i)
        if (p.labels && !std::strcmp(p.labels[i], label)) return i;
    return -1;
}

} // namespace rand_detail

// New value for one parameter (plugin units) inside min..max % of its range.
inline int randomValue(const VoiceParam& p, int minPct, int maxPct, int current, std::mt19937& rng)
{
    using namespace rand_detail;
    switch (p.kind) {
    case ParamKind::Int: {
        const int lo = p.fwMin + p.offset, span = p.fwMax - p.fwMin;
        const int a = lo + (span * minPct + 50) / 100;
        const int b = lo + (span * maxPct + 50) / 100;
        return uniform(rng, a, std::max(a, b));
    }
    case ParamKind::Toggle:
    case ParamKind::Retrigger:
        return uniform(rng, 0, 1);
    case ParamKind::ModTarget: // keep what the target is routed to
    case ParamKind::Note:
        return current;
    default: { // Enum: any choice, but keep the filter on
        const int off = !std::strcmp(p.symbol, "filter_type") ? labelIndex(p, "Off") : -1;
        for (int tries = 0; tries < 16; ++tries) {
            const int v = uniform(rng, 0, p.numLabels - 1);
            if (v != off) return v;
        }
        return current;
    }
    }
}

// Randomize values[0 .. numAllParams(d)) in place (plugin units). Locked
// groups and parameters outside every group are left alone. onlyOsc >= 0
// (Maquina Dredrum's per-oscillator ROLL): only that oscillator's parameters;
// otherwise oscillators switched off in rs.oscOn are left alone.
inline void randomize(const VoiceDef& d, const RandSettings& rs, float* values, std::mt19937& rng,
                      int onlyOsc = -1)
{
    for (uint32_t i = 0; i < numAllParams(d); ++i) {
        const VoiceParam& p = paramAt(d, i);
        const int g = randGroupOf(p.symbol, d.voice);
        if (g < 0 || rs.lock[g]) continue;
        const int osc = channelOf(d, p.symbol);
        if (onlyOsc >= 0 ? osc != onlyOsc : (osc >= 0 && !rs.oscOn[osc])) continue;
        const int cur = int(values[i] + (values[i] < 0 ? -0.5f : 0.5f));
        values[i] = float(randomValue(p, rs.min[g], rs.max[g], cur, rng));
    }
}

// ---------------------------------------------------------------------------
// Maquina Oneiroi / Oneiroi FX: the module's randomizer (Ui.h Randomize(),
// ParamController.h LockableParam::Randomize()), on the editor side, so the
// new values are ordinary parameter changes the host sees.
//
//   target  All, Oscillators, Looper, Effects: the knobs of groups "oosc",
//           "oloop", "ofx" (the module never randomizes faders, switches,
//           SHIFT functions or the modulation knobs)
//   amount  the AMOUNT switch: Full = a new value anywhere (10 % of the time
//           near the far end), Mid = up to 10 % of the range towards the
//           centre, Low = up to 2 %. Pitch moves in whole semitones (Mid:
//           2..4, Low: 1..2, up or down).
//
// Works on the module's 0..1 control positions (OneiroiControls.hpp) and
// rounds back to plugin units.

enum OneiroiTarget : uint8_t { kOneiroiAll = 0, kOneiroiOsc, kOneiroiLooper, kOneiroiFx };
enum OneiroiAmount : uint8_t { kOneiroiFull = 0, kOneiroiMid, kOneiroiLow };
static const char* const kOneiroiTargetLabels[] = { "All", "Osc", "Looper", "Effects" };
static const char* const kOneiroiAmountLabels[] = { "Full", "Mid", "Low" };

inline bool oneiroiTargets(const char* symbol, int target)
{
    const int g = randGroupOf(symbol, kOneiroiVoice); // (Oneiroi and Oneiroi FX share their groups)
    if (g < 0) return false;
    const char* key = kRandGroups[g].key;
    switch (target) {
    case kOneiroiOsc: return !std::strcmp(key, "oosc");
    case kOneiroiLooper: return !std::strcmp(key, "oloop");
    case kOneiroiFx: return !std::strcmp(key, "ofx");
    default: return !std::strcmp(key, "oosc") || !std::strcmp(key, "oloop") || !std::strcmp(key, "ofx");
    }
}

// LockableParam::Randomize() for one control position k (0..1); rf in [0, 1)
inline float oneiroiRandomKnob(float k, int amount, bool semitones, float rf)
{
    const float s1 = k < 0.5f ? 1.f : -1.f; // towards the centre
    const float s2 = rf < 0.5f ? 1.f : -1.f;
    float v;
    if (amount == kOneiroiFull)
        v = rf < 0.1f ? (k < 0.5f ? 0.9f : 0.1f) : rf;
    else if (amount == kOneiroiMid)
        v = semitones ? k + 0.083f * (rf < 0.1f ? 4.f : rf < 0.5f ? 3.f : 2.f) * s2 : k + rf * 0.1f * s1;
    else
        v = semitones ? k + 0.083f * (rf < 0.1f ? 2.f : 1.f) * s2 : k + rf * 0.02f * s1;
    v = std::clamp(v, 0.f, 1.f);
    if (semitones) v = std::rint(v * 12.f) * (1.f / 12.f); // Quantize(v, 12)
    return v;
}

// Randomize values[0 .. numAllParams(d)) in place (plugin units).
// lock (optional, per randomizer group): the editor's padlocks on OSC / LOOPER / FX
inline void oneiroiRandomize(const VoiceDef& d, int target, int amount, float* values, std::mt19937& rng,
                             const bool* lock = nullptr)
{
    std::uniform_real_distribution<float> unit(0.f, 1.f);
    for (uint32_t i = 0; i < d.numParams; ++i) {
        const VoiceParam& p = d.params[i];
        if (!oneiroiTargets(p.symbol, target)) continue;
        if (const int g = randGroupOf(p.symbol, d.voice); lock && g >= 0 && lock[g]) continue;
        const bool semis = oneiroi::isPitch(p);
        const float k = oneiroi::toKnob(p, values[i]);
        values[i] = float(oneiroi::fromKnob(p, oneiroiRandomKnob(k, amount, semis, unit(rng))));
    }
}

} // namespace maquina
