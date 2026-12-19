#!/usr/bin/env python3
"""Build Zynthian (sfizz) SFZ drum kits from the Bitbox Grey_Dr kit folders.
GM drum mapping where the sound type is known; other sounds fill free notes from 60 up.
Usage: make_kits.py SRC_DIR OUT_BANK_DIR"""
import os, re, shutil, sys

src, out = sys.argv[1], sys.argv[2]
# category -> GM notes, in order of use
GM = [
    (r"kick",              [36, 35, 34, 33]),
    (r"snare",             [38, 40]),
    (r"clap",              [39]),
    (r"rim|stick|tick",    [37, 31]),
    (r"closedhh",          [42, 44]),
    (r"openhh",            [46, 32]),
    (r"tom",               [41, 43, 45, 47, 48, 50]),
    (r"ride",              [51]),
    (r"crash",             [49, 57]),
    (r"tambourine",        [54]),
    (r"cowbell",           [56]),
    (r"shaker",            [70, 82]),
    (r"conga",             [63, 64]),
    (r"wooden",            [76, 77]),
]
FREE_FROM = 60
PADS = "--gm" not in sys.argv

def kit_title(d):
    t = re.sub(r"^\d+_", "", d.strip()).replace("_Kit", "").replace(" Kit", "").replace("_", " ").strip()
    t = {"Analoground": "Analoground", "The Fog": "The Fog"}.get(t, t)
    return "Grey " + t

def note_name(n):
    return ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][n % 12] + str(n // 12 - 1)

os.makedirs(out, exist_ok=True)
summary = []
for d in sorted(os.listdir(src)):
    kd = os.path.join(src, d)
    if not os.path.isdir(kd):
        continue
    wavs = sorted(f for f in os.listdir(kd) if f.lower().endswith(".wav") and not f.startswith("."))
    if not wavs:
        continue
    title = kit_title(d)
    used, regions = set(), []
    pending = []
    for w in wavs:
        key = re.sub(r"^\d+_", "", w).lower().replace(" ", "")
        slots = next((s for pat, s in GM if re.search(pat, key)), None)
        note = next((n for n in (slots or []) if n not in used), None)
        if note is None:
            pending.append(w)
        else:
            used.add(note); regions.append((note, w))
    n = FREE_FROM
    for w in pending:
        while n in used or n in (63, 64, 70, 76, 77, 82):
            n += 1
        used.add(n); regions.append((n, w))
    if PADS:  # consecutive pads from C2 in the Bitbox file order
        regions = [(36 + i, w) for i, w in enumerate(wavs)]
    regions.sort()
    sampdir = os.path.join(out, "Samples", title)
    os.makedirs(sampdir, exist_ok=True)
    lines = [f"// {title} - from Bitbox-live/Grey_Dr/{d.strip()}", ("// one sound per pad from C2 (36), Bitbox order" if PADS else "// GM drum map") + "; open hats are choked by closed hats", "",
             "<control>", f"default_path=Samples/{title}/", "", "<global>", "loop_mode=one_shot", "amp_veltrack=80", "ampeg_release=0.05", ""]
    for note, w in regions:
        shutil.copy2(os.path.join(kd, w), os.path.join(sampdir, w))
        name = os.path.splitext(re.sub(r"^\d+_", "", w))[0]
        hat = ""
        if "openhh" in w.lower().replace(" ", ""):
            hat = "group=1 off_by=2 off_mode=fast\n"
        elif "closedhh" in w.lower().replace(" ", ""):
            hat = "group=2\n"
        lines.append(f"// {note_name(note)} {name}\n<region> sample={w}\nkey={note}\n{hat}")
    with open(os.path.join(out, title + ".sfz"), "w") as f:
        f.write("\n".join(lines))
    summary.append((title, [(note_name(nn) + f"({nn})", os.path.splitext(re.sub(r'^\d+_', '', w))[0]) for nn, w in regions]))

for t, r in summary:
    print(f"{t}: " + ", ".join(f"{a} {b}" for a, b in r))
