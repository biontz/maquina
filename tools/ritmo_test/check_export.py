#!/usr/bin/env python3
"""check_export.py TOOLS - ritmo_export (what Capture writes into clips) must give the notes the
LV2 plugin plays: same note, velocity and time (to the sample at 48 kHz, 120 BPM) for several patches.
SPDX-License-Identifier: GPL-3.0-only"""
import json
import subprocess
import sys

tools = sys.argv[1]
PATCHES = [
    [],
    ['swing=62', 't5_density=25', 'energy=60', 'branch=9', 'evolve=45', 't8_density=30'],
    ['mode=1', 'map_x=20', 'map_y=70', 'chaos=50', 'chaos_seed=33', 't1_density=60', 't7_density=40'],
    ['length=7', 'auto_fill=1', 'division=1', 't2_synco=50', 't3_channel=3', 't6_density=10'],
    ['division=4', 't6_role=7', 't6_density=40', 'tom_mode=1', 't5_density=20'],
    ['t2_roll=60', 't3_roll=30', 'roll_hits=4', 'roll_build=1', 'swing=58', 't3_vshape=3', 't3_vlength=5',
     't3_vdepth=70', 't3_humanize=40', 't8_vshape=7', 't8_vdepth=60', 't8_density=40', 'chaos_seed=5'],
    ['roll_place=2', 'auto_fill=1', 't5_density=15', 't5_roll=80', 'roll_hits=2', 'length=12', 'energy=40'],
]
fail = 0
for patch in PATCHES:
    exp = json.loads(subprocess.check_output([f'{tools}/ritmo_export', 'beats=8'] + patch))
    want = sorted((round(n[0] * 500.0, 1), 0x90 | (t['channel'] - 1), n[1], n[2])
                  for t in exp['tracks'] for n in t['notes'])
    out = subprocess.run([f'{tools}/ritmo_host', 'internal', '4.0'] + patch, capture_output=True, text=True, check=True)
    got = []
    for line in out.stdout.splitlines():
        ms, _, st, note, vel = line.split()
        st = int(st, 16)
        if st & 0xF0 == 0x90 and float(ms) < 8 * 500.0 - 0.2:   # the 8 beats rendered
            got.append((round(float(ms), 1), st, int(note), int(vel)))
    got.sort()
    # times: the plugin's are whole samples, printed to 0.1 ms
    ok = len(got) == len(want) and all(abs(a[0] - b[0]) <= 0.11 and a[1:] == b[1:] for a, b in zip(got, want))
    print(f"  export vs plugin {' '.join(patch) or '(defaults)'}: {len(got)} notes  {'ok' if ok else 'FAIL'}")
    if not ok:
        fail = 1
        print('   only plugin:', sorted(set(got) - set(want))[:6])
        print('   only export:', sorted(set(want) - set(got))[:6])
sys.exit(fail)
