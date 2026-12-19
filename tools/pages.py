"""
pages.py - encoder/remote-control page layouts per voice, shared by
gen_machinista_profiles.py (Machinista controller profiles) and
gen_remote_pages.py (CLAP remote-controls pages, e.g. Bitwig).

Each page has exactly 8 slots of LV2/DPF parameter symbols. Slots starting
with "@" are Machinista pseudo-controls (preset bank/patch browsing); on CLAP
pages they are dropped and CLAP_FILL[voice] is appended to that page.

The layouts are hand-arranged: the LXR's own menu pages hold 3-8 controls,
which would leave encoders dead, so related firmware pages share a page.

SPDX-License-Identifier: GPL-3.0-only
"""

DRUM_PAGES = [
    ("OSCILLATOR", ["@bank", "@patch", "osc_coarse", "osc_fine", "osc_wave", "osc_pwm", "volume", "pan"]),
    ("ENVELOPES", ["amp_attack", "amp_decay", "amp_slope", "pitch_decay", "pitch_slope", "pitch_amount",
                   "drive", "decimation"]),
    ("FM / TRANSIENT", ["fm_amount", "fm_freq", "fm_wave", "fm_mode", "trans_wave", "trans_volume",
                        "trans_freq", "volume"]),
    ("FILTER / VELOCITY", ["filter_freq", "filter_reso", "filter_type", "filter_drive", "velo_dest",
                           "velo_amount", "velo_volume", "note_pitch"]),
    ("LFO", ["lfo_rate", "lfo_sync", "lfo_amount", "lfo_wave", "lfo_retrigger", "lfo_offset", "lfo_target",
             "gain"]),
]
METAL_TAIL = [
    ("FILTER / VELOCITY", ["filter_freq", "filter_reso", "filter_type", "filter_drive", "velo_dest",
                           "velo_amount", "velo_volume", "note_pitch"]),
    ("LFO", ["lfo_rate", "lfo_sync", "lfo_amount", "lfo_wave", "lfo_retrigger", "lfo_offset", "lfo_target",
             "gain"]),
]
PAGES = {
    "kick": DRUM_PAGES,
    "tom": DRUM_PAGES,
    "snare": [
        ("OSCILLATOR", ["@bank", "@patch", "osc_coarse", "osc_fine", "osc_wave", "osc_pwm", "noise_freq", "noise_mix"]),
        ("ENVELOPES", ["amp_attack", "amp_decay", "amp_slope", "amp_repeat", "pitch_decay", "pitch_slope",
                       "pitch_amount", "volume"]),
        ("TRANSIENT / MIX", ["trans_wave", "trans_volume", "trans_freq", "pan", "drive", "decimation",
                             "volume", "note_pitch"]),
        ("FILTER / VELOCITY", ["filter_freq", "filter_reso", "filter_type", "filter_drive", "velo_dest",
                               "velo_amount", "velo_volume", "volume"]),
        ("LFO", ["lfo_rate", "lfo_sync", "lfo_amount", "lfo_wave", "lfo_retrigger", "lfo_offset", "lfo_target",
                 "gain"]),
    ],
    "cymbal": [
        ("OSCILLATOR", ["@bank", "@patch", "osc_coarse", "osc_fine", "osc_wave", "osc_pwm", "volume", "pan"]),
        ("MOD OSC", ["mod1_freq", "mod2_freq", "mod1_gain", "mod2_gain", "mod1_wave", "mod2_wave", "drive",
                     "decimation"]),
        ("ENVELOPE / TRANSIENT", ["amp_attack", "amp_decay", "amp_repeat", "amp_slope", "trans_wave",
                                  "trans_volume", "trans_freq", "volume"]),
    ] + METAL_TAIL,
    "hihat": [
        ("OSCILLATOR", ["@bank", "@patch", "osc_coarse", "osc_fine", "osc_wave", "osc_pwm", "volume", "pan"]),
        ("MOD OSC", ["mod1_freq", "mod2_freq", "mod1_gain", "mod2_gain", "mod1_wave", "mod2_wave", "drive",
                     "decimation"]),
        ("ENVELOPE / TRANSIENT", ["amp_attack", "amp_decay", "amp_slope", "trans_wave", "trans_volume",
                                  "trans_freq", "volume", "pan"]),
        ("FILTER / VELOCITY", ["filter_freq", "filter_reso", "filter_type", "filter_drive", "velo_dest",
                               "velo_amount", "velo_volume", "note_pitch"]),
        ("LFO", ["lfo_rate", "lfo_sync", "lfo_amount", "lfo_wave", "lfo_retrigger", "lfo_offset", "lfo_target",
                 "gain"]),
    ],
    # Maquina Dredrum: levels/decays first, then one page per oscillator
    # (its 8 controls; mute only on SWITCHES), then the switches
    "dredrum": [
        ("MIX", ["@bank", "@patch", "osc1_level", "osc2_level", "osc3_level", "osc1_decay", "osc2_decay",
                 "osc3_decay"]),
    ] + [
        (f"OSC {n}", [f"osc{n}_wave", f"osc{n}_pitch", f"osc{n}_drop", f"osc{n}_decay", f"osc{n}_level",
                      f"osc{n}_track", f"osc{n}_octave", f"osc{n}_semi"]) for n in (1, 2, 3)
    ] + [
        ("SWITCHES", ["trig_mode", "click", "osc1_track", "osc2_track", "osc3_track", "osc1_mute",
                      "osc2_mute", "osc3_mute"]),
        ("MIX / OUT", ["gain", "osc1_level", "osc2_level", "osc3_level", "osc1_mute", "osc2_mute", "osc3_mute",
                       "trig_mode"]),
    ],
}

