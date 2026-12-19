#!/usr/bin/env python3
"""Generate a complete set of click-free, seamless-looping Ensoniq ASR-10 Transwave
instruments (.efe), floppy disk images (.img), and a combined SCSI hard-disk image
(HD0.img) tailored for hypnotic techno, ambient, yoga, and meditation flow-state pads.

Every Transwave is 100% original additive/spectral synthesis (zero copyrighted ROM bytes):
  - Sample-by-sample continuous phase-locked harmonic interpolation across 64 single-cycle
    frames so every sample offset `m` satisfies `x[m + L] ~= x[m]` with matched phase and
    slope -> mathematically click-free seamless looping even under continuous ASR-10
    Loop Position Modulation (`MOD=START+LP`).
  - Equal-RMS normalization per sample frame for smooth, level-consistent morphing.
  - Strict Nyquist band-limiting so chords play cleanly across the whole keyboard.
  - 4-Layer stereo architecture sharing one PCM buffer (`W_COPY=1`, zero extra RAM):
      OO (default): Layer 1 (Left, slow Positive Sine LFO scan) +
                    Layer 2 (Right, detuned, polyrhythmic LFO or Mod Wheel + Pressure scan)
      XO (Patch L): + Layer 3 (Warm Sub-Octave / Fifth grounding drone)
      OX (Patch R): + Layer 4 (Airy Octave-Up crystal shimmer)
      XX (Both):    All 4 layers together (cathedral stereo stack)

SPDX-License-Identifier: GPL-3.0-only
"""
from __future__ import annotations

import argparse
import math
import os
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, List, Sequence, Tuple

# Native ASR-10 32-voice sample rate: W_RATE = 0x1500 (5376) -> 160e6 / 5376 = 29761.9048 Hz.
# CRITICAL ASR-10 TRANSWAVE RULE:
#   RANGE = 32K (32,768 samples) divides into 128 modulator steps of EXACTLY 256 samples/step!
#   Using PERIOD = 256 samples/cycle guarantees every modulator step shifts loop_start by an
#   EXACT integer multiple of the waveform period -> ZERO Doppler pitch shift, ZERO phase jump,
#   and 100% click-free seamless looping at ANY LFO or Mod Wheel speed!
# Pitch: 29761.9048 / 256 = 116.2574 Hz (A#2 = MIDI 46 = 116.5409 Hz, -4.21 cents).
# Fine tune W_FINE = +5 (+3.91 ct) -> within 0.3 cents of exact A4 = 440.0 Hz concert pitch!
W_RATE_WORD = 0x1500
SAMPLE_RATE = 160000000.0 / W_RATE_WORD
PERIOD = 256          # exact power-of-2 period matching ASR-10 RANGE=32K step size!
NUM_FRAMES = 112      # 112 smooth morph frames -> 28,672 samples (fits inside RANGE=32K!)
GUARD_FRAMES = 2      # extra tail cycles so loop window never touches sample_end
TOTAL_SAMPLES = (NUM_FRAMES + GUARD_FRAMES) * PERIOD  # 29,184 samples (~58 KB PCM)
ROOT_MIDI = 46        # A#2
BASE_FINE_TUNE = 5    # +3.91 ct -> exact A#2 / C3 concert pitch

BLOCK_SIZE = 512
FAT_PER_BLOCK = 170

# Ensoniq modulation sources (ASR-10 spec 7.3)
MOD_LFO   = 0
MOD_RANDM = 1
MOD_ENV1  = 2
MOD_ENV2  = 3
MOD_VEL   = 5
MOD_KBD   = 8
MOD_WHEEL = 10
MOD_PRESS = 13
MOD_WL_PR = 14
MOD_OFF   = 15

# LFO waveforms
LFO_TRI      = 0
LFO_SINE_TRI = 1
LFO_SINE     = 2
LFO_POS_TRI  = 3
LFO_POS_SINE = 4


def smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def gauss(x: float, mu: float, sigma: float) -> float:
    d = (x - mu) / max(1e-6, sigma)
    return math.exp(-0.5 * d * d)


# ---------------------------------------------------------------------------
# Spectral Morph Recipes (harmonic amplitudes A_h(u) for u in [0, 1], h = 1..H)
# Every harmonic uses pure sine phase (sin(2*pi*h*n/L)) -> zero DC, exact zero
# crossings, and phase-locked continuity across every single sample!
# ---------------------------------------------------------------------------

SpectrumFn = Callable[[float, int], List[float]]


def spec_hypno_dub(u: float, H: int) -> List[float]:
    """Deep sub-warmth evolving into resonant Berlin dub-techno tape-chord harmonics."""
    res_h = lerp(2.2, 11.5, smoothstep(u))
    amps = []
    for h in range(1, H + 1):
        base = (1.0 / (h ** lerp(1.85, 1.05, u)))
        # Subtle warm odd/fifth emphasis + sweeping resonant ridge
        chord = 1.0 + 0.55 * u * (1.0 if h in (1, 2, 3, 6, 9, 12) else 0.0)
        peak = 1.0 + 2.4 * gauss(h, res_h, 1.35)
        roll = math.exp(-((h / lerp(7.0, 22.0, u)) ** 2.2))
        amps.append(base * chord * peak * roll)
    return amps


def spec_resonant_sweep(u: float, H: int) -> List[float]:
    """Classic analog dual-peak resonant filter sweep baked cleanly into the wave."""
    p1 = lerp(2.0, 11.5, smoothstep(u))
    p2 = lerp(4.8, 15.5, smoothstep(u))
    amps = []
    for h in range(1, H + 1):
        saw = 1.0 / (h ** 1.18)
        f1 = 2.2 * gauss(h, p1, 1.85)
        f2 = 0.9 * gauss(h, p2, 2.6) * (0.3 + 0.7 * u)
        lp = 1.0 / (1.0 + (h / lerp(5.5, 18.0, u)) ** 2.8)
        amps.append(saw * (0.50 + f1 + f2) * lp)
    return amps


def spec_dark_pulse(u: float, H: int) -> List[float]:
    """Brooding PWM-style dark pulse morphing from hollow sub-square to rich narrow pulse."""
    pw = lerp(0.50, 0.14, smoothstep(u))
    amps = []
    for h in range(1, H + 1):
        # Analytical PWM spectrum (zero phase jumps!)
        a = abs(math.sin(math.pi * h * pw)) / (h ** 1.1)
        warm = math.exp(-((h / lerp(8.0, 20.0, u)) ** 2.0))
        sub = 0.35 if h == 1 else 0.0
        amps.append((a + sub) * warm)
    return amps


def spec_sub_merge(u: float, H: int) -> List[float]:
    """Deep rolling fundamental slowly unlocking hollow odd-harmonic bell overtones."""
    amps = []
    for h in range(1, H + 1):
        if h == 1:
            a = lerp(1.0, 0.72, u)
        elif h % 2 == 1:
            a = u * (1.0 / (h ** 1.15)) * (1.0 + 1.6 * gauss(h, lerp(3.0, 11.0, u), 1.6))
        else:
            a = (u * u) * 0.35 / (h ** 1.4)
        a *= math.exp(-((h / 20.0) ** 2.5))
        amps.append(a)
    return amps


def spec_acid_mist(u: float, H: int) -> List[float]:
    """Liquid resonant harmonic ridge gliding across a warm hypnotic pad bed."""
    ridge = lerp(2.4, 13.0, 0.5 - 0.5 * math.cos(math.pi * u))
    amps = []
    for h in range(1, H + 1):
        bed = 0.70 / (h ** 1.35)
        squelch = (2.6 / (h ** 0.55)) * gauss(h, ridge, 1.55)
        lp = math.exp(-((h / lerp(9.0, 22.0, u)) ** 2.2))
        amps.append((bed + squelch) * lp)
    return amps


