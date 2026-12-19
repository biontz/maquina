// ElektronMachines.hpp - Machine IDs, authentic hardware P1..P8 parameter labels,
// and plugin family metadata for all 11 Maquina Elektron plugins (MD OS 1.63 & MM OS 1.32b).
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include "VoiceTypes.hpp"

namespace maquina {
namespace elektron {

enum class PluginKind : uint8_t {
    DrumTrx = 0,
    DrumEfm,
    DrumE12,
    DrumPi,
    DrumFx,
    MonoSw,
    MonoSid,
    MonoFm,
    MonoVo,
    MonoDigi,
    MonoFx,
    DrumAll,
    MonoAll,
    Count
};

inline constexpr const char* kMdTrackNames[16] = {
    "BD", "SD", "HT", "MT", "LT", "CP", "RS", "CB",
    "CH", "OH", "RC", "CC", "M1", "M2", "M3", "M4"
};

inline constexpr const char* kMmTrackNames[6] = {
    "T1", "T2", "T3", "T4", "T5", "T6"
};

struct MachineSpec {
    uint8_t hwId;             // Elektron SysEx 0x5B machine ID
    const char* shortName;    // e.g. "TRX-BD", "SID-6581"
    const char* displayName;  // e.g. "Bass Drum", "SID 6581"
    const char* pLabels[8];   // Authentic 4-5 char hardware parameter names for P1..P8
    uint8_t pDefaults[8];     // Musical default values (0..127)
};

// -----------------------------------------------------------------------------
// Machinedrum OS 1.63 — TRX (13 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kTrxMachines[] = {
    { 16, "TRX-BD", "Bass Drum",    { "PTCH", "DEC",  "RAMP", "RDEC", "STRT", "NOIS", "HARM", "CLIP" }, { 48, 64, 48, 32, 48, 12, 24,  0 } },
    { 28, "TRX-B2", "Bass Drum 2",  { "PTCH", "DEC",  "RAMP", "HOLD", "TICK", "NOIS", "DIRT", "DIST" }, { 40, 72, 52, 24, 40,  8,  0, 16 } },
    { 17, "TRX-SD", "Snare Drum",   { "PTCH", "DEC",  "BUMP", "BENV", "SNAP", "TONE", "TUNE", "CLIP" }, { 64, 56, 36, 40, 88, 64, 64,  0 } },
    { 18, "TRX-XT", "Tom",          { "PTCH", "DEC",  "RAMP", "RDEC", "DAMP", "DIST", "DTYP", "—"    }, { 56, 64, 40, 44, 24,  0, 32,  0 } },
    { 19, "TRX-CP", "Clap",         { "CLPY", "TONE", "HARD", "RICH", "RATE", "ROOM", "RSIZ", "RTUN" }, { 64, 72, 64, 48, 56, 36, 52, 64 } },
    { 20, "TRX-RS", "Rimshot",      { "PTCH", "DEC",  "DIST", "—",    "—",    "—",    "—",    "—"    }, { 64, 48, 16,  0,  0,  0,  0,  0 } },
    { 21, "TRX-CB", "Cowbell",      { "PTCH", "DEC",  "ENH",  "DAMP", "—",    "—",    "—",    "—"    }, { 64, 56, 48, 24,  0,  0,  0,  0 } },
    { 22, "TRX-CH", "Closed Hat",   { "GAP",  "DEC",  "HPF",  "LPF",  "MTAL", "—",    "—",    "—"    }, { 32, 36, 56, 96, 64,  0,  0,  0 } },
    { 23, "TRX-OH", "Open Hat",     { "GAP",  "DEC",  "HPF",  "LPF",  "MTAL", "—",    "—",    "—"    }, { 32, 76, 48, 96, 64,  0,  0,  0 } },
    { 24, "TRX-CY", "Cymbal",       { "RICH", "DEC",  "TOP",  "TTUN", "SIZE", "PEAK", "—",    "—"    }, { 64, 84, 72, 64, 64, 48,  0,  0 } },
    { 25, "TRX-MA", "Maracas",      { "ATT",  "SUS",  "REV",  "DAMP", "RATL", "—",    "—",    "—"    }, { 16, 48,  0, 32, 64,  0,  0,  0 } },
    { 26, "TRX-CL", "Claves",       { "PTCH", "DEC",  "CLCK", "TONE", "—",    "—",    "—",    "—"    }, { 64, 44, 48, 64,  0,  0,  0,  0 } },
    { 27, "TRX-XC", "Conga",        { "PTCH", "DEC",  "RAMP", "RDEC", "DAMP", "DIST", "DTYP", "—"    }, { 60, 56, 36, 40, 28,  0, 32,  0 } },
};

// -----------------------------------------------------------------------------
// Machinedrum OS 1.63 — EFM (8 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kEfmMachines[] = {
    { 32, "EFM-BD", "FM Bass Drum", { "PTCH", "DEC",  "RAMP", "RDEC", "MOD",  "MFRQ", "MDEC", "MFB"  }, { 44, 68, 52, 32, 48, 40, 36, 16 } },
    { 33, "EFM-SD", "FM Snare",     { "PTCH", "DEC",  "NOIS", "NDEC", "MOD",  "MFRQ", "MDEC", "HPF"  }, { 60, 56, 76, 52, 56, 72, 44, 32 } },
    { 34, "EFM-XT", "FM Tom",       { "PTCH", "DEC",  "RAMP", "RDEC", "MOD",  "MFRQ", "MDEC", "MFB"  }, { 56, 64, 44, 44, 40, 56, 48, 12 } },
    { 35, "EFM-CP", "FM Clap",      { "PTCH", "DEC",  "CLAP", "RATE", "MOD",  "MFRQ", "MDEC", "HPF"  }, { 64, 60, 72, 56, 64, 80, 48, 40 } },
    { 36, "EFM-RS", "FM Rimshot",   { "PTCH", "DEC",  "MOD",  "HPF",  "SNAR", "SPTC", "SDEC", "SMOD" }, { 68, 40, 56, 40, 48, 64, 40, 48 } },
    { 37, "EFM-CB", "FM Cowbell",   { "PTCH", "DEC",  "SNAP", "FB",   "MOD",  "MFRQ", "MDEC", "—"    }, { 64, 52, 48, 36, 72, 76, 52,  0 } },
    { 38, "EFM-HH", "FM HiHat",     { "PTCH", "DEC",  "TREM", "TFRQ", "MOD",  "MFRQ", "MDEC", "FB"   }, { 72, 40, 24, 64, 96, 88, 64, 56 } },
    { 39, "EFM-CY", "FM Cymbal",    { "PTCH", "DEC",  "FB",   "HPF",  "MOD",  "MFRQ", "MDEC", "—"    }, { 68, 84, 64, 48, 96, 92, 80,  0 } },
};