# Maquina Plethora on CLAP hosts (Bitwig): the whole module, one page per channel
PAGES["plethora"] = [
    ("A", ["@bank", "@patch", "a_algo", "a_x", "a_y", "a_ftype", "a_cutoff", "a_reso"]),
    ("A ENV / MIX", ["a_attack", "a_decay", "a_level", "a_mute", "b_level", "c_level", "env_sync", "trig_mode"]),
    ("B", ["b_algo", "b_x", "b_y", "b_ftype", "b_cutoff", "b_reso", "b_attack", "b_decay"]),
    ("C", ["c_source", "c_grit", "c_ftype", "c_cutoff", "c_reso", "c_attack", "c_decay", "c_level"]),
    ("MUTES", ["a_mute", "b_mute", "c_mute", "gain", "trig_mode", "a_level", "b_level", "c_level"]),
]

# Maquina Oneiroi / Oneiroi FX: the module's sections, SHIFT functions next
# to their knob, each effect with its dry/wet fader
_ONEIROI_FX_PAGES = [
    ("FILTER / RESO", ["flt_cutoff", "flt_reso", "flt_mode", "flt_pos", "res_tune", "res_feedback",
                       "res_dissonance", "mix_resonator"]),
    ("ECHO / AMBIENCE", ["echo_density", "echo_repeats", "echo_filter", "mix_echo", "amb_spacetime", "amb_decay",
                         "amb_autopan", "mix_ambience"]),
]
PAGES["oneiroi"] = [
    ("OSC / MIX", ["@bank", "@patch", "osc_pitch", "osc_detune", "vol_sine", "vol_osc2", "vol_looper", "env_drone"]),
    ("LOOPER", ["loop_speed", "loop_start", "loop_length", "loop_sos", "loop_filter", "loop_record", "loop_clear",
                "vol_looper"]),
] + _ONEIROI_FX_PAGES + [
    ("MOD / OSC", ["mod_level", "mod_speed", "mod_type", "osc_octave", "osc_unison", "osc2_mode", "mix_filter",
                   "sync"]),
    ("ENVELOPE", ["env_attack", "env_decay", "env_sustain", "env_release", "env_drone", "gain", "osc_pitch",
                  "osc_octave"]),
]
PAGES["oneiroi_fx"] = [
    ("INPUT / LOOPER", ["@bank", "@patch", "vol_input", "vol_looper", "loop_record", "loop_source", "loop_clear",
                        "sync"]),
    ("LOOPER", ["loop_speed", "loop_start", "loop_length", "loop_sos", "loop_filter", "loop_record", "vol_looper",
                "vol_input"]),
] + _ONEIROI_FX_PAGES + [
    ("MOD / MIX", ["mod_level", "mod_speed", "mod_type", "mix_filter", "mix_resonator", "mix_echo", "mix_ambience",
                   "gain"]),
]

