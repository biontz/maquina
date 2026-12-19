#!/usr/bin/env python3
"""Lunar_Echo One Shots -> sfizz instruments. One instrument per sample, played across the keyboard,
root note from the file name, octave from the measured pitch (hz.tsv from wavpitch). Sound Effects -> pad sets.
Usage: make_oneshots.py ONE_SHOTS_DIR HZ_TSV OUT_ROOT"""
import math, os, re, shutil, sys
src, tsv, out = sys.argv[1:4]
P = "C C# D D# E F F# G G# A A# B".split()
def nn(n): return P[n % 12] + str(n // 12 - 1)
def midi(h): return 69 + 12 * math.log2(h / 440)
meas = {}
for line in open(tsv):
    hz, low, f = line.rstrip("\n").split("\t", 2)
    meas[os.path.basename(f)] = (float(hz), float(low))

BANKS = [("Lunar Bass", ["Bass"], 0.15), ("Lunar Leads", ["Synth Lead"], 0.2),
         ("Lunar Synths", ["Synth Misc", "Synth Pad"], 0.5), ("Lunar Chords", ["Chord"], 0.6)]
report = []
for bank, dirs, rel in BANKS:
    bd = os.path.join(out, bank); sd = os.path.join(bd, "Samples"); os.makedirs(sd, exist_ok=True)
    for d in dirs:
        for f in sorted(x for x in os.listdir(os.path.join(src, d)) if x.lower().endswith(".wav") and not x.startswith(".")):
            m = re.match(r"\S+ ([A-G]#?)(?:min|maj|m|M)?[0-9#b]*(?: |\.|$)", f)
            root = P.index(m.group(1)) if m else None
            hz, low = meas.get(f, (0, 0))
            ref, how = None, "default"
            if root is not None and hz > 0 and round(midi(hz)) % 12 == root and "Chord" not in d:
                ref, how = midi(hz), "pitch"
            elif low > 0:
                ref, how = midi(low), "spectrum"
            if root is None:
                key, how = 60, "no root in name, plays as recorded on C4"
            elif ref is None:
                key = 48 + root
            else:
                key = min((o * 12 + root for o in range(1, 10)), key=lambda k: abs(k - ref))
            shutil.copy2(os.path.join(src, d, f), os.path.join(sd, f))
            name = os.path.splitext(f)[0]
            lo, hi = max(0, key - 36), min(127, key + 36)
            sfz = (f"// {name} - Lunar_Echo/One Shots/{d}; original pitch on {nn(key)} ({how})\n\n"
                   f"<control>\ndefault_path=Samples/\n\n<global>\nloop_mode=no_loop\namp_veltrack=70\n"
                   f"ampeg_attack=0.002\nampeg_release={rel}\n\n"
                   f"<region> sample={f}\nlokey={lo} hikey={hi} pitch_keycenter={key}\n")
            open(os.path.join(bd, name + ".sfz"), "w").write(sfz)
            report.append(f"{bank:13} {nn(key):4} {how:9} {name}")

# Sound effects: pad sets, one sound per pad from C2, about the same size each
fx = sorted((x for x in os.listdir(os.path.join(src, "Sound Effects")) if x.lower().endswith(".wav") and not x.startswith(".")), key=lambda s: [int(c) if c.isdigit() else c.lower() for c in re.split(r"(\d+)", s)])
nsets = math.ceil(len(fx) / 16); per = math.ceil(len(fx) / nsets)
bd = os.path.join(out, "Lunar FX"); sd = os.path.join(bd, "Samples"); os.makedirs(sd, exist_ok=True)
for s in range(nsets):
    part = fx[s * per:(s + 1) * per]
    L = [f"// Lunar FX {s+1} - Lunar_Echo/One Shots/Sound Effects, one sound per pad from C2 (36)", "",
         "<control>", "default_path=Samples/", "", "<global>", "loop_mode=one_shot", "amp_veltrack=70", ""]
    for i, f in enumerate(part):
        shutil.copy2(os.path.join(src, "Sound Effects", f), os.path.join(sd, f))
        L.append(f"// {nn(36+i)} {os.path.splitext(f)[0]}\n<region> sample={f}\nkey={36+i}\n")
    open(os.path.join(bd, f"Lunar FX {s+1}.sfz"), "w").write("\n".join(L))
    report.append(f"Lunar FX      {len(part)} pads: {os.path.splitext(part[0])[0]} .. {os.path.splitext(part[-1])[0]}")
print("\n".join(report))
