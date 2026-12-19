# Maquina ASR (Ensoniq ASR-10)

Hardware-level Ensoniq ASR-10 sampler, Transwave synthesizer, and ES5510 (DP/4) effects workstation plugin for desktop DAWs (CLAP / VST3 / LV2 / JACK) and Raspberry Pi 5 / Zynthian (`aarch64` headless LV2).

---

## 1. Where Everything Lives

### Plugin Binaries (Installed Locally)
| Format | Path | Channels |
|---|---|---|
| CLAP | `~/.clap/MaquinaASR.clap` | 2-in / 8-out (`Main`, `AUX 1–3`) + UI |
| VST3 | `~/.vst3/MaquinaASR.vst3/` | 2-in / 8-out (`Main`, `AUX 1–3`) + UI |
| LV2 (x86_64) | `~/.lv2/MaquinaASR.lv2/` | 2-in / 2-out stereo-folded + UI + `zynthpush.json` |
| Build outputs (`x86_64`) | `/home/biont/Work/drum02/bin/MaquinaASR.{clap,vst3,lv2}` + `MaquinaASR` (JACK) | — |
| Build outputs (`aarch64` Pi) | `/home/biont/Work/drum02/bin-aarch64/MaquinaASR.{lv2,clap,vst3}` | Headless (`MAQUINA_NO_UI=1`) |

### ROMs & OS 3.53 Boot Disk (User-Supplied, Never Committed to Git)
- **Original archive & extracted files on external drive:**
  - `/run/media/biont/Workspace/Music/Rom Firmware Synths/Ensoniq ASR-10 (v1.5b) Firmware [verified checksums]/asr-648c-lo-1.5b.bin`
  - `/run/media/biont/Workspace/Music/Rom Firmware Synths/Ensoniq ASR-10 (v1.5b) Firmware [verified checksums]/asr-65e0-hi-1.5b.bin`
  - `/run/media/biont/Workspace/Music/Rom Firmware Synths/Ensoniq ASR-10 (v1.5b) Firmware [verified checksums]/os353.img` *(extracted from `asr353os.sit`)*
- **Plugin ROM lookup folder (symlinks to the 3 files above):**
  - `~/.local/share/maquina/roms/` *(override with `MAQUINA_ROM_DIR`)*
- **Instant-boot snapshot cache (auto-generated on first boot):**
  - `~/.cache/maquina/ensoniq/asr10_booted_v1_x86_64.state`
  - `~/.cache/maquina/ensoniq/asr10_booted_v1_aarch64.state`

### Transwave Sound Library (20 Click-Free Seamless-Looping Pads)
- **Documents folder (default folder opened by `LOAD DISK / EFE`):**
  - `/home/biont/Documents/Maquina_ASR_Transwaves/Maquina_Hypnotic_Transwaves.img` — 800 KB floppy (10 hypnotic techno pads)
  - `/home/biont/Documents/Maquina_ASR_Transwaves/Maquina_FlowState_Transwaves.img` — 800 KB floppy (10 yoga/meditation ambient pads)
  - `/home/biont/Documents/Maquina_ASR_Transwaves/efe/` — 20 standalone `.efe` instrument files
- **Plugin data directory (auto-mounted at startup):**
  - `~/.local/share/maquina/asr10/scsi/HD0.img` — 8 MB SCSI hard disk with all 20 instruments (auto-mounted on **SCSI ID 0**)
  - `~/.local/share/maquina/asr10/floppies/` — floppy images
  - `~/.local/share/maquina/asr10/efe/` — standalone `.efe` files

### Source Code
- Plugin & UI: `/home/biont/Work/drum02/ensoniq/plugins/asr/` (`Plugin.cpp`, `UI.cpp`, `Engine.cpp`, `AsrParams.hpp`, `DistrhoPluginInfo.h`, `zynthpush.json`)
- Host wrapper (ROM discovery, cached boot, Auto-Sleep, state): `/home/biont/Work/drum02/ensoniq/engine/` (`EnsoniqHost.hpp`, `EnsoniqHost.cpp`)
- Headless emulator core: `/home/biont/Work/drum02/ensoniq/third_party/asr10/`
- Transwave generator script: `/home/biont/Work/drum02/ensoniq/tools/gen_transwaves.py`

---

## 2. How to Load Sounds

### From a Floppy (`.img` / `.ede` / `.eda` / `.hfe`) or Single Instrument (`.efe` / `.efa`)
1. Click **`LOAD DISK / EFE`** in the top bar (opens `/home/biont/Documents/Maquina_ASR_Transwaves/`).
2. Choose either:
   - a bank floppy (`Maquina_FlowState_Transwaves.img` or `Maquina_Hypnotic_Transwaves.img`), **or**
   - any individual `.efe` file inside `efe/`.
3. The plugin automatically scans the disk and shows the first instrument on the VFD (e.g. `FILE 1  BREATH CHOIR`; press **DOWN** for `FILE 0  SINGING BOWL`).
   - *(If the VFD ever shows something else, click **LOAD** → **INST** in the `SYSTEM / MODE` row.)*