// -----------------------------------------------------------------------------
// Machinedrum OS 1.63 — E12 (16 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kE12Machines[] = {
    { 48, "E12-BD", "12-bit Kick",  { "PTCH", "DEC",  "SNAP", "SPLN", "STRT", "RTRG", "RTIM", "BEND" }, { 64, 84, 32, 40,  0,  0, 32, 64 } },
    { 49, "E12-SD", "12-bit Snare", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80, 12, 16,  0,  0, 32, 64 } },
    { 50, "E12-HT", "12-bit HiTom", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80,  0,  0,  0,  0, 32, 64 } },
    { 51, "E12-LT", "12-bit LoTom", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 84,  0,  0,  0,  0, 32, 64 } },
    { 52, "E12-CP", "12-bit Clap",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80, 16,  8,  0,  0, 32, 64 } },
    { 53, "E12-RS", "12-bit Rim",   { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 72, 16,  8,  0,  0, 32, 64 } },
    { 54, "E12-CB", "12-bit Cowbl", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 76, 16,  8,  0,  0, 32, 64 } },
    { 55, "E12-CH", "12-bit CHat",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 64, 24,  8,  0,  0, 32, 64 } },
    { 56, "E12-OH", "12-bit OHat",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 88, 24,  8,  0,  0, 32, 64 } },
    { 57, "E12-RC", "12-bit Ride",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 96, 20,  8,  0,  0, 32, 64 } },
    { 58, "E12-CC", "12-bit Crash", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64,104, 20,  8,  0,  0, 32, 64 } },
    { 59, "E12-BR", "12-bit Brush", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 84, 16,  8,  0,  0, 32, 64 } },
    { 60, "E12-TA", "12-bit Tamb",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80, 24,  8,  0,  0, 32, 64 } },
    { 61, "E12-TR", "12-bit Tri",   { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 88, 20,  8,  0,  0, 32, 64 } },
    { 62, "E12-SH", "12-bit Shake", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 72, 24,  8,  0,  0, 32, 64 } },
    { 63, "E12-BC", "12-bit Bongo", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 76,  8,  0,  0,  0, 32, 64 } },
};