# Maquina Klang: the big knobs + LPG first, then the envelope amounts and tuning
PAGES["klang"] = [
    ("SOUND", ["@bank", "@patch", "model", "harmonics", "timbre", "morph", "lpg_decay", "lpg_colour"]),
    ("ENV / TUNE", ["fm_env", "timbre_env", "morph_env", "lpg_mode", "coarse", "fine", "key_track", "gain"]),
    ("MIX", ["output", "gain", "model", "harmonics", "timbre", "morph", "lpg_decay", "coarse"]),
]
# Maquina Klong / Klong FX: the resonator's knobs, then tuning and output
PAGES["klong"] = [
    ("RESONATOR", ["@bank", "@patch", "model", "polyphony", "structure", "brightness", "damping", "position"]),
    ("TUNE / MIX", ["coarse", "fine", "output", "gain", "structure", "brightness", "damping", "position"]),
]
PAGES["klong_fx"] = [
    ("RESONATOR", ["@bank", "@patch", "model", "polyphony", "structure", "brightness", "damping", "position"]),
    ("TUNE / MIX", ["coarse", "fine", "note_source", "output", "gain", "structure", "damping", "position"]),
]
# Maquina Acida: the 303's knobs on one page (the panel's order), then the switches
PAGES["acida"] = [
    ("SYNTH", ["@bank", "@patch", "tune", "cutoff", "resonance", "env_mod", "decay", "accent"]),
    ("WAVE / MIX", ["waveform", "engine", "accent_vel", "gain", "cutoff", "resonance", "env_mod", "decay"]),
]
# Maquina Acida FX: the inserts, then the delay
PAGES["acida_fx"] = [
    ("DIST / PCF", ["@bank", "@patch", "dist_amount", "dist_shape", "pcf_freq", "pcf_reso", "pcf_amount",
                    "pcf_decay"]),
    ("PCF / COMP", ["dist_on", "pcf_on", "pcf_wave", "pcf_mode", "comp_on", "comp_amount", "comp_threshold",
                    "gain"]),
    ("DELAY", ["delay_on", "delay_send", "delay_steps", "delay_mode", "delay_feedback", "delay_pan", "dist_amount",
               "pcf_freq"]),
]
# Maquina BL-101: the panel's sections in its order (MODULATOR, VCO, SOURCE
# MIXER, VCF, VCA, ENV), then voicing, chord memory, the DRAW steps (one
# encoder per step) and CHOP (a mask selector per source)
PAGES["bl101"] = [
    ("MOD / VCO", ["@bank", "@patch", "modulator_rate", "modulator_wave", "vco_mod", "vco_range", "vco_pw",
                   "vco_pwm_src"]),
    ("MIXER", ["mix_pulse", "mix_saw", "mix_sub", "mix_sub_type", "mix_noise", "mix_noise_type", "vco_fine",
               "patch_level"]),
    ("VCF / VCA", ["vcf_freq", "vcf_res", "vcf_env", "vcf_mod", "vcf_kybd", "vca_mode", "env_trigger", "gain"]),
    ("ENV / LFO", ["adsr_attack", "adsr_decay", "adsr_sustain", "adsr_release", "modulator_sync",
                   "modulator_fast", "modulator_trig", "porta_time"]),
    ("VOICE", ["voice_mode", "porta_mode", "porta_time", "transpose", "bend_vco", "bend_vcf", "stereo_spread",
               "unison_detune"]),
    ("CHORD", ["chord2_on", "chord2_shift", "chord3_on", "chord3_shift", "chord4_on", "chord4_shift", "voice_mode",
               "transpose"]),
    ("DRAW 1-8", [f"draw_{k}" for k in range(1, 9)]),
    ("DRAW 9-16", [f"draw_{k}" for k in range(9, 17)]),
    ("CHOP", ["chop_overtone", "chop_comb", "chop_mask_sqr", "chop_mask_saw", "chop_mask_sub", "chop_mask_noise",
              "draw_mode", "draw_mult"]),
]
# Maquina BL-101 FX
PAGES["bl101_fx"] = [
    ("CHORUS / DELAY", ["@bank", "@patch", "chorus_mode", "dly_level", "dly_time", "dly_feedback", "dly_sync",
                        "lofi_mode"]),
    ("REVERB / LO-FI", ["rev_level", "rev_time", "rev_type", "rev_predelay", "lofi_amount", "lofi_mix", "lofi_mode",
                        "gain"]),
]