4. Use **UP / DOWN** to browse the instruments on the disk (`FILE 0` .. `FILE 9`).
5. Click **`ENTER / YES`** (bottom-right) → the VFD asks **`PICK INSTRUMENT BUTTON`**.
6. Click any **Track `1`–`8`** button under `INSTRUMENTS / TRACKS`.
   - The instrument loads into that track, lights its **red** (loaded) and **yellow** (selected) LEDs, and switches the VFD to `<NAME> VOLUME=99`.
   - Play MIDI notes immediately!

### From SCSI Hard Disk (`HD0.img` — All 20 Transwaves Pre-Mounted)
1. Click **CMD** → **SYS/MIDI**, or click **LOAD** → **CMD** → select **CHANGE STORAGE DEVICE** → use **UP / DOWN** to switch from `FLOPPY` to **`SCSI0`** → **ENTER / YES**.
2. Click **LOAD** → **INST** → browse all 20 instruments with **UP / DOWN** → **ENTER / YES** → **Track `1`–`8`**.

---

## 3. How to Play, Layer & Sculpt Sounds

### Layering / Stacking Multiple Tracks (Playing 2–8 Sounds at Once)
1. Load instruments onto two or more tracks (e.g. Track `1` and Track `2`).
2. Single-click **Track `1`** so you are in Play mode (`<NAME> VOLUME=99`, yellow LED solid ON — **not** in `LOAD` mode).
3. **Double-click Track `2`** quickly (within ~0.35 s).
   - Track `1`'s yellow LED stays **solid ON** and Track `2`'s yellow LED **blinks** — both now play together on MIDI Channel 1.
   - Double-click **Tracks `3`–`8`** to stack more layers.
   - While stacked, **UP / DOWN** or the **DATA** fader adjusts the blinking track's volume.
   - Single-click any track button to un-stack back to a single sound.

### Playing the Transwaves
- **Mod Wheel (CC1):** smoothly morphs across all 112 click-free Transwave frames.
- **Patch Select `L` / `R`** (bottom-left): switches between 4 layer combinations live:
  - **`OO`** — Stereo Transwave pair (Layers 1 + 2, LFO + Mod Wheel morphing)
  - **`XO`** — Adds detuned stereo shimmer layer
  - **`OX`** — Adds sub-octave / fifth harmonic layer
  - **`XX`** — Full 4-layer lush wide pad

### Editing Filter, Envelopes, LFO, Pitch, Amp & Wave
> Always press **`EDIT`** first! Pressing keypad `1–9` in Play mode recalls Performance Presets (`PRESET NOT DEFINED`).

1. Click **`EDIT`** (in `SYSTEM / MODE`) → VFD shows `<NAME> LYR=1  WS=ALL`.
   - *(Optional: while on this page, use **UP / DOWN** to switch layers `LYR=1..4` — e.g. `LYR=1` = Left, `LYR=2` = Right.)*
2. Click any button under **`EDIT PAGES`**:
   - **`FILTER` (`5`)**:
     - Page 1: `MODE F1=3/LP F2=1/HP`
     - Click **`RIGHT (>)`**: **`CUTOFF F1=... F2=...`** → drag **DATA** fader or click **UP / DOWN** to sweep Lowpass (`F1`), press **`RIGHT (>)`** again for Highpass (`F2`).
     - Keep pressing **`RIGHT (>)`** for `ENV2 AMT`, `KBD AMT`, and `MOD SRC / AMT`.
   - **`ENV 1` (`1`)** = Pitch envelope, **`ENV 2` (`2`)** = Filter envelope, **`ENV 3` (`3`)** = Amp envelope (Attack / Decay / Sustain / Release).
   - **`LFO` (`7`)** = LFO speed, depth, waveshape (sweeps the Transwave).
   - **`WAVE` (`8`)** = Transwave start position & modulation source/depth.
   - **`PITCH` (`4`)** / **`AMP` (`6`)** / **`LAYER` (`9`)** = tuning, volume, pan, glide, layer routing.
   - **`TRACK` (`0`)** = per-track Mix, Pan, Output bus, and Multi-In MIDI channel.
3. Right-click **UP** or **DOWN** to press both together (ASR-10 mid-value jump).

### Built-in ES5510 (DP/4) Studio Effects (~50 ROM Algorithms)
No external FX disk files are required — all ROM effects are built into OS 3.53:

1. Click **`EDIT`**, then click **`FX SEL` (`#`)** (bottom-right of `EDIT PAGES`).
2. Use **UP / DOWN** or the **DATA** fader to scroll through **`ROM-01` .. `ROM-50`** (`HALL REVERB`, `44KHZ REVERB`, `ROOM REVERB`, `DUAL DELAYS`, choruses, phasers, flangers, multi-FX). Effects load live as you scroll.
3. Click **`FX EDIT`** (rightmost button in `SYSTEM / MODE`):
   - First page: **`VAR=1 ...`** (factory variations — browse with **UP / DOWN**).
   - Press **`RIGHT (>)`** to edit every parameter (mix, decay, feedback, modulation) with **UP / DOWN** or **DATA**.
