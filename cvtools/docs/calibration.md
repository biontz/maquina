# CV Voice pitch calibration

Why: a VCO's pitch input, the socket driving it (ES-3 or ESX-8CV) and its
voltage scale never agree exactly. The ES-3's full scale is not documented (the
code assumes 10 V), so the same note can land octaves apart on an ES-3 socket and
an ESX-8CV socket. Calibration makes a note sound the same on any socket.

## Tuning modes (CV Voice, parameter **Tuning**)

| Mode | Pitch volts | Settings |
|---|---|---|
| **Default** | `n / 12` (1 V/oct, `n` = semitones from Root Note, incl. transpose, fine, bend) | none; the socket's `cal` line in `maquina-cv.conf` still applies |
| **Manual** | `n / 12 * (1200 + trim) / 1200 + offset / 1200` | **Scale Trim** (cents per octave, +-100), **Offset** (cents, +-1200); saved with the project / preset |
| **VCO** | `n / 12 * vpo + tune` | **Profile** (slot 1-16), **Profile Tune** (on: 0 V plays Root Note's pitch) |

VCO mode, profile with `vpo` volts per octave and `f0` Hz at 0 V:
`tune = vpo * log2(f(Root Note) / f0)` when Profile Tune is on, else 0;
`f(note) = 440 * 2^((note - 69) / 12)` (C3 = note 48 = 130.81 Hz).
An empty slot falls back to Default.

The socket's own `cal` line (ES Out, `maquina-cv.conf`) turns these volts into
samples / DAC codes underneath, in every mode.

## VCO profiles

File `maquina-cv-vco.conf` next to `maquina-cv.conf` (on Zynthian
`/zynthian/config/`, else `~/.config/`), shared by all CV Voice instances and
reloaded when it changes (polled every 500 ms):

    # Maquina CV Tools VCO profiles
    vco 1 = 1.0123 131.2        # volts per octave, Hz at 0 V
    vco 1 name = Mother-32
    vco 1 socket = ES-3 1       # where it was measured

Slots are numbered because hosts cannot change a menu at run time (Zynthian and
Machinista show 1-16, the editor shows the names). Names are edited in the file
for now.

**Option (a), chosen:** a profile measures the whole chain (socket + VCO), so it
records its socket. Used on another socket it still applies, and the readout
**Profile State** (and the editor) says "other socket": the difference between
the two sockets' scales is then in the result. Option (b), later: calibrate the
sockets themselves first (one known reference), so profiles hold only the VCO.

### Managing profiles (CV Voice editor, TUNE tab)

The TUNE tab has a profile bar: `Profile [<] [ 1 Mother-32 v ] [>] [SAVE]`.

- **< >**: previous / next used slot (sets Tuning to VCO).
- **The name**: opens the profile list (16 slots: name, V/oct, Hz at 0 V,
  socket). Click a slot to load it; the pen renames it (type, Enter saves, Esc
  cancels); the x clears it (click twice).
- **SAVE**: the list in save mode: click a slot to store the current tuning
  there (Default = 1 V/oct, Manual = its trims, VCO = a copy of the current
  profile), with Pitch Out as its socket; then name it. A used slot needs a
  second click.

There is one profile file for the computer, so every CV Voice on every track
sees the same list; each reloads it within half a second of a change.
Headless hosts (Zynthian, Machinista): select the slot with **Profile**; names
come from the file. Parameter presets (presets.md) never include tuning.

## Auto-calibration (phase 2)

As Ableton's CV Instrument: the VCO's audio comes back on CV Voice's **sidechain
input** (an audio interface input), **Calibrate** sweeps the pitch socket over
5 voltages (-1, 0, 1, 2, 3 V), detects the frequency at each, fits `log2(Hz) = a * V + b` by
least squares and writes the selected slot (`vpo = 1/a`, `f0 = 2^b`, socket).
All of it runs inside the plugin, so every host works the same:

| Host | VCO return | Start | Progress |
|---|---|---|---|
| Bitwig / Ableton | the device's sidechain input | Calibrate in the editor | editor view |
| Machinista | plugin sidechain source **EXT STEREO** (interface input) | Calibrate on the TUNE page (Push / Maschine) | heard: the sweep, then root-fifth-octave (done) or one low note (failed) |
| Zynthian | JACK: interface capture -> CV Voice sidechain ports (chain audio-in routing, or `jack_connect`) - chain routing for an instrument chain still to be tried | Calibrate on the TUNE screen | heard, as Machinista |

The sidechain inputs are marked `lv2:isSideChain`: Machinista only treats a
plugin without main audio inputs as an instrument. LV2 audio ports come before
the controls, so adding them renumbers CV Voice's control ports: Zynthian
snapshots and LV2 state use symbols; the Machinista profile is regenerated
from the TTL (`tools/gen_cv_pages.py`).

### How a run goes

Switch **Calibrate** on (RUN): the Profile slot and the Pitch Out socket are
fixed at that moment. For each voltage CV Voice holds the gate open, waits
300 ms (VCO, output and input latency), records 400 ms of the sidechain (L+R
mixed) and holds the voltage while the background thread detects the pitch
(YIN on 9 windows, median, then refined over many periods: well under a cent
from 20 Hz to 5 kHz on sine, saw, square, narrow pulse). About 4.5 s in all.
Then:

- **Done**: the slot is written (`maquina-cv-vco.conf`, name `VCO N` if it had
  none, socket), every CV Voice reloads it, and it plays root - fifth - octave
  with the new tuning.
- **No signal** (sidechain under about -50 dBFS on 3 or more steps), **Unstable**
  (no steady pitch, or a step more than 20 cents off the line), **Out of
  range** (falling pitch, or outside 0.5 - 2 V/oct): nothing is written, one
  low note.

Switch Calibrate off again afterwards (or during a run, to cancel). It is a
switch, not a trigger, because only LV2 resets triggers in DPF. Readouts:
**Calibration** (state), **Calibration Step**, **Calibration Hz**; the editor's
TUNE tab shows them as text. Tuning mode does not matter during the run (the
socket gets plain volts); select VCO and the slot afterwards to use it.

Code: `common/CvPitchDetect.hpp`, `common/CvCalibration.hpp`, tests in
`tests/test_calibration.cpp` (detector, fit, whole runs against a simulated
VCO with scale error, latency and noise at 44.1/48/96 kHz).

## Status

- [x] Phase 1: Tuning modes, Manual trims, VCO profile slots (file, reload,
      socket check), TUNE page / port group, editor tab
- [x] Phase 2: sidechain input, Calibrate sweep, pitch detection, fit, profile write,
      audible result, editor progress view (checked end to end through the LV2
      plugin with a simulated VCO; still to try with the real rack per host)
- [ ] Later: per-octave table (VCOs that bend at the ends), option (b), names in the editor