// -----------------------------------------------------------------------------
// Machinedrum OS 1.63 — P-I Physical Modeling (9 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kPiMachines[] = {
    { 64, "PI-BD", "Phys Kick",     { "PTCH", "DEC",  "HARD", "HAMR", "TENS", "DAMP", "SIZE", "POS"  }, { 44, 68, 72, 48, 40, 32, 64, 32 } },
    { 65, "PI-SD", "Phys Snare",    { "PTCH", "DEC",  "HARD", "TENS", "RVOL", "RDEC", "RING", "—"    }, { 64, 56, 76, 48, 84, 56, 36,  0 } },
    { 66, "PI-XT", "Phys Tom",      { "PTCH", "DEC",  "HARD", "HAMR", "TUNE", "DAMP", "SIZE", "POS"  }, { 56, 68, 64, 48, 64, 28, 64, 48 } },
    { 67, "PI-ML", "Metallica",     { "PTCH", "DEC",  "HARD", "TENS", "—",    "—",    "—",    "—"    }, { 64, 76, 72, 48,  0,  0,  0,  0 } },
    { 68, "PI-MA", "Phys Maracas",  { "DEC",  "GRNS", "GLEN", "SIZE", "HARD", "—",    "—",    "—"    }, { 56, 72, 48, 64, 64,  0,  0,  0 } },
    { 69, "PI-RS", "Phys Rimshot",  { "PTCH", "DEC",  "HARD", "TENS", "POS",  "—",    "—",    "—"    }, { 68, 44, 80, 52, 48,  0,  0,  0 } },
    { 70, "PI-RC", "Phys Ride",     { "PTCH", "DEC",  "HARD", "RING", "AG",   "AU",   "BR",   "GRAB" }, { 64, 92, 68, 64, 64, 64, 64,127 } },
    { 71, "PI-CC", "Phys Crash",    { "PTCH", "DEC",  "HARD", "RING", "AG",   "AU",   "BR",   "GRAB" }, { 64,100, 80, 72, 64, 64, 64,127 } },
    { 72, "PI-HH", "Phys HiHat",    { "PTCH", "DEC",  "CLSN", "RING", "AG",   "AU",   "BR",   "CLOS" }, { 68, 48, 48, 56, 64, 64, 64, 64 } },
};

// -----------------------------------------------------------------------------
// Machinedrum OS 1.63 — Drum FX Input Modes (3 stereo pairs: A on T1, B on T2)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kDrumFxModes[] = {
    { 80, "INP-G", "Input Gate",    { "VOL",  "GATE", "ATCK", "HLD",  "DEC",  "—",    "—",    "—"    }, {127,  0,  0,127,127,  0,  0,  0 } },
    { 82, "INP-F", "Input Filter",  { "ALEV", "GATE", "FATK", "FHLD", "FDEC", "FDPH", "FFRQ", "FQ"   }, {127,  0,  0,127,127, 48, 64, 32 } },
    { 84, "INP-E", "Input Env",     { "AVOL", "AHLD", "ADEC", "FQ",   "FDPH", "FHLD", "FDEC", "—"    }, {127,127,127, 24, 32,127,127,  0 } },
};

// -----------------------------------------------------------------------------
// Monomachine OS 1.32b — SuperWave (3 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kMonoSwMachines[] = {
    {  4, "SWAVE-SAW", "SuperWave Saw",   { "UNIL", "UNIW", "UNIX", "SUBX", "SUB1", "SUB2", "TUNE", "—"    }, { 64, 48, 32,  0,  0,  0, 64,  0 } },
    {  5, "SWAVE-PUL", "SuperWave Pulse", { "PW",   "PWM",  "PWAD", "PWRS", "SUB1", "SUB2", "TUNE", "—"    }, { 64, 24, 32,  0,  0,  0, 64,  0 } },
    { 14, "SWAVE-ENS", "SuperWave Ens",   { "PT1",  "PT2",  "PT3",  "PT4",  "UNIL", "UNIW", "TUNE", "—"    }, { 64, 68, 71, 76, 48, 32, 64,  0 } },
};

// -----------------------------------------------------------------------------
// Monomachine OS 1.32b — SID (1 model)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kMonoSidMachines[] = {
    {  3, "SID-6581", "SID 6581",         { "WAVE", "PW",   "PWAD", "PWSW", "MOD",  "SFRQ", "SYNC", "ARP"  }, {  2, 64, 24, 32,  0, 64,  0,  0 } },
};

// -----------------------------------------------------------------------------
// Monomachine OS 1.32b — FM+ (3 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kMonoFmMachines[] = {
    {  8, "FM+-STAT", "FM+ Static",       { "MULT", "MOD",  "DEC",  "FB",   "TONE", "DTUN", "MIX",  "LEV"  }, { 32, 64, 64, 24, 64, 64, 64,110 } },
    {  9, "FM+-PAR",  "FM+ Parallel",     { "MLT1", "MLT2", "MOD1", "MOD2", "DEC1", "DEC2", "MIX",  "LEV"  }, { 32, 48, 56, 48, 64, 56, 64,110 } },
    { 10, "FM+-DYN",  "FM+ Dynamic",      { "MLT1", "MLT2", "MOD1", "MOD2", "DEC1", "DEC2", "FB",   "LEV"  }, { 32, 64, 64, 52, 64, 48, 24,110 } },
};

