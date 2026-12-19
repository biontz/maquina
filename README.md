# Maquina

Made to run on **[Machinista](https://github.com/photogeen/machinista)**, software for the
Raspberry Pi made for Native Instruments' Maschine controllers (see [Machinista](#machinista)
below), and just as much for use in a **DAW**. Tested in Bitwig Studio on Linux, in Ableton Live and
Bitwig Studio on macOS, and on a Raspberry Pi 5 with Machinista.

**Download (macOS):** see [Downloads](#downloads): all plugins in one disk image, or one per
instrument (with its FX version). Linux and the Pi: build from source, see [Building](#building).

Twenty instrument and effect plugins, built from open-source hardware/synth engines plus original
Maquina DSP, and a MIDI drum pattern generator to play them:

* **Kick, Tom, Snare, Cymbal, HiHat**: the drum voices of the Erica
  Synths LXR-02 drum machine
  ([erica-synths/lxr-desktop-app](https://github.com/erica-synths/lxr-desktop-app)).
* **Dredrum**: the Dredrum Eurorack module, an 8-bit 3-oscillator
  percussion/drone generator by Jan Cumpelik
  ([buranelectrix/dredrum](https://github.com/buranelectrix/dredrum)).
* **Plethora**: the Befaco Noise Plethora Eurorack module, as ported to VCV
  Rack ([VCVRack/Befaco](https://github.com/VCVRack/Befaco)): 60 noise
  algorithms on two channels plus a filtered noise channel, with an envelope
  per channel added.
* **Oneiroi** and **Oneiroi FX**: the Befaco Oneiroi Eurorack module, an
  ambient/drone synth by Roberto Noris
  ([Befaco/Oneiroi](https://github.com/Befaco/Oneiroi)). Oneiroi is the
  whole voice (oscillators, looper, filter, resonator, echo, reverb) played
  by MIDI notes; Oneiroi FX is its looper and effects on an audio track.
* **Klang**: based on the Mutable Instruments Plaits macro oscillator by
  Émilie Gillet ([pichenettes/eurorack](https://github.com/pichenettes/eurorack)):
  24 synthesis models (firmware 1.2) and its low-pass gate.
* **Klong** and **Klong FX**: based on the Mutable Instruments Rings
  resonator: modal, string and FM resonators (and the string-synth easter
  egg). Klong is played by MIDI notes with its internal exciter; Klong FX
  puts the resonator on an audio track, excited by the input.
* **Acida** and **Acida FX**: the 303 bass line and the effects of
  [OpenRB-338](https://github.com/pingw33n/openrb-338) by pingw33n, a
  bit-exact reimplementation of the ReBirth RB-338 software synth's engine.
  Acida is the 303 played by MIDI notes (accent by velocity, slide by
  overlapping notes); Acida FX is the distortion, PCF filter, compressor and
  tempo delay on an audio track.
* **BL-101** and **BL-101 FX**: the synth and the effects of
  [S1Vave](https://github.com/AndrewGG88/S1Vave) by Andrew GG, a firmware
  for the M-VAVE FM-1 that models a classic one-oscillator analog monosynth
  (and its recent compact successor), extended to 8 voices. BL-101 is the
  synth (VCO with pulse, saw, sub and noise, 4-pole VCF, ADSR, LFO; Mono,
  Unison, Poly and Chord voicing; S1Vave's OSC DRAW and OSC CHOP) with a
  panel of sliders laid out like the original's; BL-101 FX is its chorus,
  ping-pong delay, plate reverb and lo-fi slot on an audio track.
* **LA-50**: an LA-synthesis synth that plays **D-50 patches**: import a
  D-50 `.syx` bank and its patches become presets. Built from
  [dsynkant](https://github.com/ngeiswei/dsynkant)'s D-50 patch model and
  [Munt](https://github.com/munt/munt)'s model of the LA32 chip (the MT-32's
  LA synthesis); the rest is written from the D-50 manuals. Its editor follows
  the PG-1000 programmer. Not a verified D-50 clone (see below).
* **Strings**: an 8-voice hybrid string machine combining a 3-footage string
  ensemble after [jpcima's string-machine](https://github.com/jpcima/string-machine)
  with a Plaits-style wavetable layer (4 banks, 1–4 voice unison, filter,
  layer blend/split), Solina-style ensemble / phaser / chorus / formant FX and
  reverb.
* **Aether** and **Aether FX**: an original GPL-3.0 stereo soundscape and
  texture synthesizer (**Aether**) and standalone spatial processor (**Aether FX**).
  Aether pairs 24 stereo generator algorithms across 3 banks (`ORIGIN`, `ABYSS`,
  `XENOS`), a DJ LP/HP filter, a selectable `Chamber` / `Diffuse` / `BBD Taps`
  delay-to-reverb processor with embedded Hilbert frequency shifter, an optional
  zero-CPU-when-off shimmer reverb, three chaos modulators (`Shift Reg`,
  `Attractor`, `Wander`) and a 4-slot routing matrix. Aether FX runs the input
  conditioning, DJ filter, spatial processor, shimmer and modulation on an audio
  track.
* **Drum, Drum FX, Mono, and Mono FX**: two All-in-One multi-track instruments
  plus two standalone stereo FX processors running original Motorola DSP56300 +
  ColdFire firmware images via
  [gearmulator-md-mm](https://github.com/joelanders/gearmulator-md-mm) (a fork
  of The Usual Suspects' [gearmulator](https://github.com/dsp56300/gearmulator)).
  **Drum** packs all 16 percussion tracks (49 machines across `TRX`, `EFM`,
  `E12`, `P-I`, and `GND`), Track FX, per-track bus routing, and always-visible
  Master FX (`Delay`, `Reverb`, `Master EQ`, `Dynamix`) into a single emulated
  unit; **Mono** packs all 6 multitimbral / `Poly-6` tracks (12 synth machines +
  7 internal FX machines with internal bus routing) into a single emulated unit;
  **Drum FX** and **Mono FX** run the input/effects engines on stereo audio
  tracks. Each plugin boots from a user-supplied 8 MiB OS flash dump (not
  included) and uses Smart Auto-Sleep (`0%` CPU when silent). Legacy
  single-engine synth plugins remain in-repo (`make elektron-single-plugins`).
* **Ritmo**: a MIDI drum pattern generator (no audio) for the drum voices, Dredrum or any
  sampler: semi-random grooves grown from density and syncopation per track, with Energy,
  Evolve and branches after the Omnitone Rhythmi Eurorack module, or read from the drum map
  of the Mutable Instruments Grids module (Émilie Gillet,
  [pichenettes/eurorack](https://github.com/pichenettes/eurorack)). Eight tracks with roles,
  notes and MIDI channels, velocity shapes, humanize and rolls; Capture stores the groove as
  Zynthian clips.

Formats: **LV2, CLAP, VST3** and a JACK standalone (via [DPF](https://github.com/DISTRHO/DPF)).
Platforms: Linux x86_64, Raspberry Pi OS 64-bit (aarch64) and macOS 10.15+ (universal: Intel +
Apple Silicon, CLAP + VST3); Windows later.

> Unofficial. Not affiliated with, endorsed by or supported by Erica Synths,
> Befaco, VCV, Rebel Technology, Mutable Instruments or the Dredrum and
> Oneiroi authors. "Erica Synths", "LXR" and "LXR-02" are trademarks of Erica
> Synths, "Befaco", "Noise Plethora" and "Oneiroi" belong to Befaco,
> "Mutable Instruments" is a registered trademark of Mutable Instruments;
> these names are used here only to say what each sound engine is based on.
> As Mutable Instruments asks, the plugins built from its code have their own
> names (Klang, Klong) rather than the modules'.
> Acida is not affiliated with OpenRB-338's author, Reason Studios
> (ReBirth) or Roland; "ReBirth" and "TB-303" are trademarks of their owners
> and are not used in the plugins' names.
> BL-101 is not affiliated with S1Vave's author (Andrew GG), M-VAVE or
> Roland; S1Vave's name and logo are its author's and are not used in the
> plugins (the logo is not included), nor are Roland's model names.
> LA-50 is not affiliated with Roland; "D-50" is used only to say which patch
> format it reads. Roland's PCM waves and factory patches are not included.
> Strings is not affiliated with jpcima or Mutable Instruments; Aether and
> Aether FX are original clean-room GPL-3.0-only plugins.
> Drum, Drum FX, Mono, Mono FX (and the optional single-engine Drum/Mono
> builds) are not affiliated with Elektron Music Machines MAV AB, The Usual
> Suspects, or gearmulator-md-mm's authors. "Machinedrum" and "Monomachine" are
> trademarks of Elektron Music Machines MAV AB and are not used in the plugins'
> names. Firmware ROM images are not included and must be supplied by the user.
>
> Ritmo is not affiliated with Omnitone or Mutable Instruments: its Grow mode is
> written from the published description of Rhythmi (no code), its Map mode uses
> the Grids drum map data (GPL-3.0-or-later), and it has its own name.

## Downloads

macOS (CLAP + VST3, universal: Intel + Apple Silicon, macOS 10.15 or later), from the
[v0.3.0 release](https://github.com/biontz/maquina/releases/tag/v0.3.0)
([all releases](https://github.com/biontz/maquina/releases)):

| File | What |
| --- | --- |
| [`Maquina-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-v0.3.0-macOS.dmg) | all 20 plugins, disk image |
| [`Maquina-Kick-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Kick-v0.3.0-macOS.dmg) | Kick, disk image |
| [`Maquina-Tom-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Tom-v0.3.0-macOS.dmg) | Tom, disk image |
| [`Maquina-Snare-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Snare-v0.3.0-macOS.dmg) | Snare, disk image |
| [`Maquina-Cymbal-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Cymbal-v0.3.0-macOS.dmg) | Cymbal, disk image |
| [`Maquina-HiHat-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-HiHat-v0.3.0-macOS.dmg) | HiHat, disk image |
| [`Maquina-Dredrum-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Dredrum-v0.3.0-macOS.dmg) | Dredrum, disk image |
| [`Maquina-Plethora-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Plethora-v0.3.0-macOS.dmg) | Plethora, disk image |
| [`Maquina-Oneiroi-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Oneiroi-v0.3.0-macOS.dmg) | Oneiroi and Oneiroi FX, disk image |
| [`Maquina-Klang-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Klang-v0.3.0-macOS.dmg) | Klang, disk image |
| [`Maquina-Klong-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Klong-v0.3.0-macOS.dmg) | Klong and Klong FX, disk image |
| [`Maquina-Acida-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Acida-v0.3.0-macOS.dmg) | Acida and Acida FX, disk image |
| [`Maquina-BL101-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-BL101-v0.3.0-macOS.dmg) | BL-101 and BL-101 FX, disk image |
| [`Maquina-LA50-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-LA50-v0.3.0-macOS.dmg) | LA-50, disk image |
| [`Maquina-Strings-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Strings-v0.3.0-macOS.dmg) | Strings, disk image |
| [`Maquina-Aether-v0.3.0-macOS.dmg`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-Aether-v0.3.0-macOS.dmg) | Aether and Aether FX, disk image |
| [`Maquina-macOS-v0.3.0.zip`](https://github.com/biontz/maquina/releases/download/v0.3.0/Maquina-macOS-v0.3.0.zip) | all plugins as a zip, for installing by hand |
| [`SHA256SUMS.txt`](https://github.com/biontz/maquina/releases/download/v0.3.0/SHA256SUMS.txt) | checksums of all files |

The plugins are signed only ad hoc, so macOS quarantines them: open the disk image(s), then
paste this into Terminal (Cmd+Space, "Terminal") to install them and clear the quarantine:

```
for v in /Volumes/Maquina*/; do MAQUINA_INSTALL_YES=1 sh "$v/Install Maquina.command"; done
```

Then restart the DAW or rescan plugins. Other ways are in `INSTALL-macOS.txt` and
`INSTALL-with-AI.md` inside each disk image. Ableton Live loads VST3 only; Logic and
GarageBand (AU only) can't load them. Linux (x86_64) and the Raspberry Pi: build from
source, see [Building](#building). The source of a release is its tag.

## How it stays close to the hardware

### LXR voices (Kick, Tom, Snare, Cymbal, HiHat)

![Maquina Kick](docs/screenshots/kick.png)

<img src="docs/screenshots/tom.png" alt="Maquina Tom" width="49%">
<img src="docs/screenshots/snare.png" alt="Maquina Snare" width="49%">
<img src="docs/screenshots/cymbal.png" alt="Maquina Cymbal" width="49%">
<img src="docs/screenshots/hihat.png" alt="Maquina HiHat" width="49%">

The firmware's DSP code is compiled **unmodified** from `drum02/third_party/lxr-firmware`
(pinned commit in `UPSTREAM_COMMIT`), with a small hardware shim
(`drum02/engine/fw_shim`) in place of the STM32 HAL:

* **Same maths, same rate.** The engine runs at the hardware's real sample rate
  (44140 Hz) in its 64-sample blocks. A 64-tap windowed-sinc resampler converts
  to the host rate (flat to 19 kHz, ~90 dB SNR).
* **Same knobs.** Parameters are the hardware's 0..127 values and go through
  the firmware's own MIDI/CC handler (`midiParser_ccHandler`), so every curve,
  range and option list is the firmware's. Parameter tables, option names and
  page layout are generated from the firmware's menu tables
  (`tools/gen_params.py`). Defaults are the firmware's built-in Initkit.
* **Same integer behaviour.** The ARM DSP instructions (`__SSAT`, `__QADD16`,
  `__PKHBT`...) are re-implemented bit-exactly. On x86, float->int conversions
  are rewritten to Arm saturation semantics (`tools/arm_semantics.py`) - the
  FM oscillators depend on it; Arm builds use the sources as they are.
* **One voice per plugin.** Each plugin renders one engine voice exactly the
  way the firmware's mixer does (LFO, velocity modulation, decimator, pan law).

The firmware keeps voice state in globals. Every plugin instance owns a copy of
that state (~8 KB) and swaps it in under a lock when it renders, so any number
of instances can run in one host. `tools/check_state.sh` fails the build if a
firmware update adds a global that is not captured.

What the tests prove (`make test`, and `make test-aarch64` under qemu):

| test | what |
|---|---|
| mixer-match | single-voice render == the firmware's full mixer output, all 6 voices, 4 patches (incl. LFO + velocity modulation targets) |
| bit-exact | each LV2 plugin at 44140 Hz == the firmware engine, sample for sample, through a real LV2 host |
| isolation | two instances interleaved in one process == each alone |
| resampler | SNR / flatness at 44.1, 48, 88.2, 96 kHz |
| lv2_validate | bundles are valid LV2 |
| clap_latency_check / clap_remote_check | CLAP: no restart / latency-change reports when activated; remote-controls pages point at the right parameters |
| dredrum-check | Dredrum port == the original AVR firmware in simavr, byte for byte (needs avr-gcc + simavr) |
| dredrum / plethora | isolation, all host rates, Trig vs Gate, mutes, Dredrum tuning (octave, semitone, key track), every Plethora algorithm on A and B, Env Sync |
| check_presets / check_random | factory presets load; randomizer respects locks and ranges, incl. per-oscillator / per-channel ROLL |

Not reproducible: the hardware's true random noise source (a seeded xorshift is
used), its analog output stage, and floating-point rounding of the Cortex-M7
build (fused multiply-adds, libm) - x86 and Arm builds agree to ~90 dB.

### Dredrum

![Maquina Dredrum](docs/screenshots/dredrum.png)

The module runs on an ATmega48P at 20 MHz. Its sound engine
(`euro-modules/dredrum/third_party/dredrum/trig` and `gate`, vendored unmodified) is ported to
portable C in `euro-modules/dredrum/engine/dredrum_core.c`:

* **Bit-exact with the firmware.** `make dredrum-check` builds the original
  firmware with avr-gcc, runs it in the simavr AVR simulator and compares
  every output byte with the port (7 scenarios). It runs as part of
  `make test` when avr-gcc and simavr are installed, and is skipped otherwise.
* **Real sample rate.** The engine runs at the module's real rate,
  20 MHz / 8 / 131 = 19084 Hz (the firmware's comment says 15625 Hz, which the
  timer setup doesn't produce).
* **Real noise.** The Noise wave reads bytes from the firmware's own program
  memory. `make dredrum-flash` compiles the firmware with avr-gcc and stores
  those bytes (they differ between the trig and gate builds).
* **Output stage modelled.** The module's 8-bit PWM output goes through an
  RC low-pass and a Sallen-Key low-pass (~10.6 kHz) into an op-amp follower.
  That filter is modelled at 8x the engine rate, then resampled to the host
  rate. The held 8-bit samples keep their aliasing images, as on the module.
* **Trig and Gate firmware.** Both versions are in one plugin (**Mode**):
  Trig restarts the decay on each note, Gate holds it while the note is down.

### Plethora

![Maquina Plethora](docs/screenshots/plethora.png)

The algorithms and DSP come from the VCV Rack port of the Noise Plethora
(`befaco/plethora/third_party/noise-plethora`, vendored unmodified at a pinned commit), with a
small compatibility header (`befaco/plethora/engine/compat`) in place of VCV Rack:

* **Same chain as the VCV module.**
  * *A and B:* algorithm with X/Y, per-algorithm gain, multimode filter
    (state-variable, LP/BP/HP), saturator, DC blocker.
  * *C:* gritty or white noise through a 4th-order filter and an asymmetric
    saturator.
* **Same rate.** Everything runs at 44100 Hz like the module's Teensy 4.0,
  with algorithm parameters updated every 128 samples, as on the module. The
  shared resampler converts to the host rate, so the sound is the same at
  any host rate.
* **60 algorithms:** the module's 3 hardware banks (30) plus the VCV port's 3
  extra banks (30).
* **Maquina additions:** the module has no envelope, so each channel gets
  Attack / Decay, Level and Mute. Channels that are silent (Level 0, muted,
  or envelope finished) are not computed.

Not reproducible: the module's analog filter stage (the VCV port's digital
filter model is used).

### Oneiroi

![Maquina Oneiroi](docs/screenshots/oneiroi.png)

![Maquina Oneiroi FX](docs/screenshots/oneiroi-fx.png)

The engine is the module's own patch (`befaco/oneiroi/third_party/oneiroi`, patch 1.2.2,
vendored at a pinned commit) with the parts of the OWL library it uses
(`befaco/oneiroi/third_party/owlprogram`) and a small runtime in place of the OWL firmware
(`befaco/oneiroi/engine/compat`):

* **Same engine.** `befaco/oneiroi/engine/OneiroiCore.h` is the module's
  `Oneiroi.h` plus two marked hooks (the note envelope, oscillators
  optional). `make oneiroi-check` renders 40 scenarios (every source, filter
  mode and position, resonator / echo / ambience extremes, all modulation
  types, recording, clearing, sync) through both and requires bit-identical
  output.
* **Same rate and blocks.** 48 kHz in 32-frame blocks, as the module; a float
  resampler converts from and to the host rate (the FX's input too).
* **Same controls.** The module's UI layer is replaced by the plugin
  parameters, which get what its `Ui::Poll()` does: the same smoothing per
  control, fader curves, pitch / octave / unison maths and V/Oct glide. The
  modulation goes to the filter cutoff, as the module's default mapping.
* **Same memory.** The OWL firmware's allocator clears every block and the
  engine relies on it; Maquina's allocations are zero-filled too.
* **One fix:** at the ends of SPACETIME the module's ambience reads past the
  end of a delay line (other memory, on the module); Maquina's reads inside
  it (`befaco/oneiroi/third_party/oneiroi/MAQUINA.md`).

Not reproducible: the ARM CMSIS maths of the module's processor (the C
library is used), so the output matches the module's engine, not its DAC
bit for bit.

### Klang and Klong

![Maquina Klang](docs/screenshots/klang.png)

![Maquina Klong](docs/screenshots/klong.png)

![Maquina Klong FX](docs/screenshots/klong-fx.png)

The engines are Mutable Instruments' own DSP code, vendored unmodified
(`mutable-instruments/third_party/eurorack`: Plaits firmware 1.2 and Rings,
with stmlib; see its `MAQUINA.md`) and compiled with `TEST` defined, the
portable code path of Mutable's own desktop tests and of VCV Rack:

* **Same engine, same main loop.** `KlangHost` / `KlongHost` call the code as
  the modules' `FillBuffer()` does: Plaits' `Voice::Render` in 12-frame
  blocks, Rings' strummer then `Part` (or the string synth) in 24-frame
  blocks, with the input noise gate and the 16-bit output clipping.
  `tools/mutable_test` renders every Plaits model, every Rings model at
  several polyphonies and the FX's audio path, both through the hosts and
  through the module code directly, and requires bit-identical output.
* **Same rate.** Rings at 48 kHz; Plaits at 47872.34 Hz, the rate its DAC
  really runs at and the one its code is tuned for (VCV Rack runs it at
  48 kHz, 4.6 cents sharp). Float resamplers convert from and to the host
  rate.
* **Same controls.** Knobs are smoothed with the modules' pot coefficients,
  Rings' chord follows STRUCTURE with its hysteresis, Plaits' V/OCT gets its
  pitch low-pass. The modules' objects live in zeroed memory, as in their
  `.bss`.
* **Not reproduced:** the Arm-specific instructions stmlib uses on the
  modules (saturation, square root), replaced by its portable C++.

### Acida

![Maquina Acida](docs/screenshots/acida.png)

![Maquina Acida FX](docs/screenshots/acida-fx.png)

The engine is a C++ port of OpenRB-338's Rust engine
(`openrb/acida/third_party/openrb-338`, the `orb-engine` crate; see its
`MAQUINA.md`), which itself reproduces ReBirth 2.01's output byte for byte:

* **Bit-exact port.** `openrb/acida/engine/AcidaDsp.cpp` follows `tb303.rs`,
  `dist.rs`, `pcf.rs`, `comp.rs`, `delay.rs` and the table builders operation
  for operation (double arithmetic in the same order, a float rounding where
  the Rust code stores one, no fused multiply-add: it is built as
  `libacida.a` without `-ffast-math`). `tools/acida_ref` runs scenario scripts
  (notes, slides, accents, both 303 engines, every PCF pattern, every
  distortion shape, the compressor, the delay) on the Rust engine itself;
  `tools/acida_test` runs them on the port and requires the same output bit
  for bit, and the computed tables too (`make acida-check`, needs cargo).
* **Same rate and blocks:** 44100 Hz in 64-frame blocks, resampled from and
  to the host rate.
* **Played like OpenRB's note mode.** ReBirth has no MIDI note input; OpenRB-338
  adds one, and Acida uses it: notes, not the 16-step pattern sequencer
  (which Acida does not have).
* **Same level.** Acida's output is ReBirth's mixer at its defaults (channel
  level 100, master 100) and is clamped to ReBirth's 16-bit range; that leaves
  about 10 dB of headroom (Gain adds up to +12 dB).

### BL-101

![Maquina BL-101](docs/screenshots/bl101.png)

![Maquina BL-101 FX](docs/screenshots/bl101-fx.png)

S1Vave's engine is integer arithmetic only (Q15 audio, Q24 envelopes, Q8
semitones), so it can be matched exactly:

* **Bit-exact port.** `s1vave/bl101/engine/Bl101Dsp.cpp` is the firmware's
  `obv_engine.h` and `obv_fx.h` line by line, with its globals as members of
  one engine per plugin instance; the DSP primitives, parameter table, factory
  sounds and generated tables are the vendored files themselves
  (`s1vave/bl101/third_party/s1vave`, see its `MAQUINA.md`). `tools/bl101_ref`
  compiles the **unmodified** firmware engine for the computer and runs scenario
  scripts on it (every voicing, LFO wave, PWM source, sub type, DRAW / CHOP
  setting, envelope mode, bend / mod wheel / sustain, all 64 factory sounds,
  random parameter fuzzing, every effect); `tools/bl101_test` runs them on the
  port and requires the same output bit for bit, also in uneven host-sized
  blocks (`make bl101-check`, part of `make test`).
* **Same rate and blocks:** 44100 Hz, the synth in the firmware's 16-frame
  control blocks, resampled from and to the host rate.
* **Same factory sounds.** The 64 factory presets are the firmware's 64
  sounds converted (`tools/s1vave_presets.py`); `bl101_test --host` checks that
  each one, loaded into the plugin, plays exactly as the firmware's.
* **Same level.** BL-101's output is the firmware's output stage with its
  effects off (patch volume, softclip); BL-101 FX ends with the firmware's
  softclip. Chaining the two passes the dry sound through that softclip once
  more than the firmware does (a small difference only on loud peaks).

### LA-50

![Maquina LA-50](docs/screenshots/la50.png)

Unlike the other plugins, LA-50 has **no reference to be bit-exact with**:
dsynkant has no sound engine, and there is no open D-50 emulation. What it is:

* **Patches:** the D-50's own format, 448 bytes per patch (Upper / Lower tone,
  each a common block and 2 partials, plus the patch block), read from SysEx
  (DT1 and DAT messages: single patches and bank dumps). The plugin's 311
  parameters are those bytes. `tools/la50_layout.py` holds the layout (from the
  D-50 MIDI Implementation); `tools/d50_syx.py` and the plugin read files alike
  (`make la50-check`).
* **Partials:** Munt's LA32 wave generator, unmodified but for one marked
  setter: the synth waves with pulse width, the cutoff / resonance done inside
  the wave generator, PCM playback, ring modulation per partial pair.
* **Envelopes:** Munt's TVA / TVF logic (MT-32, the same 0-100 scales) with
  the D-50's end levels; key / velocity / bias scaling as on the LA32. The release
  rate and the time key / velocity follow are as the D-50's program ROM (v2.22) sets
  them (read from its code; no Roland code or data included).
* **Written from the manuals:** the 7 structures, the pitch envelope, the 3
  LFOs per tone and their routing, key modes (Whole, Dual, Split, Separate and
  the solo variants), tone balance, portamento, hold, bender, aftertouch; the
  EQ, chorus (8 types) and reverb (32 types) are our own algorithms.
* **PCM waves:** Roland's ROM is not included. The 100 waves are built-in
  stand-ins made here (struck, plucked, blown and noise onsets for 1-47, loops
  for 48-100), so imported patches that use PCM partials sound recognisable,
  not authentic. Loading a user's own wave ROM dump is not supported yet.
* 32 kHz (the LA32's rate), 16 voices of 2 partials (a Dual or Split note of
  both tones takes 2).
* `lasynth/la50/docs/D50-REFERENCE.md`: what is published about the D-50 (reviews,
  teardown, MAME) next to what LA-50 does for each point.

### Strings

![Maquina Strings](docs/screenshots/strings.png)

An 8-voice hybrid string machine at 48 kHz combining two independent layers:

* **Strings layer:** 3 footages (`16'`, `8'`, `4'`) morphed continuously by **Register**
  (Cello → Ensemble → Viola → Violin → Organ), Saw / PWM / Mix oscillator shapes,
  per-voice `AsymWaveshaper` and `StringFiltersHighshelf` after
  [jpcima/string-machine](https://github.com/jpcima/string-machine), plus delayed vibrato.
* **Wave layer:** Plaits-style 2D wavetable engine (4 banks of 8×8 waves from
  `mutable-instruments/third_party/eurorack`), 1–4 voice unison with stereo spread,
  dedicated LFO & envelope modulation, and a multimode filter (`LP`, `BP`, `HP`, `Comb`).
* **Blend & FX:** continuous **Blend** with time/shift/velocity motion and Layer / Split
  key modes, routing into a switchable **Ensemble** (`SolinaChorusStereo`), **Phaser**,
  **Chorus**, or **Formant** slot (`FX Route`: Strings / Wave / Both / None) plus stereo reverb.
* 24 factory presets across 4 categories (`Ensemble`, `Wave`, `Hybrid`, `Experimental`).

### Aether and Aether FX

![Maquina Aether](docs/screenshots/aether.png)

![Maquina Aether FX](docs/screenshots/aether-fx.png)

Clean-room stereo soundscape and texture synthesizer (**Aether**) and standalone spatial
effect (**Aether FX**) at 48 kHz:

* **24 stereo generator algorithms across 3 banks:**
  * `ORIGIN`: Dual Analog, Wavefold Pair, WT Phase Mod, Diatonic Cluster, Free Cluster,
    VOSIM Formant, Vector Pad, Additive.
  * `ABYSS`: Supersaw Swarm, Bowed String, Modal Resonator, Through-Zero FM, Phase
    Distortion, Pulsar Cloud, Chaos Attractor, Aero Noise.
  * `XENOS`: Scanned Synth, Stochastic Walk, Wave Terrain, Feedback Loop, Shift-Reg Chaos,
    Dual Drone, Organismic, Bytebeat CMOS.
* **Filter & Spatial Processor:** bipolar **Fuse** (chorus / drive) and **Field** DJ LP/HP
  filter feeding a selectable **Chamber** (metallic Householder FDN), **Diffuse** (modulated
  Hadamard FDN), or **BBD Taps** (4-tap parallel/ping-pong delay) processor with tempo sync
  and an embedded Hilbert SSB frequency shifter (**Cell**).
* **Toggleable Shimmer:** optional 4-channel Hadamard FDN pitch-shifting shimmer reverb
  (`-12..+12 st`) with true zero-CPU bypass when switched off.
* **Modulation:** 4-wave LFO, AR gate envelope / FX envelope follower, cascading quick
  attenuverters, plus (on Aether) three switchable chaos modulators (**Shift Reg**,
  **Attractor**, **Wander**) and a 4-slot Source/Destination/Amount/Offset routing matrix.
* **Presets:** 117 factory presets across 14 categories on Aether (`Drone`, `Texture`,
  `Pad`, `Chords`, `Shimmer`, `Metallic`, `FX`, `Techno Atmos`, `Underwater`, `Sub & Bass`,
  `Rhythmic`, `Organic`, `Sci-Fi`, `Dark`) and 13 presets across 7 categories on Aether FX
  (`Chamber`, `Diffuse`, `Shimmer`, `Shifter`, `Comb`, `Filter`, `Space`).

### Drum, Drum FX, Mono, and Mono FX

Four active plugins (two All-in-One multi-track instruments + two standalone
stereo FX processors) powered by `elektron/third_party/gearmulator-md-mm`
(trimmed headless `mdLib` + Motorola DSP56300 JIT + ColdFire emulator compiled
into `libelektron.a`, with zero JUCE/UI dependencies):

* **Maquina Drum (All-in-One, OS 1.63):** 16 percussion tracks (MIDI notes
  `C1..D#2` / 36–51) selectable across all 49 drum machines (`OFF`, `GND`, 13
  `TRX`, 8 `EFM`, 16 `E12`, 9 `P-I`), Track FX (`AM`, `EQ`, `Filter`, `SRR`),
  Track Routing + LFO, and always-visible Master FX (`Delay`, `Reverb`,
  `Master EQ`, `Dynamix`) — all inside one emulator instance. CLAP/VST3/JACK
  expose 6 outputs (`Main AB`, `Out CD`, `Out EF`); LV2 exposes 2 stereo outputs
  with `CD`/`EF` automatically folded into `Main AB` for Machinista & Zynthian.
* **Maquina Drum FX (OS 1.63):** Standalone stereo audio processor (`2 in / 2 out`)
  running the stereo `INP-GA/FA/EA` input machines + Track FX + Master Delay,
  Reverb, Master EQ, and Dynamix.
* **Maquina Mono (All-in-One, OS 1.32b):** 6 tracks selectable across all 20
  machines (`OFF`, 12 synth machines across `SWAVE`, `SID-6581`, `FM+`, `VO-6`,
  `DigiPro`, plus 7 internal FX machines `THRU`, `REVERB`, `CHORUS`, `DYNAMIX`,
  `RINGMOD`, `PHASER`, `FLANGER`), with `MULTI` (MIDI Ch 1–6) and `POLY-6` (Ch 1)
  voicing, internal bus FX routing (`In Bus` / `Out Bus`), and 6-out CLAP/VST3/JACK
  vs 2-out folded LV2.
* **Maquina Mono FX (OS 1.32b):** Standalone stereo audio processor (`2 in / 2 out`)
  running the 7 FX machines + Track Amp/Filter/EQ/SRR/Delay and 3 LFOs.
* **Smart Auto-Sleep:** Automatically sleeps the emulator (`0%` idle CPU) after
  ~0.6 s of silence below `-76.5 dBFS` with no active notes/MIDI/input, waking
  instantly on the next MIDI event, parameter change, or audio input.
* **Paused single-engine plugins:** The 9 single-engine synth plugins
  (`drum-{trx,efm,e12,pi}`, `mono-{sw,sid,fm,vo,digi}`) remain intact in-repo
  under `ELEKTRON_SINGLE_PLUGIN_DIRS` and can still be built via
  `make elektron-single-plugins`.
* **User-supplied ROMs (not included):** Each plugin searches for the verified
  8 MiB hardware OS flash dump (OS 1.63 for Drum; OS 1.32b for Mono) in:
  1. `$MAQUINA_ROM_DIR`
  2. `~/.local/share/maquina/roms/`
  3. `$GEARMULATOR_DATA_ROOT/roms/` and `$GEARMULATOR_DATA_ROOT/`
  4. `~/.local/share/The Usual Suspects/`
  First boot caches the initialized baseline NVRAM + UW flash snapshot in
  `~/.cache/maquina/elektron/` so subsequent loads warm-boot in a background
  thread without blocking the DAW.
* **Brushed black anodized aluminum UI & dynamic labels:** Seamless GPU
  anisotropic micro-brush texture over an anodized obsidian chassis with
  recessed dark wells, LXR red LEDs/accents, Dredrum rotary knobs, an
  interactive 16-track / 6-track selector strip with audition `TRIG` button,
  and a pixel OLED displaying live per-machine `P1..P8` names.
* **Factory presets, CLAP remote pages & Machinista profiles:** 6 kits on
  `Maquina Drum`, 6 multi-track/Poly-6 racks on `Maquina Mono`, plus 7 FX
  presets across `Drum FX` and `Mono FX` (and 41 legacy presets kept for the
  single-engine builds).

#### MIDI Trigger & Channel Mapping

**Maquina Drum** triggers all 16 tracks chromatically from MIDI notes **36–51**
(`C1`–`D#2`, using `C3 = 60` naming) on any MIDI channel:

| Track | Slot | MIDI Note | Note (`C3=60`) | Default Machine |
| --- | --- | ---: | --- | --- |
| T01 | BD | 36 | C1 | `TRX-B2` |
| T02 | SD | 37 | C#1 | `TRX-SD` |
| T03 | HT | 38 | D1 | `EFM-XT` |
| T04 | MT | 39 | D#1 | `E12-LT` |
| T05 | LT | 40 | E1 | `PI-XT` |
| T06 | CP | 41 | F1 | `TRX-CP` |
| T07 | RS | 42 | F#1 | `TRX-CH` |
| T08 | CB | 43 | G1 | `TRX-OH` |
| T09 | CH | 44 | G#1 | `OFF` |
| T10 | OH | 45 | A1 | `OFF` |
| T11 | RC | 46 | A#1 | `OFF` |
| T12 | CC | 47 | B1 | `OFF` |
| T13 | M1 | 48 | C2 | `OFF` |
| T14 | M2 | 49 | C#2 | `OFF` |
| T15 | M3 | 50 | D2 | `OFF` |
| T16 | M4 | 51 | D#2 | `OFF` |

**Maquina Mono** routes MIDI by channel:

* **MULTI mode:** MIDI **Channels 1–6** play Tracks **T1–T6** independently across the full keyboard (defaults: T1 `SWAVE-SAW`, T2 `SID-6581`, T3 `FM+-STAT`, T4 `VO-6`, T5 `DPRO-WAVE`, T6 `FX-REV` listening on bus `CD`).
* **POLY-6 mode:** MIDI **Channel 1** plays Track 1's machine with 6-voice polyphony.

### Ritmo

A MIDI generator with **8 tracks**: put it in front of the drums, it sends notes. Each track has a
**Role** (Kick, Snare, Closed hat, Open hat, Tom, Crash, Clap, Perc: where its hits go), a **Note** and a
**MIDI channel** (default General MIDI drums on channel 10: tracks 1-8 = kick 36, snare 38, closed hat 42,
open hat 46, tom 45, crash 49, clap 39, perc 37). Give the tracks different channels to play up to 8
instruments (one Maquina voice per chain). Incoming MIDI passes through (**MIDI thru**).

* **Grow** (after Rhythmi): per track, **Density** sets how many hits and **Synco** how many of them fall
  *between* the steps (with Step = 1/8 that is Rhythmi's syncopation on the 16ths; with 1/16 they are 32nd
  ghost notes). Raising Density adds hits in the order of the **Base** pattern (Straight, Mirror, Turned,
  Anticipate, Clave). **Branch** picks a family of related grooves (0 = the textbook order); **Evolve**
  walks away from that root rhythm and back (fully down = the root), the tracks joining one after another;
  **Variation** picks which way it walks. Both are stored with the patch, so a groove comes back exactly.
* **Map** (after Grids): kick, snare, clap and the hats read the Grids drum map at **Map X / Y**, and
  Density works as on Grids. Synco adds hits between the steps. Tom, crash and perc grow.
* **Energy**: more kick, snare and clap early in the loop, toms late (fills, falling in pitch). From 75 %
  every loop starts with crash + kick and Synco drifts towards 50/50. **Chaos** is Grids' randomness: new
  on every loop (from the **Chaos seed**, so a captured clip holds the same notes). **Fill** (hold) and
  **Auto fill** (every 2 / 4 / 8 / 16 loops) add energy for one loop.
* **Velocity** per track, like a small CV sequencer: **Vel shape** (Flat, Downbeats, Offbeats, Ramp up,
  Ramp down, Triangle, Every 3, Random steps: a fixed random sequence per Variation) over **Vel length**
  1-32 steps (its own cycle: it can run against the loop), **Vel depth**, and **Humanize** (random
  velocity, new every loop). Defaults: closed hats Downbeats with a little humanize, open hat and crash a
  little humanize.
* **Rolls**: per track the chance that a hit becomes a roll (ratchet) of **Roll hits** 2 / 3 / 4 / 6 /
  Mixed within its step, its velocity climbing by **Roll ramp**; **Rolls where**: anywhere, the last
  quarter of the loop, or only in fill loops. **Build up**: a crescendo over the last quarter of the loop.
* **Length** 2-32 steps, **Swing** 50-90 % (every second step later), **Gate**, **Accent** (strong hits
  at Velocity, the rest softer; between-step hits are ghost notes).
* Toms: **Tom pitches** 1-5 from **Tom notes** = Scale (minor pentatonic from the tom track's note: for
  Maquina Tom with Key Track on) or GM kit (41-48). **Hat choke**: an open hat replaces the closed hats
  on its step.
* **Clock**: Auto (MIDI clock when it arrives, else the host transport, else the internal clock while
  **Run** is on), Host, MIDI clock (Start/Stop/Continue, Song Position) or Internal (**Tempo**). **Step**:
  1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32. With the host transport the loop is locked to the song position, so
  it starts the same at bar 1 every time.
* **Capture** (Zynthian): turned on, the groove is stored as clips in Zynthian's clip launcher, one clip
  per MIDI channel the tracks use, in the chain on that channel (**Capture to**: next empty row or the
  selected row; **Capture bars**: Auto or 1-16). Done on the Pi itself by the
  [zynthian-mcp](https://github.com/biontz/zynthian-mcp) bridge (`docs/RITMO.md` there) with
  `tools/ritmo_test/ritmo_export`, the same engine: the clips hold what Ritmo plays from bar 1 (checked by
  `make ritmo-check`). Works from the encoders or the Push 2, no computer needed.

112 parameters on 14 pages of eight (`sequencers/ritmo/engine/RitmoLayout.hpp`): Play, Groove,
Map & rolls, then one page per track with all of its musical settings (Density, Synco, Roll, Role | Vel
shape, Vel depth, Vel length, Humanize), so the Push 2 banks through the voices; the setup comes last
(Notes, MIDI channels, Clock & Capture). Each page is two Zynthian screens of four, one Push 2 page and one
CLAP remote-control page in Bitwig. No editor yet.
Clock Auto: MIDI clock once it got a Start, the host while its position moves, otherwise the Run switch
(a bare MIDI clock or a transport that reports "rolling" with a frozen position does not stop Run).
Factory presets: Init plus 16 grooves in banks Techno, House, Breaks, Hip Hop, Dub, Electro and Grids
(`sequencers/ritmo/presets/ritmo/*.maquina`, built by `sequencers/ritmo/tools/ritmo_presets.py`). A preset
sets only the groove: roles, notes, MIDI channels, clock and capture stay as they are.

**Zynthian:** add Ritmo as a MIDI chain (or as the first MIDI processor of a drum chain) and route its
MIDI output to the drum chains. One Maquina voice per chain: give each chain its own MIDI channel and set
the tracks' **Channel** to match (e.g. kick 1, snare 2, hats 3 ...); a sampler with a kit (msampler,
Dredrum) takes them all on one channel by note.

## Using the plugins

The drum and percussion voices (LXR, Dredrum, Plethora) first; Oneiroi has
its own section below.

* Every MIDI note triggers the voice; velocity works as on the hardware.
* **Key Track** (editor: KEY › Track):
  * Off (default): every note plays the sound at its set pitch.
  * On: the played note transposes it around C4 (60), so you can play a kick
    or tom chromatically.
  * The hardware's per-voice trigger-note setting is not a plugin parameter:
    in a DAW, put one instance on each track.
* **HiHat**: one **Decay**. For a closed and an open hat, use two HiHat
  instances with short and long decays, on their own tracks; choke them with
  the DAW if wanted.
  * The hardware's separate closed and open hats differ only in their decay
    times, so the plugin plays the closed-hat path.
  * Older presets with `amp_decay_closed` / `amp_decay_open` still load (the
    closed value is used).
  * Projects saved with the removed Trig Note or Hat settings still load;
    those values are ignored.
* **Remote controls (CLAP)**: the CLAP plugins expose 5 or 6 pages of 8 controls
  (the Machinista layout, `tools/pages.py`), which Bitwig shows as the device's
  remote-control pages and maps onto controllers.
* Parameter names are short so host knobs show them whole - see
  [Parameters](#parameters).
* Tempo-synced LFOs follow the host tempo.
* Latency (about 2 ms) is reported to the host.

**Dredrum**

* **Mode**: `Trig` (each note restarts the decays) or `Gate` (decays hold
  while the note is down, as the module's GATE firmware).
* Each oscillator has Wave, Pitch, Drop (pitch drop over the decay), Decay and
  Level, on the module's own 0..255 scales. **Decay** near maximum (≥248)
  never ends: a drone, as on the module.
* **Click** makes oscillator 3 play one cycle per trigger.
* Maquina additions, per oscillator:
  * **Track** (key tracking: note 60 plays the set pitch)
  * **Octave** (-4..+4) and **Semi** (-12..+12)
  * **Mute**, a performance switch: not stored in presets, never randomized
  * With Track off and Octave / Semi at 0 the firmware's own pitch maths runs
    unchanged.

**Plethora**

* **A** and **B**: pick one of the 60 algorithms, shape it with **X** and
  **Y**, then filter it (Lowpass / Bandpass / Highpass, Cutoff, Reso).
* **C**: gritty or white noise (**Grit** sets the density) through its own
  filter.
* Each channel has an envelope (**Attack**, **Decay**; Decay at maximum
  holds), **Level** and **Mute**.
  * By default only A sounds: B and C start at Level 0.
  * **Env Sync** makes B and C use A's envelope.
* **Mode**: `Trig` or `Gate` (hold while the note is down).
* Some algorithms are quiet at X/Y = 64 (BowedMetal, NoiseBells, PluckCloud,
  CellularSynth); turn X/Y or Level up.

**Oneiroi**

* **Notes:** a note opens the envelope (Attack, Decay, Sustain, Release) on
  the sources (looper and oscillators) and sets the pitch: the note relative
  to C4 (60) is added to Pitch and Octave, like the module's V/Oct input,
  with its glide. Mono, last note wins; going back to a held note is legato.
  Velocity does nothing (the module has none).
* **Drone** holds the envelope open: the module's behaviour, sounding without
  notes; notes still set the pitch.
* The effects come after the envelope, so echo and reverb tails ring on after
  the note ends. The filter's chaos noise (Reso from ~90 %) and a
  self-oscillating resonator also sound without notes, as on the module.
* The module's SHIFT functions are their own controls, next to their knob:
  SOS and Filter (looper), Octave and Unison (oscillators), Mode and Position
  (filter), Dissonance (resonator), Filter (echo), Auto Pan (ambience), Type
  (modulation).
* **Looper:** Record (on = recording, as the RECORD button or gate) and Clear
  (SHIFT + RECORD on the module; a button in the editor, any 0 → 1 change from
  the host). Oneiroi records its own output (the module's POST); Oneiroi FX
  has **Source** Input / Output (PRE / POST). The buffer starts with noise, as
  on the module, and is not saved with the project.
* **Sync:** Off (the module's internal clock, one looper cycle ≈ 0.18 Hz),
  or a sync pulse every Beat / Bar / 4 Bars of the host transport while it
  plays (the module's SYNC IN). It clocks the modulation, the echo time and
  auto-pan and restarts the looper. As on the module, the clock falls back
  to internal when no pulse comes for 2 s, so at slow tempos use Beat.
* **Randomizer:** the module's own (editor: RANDOM panel). TARGET All / Osc
  / Looper / Effects, AMOUNT Full / Mid (up to 10 %) / Low (up to 2 %);
  pitch moves in semitones. UNDO returns to the sound before the last roll,
  then REDO. It moves only the target's knobs, never faders, switches or
  SHIFT functions.
* **Per-parameter modulation and CV amounts** (the module's MOD / CV pages)
  are not parameters: use the host's modulators (Bitwig) on any parameter.
* **Oneiroi FX** has no oscillators and no envelope; Input sets the dry
  input level, the effects' dry/wet faders are in MIX.
* Latency (0.7 ms at 48 kHz, ~2 ms at 44.1 kHz) is reported to the host.

**Klang**

* **Notes** set the pitch (V/OCT around C4: with Coarse and Fine at 0, note
  60 plays C4) and trigger: the module's TRIGGER input is patched, so a note
  pings the low-pass gate and starts the internal decay envelope. Mono, last
  note wins; a new note while one is held retriggers, going back to a held
  note is legato.
* **Key Track** Off: every note plays the set pitch (drum models).
* **LPG Mode** Ping (default): the module with only TRIGGER patched; notes
  ping the LPG, Decay sets its length. Velocity: the velocity goes to the
  LEVEL input while the note is held (the LPG opens with the velocity and
  closes on note-off), and drives the accent of the drum models.
* **Env > FM / Timbre / Morph:** the attenuverters. With nothing patched into
  those CV inputs they set how much the internal decay envelope moves
  frequency, Timbre and Morph, as on the module.
* The models that make their own envelope (strings, modal, drums, 6-op FM
  envelopes) bypass the LPG, as on the module.
* **Output:** Out (both channels), Aux, Out + Aux (left / right) or their mix.
* **Model** lists the original 16 models first, then the 8 of firmware 1.2.
  The 6-op FM models play the module's built-in DX7 banks (Harmonics picks
  the patch); loading your own SysEx banks is not supported.

**Klong / Klong FX**

* **Klong:** the internal exciter. Every note strums a new voice at its pitch
  (V/OCT around C4); note-offs do nothing, the strings ring out and Damping
  sets how long. **Poly** 1-4 voices (3 is the module's hidden setting).
* The module's strummer ignores strums closer than 10 ms; Klong keeps such
  notes and strums them 10 ms apart, so a chord fills the polyphony.
* **Klong FX:** the input (left + right) excites the resonator, through the
  module's noise gate. **Notes** Internal: as the module with nothing in
  V/OCT and STRUM: the input's onsets strum, Coarse / Fine set the pitch.
  MIDI: notes on the FX's MIDI input set the pitch and strum.
* **Model:** the 6 resonator models, then the string synth easter egg
  ("Disastrous Peace") with its 6 effects (Peace Formant … Peace Rev 2).
  The chord of the sympathetic-quantized model and of the string synth
  follows Structure, as on the module.
* **Output:** Odd / Even (left / right, the module's two outputs) or Mono
  (both mixed, as with one jack on the module).
* No FM / CV amounts: modulate any parameter with the host instead.
* Latency (Klong FX, 48 kHz: 26 frames) is reported to the host.

**Acida / Acida FX**

* **Acida:** MIDI note 69 is A 440 at Tune 0 (Tune moves it -12..+12
  semitones in ReBirth's steps). Velocity at or above **Acc Vel** (default
  100, as in OpenRB) accents the note. A note played while another is held
  **slides** to it without a new attack; the gate stays open while notes
  are held, and releasing the newest note slides back to the one still held.
  Notes take effect at the engine's 64-frame blocks (1.45 ms).
* **Engine:** 2.0 (ReBirth 2's 303, the default) or Vintage (ReBirth 1's).
* **Acida FX:** Distortion and PCF on each channel, then the Compressor
  linked on both (as on ReBirth's master), then the Delay as a send: **Send**
  feeds it the mono sum and its output is added to the dry signal, as in
  ReBirth. Each has an on/off switch (Distortion is on by default).
* **PCF Wave** 1..55 picks one of the PCF's 55 trigger patterns, which run in
  time with the host transport (stopped: at the host tempo); **Delay Steps**
  1..32 in sixteenths or triplets at the host tempo.
* The output is clamped to +-1, as ReBirth's 16-bit output.
* Latency (48 kHz: Acida 107, Acida FX 139 frames) is reported to the host.

**BL-101 / BL-101 FX**

* **BL-101** plays MIDI notes with 8 voices: **Voicing** Mono (legato,
  last-note priority), Unison (4 voices, Detune adds spread), Poly, or Chord
  (voices 2-4 at their Shift, each on/off). **Porta** On glides between
  notes, Auto only when playing legato.
* **MIDI:** pitch bend (Bend VCO / Bend VCF set the range in semitones), mod
  wheel (CC 1: the firmware's vibrato from the LFO), sustain (CC 64), all
  notes off (CC 120 / 123). Notes take effect at the engine's 16-frame
  blocks (0.36 ms). LFO Sync follows the host tempo (Rate picks the note
  value); Env Trig LFO retriggers the envelope every LFO cycle.
* **OSC DRAW** replaces the pulse wave with the 16 drawn steps (Step: as
  drawn, Slope: smoothed), repeated Multiply times per cycle. **OSC CHOP**
  slices each source into Comb segments per cycle; the mask (16 slices) says
  which pass and Overtone how much the others are cut (above 100: inverted).
  Each source's mask is one of the firmware's six (All, Odd, Even, 1 of 4,
  4 of 4, Off) or Custom (the factory sounds' own masks, edited in the CHOP
  grid). CHOP fades out between 900 Hz and 1.1 kHz, as on the firmware.
* **BL-101 FX:** chorus (Type 1-4), ping-pong delay (Sync: note values of
  the host tempo, else 1-740 ms), plate reverb (7 types, pre-delay) and the
  lo-fi slot (Reduce: sample-rate and bit reduction; Distort), then the
  firmware's softclip. Reverb Level starts at 40 (the firmware's 0 would make
  a fresh insert do nothing).
* BL-101's level is the firmware's: about -20 dBFS for one note of the Init
  sound (Gain adds up to +12 dB).
* Latency (48 kHz: BL-101 55, BL-101 FX 139 frames) is reported to the host.

**LA-50**

* **IMPORT .SYX** (editor, left panel): every patch of a D-50 SysEx file
  (a bank dump or a single patch) is written as a user preset, category
  "Imported", named "NN Patchname (file)". A single patch loads at once.
* The editor is laid out like the PG-1000: each slider has a partial function
  (top label), a common function (orange, below) and some a patch function
  (red). **PARTIAL SELECT** (U1, U2, L1, L2), **COMMON SELECT** (Upper,
  Lower) and **PATCH** choose what the sliders edit; the LCD shows the patch,
  the selection and the last value. P1 / P2 switch the selected tone's
  partials on and off.
* MIDI: notes (Separate key modes: channel 2 plays the Lower tone), pitch
  bend, mod wheel (the lever's pitch modulation), channel aftertouch, CC 64
  hold (Hold Mode: which tones), CC 65 portamento (Portamento Mode), CC 120 /
  123. Chase is not implemented (it needs the D-50's panel switch).
* Factory presets: 16 of our own (synth partials only).
* Latency (48 kHz: 98 frames) is reported to the host.

**Strings**

* 8-voice polyphonic at 48 kHz (0 resampling latency at 48 kHz).
* **Strings On** / **Wave On** / **FX On** are performance switches (not stored in presets,
  never randomized); switched off, the layer or FX chain costs 0 CPU.
* **Keys** switches between `Layer` (both layers across the keyboard) and `Wave Low` /
  `Wave High` splits around C4.

**Aether / Aether FX**

* **Mode** (Aether): `Gate` (AR envelope gated by MIDI notes; tails ring out through the
  Processor & Shimmer) or `Drone` (continuous sustain). **Track** toggles MIDI pitch tracking
  around C3 (48).
* **Proc Mode**: `Auto` picks each algorithm's paired processor (`CHM` or `DIF`), or override
  explicitly to `Chamber`, `Diffuse`, or `BBD Taps`. **Sync** locks processor **Time** to
  host BPM divisions.
* **Row 4 tabs** (Aether): switch between **CHAOS MOD** (`Shift Reg`, `Attractor`, `Wander`,
  each with an inline On/Off switch) and **MOD MATRIX** (4 slots `M1..M4` with per-slot
  `RESET`).
* **Aether FX** processes stereo or summed mono audio (`Input`: Stereo / Mono, `In Gain`
  -18..+18 dB, `Soft Clip`), with exact dry pass-through at `Mix = 0` when `Field`, `Fuse`,
  and `Shimmer` are off. Notes are ignored; MIDI Bank Select / Program Change selects presets.

### Parameters

Three names per parameter:

* **Host name** - what the DAW shows (Bitwig remote knobs, parameter list,
  automation lanes) and, uppercased, Machinista. At most 9 characters
  (`SHORT_NAMES` in `tools/gen_params.py`; the build fails on longer ones).
  Oscillator and amp-envelope parameters have no prefix; the others are
  prefixed by their section: `Pitch` (pitch envelope), `Velo`, `FM`,
  `1`/`2` (mod oscillators), `T` (transient), `Flt`, `LFO`, `Noise`.
* **Symbol** - the stable id (LV2 symbol, preset files, Machinista profiles).
  Never renamed, so projects and presets survive name changes.
* **Long name** - the firmware's name. Used as the entries of the **Velo Dest**
  / **LFO Dest** lists, which preset files store by name
  (`lfo_target = Filter Freq`).

The editor uses its own labels under section titles (column *Editor*).

**LXR voices.** Ranges are the hardware's 0..127 scales; tune and pan are shown centred.

| Host name | Symbol | Editor | Long name (hardware, mod targets) | Range | Voices |
|---|---|---|---|---|---|
| Coarse | `osc_coarse` | Oscillator › Coarse | Osc Coarse | -60..67 | all |
| Fine | `osc_fine` | Oscillator › Fine | Osc Fine | -63..64 | all |
| Wave | `osc_wave` | Oscillator › Wave | Osc Wave | Sine, Triangle, Saw, Square, Noise, PWM | all |
| PWM | `osc_pwm` | Oscillator › PWM | Osc PWM | 0..127 | all |
| Noise Frq | `noise_freq` | Noise › Freq | Noise Freq | 0..127 | Snare |
| Noise Mix | `noise_mix` | Noise › Mix | Noise Mix | 0..127 | Snare |
| Attack | `amp_attack` | Amp EG › Attack | Amp Attack | 0..127 | all |
| Decay | `amp_decay` | Amp EG › Decay | Amp Decay | 0..127 | all |
| Slope | `amp_slope` | Amp EG › Slope | Amp Slope | 0..127 | all |
| Repeat | `amp_repeat` | Amp EG › Repeat | Amp Repeat | 0..127 | Snare, Cymbal |
| Pitch Dec | `pitch_decay` | Pitch EG › Decay | Pitch Decay | 0..127 | Kick, Tom, Snare |
| Pitch Slp | `pitch_slope` | Pitch EG › Slope | Pitch Slope | 0..127 | Kick, Tom, Snare |
| Pitch Amt | `pitch_amount` | Pitch EG › Amount | Pitch Amount | 0..127 | Kick, Tom, Snare |
| Velo Dest | `velo_dest` | Velocity › Dest | Velocity Dest | Off + the voice's parameters (long names) | all |
| Velo Amt | `velo_amount` | Velocity › Amount | Velocity Amount | 0..127 | all |
| Velo>Vol | `velo_volume` | Velocity › > Vol | Velocity > Vol | Off / On | all |
| FM Amt | `fm_amount` | FM › Amount | FM Amount | 0..127 | Kick, Tom |
| FM Freq | `fm_freq` | FM › Freq | FM Freq | -60..67 | Kick, Tom |
| FM Wave | `fm_wave` | FM › Wave | FM Wave | Sine, Triangle, Saw, Square, Noise, PWM | Kick, Tom |
| FM Mode | `fm_mode` | FM › Mode | FM Mode | FM, Mix | Kick, Tom |
| 1 Freq | `mod1_freq` | Mod Oscillators › Freq 1 | Mod1 Freq | -60..67 | Cymbal, HiHat |
| 2 Freq | `mod2_freq` | Mod Oscillators › Freq 2 | Mod2 Freq | -60..67 | Cymbal, HiHat |
| 1 Gain | `mod1_gain` | Mod Oscillators › Gain 1 | Mod1 Gain | 0..127 | Cymbal, HiHat |
| 2 Gain | `mod2_gain` | Mod Oscillators › Gain 2 | Mod2 Gain | 0..127 | Cymbal, HiHat |
| 1 Wave | `mod1_wave` | Mod Oscillators › Wave 1 | Mod1 Wave | Sine, Triangle, Saw, Square, Noise, PWM | Cymbal, HiHat |
| 2 Wave | `mod2_wave` | Mod Oscillators › Wave 2 | Mod2 Wave | Sine, Triangle, Saw, Square, Noise, PWM | Cymbal, HiHat |
| T Wave | `trans_wave` | Transient › Wave | Transient Wave | Snap, Offset, Click, Click 2… (14) | all |
| T Vol | `trans_volume` | Transient › Volume | Transient Vol | 0..127 | all |
| T Freq | `trans_freq` | Transient › Freq | Transient Freq | 0..127 | all |
| Cutoff | `filter_freq` | Filter › Cutoff | Filter Freq | 0..127 | all |
| Reso | `filter_reso` | Filter › Reso | Filter Reso | 0..127 | all |
| Flt Type | `filter_type` | Filter › Type | Filter Type | Lowpass, Highpass, Bandpass, Unity BP… (8) | all |
| Flt Drive | `filter_drive` | Filter › Drive | Filter Drive | 0..127 | all |
| LFO Rate | `lfo_rate` | LFO › Rate | LFO Rate | 0..127 | all |
| LFO Sync | `lfo_sync` | LFO › Sync | LFO Sync | Off, 4/1, 2/1, 1/1… (12) | all |
| LFO Amt | `lfo_amount` | LFO › Amount | LFO Amount | 0..127 | all |
| LFO Wave | `lfo_wave` | LFO › Wave | LFO Wave | Sine, Triangle, Saw Up, Saw Down… (8) | all |
| LFO Retrg | `lfo_retrigger` | LFO › Retrig | LFO Retrigger | Off / On | all |
| LFO Phase | `lfo_offset` | LFO › Phase | LFO Phase | 0..127 | all |
| LFO Dest | `lfo_target` | LFO › Target | LFO Target | Off + the voice's parameters (long names) | all |
| Volume | `volume` | Mix › Volume | Volume | 0..127 | all |
| Pan | `pan` | Mix › Pan | Pan | -63..64 | all |
| Decimate | `decimation` | Mix › Rate | Sample Rate | 0..127 | all |
| Drive | `drive` | Mix › Drive | Drive | 0..127 | all |
| Key Track | `note_pitch` | Key › Track | — (plugin only) | Off / On | all |
| Gain | `gain` | Mix › Gain | — (plugin only; output gain in dB, not in presets, not randomized) | -24..12 | all |

**Dredrum** (30 parameters). Values are the module's 0..255 pot scales; *n* = 1, 2, 3.
Host names start with the oscillator number.

| Host name | Symbol | Long name | Range |
|---|---|---|---|
| 1 / 2 / 3 Wave | `osc{1,2,3}_wave` | Osc *n* Wave | Sine, Square, Saw, Noise |
| 1 / 2 / 3 Pitch | `osc{1,2,3}_pitch` | Osc *n* Pitch | 0..255 |
| 1 / 2 / 3 Drop | `osc{1,2,3}_drop` | Osc *n* Pitch Drop | 0..255 |
| 1 / 2 / 3 Decay | `osc{1,2,3}_decay` | Osc *n* Decay | 0..255 |
| 1 / 2 / 3 Level | `osc{1,2,3}_level` | Osc *n* Level | 0..255 |
| 1 / 2 / 3 Track | `osc{1,2,3}_track` | Osc *n* Key Track (Maquina) | Off / On |
| 1 / 2 / 3 Mute | `osc{1,2,3}_mute` | Osc *n* Mute (Maquina, not in presets) | Off / On |
| 1 / 2 / 3 Octave | `osc{1,2,3}_octave` | Osc *n* Octave (Maquina) | -4..4 |
| 1 / 2 / 3 Semi | `osc{1,2,3}_semi` | Osc *n* Semitone (Maquina) | -12..12 |
| Click | `click` | Osc 3 Click | Off / On |
| Mode | `trig_mode` | Trigger Mode (not in presets) | Trig, Gate |
| Gain | `gain` | Output gain in dB (Maquina, not in presets) | -24..12 |

**Plethora** (32 parameters). Knobs are 0..127 over the module's full control
range. Host names start with the channel letter.

| Host name | Symbol | Long name | Range |
|---|---|---|---|
| A / B Algo | `{a,b}_algo` | Algorithm | 1-01 radioOhNo … 6-10 DualPulse (60; banks 1-3 = the module, 4-6 = the VCV port) |
| A / B X, A / B Y | `{a,b}_x`, `{a,b}_y` | X, Y | 0..127 |
| C Source | `c_source` | C Source | Gritty, White |
| C Grit | `c_grit` | C Grit | 0..127 |
| A / B / C Filter | `{a,b,c}_ftype` | Filter Type | Lowpass, Bandpass, Highpass |
| A / B / C Cutoff | `{a,b,c}_cutoff` | Cutoff | 0..127 |
| A / B / C Reso | `{a,b,c}_reso` | Resonance | 0..127 |
| A / B / C Attack | `{a,b,c}_attack` | Attack (Maquina) | 0..127 |
| A / B / C Decay | `{a,b,c}_decay` | Decay (Maquina) | 0..127 (max = hold) |
| A / B / C Level | `{a,b,c}_level` | Level (Maquina) | 0..127 (A 127, B and C 0) |
| A / B / C Mute | `{a,b,c}_mute` | Mute (Maquina, not in presets) | Off / On |
| Env Sync | `env_sync` | Envelope Sync (Maquina) | Off / On |
| Mode | `trig_mode` | Trigger Mode (not in presets) | Trig, Gate |
| Gain | `gain` | Output gain in dB (Maquina, not in presets) | -24..12 |

**Oneiroi / Oneiroi FX** (42 / 32 parameters). Knobs are 0..127 over the
module's control range. *Centred* knobs are -64..+63 with 0 at the module's
centre (0x speed, unison, no filter, smallest room). FX: no OSC and ENVELOPE
rows, plus Input and Source.

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Speed | `loop_speed` | Looper › Speed | centred: -64 = 2x reverse, -32 = 1x reverse, +32 = 1x, +63 = 2x |
| Start, Length | `loop_start`, `loop_length` | Looper › Start, Length | 0..127 |
| SOS | `loop_sos` | Looper › SOS | 0..127 (sound on sound: how much old material stays) |
| Loop Filt | `loop_filter` | Looper › Filter | centred: below 0 lowpass, above highpass |
| Record | `loop_record` | Looper › Record | Off / On (not in presets) |
| Rec Src | `loop_source` | Looper › Source | Input, Output (FX only; not in presets) |
| Clear | `loop_clear` | Looper › Clear | Off / On: clears on Off → On (not in presets) |
| Pitch | `osc_pitch` | Oscillators › Pitch | -60..60 tenths of a semitone (±6 semitones) |
| Octave | `osc_octave` | Oscillators › Octave | -4..4 (0: note 60 plays C4) |
| Detune | `osc_detune` | Oscillators › Detune | 0..127 (supersaw detune / wavetable offset) |
| Unison | `osc_unison` | Oscillators › Unison | centred: -64 = one octave down … +63 = one octave up |
| Osc 2 | `osc2_mode` | Oscillators › Osc 2 | Supersaw, Wavetable |
| Cutoff, Reso | `flt_cutoff`, `flt_reso` | Filter › Cutoff, Reso | 0..127 (Reso from 115: chaos noise, rising to 127) |
| Flt Mode | `flt_mode` | Filter › Mode | Lowpass, Bandpass, Highpass, Comb |
| Flt Pos | `flt_pos` | Filter › Position | I Start, II Pre-Echo, III Pre-Amb, IV End |
| Res Tune, Res Fdbk, Res Diss | `res_tune`, `res_feedback`, `res_dissonance` | Resonator › Tune, Feedback, Dissonance | 0..127 |
| Density, Repeats | `echo_density`, `echo_repeats` | Echo › Density, Repeats | 0..127 |
| Echo Filt | `echo_filter` | Echo › Filter | centred: below 0 lowpass, above highpass |
| Spacetime | `amb_spacetime` | Ambience › Spacetime | centred: 0 smallest/brightest, ± bigger and darker, below 0 reversed |
| Amb Decay, Auto Pan | `amb_decay`, `amb_autopan` | Ambience › Decay, Auto Pan | 0..127 |
| Mod Level, Mod Speed, Mod Type | `mod_level`, `mod_speed`, `mod_type` | Modulation › Level, Speed, Type | 0..127 (Type morphs: 0 chaos, 21 sine, 42 ramp, 64 saw, 85 square, 106 S&H, 127 envelope follower) |
| Input | `vol_input` | Mix › Input | 0..127 (FX only) |
| Looper, Sine, Saw / WT | `vol_looper`, `vol_sine`, `vol_osc2` | Mix › Looper, Sine, Saw / WT | 0..127 (Sine, Saw / WT: Oneiroi only) |
| Filter, Resonator, Echo, Ambience | `mix_filter`, `mix_resonator`, `mix_echo`, `mix_ambience` | Mix › Filter, Reso, Echo, Ambience | 0..127 dry/wet |
| Attack | `env_attack` | Envelope › Attack | 0..127: 0, 1 ms .. 10 s (Maquina; Oneiroi only) |
| Decay, Release | `env_decay`, `env_release` | Envelope › Decay, Release | 0..127: 5 ms .. 20 s (Maquina; Oneiroi only) |
| Sustain | `env_sustain` | Envelope › Sustain | 0..127 (Maquina; Oneiroi only) |
| Drone | `env_drone` | Envelope › Drone | Off / On (Maquina; Oneiroi only) |
| Sync | `sync` | Global › Sync | Off, Beat, Bar, 4 Bars (Maquina; not in presets) |
| Gain | `gain` | Mix › Gain | Output gain in dB (Maquina, not in presets) -24..12 |

**Klang** (14 + Gain parameters). Knobs are 0..127 over the module's knob range.

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Model | `model` | Model › Model | Virtual Analog … Hi-Hat (the original 16), VA + VCF … Chiptune (firmware 1.2) |
| Coarse | `coarse` | Model › Coarse | -36..36 semitones |
| Fine | `fine` | Model › Fine | -100..100 cents |
| Key Track | `key_track` | Model › Track | Off / On (On: note 60 = C4) |
| Harmonics, Timbre, Morph | `harmonics`, `timbre`, `morph` | Sound › Harmonics, Timbre, Morph | 0..127 |
| Env > FM, Env > Tmb, Env > Mrp | `fm_env`, `timbre_env`, `morph_env` | Env Mod › > FM, > Timbre, > Morph | -63..63 (the attenuverters) |
| Decay, Colour | `lpg_decay`, `lpg_colour` | LPG › Decay, Colour | 0..127 |
| LPG Mode | `lpg_mode` | LPG › Mode | Ping, Velocity (Maquina) |
| Output | `output` | Mix › Output | Out, Aux, Out + Aux, Mix (Maquina, not in presets) |
| Gain | `gain` | Mix › Gain | Output gain in dB (Maquina, not in presets) -24..12 |

**Klong / Klong FX** (9 / 10 + Gain parameters).

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Model | `model` | Model › Model | Modal, Sympathetic, Inharm String, FM Voice, Sympath Quant, String + Verb, Peace Formant, Peace Chorus, Peace Reverb, Peace Form 2, Peace Ensemble, Peace Rev 2 |
| Poly | `polyphony` | Model › Poly | 1..4 |
| Notes | `note_source` | Model › Notes | Internal, MIDI (FX only; not in presets) |
| Coarse | `coarse` | Model › Coarse | -48..12 semitones (the FREQUENCY knob's range) |
| Fine | `fine` | Model › Fine | -100..100 cents |
| Structure, Bright, Damping, Position | `structure`, `brightness`, `damping`, `position` | Resonator › Structure, Brightness, Damping, Position | 0..127 |
| Output | `output` | Mix › Output | Odd / Even, Mono (Maquina, not in presets) |
| Gain | `gain` | Mix › Gain | Output gain in dB (Maquina, not in presets) -24..12 |

**Acida** (9 + Gain parameters).

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Wave | `waveform` | Synth › Wave | Saw, Square |
| Tune | `tune` | Synth › Tune | -64..63 (ReBirth's knob: -12..+12 semitones) |
| Cutoff, Resonance, Env Mod, Decay, Accent | `cutoff`, `resonance`, `env_mod`, `decay`, `accent` | Synth › Cutoff, Reso, Env Mod, Decay, Accent | 0..127 |
| Engine | `engine` | Play › Engine | 2.0, Vintage |
| Acc Vel | `accent_vel` | Play › Acc Vel | 1..127: velocity from which a note is accented (Maquina, not in presets) |
| Gain | `gain` | Mix › Gain | Output gain in dB (Maquina, not in presets) -24..12 |

**Acida FX** (19 + Gain parameters).

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Dist, PCF, Comp, Delay | `dist_on`, `pcf_on`, `comp_on`, `delay_on` | On switch of each section | Off, On |
| Dist Amt, Dist Shp | `dist_amount`, `dist_shape` | Distortion › Amount, Shape | 0..127 (shape 0: hard clip) |
| PCF Mode | `pcf_mode` | PCF › Mode | Low Pass, Band Pass |
| PCF Wave | `pcf_wave` | PCF › Wave | 1..55 (the trigger pattern) |
| PCF Freq, PCF Reso, PCF Amt, PCF Decay | `pcf_freq`, `pcf_reso`, `pcf_amount`, `pcf_decay` | PCF › Freq, Reso, Amount, Decay | 0..127 |
| Comp Amt, Comp Thr | `comp_amount`, `comp_threshold` | Compressor › Amount, Thresh | 0..127 |
| Dly Mode | `delay_mode` | Delay › Mode | Triplets, 16ths |
| Dly Steps | `delay_steps` | Delay › Steps | 1..32 |
| Dly Send, Dly Fdbk | `delay_send`, `delay_feedback` | Delay › Send, Feedback | 0..127 |
| Dly Pan | `delay_pan` | Delay › Pan | -64..63 |
| Gain | `gain` | Mix › Gain | Output gain in dB (Maquina, not in presets) -24..12 |

**BL-101** (74 + Gain parameters). Values are the firmware's 0..127 scales.

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| LFO Rate, LFO Wave | `modulator_rate`, `modulator_wave` | Modulator › Rate, Wave | 0..127; Saw, Inv Saw, Triangle, Square, Random, Noise |
| LFO Sync, LFO Fast, Key Trig | `modulator_sync`, `modulator_fast`, `modulator_trig` | LFO Mode › Sync, Fast, Key Trig | Off, On |
| VCO Mod, Range, Pulse W, PWM Src | `vco_mod`, `vco_range`, `vco_pw`, `vco_pwm_src` | VCO › Mod, Range, PW, PWM | 0..127; 64'..2'; 0..127; Env, Manual, LFO |
| Pulse, Saw, Sub, Sub Type, Noise, Noise Typ | `mix_pulse`, `mix_saw`, `mix_sub`, `mix_sub_type`, `mix_noise`, `mix_noise_type` | Source Mixer | 0..127; -2 Pulse, -2 Oct, -1 Oct; Pink, White |
| Cutoff, Reso, VCF Env, VCF Mod, Kybd | `vcf_freq`, `vcf_res`, `vcf_env`, `vcf_mod`, `vcf_kybd` | VCF › Freq, Res, Env, Mod, Kybd | 0..127 |
| VCA | `vca_mode` | VCA | Gate, Env |
| Env Trig, Attack, Decay, Sustain, Release | `env_trigger`, `adsr_attack`, `adsr_decay`, `adsr_sustain`, `adsr_release` | Env › Trigger, A, D, S, R | LFO, Gate, Gate+Trig; 0..127 |
| Voicing, Porta, Porta T, Transpose | `voice_mode`, `porta_mode`, `porta_time`, `transpose` | Voice | Mono, Unison, Poly, Chord; Off, On, Auto; 0..127; -60..60 |
| Fine, Bend VCO, Bend VCF, Spread, Detune | `vco_fine`, `bend_vco`, `bend_vcf`, `stereo_spread`, `unison_detune` | Control | -64..63 (x 0.19 semitones); 0..24; 0..24; 0..100; 0..50 cents |
| Chord 2-4, Shift 2-4 | `chord2_on` .. `chord4_shift` | Chord | Off, On; -12..12 |
| Level | `patch_level` | Mix › Level | 0..127 (patch volume) |
| Draw, Multiply, Draw 1-16 | `draw_mode`, `draw_mult`, `draw_1` .. `draw_16` | Draw (bar editor) | Off, Step, Slope; 1..32; -128..127 |
| Overtone, Comb | `chop_overtone`, `chop_comb` | Chop › Overtone, Comb | 0..200; 1..32 |
| Pulse Msk .. Noise Msk | `chop_mask_sqr`, `chop_mask_saw`, `chop_mask_sub`, `chop_mask_noise` | Chop grid (name column) | Custom, All, Odd, Even, 1 of 4, 4 of 4, Off |
| Pls Lo .. Noi Hi | `chop_bits_sqr_lo` .. `chop_bits_noise_hi` | Chop grid (cells) | 0..255: the Custom mask's bytes (on no remote page) |
| Gain | `gain` | Mix › Gain | Output gain in dB (Maquina, not in presets) -24..12 |

**BL-101 FX** (12 + Gain parameters).

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Chorus | `chorus_mode` | Chorus › Mode | Off, Type 1..4 |
| Dly Level, Dly Time, Dly Fdbk, Dly Sync | `dly_level`, `dly_time`, `dly_feedback`, `dly_sync` | Delay | 0..127 (Sync: 1/128 .. 1/4 in 16 steps); Off, On |
| Rev Level, Rev Time, Rev Type, Pre-Delay | `rev_level`, `rev_time`, `rev_type`, `rev_predelay` | Reverb | 0..127; Ambience, Room, Hall 1, Hall 2, Plate, Spring, Modulated; 0..100 |
| Lo-Fi, Lo-Fi Amt, Lo-Fi Mix | `lofi_mode`, `lofi_amount`, `lofi_mix` | Lo-Fi | Reduce, Distort; 0..100 (0 = off); 0..100 |
| Gain | `gain` | Mix › Gain | Output gain in dB (Maquina, not in presets) -24..12 |

**Strings** (43 + Gain parameters).

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Register, Shape, Detune, Tone | `register`, `shape`, `detune`, `tone` | Strings | 0..100; Saw, PWM, Mix; 0..25 ct; 0..100 |
| Vibrato, Vib Delay, Vib Depth | `vibrato`, `vib_delay`, `vib_depth` | Strings › Vibrato | 5.0..8.0 Hz; 0..3.0 s; 0..100 |
| Blend, Shift, Blnd Time, Blnd Velo, Keys | `blend`, `blend_shift`, `blend_time`, `blend_velo`, `keys` | Blend | 0..100; -100..100; log 0..127; 0..100; Layer, Wave Low, Wave High |
| Bank, Pos X, Morph Y, Octave | `wave_bank`, `wave_x`, `wave_y`, `wave_octave` | Wave | A..D; 0..100; 0..100; -2..2 |
| LFO Rate, LFO Depth, Env > Pos, Layer Det | `wave_lfo_rate`, `wave_lfo_depth`, `wave_env_pos`, `layer_detune` | Wave | log 0..127; 0..100; -100..100; 0..25 ct |
| Unison, Spread | `wave_unison`, `wave_spread` | Wave | 1..4 voices; 0..50 ct |
| Flt Mode, Cutoff, Reso, Flt Env, Keytrack | `filter_mode`, `filter_cutoff`, `filter_reso`, `filter_env`, `filter_keytrack` | Filter | LP, BP, HP, Comb; log 0..127; 0..100; -100..100; 0..100% |
| Attack, Decay, Sustain, Release, Velocity | `attack`, `decay`, `sustain`, `release`, `velocity` | Amp | log 0..127; log 0..127; 0..100; log 0..127; 0..100 |
| FX Mode, FX Amount, FX Slow, FX Fast, Reverb | `fx_mode`, `fx_amount`, `fx_slow`, `fx_fast`, `reverb` | Ensemble / FX | Ensemble, Phaser, Chorus, Formant; 0..100; 0.30..0.90 Hz; 3.0..9.0 Hz; 0..100 |
| Strings, Str Level, Wave, Wav Level, FX Route, FX | `strings_on`, `strings_level`, `wave_on`, `wave_level`, `fx_route`, `fx_on` | Mix / FX switches | Off/On, -24..6 dB; Strings, Wave, Both, None (switches not in presets) |
| Gain | `gain` | Ensemble / FX › Gain | Output gain in dB (not in presets) -24..12 |

**Aether** (71 + Gain parameters).

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| Algo, Basis, Octave, Fine, Track | `algorithm`, `basis`, `octave`, `tune_fine`, `key_track` | Generator | 24 algorithms (3 banks); -36..36 st; -2..2; -100..100 ct; Off/On |
| Morph, Warp, Span, Scan, Fuse | `morph`, `warp`, `span`, `scan`, `fuse` | Generator | 0..100; -100..100; -100..100; 0..100; -100..100 |
| Field, Level, Mode, Attack, Release, Glide, Velocity | `field`, `level`, `mode`, `attack`, `release`, `glide`, `velocity` | Field · VCA | -100..100; 0..100; Gate/Drone; log 0..127; 0..100 |
| Proc Mode, Time, Form, Cell, Seed, Feed, Mix, Sync | `proc_mode`, `time`, `form`, `cell`, `seed`, `feed`, `mix`, `sync` | Processor | Auto, Chamber, Diffuse, BBD Taps; log 0..127 (or tempo div); 0..100; -100..100; 0..127; -100..100; 0..100; Off/On |
| Shimmer, Shm Mix, Shm Pitch, Shm Decay, Shm Tone | `shimmer_on`, `shimmer_mix`, `shimmer_pitch`, `shimmer_decay`, `shimmer_tone` | Shimmer | Off/On; 0..100; -12..12 st; 0..100; 0..100 |
| LFO On, Mod Norm, LFO Rate, LFO Wave, LFO Amt, Env Amt, AT / Mod | `lfo_on`, `mod_norm`, `lfo_rate`, `lfo_wave`, `lfo_depth`, `env_depth`, `at_depth` | Modulation | Off/On; 8 normalling modes; log 0..127; Sine/Triangle/Drift/Chaos; 0..100 |
| >Morph, >Basis, >Field, >Time, >Form | `mod_morph`, `mod_basis`, `mod_field`, `mod_time`, `mod_form` | Modulation | -100..100 quick attenuverters |
| Shf On, Shf Clk, Shf Rate, Shf Chaos, Shf Slew | `rng_on`, `rng_mode`, `rng_rate`, `rng_chaos`, `rng_slew` | Chaos Mod › Shift Reg | Off/On; Free/Clock; log 0..127; 0..100; 0..100 |
| Attr On, Attr Spd, Attr Bal | `sloth_on`, `sloth_speed`, `sloth_bal` | Chaos Mod › Attractor | Off/On; Fast/Slow/Glacial/Eon; -100..100 |
| Wnd On, Wnd Clk, Wnd Rate, Cluster, Jitter | `wog_on`, `wog_mode`, `wog_rate`, `wog_ego`, `wog_lag` | Chaos Mod › Wander | Off/On; Free/Clock; log 0..127; 0..100; 0..100 |
| M1..M4 Src, Dst, Amt, Off | `m{1..4}_{src,dst,amt,off}` | Mod Matrix | 14 sources; 22 destinations; -100..100; -100..100 |
| Gain | `gain` | Top bar › Gain | Output gain in dB (not in presets) -24..12 |

**Aether FX** (29 + Gain parameters).

| Host name | Symbol | Editor | Range |
|---|---|---|---|
| In Gain, Input, Soft Clip, Fuse, Field | `in_gain`, `input_mode`, `soft_clip`, `fuse`, `field` | Input · Field | -18..18 dB; Stereo/Mono; Off/On; -100..100; -100..100 |
| Proc Mode, Time, Form, Cell, Seed, Feed, Mix, Sync | `fx_mode`, `time`, `form`, `cell`, `seed`, `feed`, `mix`, `sync` | Processor | Chamber, Diffuse, BBD Taps; log 0..127; 0..100; -100..100; 0..127; -100..100; 0..100; Off/On |
| Shimmer, Shm Mix, Shm Pitch, Shm Decay, Shm Tone | `shimmer_on`, `shimmer_mix`, `shimmer_pitch`, `shimmer_decay`, `shimmer_tone` | Shimmer | Off/On; 0..100; -12..12 st; 0..100; 0..100 |
| LFO On, Mod Norm, LFO Rate, LFO Wave, LFO Amt, Env Sens | `lfo_on`, `mod_norm`, `lfo_rate`, `lfo_wave`, `lfo_depth`, `env_sens` | Modulation | Off/On; Cascade/All LFO/All Env/Split; log 0..127; Sine/Triangle/Drift/Chaos; 0..100 |
| >Field, >Time, >Form, >Cell, >Feed | `mod_field`, `mod_time`, `mod_form`, `mod_cell`, `mod_feed` | Modulation | -100..100 quick attenuverters |
| Gain | `gain` | Top bar › Gain | Output gain in dB (not in presets) -24..12 |

#### Remote-control pages (CLAP)

Bitwig and other CLAP hosts get these pages of 8 knobs; Machinista uses the
same layout (`tools/pages.py`), with bank/patch browsing in place of the first
two knobs on the OSCILLATOR page.

| Voice | Page | Knobs 1-8 |
|---|---|---|
| Kick, Tom | OSCILLATOR | Coarse · Fine · Wave · PWM · Volume · Pan · Drive · Decimate |
|  | ENVELOPES | Attack · Decay · Slope · Pitch Dec · Pitch Slp · Pitch Amt · Drive · Decimate |
|  | FM / TRANSIENT | FM Amt · FM Freq · FM Wave · FM Mode · T Wave · T Vol · T Freq · Volume |
|  | FILTER / VELOCITY | Cutoff · Reso · Flt Type · Flt Drive · Velo Dest · Velo Amt · Velo>Vol · Key Track |
|  | LFO | LFO Rate · LFO Sync · LFO Amt · LFO Wave · LFO Retrg · LFO Phase · LFO Dest · Gain |
| Snare | OSCILLATOR | Coarse · Fine · Wave · PWM · Noise Frq · Noise Mix · Volume · Pan |
|  | ENVELOPES | Attack · Decay · Slope · Repeat · Pitch Dec · Pitch Slp · Pitch Amt · Volume |
|  | TRANSIENT / MIX | T Wave · T Vol · T Freq · Pan · Drive · Decimate · Volume · Key Track |
|  | FILTER / VELOCITY | Cutoff · Reso · Flt Type · Flt Drive · Velo Dest · Velo Amt · Velo>Vol · Volume |
|  | LFO | LFO Rate · LFO Sync · LFO Amt · LFO Wave · LFO Retrg · LFO Phase · LFO Dest · Gain |
| Cymbal | OSCILLATOR | Coarse · Fine · Wave · PWM · Volume · Pan · Drive · Decimate |
|  | MOD OSC | 1 Freq · 2 Freq · 1 Gain · 2 Gain · 1 Wave · 2 Wave · Drive · Decimate |
|  | ENVELOPE / TRANSIENT | Attack · Decay · Repeat · Slope · T Wave · T Vol · T Freq · Volume |
|  | FILTER / VELOCITY | Cutoff · Reso · Flt Type · Flt Drive · Velo Dest · Velo Amt · Velo>Vol · Key Track |
|  | LFO | LFO Rate · LFO Sync · LFO Amt · LFO Wave · LFO Retrg · LFO Phase · LFO Dest · Gain |
| HiHat | OSCILLATOR | Coarse · Fine · Wave · PWM · Volume · Pan · Drive · Decimate |
|  | MOD OSC | 1 Freq · 2 Freq · 1 Gain · 2 Gain · 1 Wave · 2 Wave · Drive · Decimate |
|  | ENVELOPE / TRANSIENT | Attack · Decay · Slope · T Wave · T Vol · T Freq · Volume · Pan |
|  | FILTER / VELOCITY | Cutoff · Reso · Flt Type · Flt Drive · Velo Dest · Velo Amt · Velo>Vol · Key Track |
|  | LFO | LFO Rate · LFO Sync · LFO Amt · LFO Wave · LFO Retrg · LFO Phase · LFO Dest · Gain |
| Dredrum | MIX | 1 Level · 2 Level · 3 Level · 1 Decay · 2 Decay · 3 Decay · Mode · Click |
|  | OSC 1 | 1 Wave · 1 Pitch · 1 Drop · 1 Decay · 1 Level · 1 Track · 1 Octave · 1 Semi |
|  | OSC 2 | 2 Wave · 2 Pitch · 2 Drop · 2 Decay · 2 Level · 2 Track · 2 Octave · 2 Semi |
|  | OSC 3 | 3 Wave · 3 Pitch · 3 Drop · 3 Decay · 3 Level · 3 Track · 3 Octave · 3 Semi |
|  | SWITCHES | Mode · Click · 1 Track · 2 Track · 3 Track · 1 Mute · 2 Mute · 3 Mute |
|  | MIX / OUT | Gain · 1 Level · 2 Level · 3 Level · 1 Mute · 2 Mute · 3 Mute · Mode |
| Plethora | A | A Algo · A X · A Y · A Filter · A Cutoff · A Reso · A Level · A Decay |
|  | A ENV / MIX | A Attack · A Decay · A Level · A Mute · B Level · C Level · Env Sync · Mode |
|  | B | B Algo · B X · B Y · B Filter · B Cutoff · B Reso · B Attack · B Decay |
|  | C | C Source · C Grit · C Filter · C Cutoff · C Reso · C Attack · C Decay · C Level |
|  | MUTES | A Mute · B Mute · C Mute · Gain · Mode · A Level · B Level · C Level |

| Oneiroi | OSC / MIX | Pitch · Detune · Sine · Saw / WT · Looper · Drone · Echo · Ambience |
|  | LOOPER | Speed · Start · Length · SOS · Loop Filt · Record · Clear · Looper |
|  | FILTER / RESO | Cutoff · Reso · Flt Mode · Flt Pos · Res Tune · Res Fdbk · Res Diss · Resonator |
|  | ECHO / AMBIENCE | Density · Repeats · Echo Filt · Echo · Spacetime · Amb Decay · Auto Pan · Ambience |
|  | MOD / OSC | Mod Level · Mod Speed · Mod Type · Octave · Unison · Osc 2 · Filter · Sync |
|  | ENVELOPE | Attack · Decay · Sustain · Release · Drone · Gain · Pitch · Octave |
| Oneiroi FX | INPUT / LOOPER | Input · Looper · Record · Rec Src · Clear · Sync · Echo · Ambience |
|  | LOOPER | Speed · Start · Length · SOS · Loop Filt · Record · Looper · Input |
|  | FILTER / RESO | (as Oneiroi) |
|  | ECHO / AMBIENCE | (as Oneiroi) |
|  | MOD / MIX | Mod Level · Mod Speed · Mod Type · Filter · Resonator · Echo · Ambience · Gain |
| Klang | SOUND | Coarse · Fine · Model · Harmonics · Timbre · Morph · Decay · Colour |
|  | ENV / TUNE | Env > FM · Env > Tmb · Env > Mrp · LPG Mode · Coarse · Fine · Key Track · Gain |
|  | MIX | Output · Gain · Model · Harmonics · Timbre · Morph · Decay · Coarse |
| Klong | RESONATOR | Coarse · Fine · Model · Poly · Structure · Bright · Damping · Position |
|  | TUNE / MIX | Coarse · Fine · Output · Gain · Structure · Bright · Damping · Position |
| Klong FX | RESONATOR | Coarse · Notes · Model · Poly · Structure · Bright · Damping · Position |
|  | TUNE / MIX | Coarse · Fine · Notes · Output · Gain · Structure · Damping · Position |
| Acida | SYNTH | Tune · Cutoff · Resonance · Env Mod · Decay · Accent · Wave · Gain |
|  | WAVE / MIX | Wave · Engine · Acc Vel · Gain · Cutoff · Resonance · Env Mod · Decay |
| Acida FX | DIST / PCF | Dist Amt · Dist Shp · PCF Freq · PCF Reso · PCF Amt · PCF Decay · Dist · PCF |
|  | PCF / COMP | Dist · PCF · PCF Wave · PCF Mode · Comp · Comp Amt · Comp Thr · Gain |
|  | DELAY | Delay · Dly Send · Dly Steps · Dly Mode · Dly Fdbk · Dly Pan · Dist Amt · PCF Freq |
| BL-101 | MOD / VCO | LFO Rate · LFO Wave · VCO Mod · Range · Pulse W · PWM Src · LFO Sync · LFO Fast |
|  | MIXER | Pulse · Saw · Sub · Sub Type · Noise · Noise Typ · Fine · Level |
|  | VCF / VCA | Cutoff · Reso · VCF Env · VCF Mod · Kybd · VCA · Env Trig · Gain |
|  | ENV / LFO | Attack · Decay · Sustain · Release · LFO Sync · LFO Fast · Key Trig · Porta T |
|  | VOICE | Voicing · Porta · Porta T · Transpose · Bend VCO · Bend VCF · Spread · Detune |
|  | CHORD | Chord 2 · Shift 2 · Chord 3 · Shift 3 · Chord 4 · Shift 4 · Voicing · Transpose |
|  | DRAW 1-8, DRAW 9-16 | Draw 1 .. Draw 16 (one step per encoder) |
|  | CHOP | Overtone · Comb · Pulse Msk · Saw Msk · Sub Msk · Noise Msk · Draw · Multiply |
| BL-101 FX | CHORUS / DELAY | Chorus · Dly Level · Dly Time · Dly Fdbk · Dly Sync · Lo-Fi · Rev Level · Rev Type |
|  | REVERB / LO-FI | Rev Level · Rev Time · Rev Type · Pre-Delay · Lo-Fi Amt · Lo-Fi Mix · Lo-Fi · Gain |
| Strings | STRINGS | Register · Shape · Detune · Tone · Blend · Keys · Vibrato · Vib Delay |
|  | WAVE | Bank · Pos X · Morph Y · Octave · LFO Rate · LFO Depth · Env > Pos · Layer Det |
|  | FILTER / BLEND | Flt Mode · Cutoff · Reso · Flt Env · Keytrack · Shift · Blnd Time · Blnd Velo |
|  | AMP / FX | Attack · Decay · Sustain · Release · FX Mode · FX Amount · Reverb · Gain |
|  | VIBRATO / MORE | Vibrato · Vib Depth · Vib Delay · Velocity · FX Slow · FX Fast · Unison · Spread |
|  | MIXER | Strings · Str Level · Wave · Wav Level · Blend · FX Route · FX · Gain |
| Aether | GENERATOR | Algo · Basis · Octave · Fine · Track · Morph · Warp · Span |
|  | PROCESSOR | Fuse · Field · Time · Form · Cell · Seed · Feed · Mix |
|  | SHIMMER | Shimmer · Shm Mix · Shm Pitch · Shm Decay · Shm Tone · Sync · Proc Mode · Gain |
|  | VCA / PLAY | Mode · Level · Attack · Release · Glide · Octave · Track · Fine |
|  | MOD SOURCE | LFO On · Mod Norm · LFO Rate · LFO Wave · LFO Amt · Env Amt · Velocity · AT / Mod |
|  | MOD QUICK | >Morph · >Basis · >Field · >Time · >Form · Shimmer · Mix · Gain |
|  | SHIFT / ATTRACT | Shf On · Shf Clk · Shf Rate · Shf Chaos · Shf Slew · Attr On · Attr Spd · Attr Bal |
|  | WANDER | Wnd On · Wnd Clk · Wnd Rate · Cluster · Jitter · Shf On · Attr On · Gain |
|  | MATRIX 1-2, 3-4 | M1..M4 Src · Dst · Amt · Off |
| Aether FX | PROCESSOR | Proc Mode · Field · Time · Form · Cell · Seed · Feed · Mix |
|  | INPUT / FB | In Gain · Input · Soft Clip · Fuse · Seed · Feed · Sync · Gain |
|  | SHIMMER | Shimmer · Shm Mix · Shm Pitch · Shm Decay · Shm Tone · Field · Mix · Gain |
|  | MOD SOURCE | LFO On · Mod Norm · LFO Rate · LFO Wave · LFO Amt · Env Sens · Soft Clip · Gain |
|  | MOD MATRIX | >Field · >Time · >Form · >Cell · >Feed · Shimmer · Mix · Gain |

On Machinista, Plethora has channel A only (pages A and A ENV, 12 parameters):
B and C stay at Level 0, so they cost no CPU on the Pi.

### Editor

Desktop builds have a NanoVG editor (flat, knob-first, three or four rows per voice).
The LV2 UI is a separate binary, so headless hosts never load it; the Pi build
(`make aarch64`) has no GUI at all.

* Knobs: drag up/down (Shift = fine), mouse wheel steps, double-click resets.
* Selectors: click the arrows to step, click the value for the list, or drag.
* **Presets**: the bar in the header shows the loaded preset (`*` = edited).
  Arrows step through all presets; click the name for the browser
  (categories per voice, tag filter, search, User). **SAVE** stores the
  current sound with a name, category and tags as a small text file in
  `~/.config/maquina/presets/<voice>/` (copy these between machines). A preset
  sets the sound only: Key Track (and Dredrum / Plethora Mode and Mutes) stay as they are.
  The factory presets are also the plugin's host presets/programs. **INIT** resets the
  sound to its defaults (the output gain stays).
* **Preset library** (in the browser). The list is a striped table: name, category and
  tags, a 1-5 star rating, and a pen and bin that show on hover or on the selected row.
  * **Rating**: click a star to rate, the same star again to clear. The **Rated** category
    lists the rated presets, best first.
  * **Pen** edits the name (the file follows), category and tags; the sound stays as saved.
    **Bin** deletes (two clicks; the second, red one confirms).
  * **Factory presets** can be edited and deleted too: editing one saves your copy and
    hides the original, deleting hides it. **RESTORE n FACTORY PRESETS** (bottom right)
    brings them all back. The host's preset/program list keeps the originals.
  * **Categories**: **+ CATEGORY** adds one. Select a category for its pen (rename) and
    **x** (delete, two clicks; its presets move to User). The voice's own categories can be
    renamed and deleted as well; All, User and Rated are fixed.
  * **Tags**: **edit tags** at the end of the tag row: click a tag to rename it, its **x** to
    delete it (removed from every preset), **+ TAG** to add one (32 at most).
  * The SAVE / EDIT dialog has **+ CATEGORY**, **+ TAG** and **edit categories & tags** with
    the same rename / delete (changes apply to the whole library).
  * Files, next to the presets in the voice's preset folder: `categories.txt` and
    `tags.txt` (`#all`, then the list), `ratings.txt` (`factory:<name>` or
    `user:<file>`, then 1-5), `hidden.txt` (hidden factory presets) and `labelmap.txt`
    (`cat`/`tag`, old, new; tab separated: renames and deletions applied to the factory
    presets; your own preset files are rewritten instead). Copy the whole folder between
    machines.
* **Randomize**, the RANDOM panel at the bottom: **RANDOM** rolls a new
  sound, **BACK** returns to the sound before the first roll (any manual edit
  keeps the current one). Groups: OSC (incl. noise / FM / mod oscillators),
  AMP EG, PITCH EG (Kick, Tom, Snare), TRANS, FILTER, LFO, VELO, PAN/RATE,
  DRIVE, VOLUME. Click a group's
  name to lock it; drag the range bar's handles to set the window the values
  are picked from (e.g. FILTER 40-100 % of each knob's range). Selectors
  (waves, types) pick any choice; the filter is never switched off and
  modulation targets are kept. VELO, PAN/RATE, DRIVE and VOLUME start
  locked; Key Track is never randomized. The settings are saved
  with the project. Desktop editor only (not on Machinista yet).
  * *Dredrum groups:* WAVE, PITCH, DECAY (up to 90 %, so no endless drones),
    LEVEL, and TUNE (Track / Octave / Semi, starts locked).
  * *Plethora groups:* ALGO, X / Y, FILTER, ENV, and LEVEL (starts locked).
  * *Per oscillator / channel:* each Dredrum OSC and Plethora channel section
    has **ROLL** (randomize only that one) and **RND ON/OFF** (whether the
    main RANDOM includes it). Mutes and Mode are never randomized.
* Amp / Pitch EG graphs are drawn from the firmware's own time and slope
  curves (real milliseconds). Drag the handles to set attack / decay /
  amount, drag the curve up/down for the slope.
* **BL-101's panel** follows the original's layout in its top row: MODULATOR,
  VCO, SOURCE MIXER, VCF, VCA, ENV, with vertical **sliders** (drag the cap,
  Shift = fine, wheel, double-click resets) and **slide switches** (click a
  position). Below: LFO modes, voicing, chord, control, mix; then the **DRAW**
  editor (paint the 16 bars; the line shows Slope's smoothing) and the
  **CHOP** grid (click / paint cells to edit a mask, which makes it Custom;
  click or scroll a mask's name to step through the firmware's six).
  Randomizer groups: LFO, VCO, MIXER, VCF, ENV; TUNE, VOICE, DRAW, CHOP and
  LEVEL start locked.

### MIDI Bank Select and Program Change

Every plugin (the FX plugins too) loads presets on **Bank Select** (CC 0 MSB, CC 32 LSB) and
**Program Change**: the factory presets and your own from `~/.config/maquina/presets/<voice>/`.

| CC 0 (bank) | presets |
|---|---|
| 0 | Init + the factory presets: the host's program list (program 0 = Init) |
| 1 .. n | the n-th category of the preset browser, in its order: the voice's own categories, then yours (`categories.txt`) |
| n + 1 | User: all your presets |

* **Program** 0-127 = the preset at that place in the bank, in the browser's order (factory presets,
  then yours by name). A bank with more than 128 presets goes on with **CC 32** = 1, 2 ... (CC 0
  resets CC 32 to 0, so senders that only send CC 0 work).
* The browser shows each category's bank number, and **B**ank / **P**rogram of a preset on hover
  (`B7 P12`, `B17/1 P5` = CC 0 17, CC 32 1, PC 5).
* Loading by MIDI changes the sound parameters only (as the browser does); the knobs, the host and
  the preset name in the header follow. The read-only **Program** parameter shows the last program
  loaded.
* **MIDI PC** (On by default, not stored in presets) switches it off, e.g. where the host handles
  Program Change itself.
* The numbers above are the MIDI values (0-127), as hardware sequencers send them. Many hosts
  count from 1 on screen: in Bitwig's **MIDI Program Change** device MSB = CC 0 + 1, LSB = CC 32 + 1
  and Program = PC + 1 (bank 7, program 0 = MSB 8, LSB 1, Program 1). Its **Chain Only** (scoped)
  mode sends only to the devices in its own chain: switch it off, or put the plugin in that chain.
* Senders: Bitwig's **MIDI Program Change** device (bank MSB / LSB + program); in Ableton Live
  the clip's Bank / Program settings or a Max for Live program-change device. VST3 hosts pass
  Program Change through the plugin's program list (128 entries in the VST3 build) and Bank
  Select as CC, so the same numbers work there. New presets and category edits are picked up
  within 2 seconds.

## Building

Requirements: a C/C++ toolchain, GNU make, `python3`, `clang` (x86 builds use
its AST for the Arm-semantics rewrite), and for the tests `lilv` and
`lv2_validate` (lv2 package).

Optional, for Dredrum only:

* `avr-gcc` + `avr-libc`: `make dredrum-flash` rebuilds the firmware's noise
  bytes. The result is committed, so normal builds don't need it.
* `simavr`: `make dredrum-check`, the bit-exact comparison against the
  firmware.

```sh
git submodule update --init --recursive
make            # bin/: Maquina*.lv2 / .clap / .vst3 / JACK apps
make test
make install    # copies to ~/.lv2 ~/.clap ~/.vst3
```

Factory presets live in `<module>/presets/<voice>/*.maquina`, e.g.
`drum02/presets/kick/` (format in `common/Presets.hpp`). After adding or changing one run
`make presets` (validates them, regenerates the compiled table and the
Machinista banks), then `make`. `build/tools/preset_measure <voice> -f file`
renders a preset and prints level, length, pitch and brightness
(Oneiroi: `build/tools/oneiroi_test --measure file.maquina`).

### Raspberry Pi (aarch64)

```sh
make aarch64        # bin-aarch64/: lv2, clap, vst3
make test-aarch64   # runs every test under qemu-aarch64-static
```

No root and no cross-gcc needed: `tools/aarch64/make_sysroot.py` fetches a
Debian bookworm arm64 sysroot (glibc 2.36, the Raspberry Pi OS bookworm base;
checksums verified against the Debian index) and clang + lld build against it.
The binaries need glibc >= 2.34. Copy `bin-aarch64/*.lv2` to `~/.lv2` on the Pi.

### macOS

Universal (Intel + Apple Silicon) CLAP + VST3 for macOS 10.15 or later,
signed ad hoc. Built by GitHub Actions (`.github/workflows/macos.yml`) on
pushes to `macos*` branches, `v*` tags, or `gh workflow run macos.yml`; the
artifacts are a zip (`maquina-macos`) and a disk image (`maquina-macos-dmg`:
the plugins, an `Install Maquina.command` that copies them to
`~/Library/Audio/Plug-Ins` and clears the download quarantine, and the
install notes). On a Mac:

```sh
make macos          # MACOS_PLUGINS (default: all plugins) -> bin-macos/
make macos-test     # CLAP checks for both archs, universal + signed + exports
make macos-dist     # dist/Maquina-macOS-<version>.zip
make macos-dmg      # dist/Maquina-<version>-macOS.dmg, then a test install into a temp HOME
make macos-dmg-each # dist/Maquina-<Plugin>-<version>-macOS.dmg per instrument (+ its FX), each tested
```

Each arch is built on its own (`bin-macos-x86_64/`, `bin-macos-arm64/`) and
`tools/macos/lipo_bundles.sh` merges them. Install to
`~/Library/Audio/Plug-Ins/CLAP` and `VST3`, then clear the download
quarantine: `xattr -dr com.apple.quarantine <bundle>`. User presets live in
`~/Library/Application Support/Maquina/presets/`.

A `v*` tag (e.g. `git tag v0.1.0 && git push origin v0.1.0`) makes the macOS workflow
publish a GitHub release with all disk images, the zip and `SHA256SUMS.txt`
(notes: `tools/macos/release-notes.md` + GitHub's generated changelog).

### Screenshots

`tools/screenshots.sh [plugin...]` retakes the editor screenshots in
`docs/screenshots/` (Linux, Hyprland: `hyprctl`, `grim`, `jq`, ImageMagick; best on
a 2x screen). It starts each standalone from `bin/` with an empty config
directory and a factory preset (`MAQUINA_UI_PRESET=<preset name>`, a test hook of
the editor), captures its window and closes it.

### Zynthian

[Zynthian](https://zynthian.org) hosts LV2 plugins with jalv on a Raspberry Pi 4/5. The
aarch64 LV2 bundles (`make aarch64`) fit it by design; **not yet tested on a Zynthian**:

* Built against Debian 12 (bookworm), so they run on bookworm- and trixie-based zynthianOS.
  The features they need (URID map, options, worker), atom MIDI, audio and control ports
  are all provided by jalv; the plugin state (preset name, randomizer settings) is saved
  in Zynthian snapshots.
* Controller pages: Zynthian pages 4 controls per port group, and the port groups are the
  editor's sections (Oscillator, Amp EG ...). Selectors and switches show as lists and
  toggles. Kick, Tom, Snare, Cymbal, HiHat: 11 pages; Dredrum, Plethora, Oneiroi FX: 10;
  Oneiroi 14; Klang, Klong, Acida, the FX plugins: 3 to 7; **BL-101 24 and LA-50 82
  pages**: those two are best played from presets on a Zynthian.
* Presets: the factory presets are LV2 presets in **banks by category** (808, 909,
  Acoustic ...; `tools/lv2_preset_banks.py` adds the banks after the TTL generator).
* No native editor on the Pi: the aarch64 build has no LV2 UI, so Zynthian's VNC view
  shows nothing; its own controller pages are the interface.
* **Program change / user presets**: Zynthian loads LV2 presets itself on Program Change.
  For your own presets, run `python3 tools/export_user_presets.py` on the desktop (after
  `make tools`) and copy `build/user-presets/lv2/maquina-user-presets.lv2` to
  `zynthian-my-data/presets/lv2/`: one bank per category, as in the plugin. The plugin's own
  [MIDI program change](#midi-bank-select-and-program-change) reads
  `/root/.config/maquina/presets/<voice>/`; set **MIDI PC** to Off if both would react.

Install: copy `bin-aarch64/Maquina*.lv2` to the Zynthian (e.g.
`/zynthian/zynthian-my-plugins/lv2`), then in its web configuration: LV2 > "search for new
plugins and presets", and enable the Maquina plugins.

### Machinista

Controller profiles for [Machinista](https://github.com/photogeen/machinista)
(Maschine controllers on a Pi) are in `machinista/profiles/` - see
`machinista/README.md`.

Factory presets as Machinista banks (one bank per category) are in
`machinista/banks/maquina-<voice>/`; copy each folder to Machinista's
`presets/plugin-banks/`.
The `NN` of `NN-<category>.json` is the MIDI bank (CC 0) of
[MIDI program change](#midi-bank-select-and-program-change).
`tools/export_user_presets.py` writes the factory + user banks of each voice
(`build/user-presets/machinista/`) with the same numbers; copy them over
`presets/plugin-banks/maquina-<voice>/`.

Maquina Plethora's Machinista profile has channel A only, so its banks hold
only the factory presets that use channel A alone.

All 20 plugins—both the 15 instruments and all 5 FX plugins (`Oneiroi FX`, `Klong FX`,
`Acida FX`, `BL-101 FX`, `Aether FX`)—have Machinista profiles in `machinista/profiles/` and
matching category banks in `machinista/banks/maquina-<voice>/`. Tested on a Raspberry Pi 5
running Machinista.

## Layout

One folder per module family, each with the same parts: `engine/` (the port
and its host class), `third_party/` (vendored sources), `plugins/<plugin>/`
(DistrhoPluginInfo.h + Makefile) and `presets/<voice>/` (factory presets,
.maquina text files).

```
drum02/                     Erica Synths LXR-02 firmware: Kick, Tom, Snare, Cymbal, HiHat
  engine/                   LXR shim (fw_shim/), host glue (lxr_host.c), engine build, EngineHost
  third_party/lxr-firmware/ LXR firmware sources, unmodified (GPL-3.0-only + NOTICE.md)
befaco/
  plethora/                 Noise Plethora
    engine/                 VCV Rack compatibility header (compat/), DSP helpers, PlethoraHost
    third_party/noise-plethora/  VCV port, unmodified (GPL-3.0-or-later; teensy/ parts MIT)
  oneiroi/                  Oneiroi + Oneiroi FX
    engine/                 OneiroiCore (Oneiroi.h + hooks), OWL runtime stand-ins (compat/), OneiroiHost
    third_party/oneiroi/    Befaco Oneiroi patch (GPL-3.0-or-later), one marked fix (MAQUINA.md)
    third_party/owlprogram/ OWL library files Oneiroi uses, unmodified (GPL-3.0)
euro-modules/
  dredrum/                  Dredrum
    engine/                 engine ported to portable C (bit-exact), DredrumHost
    third_party/dredrum/    Dredrum firmware (trig + gate), unmodified (GPL-3.0-or-later)
mutable-instruments/        Mutable Instruments (MIT code)
  klang/                    Klang (Plaits): engine/ KlangHost, plugins/klang, presets/klang
  klong/                    Klong + Klong FX (Rings): engine/ KlongHost, plugins/klong(-fx), presets/klong(_fx)
  third_party/eurorack/     Plaits + Rings DSP code and stmlib, unmodified (MIT; MAQUINA.md),
                            built as libklang.a / libklong.a (Makefile, eurorack.mk)
openrb/                     OpenRB-338 (ReBirth RB-338 reimplementation); Makefile builds libacida.a
  acida/                    Acida + Acida FX: engine/ (AcidaDsp: the bit-exact C++ port, AcidaHost),
                            plugins/acida(-fx), presets/acida(_fx)
    third_party/openrb-338/ orb-engine + rbs crates, the Rust reference (GPL-3.0-only; MAQUINA.md)
s1vave/                     S1Vave (FM-1 firmware); Makefile builds libbl101.a
  bl101/                    BL-101 + BL-101 FX: engine/ (Bl101Dsp: the bit-exact C++ port, Bl101Host),
                            plugins/bl101(-fx), presets/bl101(_fx)
    third_party/s1vave/     the firmware's sound engine headers, unmodified (GPL-3.0-only; MAQUINA.md)
lasynth/                    LA synthesis; Makefile builds liblasynth.a
  la50/                     LA-50: engine/ (La50Engine, La50Fx, La50Pcm, D50Sysex, La50Host),
                            plugins/la50, presets/la50
    third_party/dsynkant/   the D-50 patch model (reference, GPL-2.0-or-later; ../MAQUINA.md)
    third_party/munt/       Munt's LA32 wave generator (LGPL-2.1-or-later; one marked setter)
stringmachine/              Strings hybrid string machine; Makefile builds libstrings.a
  strings/                  engine/ (StringsEngine, StringsHost, StringsUnits), plugins/strings, presets/strings
    third_party/string-machine/  jpcima/string-machine DSP subset, unmodified (BSL-1.0; MAQUINA.md)
soundscape/                 Aether & Aether FX (original GPL-3.0 engine); Makefile builds libaether.a
  aether/                   engine/ (AetherEngine, AetherGenerator, AetherProcessor, AetherShimmer, AetherMod, AetherHost),
                            plugins/aether(-fx), presets/aether(_fx)
sequencers/                 MIDI generators
  ritmo/                    Ritmo: engine/ (RitmoEngine: patterns + clocked MIDI + render, header-only;
                            RitmoParams: the parameter table; GridsMap: the Grids drum map;
                            RitmoPages: CLAP pages), plugins/ritmo
elektron/                   Drum, Drum FX, Mono, Mono FX (+ paused single-engine builds); Makefile builds libelektron.a
  engine/                   ElektronHost (multi-track + Smart Auto-Sleep), RomCache, ElektronMachines, ElektronSysex
  plugins/                  4 active plugins (drum, drum-fx, mono, mono-fx) + 9 paused single-engine plugins
  presets/                  Curated kit/rack/FX factory presets across active & paused Elektron plugins
  third_party/gearmulator-md-mm/  trimmed headless gearmulator-md-mm submodule (GPL-3.0-or-later)
common/                     shared by all plugins: DPF plugin, editor, randomizer, presets, resamplers,
                            generated tables, plugin.mk, paths.mk (where everything lives)
tools/                      generators, tests, aarch64 sysroot, dredrum_flash + dredrum_ref (AVR reference),
                            oneiroi_ref (engine fidelity) + oneiroi_test (behaviour, preset measuring),
                            mutable_test (Klang/Klong engine fidelity + behaviour),
                            acida_ref (Rust reference, cargo) + acida_test (Acida bit-exactness + behaviour),
                            bl101_ref (the firmware, unmodified) + bl101_test (BL-101 bit-exactness + behaviour),
                            s1vave_presets.py (the 64 factory sounds -> presets),
                            la50_layout.py + d50_syx.py (D-50 patch format, .syx), la50_presets.py,
                            screenshots.sh (the editor screenshots in docs/screenshots; MAQUINA_UI_PRESET hook),
                            la50_test (LA-50 behaviour + .syx readers),
                            strings_test + strings_bench, aether_test + aether_bench,
                            ritmo_test (ritmo_print: patterns as text; ritmo_host: the LV2 on three clocks;
                            ritmo_export: the groove as notes for clips; check_export.py: export == plugin)
machinista/                 Machinista profiles + layout
dpf/                        DPF submodule
patches/dpf/                local DPF fixes (CLAP latency sync, CLAP remote-controls), applied by `make dpf-patches`
```

## Licence

GPL-3.0-only, like the LXR firmware it is built from (see `LICENSE`, and
`drum02/third_party/lxr-firmware/NOTICE.md` for the firmware's additional terms,
including the trademark terms above). This is a modified version of the LXR
firmware's sound engine, marked as such in every plugin's description.

Other included code, all compatible with GPL-3.0-only:

| Code | Authors | Licence |
|---|---|---|
| `euro-modules/dredrum` (firmware + port) | Jan Cumpelik, 2014 | GPL-3.0-or-later |
| `befaco/plethora/third_party/noise-plethora` (VCV port, algorithms from Befaco's Noise Plethora firmware) | VCV and contributors; Befaco | GPL-3.0-or-later |
| `befaco/plethora/third_party/noise-plethora/src/noise-plethora/teensy` (from the Teensy Audio library) | Paul Stoffregen and others | MIT |
| `befaco/oneiroi/third_party/oneiroi`, `befaco/oneiroi/engine/OneiroiCore.h` | Roberto Noris (Befaco Oneiroi) | GPL-3.0-or-later |
| `befaco/oneiroi/third_party/owlprogram` (OwlProgram LibSource) | Rebel Technology and contributors | GPL-3.0 (`fastlog.c` GPL-2.0-or-later, `fastpow.c` BSD-style) |
| `mutable-instruments/third_party/eurorack` (Plaits, Rings, stmlib) | Émilie Gillet (Mutable Instruments) | MIT |
| `openrb/acida/third_party/openrb-338` (orb-engine, rbs), `openrb/acida/engine/AcidaDsp.*` (port of it) | pingw33n (OpenRB-338) | GPL-3.0-only |
| `lasynth/la50/third_party/munt` (LA32 subset), `lasynth/la50/engine/La50Engine.cpp` (envelopes adapted from it) | Dean Beeler, Jerome Fisher, Sergey V. Mikayev (Munt) | LGPL-2.1-or-later |
| `lasynth/la50/third_party/dsynkant` (patch model, reference) | Nil Geisweiller | GPL-2.0-or-later |
| `s1vave/bl101/third_party/s1vave`, `s1vave/bl101/engine/Bl101Dsp.*` (port of it), BL-101 factory presets | Andrew GG (S1Vave), on zvenson's OberVave | GPL-3.0-only (logo and brand not included) |
| `stringmachine/strings/third_party/string-machine` | Jean Pierre Cimalando (`jpcima/string-machine`) | Boost Software License 1.0 |
| `elektron/third_party/gearmulator-md-mm` | The Usual Suspects (`dsp56300/gearmulator`) & Joel Anders (`joelanders/gearmulator-md-mm`) | GPL-3.0-or-later |
| `sequencers/ritmo/engine/GridsMap.hpp` (the Grids drum map data and its interpolation) | Émilie Gillet (Mutable Instruments Grids) | GPL-3.0-or-later |
| `dpf` | DISTRHO | ISC |

Befaco's own Noise Plethora firmware framework is licensed CC BY-NC-SA and is
**not** used; only the GPL-3.0-or-later algorithm code, through the VCV port,
is. The VCV port's panel graphics (Befaco's) are not included.
See `euro-modules/dredrum/third_party/dredrum/README.md` and
`befaco/plethora/third_party/noise-plethora/README.md`.