4. Ensure the header button shows **`FX: ON`** (click to toggle bypass).

### Audio Routing & Project Saving
- **Header `OUT: MAIN` / `OUT: SPLIT`:** folds AUX 1–3 into Main L/R (`MAIN`), or routes them to separate CLAP/VST3 output buses (`AUX 1`, `AUX 2`, `AUX 3`) for DAW multi-out mixing.
- **Sampling Input:** route audio into the `Sampling In` stereo input bus, adjust **`INPUT GAIN`** (`+0.0 dB` default, double-click/right-click to reset), and use **`SAMPLE` (`*`)**.
- **Auto-Sleep:** when silent and idle for > 2 seconds, the header pill changes from `OS 3.53` to `SLEEP` (zero CPU); any MIDI note, button click, or audio input wakes it instantly.
- **DAW Project Save:** Bitwig/DAW projects automatically persist the full compressed ASR-10 RAM state (loaded instruments, edits, layers, FX, floppy path).

---

## 4. Transwave Patch List

### Bank 1 — `Maquina_Hypnotic_Transwaves.img` (Hypnotic Techno & Dub)
| File # | ASR-10 Name | Standalone `.efe` |
|---|---|---|
| `FILE 0` | `HYPNO DUB` | `01_Hypno_Dub.efe` |
| `FILE 1` | `RESONANT SWP` | `02_Resonant_Swp.efe` |
| `FILE 2` | `DARK PULSE` | `03_Dark_Pulse.efe` |
| `FILE 3` | `SUB MERGE` | `04_Sub_Merge.efe` |
| `FILE 4` | `ACID MIST` | `05_Acid_Mist.efe` |
| `FILE 5` | `DUB CHORD` | `06_Dub_Chord.efe` |
| `FILE 6` | `METAL DRIFT` | `07_Metal_Drift.efe` |
| `FILE 7` | `VORTEX PHS` | `08_Vortex_Phase.efe` |
| `FILE 8` | `TAPE SWARM` | `09_Tape_Swarm.efe` |
| `FILE 9` | `VOID ENGINE` | `10_Void_Engine.efe` |

### Bank 2 — `Maquina_FlowState_Transwaves.img` (Ambient, Yoga & Meditation)
| File # | ASR-10 Name | Standalone `.efe` |
|---|---|---|
| `FILE 0` | `SINGING BOWL` | `11_Singing_Bowl.efe` |
| `FILE 1` | `BREATH CHOIR` | `12_Breath_Choir.efe` |
| `FILE 2` | `PRANA DRONE` | `13_Prana_Drone.efe` |
| `FILE 3` | `LOTUS GLASS` | `14_Lotus_Glass.efe` |
| `FILE 4` | `SOLAR WARMTH` | `15_Solar_Warmth.efe` |
| `FILE 5` | `OCEAN BREATH` | `16_Ocean_Breath.efe` |
| `FILE 6` | `AETHER BELL` | `17_Aether_Bell.efe` |
| `FILE 7` | `SHAKTI VOWEL` | `18_Shakti_Vowel.efe` |
| `FILE 8` | `COSMIC STILL` | `19_Cosmic_Still.efe` |
| `FILE 9` | `ZEN HORIZON` | `20_Zen_Horizon.efe` |

---

## 5. Keyboard Shortcuts (When Plugin Window Has Focus)
- **`1`–`8`**: Tracks 1–8
- **`L`**: Load · **`E`**: Edit · **`C`**: Command · **`G`**: Inst · **`H`**: Seq/Song · **`J`**: Sys/MIDI · **`K`**: FX Edit
- **Arrow keys**: Up / Down / Left / Right · **`Enter`**: Enter/Yes · **`Esc`**: Cancel/No
- **`Space`**: Play · **`S`**: Stop · **`R`**: Record · **`N` / `M`**: Audio A / Audio B

---

## 6. Building & Raspberry Pi 5 / Zynthian

From `/home/biont/Work/drum02`:
```bash
# Desktop x86_64 (CLAP, VST3, LV2, JACK)
make ensoniq-plugins

# Raspberry Pi 5 aarch64 (headless LV2/CLAP/VST3)
make ensoniq-aarch64

# Regenerate all 20 Transwave .efe files, floppies, and SCSI HD0.img
make ensoniq-transwaves
```

**Raspberry Pi / Zynthian paths:**
- LV2 bundle: `/zynthian/zynthian-plugins/lv2/MaquinaASR.lv2/` (copied from `bin-aarch64/MaquinaASR.lv2/`, includes `zynthpush.json` 3-page Push 2 layout)
- ROMs + `os353.img`: `/zynthian/zynthian-my-data/files/Roms/maquina/` (or `/zynthian/zynthian-my-data/files/Samples/asr10/roms/`)
- SCSI `HD0.img`: `/zynthian/zynthian-my-data/files/Samples/asr10/scsi/HD0.img`