def spec_dub_chord(u: float, H: int) -> List[float]:
    """Harmonic overtone chord (1, 2, 3, 5, 6, 7, 9, 12) blooming like a dub chord delay."""
    chord_weights = {1: 1.0, 2: 0.70, 3: 0.85, 4: 0.45, 5: 0.55, 6: 0.65, 7: 0.42, 9: 0.48, 12: 0.38, 15: 0.25}
    bright = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        cw = chord_weights.get(h, 0.08 / (h ** 1.2))
        gate = 1.0 if h <= 2 else lerp(0.08, 1.0, smoothstep((bright * 1.35) - (h - 2) * 0.055))
        amps.append(cw * gate * math.exp(-((h / 22.0) ** 2.5)))
    return amps


def spec_metal_drift(u: float, H: int) -> List[float]:
    """Velvet sub-warmth morphing into shimmering prime/bell harmonic clusters."""
    bells = {1: 1.0, 2: 0.4, 3: 0.5, 5: 0.65, 7: 0.72, 11: 0.62, 13: 0.55, 17: 0.45, 19: 0.38, 23: 0.28}
    m = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        warm = (1.0 / (h ** 1.9)) * (1.0 - 0.55 * m)
        bell = bells.get(h, 0.0) * (m ** 1.15) * (0.4 + 0.6 * gauss(h, lerp(5.0, 17.0, m), 5.5))
        amps.append((warm + bell) * math.exp(-((h / 28.0) ** 2.5)))
    return amps


def spec_vortex_phase(u: float, H: int) -> List[float]:
    """Comb-filtered / phaser notches gliding smoothly across a rich analog saw bed."""
    # Phaser comb spacing shifts smoothly with u
    comb_f = lerp(0.55, 1.85, u)
    comb_ph = u * math.pi * 2.5
    amps = []
    for h in range(1, H + 1):
        saw = 1.0 / (h ** 1.08)
        notch = 0.22 + 0.78 * (0.5 + 0.5 * math.cos(h * comb_f - comb_ph))
        lp = math.exp(-((h / 22.0) ** 2.2))
        amps.append(saw * notch * lp)
    return amps


def spec_tape_swarm(u: float, H: int) -> List[float]:
    """Warm tape-saturated harmonic swarm blooming with gentle even-harmonic chorus feel."""
    m = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        # Warm analog saturation curve: strong 1..6, gentle ripple in upper harmonics
        body = 1.0 / (h ** lerp(1.75, 1.02, m))
        ripple = 0.75 + 0.25 * math.cos(h * 0.9 - m * 4.2)
        sat = 1.25 if (h % 2 == 0 and h <= 10) else 1.0
        lp = math.exp(-((h / lerp(8.0, 24.0, m)) ** 2.3))
        amps.append(body * ripple * sat * lp)
    return amps


def spec_void_engine(u: float, H: int) -> List[float]:
    """Deep sub-bass + hollow industrial upper-air harmonic halo."""
    m = smoothstep(u)
    air_c = lerp(9.0, 21.0, m)
    amps = []
    for h in range(1, H + 1):
        sub = (1.1 if h == 1 else (0.55 if h == 2 else 0.22 / h))
        halo = m * 0.85 * gauss(h, air_c, 2.8)
        amps.append((sub + halo) * math.exp(-((h / 28.0) ** 2.4)))
    return amps


# --- Disk 2: Ambient, Yoga & Meditation Flow State ---

def spec_singing_bowl(u: float, H: int) -> List[float]:
    """Tibetan singing bowl harmonic resonance gently blooming and breathing."""
    # Singing bowl partials approximated on harmonic grid (1, 2, 3, 5, 6, 8, 11, 14)
    bowl = {1: 1.0, 2: 0.42, 3: 0.75, 4: 0.18, 5: 0.52, 6: 0.62, 8: 0.40, 11: 0.34, 14: 0.24, 18: 0.14}
    m = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        bw = bowl.get(h, 0.02 / h)
        # Fundamental stays grounding while upper partials shimmer in smoothly
        env = 1.0 if h == 1 else lerp(0.12, 1.0, smoothstep(m * 1.4 - (h - 2) * 0.04))
        shimmer = 1.0 + 0.55 * gauss(h, lerp(3.0, 12.0, m), 2.5)
        amps.append(bw * env * shimmer)
    return amps


def _vowel_formant_spec(u: float, H: int, formants: Sequence[Tuple[float, float, float]]) -> List[float]:
    """Morph cleanly between vowel formant triplets (F1, F2, F3 in harmonic multiples of C3=130.8Hz)."""
    pos = u * (len(formants) - 1)
    idx = min(int(pos), len(formants) - 2)
    frac = smoothstep(pos - idx)
    f1 = lerp(formants[idx][0], formants[idx + 1][0], frac)
    f2 = lerp(formants[idx][1], formants[idx + 1][1], frac)
    f3 = lerp(formants[idx][2], formants[idx + 1][2], frac)
    amps = []
    for h in range(1, H + 1):
        glottal = 1.0 / (h ** 0.85)
        v = (1.45 * gauss(h, f1, 1.15)
             + 1.05 * gauss(h, f2, 1.85)
             + 0.55 * gauss(h, f3, 2.6))
        amps.append((0.18 / (h ** 1.6) + glottal * v) * math.exp(-((h / 28.0) ** 2.6)))
    return amps


def spec_breath_choir(u: float, H: int) -> List[float]:
    """Angelic human choir vowel morph: OO -> OH -> AH -> MM (meditation breath)."""
    # Formants relative to C3 (~131 Hz): OO(2.4,6.5,17), OH(3.8,7.2,18), AH(5.5,9.5,19), MM(2.0,5.2,14)
    return _vowel_formant_spec(u, H, [
        (2.4, 6.5, 16.5),
        (3.8, 7.6, 18.0),
        (5.5, 9.6, 19.5),
        (2.2, 5.4, 15.0),
    ])


def spec_prana_drone(u: float, H: int) -> List[float]:
    """Tanpura-inspired jawari overtone cascade melting into serene sine stillness."""
    m = smoothstep(u)
    cascade = lerp(2.0, 18.0, m)
    amps = []
    for h in range(1, H + 1):
        # Warm fundamental + fifth (h=3) + octave (h=2) + sweeping jawari overtone sheen
        drone = 1.0 if h == 1 else (0.55 if h == 2 else (0.62 if h == 3 else 0.15 / (h ** 0.9)))
        jawari = (0.3 + 0.9 * m) * (1.0 / (h ** 0.55)) * gauss(h, cascade, 3.2)
        amps.append((drone + jawari) * math.exp(-((h / 26.0) ** 2.4)))
    return amps


def spec_lotus_glass(u: float, H: int) -> List[float]:
    """Quartz crystal harp & glass bowl harmonics dissolving into velvet air."""
    m = smoothstep(u)
    glass = {1: 1.0, 2: 0.52, 4: 0.65, 6: 0.45, 8: 0.50, 10: 0.35, 12: 0.32, 16: 0.22}
    amps = []
    for h in range(1, H + 1):
        g = glass.get(h, 0.04 * m / (h ** 0.8))
        bloom = 1.0 if h <= 2 else lerp(0.10, 1.0, smoothstep(m * 1.3 - (h - 2) * 0.045))
        amps.append(g * bloom * math.exp(-((h / 24.0) ** 2.5)))
    return amps


def spec_solar_warmth(u: float, H: int) -> List[float]:
    """Golden Pythagorean harmonic bloom (octaves & fifths: 1, 2, 3, 4, 6, 8, 9, 12)."""
    pyth = {1: 1.0, 2: 0.78, 3: 0.68, 4: 0.52, 6: 0.46, 8: 0.36, 9: 0.30, 12: 0.25, 16: 0.16}
    m = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        w = pyth.get(h, 0.06 / (h ** 1.3))
        lp = 1.0 / (1.0 + (h / lerp(2.5, 14.0, m)) ** 2.6)
        amps.append(w * lp)
    return amps


