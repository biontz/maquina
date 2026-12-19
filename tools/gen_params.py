#!/usr/bin/env python3
"""
gen_params.py - build the plugins' parameter tables from the LXR firmware.

Reads the firmware's own UI tables, so every plugin exposes exactly the
parameters, ranges, option lists and page layout of the hardware voice:

  Inc/menu/menuPages.h   per-voice menu pages (8 slots each)  -> params + pages
  Src/menu/menu.c        parameter_dtypes[]                    -> ranges/kinds
  Inc/menu/MenuText.h    option name arrays                     -> enum labels
  Src/menu/Cc2Text.c     modTargets[], modTargetVoiceOffsets    -> mod targets
  Inc/Parameters.h       ParamEnums                             -> numbers (via cc)

Outputs (checked in, regenerate after a firmware update):
  common/VoiceTables.generated.hpp
  machinista/layout.json   (pages per plugin; used by gen_machinista_profiles.py)

LV2 symbols are API: hosts and Machinista profiles store them. SYMBOLS below
pins them; never rename an existing one.

Maquina Dredrum is not an LXR voice: its table is DREDRUM below (the
Dredrum firmware has no UI tables, only 3 x 5 pot/button values plus the
CLICK switch). It is appended after the LXR voices, then Maquina Plethora
(PLETHORA below; algorithm list from befaco/plethora/third_party/noise-plethora Banks_Def.hpp),
then Maquina Oneiroi and Oneiroi FX (oneiroi_params below).
"""
import json
import math
import os
import re
import subprocess
import sys
import tempfile

from layout import COMMON, DRUM02, LXR_FW, PLETHORA, ROOT

FW = os.path.join(LXR_FW, "Core")

PLUGINS = [
    # id, display name, engine voice, menu page
    ("kick", "Kick", 0, 0),
    ("tom", "Tom", 1, 1),
    ("snare", "Snare", 3, 3),
    ("cymbal", "Cymbal", 4, 4),
    ("hihat", "HiHat", 5, 5),
]

PAGE_TITLES = ["OSC", "AMP EG", "MOD", "FM", "TRANSIENT", "FILTER", "LFO", "MIX"]
PAGE_TITLES_METAL = {3: "MOD OSC"}  # cymbal / hihat page 4

# (page, TEXT_ key, occurrence) -> (symbol, name). Occurrence counts repeats of
# the same TEXT_ on one page (the two mod-osc waveforms).
SYMBOLS = {
    (0, "COARSE", 0): ("osc_coarse", "Osc Coarse"),
    (0, "FINE", 0): ("osc_fine", "Osc Fine"),
    (0, "WAVEFORM", 0): ("osc_wave", "Osc Wave"),
    (0, "PWM", 0): ("osc_pwm", "Osc PWM"),
    (0, "NOISE", 0): ("noise_freq", "Noise Freq"),
    (0, "MIX", 0): ("noise_mix", "Noise Mix"),
    (1, "ATTACK", 0): ("amp_attack", "Amp Attack"),
    (1, "DECAY", 0): ("amp_decay", "Amp Decay"),
    # HiHat: one decay (the plugin plays the closed-hat trigger; no Closed/Open)
    (1, "DECAY_CLOSED", 0): ("amp_decay", "Amp Decay"),
    (1, "REPEAT", 0): ("amp_repeat", "Amp Repeat"),
    (1, "EG_SLOPE", 0): ("amp_slope", "Amp Slope"),
    (2, "PITCH_DECAY", 0): ("pitch_decay", "Pitch Decay"),
    (2, "EG_SLOPE", 0): ("pitch_slope", "Pitch Slope"),
    (2, "MOD_AMOUNT", 0): ("pitch_amount", "Pitch Amount"),
    (2, "VEL_DEST", 0): ("velo_dest", "Velocity Dest"),
    (2, "VEL_AMT", 0): ("velo_amount", "Velocity Amount"),
    (2, "VEL_MOD_VOL", 0): ("velo_volume", "Velocity > Vol"),
    (3, "FM_AMOUNT", 0): ("fm_amount", "FM Amount"),
    (3, "FM_FREQ", 0): ("fm_freq", "FM Freq"),
    (3, "WAVEFORM", 0): ("fm_wave", "FM Wave"),
    (3, "MODE", 0): ("fm_mode", "FM Mode"),
    (3, "MOD_OSC1_FREQ", 0): ("mod1_freq", "Mod1 Freq"),
    (3, "MOD_OSC2_FREQ", 0): ("mod2_freq", "Mod2 Freq"),
    (3, "MOD_OSC1_GAIN", 0): ("mod1_gain", "Mod1 Gain"),
    (3, "MOD_OSC2_GAIN", 0): ("mod2_gain", "Mod2 Gain"),
    (3, "WAVEFORM", 1): ("mod2_wave", "Mod2 Wave"),
    (4, "TRANSIENT_WAVE", 0): ("trans_wave", "Transient Wave"),
    (4, "TRANSIENT_VOLUME", 0): ("trans_volume", "Transient Vol"),
    (4, "TRANSIENT_FREQ", 0): ("trans_freq", "Transient Freq"),
    (5, "FILTER_F", 0): ("filter_freq", "Filter Freq"),
    (5, "FILTER_RESO", 0): ("filter_reso", "Filter Reso"),
    (5, "FILTER_TYPE", 0): ("filter_type", "Filter Type"),
    (5, "FILTER_DRIVE", 0): ("filter_drive", "Filter Drive"),
    (6, "FREQ_LFO", 0): ("lfo_rate", "LFO Rate"),
    (6, "SYNC_LFO", 0): ("lfo_sync", "LFO Sync"),
    (6, "MOD_LFO", 0): ("lfo_amount", "LFO Amount"),
    (6, "WAVE_LFO", 0): ("lfo_wave", "LFO Wave"),
    (6, "RETRIGGER_LFO", 0): ("lfo_retrigger", "LFO Retrigger"),
    (6, "OFFSET_LFO", 0): ("lfo_offset", "LFO Phase"),
    (6, "TARGET_LFO", 0): ("lfo_target", "LFO Target"),
    (7, "VOLUME", 0): ("volume", "Volume"),
    (7, "PAN", 0): ("pan", "Pan"),
    (7, "SAMPLE_RATE", 0): ("decimation", "Sample Rate"),
    (7, "DRIVE", 0): ("drive", "Drive"),
}
# Names shown by hosts (Bitwig remote knobs cut at ~9 characters, Machinista
# displays are small). The long names above stay the modulation-target labels,
# which preset files store (lfo_target = Filter Freq). Max 9 characters.
SHORT_NAMES = {
    "osc_coarse": "Coarse", "osc_fine": "Fine", "osc_wave": "Wave", "osc_pwm": "PWM",
    "noise_freq": "Noise Frq", "noise_mix": "Noise Mix",
    "amp_attack": "Attack", "amp_decay": "Decay", "amp_repeat": "Repeat", "amp_slope": "Slope",
    "pitch_decay": "Pitch Dec", "pitch_slope": "Pitch Slp", "pitch_amount": "Pitch Amt",
    "velo_dest": "Velo Dest", "velo_amount": "Velo Amt", "velo_volume": "Velo>Vol",
    "fm_amount": "FM Amt", "fm_freq": "FM Freq", "fm_wave": "FM Wave", "fm_mode": "FM Mode",
    "mod1_freq": "1 Freq", "mod2_freq": "2 Freq", "mod1_gain": "1 Gain", "mod2_gain": "2 Gain",
    "mod1_wave": "1 Wave", "mod2_wave": "2 Wave",
    "trans_wave": "T Wave", "trans_volume": "T Vol", "trans_freq": "T Freq",
    "filter_freq": "Cutoff", "filter_reso": "Reso", "filter_type": "Flt Type", "filter_drive": "Flt Drive",
    "lfo_rate": "LFO Rate", "lfo_sync": "LFO Sync", "lfo_amount": "LFO Amt", "lfo_wave": "LFO Wave",
    "lfo_retrigger": "LFO Retrg", "lfo_offset": "LFO Phase", "lfo_target": "LFO Dest",
    "volume": "Volume", "pan": "Pan", "decimation": "Decimate", "drive": "Drive",
}
MAX_SHORT_NAME = 9

# Mod-osc page of cymbal/hihat: its first WAVEFORM is mod osc 1.
SYMBOLS_METAL = {(3, "WAVEFORM", 0): ("mod1_wave", "Mod1 Wave")}

# Hardware-only entries left out of a single-voice plugin. NOTE is the
# hardware's per-voice MIDI trigger note: in a DAW every note triggers
# (PAR_MIDI_NOTE stays 0 = Any); Key Track (ExtraParams.hpp) sets the pitch.
EXCLUDE_TEXT = {"AUDIO_OUT", "PAT_LENGTH", "MIDI_CHANNEL", "TARGET_VOICE_LFO", "NOTE"}

# Parameters a voice has but its menu pages do not show:
# pid -> [(page, PAR_, (symbol, name), DTYPE_)]. The hihat's PAR_VELOD6_OPEN is
# not one: the plugin only plays the closed-hat trigger, with its Amp Decay.
EXTRA = {}

LONG_LABELS = {
    "waveformNames": ["Sine", "Triangle", "Saw", "Square", "Noise", "PWM"],
    "filterTypes": ["Lowpass", "Highpass", "Bandpass", "Unity BP", "Notch", "Peak", "Lowpass 2", "Off"],
    "lfoWaveNames": ["Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random", "Exp Up", "Exp Down"],
    "syncRateNames": ["Off", "4/1", "2/1", "1/1", "1/2", "1/3", "1/4", "1/6", "1/8", "1/12", "1/16", "1/32"],
    "transientNames": ["Snap", "Offset", "Click", "Click 2", "Tick", "Kick", "Rim", "Drop", "Hat",
                       "Clap", "Kick 2", "Snare", "Tom", "Snap 2"],
    "mixFmNames": ["FM", "Mix"],
}
MENU_ARRAYS = {
    "MENU_WAVEFORM": "waveformNames",
    "MENU_FILTER": "filterTypes",
    "MENU_LFO_WAVES": "lfoWaveNames",
    "MENU_SYNC_RATES": "syncRateNames",
    "MENU_TRANS": "transientNames",
    "MENU_MIX_FM": "mixFmNames",
    "MENU_RETRIGGER": None,  # mapped to Off/On (retrigger on own voice)
}
# PM63 parameters shown as value-60 instead of value-63 (menu.c)
PM60 = re.compile(r"PAR_(COARSE\d|FM_FREQ\d|MOD_OSC_F[12](_CYM)?)$")

# ---------------------------------------------------------------------------
# Maquina Dredrum (euro-modules/dredrum/engine/, euro-modules/dredrum/third_party/dredrum). Engine voice number
# kDredrumVoice in VoiceTypes.hpp. Pages: 0..2 = oscillator 1..3, 3 = mode.
# Values are the firmware's own 0..255 (8-bit ADC) per pot.
DREDRUM_VOICE = 16
DREDRUM_WAVES = ["Sine", "Square", "Saw", "Noise"]
DREDRUM_PAGE_TITLES = ["OSC 1", "OSC 2", "OSC 3", "MODE"]
# Init sound (the module boots with whatever its EEPROM holds): a sine kick
# on oscillator 1; oscillators 2 and 3 set up for a noise / click layer.
DREDRUM_INIT = {
    1: dict(wave=0, pitch=20, drop=110, decay=190, level=255),
    2: dict(wave=3, pitch=128, drop=0, decay=0, level=0),
    3: dict(wave=1, pitch=160, drop=0, decay=0, level=0),
}


# ---------------------------------------------------------------------------
# Maquina Plethora (Befaco Noise Plethora, VCV port in befaco/plethora/third_party/noise-plethora).
# Engine voice number kPlethoraVoice in VoiceTypes.hpp. Pages: 0..2 = channel
# A, B, C, 3 = global. Knobs 0..127 map onto the module's 0..1 controls.
PLETHORA_VOICE = 17
PLETHORA_PAGE_TITLES = ["A", "B", "C", "GLOBAL"]
PLETHORA_BANKS_DEF = os.path.join(PLETHORA, "third_party", "noise-plethora", "src", "noise-plethora", "plugins",
                                  "Banks_Def.hpp")


def plethora_algorithms():
    """["1-01 radioOhNo", ...] in bank/program order (the module's 3 banks + the VCV port's)."""
    s = open(PLETHORA_BANKS_DEF).read()
    out = []
    for bank, body in re.findall(r"#define BANKS_DEF_(\d+) \{(.*?)\n\s*\}", s, re.S):
        names = re.findall(r'\{ "(\w+)", [0-9.]+ \}', body)
        out += [f"{bank}-{i + 1:02d} {n}" for i, n in enumerate(names)]
    if len(out) != 60:
        sys.exit(f"{PLETHORA_BANKS_DEF}: expected 60 algorithms, found {len(out)}")
    return out


