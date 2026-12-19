#!/bin/sh
# test_plugins.sh - end-to-end tests of the built LV2 bundles.
#
#  1. engine: single-voice path == firmware mixer, instance isolation (render_ref)
#  2. per plugin, at the engine rate (44140 Hz): the plugin output must equal
#     the firmware engine's output sample for sample (notes aligned to blocks)
#  3. per plugin: two instances interleaved in one process do not interact
#  4. per plugin at 44.1/48/96 kHz: renders, finite, not silent
#
# Env: TOOLS (default build/tools), BIN (default bin), QEMU (runner prefix,
# e.g. "qemu-aarch64-static -L sysroot" for the cross build).
# SPDX-License-Identifier: GPL-3.0-only
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
TOOLS=${TOOLS:-build/tools}
BIN=${BIN:-bin}
OUT=build/test-out/$(basename "$BIN")
mkdir -p "$OUT" "build/lv2path-$(basename "$BIN")"
for b in "$BIN"/*.lv2; do ln -sfn "$ROOT/$b" "build/lv2path-$(basename "$BIN")/"; done
export LV2_PATH="$ROOT/build/lv2path-$(basename "$BIN")"
export MAQUINA_RNG_SEED=7

echo "== engine"
$QEMU "$TOOLS/render_ref"

fail=0
for p in kick:0 tom:1 snare:3 cymbal:4 hihat:5; do
    n=${p%%:*}; v=${p##*:}
    echo "== $n"
    $QEMU "$TOOLS/lv2_render" "urn:maquina:$n" 44140 4 "$OUT/$n-44140.wav" --aligned --block 100 >/dev/null
    $QEMU "$TOOLS/render_ref" --plugin-ref "$v" 4 "$OUT/$n-44140.raw"
    python3 tools/compare_ref.py "$OUT/$n-44140.wav" "$OUT/$n-44140.raw" || fail=1
    $QEMU "$TOOLS/lv2_render" "urn:maquina:$n" 48000 3 "$OUT/$n-twin.wav" --twin \
        twin:filter_freq=20 twin:volume=60 twin:osc_coarse=10 | sed -n 's/^  twin/  twin/p' || fail=1
    for rate in 44100 48000 96000; do
        $QEMU "$TOOLS/lv2_render" "urn:maquina:$n" $rate 3 "$OUT/$n-$rate.wav" | sed 's/^/  /' || fail=1
    done
done

# Key Track: every note triggers (the bit-exact runs above play notes 60 and 46
# at the set pitch with it off); on, note 46 sounds 14 semitones lower
echo "== key track (tom)"
tone="osc_wave=0 pitch_amount=0 fm_amount=0 trans_volume=0 amp_decay=127 filter_freq=127 lfo_amount=0"
$QEMU "$TOOLS/lv2_render" urn:maquina:tom 48000 3 "$OUT/tom-kt-off.wav" $tone >/dev/null
$QEMU "$TOOLS/lv2_render" urn:maquina:tom 48000 3 "$OUT/tom-kt-on.wav" $tone note_pitch=1 >/dev/null
python3 - "$OUT" <<'PY' || fail=1
import array, sys
def crossings(name):
    a = array.array("f"); a.frombytes(open(f"{sys.argv[1]}/tom-kt-{name}.wav", "rb").read()[44:])
    l = a[0::2]
    return sum(1 for i in range(1, len(l)) if (l[i - 1] < 0) != (l[i] < 0))
got, want = crossings("on") / crossings("off"), (1 + 2 ** (-14 / 12)) / 2
ok = abs(got / want - 1) < 0.06
print(f"  notes 60/46 with Key Track on: x{got:.3f} (want ~x{want:.3f})  {'ok' if ok else 'FAIL'}")
sys.exit(0 if ok else 1)
PY

# Output gain (ExtraParams.hpp, every plugin): +6 / -12 dB scale the whole
# output (the parameter is set before the first block, so no ramp)
echo "== gain"
for n in kick tom snare cymbal hihat dredrum plethora oneiroi oneiroi-fx klang klong klong-fx acida acida-fx \
        bl-101 bl-101-fx la-50 strings aether aether-fx spice array nebel; do
    for g in 0 6 -12; do
        $QEMU "$TOOLS/lv2_render" urn:maquina:$n 48000 2 "$OUT/$n-gain$g.wav" gain=$g >/dev/null
    done
done
python3 - "$OUT" <<'PY' || fail=1
import array, math, sys
def rms(n, g):
    a = array.array("f"); a.frombytes(open(f"{sys.argv[1]}/{n}-gain{g}.wav", "rb").read()[44:])
    return math.sqrt(sum(x * x for x in a) / len(a))
ok = True
for n in ("kick", "tom", "snare", "cymbal", "hihat", "dredrum", "plethora", "oneiroi", "oneiroi-fx", "klang",
          "klong", "klong-fx", "acida", "acida-fx", "bl-101", "bl-101-fx", "la-50", "strings", "aether", "aether-fx",
          "spice", "array", "nebel"):
    dbs = [20 * math.log10(rms(n, g) / rms(n, 0)) for g in (6, -12)]
    good = abs(dbs[0] - 6) < 0.05 and abs(dbs[1] + 12) < 0.05
    ok &= good
    print(f"  {n:10s} gain=+6: {dbs[0]:+.2f} dB, gain=-12: {dbs[1]:+.2f} dB  {'ok' if good else 'FAIL'}")
sys.exit(0 if ok else 1)
PY

# Maquina Dredrum: engine bit-exactness is tools/dredrum_ref (simavr); here the
# plugin: isolation, sample rates, and Gate mode holding the decay while the
# note is down (lv2_render releases every note after 0.15 s)
echo "== dredrum"
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 3 "$OUT/dredrum-twin.wav" --twin \
    twin:osc1_pitch=200 twin:osc2_level=255 twin:trig_mode=1 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:dredrum $rate 3 "$OUT/dredrum-$rate.wav" | sed 's/^/  /' || fail=1
done
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 3 "$OUT/dredrum-trig.wav" osc1_decay=0 >/dev/null
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 3 "$OUT/dredrum-gate.wav" osc1_decay=0 trig_mode=1 >/dev/null
python3 - "$OUT/dredrum-trig.wav" "$OUT/dredrum-gate.wav" <<'PY' || fail=1
import array, sys
def energy(path):
    a = array.array("f"); a.frombytes(open(path, "rb").read()[44:])
    return sum(x * x for x in a)
t, g = energy(sys.argv[1]), energy(sys.argv[2])
ok = g > 1.5 * t
print(f"  gate mode holds: energy gate/trig {g / t:.2f}  {'ok' if ok else 'FAIL'}")
sys.exit(0 if ok else 1)
PY

# Mute: Init only sounds on oscillator 1, so muting it must give silence
# (lv2_render fails on silence by design; here silence is the expected result)
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 2 "$OUT/dredrum-mute.wav" osc1_mute=1 >/dev/null || true
python3 - "$OUT/dredrum-mute.wav" <<'PY' || fail=1
import array, sys
a = array.array("f"); a.frombytes(open(sys.argv[1], "rb").read()[44:])
peak = max(abs(x) for x in a)
print(f"  mute: peak {peak:g}  {'ok' if peak == 0 else 'FAIL'}")
sys.exit(0 if peak == 0 else 1)
PY

# per-oscillator tuning: Octave +1 doubles the frequency (zero crossings),
# Key Track follows the pattern's notes 60 / 46 (60 = the set pitch)
tone="osc1_drop=0 osc1_decay=247 osc1_pitch=40"
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 3 "$OUT/dredrum-oct0.wav" $tone >/dev/null
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 3 "$OUT/dredrum-oct1.wav" $tone osc1_octave=1 >/dev/null
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 3 "$OUT/dredrum-semi7.wav" $tone osc1_semi=7 >/dev/null
$QEMU "$TOOLS/lv2_render" urn:maquina:dredrum 48000 3 "$OUT/dredrum-track.wav" $tone osc1_track=1 >/dev/null
python3 - "$OUT" <<'PY' || fail=1
import array, sys
def crossings(name):
    a = array.array("f"); a.frombytes(open(f"{sys.argv[1]}/dredrum-{name}.wav", "rb").read()[44:])
    l = a[0::2]
    return sum(1 for i in range(1, len(l)) if (l[i - 1] < 0) != (l[i] < 0))
c0, c1, c7, ct = (crossings(n) for n in ("oct0", "oct1", "semi7", "track"))
checks = [("octave +1", c1 / c0, 2.0), ("semi +7", c7 / c0, 2 ** (7 / 12)),
          ("key track (notes 60/46)", ct / c0, (1 + 2 ** (-14 / 12)) / 2)]
bad = 0
for name, got, want in checks:
    ok = abs(got / want - 1) < 0.03
    bad += not ok
    print(f"  tuning {name}: x{got:.3f} (want x{want:.3f})  {'ok' if ok else 'FAIL'}")
sys.exit(1 if bad else 0)
PY
# Maquina Plethora: isolation (per-instance random streams), sample rates,
# every algorithm on A and B audible and finite, Gate hold, Env Sync, Mute
echo "== plethora"
$QEMU "$TOOLS/lv2_render" urn:maquina:plethora 48000 3 "$OUT/plethora-twin.wav" --twin \
    twin:a_algo=20 twin:b_level=100 twin:c_level=90 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:plethora $rate 3 "$OUT/plethora-$rate.wav" b_level=100 c_level=100 \
        | sed 's/^/  /' || fail=1
done
bad=0
for i in $(seq 0 59); do
    $QEMU "$TOOLS/lv2_render" urn:maquina:plethora 44100 1 "$OUT/plethora-algo.wav" a_algo=$i a_decay=100 \
        >/dev/null || { echo "  A algorithm $i: silent or non-finite  FAIL"; bad=1; }
    $QEMU "$TOOLS/lv2_render" urn:maquina:plethora 44100 1 "$OUT/plethora-algo.wav" a_level=0 b_level=127 \
        b_algo=$i b_decay=100 >/dev/null || { echo "  B algorithm $i: silent or non-finite  FAIL"; bad=1; }
done
[ $bad -eq 0 ] && echo "  60 algorithms on A and B: audible, finite  ok" || fail=1
for v in "trig:" "gate:trig_mode=1" "sync:env_sync=1 a_decay=20 b_decay=110 b_level=127 a_level=0" \
         "nosync:a_decay=20 b_decay=110 b_level=127 a_level=0" "mute:a_mute=1"; do
    n=${v%%:*}
    $QEMU "$TOOLS/lv2_render" urn:maquina:plethora 48000 3 "$OUT/plethora-$n.wav" a_decay=20 ${v#*:} \
        >/dev/null || true
done
python3 - "$OUT" <<'PY' || fail=1
import array, sys
def energy(n):
    a = array.array("f"); a.frombytes(open(f"{sys.argv[1]}/plethora-{n}.wav", "rb").read()[44:])
    return sum(x * x for x in a)
t, g, s, ns, m = (energy(n) for n in ("trig", "gate", "sync", "nosync", "mute"))
checks = [("gate mode holds", g > 1.5 * t), ("env sync: B takes A's short decay", s < 0.5 * ns),
          ("mute", m == 0)]
for name, ok in checks:
    print(f"  {name}: {'ok' if ok else 'FAIL'}")
sys.exit(0 if all(ok for _, ok in checks) else 1)
PY

# Maquina Oneiroi / Oneiroi FX: engine fidelity and behaviour are
# tools/oneiroi_ref + tools/oneiroi_test; here the built plugins: isolation,
# sample rates, the FX processing its input (lv2_render feeds plucks)
echo "== oneiroi"
$QEMU "$TOOLS/lv2_render" urn:maquina:oneiroi 48000 3 "$OUT/oneiroi-twin.wav" --twin \
    twin:osc_pitch=30 twin:vol_looper=100 twin:mix_ambience=90 | sed -n 's/^  twin/  twin/p' || fail=1
$QEMU "$TOOLS/lv2_render" urn:maquina:oneiroi-fx 48000 3 "$OUT/oneiroi-fx-twin.wav" --twin \
    twin:mix_ambience=100 twin:vol_looper=80 twin:flt_reso=120 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:oneiroi $rate 3 "$OUT/oneiroi-$rate.wav" vol_osc2=90 mix_ambience=60 \
        mix_echo=50 mix_filter=127 | sed 's/^/  /' || fail=1
    $QEMU "$TOOLS/lv2_render" urn:maquina:oneiroi-fx $rate 3 "$OUT/oneiroi-fx-$rate.wav" mix_resonator=80 \
        mix_ambience=60 mix_echo=50 | sed 's/^/  /' || fail=1
done

# Maquina Klang / Klong / Klong FX: engine fidelity and behaviour are
# tools/mutable_test; here the built plugins: isolation (the Mutable code's
# random generator is one global, kept per instance), sample rates, the FX
# processing its input
echo "== klang / klong"
$QEMU "$TOOLS/lv2_render" urn:maquina:klang 48000 3 "$OUT/klang-twin.wav" --twin \
    twin:model=17 twin:timbre=10 twin:lpg_decay=120 | sed -n 's/^  twin/  twin/p' || fail=1
$QEMU "$TOOLS/lv2_render" urn:maquina:klong 48000 3 "$OUT/klong-twin.wav" --twin \
    twin:model=3 twin:structure=10 twin:polyphony=4 | sed -n 's/^  twin/  twin/p' || fail=1
$QEMU "$TOOLS/lv2_render" urn:maquina:klong-fx 48000 3 "$OUT/klong-fx-twin.wav" --twin \
    twin:model=2 twin:damping=120 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    for n in klang klong klong-fx; do
        $QEMU "$TOOLS/lv2_render" urn:maquina:$n $rate 3 "$OUT/$n-$rate.wav" | sed 's/^/  /' || fail=1
    done
done

# Maquina Acida / Acida FX: engine fidelity (bit-exact with OpenRB-338's Rust
# engine) and the host's behaviour are tools/acida_test; here the built
# plugins: isolation, sample rates, the FX processing its input
echo "== acida"
$QEMU "$TOOLS/lv2_render" urn:maquina:acida 48000 3 "$OUT/acida-twin.wav" --twin \
    twin:cutoff=100 twin:resonance=127 twin:engine=1 | sed -n 's/^  twin/  twin/p' || fail=1
$QEMU "$TOOLS/lv2_render" urn:maquina:acida-fx 48000 3 "$OUT/acida-fx-twin.wav" --twin \
    twin:dist_shape=100 twin:delay_on=1 twin:pcf_on=1 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    for n in acida acida-fx; do
        $QEMU "$TOOLS/lv2_render" urn:maquina:$n $rate 3 "$OUT/$n-$rate.wav" | sed 's/^/  /' || fail=1
    done
done

# Maquina BL-101 / BL-101 FX: engine fidelity (bit-exact with the S1Vave
# firmware) and the host's behaviour are tools/bl101_test; here the built
# plugins: isolation, sample rates, the FX processing its input
echo "== bl-101"
$QEMU "$TOOLS/lv2_render" urn:maquina:bl-101 48000 3 "$OUT/bl-101-twin.wav" --twin \
    twin:vcf_freq=20 twin:voice_mode=0 twin:draw_mode=2 twin:chop_overtone=150 twin:chop_mask_saw=2 \
    | sed -n 's/^  twin/  twin/p' || fail=1
$QEMU "$TOOLS/lv2_render" urn:maquina:bl-101-fx 48000 3 "$OUT/bl-101-fx-twin.wav" --twin \
    twin:chorus_mode=3 twin:dly_level=100 twin:lofi_amount=50 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    for n in bl-101 bl-101-fx; do
        $QEMU "$TOOLS/lv2_render" urn:maquina:$n $rate 3 "$OUT/$n-$rate.wav" | sed 's/^/  /' || fail=1
    done
done

# Maquina LA-50: behaviour is tools/la50_test; here the built plugin: isolation, sample rates
echo "== la-50"
$QEMU "$TOOLS/lv2_render" urn:maquina:la-50 48000 3 "$OUT/la-50-twin.wav" --twin \
    twin:u_p1_tvf_cutoff=20 twin:u_structure=1 twin:patch_key_mode=1 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:la-50 $rate 3 "$OUT/la-50-$rate.wav" | sed 's/^/  /' || fail=1
done

# Maquina Strings: behaviour is tools/strings_test; here the built plugin: isolation, sample rates
echo "== strings"
$QEMU "$TOOLS/lv2_render" urn:maquina:strings 48000 3 "$OUT/strings-twin.wav" --twin \
    twin:register=0 twin:blend=100 twin:filter_mode=3 twin:fx_mode=2 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:strings $rate 3 "$OUT/strings-$rate.wav" | sed 's/^/  /' || fail=1
done

# Maquina Aether / Aether FX: behaviour is tools/aether_test; here the built plugins: isolation, sample rates
echo "== aether"
$QEMU "$TOOLS/lv2_render" urn:maquina:aether 48000 3 "$OUT/aether-twin.wav" --twin \
    twin:algorithm=3 twin:shimmer_on=1 twin:field=-30 twin:cell=40 | sed -n 's/^  twin/  twin/p' || fail=1
$QEMU "$TOOLS/lv2_render" urn:maquina:aether-fx 48000 3 "$OUT/aether-fx-twin.wav" --twin \
    twin:fx_mode=0 twin:shimmer_on=1 twin:feed=65 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    for n in aether aether-fx; do
        $QEMU "$TOOLS/lv2_render" urn:maquina:$n $rate 3 "$OUT/$n-$rate.wav" | sed 's/^/  /' || fail=1
    done
done

# Maquina Spice (Open303 diode-ladder 303): behaviour is tools/spice_test; here the built plugin: isolation & rates
echo "== spice"
$QEMU "$TOOLS/lv2_render" urn:maquina:spice 48000 3 "$OUT/spice-twin.wav" --twin \
    twin:waveform=127 twin:cutoff=90 twin:resonance=110 twin:filter_mode=1 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:spice $rate 3 "$OUT/spice-$rate.wav" | sed 's/^/  /' || fail=1
done

# Maquina Array (Beads-inspired granular/delay/reverb/wavetable): isolation & rates
echo "== array"
$QEMU "$TOOLS/lv2_render" urn:maquina:array 48000 3 "$OUT/array-twin.wav" --twin \
    twin:size=127 twin:pitch=12 twin:quality=2 twin:reverb=90 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:array $rate 3 "$OUT/array-$rate.wav" | sed 's/^/  /' || fail=1
done

# Maquina Nebel (Clouds Superparasites: Oliverb, Looping Delay, Beat-Repeat): isolation & rates
echo "== nebel"
$QEMU "$TOOLS/lv2_render" urn:maquina:nebel 48000 3 "$OUT/nebel-twin.wav" --twin \
    twin:mode=2 twin:pitch=12 twin:feedback=80 twin:reverb=90 | sed -n 's/^  twin/  twin/p' || fail=1
for rate in 44100 48000 96000; do
    $QEMU "$TOOLS/lv2_render" urn:maquina:nebel $rate 3 "$OUT/nebel-$rate.wav" | sed 's/^/  /' || fail=1
done

# All Notes Off: notes held without note-offs, then CC 123 at 2 s (a host's
# stop, e.g. Machinista): 1.5 s later the instrument must be (nearly) silent.
# Acida and Oneiroi kept their notes before DrumPlugin answered CC 123.
# Strings / Aether: release=0, mix=0 so long reverb/release tails don't obscure note-off.
echo "== all notes off (CC 123)"
for n in acida klang klong plethora oneiroi dredrum bl-101 la-50 strings aether spice; do
    set --
    [ $n = strings ] && set -- release=0
    [ $n = aether ] && set -- release=0 mix=0
    $QEMU "$TOOLS/lv2_render" urn:maquina:$n 48000 4 "$OUT/$n-hold.wav" --hold 2 "$@" >/dev/null || fail=1
done
python3 - "$OUT" <<'PY' || fail=1
import array, sys
bad = 0
for n in ("acida", "klang", "klong", "plethora", "oneiroi", "dredrum", "bl-101", "la-50", "strings", "aether", "spice"):
    a = array.array("f"); a.frombytes(open(f"{sys.argv[1]}/{n}-hold.wav", "rb").read()[44:])
    held = max(abs(x) for x in a[int(1.5 * 48000) * 2:int(2 * 48000) * 2])
    tail = max(abs(x) for x in a[int(3.5 * 48000) * 2:])
    ok = held > 0.01 and tail < 0.01
    bad += not ok
    print(f"  {n}: held {held:.3f}, 1.5 s after CC 123 {tail:.5f}  {'ok' if ok else 'FAIL'}")
sys.exit(1 if bad else 0)
PY

[ $fail -eq 0 ] && echo "test_plugins: PASSED" || { echo "test_plugins: FAILED"; exit 1; }