# Maquina LA-50: per tone the sound's main knobs (partial 1 / 2 side by side), then the patch;
# everything else (D-50 detail) is edited in the editor: OFF_PAGE["la50"]
def _la50_tone(t, name):
    return [
        (f"{name} TVF", [f"{t}_p1_tvf_cutoff", f"{t}_p1_tvf_reso", f"{t}_p1_tvf_env_depth", f"{t}_p1_tvf_lfo_depth",
                         f"{t}_p2_tvf_cutoff", f"{t}_p2_tvf_reso", f"{t}_p2_tvf_env_depth", f"{t}_p2_tvf_lfo_depth"]),
        (f"{name} TVF ENV", [f"{t}_p1_tvf_t1", f"{t}_p1_tvf_t2", f"{t}_p1_tvf_sus", f"{t}_p1_tvf_t5",
                             f"{t}_p2_tvf_t1", f"{t}_p2_tvf_t2", f"{t}_p2_tvf_sus", f"{t}_p2_tvf_t5"]),
        (f"{name} TVA ENV", [f"{t}_p1_tva_t1", f"{t}_p1_tva_t2", f"{t}_p1_tva_sus", f"{t}_p1_tva_t5",
                             f"{t}_p2_tva_t1", f"{t}_p2_tva_t2", f"{t}_p2_tva_sus", f"{t}_p2_tva_t5"]),
        (f"{name} WG", [f"{t}_p1_wg_waveform", f"{t}_p1_wg_pcm_wave", f"{t}_p1_wg_pw", f"{t}_p1_tva_level",
                        f"{t}_p2_wg_waveform", f"{t}_p2_wg_pcm_wave", f"{t}_p2_wg_pw", f"{t}_p2_tva_level"]),
        (f"{name} COMMON", [f"{t}_structure", f"{t}_partial_balance", f"{t}_partial_mute", f"{t}_lfo1_rate",
                            f"{t}_pmod_lfo", f"{t}_chorus_type", f"{t}_chorus_balance", f"{t}_lfo1_wave"]),
    ]


PAGES["la50"] = [
    ("PATCH", ["@bank", "@patch", "patch_key_mode", "patch_tone_balance", "patch_reverb_type", "patch_reverb_balance",
               "patch_total_volume", "gain"]),
] + _la50_tone("u", "UPPER") + _la50_tone("l", "LOWER") + [
    ("PLAY", ["patch_split_point", "patch_bender_range", "patch_after_bend", "patch_porta_time", "patch_porta_mode",
              "patch_hold_mode", "patch_u_key_shift", "patch_l_key_shift"]),
]

# Maquina Strings: the strings, the wave layer, filter + blend motion, amp + effects, then vibrato,
# unison and the rest (provisional until the engine is in)
PAGES["strings"] = [
    ("STRINGS", ["@bank", "@patch", "register", "shape", "detune", "tone", "blend", "keys"]),
    ("WAVE", ["wave_bank", "wave_x", "wave_y", "wave_octave", "wave_lfo_rate", "wave_lfo_depth", "wave_env_pos",
              "layer_detune"]),
    ("FILTER / BLEND", ["filter_mode", "filter_cutoff", "filter_reso", "filter_env", "filter_keytrack",
                        "blend_shift", "blend_time", "blend_velo"]),
    ("AMP / FX", ["attack", "decay", "sustain", "release", "fx_mode", "fx_amount", "reverb", "gain"]),
    ("VIBRATO / MORE", ["vibrato", "vib_depth", "vib_delay", "velocity", "fx_slow", "fx_fast", "wave_unison",
                        "wave_spread"]),
    ("MIXER", ["strings_on", "strings_level", "wave_on", "wave_level", "blend", "fx_route", "fx_on", "gain"]),
]