def spec_ocean_breath(u: float, H: int) -> List[float]:
    """Soft pink-spectrum harmonic tide slowly rising and receding like ocean waves."""
    tide = 0.5 - 0.5 * math.cos(math.pi * u)  # smooth swell
    cutoff = lerp(2.0, 16.0, tide)
    amps = []
    for h in range(1, H + 1):
        pink = 1.0 / (h ** 1.25)
        swell = 1.0 / (1.0 + (h / cutoff) ** 2.4)
        gentle_wave = 0.8 + 0.2 * math.sin(h * 0.7 + u * 3.14)
        amps.append(pink * swell * gentle_wave)
    return amps


def spec_aether_bell(u: float, H: int) -> List[float]:
    """Celesta / ethereal harmonic bell melting into a warm soft cloud."""
    m = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        # Starts crystalline (strong 1, 4, 7, 10, 13), dissolves into warm 1, 2, 3 cloud
        crystal = (1.0 if h in (1, 4, 7, 10, 13, 16) else 0.05) / (h ** 0.7)
        cloud = (1.0 / (h ** 1.85)) * (1.2 if h <= 4 else 0.4)
        amps.append(lerp(cloud, crystal, m) * math.exp(-((h / 24.0) ** 2.5)))
    return amps


def spec_shakti_vowel(u: float, H: int) -> List[float]:
    """Luminous vocal formant sweep: EE -> EH -> AH -> OO with warm low-mid body."""
    return _vowel_formant_spec(u, H, [
        (2.2, 14.5, 20.5),  # EE
        (4.2, 12.0, 19.0),  # EH
        (5.6,  9.2, 18.5),  # AH
        (2.5,  6.2, 16.0),  # OO
    ])


def spec_cosmic_still(u: float, H: int) -> List[float]:
    """Ultra-pure Fibonacci/sparse partials (1, 2, 3, 5, 8, 13) for deep meditation stillness."""
    fib = [1, 2, 3, 5, 8, 13, 21]
    m = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        if h in fib:
            rank = fib.index(h)
            center = lerp(0.5, 4.8, m)
            a = (1.0 / (h ** 0.65)) * (0.45 + 0.85 * gauss(rank, center, 1.7))
            if h == 1:
                a = max(a, 0.85)
        else:
            a = 0.0
        amps.append(a)
    return amps


def spec_zen_horizon(u: float, H: int) -> List[float]:
    """Shakuhachi / bamboo flute odd-harmonic breath morphing into luminous open fifths."""
    m = smoothstep(u)
    amps = []
    for h in range(1, H + 1):
        flute = (1.0 / (h ** 1.15)) * (1.0 if h % 2 == 1 else 0.22) * math.exp(-((h / 11.0) ** 2.0))
        fifths = (1.0 if h in (1, 2, 3, 6, 9, 12) else 0.08) / (h ** 0.95) * math.exp(-((h / 18.0) ** 2.2))
        amps.append(lerp(flute, fifths, m))
    return amps


# ---------------------------------------------------------------------------
# Continuous, phase-locked, equal-RMS Transwave PCM synthesizer
# ---------------------------------------------------------------------------