// -----------------------------------------------------------------------------
// Monomachine OS 1.32b — VO (1 model)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kMonoVoMachines[] = {
    { 11, "VO-6", "VO-6 Formant",         { "CONS", "CLEN", "CVOL", "VOC1", "VOC2", "VLEN", "VVOL", "FMNT" }, {  0, 32, 64, 32, 64, 64,110, 64 } },
};

// -----------------------------------------------------------------------------
// Monomachine OS 1.32b — DigiPro (4 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kMonoDigiMachines[] = {
    {  6, "DPRO-WAVE", "DigiPro Wave",    { "WAVE", "FINE", "MOD",  "DEC",  "FB",   "DTUN", "NOIS", "LEV"  }, {  0, 64,  0, 64,  0, 64,  0,110 } },
    {  7, "DPRO-BBOX", "DigiPro BeatBox", { "DRUM", "PTCH", "DEC",  "STRT", "RTRG", "RTIM", "NOIS", "LEV"  }, {  0, 64, 80,  0,  0, 32,  0,110 } },
    { 32, "DPRO-DDRW", "DigiPro DblDraw", { "WAV1", "WAV2", "MIX",  "STRT", "BRR",  "DTUN", "SUB",  "LEV"  }, {  0,  8, 64,  0,  0, 64,  0,110 } },
    { 33, "DPRO-DENS", "DigiPro Ens",     { "PT1",  "PT2",  "PT3",  "PT4",  "WAV1", "WAV2", "MIX",  "LEV"  }, { 64, 68, 71, 76,  0,  4, 64,110 } },
};

// -----------------------------------------------------------------------------
// Monomachine OS 1.32b — FX Machines (7 models)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kMonoFxMachines[] = {
    { 12, "FX-THRU", "FX Thru",           { "INP",  "—",    "—",    "—",    "—",    "—",    "—",    "LEV"  }, {127,  0,  0,  0,  0,  0,  0,127 } },
    { 13, "FX-REV",  "Gatebox Reverb",    { "SIZE", "DEC",  "DAMP", "HPF",  "LPF",  "PRED", "MIX",  "LEV"  }, { 72, 76, 48, 16,104, 24, 64,127 } },
    { 15, "FX-CHOR", "FX Chorus",         { "DPTH", "SPD",  "FB",   "WID",  "HPF",  "LPF",  "MIX",  "LEV"  }, { 64, 40, 32, 96, 12,116, 64,127 } },
    { 16, "FX-DYN",  "FX Dynamix",        { "TRSH", "RAT",  "ATK",  "REL",  "GAIN", "HPF",  "MIX",  "LEV"  }, { 64, 48, 24, 56, 72, 16,127,127 } },
    { 17, "FX-RING", "FX RingMod",        { "FREQ", "FINE", "WAVE", "MOD",  "FB",   "LPF",  "MIX",  "LEV"  }, { 64, 64,  0, 64,  0,112, 80,127 } },
    { 18, "FX-PHAS", "FX Phaser",         { "DPTH", "SPD",  "FB",   "CNTR", "WID",  "STG",  "MIX",  "LEV"  }, { 72, 36, 64, 64, 80, 64, 80,127 } },
    { 19, "FX-FLNG", "FX Flanger",        { "DPTH", "SPD",  "FB",   "DEL",  "WID",  "HPF",  "MIX",  "LEV"  }, { 72, 32, 64, 48, 80, 16, 80,127 } },
};