# Maquina Aether: generator, processor, shimmer, VCA/play, modulation, chaos mods, 4-slot matrix (10 pages)
PAGES["aether"] = [
    ("GENERATOR", ["@bank", "@patch", "algorithm", "basis", "morph", "warp", "span", "scan"]),
    ("PROCESSOR", ["fuse", "field", "time", "form", "cell", "seed", "feed", "mix"]),
    ("SHIMMER", ["shimmer_on", "shimmer_mix", "shimmer_pitch", "shimmer_decay", "shimmer_tone", "sync", "proc_mode",
                 "gain"]),
    ("VCA / PLAY", ["mode", "level", "attack", "release", "glide", "octave", "key_track", "tune_fine"]),
    ("MOD SOURCE", ["lfo_on", "mod_norm", "lfo_rate", "lfo_wave", "lfo_depth", "env_depth", "velocity", "at_depth"]),
    ("MOD QUICK", ["mod_morph", "mod_basis", "mod_field", "mod_time", "mod_form", "shimmer_on", "mix", "gain"]),
    ("SHIFT / ATTRACT", ["rng_on", "rng_mode", "rng_rate", "rng_chaos", "rng_slew", "sloth_on", "sloth_speed",
                         "sloth_bal"]),
    ("WANDER", ["wog_on", "wog_mode", "wog_rate", "wog_ego", "wog_lag", "rng_on", "sloth_on", "gain"]),
    ("MATRIX 1-2", ["m1_src", "m1_dst", "m1_amt", "m1_off", "m2_src", "m2_dst", "m2_amt", "m2_off"]),
    ("MATRIX 3-4", ["m3_src", "m3_dst", "m3_amt", "m3_off", "m4_src", "m4_dst", "m4_amt", "m4_off"]),
]
# Maquina Aether FX: spatial/freq-shift processor, input/feedback, optional shimmer, modulation (5 pages)
PAGES["aether_fx"] = [
    ("PROCESSOR", ["@bank", "@patch", "fx_mode", "field", "time", "form", "cell", "mix"]),
    ("INPUT / FB", ["in_gain", "input_mode", "soft_clip", "fuse", "seed", "feed", "sync", "gain"]),
    ("SHIMMER", ["shimmer_on", "shimmer_mix", "shimmer_pitch", "shimmer_decay", "shimmer_tone", "field", "mix",
                 "gain"]),
    ("MOD SOURCE", ["lfo_on", "mod_norm", "lfo_rate", "lfo_wave", "lfo_depth", "env_sens", "soft_clip", "gain"]),
    ("MOD MATRIX", ["mod_field", "mod_time", "mod_form", "mod_cell", "mod_feed", "shimmer_on", "mix", "gain"]),
]
# Maquina Spice: Open303 diode-ladder acid bass synth + Devilfish mods (3 pages)
PAGES["spice"] = [
    ("SYNTH", ["@bank", "@patch", "cutoff", "resonance", "env_mod", "decay", "accent", "waveform"]),
    ("DEVILFISH", ["filter_mode", "slide_time", "accent_decay", "amp_sustain", "feedback_hpf", "square_drive",
                   "tune", "gain"]),
    ("PLAY / MIX", ["waveform", "filter_mode", "tune", "accent_vel", "gain", "cutoff", "resonance", "decay"]),
]
# Maquina Array: Beads-inspired granular / delay / reverb / Plaits wavetable processor (3 pages)
PAGES["array"] = [
    ("GRAIN", ["@bank", "@patch", "time", "density", "size", "shape", "pitch", "dry_wet"]),
    ("RANDOM / FX", ["rand_time", "rand_size", "rand_shape", "rand_pitch", "feedback", "reverb", "quality", "freeze"]),
    ("SOURCE / MIX", ["source", "wt_bank", "seed_mode", "sync", "in_gain", "stereo", "midi_pitch", "gain"]),
]
# Maquina Nebel: Clouds Superparasites 8-mode processor (Oliverb, Looping Delay, Beat-Repeat, etc.)
PAGES["nebel"] = [
    ("TEXTURE", ["@bank", "@patch", "mode", "position", "size", "pitch", "density", "texture"]),
    ("BLEND / FX", ["dry_wet", "stereo", "feedback", "reverb", "quality", "freeze", "sync", "gain"]),
    ("PLAY / MODE", ["mode", "quality", "reverse", "freeze", "sync", "in_gain", "midi_pitch", "gain"]),
]
# Maquina Elektron Drum series (TRX / EFM / E12 / PI)
for _ed in ("drum_trx", "drum_efm", "drum_e12", "drum_pi"):
    PAGES[_ed] = [
        ("SYNTH", ["@bank", "@patch", "ed_model", "ed_s1", "ed_s2", "ed_s3", "ed_s4", "ed_s5"]),
        ("SYNTH / MIX", ["ed_s5", "ed_s6", "ed_s7", "ed_s8", "ed_dist", "ed_vol", "ed_pan", "gain"]),
        ("TRACK FX", ["ed_am_d", "ed_am_r", "ed_eq_f", "ed_eq_g", "ed_flt_b", "ed_flt_w", "ed_flt_q", "ed_srr"]),
        ("LFO / SEND", ["ed_del_send", "ed_rev_send", "ed_lfo_spd", "ed_lfo_dpth", "ed_lfo_shp", "ed_lfo_dest", "ed_lfo_w1", "ed_lfo_w2"]),
        ("PLAY", ["ed_model", "ed_lfo_mode", "ed_key_track", "ed_dist", "ed_flt_b", "ed_flt_w", "ed_vol", "gain"]),
    ]