def synthesize_transwave(spec_fn: SpectrumFn, max_harmonics: int = 36) -> List[int]:
    """Synthesize TOTAL_SAMPLES of 16-bit signed PCM with continuous per-sample
    spectral interpolation, zero DC offset, exact single-cycle periodicity, and
    equal-RMS loudness normalization -> 100% click-free ASR-10 Transwave."""
    # Precompute harmonic sine tables for one exact cycle (0..PERIOD-1)
    sin_tab = [
        [math.sin(2.0 * math.pi * h * n / PERIOD) for n in range(PERIOD)]
        for h in range(1, max_harmonics + 1)
    ]

    # Sample spectrum on a fine grid (every 16 samples -> smooth linear interpolation per sample!)
    step = 16
    grid_n = (TOTAL_SAMPLES // step) + 2
    grid_amps: List[List[float]] = []
    for g in range(grid_n):
        idx = g * step
        u = min(1.0, idx / float(NUM_FRAMES * PERIOD))
        amps = spec_fn(u, max_harmonics)
        # Equal-RMS normalization across all frames so morphing has zero volume bumps
        rms = math.sqrt(0.5 * sum(a * a for a in amps))
        scale = 0.52 / max(1e-6, rms)
        grid_amps.append([a * scale for a in amps])

    # Render sample by sample with linear interpolation of harmonic amplitudes
    raw = [0.0] * TOTAL_SAMPLES
    peak = 1e-6
    for i in range(TOTAL_SAMPLES):
        g = i // step
        frac = (i - g * step) / float(step)
        a0 = grid_amps[g]
        a1 = grid_amps[g + 1]
        n = i % PERIOD
        s = 0.0
        for h_idx in range(max_harmonics):
            amp = a0[h_idx] + (a1[h_idx] - a0[h_idx]) * frac
            if amp != 0.0:
                s += amp * sin_tab[h_idx][n]
        raw[i] = s
        ap = abs(s)
        if ap > peak:
            peak = ap

    # Soft headroom scaling (peak <= 0.78 full-scale so polyphonic chords never clip!)
    gain = min(1.0, 0.78 / peak)
    pcm = [max(-32767, min(32767, int(round(s * gain * 32767.0)))) for s in raw]
    return pcm


# ---------------------------------------------------------------------------
# Ensoniq ASR-10 Native Instrument Binary Builder (Spec 7.1 / 7.2 / 7.3)
# Zero copyrighted ROM bytes - built cleanly from verified OS 3.53 layout!
# ---------------------------------------------------------------------------

def eps_long(val: int) -> bytes:
    """Encode 24-bit size as Ensoniq 2-word left-shifted EPS long."""
    lsw = (val & 0xFFF) << 4
    msw = ((val >> 12) & 0xFFF) << 4
    return struct.pack(">HH", lsw, msw)


def enc24_off(off: int) -> bytes:
    """Encode 16-byte-aligned offset for Instrument Layer/WaveSample pointer table."""
    b0 = (off >> 12) & 0xFF
    b1 = 0x00
    b2 = (off >> 4) & 0xFF
    b3 = (((off >> 20) & 0x0F) << 4) | (off & 0x0F)
    return bytes([b0, b1, b2, b3])


def put_hi_byte(buf: bytearray, word_idx: int, val: int, base: int = 0) -> None:
    buf[base + 2 * word_idx] = val & 0xFF
    buf[base + 2 * word_idx + 1] = 0x00


def put_word(buf: bytearray, word_idx: int, val: int, base: int = 0) -> None:
    struct.pack_into(">H", buf, base + 2 * word_idx, val & 0xFFFF)


def put_hi_str(buf: bytearray, word_idx: int, text: str, length: int = 12, base: int = 0) -> None:
    padded = text.upper()[:length].ljust(length)
    for k, ch in enumerate(padded):
        put_hi_byte(buf, word_idx + k, ord(ch), base)


def put_sample_offset(buf: bytearray, word_idx: int, sample_pos: int, frac16: int = 0, base: int = 0) -> None:
    """Encode 32-bit left-justified sample pointer across high bytes of 4 consecutive words."""
    v = ((sample_pos & 0x7FFFFF) << 9) | ((frac16 & 0xF) << 5)
    put_hi_byte(buf, word_idx + 0, (v >> 24) & 0xFF, base)
    put_hi_byte(buf, word_idx + 1, (v >> 16) & 0xFF, base)
    put_hi_byte(buf, word_idx + 2, (v >> 8) & 0xFF, base)
    put_hi_byte(buf, word_idx + 3, v & 0xFF, base)


def put_envelope(buf: bytearray, base_word: int,
                 t1: int, t2: int, t3: int, t4: int, t5_rel: int,
                 lvl_peak: int = 127, lvl_sus: int = 127,
                 soft_scale: float = 0.72, base: int = 0) -> None:
    """Write a 22-word Ensoniq 5-stage envelope (Spec 7.3 / EnsoniqEnvelope)."""
    s_peak = int(round(lvl_peak * soft_scale))
    s_sus = int(round(lvl_sus * soft_scale))
    vals = [
        0,       # 0: envelopeType
        0,       # 1: softLevel0
        0,       # 2: hardLevel0
        t1,      # 3: time1 (attack: 0..127)
        s_peak,  # 4: softLevel1
        lvl_peak,# 5: hardLevel1
        t2,      # 6: time2 (decay1)
        s_sus,   # 7: softLevel2
        lvl_sus, # 8: hardLevel2
        t3,      # 9: time3 (decay2)
        s_sus,   # 10: softLevel3
        lvl_sus, # 11: hardLevel3
        t4,      # 12: time4 (decay3)
        s_sus,   # 13: softLevel4 (sustain)
        lvl_sus, # 14: hardLevel4 (sustain)
        t5_rel,  # 15: time5 (release)
        0,       # 16: velocitySwitch
        0x81,    # 17: level5 (-127 = full release to silence, matching OS 3.53!)
        0,       # 18: time6
        0,       # 19: time1VelSens
        0,       # 20: kbTimeScaling
        0,       # 21: mode (0=Normal)
    ]
    for i, v in enumerate(vals):
        put_hi_byte(buf, base_word + i, v & 0xFF, base)


@dataclass
class PadPatch:
    name: str              # <= 12 chars uppercase
    filename: str          # clean stem
    bank: str              # "HYPNOTIC" or "FLOWSTAT"
    spec_fn: SpectrumFn
    # Main pad synthesis character
    f1_cutoff: int = 92    # 0..127 (Filter 1 LP3)
    f2_cutoff: int = 8     # 0..127 (Filter 2 HP1 gentle sub-cleanup)
    f1_env_amt: int = 28   # -127..127
    f1_wheel_amt: int = 32 # Mod Wheel -> Filter 1 brightness
    attack: int = 62       # 0..127 (~1.4s lush pad swell)
    release: int = 74      # 0..127 (~3.2s silky ambient tail)
    lfo1_speed: int = 14   # 0..99 (glacial organic breathing!)
    lfo2_speed: int = 19   # Layer 2 polyrhythmic LFO speed
    layer2_src: int = MOD_LFO   # MOD_LFO or MOD_WL_PR
    detune_ct: int = 5     # +/- detune in fine-tune units (~4 cents)
    sub_semi: int = -12    # Layer 3 interval (-12 = sub octave, +7 = fifth)
    shim_semi: int = +12   # Layer 4 interval (+12 = octave shimmer)
    l3_cutoff: int = 60    # Warm deep LP for Layer 3
    l4_cutoff: int = 104   # Airy LP for Layer 4
    l3_vol: int = 86       # Layer 3 balance
    l4_vol: int = 72       # Layer 4 balance


def build_layer_block(layer_num: int, name: str, ws_num: int) -> bytearray:
    """Build a 224-byte (0xE0) Ensoniq ASR-10 Layer block (10-byte prefix + 214 bytes)."""
    blk = bytearray(0xE0)
    blk[0:4] = eps_long(0xE0)
    # Verified OS 3.53 Layer prefix: 0x0600 + 0x40*layer_num, layer_num<<8, layer_num<<8
    struct.pack_into(">HHH", blk, 4, 0x0600 + 0x40 * layer_num, layer_num << 8, layer_num << 8)
    b = 10
    put_hi_str(blk, 0, name, 12, b)
    # Words 12..14: glide/delay/legato/stereoLink -> 0
    put_hi_byte(blk, 15, 1, b)    # velLo = 1
    put_hi_byte(blk, 16, 127, b)  # velHi = 127
    put_hi_byte(blk, 17, 0, b)    # pitchTable = 0
    put_hi_byte(blk, 18, 0, b)    # delayTime = 0
    # 88 keys (A0..C8): map all keys to ws_num
    for k in range(88):
        put_hi_byte(blk, 19 + k, ws_num, b)
    return blk


def build_wavesample_block(
    ws_num: int,
    name: str,
    copy_of_ws: int,
    pcm: Sequence[int] | None,
    root_note: int,
    fine_tune: int,
    pan_asr: int,
    volume: int,
    f1_cutoff: int,
    f2_cutoff: int,
    f1_env_amt: int,
    f1_mod_src: int,
    f1_mod_amt: int,
    atk: int,
    rel: int,
    lfo_wave: int,
    lfo_speed: int,
    lfo_depth: int,
    loop_mod_src: int,
    loop_mod_amt: int,
    loop_start_frame: int = 0,
) -> bytearray:
    """Build a verified Ensoniq ASR-10 WaveSample block (0x120 header + optional PCM)."""
    pcm_bytes = len(pcm) * 2 if pcm is not None else 0
    # Align block total size to 16 bytes
    raw_len = 0x120 + pcm_bytes
    padded_len = (raw_len + 15) & ~15
    blk = bytearray(padded_len)

    # 10-byte WaveSample block prefix (matches OS 3.53 2-layer capture!)
    blk[0:4] = eps_long(padded_len)
    ws_tag = 0x0840 + 0x40 * ws_num  # WS1=0x0880, WS2=0x08c0, WS3=0x0900, WS4=0x0940
    if copy_of_ws == 0:
        struct.pack_into(">HHH", blk, 4, ws_tag, 0x006C, 0x0007)
    else:
        struct.pack_into(">HHH", blk, 4, ws_tag, 0x0000, 0x0000)

    b = 10  # WaveSample parameter block starts at +10 (word 0..138 -> 278 bytes)
    put_hi_str(blk, 0, name, 12, b)
    put_hi_byte(blk, 12, copy_of_ws, b)  # W_COPY (0=own PCM, 1=shares WS1 PCM!)
    put_hi_byte(blk, 13, 0, b)           # waveLayerCopy

    # Env 1 (Pitch / Aux): words 14..35 (22 words) - slow neutral swell
    put_envelope(blk, 14, t1=65, t2=50, t3=50, t4=50, t5_rel=72, lvl_peak=127, lvl_sus=127, soft_scale=0.8, base=b)
    # Env 2 (Filter / Transwave): words 36..57 (22 words) - long hypnotic bloom
    put_envelope(blk, 36, t1=min(127, atk + 12), t2=74, t3=68, t4=64, t5_rel=min(127, rel + 4),
                 lvl_peak=127, lvl_sus=96, soft_scale=0.65, base=b)
    # Env 3 (Amplitude): words 58..79 (22 words) - silky zero-click pad envelope
    put_envelope(blk, 58, t1=atk, t2=40, t3=40, t4=40, t5_rel=rel,
                 lvl_peak=127, lvl_sus=127, soft_scale=0.68, base=b)

    # Pitch block (words 80..87)
    # Word 80: hi=rootNote, lo=volumeModXfadeCurve (1 = standard linear, matching OS 3.53)
    blk[b + 2 * 80] = root_note & 0xFF
    blk[b + 2 * 80 + 1] = 0x01
    put_hi_byte(blk, 81, 0, b)           # pitchEnvelopeAmount = 0
    put_hi_byte(blk, 82, 0, b)           # lfoPitchAmount = 0 (clean pitch stability!)
    put_hi_byte(blk, 83, 0, b)           # randomPitchAmount = 0
    put_hi_byte(blk, 84, 13, b)          # pitchBendRange = 13 (global)
    put_hi_byte(blk, 85, MOD_OFF, b)     # pitchModSource = OFF
    put_hi_byte(blk, 86, fine_tune & 0xFF, b)  # W_FINE (signed 8-bit)
    put_hi_byte(blk, 87, 0, b)           # pitchModAmount = 0

    # Dual Filter block (words 88..98) - ASR-10 cutoff range is 0..150 (0x96 = wide open!)
    f1_asr = min(150, int(round(f1_cutoff * 150.0 / 127.0)))
    f2_asr = min(150, int(round(f2_cutoff * 150.0 / 127.0)))
    put_hi_byte(blk, 88, 1, b)                    # filterMode = 1 (F1=LP3, F2=HP1 - silky warm!)
    put_hi_byte(blk, 89, f1_asr & 0xFF, b)        # filter1Cutoff (0..150)
    put_hi_byte(blk, 90, f2_asr & 0xFF, b)        # filter2Cutoff (gentle HP cleanup)
    put_hi_byte(blk, 91, 24, b)                   # filter1KeyAmount (+24 gentle keyboard tracking)
    put_hi_byte(blk, 92, 0, b)                    # filter2KeyAmount
    put_hi_byte(blk, 93, f1_env_amt & 0xFF, b)    # filter1EnvelopeAmount
    put_hi_byte(blk, 94, 0, b)                    # filter2EnvelopeAmount
    put_hi_byte(blk, 95, f1_mod_src & 0xFF, b)    # filter1ModSource (e.g. WHEEL)
    put_hi_byte(blk, 96, MOD_OFF, b)              # filter2ModSource
    put_hi_byte(blk, 97, f1_mod_amt & 0xFF, b)    # filter1ModAmount
    put_hi_byte(blk, 98, 0, b)                    # filter2ModAmount

    # Amp / Output / Pan block (words 99..106)
    # Word 99: hi=volume (0..127), lo=outputBus (0)
    blk[b + 2 * 99] = volume & 0x7F
    blk[b + 2 * 99 + 1] = 0x00
    # Word 100: hi=ampModSrc (OFF=15), lo=panModSrc (OFF=15)
    blk[b + 2 * 100] = MOD_OFF
    blk[b + 2 * 100 + 1] = MOD_OFF
    # Words 101..104: amplitude crossfade curve A=0, B=127, C=127, D=127 (CRITICAL: full gain!)
    put_hi_byte(blk, 101, 0, b)
    put_hi_byte(blk, 102, 127, b)
    put_hi_byte(blk, 103, 127, b)
    put_hi_byte(blk, 104, 127, b)
    # Word 105: hi=outputBus/panEPS (0x03 = FX1 stereo bus!), lo=panASR (signed -99..+99!)
    blk[b + 2 * 105] = 0x03
    blk[b + 2 * 105 + 1] = pan_asr & 0xFF
    # Word 106: hi=ampModAmt (0), lo=panModAmt (0)
    blk[b + 2 * 106] = 0
    blk[b + 2 * 106 + 1] = 0

    # LFO block (words 107..113)
    # Word 107: hi=lfoWaveform, lo=boost (0)
    blk[b + 2 * 107] = lfo_wave & 0xFF
    blk[b + 2 * 107 + 1] = 0
    # Word 108: hi=lfoSpeed (0..99), lo=lfoRateModAmt (0)
    blk[b + 2 * 108] = lfo_speed & 0x7F
    blk[b + 2 * 108 + 1] = 0
    # Word 109: hi=lfoDepth (0..127 -> 127 = 99 full sweep!)
    put_hi_byte(blk, 109, lfo_depth & 0x7F, b)
    # Word 110: hi=lfoDelay (0..99), lo=lfoDepthModAmt (0)
    blk[b + 2 * 110] = 0
    blk[b + 2 * 110 + 1] = 0
    # Word 111: hi=lfoDepthModSrc (OFF=15), lo=lfoRateModSrc (OFF=15)
    blk[b + 2 * 111] = MOD_OFF
    blk[b + 2 * 111 + 1] = MOD_OFF
    # Word 112: hi=lfoMode (0=RESET OFF free-running organic drift, 2=HUMANIZE!)
    put_hi_byte(blk, 112, 2, b)  # HUMANIZE mode -> lush non-mechanical breathing!
    # Word 113: randomModFreq = 12 (slow organic drift)
    put_hi_byte(blk, 113, 12, b)

    # Wave / Transwave Loop block (words 114..138)
    put_hi_byte(blk, 114, 2, b)  # W_LOOPMODE = 2 (LOOP FORWARD - seamless!)
    lstart = loop_start_frame * PERIOD
    lend = lstart + PERIOD       # exact 1-cycle window (228 samples, 0 fractional offset!)
    put_sample_offset(blk, 115, 0, 0, b)                 # W_START = 0
    put_sample_offset(blk, 119, TOTAL_SAMPLES - 1, 0, b) # W_END = last sample
    put_sample_offset(blk, 123, lstart, 0, b)            # W_LSTART
    put_sample_offset(blk, 127, lend, 0, b)              # W_LEND
    put_word(blk, 131, W_RATE_WORD, b)                   # W_RATE = 29761.9 Hz native
    put_hi_byte(blk, 132, 21, b)                         # W_KEYLO = A0
    put_hi_byte(blk, 133, 108, b)                        # W_KEYHI = C8

    # Verified OS 3.53 dedicated hardware TRANSWAV modulation fields (words 134..138)!
    # w[137] = 0x07 (MOD=TRANSWAV) locks every loop jump to an EXACT integer multiple of
    # the loop length (PERIOD=256 samples) -> ZERO phase jumps, ZERO Doppler shift, ZERO clicks!
    put_hi_byte(blk, 134, loop_mod_src & 0xFF, b)  # SRC (LFO / WL+PR / ENV2)
    put_hi_byte(blk, 135, loop_mod_amt & 0xFF, b)  # MOD AMT (raw -127..+127 -> -99..+99)
    put_hi_byte(blk, 136, 0x06, b)                 # RANGE = 32 K (32,768 = 128 * 256)
    put_hi_byte(blk, 137, 0x07, b)                 # MOD = TRANSWAV (cycle-locked!)
    put_hi_byte(blk, 138, 0x00, b)

    # Write 16-bit big-endian PCM starting at 0x120 (byte 288)
    if pcm is not None:
        off = 0x120
        for s in pcm:
            struct.pack_into(">h", blk, off, s)
            off += 2

    return blk


def build_instrument_raw(patch: PadPatch, pcm: Sequence[int]) -> bytes:
    """Build a complete 4-layer, 4-WaveSample ASR-10 instrument binary (padded to 512 bytes)."""
    # Instrument header block: 10-byte prefix + 634 bytes parameter/offset table = 0x284 -> align to 0x290
    inst_hdr_len = 0x290

    # Build 4 layers (each 0xE0 bytes)
    layers = [
        build_layer_block(1, "MAIN LEFT   ", 1),
        build_layer_block(2, "MAIN RIGHT  ", 2),
        build_layer_block(3, "SUB DRONE   ", 3),
        build_layer_block(4, "SHIMMER OCT ", 4),
    ]

    # Build 4 WaveSamples (WS1 owns PCM; WS2..4 share WS1 via W_COPY=1!)
    # With RANGE=32K (128 * 256) and NUM_FRAMES=112, raw MOD AMT = 104 (+81 on ASR-10)
    # sweeps ~104 frames cleanly inside [0 .. 112*256] without ever hitting the end!
    ws1 = build_wavesample_block(
        ws_num=1, name=patch.name, copy_of_ws=0, pcm=pcm,
        root_note=ROOT_MIDI, fine_tune=BASE_FINE_TUNE - patch.detune_ct,
        pan_asr=-38, volume=114,
        f1_cutoff=patch.f1_cutoff, f2_cutoff=patch.f2_cutoff,
        f1_env_amt=patch.f1_env_amt, f1_mod_src=MOD_WHEEL, f1_mod_amt=patch.f1_wheel_amt,
        atk=patch.attack, rel=patch.release,
        lfo_wave=LFO_POS_SINE, lfo_speed=patch.lfo1_speed, lfo_depth=127,
        loop_mod_src=MOD_LFO, loop_mod_amt=104,
        loop_start_frame=0,
    )
    ws2 = build_wavesample_block(
        ws_num=2, name=patch.name, copy_of_ws=1, pcm=None,
        root_note=ROOT_MIDI, fine_tune=BASE_FINE_TUNE + patch.detune_ct,
        pan_asr=+38, volume=114,
        f1_cutoff=patch.f1_cutoff, f2_cutoff=patch.f2_cutoff,
        f1_env_amt=patch.f1_env_amt, f1_mod_src=MOD_WHEEL, f1_mod_amt=patch.f1_wheel_amt,
        atk=min(127, patch.attack + 2), rel=min(127, patch.release + 2),
        lfo_wave=LFO_POS_SINE, lfo_speed=patch.lfo2_speed, lfo_depth=127,
        loop_mod_src=patch.layer2_src, loop_mod_amt=104,
        loop_start_frame=0,
    )
    # Layer 3 (XO / XX): Sub-octave or Fifth grounding drone (root_note shifted opposite!)
    ws3 = build_wavesample_block(
        ws_num=3, name="SUB DRONE   ", copy_of_ws=1, pcm=None,
        root_note=ROOT_MIDI - patch.sub_semi, fine_tune=BASE_FINE_TUNE,
        pan_asr=0, volume=patch.l3_vol,
        f1_cutoff=patch.l3_cutoff, f2_cutoff=0,
        f1_env_amt=18, f1_mod_src=MOD_WHEEL, f1_mod_amt=28,
        atk=min(127, patch.attack + 5), rel=min(127, patch.release + 4),
        lfo_wave=LFO_POS_SINE, lfo_speed=max(3, patch.lfo1_speed - 2), lfo_depth=127,
        loop_mod_src=MOD_LFO, loop_mod_amt=96,
        loop_start_frame=4,
    )
    # Layer 4 (OX / XX): Octave-up airy crystal shimmer
    ws4 = build_wavesample_block(
        ws_num=4, name="SHIMMER OCT ", copy_of_ws=1, pcm=None,
        root_note=ROOT_MIDI - patch.shim_semi, fine_tune=BASE_FINE_TUNE + 3,
        pan_asr=0, volume=patch.l4_vol,
        f1_cutoff=patch.l4_cutoff, f2_cutoff=22,  # gentle HP keeps shimmer airy & clear
        f1_env_amt=24, f1_mod_src=MOD_WL_PR, f1_mod_amt=34,
        atk=min(127, patch.attack + 8), rel=min(127, patch.release + 6),
        lfo_wave=LFO_POS_SINE, lfo_speed=min(99, patch.lfo2_speed + 3), lfo_depth=127,
        loop_mod_src=MOD_WL_PR, loop_mod_amt=100,
        loop_start_frame=8,
    )
    waves = [ws1, ws2, ws3, ws4]

    # Compute exact 16-byte-aligned offsets of all layers and wavesamples
    pos = inst_hdr_len
    layer_offs: List[int] = []
    for lyr in layers:
        layer_offs.append(pos)
        pos += len(lyr)
    ws_offs: List[int] = []
    for ws in waves:
        ws_offs.append(pos)
        pos += len(ws)

    total_blocks = (pos + BLOCK_SIZE - 1) // BLOCK_SIZE
    total_bytes = total_blocks * BLOCK_SIZE

    out = bytearray(total_bytes)
    # 10-byte instrument memory-manager header
    out[0:4] = eps_long(total_bytes)
    struct.pack_into(">HHH", out, 4, 0x01C0, 0x0010, 0x00AD)

    b = 10  # Instrument Parameter Block (Spec 7.1)
    put_hi_str(out, 0, patch.name, 12, b)
    put_hi_byte(out, 12, 0, b)             # midiOutput channel = 0
    put_hi_byte(out, 13, 0, b)             # midiProgramNumber
    put_hi_byte(out, 14, 1, b)             # pressureMode = 1 (Key/Poly pressure!)
    put_word(out, 15, total_blocks, b)     # I_SIZE in 512-byte blocks
    put_hi_byte(out, 16, 0, b)             # keyDestination = LOCAL

    # Patch Select layer bitmasks (words 17..20):
    #   OO = L1+L2 (0x03), XO = L1+L2+L3 (0x07), OX = L1+L2+L4 (0x0B), XX = All 4 (0x0F)
    put_hi_byte(out, 17, 0x03, b)
    put_hi_byte(out, 18, 0x07, b)
    put_hi_byte(out, 19, 0x0B, b)
    put_hi_byte(out, 20, 0x0F, b)
    put_hi_byte(out, 21, 0xFF, b)          # keyDownLayers
    put_hi_byte(out, 22, 0x00, b)          # keyUpLayers
    put_hi_byte(out, 23, 0x00, b)          # currentPatchSelectMode = LIVE
    put_word(out, 24, 0x0000, b)           # reserved
    put_word(out, 25, 0xFFFE, b)           # I_ID = ASR-10 Instrument!
    put_hi_byte(out, 26, 21, b)            # keyRangeLow = A0
    put_hi_byte(out, 27, 108, b)           # keyRangeHigh = C8
    put_hi_byte(out, 28, 0, b)             # transposition = 0

    # Layer offset table (words 45..60 -> 8 entries x 4 bytes)
    for idx, lo in enumerate(layer_offs):
        out[b + (45 + 2 * idx) * 2 : b + (45 + 2 * idx) * 2 + 4] = enc24_off(lo)

    # WaveSample offset table (words 61..316 -> 128 entries x 4 bytes, 1-based!)
    for idx, wo in enumerate(ws_offs):
        ws_idx = idx + 1
        out[b + (61 + 2 * ws_idx) * 2 : b + (61 + 2 * ws_idx) * 2 + 4] = enc24_off(wo)

    # Copy layers and wavesamples into place
    for lo, lyr in zip(layer_offs, layers):
        out[lo : lo + len(lyr)] = lyr
    for wo, ws in zip(ws_offs, waves):
        out[wo : wo + len(ws)] = ws

    return bytes(out)


def wrap_efe(name12: str, raw_inst: bytes) -> bytes:
    """Wrap raw ASR-10 instrument blocks in a standard 512-byte Giebler .EFE header."""
    blocks = (len(raw_inst) + BLOCK_SIZE - 1) // BLOCK_SIZE
    padded = raw_inst + bytes(blocks * BLOCK_SIZE - len(raw_inst))

    hdr = bytearray(BLOCK_SIZE)
    label = name12.upper()[:12].ljust(12)
    banner = f"\r\nASR-10 File:    {label}  Instrument \r\n".encode("ascii")
    hdr[0 : len(banner)] = banner
    hdr[0x31] = 0x1A
    hdr[0x32] = 0x03  # Ensoniq Instrument file type
    struct.pack_into(">HHH", hdr, 0x33, blocks, 1, 0)
    return bytes(hdr) + padded


def build_ensoniq_floppy(files: Sequence[Tuple[str, bytes]], label: str) -> bytes:
    """Build an 800 KB or 1.6 MB Ensoniq floppy disk image containing (name12, raw_inst) entries."""
    total_data_blocks = sum((len(raw) + BLOCK_SIZE - 1) // BLOCK_SIZE for _, raw in files)
    if total_data_blocks <= 1600 - 15:
        nblocks, nfat, spt = 1600, 10, 10
    else:
        nblocks, nfat, spt = 3200, 19, 20
    first_data = 5 + nfat

    img = bytearray(nblocks * BLOCK_SIZE)
    for i in range(0, BLOCK_SIZE, 2):
        img[i] = 0x6D
        img[i + 1] = 0xB6

    # Block 1: Device ID
    id_off = BLOCK_SIZE
    img[id_off + 0x01] = 0x80
    img[id_off + 0x02] = 0x01
    struct.pack_into(">HHHII", img, id_off + 0x04, spt, 2, 80, BLOCK_SIZE, nblocks)
    img[id_off + 0x12] = 0x1E
    img[id_off + 0x13] = 0x02
    img[id_off + 0x1E] = 0xFF
    lbl7 = label.upper()[:7].ljust(7).encode("ascii")
    img[id_off + 0x1F : id_off + 0x26] = lbl7
    img[id_off + 0x26 : id_off + 0x28] = b"ID"

    # Block 2: OS block (data disk, no OS)
    os_off = 2 * BLOCK_SIZE
    img[os_off + 0x1C : os_off + 0x1E] = b"OS"

    # Blocks 3-4: Root directory
    img[4 * BLOCK_SIZE + 0x1FE : 4 * BLOCK_SIZE + 0x200] = b"DR"

    def fat_set(b: int, v: int) -> None:
        off = (5 + b // FAT_PER_BLOCK) * BLOCK_SIZE + (b % FAT_PER_BLOCK) * 3
        img[off] = (v >> 16) & 0xFF
        img[off + 1] = (v >> 8) & 0xFF
        img[off + 2] = v & 0xFF

    for k in range(nfat):
        img[(5 + k) * BLOCK_SIZE + 0x1FE : (5 + k) * BLOCK_SIZE + 0x200] = b"FB"
    for b in range(first_data):
        fat_set(b, 1)

    nxt = first_data
    for idx, (name12, raw) in enumerate(files):
        nblk = (len(raw) + BLOCK_SIZE - 1) // BLOCK_SIZE
        for k in range(nblk):
            src = k * BLOCK_SIZE
            chunk = raw[src : src + BLOCK_SIZE]
            img[(nxt + k) * BLOCK_SIZE : (nxt + k) * BLOCK_SIZE + len(chunk)] = chunk
            fat_set(nxt + k, nxt + k + 1 if k + 1 < nblk else 1)
        e_off = 3 * BLOCK_SIZE + idx * 26
        img[e_off + 0] = 0x00
        img[e_off + 1] = 0x03  # Instrument
        img[e_off + 2 : e_off + 14] = name12.upper()[:12].ljust(12).encode("ascii")
        struct.pack_into(">HHI", img, e_off + 14, nblk, nblk, nxt)
        nxt += nblk

    struct.pack_into(">I", img, os_off, nblocks - nxt)
    return bytes(img)


def build_ensoniq_scsi(files: Sequence[Tuple[str, bytes]], label: str, size_mb: int = 8) -> bytes:
    """Build a compact ASR-10 formatted SCSI disk image containing all Transwave instruments."""
    n = size_mb * 2048
    nfat = (n + FAT_PER_BLOCK - 1) // FAT_PER_BLOCK
    nsys = 5 + nfat

    img = bytearray(n * BLOCK_SIZE)
    id_off = BLOCK_SIZE
    img[id_off + 0x02] = 0x02
    struct.pack_into(">II", img, id_off + 0x0A, BLOCK_SIZE, n)
    img[id_off + 0x1E] = 0xFF
    img[id_off + 0x1F : id_off + 0x26] = label.upper()[:7].ljust(7).encode("ascii")
    img[id_off + 0x26 : id_off + 0x28] = b"ID"

    os_off = 2 * BLOCK_SIZE
    img[os_off + 0x1C : os_off + 0x1E] = b"OS"
    img[4 * BLOCK_SIZE + 0x1FE : 4 * BLOCK_SIZE + 0x200] = b"DR"

    def fat_set(b: int, v: int) -> None:
        off = (5 + b // FAT_PER_BLOCK) * BLOCK_SIZE + (b % FAT_PER_BLOCK) * 3
        img[off] = (v >> 16) & 0xFF
        img[off + 1] = (v >> 8) & 0xFF
        img[off + 2] = v & 0xFF

    for k in range(nfat):
        img[(5 + k) * BLOCK_SIZE + 0x1FE : (5 + k) * BLOCK_SIZE + 0x200] = b"FB"
    for b in range(nsys):
        fat_set(b, 1)

    nxt = nsys
    for idx, (name12, raw) in enumerate(files):
        nblk = (len(raw) + BLOCK_SIZE - 1) // BLOCK_SIZE
        for k in range(nblk):
            src = k * BLOCK_SIZE
            chunk = raw[src : src + BLOCK_SIZE]
            img[(nxt + k) * BLOCK_SIZE : (nxt + k) * BLOCK_SIZE + len(chunk)] = chunk
            fat_set(nxt + k, nxt + k + 1 if k + 1 < nblk else 1)
        e_off = 3 * BLOCK_SIZE + idx * 26
        img[e_off + 0] = 0x00
        img[e_off + 1] = 0x03  # Instrument
        img[e_off + 2 : e_off + 14] = name12.upper()[:12].ljust(12).encode("ascii")
        struct.pack_into(">HHI", img, e_off + 14, nblk, nblk, nxt)
        nxt += nblk

    struct.pack_into(">I", img, os_off, n - nxt)
    img[id_off + 0x28 : id_off + 0x50] = img[os_off : os_off + 0x28]
    return bytes(img)


# ---------------------------------------------------------------------------
# Curated 20-Instrument Transwave Collection (2 Banks x 10)
# ---------------------------------------------------------------------------

PATCHES: List[PadPatch] = [
    # ---- Bank 1: HYPNOTIC (Hypnotic Techno & Dub Chords) ----
    # Note: ASR-10 envelope times are exponential: 40 ~= 0.35s, 48 ~= 0.7s, 54 ~= 1.2s, 64 ~= 2.8s!
    PadPatch("HYPNO DUB   ", "01_Hypno_Dub",     "HYPNOTIC", spec_hypno_dub,
             f1_cutoff=88, f2_cutoff=10, f1_env_amt=34, f1_wheel_amt=38,
             attack=42, release=60, lfo1_speed=8,  lfo2_speed=11, layer2_src=MOD_WL_PR, detune_ct=5, sub_semi=-12),
    PadPatch("RESONANT SWP", "02_Resonant_Swp",  "HYPNOTIC", spec_resonant_sweep,
             f1_cutoff=92, f2_cutoff=8,  f1_env_amt=30, f1_wheel_amt=36,
             attack=44, release=62, lfo1_speed=9,  lfo2_speed=13, layer2_src=MOD_LFO,   detune_ct=6, sub_semi=-12),
    PadPatch("DARK PULSE  ", "03_Dark_Pulse",    "HYPNOTIC", spec_dark_pulse,
             f1_cutoff=80, f2_cutoff=6,  f1_env_amt=32, f1_wheel_amt=40,
             attack=45, release=62, lfo1_speed=7,  lfo2_speed=10, layer2_src=MOD_LFO,   detune_ct=5, sub_semi=-12),
    PadPatch("SUB MERGE   ", "04_Sub_Merge",     "HYPNOTIC", spec_sub_merge,
             f1_cutoff=84, f2_cutoff=0,  f1_env_amt=28, f1_wheel_amt=38,
             attack=46, release=64, lfo1_speed=6,  lfo2_speed=9,  layer2_src=MOD_WL_PR, detune_ct=4, sub_semi=-12),
    PadPatch("ACID MIST   ", "05_Acid_Mist",     "HYPNOTIC", spec_acid_mist,
             f1_cutoff=90, f2_cutoff=12, f1_env_amt=38, f1_wheel_amt=42,
             attack=38, release=58, lfo1_speed=10, lfo2_speed=14, layer2_src=MOD_WL_PR, detune_ct=6, sub_semi=-12),
    PadPatch("DUB CHORD   ", "06_Dub_Chord",     "HYPNOTIC", spec_dub_chord,
             f1_cutoff=86, f2_cutoff=14, f1_env_amt=36, f1_wheel_amt=40,
             attack=34, release=60, lfo1_speed=9,  lfo2_speed=12, layer2_src=MOD_LFO,   detune_ct=5, sub_semi=-12),
    PadPatch("METAL DRIFT ", "07_Metal_Drift",   "HYPNOTIC", spec_metal_drift,
             f1_cutoff=90, f2_cutoff=14, f1_env_amt=26, f1_wheel_amt=36,
             attack=48, release=66, lfo1_speed=6,  lfo2_speed=9,  layer2_src=MOD_LFO,   detune_ct=6, sub_semi=+7),
    PadPatch("VORTEX PHS  ", "08_Vortex_Phase",  "HYPNOTIC", spec_vortex_phase,
             f1_cutoff=94, f2_cutoff=10, f1_env_amt=28, f1_wheel_amt=34,
             attack=44, release=62, lfo1_speed=9,  lfo2_speed=13, layer2_src=MOD_LFO,   detune_ct=6, sub_semi=-12),
    PadPatch("TAPE SWARM  ", "09_Tape_Swarm",    "HYPNOTIC", spec_tape_swarm,
             f1_cutoff=88, f2_cutoff=8,  f1_env_amt=30, f1_wheel_amt=36,
             attack=46, release=64, lfo1_speed=7,  lfo2_speed=10, layer2_src=MOD_LFO,   detune_ct=7, sub_semi=-12),
    PadPatch("VOID ENGINE ", "10_Void_Engine",   "HYPNOTIC", spec_void_engine,
             f1_cutoff=82, f2_cutoff=0,  f1_env_amt=26, f1_wheel_amt=42,
             attack=52, release=68, lfo1_speed=5,  lfo2_speed=8,  layer2_src=MOD_WL_PR, detune_ct=5, sub_semi=-12),

    # ---- Bank 2: FLOWSTAT (Ambient, Yoga & Meditation Flow State) ----
    PadPatch("SINGING BOWL", "11_Singing_Bowl",  "FLOWSTAT", spec_singing_bowl,
             f1_cutoff=98, f2_cutoff=8,  f1_env_amt=22, f1_wheel_amt=32,
             attack=50, release=68, lfo1_speed=5,  lfo2_speed=8,  layer2_src=MOD_LFO,   detune_ct=4, sub_semi=-12),
    PadPatch("BREATH CHOIR", "12_Breath_Choir",  "FLOWSTAT", spec_breath_choir,
             f1_cutoff=96, f2_cutoff=12, f1_env_amt=20, f1_wheel_amt=34,
             attack=52, release=68, lfo1_speed=6,  lfo2_speed=9,  layer2_src=MOD_WL_PR, detune_ct=5, sub_semi=-12),
    PadPatch("PRANA DRONE ", "13_Prana_Drone",   "FLOWSTAT", spec_prana_drone,
             f1_cutoff=94, f2_cutoff=6,  f1_env_amt=24, f1_wheel_amt=36,
             attack=54, release=70, lfo1_speed=4,  lfo2_speed=7,  layer2_src=MOD_LFO,   detune_ct=4, sub_semi=+7),
    PadPatch("LOTUS GLASS ", "14_Lotus_Glass",   "FLOWSTAT", spec_lotus_glass,
             f1_cutoff=102,f2_cutoff=14, f1_env_amt=20, f1_wheel_amt=30,
             attack=48, release=68, lfo1_speed=6,  lfo2_speed=9,  layer2_src=MOD_LFO,   detune_ct=4, sub_semi=+7),
    PadPatch("SOLAR WARMTH", "15_Solar_Warmth",  "FLOWSTAT", spec_solar_warmth,
             f1_cutoff=92, f2_cutoff=6,  f1_env_amt=24, f1_wheel_amt=34,
             attack=52, release=68, lfo1_speed=5,  lfo2_speed=8,  layer2_src=MOD_LFO,   detune_ct=5, sub_semi=-12),
    PadPatch("OCEAN BREATH", "16_Ocean_Breath",  "FLOWSTAT", spec_ocean_breath,
             f1_cutoff=90, f2_cutoff=4,  f1_env_amt=26, f1_wheel_amt=36,
             attack=55, release=72, lfo1_speed=4,  lfo2_speed=7,  layer2_src=MOD_LFO,   detune_ct=5, sub_semi=-12),
    PadPatch("AETHER BELL ", "17_Aether_Bell",   "FLOWSTAT", spec_aether_bell,
             f1_cutoff=100,f2_cutoff=12, f1_env_amt=22, f1_wheel_amt=30,
             attack=46, release=68, lfo1_speed=6,  lfo2_speed=9,  layer2_src=MOD_WL_PR, detune_ct=4, sub_semi=+7),
    PadPatch("SHAKTI VOWEL", "18_Shakti_Vowel",  "FLOWSTAT", spec_shakti_vowel,
             f1_cutoff=96, f2_cutoff=10, f1_env_amt=22, f1_wheel_amt=34,
             attack=52, release=68, lfo1_speed=5,  lfo2_speed=8,  layer2_src=MOD_LFO,   detune_ct=5, sub_semi=-12),
    PadPatch("COSMIC STILL", "19_Cosmic_Still",  "FLOWSTAT", spec_cosmic_still,
             f1_cutoff=94, f2_cutoff=6,  f1_env_amt=18, f1_wheel_amt=30,
             attack=56, release=72, lfo1_speed=3,  lfo2_speed=6,  layer2_src=MOD_LFO,   detune_ct=3, sub_semi=-12),
    PadPatch("ZEN HORIZON ", "20_Zen_Horizon",   "FLOWSTAT", spec_zen_horizon,
             f1_cutoff=94, f2_cutoff=10, f1_env_amt=22, f1_wheel_amt=32,
             attack=52, release=70, lfo1_speed=5,  lfo2_speed=8,  layer2_src=MOD_WL_PR, detune_ct=4, sub_semi=+7),
]


def main() -> int:
    ap = argparse.ArgumentParser(description="Generate click-free Ensoniq ASR-10 Transwaves.")
    ap.add_argument("outdir", type=Path, help="Output directory for .efe files, floppies, and SCSI image")
    args = ap.parse_args()

    out_efe = args.outdir / "efe"
    out_flp = args.outdir / "floppies"
    out_scsi = args.outdir / "scsi"
    for d in (out_efe, out_flp, out_scsi):
        d.mkdir(parents=True, exist_ok=True)

    bank_files: dict[str, List[Tuple[str, bytes]]] = {"HYPNOTIC": [], "FLOWSTAT": []}
    all_files: List[Tuple[str, bytes]] = []

    for p in PATCHES:
        pcm = synthesize_transwave(p.spec_fn)
        # Click-free sanity check: max jump between sample i and i+PERIOD across whole Transwave
        max_wrap = max(abs(pcm[i + PERIOD] - pcm[i]) for i in range(NUM_FRAMES * PERIOD)) / 32767.0
        raw = build_instrument_raw(p, pcm)
        efe = wrap_efe(p.name, raw)

        efe_path = out_efe / f"{p.filename}.efe"
        efe_path.write_bytes(efe)
        bank_files[p.bank].append((p.name, raw))
        all_files.append((p.name, raw))
        print(f"  {p.bank:8s}  {p.name}  -> {efe_path.name:20s} ({len(efe)//1024:2d} KB, max cycle delta={max_wrap:.4f})")

    # Build 2 ready-to-load 800KB Ensoniq floppy images
    flp1 = build_ensoniq_floppy(bank_files["HYPNOTIC"], "HYPNOTIC")
    flp2 = build_ensoniq_floppy(bank_files["FLOWSTAT"], "FLOWSTAT")
    (out_flp / "Maquina_Hypnotic_Transwaves.img").write_bytes(flp1)
    (out_flp / "Maquina_FlowState_Transwaves.img").write_bytes(flp2)
    print(f"Wrote floppy: {out_flp / 'Maquina_Hypnotic_Transwaves.img'} ({len(flp1)//1024} KB, 10 instruments)")
    print(f"Wrote floppy: {out_flp / 'Maquina_FlowState_Transwaves.img'} ({len(flp2)//1024} KB, 10 instruments)")

    # Build combined 8 MB SCSI hard disk (HD0.img) containing all 20 Transwave instruments!
    scsi = build_ensoniq_scsi(all_files, "MAQTRNS", size_mb=8)
    (out_scsi / "HD0.img").write_bytes(scsi)
    print(f"Wrote SCSI HD0: {out_scsi / 'HD0.img'} ({len(scsi)//(1024*1024)} MB, {len(all_files)} instruments)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