// -----------------------------------------------------------------------------
// All-in-One Machinedrum OS 1.63 — Full 49-machine catalog (OFF + GND + TRX + EFM + E12 + P-I)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kAllDrumMachines[] = {
    {  0, "OFF",    "Empty Track",  { "—",    "—",    "—",    "—",    "—",    "—",    "—",    "—"    }, {  0,  0,  0,  0,  0,  0,  0,  0 } },
    {  1, "GND-SN", "GND Sine",     { "PTCH", "DEC",  "RAMP", "RDEC", "—",    "—",    "—",    "—"    }, { 48, 64, 32, 32,  0,  0,  0,  0 } },
    {  2, "GND-NS", "GND Noise",    { "DEC",  "—",    "—",    "—",    "—",    "—",    "—",    "—"    }, { 48,  0,  0,  0,  0,  0,  0,  0 } },
    // TRX (13)
    { 16, "TRX-BD", "Bass Drum",    { "PTCH", "DEC",  "RAMP", "RDEC", "STRT", "NOIS", "HARM", "CLIP" }, { 48, 64, 48, 32, 48, 12, 24,  0 } },
    { 28, "TRX-B2", "Bass Drum 2",  { "PTCH", "DEC",  "RAMP", "HOLD", "TICK", "NOIS", "DIRT", "DIST" }, { 40, 72, 52, 24, 40,  8,  0, 16 } },
    { 17, "TRX-SD", "Snare Drum",   { "PTCH", "DEC",  "BUMP", "BENV", "SNAP", "TONE", "TUNE", "CLIP" }, { 64, 56, 36, 40, 88, 64, 64,  0 } },
    { 18, "TRX-XT", "Tom",          { "PTCH", "DEC",  "RAMP", "RDEC", "DAMP", "DIST", "DTYP", "—"    }, { 56, 64, 40, 44, 24,  0, 32,  0 } },
    { 19, "TRX-CP", "Clap",         { "CLPY", "TONE", "HARD", "RICH", "RATE", "ROOM", "RSIZ", "RTUN" }, { 64, 72, 64, 48, 56, 36, 52, 64 } },
    { 20, "TRX-RS", "Rimshot",      { "PTCH", "DEC",  "DIST", "—",    "—",    "—",    "—",    "—"    }, { 64, 48, 16,  0,  0,  0,  0,  0 } },
    { 21, "TRX-CB", "Cowbell",      { "PTCH", "DEC",  "ENH",  "DAMP", "—",    "—",    "—",    "—"    }, { 64, 56, 48, 24,  0,  0,  0,  0 } },
    { 22, "TRX-CH", "Closed Hat",   { "GAP",  "DEC",  "HPF",  "LPF",  "MTAL", "—",    "—",    "—"    }, { 32, 36, 56, 96, 64,  0,  0,  0 } },
    { 23, "TRX-OH", "Open Hat",     { "GAP",  "DEC",  "HPF",  "LPF",  "MTAL", "—",    "—",    "—"    }, { 32, 76, 48, 96, 64,  0,  0,  0 } },
    { 24, "TRX-CY", "Cymbal",       { "RICH", "DEC",  "TOP",  "TTUN", "SIZE", "PEAK", "—",    "—"    }, { 64, 84, 72, 64, 64, 48,  0,  0 } },
    { 25, "TRX-MA", "Maracas",      { "ATT",  "SUS",  "REV",  "DAMP", "RATL", "—",    "—",    "—"    }, { 16, 48,  0, 32, 64,  0,  0,  0 } },
    { 26, "TRX-CL", "Claves",       { "PTCH", "DEC",  "CLCK", "TONE", "—",    "—",    "—",    "—"    }, { 64, 44, 48, 64,  0,  0,  0,  0 } },
    { 27, "TRX-XC", "Conga",        { "PTCH", "DEC",  "RAMP", "RDEC", "DAMP", "DIST", "DTYP", "—"    }, { 60, 56, 36, 40, 28,  0, 32,  0 } },
    // EFM (8)
    { 32, "EFM-BD", "FM Bass Drum", { "PTCH", "DEC",  "RAMP", "RDEC", "MOD",  "MFRQ", "MDEC", "MFB"  }, { 44, 68, 52, 32, 48, 40, 36, 16 } },
    { 33, "EFM-SD", "FM Snare",     { "PTCH", "DEC",  "NOIS", "NDEC", "MOD",  "MFRQ", "MDEC", "HPF"  }, { 60, 56, 76, 52, 56, 72, 44, 32 } },
    { 34, "EFM-XT", "FM Tom",       { "PTCH", "DEC",  "RAMP", "RDEC", "MOD",  "MFRQ", "MDEC", "MFB"  }, { 56, 64, 44, 44, 40, 56, 48, 12 } },
    { 35, "EFM-CP", "FM Clap",      { "PTCH", "DEC",  "CLAP", "RATE", "MOD",  "MFRQ", "MDEC", "HPF"  }, { 64, 60, 72, 56, 64, 80, 48, 40 } },
    { 36, "EFM-RS", "FM Rimshot",   { "PTCH", "DEC",  "MOD",  "HPF",  "SNAR", "SPTC", "SDEC", "SMOD" }, { 68, 40, 56, 40, 48, 64, 40, 48 } },
    { 37, "EFM-CB", "FM Cowbell",   { "PTCH", "DEC",  "SNAP", "FB",   "MOD",  "MFRQ", "MDEC", "—"    }, { 64, 52, 48, 36, 72, 76, 52,  0 } },
    { 38, "EFM-HH", "FM HiHat",     { "PTCH", "DEC",  "TREM", "TFRQ", "MOD",  "MFRQ", "MDEC", "FB"   }, { 72, 40, 24, 64, 96, 88, 64, 56 } },
    { 39, "EFM-CY", "FM Cymbal",    { "PTCH", "DEC",  "FB",   "HPF",  "MOD",  "MFRQ", "MDEC", "—"    }, { 68, 84, 64, 48, 96, 92, 80,  0 } },
    // E12 (16)
    { 48, "E12-BD", "12-bit Kick",  { "PTCH", "DEC",  "SNAP", "SPLN", "STRT", "RTRG", "RTIM", "BEND" }, { 64, 84, 32, 40,  0,  0, 32, 64 } },
    { 49, "E12-SD", "12-bit Snare", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80, 12, 16,  0,  0, 32, 64 } },
    { 50, "E12-HT", "12-bit HiTom", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80,  0,  0,  0,  0, 32, 64 } },
    { 51, "E12-LT", "12-bit LoTom", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 84,  0,  0,  0,  0, 32, 64 } },
    { 52, "E12-CP", "12-bit Clap",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80, 16,  8,  0,  0, 32, 64 } },
    { 53, "E12-RS", "12-bit Rim",   { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 72, 16,  8,  0,  0, 32, 64 } },
    { 54, "E12-CB", "12-bit Cowbl", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 76, 16,  8,  0,  0, 32, 64 } },
    { 55, "E12-CH", "12-bit CHat",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 64, 24,  8,  0,  0, 32, 64 } },
    { 56, "E12-OH", "12-bit OHat",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 88, 24,  8,  0,  0, 32, 64 } },
    { 57, "E12-RC", "12-bit Ride",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 96, 20,  8,  0,  0, 32, 64 } },
    { 58, "E12-CC", "12-bit Crash", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64,104, 20,  8,  0,  0, 32, 64 } },
    { 59, "E12-BR", "12-bit Brush", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 84, 16,  8,  0,  0, 32, 64 } },
    { 60, "E12-TA", "12-bit Tamb",  { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 80, 24,  8,  0,  0, 32, 64 } },
    { 61, "E12-TR", "12-bit Tri",   { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 88, 20,  8,  0,  0, 32, 64 } },
    { 62, "E12-SH", "12-bit Shake", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 72, 24,  8,  0,  0, 32, 64 } },
    { 63, "E12-BC", "12-bit Bongo", { "PTCH", "DEC",  "HP",   "HPQ",  "STRT", "RTRG", "RTIM", "BEND" }, { 64, 76,  8,  0,  0,  0, 32, 64 } },
    // P-I (9)
    { 64, "PI-BD",  "Phys Kick",    { "PTCH", "DEC",  "HARD", "HAMR", "TENS", "DAMP", "SIZE", "POS"  }, { 44, 68, 72, 48, 40, 32, 64, 32 } },
    { 65, "PI-SD",  "Phys Snare",   { "PTCH", "DEC",  "HARD", "TENS", "RVOL", "RDEC", "RING", "—"    }, { 64, 56, 76, 48, 84, 56, 36,  0 } },
    { 66, "PI-XT",  "Phys Tom",     { "PTCH", "DEC",  "HARD", "HAMR", "TUNE", "DAMP", "SIZE", "POS"  }, { 56, 68, 64, 48, 64, 28, 64, 48 } },
    { 67, "PI-ML",  "Metallica",    { "PTCH", "DEC",  "HARD", "TENS", "—",    "—",    "—",    "—"    }, { 64, 76, 72, 48,  0,  0,  0,  0 } },
    { 68, "PI-MA",  "Phys Maracas", { "DEC",  "GRNS", "GLEN", "SIZE", "HARD", "—",    "—",    "—"    }, { 56, 72, 48, 64, 64,  0,  0,  0 } },
    { 69, "PI-RS",  "Phys Rimshot", { "PTCH", "DEC",  "HARD", "TENS", "POS",  "—",    "—",    "—"    }, { 68, 44, 80, 52, 48,  0,  0,  0 } },
    { 70, "PI-RC",  "Phys Ride",    { "PTCH", "DEC",  "HARD", "RING", "AG",   "AU",   "BR",   "GRAB" }, { 64, 92, 68, 64, 64, 64, 64,127 } },
    { 71, "PI-CC",  "Phys Crash",   { "PTCH", "DEC",  "HARD", "RING", "AG",   "AU",   "BR",   "GRAB" }, { 64,100, 80, 72, 64, 64, 64,127 } },
    { 72, "PI-HH",  "Phys HiHat",   { "PTCH", "DEC",  "CLSN", "RING", "AG",   "AU",   "BR",   "CLOS" }, { 68, 48, 48, 56, 64, 64, 64, 64 } },
};