PAGES["drum_fx"] = [
    ("INPUT", ["@bank", "@patch", "ed_model", "ed_s1", "ed_s2", "ed_s3", "ed_s4", "ed_s5"]),
    ("INPUT / SEND", ["ed_s5", "ed_s6", "ed_s7", "ed_s8", "ed_dist", "ed_del_send", "ed_rev_send", "gain"]),
    ("TRACK FX", ["ed_am_d", "ed_am_r", "ed_eq_f", "ed_eq_g", "ed_flt_b", "ed_flt_w", "ed_flt_q", "ed_srr"]),
    ("DELAY", ["ed_mdel_time", "ed_mdel_mod", "ed_mdel_mfrq", "ed_mdel_fb", "ed_mdel_fltf", "ed_mdel_fltw", "ed_mdel_mono", "ed_mdel_lev"]),
    ("REVERB", ["ed_mrev_dvol", "ed_mrev_pred", "ed_mrev_dec", "ed_mrev_damp", "ed_mrev_hpf", "ed_mrev_lpf", "ed_mrev_gate", "ed_mrev_lev"]),
    ("MASTER EQ", ["ed_meq_lf", "ed_meq_lg", "ed_meq_hf", "ed_meq_hg", "ed_meq_pf", "ed_meq_pg", "ed_meq_pq", "ed_meq_gn"]),
    ("DYNAMIX", ["ed_mdyn_atk", "ed_mdyn_rel", "ed_mdyn_trsh", "ed_mdyn_rat", "ed_mdyn_knee", "ed_mdyn_hpf", "ed_mdyn_out", "ed_mdyn_mix"]),
]
_MM_COMMON = [
    ("SYNTH", ["em_s1", "em_s2", "em_s3", "em_s4", "em_s5", "em_s6", "em_s7", "em_s8"]),
    ("AMP", ["em_amp_atk", "em_amp_hold", "em_amp_dec", "em_amp_rel", "em_amp_dist", "em_amp_vol", "em_amp_pan", "em_amp_port"]),
    ("FILTER", ["em_flt_base", "em_flt_wdth", "em_flt_hpq", "em_flt_lpq", "em_flt_atk", "em_flt_dec", "em_flt_bofs", "em_flt_wofs"]),
    ("EFFECTS", ["em_fx_eqf", "em_fx_eqg", "em_fx_srr", "em_fx_dt", "em_fx_ds", "em_fx_dfb", "em_fx_db", "em_fx_dw"]),
    ("LFO 1", ["em_lfo1_pg", "em_lfo1_dst", "em_lfo1_trg", "em_lfo1_wav", "em_lfo1_mlt", "em_lfo1_spd", "em_lfo1_int", "em_lfo1_dpt"]),
    ("LFO 2", ["em_lfo2_pg", "em_lfo2_dst", "em_lfo2_trg", "em_lfo2_wav", "em_lfo2_mlt", "em_lfo2_spd", "em_lfo2_int", "em_lfo2_dpt"]),
    ("LFO 3", ["em_lfo3_pg", "em_lfo3_dst", "em_lfo3_trg", "em_lfo3_wav", "em_lfo3_mlt", "em_lfo3_spd", "em_lfo3_int", "em_lfo3_dpt"]),
]
for _em in ("mono_sw", "mono_fm", "mono_digi"):
    PAGES[_em] = [
        ("MAIN", ["@bank", "@patch", "em_model", "em_voicing", "em_s1", "em_s2", "em_s3", "em_s4"]),
    ] + _MM_COMMON + [
        ("MIX", ["em_model", "em_voicing", "em_amp_vol", "em_amp_dist", "em_flt_base", "em_flt_wdth", "em_fx_ds", "gain"]),
    ]
for _em in ("mono_sid", "mono_vo"):
    PAGES[_em] = [
        ("MAIN", ["@bank", "@patch", "em_voicing", "em_s1", "em_s2", "em_s3", "em_s4", "em_s5"]),
    ] + _MM_COMMON + [
        ("MIX", ["em_voicing", "em_amp_vol", "em_amp_dist", "em_flt_base", "em_flt_wdth", "em_fx_ds", "em_amp_pan", "gain"]),
    ]
