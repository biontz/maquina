# Sample kits for Zynthian (sfizz)

Scripts that turn Bitbox sample folders into SFZ instruments for Zynthian's sfizz engine.
A bank is a folder in `/zynthian/zynthian-my-data/soundfonts/sfz/`; each `.sfz` in it is one instrument,
its samples sit in a `Samples/` subfolder.

| Script | Input | Output |
|---|---|---|
| `make_kits.py SRC OUT` | a folder of kit folders (e.g. `Bitbox-live/Grey_Dr`) | one kit per folder, one sound per pad from C2 (36) in file order; `--gm` for a General MIDI drum map |
| `make_echo_kits.py SRC OUT PREFIX` | a library sorted by type with kit names in the file names (`Bitbox-live/Lunar_Echo`) | one kit per name from `Loops/Construction`, pads from C2: kicks, snares, rims, claps, hats, toms, cymbals, percussion, effects |
| `make_oneshots.py ONE_SHOTS_DIR HZ_TSV OUT` | `Lunar_Echo/One Shots` | one keyboard instrument per sample (root from the file name, octave from the measured pitch) in Lunar Bass/Leads/Synths/Chords, and Sound Effects as Lunar FX pad sets |

Open hats are choked by closed hats in the drum kits.

## Pitch measuring

`wavpitch` prints `<yin Hz> <lowest spectral peak Hz> <file>` per WAV; it uses the CV Voice calibration detector.

    g++ -O2 -std=c++17 -I../../cvtools/common wavpitch.cpp -o /tmp/wavpitch
    cd ".../Lunar_Echo/One Shots" && /tmp/wavpitch Bass/*.wav Synth*/*.wav Chord/*.wav > hz.tsv

`lunar-echo-oneshots-hz.tsv` is the measurement used for the installed Lunar banks.

## Install on the Zynthian

    tar cf - "Bank Name" | ssh root@zynthian.local 'cd /zynthian/zynthian-my-data/soundfonts/sfz && tar xf - --no-same-owner'

Run the Python scripts with `python3 -I`. Output folders go wherever OUT points; keep them out of the repo.