// -----------------------------------------------------------------------------
// All-in-One Monomachine OS 1.32b — Full 20-machine catalog (OFF + Synths + FX)
// -----------------------------------------------------------------------------
inline constexpr MachineSpec kAllMonoMachines[] = {
    {  0, "OFF",       "Empty Track",     { "—",    "—",    "—",    "—",    "—",    "—",    "—",    "—"    }, {  0,  0,  0,  0,  0,  0,  0,  0 } },
    {  4, "SWAVE-SAW", "SuperWave Saw",   { "UNIL", "UNIW", "UNIX", "SUBX", "SUB1", "SUB2", "TUNE", "—"    }, { 64, 48, 32,  0,  0,  0, 64,  0 } },
    {  5, "SWAVE-PUL", "SuperWave Pulse", { "PW",   "PWM",  "PWAD", "PWRS", "SUB1", "SUB2", "TUNE", "—"    }, { 64, 24, 32,  0,  0,  0, 64,  0 } },
    { 14, "SWAVE-ENS", "SuperWave Ens",   { "PT1",  "PT2",  "PT3",  "PT4",  "UNIL", "UNIW", "TUNE", "—"    }, { 64, 68, 71, 76, 48, 32, 64,  0 } },
    {  3, "SID-6581",  "SID 6581",        { "WAVE", "PW",   "PWAD", "PWSW", "MOD",  "SFRQ", "SYNC", "ARP"  }, {  2, 64, 24, 32,  0, 64,  0,  0 } },
    {  8, "FM+-STAT",  "FM+ Static",      { "MULT", "MOD",  "DEC",  "FB",   "TONE", "DTUN", "MIX",  "LEV"  }, { 32, 64, 64, 24, 64, 64, 64,110 } },
    {  9, "FM+-PAR",   "FM+ Parallel",    { "MLT1", "MLT2", "MOD1", "MOD2", "DEC1", "DEC2", "MIX",  "LEV"  }, { 32, 48, 56, 48, 64, 56, 64,110 } },
    { 10, "FM+-DYN",   "FM+ Dynamic",     { "MLT1", "MLT2", "MOD1", "MOD2", "DEC1", "DEC2", "FB",   "LEV"  }, { 32, 64, 64, 52, 64, 48, 24,110 } },
    { 11, "VO-6",      "VO-6 Formant",    { "CONS", "CLEN", "CVOL", "VOC1", "VOC2", "VLEN", "VVOL", "FMNT" }, {  0, 32, 64, 32, 64, 64,110, 64 } },
    {  6, "DPRO-WAVE", "DigiPro Wave",    { "WAVE", "FINE", "MOD",  "DEC",  "FB",   "DTUN", "NOIS", "LEV"  }, {  0, 64,  0, 64,  0, 64,  0,110 } },
    {  7, "DPRO-BBOX", "DigiPro BeatBox", { "DRUM", "PTCH", "DEC",  "STRT", "RTRG", "RTIM", "NOIS", "LEV"  }, {  0, 64, 80,  0,  0, 32,  0,110 } },
    { 32, "DPRO-DDRW", "DigiPro DblDraw", { "WAV1", "WAV2", "MIX",  "STRT", "BRR",  "DTUN", "SUB",  "LEV"  }, {  0,  8, 64,  0,  0, 64,  0,110 } },
    { 33, "DPRO-DENS", "DigiPro Ens",     { "PT1",  "PT2",  "PT3",  "PT4",  "WAV1", "WAV2", "MIX",  "LEV"  }, { 64, 68, 71, 76,  0,  4, 64,110 } },
    { 12, "FX-THRU",   "FX Thru",         { "INP",  "—",    "—",    "—",    "—",    "—",    "—",    "LEV"  }, {127,  0,  0,  0,  0,  0,  0,127 } },
    { 13, "FX-REV",    "Gatebox Reverb",  { "SIZE", "DEC",  "DAMP", "HPF",  "LPF",  "PRED", "MIX",  "LEV"  }, { 72, 76, 48, 16,104, 24, 64,127 } },
    { 15, "FX-CHOR",   "FX Chorus",       { "DPTH", "SPD",  "FB",   "WID",  "HPF",  "LPF",  "MIX",  "LEV"  }, { 64, 40, 32, 96, 12,116, 64,127 } },
    { 16, "FX-DYN",    "FX Dynamix",      { "TRSH", "RAT",  "ATK",  "REL",  "GAIN", "HPF",  "MIX",  "LEV"  }, { 64, 48, 24, 56, 72, 16,127,127 } },
    { 17, "FX-RING",   "FX RingMod",      { "FREQ", "FINE", "WAVE", "MOD",  "FB",   "LPF",  "MIX",  "LEV"  }, { 64, 64,  0, 64,  0,112, 80,127 } },
    { 18, "FX-PHAS",   "FX Phaser",       { "DPTH", "SPD",  "FB",   "CNTR", "WID",  "STG",  "MIX",  "LEV"  }, { 72, 36, 64, 64, 80, 64, 80,127 } },
    { 19, "FX-FLNG",   "FX Flanger",      { "DPTH", "SPD",  "FB",   "DEL",  "WID",  "HPF",  "MIX",  "LEV"  }, { 72, 32, 64, 48, 80, 16, 80,127 } },
};