PAGES["mono_fx"] = [
    ("MAIN", ["@bank", "@patch", "em_model", "em_s1", "em_s2", "em_s3", "em_s4", "em_s5"]),
] + _MM_COMMON + [
    ("MIX", ["em_model", "em_amp_vol", "em_amp_dist", "em_flt_base", "em_flt_wdth", "em_fx_ds", "em_amp_pan", "gain"]),
]
PAGES["drum"] = [
    ("MIXER 1-8", ["@bank", "@patch", "t1_lev", "t2_lev", "t3_lev", "t4_lev", "t5_lev", "t6_lev"]),
    ("MIXER 9-16", ["t7_lev", "t8_lev", "t9_lev", "t10_lev", "t11_lev", "t12_lev", "t13_lev", "t14_lev"]),
    ("MUTES 1-8", ["t1_mute", "t2_mute", "t3_mute", "t4_mute", "t5_mute", "t6_mute", "t7_mute", "t8_mute"]),
    ("MUTES 9-16", ["t9_mute", "t10_mute", "t11_mute", "t12_mute", "t13_mute", "t14_mute", "t15_mute", "t16_mute"]),
    ("T1 BD", ["t1_model", "t1_s1", "t1_s2", "t1_s3", "t1_s4", "t1_dist", "t1_del_send", "t1_rev_send"]),
    ("T2 SD", ["t2_model", "t2_s1", "t2_s2", "t2_s3", "t2_s4", "t2_dist", "t2_del_send", "t2_rev_send"]),
    ("T6 CP / T7 CH", ["t6_model", "t6_s1", "t6_s2", "t6_rev_send", "t7_model", "t7_s1", "t7_s2", "t7_del_send"]),
    ("DELAY", ["ed_mdel_time", "ed_mdel_mod", "ed_mdel_mfrq", "ed_mdel_fb", "ed_mdel_fltf", "ed_mdel_fltw", "ed_mdel_mono", "ed_mdel_lev"]),
    ("REVERB", ["ed_mrev_dvol", "ed_mrev_pred", "ed_mrev_dec", "ed_mrev_damp", "ed_mrev_hpf", "ed_mrev_lpf", "ed_mrev_gate", "ed_mrev_lev"]),
    ("MASTER EQ", ["ed_meq_lf", "ed_meq_lg", "ed_meq_hf", "ed_meq_hg", "ed_meq_pf", "ed_meq_pg", "ed_meq_pq", "ed_meq_gn"]),
    ("DYNAMIX", ["ed_mdyn_atk", "ed_mdyn_rel", "ed_mdyn_trsh", "ed_mdyn_rat", "ed_mdyn_knee", "ed_mdyn_hpf", "ed_mdyn_out", "ed_mdyn_mix"]),
    ("MASTER MIX", ["t15_lev", "t16_lev", "ed_mdel_lev", "ed_mrev_lev", "ed_meq_gn", "ed_mdyn_out", "ed_mdyn_mix", "gain"]),
]
PAGES["mono"] = [
    ("MIXER", ["@bank", "@patch", "mm_voicing", "t1_lev", "t2_lev", "t3_lev", "t4_lev", "t5_lev"]),
    ("T1 SYNTH", ["t1_model", "t1_s1", "t1_s2", "t1_s3", "t1_s4", "t1_s5", "t1_s6", "t1_s7"]),
    ("T1 AMP / FLT", ["t1_amp_atk", "t1_amp_dec", "t1_amp_rel", "t1_amp_dist", "t1_flt_base", "t1_flt_wdth", "t1_flt_lpq", "t1_fx_ds"]),
    ("T2 SYNTH / FLT", ["t2_model", "t2_s1", "t2_s2", "t2_s3", "t2_s4", "t2_flt_base", "t2_flt_wdth", "t2_fx_ds"]),
    ("T3 / T4", ["t3_model", "t3_s1", "t3_s2", "t3_flt_wdth", "t4_model", "t4_s1", "t4_s2", "t4_flt_wdth"]),
    ("T5 / T6 FX", ["t5_model", "t5_s1", "t5_flt_wdth", "t6_model", "t6_s1", "t6_s2", "t6_s7", "gain"]),
    ("MUTES", ["t1_mute", "t2_mute", "t3_mute", "t4_mute", "t5_mute", "t6_mute", "t6_lev", "gain"]),
]

# Machinista profiles that differ from PAGES: only these pages, and the
# profile (and its preset banks) only holds the parameters on them; the rest
# keep their defaults. Maquina Plethora on Machinista = channel A only (B and
# C default to Level 0, so they are silent and not computed).
MACHINISTA_PAGES = {
    "plethora": [
        ("A", ["@bank", "@patch", "a_algo", "a_x", "a_y", "a_ftype", "a_cutoff", "a_reso"]),
        ("A ENV", ["a_attack", "a_decay", "a_level", "a_mute", "trig_mode", "a_x", "a_y", "gain"]),
    ],
}