def plethora_params():
    algos = plethora_algorithms()
    params = []

    def p(symbol, name, short, page, kind, default, fwmax=127, labels=None):
        params.append(dict(symbol=symbol, name=name, short=short, page=page, kind=kind, fwmax=fwmax,
                           labels=labels, default=default))

    for ch, page in (("a", 0), ("b", 1)):
        C = ch.upper()
        p(f"{ch}_algo", f"{C} Algorithm", f"{C} Algo", page, "Enum", 0 if ch == "a" else 10, len(algos) - 1, algos)
        p(f"{ch}_x", f"{C} X", f"{C} X", page, "Int", 64)
        p(f"{ch}_y", f"{C} Y", f"{C} Y", page, "Int", 64)
    p("c_source", "C Source", "C Source", 2, "Enum", 0, 1, ["Gritty", "White"])
    p("c_grit", "C Grit", "C Grit", 2, "Int", 64)
    for ch, page in (("a", 0), ("b", 1), ("c", 2)):
        C = ch.upper()
        p(f"{ch}_ftype", f"{C} Filter Type", f"{C} Filter", page, "Enum", 0, 2, ["Lowpass", "Bandpass", "Highpass"])
        p(f"{ch}_cutoff", f"{C} Cutoff", f"{C} Cutoff", page, "Int", 127)
        p(f"{ch}_reso", f"{C} Resonance", f"{C} Reso", page, "Int", 0)
        # Maquina additions: envelope, level (A on, B and C off), mute
        p(f"{ch}_attack", f"{C} Attack", f"{C} Attack", page, "Int", 0)
        p(f"{ch}_decay", f"{C} Decay", f"{C} Decay", page, "Int", 70)
        p(f"{ch}_level", f"{C} Level", f"{C} Level", page, "Int", 127 if ch == "a" else 0)
        p(f"{ch}_mute", f"{C} Mute", f"{C} Mute", page, "Toggle", 0, 1, ["Off", "On"])
    p("env_sync", "Envelope Sync", "Env Sync", 3, "Toggle", 0, 1, ["Off", "On"])
    p("trig_mode", "Trigger Mode", "Mode", 3, "Enum", 0, 1, ["Trig", "Gate"])
    # display order: per channel, then global
    order = {s: i for i, s in enumerate(
        [f"{c}_{k}" for c in "ab" for k in ("algo", "x", "y", "ftype", "cutoff", "reso", "attack", "decay", "level",
                                            "mute")] +
        ["c_source", "c_grit"] + [f"c_{k}" for k in ("ftype", "cutoff", "reso", "attack", "decay", "level", "mute")] +
        ["env_sync", "trig_mode"])}
    params.sort(key=lambda q: order[q["symbol"]])
    for q in params:
        q.update(par="0", offset=0, fwmin=0, modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"plethora: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in enumerate(PLETHORA_PAGE_TITLES)]
    return params, pages


def dredrum_params():
    params = []
    for n in (1, 2, 3):
        init = DREDRUM_INIT[n]
        params += [
            dict(symbol=f"osc{n}_wave", name=f"Osc {n} Wave", short=f"{n} Wave", page=n - 1, kind="Enum",
                 fwmax=3, labels=DREDRUM_WAVES, default=init["wave"]),
            dict(symbol=f"osc{n}_pitch", name=f"Osc {n} Pitch", short=f"{n} Pitch", page=n - 1, kind="Int",
                 fwmax=255, labels=None, default=init["pitch"]),
            dict(symbol=f"osc{n}_drop", name=f"Osc {n} Pitch Drop", short=f"{n} Drop", page=n - 1, kind="Int",
                 fwmax=255, labels=None, default=init["drop"]),
            dict(symbol=f"osc{n}_decay", name=f"Osc {n} Decay", short=f"{n} Decay", page=n - 1, kind="Int",
                 fwmax=255, labels=None, default=init["decay"]),
            dict(symbol=f"osc{n}_level", name=f"Osc {n} Level", short=f"{n} Level", page=n - 1, kind="Int",
                 fwmax=255, labels=None, default=init["level"]),
            # Maquina additions (not on the module): key tracking (note 60 =
            # the set pitch) and a transpose; all off = the firmware's pitch
            dict(symbol=f"osc{n}_track", name=f"Osc {n} Key Track", short=f"{n} Track", page=n - 1,
                 kind="Toggle", fwmax=1, labels=["Off", "On"], default=0),
            # performance switch: not in presets, never randomized
            dict(symbol=f"osc{n}_mute", name=f"Osc {n} Mute", short=f"{n} Mute", page=n - 1,
                 kind="Toggle", fwmax=1, labels=["Off", "On"], default=0),
            dict(symbol=f"osc{n}_octave", name=f"Osc {n} Octave", short=f"{n} Octave", page=n - 1, kind="Int",
                 fwmax=8, offset=-4, labels=None, default=0),
            dict(symbol=f"osc{n}_semi", name=f"Osc {n} Semitone", short=f"{n} Semi", page=n - 1, kind="Int",
                 fwmax=24, offset=-12, labels=None, default=0),
        ]
    params.append(dict(symbol="click", name="Osc 3 Click", short="Click", page=2, kind="Toggle", fwmax=1,
                       labels=["Off", "On"], default=0))
    params.append(dict(symbol="trig_mode", name="Trigger Mode", short="Mode", page=3, kind="Enum", fwmax=1,
                       labels=["Trig", "Gate"], default=0))
    for p in params:
        p.setdefault("offset", 0)
        p.update(par="0", fwmin=0, modtargets=None)
        if len(p["short"]) > MAX_SHORT_NAME:
            sys.exit(f"dredrum: '{p['short']}' is longer than {MAX_SHORT_NAME} characters")
    pages = []
    for i, title in enumerate(DREDRUM_PAGE_TITLES):
        pages.append(dict(title=title, controls=[p["symbol"] for p in params if p["page"] == i]))
    return params, pages


# ---------------------------------------------------------------------------
# Maquina Oneiroi / Oneiroi FX (Befaco Oneiroi, befaco/oneiroi/third_party/oneiroi). Engine
# voice numbers kOneiroiVoice / kOneiroiFxVoice in VoiceTypes.hpp. Pages are
# the module's sections (port groups): 0 looper, 1 oscillators, 2 filter,
# 3 resonator, 4 echo, 5 ambience, 6 modulation, 7 mix (faders), 8 envelope,
# 9 global. Knobs 0..127 map onto the module's 0..1 controls; "centred"
# knobs are -64..+63 with 0 at the module's centre position (OneiroiHost.cpp).
ONEIROI_VOICE = 18
ONEIROI_FX_VOICE = 19
ONEIROI_PAGE_TITLES = ["LOOPER", "OSCILLATORS", "FILTER", "RESONATOR", "ECHO", "AMBIENCE", "MODULATION", "MIX",
                       "ENVELOPE", "GLOBAL"]


def oneiroi_params(fx):
    params = []

    def p(symbol, name, short, page, kind, default, fwmax=127, offset=0, labels=None):
        params.append(dict(symbol=symbol, name=name, short=short, page=page, kind=kind, fwmax=fwmax,
                           offset=offset, labels=labels, default=default))

    def knob(symbol, name, short, page, default):
        p(symbol, name, short, page, "Int", default)

    def centred(symbol, name, short, page, default):
        p(symbol, name, short, page, "Int", default, 127, -64)

    onoff = ["Off", "On"]
    # LOOPER (+ SOS and Filter: the module's SHIFT functions of START / LENGTH)
    centred("loop_speed", "Looper Speed", "Speed", 0, 32)  # +32 = 1x forward
    knob("loop_start", "Looper Start", "Start", 0, 0)
    knob("loop_length", "Looper Length", "Length", 0, 127)
    knob("loop_sos", "Looper Sound On Sound", "SOS", 0, 0)
    centred("loop_filter", "Looper Filter", "Loop Filt", 0, 0)
    p("loop_record", "Looper Record", "Record", 0, "Toggle", 0, 1, labels=onoff)
    if fx:
        p("loop_source", "Looper Record Source", "Rec Src", 0, "Enum", 0, 1, labels=["Input", "Output"])
    p("loop_clear", "Looper Clear", "Clear", 0, "Toggle", 0, 1, labels=onoff)
    if not fx:
        # OSCILLATORS (+ Octave, Unison: SHIFT of PITCH / DETUNE)
        p("osc_pitch", "Oscillator Pitch", "Pitch", 1, "Int", 0, 120, -60)  # 1/10 semitones
        p("osc_octave", "Oscillator Octave", "Octave", 1, "Int", 0, 8, -4)
        knob("osc_detune", "Oscillator Detune / Offset", "Detune", 1, 0)
        centred("osc_unison", "Oscillator Unison", "Unison", 1, 0)
        p("osc2_mode", "Oscillator 2 Mode", "Osc 2", 1, "Enum", 0, 1, labels=["Supersaw", "Wavetable"])
    # FILTER (+ Mode, Position: SHIFT of CUTOFF / RESO)
    knob("flt_cutoff", "Filter Cutoff", "Cutoff", 2, 127)
    knob("flt_reso", "Filter Resonance", "Reso", 2, 0)
    p("flt_mode", "Filter Mode", "Flt Mode", 2, "Enum", 0, 3, labels=["Lowpass", "Bandpass", "Highpass", "Comb"])
    p("flt_pos", "Filter Position", "Flt Pos", 2, "Enum", 0, 3,
      labels=["I Start", "II Pre-Echo", "III Pre-Amb", "IV End"])
    # RESONATOR (+ Dissonance: SHIFT of TUNE)
    knob("res_tune", "Resonator Tune", "Res Tune", 3, 64)
    knob("res_feedback", "Resonator Feedback", "Res Fdbk", 3, 64)
    knob("res_dissonance", "Resonator Dissonance", "Res Diss", 3, 0)
    # ECHO (+ Filter: SHIFT of DENSITY)
    knob("echo_density", "Echo Density", "Density", 4, 64)
    knob("echo_repeats", "Echo Repeats", "Repeats", 4, 64)
    centred("echo_filter", "Echo Filter", "Echo Filt", 4, 0)
    # AMBIENCE (+ Auto Pan: SHIFT of SPACETIME)
    centred("amb_spacetime", "Ambience Spacetime", "Spacetime", 5, 40)
    knob("amb_decay", "Ambience Decay", "Amb Decay", 5, 64)
    knob("amb_autopan", "Ambience Auto Pan", "Auto Pan", 5, 0)
    # MODULATION (+ Type: SHIFT of SPEED); routed to the filter cutoff, as the
    # module's default modulation mapping
    knob("mod_level", "Modulation Level", "Mod Level", 6, 0)
    knob("mod_speed", "Modulation Speed", "Mod Speed", 6, 64)
    knob("mod_type", "Modulation Type", "Mod Type", 6, 0)
    # MIX: the module's 8 faders (volumes of the sources, dry/wet of the effects)
    if fx:
        knob("vol_input", "Input Volume", "Input", 7, 127)
    knob("vol_looper", "Looper Volume", "Looper", 7, 0)
    if not fx:
        knob("vol_sine", "Sine Volume", "Sine", 7, 100)
        knob("vol_osc2", "Supersaw / Wavetable Volume", "Saw / WT", 7, 0)
    knob("mix_filter", "Filter Dry/Wet", "Filter", 7, 0)
    knob("mix_resonator", "Resonator Dry/Wet", "Resonator", 7, 0)
    knob("mix_echo", "Echo Dry/Wet", "Echo", 7, 0)
    knob("mix_ambience", "Ambience Dry/Wet", "Ambience", 7, 0)
    if not fx:
        # ENVELOPE: Maquina addition (the module drones); Drone holds it open
        knob("env_attack", "Envelope Attack", "Attack", 8, 20)
        knob("env_decay", "Envelope Decay", "Decay", 8, 64)
        knob("env_sustain", "Envelope Sustain", "Sustain", 8, 127)
        knob("env_release", "Envelope Release", "Release", 8, 70)
        p("env_drone", "Drone", "Drone", 8, "Toggle", 0, 1, labels=onoff)
    # GLOBAL: SYNC IN from the host transport (Maquina)
    p("sync", "Sync", "Sync", 9, "Enum", 0, 3, labels=["Off", "Beat", "Bar", "4 Bars"])
    for q in params:
        q.update(par="0", fwmin=0, modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"oneiroi: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in enumerate(ONEIROI_PAGE_TITLES)]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Klang (Plaits), Klong + Klong FX (Rings): mutable-instruments/
KLANG_VOICE = 20
KLONG_VOICE = 21
KLONG_FX_VOICE = 22
# pages 0..3 + 7 (MIX: the output choice + gain, like the LXR mix page);
# page 1 is Klang's SOUND, Klong's RESONATOR (common/DrumPlugin.cpp)
MUTABLE_PAGE_TITLES = {0: "MODEL", 1: "SOUND", 2: "ENVELOPE", 3: "LPG", 7: "MIX"}
# the Model parameter: Plaits' original 16 models, then the 8 of firmware
# 1.1/1.2 (KlangHost::engineOfModel)
KLANG_MODELS = ["Virtual Analog", "Waveshaping", "2-Op FM", "Formant", "Harmonic", "Wavetable", "Chords",
                "Speech", "Swarm", "Filtered Noise", "Particle", "Inharm String", "Modal", "Bass Drum",
                "Snare Drum", "Hi-Hat",
                "VA + VCF", "Phase Dist", "6-Op FM 1", "6-Op FM 2", "6-Op FM 3", "Wave Terrain", "String Mach",
                "Chiptune"]
# Rings' 6 resonator models, then the string synth's 6 effects (the
# "Disastrous Peace" easter egg)
KLONG_MODELS = ["Modal", "Sympathetic", "Inharm String", "FM Voice", "Sympath Quant", "String + Verb",
                "Peace Formant", "Peace Chorus", "Peace Reverb", "Peace Form 2", "Peace Ensemble", "Peace Rev 2"]


def mutable_params(kind):
    """kind: "klang", "klong" or "klong_fx"."""
    params = []

    def p(symbol, name, short, page, kind_, default, fwmax=127, offset=0, labels=None):
        params.append(dict(symbol=symbol, name=name, short=short, page=page, kind=kind_, fwmax=fwmax,
                           offset=offset, labels=labels, default=default))

    def knob(symbol, name, short, page, default):
        p(symbol, name, short, page, "Int", default)

    if kind == "klang":
        # MODEL: the model buttons; Coarse/Fine instead of FREQUENCY's octave ranges
        p("model", "Model", "Model", 0, "Enum", 0, len(KLANG_MODELS) - 1, labels=KLANG_MODELS)
        p("coarse", "Coarse Tune", "Coarse", 0, "Int", 0, 72, -36)   # semitones
        p("fine", "Fine Tune", "Fine", 0, "Int", 0, 200, -100)        # cents
        p("key_track", "Key Track", "Key Track", 0, "Toggle", 1, 1, labels=["Off", "On"])
        # SOUND: the three big knobs
        knob("harmonics", "Harmonics", "Harmonics", 1, 64)
        knob("timbre", "Timbre", "Timbre", 1, 64)
        knob("morph", "Morph", "Morph", 1, 64)
        # ENVELOPE: the attenuverters, which set the internal decay envelope's
        # amount on FM / TIMBRE / MORPH (nothing patched into those inputs)
        p("fm_env", "Envelope to FM", "Env > FM", 2, "Int", 0, 126, -63)
        p("timbre_env", "Envelope to Timbre", "Env > Tmb", 2, "Int", 0, 126, -63)
        p("morph_env", "Envelope to Morph", "Env > Mrp", 2, "Int", 0, 126, -63)
        # LPG: the hidden parameters (Decay, Colour) + how notes drive it
        knob("lpg_decay", "LPG Decay", "Decay", 3, 64)
        knob("lpg_colour", "LPG Colour", "Colour", 3, 64)
        p("lpg_mode", "LPG Mode", "LPG Mode", 3, "Enum", 0, 1, labels=["Ping", "Velocity"])
        p("output", "Output", "Output", 7, "Enum", 0, 3, labels=["Out", "Aux", "Out + Aux", "Mix"])
    else:
        p("model", "Model", "Model", 0, "Enum", 0, len(KLONG_MODELS) - 1, labels=KLONG_MODELS)
        p("polyphony", "Polyphony", "Poly", 0, "Int", 1, 3, 1)
        p("coarse", "Coarse Tune", "Coarse", 0, "Int", 0, 60, -48)    # tonic 12..72, as the FREQUENCY knob
        p("fine", "Fine Tune", "Fine", 0, "Int", 0, 200, -100)
        if kind == "klong_fx":
            p("note_source", "Notes", "Notes", 0, "Enum", 0, 1, labels=["Internal", "MIDI"])
        knob("structure", "Structure", "Structure", 1, 64)
        knob("brightness", "Brightness", "Bright", 1, 64)
        knob("damping", "Damping", "Damping", 1, 64)
        knob("position", "Position", "Position", 1, 64)
        p("output", "Output", "Output", 7, "Enum", 0, 1, labels=["Odd / Even", "Mono"])
    for q in params:
        q.update(par="0", fwmin=0, modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"{kind}: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
    titles = dict(MUTABLE_PAGE_TITLES)
    if kind != "klang":
        titles[1] = "RESONATOR"
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(titles.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Acida + Acida FX (OpenRB-338's 303 and effects): openrb/acida/
ACIDA_VOICE = 23
ACIDA_FX_VOICE = 24
# Acida: page 0 SYNTH, 1 PLAY, 7 MIX; Acida FX: 0 DIST, 1 PCF, 2 COMP, 3 DELAY, 7 MIX
# (common/DrumPlugin.cpp kAcidaPageNames)
ACIDA_PAGE_TITLES = {0: "SYNTH", 1: "PLAY", 7: "MIX"}
ACIDA_FX_PAGE_TITLES = {0: "DIST", 1: "PCF", 2: "COMP", 3: "DELAY", 7: "MIX"}


def acida_params(fx):
    """The controllers of OpenRB-338's devices (0..127 bytes; defaults = the
    ctor values of tb303.rs / dist.rs / pcf.rs / comp.rs / delay.rs), as
    openrb/acida/engine/AcidaHost.cpp reads them."""
    params = []
    onoff = ["Off", "On"]

    def p(symbol, name, short, page, kind_, default, fwmax=127, offset=0, labels=None, fwmin=0):
        params.append(dict(symbol=symbol, name=name, short=short, page=page, kind=kind_, fwmax=fwmax,
                           offset=offset, labels=labels, default=default, fwmin=fwmin))

    if not fx:
        p("tune", "Tune", "Tune", 0, "Int", 0, 127, -64)          # byte 64 = centre
        p("cutoff", "Cutoff", "Cutoff", 0, "Int", 20)
        p("resonance", "Resonance", "Resonance", 0, "Int", 90)
        p("env_mod", "Env Mod", "Env Mod", 0, "Int", 20)
        p("decay", "Decay", "Decay", 0, "Int", 100)
        p("accent", "Accent", "Accent", 0, "Int", 64)
        p("waveform", "Waveform", "Wave", 0, "Enum", 0, 1, labels=["Saw", "Square"])
        p("engine", "Sound Engine", "Engine", 0, "Enum", 0, 1, labels=["2.0", "Vintage"])
        # performance: the velocity from which a note is accented (OpenRB: 100)
        p("accent_vel", "Accent Velocity", "Acc Vel", 1, "Int", 100, 127, fwmin=1)
    else:
        p("dist_on", "Distortion", "Dist", 0, "Toggle", 1, 1, labels=onoff)
        p("dist_amount", "Dist Amount", "Dist Amt", 0, "Int", 70)
        p("dist_shape", "Dist Shape", "Dist Shp", 0, "Int", 0)
        p("pcf_on", "PCF", "PCF", 1, "Toggle", 0, 1, labels=onoff)
        p("pcf_freq", "PCF Frequency", "PCF Freq", 1, "Int", 70)
        p("pcf_reso", "PCF Resonance", "PCF Reso", 1, "Int", 64)
        p("pcf_amount", "PCF Amount", "PCF Amt", 1, "Int", 40)
        p("pcf_wave", "PCF Wave", "PCF Wave", 1, "Int", 25, 54, 1)  # the 55 patterns, shown 1..55 (byte 24)
        p("pcf_decay", "PCF Decay", "PCF Decay", 1, "Int", 90)
        p("pcf_mode", "PCF Mode", "PCF Mode", 1, "Enum", 0, 1, labels=["Low Pass", "Band Pass"])
        p("comp_on", "Compressor", "Comp", 2, "Toggle", 0, 1, labels=onoff)
        p("comp_amount", "Comp Amount", "Comp Amt", 2, "Int", 70)
        p("comp_threshold", "Comp Threshold", "Comp Thr", 2, "Int", 64)
        p("delay_on", "Delay", "Delay", 3, "Toggle", 0, 1, labels=onoff)
        p("delay_send", "Delay Send", "Dly Send", 3, "Int", 100)
        p("delay_steps", "Delay Steps", "Dly Steps", 3, "Int", 3, 32, fwmin=1)
        p("delay_mode", "Delay Mode", "Dly Mode", 3, "Enum", 1, 1, labels=["Triplets", "16ths"])
        p("delay_feedback", "Delay Feedback", "Dly Fdbk", 3, "Int", 80)
        p("delay_pan", "Delay Pan", "Dly Pan", 3, "Int", 0, 127, -64)
    for q in params:
        q.update(par="0", modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"acida: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
    titles = ACIDA_FX_PAGE_TITLES if fx else ACIDA_PAGE_TITLES
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(titles.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina BL-101 + BL-101 FX (S1Vave's engine): s1vave/bl101/
BL101_VOICE = 25
BL101_FX_VOICE = 26
# BL-101: the SH-101-style panel sections; BL-101 FX: the effects
# (common/DrumPlugin.cpp kBl101PageNames / kBl101FxPageNames)
BL101_PAGE_TITLES = {0: "MODULATOR", 1: "VCO", 2: "SOURCE MIXER", 3: "VCF", 4: "ENV", 5: "VOICE", 6: "CHORD",
                     7: "MIX", 8: "DRAW", 9: "CHOP"}
BL101_FX_PAGE_TITLES = {0: "CHORUS", 1: "DELAY", 2: "REVERB", 3: "LO-FI", 7: "MIX"}
BL101_PARAMS_H = os.path.join(ROOT, "s1vave", "bl101", "third_party", "s1vave", "firmware", "src", "obv_params.h")
# VoiceParam::fwPar of the parameters that are not patch bytes (Bl101Host.cpp)
BL101_DRAW_BASE = 100      # + step 0..15: the OSC DRAW table (byte - 128) * 256
BL101_MASK_BASE = 200      # + source 0..3: the chop mask selector
BL101_BITS_LO_BASE = 210   # + source: the Custom mask, low byte
BL101_BITS_HI_BASE = 220   # + source: high byte
BL101_MASK_LABELS = ["Custom", "All", "Odd", "Even", "1 of 4", "4 of 4", "Off"]  # Bl101Dsp.hpp kChopMaskPresets


def bl101_firmware_params():
    """P_* name -> (index, max, default) from the vendored obv_params.h"""
    src = open(BL101_PARAMS_H, encoding="utf-8").read()
    body = src[src.index("enum {"):src.index("NPARAM")]
    names = re.findall(r"^\s*(P_[A-Z0-9_]+),", body, re.M)
    consts = {}
    for grp in re.findall(r"enum\s*\{([^}]*)\}", src):
        items = [x.strip() for x in grp.split(",") if x.strip() and not x.strip().startswith("/")]
        if items and not items[0].startswith("P_") and not items[0].startswith("K_"):
            for i, it in enumerate(items):
                it = it.split("=")[0].strip()
                if re.fullmatch(r"[A-Z_0-9]+", it):
                    consts.setdefault(it, i)
    out = {}
    for m in re.finditer(r"\[(P_[A-Z0-9_]+)\]\s*=\s*\{\"[^\"]*\",\s*([^,]+),\s*([^,]+),", src):
        def val(x):
            x = x.strip()
            if x == "NPOLY_MODE - 1":
                return 3
            return int(x) if re.fullmatch(r"-?\d+", x) else consts[x]
        out[m.group(1)] = (names.index(m.group(1)), val(m.group(2)), val(m.group(3)))
    if len(out) != len(names):
        sys.exit("bl101: could not read every PDEF entry of obv_params.h")
    return out


def bl101_params(fx):
    """Maquina BL-101 / BL-101 FX parameters: S1Vave's patch bytes (fwPar = the
    firmware's P_* index, ranges and defaults from its PDEF table), plus the
    OSC DRAW table and the CHOP masks (fwPar BL101_*_BASE + n)."""
    fw = bl101_firmware_params()
    params = []
    onoff = ["Off", "On"]

    def p(symbol, short, page, kind_, pname=None, labels=None, offset=0, fwmin=0, fwmax=None, default=None,
          par=None):
        if pname is not None:
            idx, mx, df = fw[pname]
            par = idx
            fwmax = mx if fwmax is None else fwmax
            default = df if default is None else default
        if kind_ == "Enum" and labels and len(labels) != fwmax + 1:
            sys.exit(f"bl101: {symbol}: {len(labels)} labels for 0..{fwmax}")
        params.append(dict(symbol=symbol, name=short, short=short, page=page, kind=kind_, fwmax=fwmax,
                           offset=offset, labels=labels, default=default, fwmin=fwmin, par=str(par),
                           modtargets=None))

    if not fx:
        # MODULATOR (the LFO)
        p("modulator_rate", "LFO Rate", 0, "Int", "P_LFO_RATE")
        p("modulator_wave", "LFO Wave", 0, "Enum", "P_LFO_WAVE",
          ["Saw", "Inv Saw", "Triangle", "Square", "Random", "Noise"])
        p("modulator_sync", "LFO Sync", 0, "Toggle", "P_LFO_SYNC", onoff)
        p("modulator_fast", "LFO Fast", 0, "Toggle", "P_LFO_MODE", onoff)
        p("modulator_trig", "Key Trig", 0, "Toggle", "P_LFO_TRIG", onoff)
        # VCO
        p("vco_mod", "VCO Mod", 1, "Int", "P_LFO_PITCH")
        p("vco_range", "Range", 1, "Enum", "P_RANGE", ["64'", "32'", "16'", "8'", "4'", "2'"])
        p("vco_pw", "Pulse W", 1, "Int", "P_PWM_DEPTH")
        p("vco_pwm_src", "PWM Src", 1, "Enum", "P_PWM_SRC", ["Env", "Manual", "LFO"])
        p("vco_fine", "Fine", 1, "Int", "P_FINE_TUNE", offset=-64)
        # SOURCE MIXER
        p("mix_pulse", "Pulse", 2, "Int", "P_PULSE_LVL")
        p("mix_saw", "Saw", 2, "Int", "P_SAW_LVL")
        p("mix_sub", "Sub", 2, "Int", "P_SUB_LVL")
        p("mix_sub_type", "Sub Type", 2, "Enum", "P_SUB_TYPE", ["-2 Pulse", "-2 Oct", "-1 Oct"])
        p("mix_noise", "Noise", 2, "Int", "P_NOISE_LVL")
        p("mix_noise_type", "Noise Typ", 2, "Enum", "P_NOISE_MODE", ["Pink", "White"])
        # VCF
        p("vcf_freq", "Cutoff", 3, "Int", "P_CUTOFF")
        p("vcf_res", "Reso", 3, "Int", "P_RESO")
        p("vcf_env", "VCF Env", 3, "Int", "P_FENV_AMT")
        p("vcf_mod", "VCF Mod", 3, "Int", "P_FLFO_AMT")
        p("vcf_kybd", "Kybd", 3, "Int", "P_KEYTRK")
        # VCA + ENV
        p("vca_mode", "VCA", 4, "Enum", "P_AMP_MODE", ["Gate", "Env"])
        p("env_trigger", "Env Trig", 4, "Enum", "P_ENV_TRG", ["LFO", "Gate", "Gate+Trig"])
        p("adsr_attack", "Attack", 4, "Int", "P_ATTACK")
        p("adsr_decay", "Decay", 4, "Int", "P_DECAY")
        p("adsr_sustain", "Sustain", 4, "Int", "P_SUSTAIN")
        p("adsr_release", "Release", 4, "Int", "P_RELEASE")
        # VOICE
        p("voice_mode", "Voicing", 5, "Enum", "P_POLY_MODE", ["Mono", "Unison", "Poly", "Chord"])
        p("porta_mode", "Porta", 5, "Enum", "P_PORTA_MODE", ["Off", "On", "Auto"])
        p("porta_time", "Porta T", 5, "Int", "P_PORTA_TIME")
        p("transpose", "Transpose", 5, "Int", "P_TRANSPOSE", offset=-64, fwmin=4)
        p("bend_vco", "Bend VCO", 5, "Int", "P_OSC_BEND")
        p("bend_vcf", "Bend VCF", 5, "Int", "P_FLT_BEND")
        p("stereo_spread", "Spread", 5, "Int", "P_SPREAD")
        p("unison_detune", "Detune", 5, "Int", "P_DETUNE")
        # CHORD (voices 2..4 of Chord voicing)
        for v in (2, 3, 4):
            p(f"chord{v}_on", f"Chord {v}", 6, "Toggle", f"P_CHORD_SW{v}", onoff)
            p(f"chord{v}_shift", f"Shift {v}", 6, "Int", f"P_CHORD_KS{v}", offset=-12)
        # MIX
        p("patch_level", "Level", 7, "Int", "P_VOLUME")
        # DRAW: mode, multiply (shown 1..32), the 16 steps (shown -128..127 = int16 / 256;
        # the INIT ramp's last step wraps to -128, as on the firmware)
        p("draw_mode", "Draw", 8, "Enum", "P_DRAW_SW", ["Off", "Step", "Slope"])
        p("draw_mult", "Multiply", 8, "Int", "P_DRAW_MULT", offset=1)
        for k in range(16):
            init = (k - 7) * 16
            init = init - 256 if init > 127 else init
            p(f"draw_{k + 1}", f"Draw {k + 1}", 8, "Int", offset=-128, fwmax=255, default=init + 128,
              par=BL101_DRAW_BASE + k)
        # CHOP: overtone, comb (shown 1..32), a mask per source + its Custom bits
        p("chop_overtone", "Overtone", 9, "Int", "P_CHOP_OVTN")
        p("chop_comb", "Comb", 9, "Int", "P_CHOP_COMB", offset=1)
        for k, (src, short) in enumerate((("sqr", "Pulse"), ("saw", "Saw"), ("sub", "Sub"), ("noise", "Noise"))):
            p(f"chop_mask_{src}", f"{short} Msk", 9, "Enum", labels=BL101_MASK_LABELS, fwmax=6, default=1,
              par=BL101_MASK_BASE + k)
        for k, (src, short) in enumerate((("sqr", "Pls"), ("saw", "Saw"), ("sub", "Sub"), ("noise", "Noi"))):
            p(f"chop_bits_{src}_lo", f"{short} Lo", 9, "Int", fwmax=255, default=255, par=BL101_BITS_LO_BASE + k)
            p(f"chop_bits_{src}_hi", f"{short} Hi", 9, "Int", fwmax=255, default=255, par=BL101_BITS_HI_BASE + k)
    else:
        p("chorus_mode", "Chorus", 0, "Enum", "P_CHO_MODE", ["Off", "Type 1", "Type 2", "Type 3", "Type 4"])
        p("dly_level", "Dly Level", 1, "Int", "P_DLY_LVL")
        p("dly_time", "Dly Time", 1, "Int", "P_DLY_TIME")
        p("dly_feedback", "Dly Fdbk", 1, "Int", "P_DLY_FB")
        p("dly_sync", "Dly Sync", 1, "Toggle", "P_DLY_SYNC", onoff)
        # (the firmware's 0: an inserted BL-101 FX that does nothing; a little reverb instead)
        p("rev_level", "Rev Level", 2, "Int", "P_REV_LVL", default=40)
        p("rev_time", "Rev Time", 2, "Int", "P_REV_TIME")
        p("rev_type", "Rev Type", 2, "Enum", "P_REV_TYPE",
          ["Ambience", "Room", "Hall 1", "Hall 2", "Plate", "Spring", "Modulated"])
        p("rev_predelay", "Pre-Delay", 2, "Int", "P_REV_PRE")
        p("lofi_mode", "Lo-Fi", 3, "Enum", "P_FX_MODE", ["Reduce", "Distort"])
        p("lofi_amount", "Lo-Fi Amt", 3, "Int", "P_FX_AMT")
        p("lofi_mix", "Lo-Fi Mix", 3, "Int", "P_FX_MIX")
    for q in params:
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"bl101: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
        if not (q["fwmin"] <= q["default"] <= q["fwmax"]):
            sys.exit(f"bl101: {q['symbol']}: default {q['default']} outside {q['fwmin']}..{q['fwmax']}")
        if q["kind"] == "Int":
            q["default"] += q["offset"]  # the table's defaults are shown values
    titles = BL101_FX_PAGE_TITLES if fx else BL101_PAGE_TITLES
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(titles.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina LA-50 (an LA synth playing D-50 patches): lasynth/la50/
LA50_VOICE = 27
# port groups (common/DrumPlugin.cpp kLa50PageNames)
LA50_PAGE_TITLES = {0: "PATCH", 1: "UPPER COMMON", 2: "UPPER PARTIAL 1", 3: "UPPER PARTIAL 2", 4: "LOWER COMMON",
                    5: "LOWER PARTIAL 1", 6: "LOWER PARTIAL 2", 7: "MIX"}


def la50_params():
    """Maquina LA-50 parameters: the D-50 patch's bytes (tools/la50_layout.py); fwPar = the byte's index in the
    448-byte patch"""
    import la50_layout
    params = []
    for q in la50_layout.params():
        kind = q["kind"]
        params.append(dict(symbol=q["symbol"], name=q["short"], short=q["short"], page=la50_layout.page_of(q["block_index"]),
                           kind=kind, fwmax=q["max"], fwmin=0, offset=q["shown"] if kind == "Int" else 0,
                           labels=q["labels"], default=q["default"] + (q["shown"] if kind == "Int" else 0),
                           par=str(q["byte"]), modtargets=None))
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(LA50_PAGE_TITLES.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Strings (string machine + Plaits wavetables): stringmachine/strings/
STRINGS_VOICE = 28
# port groups (LV2 / Zynthian: 8 groups of 4 + MORE; common/DrumPlugin.cpp kStringsPageNames).
# Page 7 holds the extra Gain (ExtraParams.hpp), so FX is page 7.
STRINGS_PAGE_TITLES = {0: "STRINGS", 1: "VIBRATO / BLEND", 2: "WAVE", 3: "WAVE MOD", 4: "FILTER", 5: "MOTION",
                       6: "AMP", 7: "FX", 8: "MORE", 9: "MIXER"}
# log-mapped parameters (stringmachine/strings/engine/StringsUnits.hpp): lo, default, hi; 127 steps
# bending at the default (the knee)
STRINGS_LOG = {"wave_lfo_rate": (0.05, 0.8, 10.0), "filter_cutoff": (20.0, 1800.0, 18000.0),
               "blend_time": (0.05, 2.4, 10.0), "attack": (0.001, 0.42, 10.0), "decay": (0.001, 1.2, 20.0),
               "release": (0.001, 1.8, 20.0)}


def log_knee(lo, default, hi):
    """StringsUnits.hpp logKnee(): the step holding the default (lround)"""
    return int(math.floor(127 * math.log(default / lo) / math.log(hi / lo) + 0.5))


def strings_params():
    """Maquina Strings parameters (the editor-first skeleton: the engine comes later). Values are whole
    steps; StringsUnits.hpp says what they mean (Hz, s, ct)."""
    params = []

    def p(symbol, short, page, kind, default, fwmax=100, offset=0, labels=None):
        params.append(dict(symbol=symbol, name=short, short=short, page=page, kind=kind, fwmax=fwmax,
                           offset=offset, labels=labels, default=default))

    def logp(symbol, short, page):
        p(symbol, short, page, "Int", log_knee(*STRINGS_LOG[symbol]), 127)

    # STRINGS: the register morph (Cello .. Organ), the oscillators, tone
    p("register", "Register", 0, "Int", 42)
    p("shape", "Shape", 0, "Enum", 2, 2, labels=["Saw", "PWM", "Mix"])
    p("detune", "Detune", 0, "Int", 6, 25)             # cents
    p("tone", "Tone", 0, "Int", 50)
    # VIBRATO (delayed) + the layers' blend and key split
    p("vibrato", "Vibrato", 1, "Int", 10, 30)          # 5.0 .. 8.0 Hz
    p("vib_delay", "Vib Delay", 1, "Int", 6, 30)       # 0 .. 3 s
    p("blend", "Blend", 1, "Int", 40)                  # 0 strings .. 100 wave
    p("keys", "Keys", 1, "Enum", 0, 2, labels=["Layer", "Wave Low", "Wave High"])
    # WAVE: Plaits' wavetables (4 banks of 8 x 8)
    p("wave_bank", "Bank", 2, "Enum", 0, 3, labels=["A", "B", "C", "D"])
    p("wave_x", "Pos X", 2, "Int", 35)
    p("wave_y", "Morph Y", 2, "Int", 60)
    p("wave_octave", "Octave", 2, "Int", 0, 4, -2)
    logp("wave_lfo_rate", "LFO Rate", 3)
    p("wave_lfo_depth", "LFO Depth", 3, "Int", 25)
    p("wave_env_pos", "Env > Pos", 3, "Int", 30, 200, -100)
    p("layer_detune", "Layer Det", 3, "Int", 7, 25)    # cents
    # FILTER (the wave layer's): LP / BP / HP / COMB
    p("filter_mode", "Flt Mode", 4, "Enum", 0, 3, labels=["LP", "BP", "HP", "Comb"])
    logp("filter_cutoff", "Cutoff", 4)
    p("filter_reso", "Reso", 4, "Int", 60)
    p("filter_env", "Flt Env", 4, "Int", 36, 200, -100)
    # MOTION: filter key tracking, the blend over note time and by velocity
    p("filter_keytrack", "Keytrack", 5, "Int", 50)     # %
    p("blend_shift", "Shift", 5, "Int", 40, 200, -100)
    logp("blend_time", "Blnd Time", 5)
    p("blend_velo", "Blnd Velo", 5, "Int", 30)
    # AMP
    logp("attack", "Attack", 6)
    logp("decay", "Decay", 6)
    p("sustain", "Sustain", 6, "Int", 100)
    logp("release", "Release", 6)
    # FX (+ the extra Gain on this page)
    p("fx_mode", "FX Mode", 7, "Enum", 0, 3, labels=["Ensemble", "Phaser", "Chorus", "Formant"])
    p("fx_amount", "FX Amount", 7, "Int", 70)
    p("reverb", "Reverb", 7, "Int", 40)
    # MORE: off the Machinista pages' main row
    p("vib_depth", "Vib Depth", 8, "Int", 30)          # 0 = off
    p("velocity", "Velocity", 8, "Int", 0)             # 0 = off
    p("fx_slow", "FX Slow", 8, "Int", 30, 60)          # 0.30 .. 0.90 Hz
    p("fx_fast", "FX Fast", 8, "Int", 30, 60)          # 3.0 .. 9.0 Hz
    # the wave layer's unison: voices per note (1 = off) and their detune spread
    p("wave_unison", "Unison", 8, "Int", 1, 3, 1)      # 1 .. 4 voices
    p("wave_spread", "Spread", 8, "Int", 12, 50)       # cents
    # MIXER: each layer's level before the blend, and on / off (off: not computed; performance
    # switches like Dredrum's mutes: not in presets, not randomized)
    p("strings_on", "Strings", 9, "Toggle", 1, 1, labels=["Off", "On"])
    p("strings_level", "Str Level", 9, "Int", 0, 30, -24)   # dB
    p("wave_on", "Wave", 9, "Toggle", 1, 1, labels=["Off", "On"])
    p("wave_level", "Wav Level", 9, "Int", 0, 30, -24)      # dB
    # FX: the layer(s) the effect slot (ensemble / phaser / chorus / formant) works on (the reverb
    # takes the whole sum), and the effects on / off (off: the slot and the reverb are not computed;
    # a performance switch: not in presets, not randomized)
    p("fx_route", "FX Route", 7, "Enum", 0, 3, labels=["Strings", "Wave", "Both", "None"])
    p("fx_on", "FX", 7, "Toggle", 1, 1, labels=["Off", "On"])
    for q in params:
        q.update(par="0", fwmin=0, modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"strings: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
        lo, hi = q["offset"], q["fwmax"] + q["offset"]
        if q["kind"] == "Enum":
            lo, hi = 0, len(q["labels"]) - 1
        if not lo <= q["default"] <= hi:
            sys.exit(f"strings: {q['symbol']}: default {q['default']} outside {lo}..{hi}")
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(STRINGS_PAGE_TITLES.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Aether & Aether FX (stereo soundscape/texture synth + spatial/shimmer processor): soundscape/aether/
AETHER_VOICE = 29
AETHER_FX_VOICE = 30
AETHER_PAGE_TITLES = {0: "GENERATOR", 1: "FIELD / VCA", 2: "PROCESSOR", 3: "SHIMMER",
                      4: "MOD SOURCE", 5: "MOD QUICK", 6: "CHAOS MOD", 8: "MOD MATRIX"}
AETHER_FX_PAGE_TITLES = {0: "INPUT / FIELD", 1: "PROCESSOR", 2: "SHIMMER",
                         3: "MOD SOURCE", 4: "MOD MATRIX"}
# log-mapped parameters (soundscape/aether/engine/AetherUnits.hpp)
AETHER_LOG = {"attack": (0.001, 0.18, 15.0), "release": (0.005, 0.85, 25.0),
              "glide": (0.001, 0.04, 2.0), "lfo_rate": (0.02, 0.35, 20.0),
              "time": (0.002, 0.085, 0.600),
              "rng_rate": (0.05, 2.0, 40.0), "wog_rate": (0.08, 1.5, 25.0)}


def aether_params(fx=False):
    """Maquina Aether / Aether FX parameters (soundscape/aether/engine/AetherUnits.hpp)."""
    params = []
    onoff = ["Off", "On"]

    def p(symbol, short, page, kind, default, fwmax=100, offset=0, labels=None):
        params.append(dict(symbol=symbol, name=short, short=short, page=page, kind=kind, fwmax=fwmax,
                           offset=offset, labels=labels, default=default))

    def logp(symbol, short, page):
        p(symbol, short, page, "Int", log_knee(*AETHER_LOG[symbol]), 127)

    if not fx:
        # GENERATOR (page 0)
        p("algorithm", "Algo", 0, "Enum", 0, 23,
          labels=["Dual Analog", "Wavefold Pair", "WT Phase Mod", "Diatonic Cluster", "Free Cluster",
                  "VOSIM Formant", "Vector Pad", "Additive",
                  "Supersaw Swarm", "Bowed String", "Modal Resonator", "Through-Zero FM",
                  "Phase Distortion", "Pulsar Cloud", "Chaos Attractor", "Aero Noise",
                  "Scanned Synth", "Stochastic Walk", "Wave Terrain", "Feedback Loop",
                  "Shift-Reg Chaos", "Dual Drone", "Organismic", "Bytebeat CMOS"])
        p("basis", "Basis", 0, "Int", 0, 72, -36)
        p("octave", "Octave", 0, "Int", 0, 4, -2)
        p("tune_fine", "Fine", 0, "Int", 0, 200, -100)
        p("key_track", "Track", 0, "Toggle", 1, 1, labels=onoff)
        p("morph", "Morph", 0, "Int", 35)
        p("warp", "Warp", 0, "Int", 0, 200, -100)
        p("span", "Span", 0, "Int", 25, 200, -100)
        p("scan", "Scan", 0, "Int", 30)
        p("fuse", "Fuse", 0, "Int", 0, 200, -100)
        # FIELD / VCA (page 1)
        p("field", "Field", 1, "Int", 0, 200, -100)
        p("level", "Level", 1, "Int", 80)
        p("mode", "Mode", 1, "Enum", 0, 1, labels=["Gate", "Drone"])
        logp("attack", "Attack", 1)
        logp("release", "Release", 1)
        logp("glide", "Glide", 1)
        p("velocity", "Velocity", 1, "Int", 50)
        # PROCESSOR (page 2)
        p("proc_mode", "Proc Mode", 2, "Enum", 0, 3, labels=["Auto", "Chamber", "Diffuse", "BBD Taps"])
        logp("time", "Time", 2)
        p("form", "Form", 2, "Int", 55)
        p("cell", "Cell", 2, "Int", 0, 200, -100)
        p("seed", "Seed", 2, "Int", 17, 127)
        p("feed", "Feed", 2, "Int", 38, 200, -100)
        p("mix", "Mix", 2, "Int", 45)
        p("sync", "Sync", 2, "Toggle", 0, 1, labels=onoff)
        # SHIMMER (page 3)
        p("shimmer_on", "Shimmer", 3, "Toggle", 0, 1, labels=onoff)
        p("shimmer_mix", "Shm Mix", 3, "Int", 35)
        p("shimmer_pitch", "Shm Pitch", 3, "Int", 12, 24, -12)
        p("shimmer_decay", "Shm Decay", 3, "Int", 65)
        p("shimmer_tone", "Shm Tone", 3, "Int", 60)
        # MOD SOURCE (page 4)
        p("mod_norm", "Mod Norm", 4, "Enum", 0, 7,
          labels=["Cascade", "All LFO", "All Env", "Split",
                  "All Shift", "All Attract", "All Wander", "Chaos Mix"])
        logp("lfo_rate", "LFO Rate", 4)
        p("lfo_wave", "LFO Wave", 4, "Enum", 0, 3, labels=["Sine", "Triangle", "Drift", "Chaos"])
        p("lfo_depth", "LFO Amt", 4, "Int", 30)
        p("env_depth", "Env Amt", 4, "Int", 35)
        p("at_depth", "AT / Mod", 4, "Int", 25)
        # MOD QUICK (page 5)
        p("mod_morph", ">Morph", 5, "Int", 0, 200, -100)
        p("mod_basis", ">Basis", 5, "Int", 0, 200, -100)
        p("mod_field", ">Field", 5, "Int", 0, 200, -100)
        p("mod_time", ">Time", 5, "Int", 0, 200, -100)
        p("mod_form", ">Form", 5, "Int", 0, 200, -100)
        # CHAOS MODULATORS: Shift Register, Strange Attractor, Wander (page 6)
        p("rng_mode", "Shf Clk", 6, "Toggle", 0, 1, labels=["Free", "Clock"])
        logp("rng_rate", "Shf Rate", 6)
        p("rng_chaos", "Shf Chaos", 6, "Int", 45)
        p("rng_slew", "Shf Slew", 6, "Int", 15)
        p("sloth_speed", "Attr Spd", 6, "Enum", 1, 3, labels=["Fast", "Slow", "Glacial", "Eon"])
        p("sloth_bal", "Attr Bal", 6, "Int", 0, 200, -100)
        p("wog_mode", "Wnd Clk", 6, "Toggle", 0, 1, labels=["Free", "Clock"])
        logp("wog_rate", "Wnd Rate", 6)
        p("wog_ego", "Cluster", 6, "Int", 55)
        p("wog_lag", "Jitter", 6, "Int", 45)
        # 4-SLOT ROUTING MATRIX: Source / Destination / Amount / Offset (page 8; page 7 = Mix/ExtraParams)
        mat_srcs = ["Off", "LFO", "Env", "Shift Reg", "Shift Gate",
                    "Attr X", "Attr Y", "Attr Z",
                    "Wnd Step", "Wnd Smooth", "Wnd Jitter",
                    "AT / Mod", "Velocity", "KeyTrack"]
        mat_dsts = ["Off", "Morph", "Warp", "Span", "Scan", "Fuse",
                    "Basis", "Field", "Time", "Form", "Cell", "Feed",
                    "Mix", "Shm Mix", "Shf Rate", "Shf Chaos", "Attr Bal", "Wnd Rate",
                    "Level", "LFO Rate", "Shm Decay", "Shm Tone"]
        for slot in range(1, 5):
            p(f"m{slot}_src", f"M{slot} Src", 8, "Enum", 0, len(mat_srcs) - 1, labels=mat_srcs)
            p(f"m{slot}_dst", f"M{slot} Dst", 8, "Enum", 0, len(mat_dsts) - 1, labels=mat_dsts)
            p(f"m{slot}_amt", f"M{slot} Amt", 8, "Int", 0, 200, -100)
            p(f"m{slot}_off", f"M{slot} Off", 8, "Int", 0, 200, -100)
        # Modulator On/Off switches (appended at end to preserve existing parameter indices; default On)
        p("lfo_on", "LFO On", 4, "Toggle", 1, 1, labels=onoff)
        p("rng_on", "Shf On", 6, "Toggle", 1, 1, labels=onoff)
        p("sloth_on", "Attr On", 6, "Toggle", 1, 1, labels=onoff)
        p("wog_on", "Wnd On", 6, "Toggle", 1, 1, labels=onoff)
    else:
        # INPUT / FIELD (page 0)
        p("in_gain", "In Gain", 0, "Int", 0, 36, -18)
        p("input_mode", "Input", 0, "Enum", 0, 1, labels=["Stereo", "Mono"])
        p("soft_clip", "Soft Clip", 0, "Toggle", 0, 1, labels=onoff)
        p("fuse", "Fuse", 0, "Int", 0, 200, -100)
        p("field", "Field", 0, "Int", 0, 200, -100)
        # PROCESSOR (page 1)
        p("fx_mode", "Proc Mode", 1, "Enum", 1, 2, labels=["Chamber", "Diffuse", "BBD Taps"])
        logp("time", "Time", 1)
        p("form", "Form", 1, "Int", 60)
        p("cell", "Cell", 1, "Int", 0, 200, -100)
        p("seed", "Seed", 1, "Int", 17, 127)
        p("feed", "Feed", 1, "Int", 42, 200, -100)
        p("mix", "Mix", 1, "Int", 50)
        p("sync", "Sync", 1, "Toggle", 0, 1, labels=onoff)
        # SHIMMER (page 2)
        p("shimmer_on", "Shimmer", 2, "Toggle", 0, 1, labels=onoff)
        p("shimmer_mix", "Shm Mix", 2, "Int", 35)
        p("shimmer_pitch", "Shm Pitch", 2, "Int", 12, 24, -12)
        p("shimmer_decay", "Shm Decay", 2, "Int", 65)
        p("shimmer_tone", "Shm Tone", 2, "Int", 60)
        # MOD SOURCE (page 3)
        p("mod_norm", "Mod Norm", 3, "Enum", 0, 3, labels=["Cascade", "All LFO", "All Env", "Split"])
        logp("lfo_rate", "LFO Rate", 3)
        p("lfo_wave", "LFO Wave", 3, "Enum", 0, 3, labels=["Sine", "Triangle", "Drift", "Chaos"])
        p("lfo_depth", "LFO Amt", 3, "Int", 30)
        p("env_sens", "Env Sens", 3, "Int", 40)
        # MOD MATRIX (page 4)
        p("mod_field", ">Field", 4, "Int", 0, 200, -100)
        p("mod_time", ">Time", 4, "Int", 0, 200, -100)
        p("mod_form", ">Form", 4, "Int", 0, 200, -100)
        p("mod_cell", ">Cell", 4, "Int", 0, 200, -100)
        p("mod_feed", ">Feed", 4, "Int", 0, 200, -100)
        # Modulator On/Off switch (appended at end to preserve existing parameter indices; default On)
        p("lfo_on", "LFO On", 3, "Toggle", 1, 1, labels=onoff)

    for q in params:
        q.update(par="0", fwmin=0, modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"aether: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
        lo, hi = q["offset"], q["fwmax"] + q["offset"]
        if q["kind"] in ("Enum", "Toggle"):
            lo, hi = 0, len(q["labels"]) - 1
        if not lo <= q["default"] <= hi:
            sys.exit(f"aether: {q['symbol']}: default {q['default']} outside {lo}..{hi}")
    titles = AETHER_FX_PAGE_TITLES if fx else AETHER_PAGE_TITLES
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(titles.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Spice (Open303 diode-ladder TB-303 bass synth): open303/spice/
SPICE_VOICE = 31
# page 0 SYNTH, 1 DEVILFISH, 2 PLAY, 7 MIX (common/DrumPlugin.cpp kSpicePageNames)
SPICE_PAGE_TITLES = {0: "SYNTH", 1: "DEVILFISH", 2: "PLAY", 7: "MIX"}


def spice_params():
    """Maquina Spice parameters (open303/spice/engine/SpiceUnits.hpp)."""
    params = []

    def p(symbol, name, short, page, kind_, default, fwmax=127, offset=0, labels=None, fwmin=0):
        params.append(dict(symbol=symbol, name=name, short=short, page=page, kind=kind_, fwmax=fwmax,
                           offset=offset, labels=labels, default=default, fwmin=fwmin))

    p("tune", "Tune", "Tune", 0, "Int", 0, 127, -64)
    p("cutoff", "Cutoff", "Cutoff", 0, "Int", 30)
    p("resonance", "Resonance", "Resonance", 0, "Int", 64)
    p("env_mod", "Env Mod", "Env Mod", 0, "Int", 32)
    p("decay", "Decay", "Decay", 0, "Int", 38)
    p("accent", "Accent", "Accent", 0, "Int", 64)
    p("waveform", "Waveform", "Waveform", 0, "Int", 0)
    p("filter_mode", "Filter Mode", "Filter", 0, "Enum", 0, 3,
      labels=["TB-303", "LP 18dB", "LP 24dB", "LP 12dB"])
    p("slide_time", "Slide Time", "Slide", 1, "Int", 28)
    p("accent_decay", "Accent Decay", "Acc Decay", 1, "Int", 57)
    p("amp_sustain", "Amp Sustain", "Sustain", 1, "Int", 0)
    p("feedback_hpf", "Feedback HPF", "FB HPF", 1, "Int", 80)
    p("square_drive", "Square Drive", "Sq Drive", 1, "Int", 78)
    p("accent_vel", "Accent Vel", "Acc Vel", 2, "Int", 100, 127, fwmin=1)

    for q in params:
        q.update(par="0", modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"spice: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
        lo, hi = q["fwmin"] + q["offset"], q["fwmax"] + q["offset"]
        if q["kind"] in ("Enum", "Toggle"):
            lo, hi = 0, len(q["labels"]) - 1
        if not lo <= q["default"] <= hi:
            sys.exit(f"spice: {q['symbol']}: default {q['default']} outside {lo}..{hi}")
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(SPICE_PAGE_TITLES.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Array (Beads-inspired stereo granular / delay / reverb / wavetable): array/array/
ARRAY_VOICE = 32
# page 0 GRAIN, 1 RANDOM, 2 SPACE, 3 SOURCE, 7 MIX (common/DrumPlugin.cpp kArrayPageNames)
ARRAY_PAGE_TITLES = {0: "GRAIN", 1: "RANDOM", 2: "SPACE", 3: "SOURCE", 7: "MIX"}


def array_params():
    """Maquina Array parameters (array/array/engine/ArrayUnits.hpp)."""
    params = []

    def p(symbol, name, short, page, kind_, default, fwmax=127, offset=0, labels=None, fwmin=0):
        params.append(dict(symbol=symbol, name=name, short=short, page=page, kind=kind_, fwmax=fwmax,
                           offset=offset, labels=labels, default=default, fwmin=fwmin))

    # Page 0: GRAIN (primary Beads granular / delay controls)
    p("time", "Time", "Time", 0, "Int", 48)
    p("density", "Density", "Density", 0, "Int", 24, 127, -64)
    p("size", "Size", "Size", 0, "Int", 82)
    p("shape", "Shape", "Shape", 0, "Int", 72)
    p("pitch", "Pitch", "Pitch", 0, "Int", 0, 48, -24)

    # Page 1: RANDOM (the 4 Beads attenurandomizers: <0 peaky, >0 uniform)
    p("rand_time", "Time Rand", "Rnd Time", 1, "Int", 0, 127, -64)
    p("rand_size", "Size Rand", "Rnd Size", 1, "Int", 0, 127, -64)
    p("rand_shape", "Shape Rand", "Rnd Shape", 1, "Int", 0, 127, -64)
    p("rand_pitch", "Pitch Rand", "Rnd Pitch", 1, "Int", 0, 127, -64)

    # Page 2: SPACE (feedback, dry/wet, reverb, quality, stereo, freeze)
    p("feedback", "Feedback", "Feedback", 2, "Int", 32)
    p("dry_wet", "Dry/Wet", "Dry/Wet", 2, "Int", 64)
    p("reverb", "Reverb", "Reverb", 2, "Int", 36)
    p("quality", "Quality", "Quality", 2, "Enum", 1, 3,
      labels=["Cold", "Sunny", "Scorched", "Bright"])
    p("freeze", "Freeze", "Freeze", 2, "Toggle", 0, 1, labels=["Off", "On"])
    p("stereo", "Stereo", "Stereo", 2, "Int", 64)

    # Page 3: SOURCE & TRIGGERING (Audio / Plaits Wavetable, Seed Mode, Sync, Input)
    p("source", "Source", "Source", 3, "Enum", 0, 2,
      labels=["Audio", "Wavetable", "Both"])
    p("wt_bank", "WT Bank", "WT Bank", 3, "Enum", 0, 7,
      labels=["Harmonics", "Formants", "Digital", "Organ", "Vowels", "Waves", "Sweep", "Chaos"])
    p("seed_mode", "Seed Mode", "Seed", 3, "Enum", 0, 2,
      labels=["Latched", "Gated", "Trigger"])
    p("sync", "Tempo Sync", "Sync", 3, "Toggle", 0, 1, labels=["Off", "On"])
    p("in_gain", "Input Gain", "In Gain", 3, "Int", 0, 36, -12)
    p("midi_pitch", "MIDI Pitch", "MIDI V/O", 3, "Toggle", 1, 1, labels=["Off", "On"])

    for q in params:
        q.update(par="0", modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"array: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
        lo, hi = q["fwmin"] + q["offset"], q["fwmax"] + q["offset"]
        if q["kind"] in ("Enum", "Toggle"):
            lo, hi = 0, len(q["labels"]) - 1
        if not lo <= q["default"] <= hi:
            sys.exit(f"array: {q['symbol']}: default {q['default']} outside {lo}..{hi}")
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(ARRAY_PAGE_TITLES.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Nebel (Clouds Superparasites: Oliverb, Looping Delay, Beat-Repeat, etc.): mutable-instruments/nebel/
NEBEL_VOICE = 33
# page 0 TEXTURE, 1 BLEND, 2 MODE, 7 MIX (common/DrumPlugin.cpp kNebelPageNames)
NEBEL_PAGE_TITLES = {0: "TEXTURE", 1: "BLEND", 2: "MODE", 7: "MIX"}


def nebel_params():
    """Maquina Nebel parameters (mutable-instruments/nebel/engine/NebelUnits.hpp)."""
    params = []

    def p(symbol, name, short, page, kind_, default, fwmax=127, offset=0, labels=None, fwmin=0):
        params.append(dict(symbol=symbol, name=name, short=short, page=page, kind=kind_, fwmax=fwmax,
                           offset=offset, labels=labels, default=default, fwmin=fwmin))

    # Page 2: MODE & ENGINE
    p("mode", "Mode", "Mode", 2, "Enum", 4, 7,
      labels=["Granular", "Stretch", "Loop Delay", "Spectral", "Oliverb", "Resonestor", "Beat Repeat", "Spec Cloud"])
    p("quality", "Quality", "Quality", 2, "Enum", 0, 3,
      labels=["16b Stereo", "16b Mono", "8b Stereo", "8b Mono"])

    # Page 0: TEXTURE (Clouds 5 primary knobs)
    p("position", "Position", "Position", 0, "Int", 48)
    p("size", "Size", "Size", 0, "Int", 80)
    p("pitch", "Pitch", "Pitch", 0, "Int", 0, 48, -24)
    p("density", "Density", "Density", 0, "Int", 76)
    p("texture", "Texture", "Texture", 0, "Int", 64)

    # Page 1: BLEND (Clouds 4 blend knobs)
    p("dry_wet", "Dry/Wet", "Dry/Wet", 1, "Int", 64)
    p("stereo", "Stereo", "Stereo", 1, "Int", 80)
    p("feedback", "Feedback", "Feedback", 1, "Int", 32)
    p("reverb", "Reverb", "Reverb", 1, "Int", 36)

    # Page 2: PERFORMANCE & CLOCK
    p("freeze", "Freeze", "Freeze", 2, "Toggle", 0, 1, labels=["Off", "On"])
    p("reverse", "Reverse", "Reverse", 2, "Toggle", 0, 1, labels=["Off", "On"])
    p("sync", "Tempo Sync", "Sync", 2, "Toggle", 0, 1, labels=["Off", "On"])
    p("in_gain", "Input Gain", "In Gain", 2, "Int", 0, 30, -12)
    p("midi_pitch", "MIDI Pitch", "MIDI V/O", 2, "Toggle", 1, 1, labels=["Off", "On"])

    for q in params:
        q.update(par="0", modtargets=None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"nebel: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
        lo, hi = q["fwmin"] + q["offset"], q["fwmax"] + q["offset"]
        if q["kind"] in ("Enum", "Toggle"):
            lo, hi = 0, len(q["labels"]) - 1
        if not lo <= q["default"] <= hi:
            sys.exit(f"nebel: {q['symbol']}: default {q['default']} outside {lo}..{hi}")
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(NEBEL_PAGE_TITLES.items())]
    return params, [pg for pg in pages if pg["controls"]]


# Maquina Elektron Series (gearmulator-md-mm mdLib): 5 Machinedrum + 6 Monomachine plugins
DRUM_TRX_VOICE  = 34
DRUM_EFM_VOICE  = 35
DRUM_E12_VOICE  = 36
DRUM_PI_VOICE   = 37
DRUM_FX_VOICE   = 38
MONO_SW_VOICE   = 39
MONO_SID_VOICE  = 40
MONO_FM_VOICE   = 41
MONO_VO_VOICE   = 42
MONO_DIGI_VOICE = 43
MONO_FX_VOICE   = 44
DRUM_ALL_VOICE  = 45
MONO_ALL_VOICE  = 46

ELEKTRON_DRUM_ALL_MODELS = [
    "OFF", "GND-SN", "GND-NS",
    "TRX-BD", "TRX-B2", "TRX-SD", "TRX-XT", "TRX-CP", "TRX-RS", "TRX-CB",
    "TRX-CH", "TRX-OH", "TRX-CY", "TRX-MA", "TRX-CL", "TRX-XC",
    "EFM-BD", "EFM-SD", "EFM-XT", "EFM-CP", "EFM-RS", "EFM-CB", "EFM-HH", "EFM-CY",
    "E12-BD", "E12-SD", "E12-HT", "E12-LT", "E12-CP", "E12-RS", "E12-CB", "E12-CH",
    "E12-OH", "E12-RC", "E12-CC", "E12-BR", "E12-TA", "E12-TR", "E12-SH", "E12-BC",
    "PI-BD", "PI-SD", "PI-XT", "PI-ML", "PI-MA", "PI-RS", "PI-RC", "PI-CC", "PI-HH",
]
ELEKTRON_DRUM_ALL_DEFAULTS = {
    0: (4,  [40, 72, 52, 24, 40,  8,  0, 16]),  # T01 BD: TRX-B2
    1: (5,  [64, 56, 36, 40, 88, 64, 64,  0]),  # T02 SD: TRX-SD
    2: (18, [56, 64, 44, 44, 40, 56, 48, 12]),  # T03 HT: EFM-XT
    3: (27, [64, 84,  0,  0,  0,  0, 32, 64]),  # T04 MT: E12-LT
    4: (42, [56, 68, 64, 48, 64, 28, 64, 48]),  # T05 LT: PI-XT
    5: (7,  [64, 72, 64, 48, 56, 36, 52, 64]),  # T06 CP: TRX-CP
    6: (10, [32, 36, 56, 96, 64,  0,  0,  0]),  # T07 RS: TRX-CH
    7: (11, [32, 76, 48, 96, 64,  0,  0,  0]),  # T08 CB: TRX-OH
}
ELEKTRON_MONO_ALL_MODELS = [
    "OFF", "SWAVE-SAW", "SWAVE-PUL", "SWAVE-ENS", "SID-6581",
    "FM+-STAT", "FM+-PAR", "FM+-DYN", "VO-6",
    "DPRO-WAVE", "DPRO-BBOX", "DPRO-DDRW", "DPRO-DENS",
    "FX-THRU", "FX-REV", "FX-CHOR", "FX-DYN", "FX-RING", "FX-PHAS", "FX-FLNG",
]
ELEKTRON_MONO_ALL_DEFAULTS = {
    0: (1,  [64, 48, 32,  0,  0,  0, 64,  0], 0),  # T1: SWAVE-SAW
    1: (4,  [ 2, 64, 24, 32,  0, 64,  0,  0], 0),  # T2: SID-6581
    2: (5,  [32, 64, 64, 24, 64, 64, 64,110], 0),  # T3: FM+-STAT
    3: (8,  [ 0, 32, 64, 32, 64, 64,110, 64], 0),  # T4: VO-6
    4: (9,  [ 0, 64,  0, 64,  0, 64,  0,110], 0),  # T5: DPRO-WAVE
    5: (14, [72, 76, 48, 16,104, 24, 64,127], 2),  # T6: FX-REV (in=CD)
}
ELEKTRON_DRUM_ALL_PAGE_TITLES = {
    0: "T01 BD", 1: "T02 SD", 2: "T03 HT", 3: "T04 MT", 4: "T05 LT", 5: "T06 CP", 6: "T07 RS", 7: "T08 CB",
    8: "T09-12", 9: "T13-16", 10: "DELAY", 11: "REVERB", 12: "MASTER EQ", 13: "DYNAMIX", 14: "MIX",
}
ELEKTRON_MONO_ALL_PAGE_TITLES = {
    0: "TRACK 1", 1: "TRACK 2", 2: "TRACK 3", 3: "TRACK 4", 4: "TRACK 5", 5: "TRACK 6", 6: "GLOBAL", 7: "MIX",
}

ELEKTRON_DRUM_PAGE_TITLES = {0: "SYNTHESIS", 1: "TRACK FX", 2: "ROUTING", 3: "LFO", 7: "MIX"}
ELEKTRON_DRUM_FX_PAGE_TITLES = {0: "INPUT", 1: "TRACK FX", 2: "DELAY", 3: "REVERB", 4: "MASTER EQ", 5: "DYNAMIX", 7: "MIX"}
ELEKTRON_MONO_PAGE_TITLES = {0: "SYNTHESIS", 1: "AMP", 2: "FILTER", 3: "EFFECTS", 4: "LFO 1", 5: "LFO 2", 6: "LFO 3", 7: "MIX"}

ELEKTRON_DRUM_MODELS = {
    "drum_trx": (["TRX-BD", "TRX-B2", "TRX-SD", "TRX-XT", "TRX-CP", "TRX-RS", "TRX-CB",
                  "TRX-CH", "TRX-OH", "TRX-CY", "TRX-MA", "TRX-CL", "TRX-XC"],
                 [48, 64, 48, 32, 48, 12, 24, 0]),
    "drum_efm": (["EFM-BD", "EFM-SD", "EFM-XT", "EFM-CP", "EFM-RS", "EFM-CB", "EFM-HH", "EFM-CY"],
                 [44, 68, 52, 32, 48, 40, 36, 16]),
    "drum_e12": (["E12-BD", "E12-SD", "E12-HT", "E12-LT", "E12-CP", "E12-RS", "E12-CB", "E12-CH",
                  "E12-OH", "E12-RC", "E12-CC", "E12-BR", "E12-TA", "E12-TR", "E12-SH", "E12-BC"],
                 [64, 84, 32, 40, 0, 0, 32, 64]),
    "drum_pi":  (["PI-BD", "PI-SD", "PI-XT", "PI-ML", "PI-MA", "PI-RS", "PI-RC", "PI-CC", "PI-HH"],
                 [44, 68, 72, 48, 40, 32, 64, 32]),
}

ELEKTRON_MONO_MODELS = {
    "mono_sw":   (["SWAVE-SAW", "SWAVE-PUL", "SWAVE-ENS"], [64, 64, 0, 32, 0, 0, 0, 110]),
    "mono_sid":  (None, [2, 64, 24, 32, 0, 64, 0, 0]),
    "mono_fm":   (["FM+-STAT", "FM+-PAR", "FM+-DYN"], [32, 64, 64, 24, 64, 64, 64, 110]),
    "mono_vo":   (None, [0, 32, 64, 32, 64, 64, 110, 64]),
    "mono_digi": (["DPRO-WAVE", "DPRO-BBOX", "DPRO-DDRW", "DPRO-DENS"], [0, 64, 0, 64, 0, 64, 0, 110]),
    "mono_fx":   (["FX-THRU", "FX-REV", "FX-CHOR", "FX-DYN", "FX-RING", "FX-PHAS", "FX-FLNG"],
                  [127, 0, 0, 0, 0, 0, 0, 127]),
}


def _validate_elektron(vid, params, page_titles):
    for q in params:
        q.setdefault("modtargets", None)
        if len(q["short"]) > MAX_SHORT_NAME:
            sys.exit(f"{vid}: '{q['short']}' is longer than {MAX_SHORT_NAME} characters")
        lo, hi = q["fwmin"] + q["offset"], q["fwmax"] + q["offset"]
        if q["kind"] in ("Enum", "Toggle"):
            lo, hi = 0, len(q["labels"]) - 1
        if not lo <= q["default"] <= hi:
            sys.exit(f"{vid}: {q['symbol']}: default {q['default']} outside {lo}..{hi}")
    pages = [dict(title=t, controls=[q["symbol"] for q in params if q["page"] == i])
             for i, t in sorted(page_titles.items())]
    return params, [pg for pg in pages if pg["controls"]]


def elektron_drum_params(vid):
    """Maquina Drum TRX / EFM / E12 / PI parameters (elektron/engine/ElektronHost.hpp)."""
    models, sdefs = ELEKTRON_DRUM_MODELS[vid]
    params = []

    def p(sym, short, page, par, kind_, default, fwmax=127, labels=None):
        params.append(dict(symbol=sym, name=short, short=short, page=page, par=str(par),
                           kind=kind_, fwmin=0, fwmax=fwmax, offset=0, labels=labels, default=default))

    # Page 0: SYNTHESIS (Model + P1..P8)
    p("ed_model", "Model", 0, 0, "Enum", 0, len(models) - 1, labels=models)
    for i in range(8):
        p(f"ed_s{i+1}", f"Synth {i+1}", 0, 10 + i, "Int", sdefs[i])

    # Page 1: TRACK FX (AM, EQ, Filter, SRR)
    p("ed_am_d", "AM Depth", 1, 20, "Int", 0)
    p("ed_am_r", "AM Rate",  1, 21, "Int", 32)
    p("ed_eq_f", "EQ Freq",  1, 22, "Int", 64)
    p("ed_eq_g", "EQ Gain",  1, 23, "Int", 64)
    p("ed_flt_b", "Flt Base", 1, 24, "Int", 0)
    p("ed_flt_w", "Flt Wdth", 1, 25, "Int", 127)
    p("ed_flt_q", "Flt Q",    1, 26, "Int", 0)
    p("ed_srr",   "SRR",      1, 27, "Int", 0)

    # Page 2: ROUTING
    p("ed_dist",     "Distort",  2, 30, "Int", 0)
    p("ed_vol",      "Volume",   2, 31, "Int", 110)
    p("ed_pan",      "Pan",      2, 32, "Int", 64)
    p("ed_del_send", "Del Send", 2, 33, "Int", 0)
    p("ed_rev_send", "Rev Send", 2, 34, "Int", 0)

    # Page 3: LFO
    p("ed_lfo_spd",  "LFO Spd",  3, 35, "Int", 32)
    p("ed_lfo_dpth", "LFO Amt",  3, 36, "Int", 0)
    p("ed_lfo_shp",  "LFO Mix",  3, 37, "Int", 0)
    p("ed_lfo_dest", "LFO Dest", 3, 38, "Int", 0, 23)
    p("ed_lfo_w1",   "LFO Wav1", 3, 39, "Enum", 0, 5, labels=["Tri", "InvTri", "Saw", "Sqr", "Exp", "Rnd"])
    p("ed_lfo_w2",   "LFO Wav2", 3, 40, "Enum", 0, 5, labels=["Tri", "InvTri", "Saw", "Sqr", "Exp", "Rnd"])
    p("ed_lfo_mode", "LFO Mode", 3, 41, "Enum", 0, 2, labels=["Free", "Trig", "Hold"])

    # Page 7: MIX / PLAY
    p("ed_key_track", "Key Trk", 7, 2, "Toggle", 0, 1, labels=["Off", "On"])

    return _validate_elektron(vid, params, ELEKTRON_DRUM_PAGE_TITLES)


def elektron_drum_fx_params():
    """Maquina Drum FX parameters (MD INP-G/F/E + Track FX + Master Delay/Reverb/EQ/Dynamix)."""
    params = []

    def p(sym, short, page, par, kind_, default, fwmax=127, labels=None):
        params.append(dict(symbol=sym, name=short, short=short, page=page, par=str(par),
                           kind=kind_, fwmin=0, fwmax=fwmax, offset=0, labels=labels, default=default))

    # Page 0: INPUT MACHINE
    p("ed_model", "In Mode", 0, 0, "Enum", 0, 2, labels=["INP-G", "INP-F", "INP-E"])
    in_defs = [127, 0, 0, 127, 127, 0, 0, 0]
    for i in range(8):
        p(f"ed_s{i+1}", f"Input {i+1}", 0, 10 + i, "Int", in_defs[i])

    # Page 1: TRACK FX
    p("ed_am_d",     "AM Depth", 1, 20, "Int", 0)
    p("ed_am_r",     "AM Rate",  1, 21, "Int", 32)
    p("ed_eq_f",     "EQ Freq",  1, 22, "Int", 64)
    p("ed_eq_g",     "EQ Gain",  1, 23, "Int", 64)
    p("ed_flt_b",    "Flt Base", 1, 24, "Int", 0)
    p("ed_flt_w",    "Flt Wdth", 1, 25, "Int", 127)
    p("ed_flt_q",    "Flt Q",    1, 26, "Int", 0)
    p("ed_srr",      "SRR",      1, 27, "Int", 0)
    p("ed_dist",     "Distort",  1, 30, "Int", 0)
    p("ed_del_send", "Del Send", 1, 33, "Int", 48)
    p("ed_rev_send", "Rev Send", 1, 34, "Int", 40)

    # Page 2: MASTER DELAY (0x5D)
    del_specs = [("ed_mdel_time", "Del Time", 48), ("ed_mdel_mod", "Del Mod", 0),
                 ("ed_mdel_mfrq", "Del MFrq", 32), ("ed_mdel_fb", "Del FB", 48),
                 ("ed_mdel_fltf", "Del FltF", 0),  ("ed_mdel_fltw", "Del FltW", 127),
                 ("ed_mdel_mono", "Del Mono", 0),  ("ed_mdel_lev", "Del Lev", 100)]
    for i, (sym, sh, d) in enumerate(del_specs):
        p(sym, sh, 2, 50 + i, "Int", d)

    # Page 3: MASTER REVERB (0x5E)
    rev_specs = [("ed_mrev_dvol", "Rev DVol", 0),  ("ed_mrev_pred", "Rev PreD", 20),
                 ("ed_mrev_dec",  "Rev Dec",  68), ("ed_mrev_damp", "Rev Damp", 48),
                 ("ed_mrev_hpf",  "Rev HPF",  16), ("ed_mrev_lpf",  "Rev LPF", 104),
                 ("ed_mrev_gate", "Rev Gate", 0),  ("ed_mrev_lev",  "Rev Lev", 100)]
    for i, (sym, sh, d) in enumerate(rev_specs):
        p(sym, sh, 3, 60 + i, "Int", d)

    # Page 4: MASTER EQ (0x5F)
    meq_specs = [("ed_meq_lf", "EQ LoFrq", 32), ("ed_meq_lg", "EQ LoGn", 64),
                 ("ed_meq_hf", "EQ HiFrq", 96), ("ed_meq_hg", "EQ HiGn", 64),
                 ("ed_meq_pf", "EQ PkFrq", 64), ("ed_meq_pg", "EQ PkGn", 64),
                 ("ed_meq_pq", "EQ PkQ",   32), ("ed_meq_gn", "EQ Gain", 64)]
    for i, (sym, sh, d) in enumerate(meq_specs):
        p(sym, sh, 4, 70 + i, "Int", d)

    # Page 5: MASTER DYNAMIX (0x60)
    dyn_specs = [("ed_mdyn_atk",  "Dyn Atk",  24), ("ed_mdyn_rel", "Dyn Rel", 56),
                 ("ed_mdyn_trsh", "Dyn Trsh", 96), ("ed_mdyn_rat", "Dyn Rat", 32),
                 ("ed_mdyn_knee", "Dyn Knee", 32), ("ed_mdyn_hpf", "Dyn HPF", 0),
                 ("ed_mdyn_out",  "Dyn Out",  64), ("ed_mdyn_mix", "Dyn Mix", 0)]
    for i, (sym, sh, d) in enumerate(dyn_specs):
        p(sym, sh, 5, 80 + i, "Int", d)

    return _validate_elektron("drum_fx", params, ELEKTRON_DRUM_FX_PAGE_TITLES)


def elektron_mono_params(vid):
    """Maquina Mono SW / SID / FM+ / VO / Digi / FX parameters (elektron/engine/ElektronHost.hpp)."""
    models, sdefs = ELEKTRON_MONO_MODELS[vid]
    is_fx = (vid == "mono_fx")
    params = []

    def p(sym, short, page, par, kind_, default, fwmax=127, labels=None):
        params.append(dict(symbol=sym, name=short, short=short, page=page, par=str(par),
                           kind=kind_, fwmin=0, fwmax=fwmax, offset=0, labels=labels, default=default))

    # Page 0: SYNTHESIS / FX MACHINE
    if models is not None:
        p("em_model", "Model", 0, 0, "Enum", 0, len(models) - 1, labels=models)
    if not is_fx:
        p("em_voicing", "Voicing", 0, 1, "Enum", 0, 1, labels=["Mono", "Poly 6"])
    for i in range(8):
        p(f"em_s{i+1}", f"Synth {i+1}", 0, 10 + i, "Int", sdefs[i])

    # Page 1: AMP (DIST is bipolar -64..+63: 64 = 0 dB clean, 0 = -64 full attenuation)
    amp_defs = [0, 127, 127, 127, 64, 115, 64, 0] if is_fx else [0, 16, 56, 36, 64, 110, 64, 0]
    amp_specs = [("em_amp_atk", "Amp Atk"), ("em_amp_hold", "Amp Hold"), ("em_amp_dec", "Amp Dec"),
                 ("em_amp_rel", "Amp Rel"), ("em_amp_dist", "Amp Dist"), ("em_amp_vol", "Amp Vol"),
                 ("em_amp_pan", "Amp Pan"), ("em_amp_port", "Porta")]
    for i, (sym, sh) in enumerate(amp_specs):
        p(sym, sh, 1, 100 + i, "Int", amp_defs[i])

    # Page 2: FILTER
    flt_specs = [("em_flt_base", "Flt Base", 0),   ("em_flt_wdth", "Flt Wdth", 127),
                 ("em_flt_hpq",  "Flt HPQ",  0),   ("em_flt_lpq",  "Flt LPQ",  0),
                 ("em_flt_atk",  "Flt Atk",  0),   ("em_flt_dec",  "Flt Dec",  48),
                 ("em_flt_bofs", "Base Ofs", 0),   ("em_flt_wofs", "Wdth Ofs", 0)]
    for i, (sym, sh, d) in enumerate(flt_specs):
        p(sym, sh, 2, 110 + i, "Int", d)

    # Page 3: TRACK EFFECTS
    fx_specs = [("em_fx_eqf", "EQ Freq", 64), ("em_fx_eqg", "EQ Gain", 64),
                ("em_fx_srr", "SRR",      0), ("em_fx_dt",  "Del Time", 32),
                ("em_fx_ds",  "Del Send", 0), ("em_fx_dfb", "Del FB",  40),
                ("em_fx_db",  "Del Base", 0), ("em_fx_dw",  "Del Wdth", 127)]
    for i, (sym, sh, d) in enumerate(fx_specs):
        p(sym, sh, 3, 120 + i, "Int", d)

    # Pages 4..6: LFO 1..3
    lfo_pages = ["Synth", "Amp", "Filter", "FX", "LFO1", "LFO2", "LFO3"]
    lfo_trigs = ["Free", "Trig", "Hold", "One", "Half"]
    lfo_waves = ["Tri", "InvTri", "Saw", "InvSaw", "Sqr", "InvSqr", "Exp", "InvExp", "Ramp", "InvRmp", "Rnd"]
    for ln, base_par, pg in ((1, 130, 4), (2, 140, 5), (3, 150, 6)):
        p(f"em_lfo{ln}_pg",   f"L{ln} Page", pg, base_par + 0, "Enum", 2, len(lfo_pages) - 1, labels=lfo_pages)
        p(f"em_lfo{ln}_dst",  f"L{ln} Dest", pg, base_par + 1, "Int",  0, 7)
        p(f"em_lfo{ln}_trg",  f"L{ln} Trig", pg, base_par + 2, "Enum", 0, len(lfo_trigs) - 1, labels=lfo_trigs)
        p(f"em_lfo{ln}_wav",  f"L{ln} Wave", pg, base_par + 3, "Enum", 0, len(lfo_waves) - 1, labels=lfo_waves)
        p(f"em_lfo{ln}_mlt",  f"L{ln} Mult", pg, base_par + 4, "Int",  2, 63)
        p(f"em_lfo{ln}_spd",  f"L{ln} Spd",  pg, base_par + 5, "Int", 32)
        p(f"em_lfo{ln}_int",  f"L{ln} Intl", pg, base_par + 6, "Int",  0)
        p(f"em_lfo{ln}_dpt",  f"L{ln} Amt",  pg, base_par + 7, "Int",  0)

    return _validate_elektron(vid, params, ELEKTRON_MONO_PAGE_TITLES)


def elektron_drum_all_params():
    """All-in-One Maquina Drum (16 tracks + Master Delay/Reverb/EQ/Dynamix)."""
    params = []
    lfo_waves = ["Tri", "InvTri", "Saw", "Sqr", "Exp", "Rnd"]
    lfo_modes = ["Free", "Trig", "Hold"]
    out_buses = ["AB", "A", "B", "C", "D", "E", "F"]

    def p(sym, short, page, par, kind_, default, fwmax=127, labels=None):
        params.append(dict(symbol=sym, name=short, short=short, page=page, par=str(par),
                           kind=kind_, fwmin=0, fwmax=fwmax, offset=0, labels=labels, default=default))

    for t in range(16):
        tn = t + 1
        pg = t if t < 8 else (8 if t < 12 else 9)
        enc = lambda loc, tr=t: ((tr + 1) << 8) | loc
        mdef, sdefs = ELEKTRON_DRUM_ALL_DEFAULTS.get(t, (0, [64, 64, 48, 32, 48, 32, 32, 0]))
        p(f"t{tn}_model", f"T{tn} Model", pg, enc(0), "Enum", mdef, len(ELEKTRON_DRUM_ALL_MODELS) - 1,
          labels=ELEKTRON_DRUM_ALL_MODELS)
        p(f"t{tn}_lev",   f"T{tn} Level", pg, enc(3), "Int", 115)
        p(f"t{tn}_mute",  f"T{tn} Mute",  pg, enc(4), "Toggle", 0, 1, labels=["Off", "On"])
        p(f"t{tn}_out",   f"T{tn} Out",   pg, enc(5), "Enum", 0, 6, labels=out_buses)
        for i in range(8):
            p(f"t{tn}_s{i+1}", f"T{tn} P{i+1}", pg, enc(10 + i), "Int", sdefs[i])
        p(f"t{tn}_am_d",     f"T{tn} AMD",  pg, enc(20), "Int", 0)
        p(f"t{tn}_am_r",     f"T{tn} AMR",  pg, enc(21), "Int", 32)
        p(f"t{tn}_eq_f",     f"T{tn} EQF",  pg, enc(22), "Int", 64)
        p(f"t{tn}_eq_g",     f"T{tn} EQG",  pg, enc(23), "Int", 64)
        p(f"t{tn}_flt_b",    f"T{tn} FltB", pg, enc(24), "Int", 0)
        p(f"t{tn}_flt_w",    f"T{tn} FltW", pg, enc(25), "Int", 127)
        p(f"t{tn}_flt_q",    f"T{tn} FltQ", pg, enc(26), "Int", 0)
        p(f"t{tn}_srr",      f"T{tn} SRR",  pg, enc(27), "Int", 0)
        p(f"t{tn}_dist",     f"T{tn} Dist", pg, enc(30), "Int", 0)
        p(f"t{tn}_vol",      f"T{tn} Vol",  pg, enc(31), "Int", 110)
        p(f"t{tn}_pan",      f"T{tn} Pan",  pg, enc(32), "Int", 64)
        p(f"t{tn}_del_send", f"T{tn} Del",  pg, enc(33), "Int", 0)
        p(f"t{tn}_rev_send", f"T{tn} Rev",  pg, enc(34), "Int", 0)
        p(f"t{tn}_lfo_spd",  f"T{tn} LSpd", pg, enc(35), "Int", 32)
        p(f"t{tn}_lfo_dpth", f"T{tn} LDpt", pg, enc(36), "Int", 0)
        p(f"t{tn}_lfo_shp",  f"T{tn} LShp", pg, enc(37), "Int", 0)
        p(f"t{tn}_lfo_dest", f"T{tn} LDst", pg, enc(38), "Int", 0, 23)
        p(f"t{tn}_lfo_w1",   f"T{tn} LW1",  pg, enc(39), "Enum", 0, 5, labels=lfo_waves)
        p(f"t{tn}_lfo_w2",   f"T{tn} LW2",  pg, enc(40), "Enum", 0, 5, labels=lfo_waves)
        p(f"t{tn}_lfo_mode", f"T{tn} LMod", pg, enc(41), "Enum", 0, 2, labels=lfo_modes)

    p("ed_mdel_time", "Del Time", 10, 50, "Int", 48)
    p("ed_mdel_mod",  "Del Mod",  10, 51, "Int", 0)
    p("ed_mdel_mfrq", "Del MFrq", 10, 52, "Int", 32)
    p("ed_mdel_fb",   "Del FB",   10, 53, "Int", 44)
    p("ed_mdel_fltf", "Del FltF", 10, 54, "Int", 64)
    p("ed_mdel_fltw", "Del FltW", 10, 55, "Int", 127)
    p("ed_mdel_mono", "Del Mono", 10, 56, "Int", 0)
    p("ed_mdel_lev",  "Del Lev",  10, 57, "Int", 100)

    p("ed_mrev_dvol", "Rev DVol", 11, 60, "Int", 64)
    p("ed_mrev_pred", "Rev PreD", 11, 61, "Int", 16)
    p("ed_mrev_dec",  "Rev Dec",  11, 62, "Int", 64)
    p("ed_mrev_damp", "Rev Damp", 11, 63, "Int", 48)
    p("ed_mrev_hpf",  "Rev HPF",  11, 64, "Int", 16)
    p("ed_mrev_lpf",  "Rev LPF",  11, 65, "Int", 112)
    p("ed_mrev_gate", "Rev Gate", 11, 66, "Int", 0)
    p("ed_mrev_lev",  "Rev Lev",  11, 67, "Int", 100)

    p("ed_meq_lf", "MEQ LF", 12, 70, "Int", 32)
    p("ed_meq_lg", "MEQ LG", 12, 71, "Int", 64)
    p("ed_meq_hf", "MEQ HF", 12, 72, "Int", 96)
    p("ed_meq_hg", "MEQ HG", 12, 73, "Int", 64)
    p("ed_meq_pf", "MEQ PF", 12, 74, "Int", 64)
    p("ed_meq_pg", "MEQ PG", 12, 75, "Int", 64)
    p("ed_meq_pq", "MEQ PQ", 12, 76, "Int", 32)
    p("ed_meq_gn", "MEQ Gain", 12, 77, "Int", 64)

    p("ed_mdyn_atk",  "Dyn Atk",  13, 80, "Int", 16)
    p("ed_mdyn_rel",  "Dyn Rel",  13, 81, "Int", 48)
    p("ed_mdyn_trsh", "Dyn Trsh", 13, 82, "Int", 127)
    p("ed_mdyn_rat",  "Dyn Rat",  13, 83, "Int", 32)
    p("ed_mdyn_knee", "Dyn Knee", 13, 84, "Int", 32)
    p("ed_mdyn_hpf",  "Dyn HPF",  13, 85, "Int", 0)
    p("ed_mdyn_out",  "Dyn Out",  13, 86, "Int", 64)
    p("ed_mdyn_mix",  "Dyn Mix",  13, 87, "Int", 0)

    return _validate_elektron("drum", params, ELEKTRON_DRUM_ALL_PAGE_TITLES)


def elektron_mono_all_params():
    """All-in-One Maquina Mono (6 tracks Multi/Poly-6 + internal FX bus routing)."""
    params = []
    lfo_pages = ["Synth", "Amp", "Filter", "FX"]
    lfo_trigs = ["Free", "Trig", "Hold", "One", "Half"]
    lfo_waves = ["Tri", "InvTri", "Saw", "InvSaw", "Sqr", "Exp", "InvExp", "Ramp", "InvRmp", "Sin", "Rnd"]
    out_buses = ["AB", "CD", "EF"]
    in_buses = ["None", "AB", "CD", "EF"]

    def p(sym, short, page, par, kind_, default, fwmax=127, labels=None):
        params.append(dict(symbol=sym, name=short, short=short, page=page, par=str(par),
                           kind=kind_, fwmin=0, fwmax=fwmax, offset=0, labels=labels, default=default))

    p("mm_voicing", "Mode", 6, 1, "Enum", 0, 1, labels=["Multi", "Poly-6"])

    for t in range(6):
        tn = t + 1
        enc = lambda loc, tr=t: ((tr + 1) << 8) | loc
        mdef, sdefs, indef = ELEKTRON_MONO_ALL_DEFAULTS[t]
        p(f"t{tn}_model", f"T{tn} Model", t, enc(0), "Enum", mdef, len(ELEKTRON_MONO_ALL_MODELS) - 1,
          labels=ELEKTRON_MONO_ALL_MODELS)
        p(f"t{tn}_lev",   f"T{tn} Level", t, enc(3), "Int", 115)
        p(f"t{tn}_mute",  f"T{tn} Mute",  t, enc(4), "Toggle", 0, 1, labels=["Off", "On"])
        p(f"t{tn}_out",   f"T{tn} Out",   t, enc(5), "Enum", 0, 2, labels=out_buses)
        p(f"t{tn}_in",    f"T{tn} In",    t, enc(6), "Enum", indef, 3, labels=in_buses)
        for i in range(8):
            p(f"t{tn}_s{i+1}", f"T{tn} P{i+1}", t, enc(10 + i), "Int", sdefs[i])
        p(f"t{tn}_amp_atk",  f"T{tn} Atk",  t, enc(100), "Int", 0)
        p(f"t{tn}_amp_hold", f"T{tn} Hold", t, enc(101), "Int", 127 if mdef >= 13 else 32)
        p(f"t{tn}_amp_dec",  f"T{tn} Dec",  t, enc(102), "Int", 127 if mdef >= 13 else 64)
        p(f"t{tn}_amp_rel",  f"T{tn} Rel",  t, enc(103), "Int", 127 if mdef >= 13 else 48)
        p(f"t{tn}_amp_dist", f"T{tn} Dist", t, enc(104), "Int", 64)
        p(f"t{tn}_amp_vol",  f"T{tn} Vol",  t, enc(105), "Int", 115)
        p(f"t{tn}_amp_pan",  f"T{tn} Pan",  t, enc(106), "Int", 64)
        p(f"t{tn}_amp_port", f"T{tn} Port", t, enc(107), "Int", 0)
        p(f"t{tn}_flt_base", f"T{tn} Base", t, enc(110), "Int", 0)
        p(f"t{tn}_flt_wdth", f"T{tn} Wdth", t, enc(111), "Int", 127)
        p(f"t{tn}_flt_hpq",  f"T{tn} HPQ",  t, enc(112), "Int", 0)
        p(f"t{tn}_flt_lpq",  f"T{tn} LPQ",  t, enc(113), "Int", 0)
        p(f"t{tn}_flt_atk",  f"T{tn} FAtk", t, enc(114), "Int", 0)
        p(f"t{tn}_flt_dec",  f"T{tn} FDec", t, enc(115), "Int", 48)
        p(f"t{tn}_flt_bofs", f"T{tn} BOfs", t, enc(116), "Int", 0)
        p(f"t{tn}_flt_wofs", f"T{tn} WOfs", t, enc(117), "Int", 0)
        p(f"t{tn}_fx_eqf", f"T{tn} EQF", t, enc(120), "Int", 64)
        p(f"t{tn}_fx_eqg", f"T{tn} EQG", t, enc(121), "Int", 64)
        p(f"t{tn}_fx_srr", f"T{tn} SRR", t, enc(122), "Int", 0)
        p(f"t{tn}_fx_dt",  f"T{tn} DlyT", t, enc(123), "Int", 32)
        p(f"t{tn}_fx_ds",  f"T{tn} DlyS", t, enc(124), "Int", 0)
        p(f"t{tn}_fx_dfb", f"T{tn} DlyF", t, enc(125), "Int", 32)
        p(f"t{tn}_fx_db",  f"T{tn} DlyB", t, enc(126), "Int", 0)
        p(f"t{tn}_fx_dw",  f"T{tn} DlyW", t, enc(127), "Int", 127)
        for li, lbase in ((1, 130), (2, 140), (3, 150)):
            p(f"t{tn}_lfo{li}_pg",  f"T{tn} L{li}P", t, enc(lbase + 0), "Enum", 2, 3, labels=lfo_pages)
            p(f"t{tn}_lfo{li}_dst", f"T{tn} L{li}D", t, enc(lbase + 1), "Int", 0, 7)
            p(f"t{tn}_lfo{li}_trg", f"T{tn} L{li}T", t, enc(lbase + 2), "Enum", 0, 4, labels=lfo_trigs)
            p(f"t{tn}_lfo{li}_wav", f"T{tn} L{li}W", t, enc(lbase + 3), "Enum", 0, 10, labels=lfo_waves)
            p(f"t{tn}_lfo{li}_mlt", f"T{tn} L{li}M", t, enc(lbase + 4), "Int", 2, 63)
            p(f"t{tn}_lfo{li}_spd", f"T{tn} L{li}S", t, enc(lbase + 5), "Int", 32)
            p(f"t{tn}_lfo{li}_int", f"T{tn} L{li}I", t, enc(lbase + 6), "Int", 0)
            p(f"t{tn}_lfo{li}_dpt", f"T{tn} L{li}A", t, enc(lbase + 7), "Int", 0)

    return _validate_elektron("mono", params, ELEKTRON_MONO_ALL_PAGE_TITLES)


NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def read(path):
    with open(os.path.join(FW, path), encoding="latin-1") as f:
        return f.read()


def strip_comments(s):
    """Remove C comments, honouring string/char literals and comment order."""
    out, i, n = [], 0, len(s)
    while i < n:
        c = s[i]
        if c in "\"'":
            j = i + 1
            while j < n and s[j] != c:
                j += 2 if s[j] == "\\" else 1
            out.append(s[i:j + 1])
            i = j + 1
        elif s.startswith("//", i):
            j = s.find("\n", i)
            i = n if j < 0 else j
        elif s.startswith("/*", i):
            j = s.find("*/", i + 2)
            out.append(" ")
            i = n if j < 0 else j + 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def brace_groups(s, start):
    """Top-level {...} groups of the initializer that starts at s[start]=='{'."""
    depth, cur, out = 0, "", []
    for ch in s[start:]:
        if ch == "{":
            depth += 1
            if depth == 1:
                continue
            if depth == 2:
                cur = ""
                continue
        if ch == "}":
            depth -= 1
            if depth == 0:
                break
            if depth == 1:
                out.append(cur)
                continue
        if depth >= 2:
            cur += ch
    return out


def parse_menu_pages():
    s = strip_comments(read("Inc/menu/menuPages.h"))
    i = s.index("{", s.index("menuPages[NUM_PAGES][NUM_SUB_PAGES]"))
    pages = brace_groups(s, i)
    result = []
    for p in pages:
        subs = re.findall(r"\{([^{}]*)\}", p)
        page = []
        for sp in subs:
            t = [x.strip() for x in sp.split(",") if x.strip()]
            page.append(list(zip(t[:8], t[8:16])))
        result.append(page)
    return result


def parse_dtypes():
    s = read("Src/menu/menu.c")
    i = s.index("{", s.index("parameter_dtypes[NUM_PARAMS]"))
    j = s.index("};", i)
    body = strip_comments(s[i + 1:j])
    return [e.strip() for e in body.split(",") if e.strip()]


def parse_name_arrays():
    s = read("Inc/menu/MenuText.h")
    out = {}
    for name in [a for a in MENU_ARRAYS.values() if a]:
        m = re.search(name + r"\[\]\[\d+\]\s*=\s*\{(.*?)\};", s, flags=re.S)
        body = strip_comments(m.group(1))
        items = re.findall(r"\{\s*(\"[^\"]*\"|\d+)\s*\}", body)
        count = int(items[0])
        labels = [x.strip('"') for x in items[1:1 + count]]
        if len(labels) != count:
            sys.exit(f"{name}: expected {count} entries, got {len(labels)}")
        out[name] = labels
    return out


def parse_mod_targets():
    s = strip_comments(read("Src/menu/Cc2Text.c"))
    i = s.index("{", s.index("modTargets[]"))
    ents = re.findall(r"\{\s*(TEXT_\w+)\s*,\s*(PAR_\w+)\s*\}", s[i:s.index("};", i)])
    m = re.search(r"modTargetVoiceOffsets\[6\]\s*=\s*\{(.*?)\};", s, flags=re.S)
    offs = [tuple(map(int, x)) for x in re.findall(r"\{\s*(\d+)\s*,\s*(\d+)\s*\}", m.group(1))]
    return ents, offs


def enum_values(names):
    """Resolve PAR_*/TEXT_* identifiers by compiling against the firmware headers."""
    names = sorted(set(names))
    src = '#include <stdio.h>\n#include "Parameters.h"\n#include "menu/menu.h"\nint main(void){\n'
    src += "".join(f'printf("%s %d\\n", "{n}", (int)({n}));\n' for n in names)
    src += "return 0;}\n"
    with tempfile.TemporaryDirectory() as d:
        c, exe = os.path.join(d, "e.c"), os.path.join(d, "e")
        with open(c, "w") as f:
            f.write(src)
        subprocess.check_call(["cc", "-w", "-I" + os.path.join(DRUM02, "engine", "fw_shim"),
                               "-I" + os.path.join(FW, "Inc"), c, "-o", exe])
        out = subprocess.check_output([exe], text=True)
    return {k: int(v) for k, v in (l.split() for l in out.splitlines())}


# Defaults that differ from the Initkit (mirrors EngineHost's constructor).
DEFAULT_OVERRIDES = {}


def parse_init_kit():
    s = strip_comments(read("Src/Preset/initKit.c"))
    body = s[s.index("{", s.index("initKit[")) + 1:]
    body = body[:body.index("}")]
    return [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", body)]


def note_name(n):
    return f"{NOTE_NAMES[n % 12]}{n // 12 - 1}"


def short_name(symbol):
    name = SHORT_NAMES.get(symbol)
    if name is None:
        sys.exit(f"SHORT_NAMES: no display name for '{symbol}'")
    if len(name) > MAX_SHORT_NAME:
        sys.exit(f"SHORT_NAMES: '{name}' ({symbol}) is longer than {MAX_SHORT_NAME} characters")
    return name


def main():
    pages = parse_menu_pages()
    dtypes = parse_dtypes()
    arrays = parse_name_arrays()
    mod_ents, mod_offs = parse_mod_targets()

    wanted = set()
    for _, _, _, page in PLUGINS:
        for sub in pages[page]:
            for _, par in sub:
                wanted.add(par)
    for extras in EXTRA.values():
        for e in extras:
            wanted.add(e[1])
    wanted |= {p for _, p in mod_ents}
    wanted.add("END_OF_SOUND_PARAMETERS")
    values = enum_values(wanted)
    kit = parse_init_kit()
    end_sound = values["END_OF_SOUND_PARAMETERS"]

    plugins_out, layout = [], {}
    for pid, pname, voice, page in PLUGINS:
        metal = voice >= 4
        params, page_syms = [], []
        by_par = {}
        for sub_i, sub in enumerate(pages[page]):
            syms, seen = [], {}
            entries = [(t, p, None, None) for t, p in sub]
            for extra in EXTRA.get(pid, []):
                if extra[0] == sub_i:
                    # insert the extra after its sibling on the page
                    entries.append(("__EXTRA__", extra[1], extra[2], extra[3]))
            for text, par, fixed, fixed_dtype in entries:
                if par == "PAR_NONE":
                    continue
                key = text.replace("TEXT_", "")
                if key in EXCLUDE_TEXT:
                    continue
                if fixed:
                    sym, name = fixed
                    dt = fixed_dtype
                else:
                    occ = seen.get(key, 0)
                    seen[key] = occ + 1
                    sym, name = (SYMBOLS_METAL if metal else {}).get((sub_i, key, occ)) or \
                        SYMBOLS.get((sub_i, key, occ)) or (None, None)
                    if not sym:
                        sys.exit(f"{pid}: no symbol for page {sub_i} {key}#{occ} ({par})")
                    dt = dtypes[values[par]]
                params.append(dict(symbol=sym, name=name, page=sub_i, par=par, dtype=dt))
                by_par[par] = params[-1]
                syms.append(sym)
            title = (PAGE_TITLES_METAL if metal else {}).get(sub_i, PAGE_TITLES[sub_i])
            if syms:
                page_syms.append(dict(title=title, controls=syms))

        # value model per parameter
        start, end = mod_offs[voice]
        for p in params:
            dt, par = p["dtype"], p["par"]
            p.update(offset=0, fwmin=0, fwmax=127, labels=None, kind="Int", modtargets=None)
            if dt.startswith("DTYPE_MENU"):
                menu = re.search(r"MENU_\w+", dt).group(0)
                if menu not in MENU_ARRAYS:
                    sys.exit(f"{pid}: unsupported menu {menu} for {par}")
                if MENU_ARRAYS[menu] is None:
                    p.update(kind="Retrigger", labels=["Off", "On"], fwmax=1)
                else:
                    arr = MENU_ARRAYS[menu]
                    n = len(arrays[arr])
                    lab = LONG_LABELS.get(arr, arrays[arr])
                    if len(lab) != n:
                        sys.exit(f"{arr}: firmware has {n} entries, LONG_LABELS {len(lab)}")
                    p.update(kind="Enum", labels=lab, fwmax=n - 1)
            elif dt == "DTYPE_PM63":
                p.update(offset=-60 if PM60.match(par) else -63)
            elif dt == "DTYPE_ON_OFF":
                p.update(kind="Toggle", fwmax=1, labels=["Off", "On"])
            elif dt in ("DTYPE_TARGET_SELECTION_LFO", "DTYPE_TARGET_SELECTION_VELO"):
                idx, lab = [0], ["Off"]
                for i in range(start, end + 1):
                    text, tpar = mod_ents[i]
                    if tpar.startswith("PAR_FX_") or tpar not in by_par:
                        continue  # FX bus and hidden params are not part of a voice plugin
                    idx.append(i)
                    lab.append(by_par[tpar]["name"])
                p.update(kind="ModTarget", labels=lab, modtargets=idx, fwmax=len(idx) - 1)
            elif dt == "DTYPE_NOTE_NAME":
                p.update(kind="Note", labels=["Any"] + [note_name(n) for n in range(1, 128)])
            elif dt == "DTYPE_0B100":
                p.update(fwmax=100)
            elif dt == "DTYPE_0B15":
                p.update(fwmax=15)
            elif dt == "DTYPE_0B127":
                pass
            else:
                sys.exit(f"{pid}: unhandled dtype {dt} for {par}")

        # defaults: the firmware Initkit, as lxr_load_init_kit() loads it
        # (param p <- initKit[p + 8] for p + 8 < END_OF_SOUND_PARAMETERS)
        for p in params:
            num = values[p["par"]]
            fw = kit[num + 8] if num + 8 < end_sound else 0
            fw = DEFAULT_OVERRIDES.get((pid, p["par"]), fw)
            if p["kind"] == "Int":
                p["default"] = fw + p["offset"]
            elif p["kind"] == "Retrigger":
                p["default"] = 1 if fw else 0
            elif p["kind"] == "ModTarget":
                p["default"] = p["modtargets"].index(fw) if fw in p["modtargets"] else 0
            else:
                p["default"] = min(fw, p["fwmax"])

        plugins_out.append(dict(id=pid, name=pname, voice=voice, params=params))
        layout[pid] = dict(name=pname, pages=page_syms)

    dd_params, dd_pages = dredrum_params()
    plugins_out.append(dict(id="dredrum", name="Dredrum", voice=DREDRUM_VOICE, params=dd_params))
    layout["dredrum"] = dict(name="Dredrum", pages=dd_pages)
    np_params, np_pages = plethora_params()
    plugins_out.append(dict(id="plethora", name="Plethora", voice=PLETHORA_VOICE, params=np_params))
    layout["plethora"] = dict(name="Plethora", pages=np_pages)
    for oid, oname, ovoice, fx in (("oneiroi", "Oneiroi", ONEIROI_VOICE, False),
                                   ("oneiroi_fx", "Oneiroi FX", ONEIROI_FX_VOICE, True)):
        o_params, o_pages = oneiroi_params(fx)
        plugins_out.append(dict(id=oid, name=oname, voice=ovoice, params=o_params))
        layout[oid] = dict(name=oname, pages=o_pages)
    for mid, mname, mvoice in (("klang", "Klang", KLANG_VOICE), ("klong", "Klong", KLONG_VOICE),
                               ("klong_fx", "Klong FX", KLONG_FX_VOICE)):
        m_params, m_pages = mutable_params(mid)
        plugins_out.append(dict(id=mid, name=mname, voice=mvoice, params=m_params))
        layout[mid] = dict(name=mname, pages=m_pages)
    for aid, aname, avoice, fx in (("acida", "Acida", ACIDA_VOICE, False),
                                   ("acida_fx", "Acida FX", ACIDA_FX_VOICE, True)):
        a_params, a_pages = acida_params(fx)
        plugins_out.append(dict(id=aid, name=aname, voice=avoice, params=a_params))
        layout[aid] = dict(name=aname, pages=a_pages)
    for bid, bname, bvoice, fx in (("bl101", "BL-101", BL101_VOICE, False),
                                   ("bl101_fx", "BL-101 FX", BL101_FX_VOICE, True)):
        b_params, b_pages = bl101_params(fx)
        plugins_out.append(dict(id=bid, name=bname, voice=bvoice, params=b_params))
        layout[bid] = dict(name=bname, pages=b_pages)
    l_params, l_pages = la50_params()
    plugins_out.append(dict(id="la50", name="LA-50", voice=LA50_VOICE, params=l_params))
    layout["la50"] = dict(name="LA-50", pages=l_pages)
    s_params, s_pages = strings_params()
    plugins_out.append(dict(id="strings", name="Strings", voice=STRINGS_VOICE, params=s_params))
    layout["strings"] = dict(name="Strings", pages=s_pages)
    for aeid, aename, aevoice, fx in (("aether", "Aether", AETHER_VOICE, False),
                                      ("aether_fx", "Aether FX", AETHER_FX_VOICE, True)):
        ae_params, ae_pages = aether_params(fx)
        plugins_out.append(dict(id=aeid, name=aename, voice=aevoice, params=ae_params))
        layout[aeid] = dict(name=aename, pages=ae_pages)
    sp_params, sp_pages = spice_params()
    plugins_out.append(dict(id="spice", name="Spice", voice=SPICE_VOICE, params=sp_params))
    layout["spice"] = dict(name="Spice", pages=sp_pages)
    ar_params, ar_pages = array_params()
    plugins_out.append(dict(id="array", name="Array", voice=ARRAY_VOICE, params=ar_params))
    layout["array"] = dict(name="Array", pages=ar_pages)
    nb_params, nb_pages = nebel_params()
    plugins_out.append(dict(id="nebel", name="Nebel", voice=NEBEL_VOICE, params=nb_params))
    layout["nebel"] = dict(name="Nebel", pages=nb_pages)

    for eid, ename, evoice in (
        ("drum_trx", "Drum TRX", DRUM_TRX_VOICE),
        ("drum_efm", "Drum EFM", DRUM_EFM_VOICE),
        ("drum_e12", "Drum E12", DRUM_E12_VOICE),
        ("drum_pi",  "Drum PI",  DRUM_PI_VOICE),
    ):
        ep, epg = elektron_drum_params(eid)
        plugins_out.append(dict(id=eid, name=ename, voice=evoice, params=ep))
        layout[eid] = dict(name=ename, pages=epg)
    dfx_p, dfx_pg = elektron_drum_fx_params()
    plugins_out.append(dict(id="drum_fx", name="Drum FX", voice=DRUM_FX_VOICE, params=dfx_p))
    layout["drum_fx"] = dict(name="Drum FX", pages=dfx_pg)

    for eid, ename, evoice in (
        ("mono_sw",   "Mono SW",   MONO_SW_VOICE),
        ("mono_sid",  "Mono SID",  MONO_SID_VOICE),
        ("mono_fm",   "Mono FM+",  MONO_FM_VOICE),
        ("mono_vo",   "Mono VO",   MONO_VO_VOICE),
        ("mono_digi", "Mono Digi", MONO_DIGI_VOICE),
        ("mono_fx",   "Mono FX",   MONO_FX_VOICE),
    ):
        ep, epg = elektron_mono_params(eid)
        plugins_out.append(dict(id=eid, name=ename, voice=evoice, params=ep))
        layout[eid] = dict(name=ename, pages=epg)

    da_p, da_pg = elektron_drum_all_params()
    plugins_out.append(dict(id="drum", name="Drum", voice=DRUM_ALL_VOICE, params=da_p))
    layout["drum"] = dict(name="Drum", pages=da_pg)
    ma_p, ma_pg = elektron_mono_all_params()
    plugins_out.append(dict(id="mono", name="Mono", voice=MONO_ALL_VOICE, params=ma_p))
    layout["mono"] = dict(name="Mono", pages=ma_pg)

    write_header(plugins_out)
    os.makedirs(os.path.join(ROOT, "machinista"), exist_ok=True)
    with open(os.path.join(ROOT, "machinista", "layout.json"), "w") as f:
        json.dump(layout, f, indent=2)
        f.write("\n")
    for p in plugins_out:
        print(f"{p['id']:10s} voice {p['voice']}: {len(p['params'])} parameters")


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write_header(plugins):
    o = []
    o.append("// GENERATED by tools/gen_params.py from the LXR firmware UI tables (+ Dredrum, Plethora, Oneiroi, Klang, Klong, Acida, BL-101, LA-50, Strings). Do not edit.")
    o.append("// SPDX-License-Identifier: GPL-3.0-only")
    o.append("#pragma once")
    o.append("#include \"VoiceTypes.hpp\"")
    o.append("")
    o.append("namespace maquina {")
    o.append("")
    for p in plugins:
        pid = p["id"]
        for i, prm in enumerate(p["params"]):
            if prm["labels"]:
                o.append(f"static const char* const k_{pid}_labels_{i}[] = {{ "
                         + ", ".join(cstr(l) for l in prm["labels"]) + " };")
            if prm["modtargets"]:
                o.append(f"static const uint8_t k_{pid}_targets_{i}[] = {{ "
                         + ", ".join(str(x) for x in prm["modtargets"]) + " };")
        o.append(f"static const VoiceParam k_{pid}_params[] = {{")
        for i, prm in enumerate(p["params"]):
            labels = f"k_{pid}_labels_{i}" if prm["labels"] else "nullptr"
            nlab = len(prm["labels"]) if prm["labels"] else 0
            targets = f"k_{pid}_targets_{i}" if prm["modtargets"] else "nullptr"
            short = prm.get("short") or short_name(prm["symbol"])
            o.append(f"    {{ {cstr(prm['symbol'])}, {cstr(short)}, {prm['page']}, {prm['par']}, "
                     f"ParamKind::{prm['kind']}, {prm['offset']}, {prm['fwmin']}, {prm['fwmax']}, "
                     f"{labels}, {nlab}, {targets}, {prm['default']} }},")
        o.append("};")
        o.append("")
    o.append("static const VoiceDef k_voices[] = {")
    for p in plugins:
        o.append(f"    {{ {cstr(p['id'])}, {cstr(p['name'])}, {p['voice']}, k_{p['id']}_params, "
                 f"sizeof(k_{p['id']}_params) / sizeof(k_{p['id']}_params[0]) }},")
    o.append("};")
    o.append("")
    o.append("} // namespace maquina")
    path = os.path.join(COMMON, "VoiceTables.generated.hpp")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write("\n".join(o) + "\n")


if __name__ == "__main__":
    main()
