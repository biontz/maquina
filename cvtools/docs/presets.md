# CV Tools presets

CV Voice, CV Clock and CV Macro have a preset bar in the editor's header, as
the synths: `[<] [ name * v ] [>] [SAVE] [INIT]`.

- **< >**: previous / next preset.
- **The name**: opens the list. Click a preset to load it; the pen renames it
  (type, Enter saves, Esc cancels); the x deletes it (click twice). `*` after
  the name: changed since loading.
- **SAVE**: type a name (or click a preset to take its name), Enter or SAVE.
  A preset of the same name is replaced.
- **INIT**: every preset setting back to its default.

When a project is opened, the bar shows the preset whose settings match.

## What a preset holds

Settings only. Never the output sockets, so loading a preset never moves a
track to other jacks or clashes with another track. Also left out:

| Plugin | Left out besides the sockets |
|---|---|
| CV Voice | MIDI channel, Root Note, tuning (Tuning, Scale Trim, Offset, Profile, Profile Tune), Calibrate - see calibration.md |
| CV Clock | Run |
| CV Macro | - |

ES Out has no presets: all its settings are hardware setup or test signals.

## Files

One text file per preset, in the synths' format (`common/Presets.hpp`), in
`~/.config/maquina/presets/cv-voice/` (`cv-clock`, `cv-macro`):

```
# Maquina preset
voice = cv-voice
name = Slow Pad
env1_attack = 850
glide_time = 120
```

Settings not in the file load their default. Code: `common/CvPresets.hpp`,
the bar and list in `ui/CvEditor.hpp`, tests in `tests/test_presets.cpp`.

Hosts without the editor (Zynthian, Machinista) use their own presets or
snapshots (LV2 state).