# parameters deliberately on no page: Maquina BL-101's Custom CHOP mask bytes
# (presets carry them; the editor's grid edits them, an encoder can't)
OFF_PAGE = {
    "bl101": {f"chop_bits_{s}_{h}" for s in ("sqr", "saw", "sub", "noise") for h in ("lo", "hi")},
    "la50": None,  # filled below: everything not on PAGES["la50"]
}

# Maquina BL-101 on Machinista: its pages plus one more for the Custom CHOP mask
# bytes (Machinista wants every profile parameter on a page; crude by encoder,
# but reachable from the Maschine and the Push)
MACHINISTA_PAGES["bl101"] = PAGES["bl101"] + [
    ("CHOP", [f"chop_bits_{s}_{h}" for s in ("sqr", "saw", "sub", "noise") for h in ("lo", "hi")]),
]

# parameters taking the "@bank"/"@patch" slots on CLAP pages (hosts browse presets themselves)
CLAP_FILL = {
    "kick": ["drive", "decimation"],
    "tom": ["drive", "decimation"],
    "snare": ["volume", "pan"],
    "cymbal": ["drive", "decimation"],
    "hihat": ["drive", "decimation"],
    "dredrum": ["trig_mode", "click"],
    "plethora": ["a_level", "a_decay"],
    "oneiroi": ["mix_echo", "mix_ambience"],
    "oneiroi_fx": ["mix_echo", "mix_ambience"],
    "klang": ["coarse", "fine"],
    "klong": ["coarse", "fine"],
    "klong_fx": ["coarse", "note_source"],
    "acida": ["waveform", "gain"],
    "acida_fx": ["dist_on", "pcf_on"],
    "bl101": ["modulator_sync", "modulator_fast"],
    "bl101_fx": ["rev_level", "rev_type"],
    "la50": ["u_p1_tvf_cutoff", "l_p1_tvf_cutoff"],
    "strings": ["vibrato", "vib_delay"],
    "aether": ["field", "mix"],
    "aether_fx": ["feed", "shimmer_on"],
    "spice": ["tune", "gain"],
    "array": ["feedback", "reverb"],
    "nebel": ["dry_wet", "feedback"],
    "drum_trx": ["ed_s6", "ed_s7"],
    "drum_efm": ["ed_s6", "ed_s7"],
    "drum_e12": ["ed_s6", "ed_s7"],
    "drum_pi": ["ed_s6", "ed_s7"],
    "drum_fx": ["ed_del_send", "ed_rev_send"],
    "mono_sw": ["em_flt_base", "em_flt_wdth"],
    "mono_sid": ["em_flt_base", "em_flt_wdth"],
    "mono_fm": ["em_flt_base", "em_flt_wdth"],
    "mono_vo": ["em_flt_base", "em_flt_wdth"],
    "mono_digi": ["em_flt_base", "em_flt_wdth"],
    "mono_fx": ["em_flt_base", "em_flt_wdth"],
    "drum": ["t15_lev", "gain"],
    "mono": ["t6_lev", "gain"],
}


def _la50_off_page():
    import la50_layout
    on = {c for _, controls in PAGES["la50"] for c in controls}
    return {p["symbol"] for p in la50_layout.params()} - on


def _elektron_all_off_page(voice):
    import gen_params
    params, _ = gen_params.elektron_drum_all_params() if voice == "drum" else gen_params.elektron_mono_all_params()
    on = {c for _, controls in PAGES[voice] for c in controls}
    return {p["symbol"] for p in params} - on


OFF_PAGE["la50"] = _la50_off_page()
OFF_PAGE["drum"] = _elektron_all_off_page("drum")
OFF_PAGE["mono"] = _elektron_all_off_page("mono")

# MIDI PC (On/Off) and Program (an output): on no page, in every voice. Hosts
# show them generically (e.g. Zynthian in the Mix port group); MIDI Bank Select /
# Program Change is set up once, not played from an encoder (common/ProgramMap.hpp).
for _v in PAGES:
    OFF_PAGE[_v] = (OFF_PAGE.get(_v) or set()) | {"midi_pc", "midi_program"}


def clap_pages(voice):
    """PAGES[voice] with the "@" slots dropped and CLAP_FILL[voice] appended to their page."""
    pages = []
    for title, controls in PAGES[voice]:
        if any(c.startswith("@") for c in controls):
            controls = [c for c in controls if not c.startswith("@")] + CLAP_FILL[voice]
        pages.append((title, list(controls)))
    return pages
