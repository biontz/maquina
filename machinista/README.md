# Maquina on Machinista

[Machinista](https://github.com/photogeen/machinista) hosts LV2 instruments on
a Raspberry Pi 4/5 with a Native Instruments Maschine controller. It maps a
plugin onto the controller's 8 encoders through a JSON profile.

`profiles/maquina-*.json` are those profiles, one per plugin. Each has pages
of eight controls; the LXR's own menu pages are grouped so no encoder is
dead:

| plugin | pages |
|---|---|
| Kick, Tom | OSCILLATOR (bank, patch, osc, volume, pan) · ENVELOPES · FM / TRANSIENT · FILTER / VELOCITY · LFO (+ gain) |
| Snare | OSCILLATOR (osc + noise) · ENVELOPES · TRANSIENT / MIX · FILTER / VELOCITY · LFO (+ gain) |
| Cymbal, HiHat | OSCILLATOR · MOD OSC · ENVELOPE / TRANSIENT · FILTER / VELOCITY · LFO (+ gain) |
| Dredrum | MIX (bank, patch, levels, decays) · OSC 1 · OSC 2 · OSC 3 · SWITCHES (mode, click, track, mutes) · MIX / OUT (gain, levels, mutes, mode) |
| Plethora | A (bank, patch, algorithm, X/Y, filter) · A ENV (envelope, level, mute, mode, gain) - channel A only |
| Oneiroi | OSC / MIX (bank, patch, pitch, detune, levels, drone) · LOOPER · FILTER / RESO · ECHO / AMBIENCE · MOD / OSC · ENVELOPE (+ gain) |
| Oneiroi FX | INPUT / LOOPER · LOOPER · FILTER / RESO · ECHO / AMBIENCE · MOD / MIX |
| Klang | SOUND · ENV / TUNE · MIX |
| Klong | RESONATOR · TUNE / MIX |
| Klong FX | RESONATOR · TUNE / MIX |
| Acida | SYNTH · WAVE / MIX |
| Acida FX | DIST / PCF · PCF / COMP · DELAY |
| BL-101 | MOD / VCO · MIXER · VCF / VCA · ENV / LFO · VOICE · CHORD · DRAW 1-8 · DRAW 9-16 · CHOP · CHOP MASK |
| BL-101 FX | CHORUS / DELAY · REVERB / LO-FI |
| LA-50 | PATCH · WG PITCH · WG WAVEFORM · KEY · TVF · TVF ENV · TVA · TVA ENV · UPPER/LOWER pages (12 pages) |
| Strings | STRINGS · WAVE · FILTER / BLEND · AMP / FX · VIBRATO / MORE · MIXER |
| Aether | GENERATOR · PROCESSOR · SHIMMER · VCA / PLAY · MOD SOURCE · MOD QUICK · SHIFT / ATTRACT · WANDER · MATRIX 1-2 · MATRIX 3-4 |
| Aether FX | PROCESSOR · INPUT / FB · SHIMMER · MOD SOURCE · MOD MATRIX |
| CV Voice | PITCH · TUNE (tuning mode, VCO profile, trims) · ENV 1 · ENV 2 · MOD · MIDI / GATE · OUTPUTS |
| CV Clock | TRANSPORT (source, BPM, run, rates) · RATES · SWING / SHIFT · OUTPUTS |
| CV Macro | VALUES · OUTPUTS · RANGES · SLEW · CC |

The display shows the plugins' short host names uppercased (COARSE, T VOL,
1 FREQ...); the full list of names, symbols and ranges, and every page knob by
knob, is in the main README under [Parameters](../README.md#parameters).

## Install (tested on a Pi 5 with Machinista, 2026-12-01)

1. Build for the Pi: `make aarch64` (in the repository root).
2. Copy the bundles to the Pi: `bin-aarch64/Maquina*.lv2` -> `~/.lv2/`
   (or the LV2 directory Machinista scans).
3. Copy `profiles/maquina-*.json` into Machinista's `app/plugin_profiles_data/`.
4. Copy `banks/maquina-*` into Machinista's `presets/plugin-banks/`.
5. Restart Machinista; the Maquina instruments and effects appear in the plugin list.

## Notes

* LXR voices use the LXR's 0..127 scales; coarse tune and pan are shown
  centred (-60..67 / -63..64) as on the hardware display. Dredrum uses the
  module's 0..255 pot scales, Plethora 0..127.
* **Oneiroi** is the whole module: pads open its envelope and set the pitch
  (relative to C4), **DRONE** keeps it sounding. Its CPU use on a Pi is not
  measured yet (about 3 % of one x86 laptop core per instance).
* **The effects** (Acida FX, Aether FX, BL-101 FX, Klong FX, Oneiroi FX) have profiles too,
  for Machinista versions that load effects into a chain.
* Profiles are `controller_compact` and leave out MIDI PC / Program: Machinista
  wants every profile parameter on a page. Regenerate the banks
  (`python3 tools/gen_presets.py`) after every profile change: a bank patch
  whose parameters differ from the profile makes Machinista drop the whole bank.
* **Plethora on Machinista is channel A only**, to keep the Pi's CPU load to
  one channel. B and C stay at Level 0, so they are silent and not computed.
  The factory banks hold the presets that use channel A alone.
* Every note triggers: each pad hit plays the sound at its set pitch. Turn
  **KEY TRACK** on to play it chromatically. For a closed and an open hat,
  use two HiHat sounds with short and long **DECAY**.
* `@bank` / `@patch` select Machinista parameter banks. The factory presets
  are in `banks/maquina-<voice>/` (one bank per category: 808, 909, ...): copy
  each folder to Machinista's `presets/plugin-banks/`. Without bank files the
  built-in "Init" bank (the plugin defaults) is used. A patch also sets
  KEY TRACK to Off.
* **CV Tools** (`maquina-cv-*.json`, for the Expert Sleepers ES-3 rack) come
  from `tools/pages.py` `CV_PAGES` via `python3 tools/gen_cv_pages.py`, which
  also writes their Bitwig (CLAP) pages and checks them against the built TTL
  (`make gen` first). Their LV2 port groups are the same pages, so Zynthian's
  screens of 4 pair up into these pages on a Push. Not tried on Machinista yet:
  they pass its LV2 host's checks (only `options` required; audio, control and
  MIDI ports; MIDI in and no audio in = instruments, ES Out too). To check on
  the hardware: **ES Out's track must reach the ES-3's ADAT outputs unchanged**
  (0 dB, centre pan, no master limiter or other processing, or the ES-5 data
  breaks), and ES Out must keep running when no notes play. ES Out (3 controls)
  has no profile. CV Voice's calibration listens on its sidechain: source
  **EXT STEREO** (`cvtools/docs/calibration.md`). Machinista runs at 44.1 or
  48 kHz; both suit the ES-3.
* Regenerate after changing parameters: `python3 tools/gen_params.py`, `make`,
  `python3 tools/gen_machinista_profiles.py`. LV2 symbols are stable API -
  profiles and saved projects refer to them.