inline bool isDrumKind(PluginKind k)
{
    return k <= PluginKind::DrumFx || k == PluginKind::DrumAll;
}

inline bool isFxKind(PluginKind k)
{
    return k == PluginKind::DrumFx || k == PluginKind::MonoFx;
}

inline bool isMultiTrackKind(PluginKind k)
{
    return k == PluginKind::DrumAll || k == PluginKind::MonoAll;
}

inline int numTracksForKind(PluginKind k)
{
    if (k == PluginKind::DrumAll) return 16;
    if (k == PluginKind::MonoAll) return 6;
    return 1;
}

inline const MachineSpec* machineTable(PluginKind k, int& count)
{
    switch (k) {
    case PluginKind::DrumTrx:  count = int(sizeof(kTrxMachines) / sizeof(kTrxMachines[0])); return kTrxMachines;
    case PluginKind::DrumEfm:  count = int(sizeof(kEfmMachines) / sizeof(kEfmMachines[0])); return kEfmMachines;
    case PluginKind::DrumE12:  count = int(sizeof(kE12Machines) / sizeof(kE12Machines[0])); return kE12Machines;
    case PluginKind::DrumPi:   count = int(sizeof(kPiMachines) / sizeof(kPiMachines[0])); return kPiMachines;
    case PluginKind::DrumFx:   count = int(sizeof(kDrumFxModes) / sizeof(kDrumFxModes[0])); return kDrumFxModes;
    case PluginKind::MonoSw:   count = int(sizeof(kMonoSwMachines) / sizeof(kMonoSwMachines[0])); return kMonoSwMachines;
    case PluginKind::MonoSid:  count = int(sizeof(kMonoSidMachines) / sizeof(kMonoSidMachines[0])); return kMonoSidMachines;
    case PluginKind::MonoFm:   count = int(sizeof(kMonoFmMachines) / sizeof(kMonoFmMachines[0])); return kMonoFmMachines;
    case PluginKind::MonoVo:   count = int(sizeof(kMonoVoMachines) / sizeof(kMonoVoMachines[0])); return kMonoVoMachines;
    case PluginKind::MonoDigi: count = int(sizeof(kMonoDigiMachines) / sizeof(kMonoDigiMachines[0])); return kMonoDigiMachines;
    case PluginKind::MonoFx:   count = int(sizeof(kMonoFxMachines) / sizeof(kMonoFxMachines[0])); return kMonoFxMachines;
    case PluginKind::DrumAll:  count = int(sizeof(kAllDrumMachines) / sizeof(kAllDrumMachines[0])); return kAllDrumMachines;
    case PluginKind::MonoAll:  count = int(sizeof(kAllMonoMachines) / sizeof(kAllMonoMachines[0])); return kAllMonoMachines;
    default: count = 0; return nullptr;
    }
}

