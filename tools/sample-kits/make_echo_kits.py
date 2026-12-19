#!/usr/bin/env python3
"""Regroup Lunar_Echo one-shots (sorted by type) into one SFZ kit per name, one sound per pad from C2.
Usage: make_echo_kits.py LUNAR_ECHO_DIR OUT_BANK_DIR PREFIX"""
import os, re, shutil, sys
src, out, prefix = sys.argv[1], sys.argv[2], sys.argv[3]
ORDER = ["Kick", "Snare", "Rim", "Clap", "ClosedHH", "OpenHH", "Shaker", "Tamb", "LowTom", "MidLowTom", "Tom", "MidTom",
         "HiTom", "Ride", "Cymbal", "Crash", "Cowbell", "CowBell", "Clave", "Agogo", "Click", "Perc", "Zap", "Bleep", "Noise", "SFX"]
names = sorted(n for n in os.listdir(os.path.join(src, "Loops/Construction")) if not n.startswith("."))
dirs = [os.path.join(src, "Drums", d) for d in sorted(os.listdir(os.path.join(src, "Drums"))) if not d.startswith(".")]
dirs.append(os.path.join(src, "One Shots/Sound Effects"))
files = [(d, f) for d in dirs for f in sorted(os.listdir(d)) if f.lower().endswith(".wav") and not f.startswith(".")]
def nn(n): return ["C","C#","D","D#","E","F","F#","G","G#","A","A#","B"][n % 12] + str(n // 12 - 1)
def rank(f):
    t = f.split()[0]
    nat = [int(x) if x.isdigit() else x for x in re.split(r"(\d+)", f.lower())]
    return (ORDER.index(t) if t in ORDER else len(ORDER), nat)
os.makedirs(out, exist_ok=True)
for name in names:
    tok = name.replace(" ", "")
    kit = [(d, f) for d, f in files if re.search(r"\b" + re.escape(tok) + r"\b", f)]
    if not kit:
        continue
    kit.sort(key=lambda x: rank(x[1]))
    if len(kit) > 16:
        sys.exit(f"{name}: {len(kit)} sounds, more than 16 pads")
    title = f"{prefix} {name}"
    sd = os.path.join(out, "Samples", title); os.makedirs(sd, exist_ok=True)
    L = [f"// {title} - regrouped from Bitbox-live/Lunar_Echo (Drums + Sound Effects)",
         "// one sound per pad from C2 (36): kicks, snares, rims, claps, hats, toms, cymbals, percussion, effects; open hats are choked by closed hats",
         "", "<control>", f"default_path=Samples/{title}/", "", "<global>", "loop_mode=one_shot", "amp_veltrack=80", "ampeg_release=0.05", ""]
    for i, (d, f) in enumerate(kit):
        shutil.copy2(os.path.join(d, f), os.path.join(sd, f))
        t = f.split()[0]
        hat = "group=1 off_by=2 off_mode=fast\n" if t == "OpenHH" else "group=2\n" if t == "ClosedHH" else ""
        L.append(f"// {nn(36+i)} {os.path.splitext(f)[0]}\n<region> sample={f}\nkey={36+i}\n{hat}")
    open(os.path.join(out, title + ".sfz"), "w").write("\n".join(L))
    print(f"{name} ({len(kit)}): " + ", ".join(os.path.splitext(f)[0].replace(" " + tok, "") for _, f in kit))