inline const MachineSpec& machineSpec(PluginKind k, int modelIdx)
{
    int n = 0;
    const MachineSpec* tbl = machineTable(k, n);
    if (modelIdx < 0) modelIdx = 0;
    if (modelIdx >= n) modelIdx = n - 1;
    return tbl[modelIdx];
}

// Map VoiceDef::voice (kDrumTrxVoice..kMonoAllVoice) -> PluginKind
inline PluginKind pluginKindForVoice(uint8_t voice)
{
    if (voice >= kDrumTrxVoice && voice <= kMonoAllVoice)
        return static_cast<PluginKind>(voice - kDrumTrxVoice);
    return PluginKind::DrumTrx;
}

inline const char* pluginSubtitle(PluginKind k)
{
    switch (k) {
    case PluginKind::DrumTrx:  return "ANALOG DRUM SYNTH · 13 MODELS";
    case PluginKind::DrumEfm:  return "FM PERCUSSION · 8 MODELS";
    case PluginKind::DrumE12:  return "12-BIT PCM DRUMS · 16 MODELS";
    case PluginKind::DrumPi:   return "PHYSICAL DRUMS · 9 MODELS";
    case PluginKind::DrumFx:   return "INPUT + TRACK + MASTER FX";
    case PluginKind::MonoSw:   return "SUPERWAVE SYNTH · MONO / POLY-6";
    case PluginKind::MonoSid:  return "6581 CHIP SYNTH · MONO / POLY-6";
    case PluginKind::MonoFm:   return "FM+ SYNTH · MONO / POLY-6";
    case PluginKind::MonoVo:   return "FORMANT VOCAL SYNTH · MONO / POLY-6";
    case PluginKind::MonoDigi: return "DIGIPRO WAVETABLE · MONO / POLY-6";
    case PluginKind::MonoFx:   return "STEREO FX PROCESSOR · 7 MACHINES";
    case PluginKind::DrumAll:  return "16-TRACK DRUM MACHINE + MASTER FX";
    case PluginKind::MonoAll:  return "6-TRACK MULTI / POLY-6 SYNTH + FX";
    default: return "ELEKTRON DSP";
    }
}

} // namespace elektron
} // namespace maquina
