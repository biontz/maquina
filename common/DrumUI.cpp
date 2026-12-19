// DrumUI.cpp - NanoVG editor shared by all voice plugins.
//
// Flat, compact, knob-first (the K4REdit style): one panel per voice, sections
// follow the LXR-02's menu pages (Maquina Dredrum: its 3 oscillators),
// envelopes are drawn from the firmware's own time/slope curves and can be
// edited by dragging the contour.
//
// Controls: drag up/down (Shift = fine), mouse wheel steps, double-click
// resets to the default. Selectors: click the arrows to step, click the value
// for a list, or drag. Envelope: drag the handles (time) or the curve (slope).
//
// Randomize, the RANDOM panel at the bottom: RANDOM rolls a new sound, BACK
// returns to the sound before the first roll. Per group (OSC, ENV, ...): click
// the title to lock/unlock it, drag the range bar's handles to set the window
// (min..max % of each control's range) the random values are picked from.
// Maquina Dredrum: each OSC section's title bar has ROLL (randomize only that
// oscillator) and RND ON/OFF (whether RANDOM includes it); BACK undoes both.
// Maquina Oneiroi / Oneiroi FX: the module's randomizer instead (TARGET,
// AMOUNT, RANDOM, UNDO/REDO; Randomizer.hpp oneiroiRandomize).
//
// SPDX-License-Identifier: GPL-3.0-only
#if defined(__linux__) && !defined(DISTRHO_OS_MAC)
#include "ui/LinuxDisplay.hpp"
#endif
#include "DistrhoUI.hpp"

#include <algorithm>
#include <functional>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <random>
#include <vector>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <dirent.h>
#include <fstream>
#include <sstream>

#include "ExtraParams.hpp"
#include "Randomizer.hpp"
#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
#ifdef DISTRHO_OS_MAC
#include <objc/message.h>
#include <objc/runtime.h>
#endif
#if MAQUINA_LA50
#include "D50Sysex.hpp"
#endif
#include "FactoryPresets.generated.hpp"
#include "ProgramMap.hpp"
#include "VoiceTables.generated.hpp"
#include "StringsUnits.hpp" // Maquina Strings: step -> Hz / s / ct (stringmachine/strings/engine/)
#include "AetherUnits.hpp"  // Maquina Aether / Aether FX: units & algorithm metadata
#include "SpiceUnits.hpp"   // Maquina Spice: physical parameter readouts
#include "ArrayUnits.hpp"   // Maquina Array: physical parameter readouts
#include "NebelUnits.hpp"   // Maquina Nebel: mode-aware Clouds Superparasites labels & units
#include "ElektronMachines.hpp" // Maquina Elektron series: dynamic P1..P8 hardware labels & machine info

START_NAMESPACE_DISTRHO

using maquina::ParamKind;
using maquina::VoiceDef;
using maquina::VoiceParam;
using maquina::paramAt;

namespace maquina_ui {

const VoiceDef& voiceDef() { return maquina::k_voices[MAQUINA_VOICE_INDEX]; }

// ---------------------------------------------------------------------------
// look

#include "ui/Theme.hpp"

constexpr float kWidth = theme().width;
constexpr float kHeaderH = kChromeHeaderH;
constexpr float kMargin = 8.f;

// the chrome tokens (Theme.hpp) under the names the browser, dialogs and popups use
constexpr Rgb kBg = Rgb { 0x14, 0x15, 0x18 };
constexpr Rgb kPanel = kChromeBg;
constexpr Rgb kBorder = kChromeBtnLine;
constexpr Rgb kWell = kChromeWell;
constexpr Rgb kTrack = Rgb { 0x2e, 0x34, 0x3d };
constexpr Rgb kText = kChromeText;
constexpr Rgb kDim = kChromeText2;
// parameter labels + section titles: lighter than kDim, below kText
constexpr Rgb kLabel = Rgb { 0xc3, 0xca, 0xd3 };
constexpr Rgb kAccent = theme().accent;

// a: 0..255 (DPF's Color takes alpha as a float 0..1)
Color col(Rgb c, int a = 255) { return Color(c.r, c.g, c.b, float(a) / 255.f); }

#include "ui/Fonts.hpp"
#include "ui/Controls.cpp"

// ---------------------------------------------------------------------------
// firmware envelope models (SlopeEg2.c / Decay.c), for drawing only

constexpr double kBlockSec = 64.0 / 44140.0;

double egRate(int v, double k) // value change per 64-sample block
{
    const double x = v / 127.0;
    const double r = (1.0 - ((1.0 + k) * x / (1.0 + k * std::fabs(x)))) * 2.0;
    return std::min(1.0, r);
}
// an envelope stage that never ends; finite, as the build uses -ffast-math
// (no infinities: std::isinf would be folded away)
constexpr double kNever = 1e9;
double egSeconds(int v, double k)
{
    const double r = egRate(v, k);
    return r <= 1e-9 ? kNever : kBlockSec / r;
}
constexpr double kAttackK = 2 * 0.99 / (1 - 0.99);
constexpr double kDecayK = 2 * 0.999 / (1 - 0.999);
constexpr double kPitchK = 2 * 0.99 / (1 - 0.99);

double slopeShape(double val, int slope, double scale) // (1+k)x/(1+k|x|)
{
    double a = (slope / 127.0 - 0.5) * scale;
    a = std::clamp(a, -0.995, 0.995);
    const double k = 2 * a / (1 - a);
    return (1 + k) * val / (1 + k * std::fabs(val));
}

// time axis of the graphs: log, 1 ms .. 4 s
constexpr double kTMin = 0.001, kTMax = 4.0;
float timeToX(double t) // 0..1
{
    if (!(t > kTMin)) return 0.f;
    if (t >= kTMax) return 1.f;
    return float(std::log(t / kTMin) / std::log(kTMax / kTMin));
}

void fmtTime(char* buf, size_t n, double t)
{
    if (t >= kNever) std::snprintf(buf, n, "inf");
    else if (t < 1.0) std::snprintf(buf, n, "%.0f ms", t * 1000.0);
    else std::snprintf(buf, n, "%.2f s", t);
}

// a number with up to `decimals` decimals, trailing zeros (and the point) dropped: 6 / 0.8 / 0.05
void fmtTrim(char* buf, size_t n, double v, int decimals)
{
    std::snprintf(buf, n, "%.*f", decimals, v);
    if (std::strchr(buf, '.')) {
        size_t k = std::strlen(buf);
        while (k > 0 && buf[k - 1] == '0') buf[--k] = 0;
        if (k > 0 && buf[k - 1] == '.') buf[--k] = 0;
    }
}

// Maquina Strings: a value in the panel's units (StringsUnits.hpp); false = the generic text
bool stringsValueText(const VoiceParam& p, int iv, char* buf, size_t n)
{
    namespace su = maquina::strings;
    char num[24];
    auto is = [&](const char* sym) { return std::strcmp(p.symbol, sym) == 0; };
    auto hz = [&](double f) {
        if (f >= 1000.0) { fmtTrim(num, sizeof num, f / 1000.0, 1); std::snprintf(buf, n, "%s kHz", num); return; }
        fmtTrim(num, sizeof num, f, f < 0.1 ? 2 : f < 10.0 ? 1 : 0);
        std::snprintf(buf, n, "%s Hz", num);
    };
    auto seconds = [&](double t) {
        if (t < 1.0) { std::snprintf(buf, n, "%.0f ms", t * 1000.0); return; }
        fmtTrim(num, sizeof num, t, 1);
        std::snprintf(buf, n, "%s s", num);
    };
    if (is("detune") || is("layer_detune") || is("wave_spread")) std::snprintf(buf, n, "%d ct", iv);
    else if (is("strings_level") || is("wave_level")) std::snprintf(buf, n, "%+d dB", iv);
    else if (is("vibrato")) hz(su::vibratoHz(iv));
    else if (is("vib_delay")) { fmtTrim(num, sizeof num, su::vibDelaySeconds(iv), 1); std::snprintf(buf, n, "%s s", num); }
    else if (is("vib_depth") || is("velocity")) { if (iv <= 0) std::snprintf(buf, n, "OFF"); else std::snprintf(buf, n, "%d", iv); }
    else if (is("wave_unison")) { if (iv <= 1) std::snprintf(buf, n, "OFF"); else std::snprintf(buf, n, "%d", iv); }
    else if (is("wave_octave")) { if (iv == 0) std::snprintf(buf, n, "0"); else std::snprintf(buf, n, "%+d", iv); }
    else if (is("wave_lfo_rate")) hz(su::logValue(su::kWaveLfoRate, iv));
    else if (is("filter_cutoff")) hz(su::logValue(su::kFilterCutoff, iv));
    else if (is("filter_keytrack")) std::snprintf(buf, n, "%d%%", iv);
    else if (is("blend_time")) seconds(su::logValue(su::kBlendTime, iv));
    else if (is("attack")) seconds(su::logValue(su::kAttack, iv));
    else if (is("decay")) seconds(su::logValue(su::kDecay, iv));
    else if (is("release")) seconds(su::logValue(su::kRelease, iv));
    else if (is("fx_slow")) { fmtTrim(num, sizeof num, su::fxSlowHz(iv), 2); std::snprintf(buf, n, "%s Hz", num); }
    else if (is("fx_fast")) hz(su::fxFastHz(iv));
    else if (is("register")) std::snprintf(buf, n, "%s %d", su::kStationNames[su::nearestStation(iv)], iv);
    else return false;
    return true;
}

// Maquina Aether / Aether FX: physical units readout (AetherUnits.hpp)
bool aetherValueText(const VoiceParam& p, int iv, bool syncOn, bool rngClocked, bool wogClocked, int algoIdx,
                     char* buf, size_t n)
{
    namespace au = maquina::aether;
    char num[24];
    auto is = [&](const char* sym) { return std::strcmp(p.symbol, sym) == 0; };
    auto hz = [&](double f) {
        if (f >= 1000.0) { fmtTrim(num, sizeof num, f / 1000.0, 1); std::snprintf(buf, n, "%s kHz", num); return; }
        fmtTrim(num, sizeof num, f, f < 0.1 ? 2 : f < 10.0 ? 1 : 0);
        std::snprintf(buf, n, "%s Hz", num);
    };
    auto seconds = [&](double t) {
        if (t < 1.0) { std::snprintf(buf, n, "%.0f ms", t * 1000.0); return; }
        fmtTrim(num, sizeof num, t, 1);
        std::snprintf(buf, n, "%s s", num);
    };
    if (is("basis") || is("shimmer_pitch")) std::snprintf(buf, n, "%+d st", iv);
    else if (is("octave")) std::snprintf(buf, n, "%+d", iv);
    else if (is("tune_fine")) std::snprintf(buf, n, "%+d ct", iv);
    else if (is("in_gain")) std::snprintf(buf, n, "%+d dB", iv);
    else if (is("attack")) seconds(au::logValue(au::kAttackCurve, iv));
    else if (is("release")) seconds(au::logValue(au::kReleaseCurve, iv));
    else if (is("glide")) { if (iv <= 0) std::snprintf(buf, n, "OFF"); else seconds(au::glideSeconds(iv)); }
    else if (is("lfo_rate")) hz(au::logValue(au::kLfoRateCurve, iv));
    else if (is("rng_rate")) {
        if (rngClocked) std::snprintf(buf, n, "%s", au::kSyncDivs[au::rateSyncDivIndex(iv)].label);
        else hz(au::logValue(au::kRngRateCurve, iv));
    } else if (is("wog_rate")) {
        if (wogClocked) std::snprintf(buf, n, "%s", au::kSyncDivs[au::rateSyncDivIndex(iv)].label);
        else hz(au::logValue(au::kWogRateCurve, iv));
    } else if (is("scan") && algoIdx == 20 && rngClocked) {
        std::snprintf(buf, n, "%s", au::kSyncDivs[au::scanSyncDivIndex(float(iv) * 0.01f)].label);
    } else if (is("time")) {
        if (syncOn) std::snprintf(buf, n, "%s", au::kSyncDivs[au::syncDivIndex(iv)].label);
        else seconds(au::logValue(au::kTimeCurve, iv));
    } else if (is("field")) {
        if (iv == 0) std::snprintf(buf, n, "FLAT");
        else {
            const float f = au::fieldCutoffHz(float(iv) * 0.01f);
            if (f >= 1000.0f) { fmtTrim(num, sizeof num, f / 1000.0, 1); std::snprintf(buf, n, "%s %sk", iv < 0 ? "LP" : "HP", num); }
            else std::snprintf(buf, n, "%s %.0f", iv < 0 ? "LP" : "HP", f);
        }
    } else if (is("cell")) {
        if (iv == 0) std::snprintf(buf, n, "0 Hz");
        else {
            const float f = au::cellShiftHz(float(iv) * 0.01f);
            std::snprintf(buf, n, std::fabs(f) < 10.f ? "%+.1f Hz" : "%+.0f Hz", f);
        }
    } else if (is("shimmer_tone")) hz(au::shimmerToneHz(iv));
    else return false;
    return true;
}

// ---------------------------------------------------------------------------
// panel description: sections in display order, items by LV2 symbol

// Draw / Chop: Maquina BL-101's OSC DRAW table (draw_1..16) and CHOP masks
// Maquina Strings' displays (no clicks): the wavetable terrain, the blend over note time, the
// filter's response
enum class GraphKind { None, Amp, Pitch, Draw, Chop, WaveTerrain, BlendCurve, FilterResp };
inline bool isDisplayGraph(GraphKind k)
{
    return k == GraphKind::WaveTerrain || k == GraphKind::BlendCurve || k == GraphKind::FilterResp;
}
// how an item is shown: by its kind (knob / selector / toggle), or as
// Maquina BL-101's panel controls: a vertical slider, a slide switch
enum class ItemStyle : uint8_t { Auto, Slider, Switch, Narrow }; // Narrow: a slim selector
struct ItemSpec { const char* symbol; const char* label; ItemStyle style = ItemStyle::Auto; };
struct SectionSpec {
    const char* title;
    GraphKind graph;
    ItemSpec items[16];
};
constexpr ItemStyle kSl = ItemStyle::Slider, kSw = ItemStyle::Switch, kNarrow = ItemStyle::Narrow;

const SectionSpec kSections[] = {
    { "OSCILLATOR", GraphKind::None,
      { { "osc_coarse", "Coarse" }, { "osc_fine", "Fine" }, { "osc_wave", "Wave" }, { "osc_pwm", "PWM" } } },
    { "NOISE", GraphKind::None, { { "noise_freq", "Freq" }, { "noise_mix", "Mix" } } },
    { "AMP EG", GraphKind::Amp,
      { { "amp_attack", "Attack" }, { "amp_decay", "Decay" }, { "amp_slope", "Slope" },
        { "amp_repeat", "Repeat" } } },
    { "PITCH EG", GraphKind::Pitch,
      { { "pitch_amount", "Amount" }, { "pitch_decay", "Decay" }, { "pitch_slope", "Slope" } } },
    { "FM", GraphKind::None,
      { { "fm_amount", "Amount" }, { "fm_freq", "Freq" }, { "fm_wave", "Wave" }, { "fm_mode", "Mode" } } },
    { "MOD OSCILLATORS", GraphKind::None,
      { { "mod1_freq", "Freq 1" }, { "mod1_gain", "Gain 1" }, { "mod1_wave", "Wave 1" },
        { "mod2_freq", "Freq 2" }, { "mod2_gain", "Gain 2" }, { "mod2_wave", "Wave 2" } } },
    { "TRANSIENT", GraphKind::None,
      { { "trans_wave", "Wave" }, { "trans_volume", "Volume" }, { "trans_freq", "Freq" } } },
    { "FILTER", GraphKind::None,
      { { "filter_type", "Type" }, { "filter_freq", "Cutoff" }, { "filter_reso", "Reso" },
        { "filter_drive", "Drive" } } },
    { "LFO", GraphKind::None,
      { { "lfo_wave", "Wave" }, { "lfo_rate", "Rate" }, { "lfo_sync", "Sync" }, { "lfo_amount", "Amount" },
        { "lfo_offset", "Phase" }, { "lfo_target", "Target" }, { "lfo_retrigger", "Retrig" } } },
    { "VELOCITY", GraphKind::None,
      { { "velo_dest", "Dest" }, { "velo_amount", "Amount" }, { "velo_volume", "> Vol" } } },
    // + the output gain (ExtraParams.hpp, all voices; Dredrum/Plethora: Gain only;
    // Oneiroi: the module's faders before it)
    { "MIX", GraphKind::None,
      { { "volume", "Volume" }, { "pan", "Pan" }, { "drive", "Drive" }, { "decimation", "Rate" },
        { "vol_input", "Input" }, { "vol_looper", "Looper" }, { "vol_sine", "Sine" }, { "vol_osc2", "Saw / WT" },
        { "mix_filter", "Filter" }, { "mix_resonator", "Reso" }, { "mix_echo", "Echo" },
        { "mix_ambience", "Ambience" }, { "output", "Output" }, { "patch_level", "Level" }, { "gain", "Gain" } } },
    // Key Track: every note triggers; on = the played note sets the pitch
    { "KEY", GraphKind::None, { { "note_pitch", "Track" } } },
    // Maquina Dredrum
    { "OSC 1", GraphKind::None,
      { { "osc1_wave", "Wave" }, { "osc1_pitch", "Pitch" }, { "osc1_drop", "Drop" }, { "osc1_decay", "Decay" },
        { "osc1_level", "Level" }, { "osc1_track", "Track" }, { "osc1_mute", "Mute" },
        { "osc1_octave", "Octave" },
        { "osc1_semi", "Semi" } } },
    { "OSC 2", GraphKind::None,
      { { "osc2_wave", "Wave" }, { "osc2_pitch", "Pitch" }, { "osc2_drop", "Drop" }, { "osc2_decay", "Decay" },
        { "osc2_level", "Level" }, { "osc2_track", "Track" }, { "osc2_mute", "Mute" },
        { "osc2_octave", "Octave" },
        { "osc2_semi", "Semi" } } },
    { "OSC 3", GraphKind::None,
      { { "osc3_wave", "Wave" }, { "osc3_pitch", "Pitch" }, { "osc3_drop", "Drop" }, { "osc3_decay", "Decay" },
        { "osc3_level", "Level" }, { "click", "Click" }, { "osc3_track", "Track" }, { "osc3_mute", "Mute" },
        { "osc3_octave", "Octave" },
        { "osc3_semi", "Semi" } } },
    { "MODE", GraphKind::None, { { "trig_mode", "Trigger" } } },
    // Maquina Plethora
    { "CHANNEL A", GraphKind::None,
      { { "a_algo", "Algorithm" }, { "a_x", "X" }, { "a_y", "Y" }, { "a_ftype", "Filter" }, { "a_cutoff", "Cutoff" },
        { "a_reso", "Reso" }, { "a_attack", "Attack" }, { "a_decay", "Decay" }, { "a_level", "Level" },
        { "a_mute", "Mute" } } },
    { "CHANNEL B", GraphKind::None,
      { { "b_algo", "Algorithm" }, { "b_x", "X" }, { "b_y", "Y" }, { "b_ftype", "Filter" }, { "b_cutoff", "Cutoff" },
        { "b_reso", "Reso" }, { "b_attack", "Attack" }, { "b_decay", "Decay" }, { "b_level", "Level" },
        { "b_mute", "Mute" } } },
    { "CHANNEL C", GraphKind::None,
      { { "c_source", "Source" }, { "c_grit", "Grit" }, { "c_ftype", "Filter" }, { "c_cutoff", "Cutoff" },
        { "c_reso", "Reso" }, { "c_attack", "Attack" }, { "c_decay", "Decay" }, { "c_level", "Level" },
        { "c_mute", "Mute" } } },
    { "GLOBAL", GraphKind::None, { { "env_sync", "Env Sync" }, { "sync", "Sync" } } }, // + MODE (trig_mode), shared with Dredrum
    // Maquina Oneiroi / Oneiroi FX: the module's sections (SHIFT functions next to their knob)
    { "LOOPER", GraphKind::None,
      { { "loop_speed", "Speed" }, { "loop_start", "Start" }, { "loop_length", "Length" }, { "loop_sos", "SOS" },
        { "loop_filter", "Filter" }, { "loop_record", "Record" }, { "loop_source", "Source" },
        { "loop_clear", "Clear" } } },
    { "OSCILLATORS", GraphKind::None,
      { { "osc_pitch", "Pitch" }, { "osc_octave", "Octave" }, { "osc_detune", "Detune" }, { "osc_unison", "Unison" },
        { "osc2_mode", "Osc 2" } } },
    { "MODULATION", GraphKind::None,
      { { "mod_level", "Level" }, { "mod_speed", "Speed" }, { "mod_type", "Type" } } },
    { "FILTER", GraphKind::None,
      { { "flt_cutoff", "Cutoff" }, { "flt_reso", "Reso" }, { "flt_mode", "Mode" }, { "flt_pos", "Position" } } },
    { "RESONATOR", GraphKind::None,
      { { "res_tune", "Tune" }, { "res_feedback", "Feedback" }, { "res_dissonance", "Dissonance" } } },
    { "ECHO", GraphKind::None,
      { { "echo_density", "Density" }, { "echo_repeats", "Repeats" }, { "echo_filter", "Filter" } } },
    { "AMBIENCE", GraphKind::None,
      { { "amb_spacetime", "Spacetime" }, { "amb_decay", "Decay" }, { "amb_autopan", "Auto Pan" } } },
    { "ENVELOPE", GraphKind::None,
      { { "env_attack", "Attack" }, { "env_decay", "Decay" }, { "env_sustain", "Sustain" },
        { "env_release", "Release" }, { "env_drone", "Drone" } } },
    // Maquina Klang / Klong / Klong FX (+ MIX: Output, Gain)
    { "MODEL", GraphKind::None,
      { { "model", "Model" }, { "polyphony", "Poly" }, { "note_source", "Notes" }, { "coarse", "Coarse" },
        { "fine", "Fine" }, { "key_track", "Track" } } },
    { "SOUND", GraphKind::None, { { "harmonics", "Harmonics" }, { "timbre", "Timbre" }, { "morph", "Morph" } } },
    { "ENV MOD", GraphKind::None,
      { { "fm_env", "> FM" }, { "timbre_env", "> Timbre" }, { "morph_env", "> Morph" } } },
    { "LPG", GraphKind::None, { { "lpg_decay", "Decay" }, { "lpg_colour", "Colour" }, { "lpg_mode", "Mode" } } },
    { "RESONATOR", GraphKind::None,
      { { "structure", "Structure" }, { "brightness", "Brightness" }, { "damping", "Damping" },
        { "position", "Position" } } },
    // Maquina Acida (+ MIX: Gain)
    { "SYNTH", GraphKind::None,
      { { "waveform", "Wave" }, { "tune", "Tune" }, { "cutoff", "Cutoff" }, { "resonance", "Reso" },
        { "env_mod", "Env Mod" }, { "decay", "Decay" }, { "accent", "Accent" } } },
    { "PLAY", GraphKind::None, { { "engine", "Engine" }, { "accent_vel", "Acc Vel" } } },
    // Maquina Acida FX (+ MIX: Gain)
    { "DISTORTION", GraphKind::None,
      { { "dist_on", "On" }, { "dist_amount", "Amount" }, { "dist_shape", "Shape" } } },
    { "PCF", GraphKind::None,
      { { "pcf_on", "On" }, { "pcf_mode", "Mode" }, { "pcf_wave", "Wave" }, { "pcf_freq", "Freq" },
        { "pcf_reso", "Reso" }, { "pcf_amount", "Amount" }, { "pcf_decay", "Decay" } } },
    { "COMPRESSOR", GraphKind::None,
      { { "comp_on", "On" }, { "comp_amount", "Amount" }, { "comp_threshold", "Thresh" } } },
    { "DELAY", GraphKind::None,
      { { "delay_on", "On" }, { "delay_mode", "Mode" }, { "delay_steps", "Steps" }, { "delay_send", "Send" },
        { "delay_feedback", "Feedback" }, { "delay_pan", "Pan" } } },
    // Maquina BL-101: the panel's strip (sliders, slide switches; the
    // selectors stand for its rotary switches), then the rest as knobs
    { "MODULATOR", GraphKind::None, { { "modulator_rate", "Rate", kSl }, { "modulator_wave", "Wave", kNarrow } } },
    { "VCO", GraphKind::None,
      { { "vco_mod", "Mod", kSl }, { "vco_range", "Range", kNarrow }, { "vco_pw", "PW", kSl },
        { "vco_pwm_src", "PWM", kSw } } },
    { "SOURCE MIXER", GraphKind::None,
      { { "mix_pulse", "Pulse", kSl }, { "mix_saw", "Saw", kSl }, { "mix_sub", "Sub", kSl },
        { "mix_sub_type", "Sub Osc", kSw }, { "mix_noise", "Noise", kSl }, { "mix_noise_type", "Type", kSw } } },
    { "VCF", GraphKind::None,
      { { "vcf_freq", "Freq", kSl }, { "vcf_res", "Res", kSl }, { "vcf_env", "Env", kSl }, { "vcf_mod", "Mod", kSl },
        { "vcf_kybd", "Kybd", kSl } } },
    { "VCA", GraphKind::None, { { "vca_mode", "VCA", kSw } } },
    { "ENV", GraphKind::None,
      { { "env_trigger", "Trigger", kSw }, { "adsr_attack", "A", kSl }, { "adsr_decay", "D", kSl },
        { "adsr_sustain", "S", kSl }, { "adsr_release", "R", kSl } } },
    { "LFO MODE", GraphKind::None,
      { { "modulator_sync", "Sync" }, { "modulator_fast", "Fast" }, { "modulator_trig", "Key Trig" } } },
    { "VOICE", GraphKind::None,
      { { "voice_mode", "Voicing" }, { "porta_mode", "Porta" }, { "porta_time", "Time" },
        { "transpose", "Transpose" } } },
    { "CHORD", GraphKind::None,
      { { "chord2_on", "Voice 2" }, { "chord2_shift", "Shift" }, { "chord3_on", "Voice 3" },
        { "chord3_shift", "Shift" }, { "chord4_on", "Voice 4" }, { "chord4_shift", "Shift" } } },
    { "CONTROL", GraphKind::None,
      { { "vco_fine", "Fine" }, { "bend_vco", "Bend VCO" }, { "bend_vcf", "Bend VCF" },
        { "stereo_spread", "Spread" }, { "unison_detune", "Detune" } } },
    { "DRAW", GraphKind::Draw, { { "draw_mode", "Mode" }, { "draw_mult", "Multiply" } } },
    { "CHOP", GraphKind::Chop, { { "chop_overtone", "Overtone" }, { "chop_comb", "Comb" } } },
    // Maquina BL-101 FX (+ MIX: Gain)
    { "CHORUS", GraphKind::None, { { "chorus_mode", "Mode" } } },
    { "DELAY", GraphKind::None,
      { { "dly_level", "Level" }, { "dly_time", "Time" }, { "dly_feedback", "Feedback" }, { "dly_sync", "Sync" } } },
    { "REVERB", GraphKind::None,
      { { "rev_type", "Type" }, { "rev_level", "Level" }, { "rev_time", "Time" }, { "rev_predelay", "Pre-Delay" } } },
    { "LO-FI", GraphKind::None, { { "lofi_mode", "Mode" }, { "lofi_amount", "Amount" }, { "lofi_mix", "Mix" } } },
};

enum class CtlType { Knob, Select, Toggle, Slider, Switch };

struct Ctl {
    uint32_t param;
    CtlType type;
    const char* label;
    float x, y, w, h;   // cell (the new look: the hit area)
    // the new look's fixed layouts (size > 0): the control's centre and size (knob
    // diameter; a switch / selector: its body w x h around the centre), the label's
    // bottom line and the value's centre line ('\n' in label: two lines)
    float ax = 0, ay = 0, size = 0, bw = 0, bh = 0, labelY = 0, valueY = 0;
    float labelX = 0; // > 0: the label starts here (left aligned) instead of centred on ax
    // how it is drawn / clicked beyond its type (the new look)
    // LXR: LxrSel = red window (ax, ay, bw x bh) between two small step buttons, click = list;
    // LxrToggle = round button at (ax, ay); LxrFader = the VOLUME fader (bw x bh at ax, ay)
    // graphene: GrSlider (slot ax, ay, bh tall; n = 1: green cap stripe), GrSwitch (well bw x bh at ax, ay;
    // options from labelX), GrLed (button bw x bh at ax, ay; LED above), GrStep ([‹] window [›]; labelX > 0:
    // label on the left), GrWin (a window dragged like a knob), GrChip (a small window toggling)
    // Befaco: BfKnob (size = scale diameter, n = cap: 0 big, 1 grey, 2 black), BfShift (the white
    // SHIFT box, bw x bh at ax, ay), BfBadge (sets the value n), BfFader (slot bh tall at ax, ay),
    // BfButton (size = diameter), BfSwitch (bw x bh), steppers use GrStep's clicks
    enum Look : uint8_t { Plain, Window, Cluster, LedButton, Segments, LxrSel, LxrToggle, LxrFader,
                          GrSlider, GrSwitch, GrLed, GrStep, GrWin, GrChip,
                          BfKnob, BfShift, BfBadge, BfFader, BfButton, BfSwitch,
                          ErKnob, ErButton, ErBat, // Erica (Dredrum); the wave windows use LxrSel
                          // Maquina Strings: Seg = segmented switch (n options, cols per row, bw x bh
                          // at ax, ay), RoundSel = round letter buttons at xs[], Stations = REGISTER's
                          // station list (LEDs at ledX, rows from ay, 18.5 px apart), HFader =
                          // horizontal fader (track from ax, bw long, at ay)
                          // LedLabel = an on / off switch drawn as an LED (ledX, ay) and its label (left
                          // of the LED when labelX < 0, else from labelX)
                          Seg, RoundSel, Stations, HFader, LedLabel } look = Plain;
    // Maquina Strings: the knob ring's LED colour (led = true) and a full-size label on small knobs
    Rgb ledRgb {};
    bool led = false, bigLabel = false;
    uint8_t cols = 0; // Seg: options per row (0: all in one row)
    uint8_t tabGroup = 0; // Aether / Elektron Row 4 tab filter: 0 = always, 1..4 = tab index
    uint8_t trackGroup = 0; // Multi-track Elektron filter: 0 = always, 1..16 = active track + 1
    const char* const* segLabels = nullptr; // Seg: shown instead of the parameter's labels
    int alt = -1; // Befaco: the parameter this control edits while SHIFT is latched
    // Cluster: a row of n items (LEDs or colour dots) at xs[], picking a value of the bank
    // shown; optional round buttons (prevX: one back, stepX: one on, both wrap) and an LED
    uint8_t n = 0;
    float xs[8] = {};
    float prevX = 0, stepX = 0, ledX = 0;
};
struct Graph {
    GraphKind kind;
    float x, y, w, h;
    int attack = -1, decay = -1, slope = -1, amount = -1;
    // Maquina BL-101: DRAW: the mode and draw_1 (the 16 steps follow it);
    // CHOP: overtone, the mask selectors and the Custom bits per source
    int mode = -1, first = -1;
    int mask[4] = { -1, -1, -1, -1 }, bitsLo[4] = { -1, -1, -1, -1 }, bitsHi[4] = { -1, -1, -1, -1 };
    // Maquina Strings' displays: the parameters they follow (WaveTerrain: bank, x, y;
    // BlendCurve: blend, shift, time; FilterResp: mode, cutoff, reso)
    int p[3] = { -1, -1, -1 };
};
struct Box { float x, y, w, h; bool hit(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; } };
struct Section {
    const char* title;
    float x, y, w, h;
    // Maquina Dredrum OSC / Plethora CHANNEL sections: 0..2 (else -1), with a ROLL
    // button and the "main RANDOM includes it" switch in the title bar
    int osc = -1;
    Box roll {}, randOn {};
};
// the RANDOM panel: two buttons and one level selector per Randomizer group
// (Oneiroi: the module's TARGET and AMOUNT switches instead of the groups)
struct RandPanel {
    Box random, back;
    Box oTarget, oAmount;
    // the new look: the folded bar's [RANDOM] [BACK] ... [RANGES ▾], the open drawer's [▴]
    Box foldRandom, foldBack, foldToggle, openToggle;
    Box cell[maquina::kNumRandGroups]; // title (lock toggle) + range bar
    bool used[maquina::kNumRandGroups]; // group exists for this voice
};

int findParam(const char* symbol)
{
    const VoiceDef& d = voiceDef();
    for (uint32_t i = 0; i < maquina::numAllParams(d); ++i)
        if (!std::strcmp(paramAt(d, i).symbol, symbol))
            return int(i);
    return -1;
}

// the style an item was given (kSections), Auto if none
ItemStyle styleOf(uint32_t i);

CtlType typeOf(uint32_t i)
{
    switch (styleOf(i)) {
    case ItemStyle::Slider: return CtlType::Slider;
    case ItemStyle::Switch: return CtlType::Switch;
    default: break;
    }
    switch (paramAt(voiceDef(), i).kind) {
    case ParamKind::Int: return CtlType::Knob;
    case ParamKind::Toggle:
    case ParamKind::Retrigger: return CtlType::Toggle;
    default: return CtlType::Select;
    }
}

ItemStyle styleOf(uint32_t i)
{
    const char* sym = paramAt(voiceDef(), i).symbol;
    for (const SectionSpec& s : kSections)
        for (const ItemSpec& it : s.items) {
            if (!it.symbol) break;
            if (!std::strcmp(it.symbol, sym)) return it.style;
        }
    return ItemStyle::Auto;
}




// Maquina LA-50: the PG-1000 programmer's slider field. Each slot has a partial
// field, a common field and a patch field (symbols without the u_p1_ / u_ /
// patch_ prefix, nullptr = none); the selection (PATCH / COMMON / PARTIAL)
// decides which one the slider edits.
struct La50Slot {
    Box box;
    const char* field[3]; // partial, common, patch
    const char* label[3];
    int param[7] = { -1, -1, -1, -1, -1, -1, -1 }; // partial U1 U2 L1 L2, common U L, patch
    bool green = false; // the new look: an envelope column (green cap stripe)
};
struct La50Group { float x0, x1, y; const char* title; int kind; }; // kind: 0 partial, 1 common, 2 patch
struct La50Panel {
    bool used = false;
    std::vector<La50Slot> slots;
    std::vector<La50Group> groups;
    Box lcd, patch, common[2], partial[4], mute[2], import, init;
    Box env[3];  // TVF, TVA (the selected partial), P-ENV (its tone)
    Box gainBox; // the output gain's place (row 3's free end)
    Box pcmPrev, pcmName, pcmNext; // the PCM wave selector (row 1's free end)
};

// the new look's panel decorations: printed rules, the logo block
struct Deco {
    // Title (Maquina Strings): a left-aligned bold title, a rule from it to b.x + b.w (none when
    // b.w = 0), an LED before it when led; Led: an LED at (b.x, b.y)
    enum Kind { VRule, HRule, Logo, Dotted, RuleText, Divider, LxrBox, GrSection, Heading, Seam, Pixel, Title,
                Led } kind;
    Box b;
    const char* text = nullptr; // RuleText: the title in the rule; LxrBox: the section title
    Rgb rgb {};
    bool led = false;
};

// LXR: the top strip's display and page buttons. A page holds up to 8 parameters, shown
// 4 at a time (slots 0-3, 4-7) as on the LXR-02's display; -1 = an empty slot
struct LxrStrip {
    bool used = false;
    Box display {};
    int pages = 0;
    float btnX[8] {}, btnY = 0, labelY = 0, lineX0 = 0, lineX1 = 0;
    const char* name[8] {};
    int slot[8][8] {};
};

// Befaco Oneiroi: the module's own randomizer and SHIFT on the panel (no drawer)
struct BfPanel {
    bool used = false, fx = false;
    bool plethora = false;        // Plethora: PROG A / B digits, PROGRAM button
    Box digit[2] {}, program {};
    float ox = 0, oy = 0, ex = 0; // the module's and the expander's top-left corners
    float ew = 204;               // the expander's width (Plethora: 300)
    Box shift {}, random {}, prev {}, next {}, target {}, amount {};
    float rowY[4] {};             // ALL OSC LOOPER FX label rows (FX: no OSC)
};

struct Layout {
    std::vector<Section> sections;
    std::vector<Ctl> ctls;
    std::vector<Graph> graphs;
    RandPanel rand;
    La50Panel la50;
    LxrStrip lxr;
    BfPanel bf;
    bool noDrawer = false; // Oneiroi: the randomizer is on the panel
    Box oled {};           // Dredrum: the OLED (the last-touched oscillator)
    float height = 400.f;
    // the new look: the machine panel, the random drawer, decorations
    Box panel {}, drawer {};
    std::vector<Deco> decos;
};

void makeNewLayout(Layout& L); // ui/Layouts.cpp

// the PG-1000's three rows (D-50 field names, tools/la50_layout.py)
struct La50SlotSpec { const char* partial; const char* pLabel; const char* common; const char* cLabel;
                      const char* patch; const char* kLabel; };
const La50SlotSpec kLa50Row1[] = {
    { "wg_coarse", "COARSE", nullptr, nullptr, "l_key_shift", "L-KEY SH" },
    { "wg_fine", "FINE", nullptr, nullptr, "l_fine", "L-FINE" },
    { "wg_keyfollow", "KF", nullptr, nullptr, "u_key_shift", "U-KEY SH" },
    { "wg_lfo_mode", "LFO MD", nullptr, nullptr, "u_fine", "U-FINE" },
    { "wg_penv_mode", "ENV MD", nullptr, nullptr, "tone_balance", "TONE BAL" },
    { "wg_bend_mode", "BEND MD", nullptr, nullptr, "bender_range", "BEND RNG" },
    { "wg_waveform", "WF", nullptr, nullptr, "after_bend", "AFT BEND" },
    { "wg_pw", "PW", nullptr, nullptr, "porta_mode", "PORTA MD" },
    { "wg_pw_velo", "PW VELO", nullptr, nullptr, "porta_time", "PORTA T" },
    { "wg_pw_after", "PW AFTER", nullptr, nullptr, "hold_mode", "HOLD MD" },
    { "wg_pw_lfo", "PWM LFO", nullptr, nullptr, "chase_mode", "CHASE MD" },
    { "wg_pw_lfo_depth", "PWM DPTH", nullptr, nullptr, "chase_level", "CHASE L" },
    { nullptr, nullptr, nullptr, nullptr, "chase_time", "CHASE T" }, // the PCM wave: its own selector, right
    { nullptr, nullptr, nullptr, nullptr, "key_mode", "KEY MODE" },
    { nullptr, nullptr, nullptr, nullptr, "split_point", "SPLIT" },
};
const La50SlotSpec kLa50Row2[] = {
    { "tvf_cutoff", "CUTOFF", "structure", "STRUCT", nullptr, nullptr },
    { "tvf_reso", "RESO", "partial_balance", "PART BAL", nullptr, nullptr },
    { "tvf_keyfollow", "KF", "pmod_lfo", "LFO D", nullptr, nullptr },
    { "tvf_bias_point", "BIAS PT", "pmod_lever", "LEVER", nullptr, nullptr },
    { "tvf_bias_level", "BIAS LV", "pmod_after", "AFTER", nullptr, nullptr },
    { "tvf_env_depth", "ENV D", "lfo1_wave", "WF", nullptr, nullptr },
    { "tvf_env_velo", "ENV VELO", "lfo1_rate", "RATE", nullptr, nullptr },
    { "tvf_lfo", "LFO SEL", "lfo1_delay", "DELAY", nullptr, nullptr },
    { "tvf_lfo_depth", "LFO D", "lfo1_sync", "SYNC", nullptr, nullptr },
    { "tvf_after", "AFTER", "lfo2_wave", "WF", nullptr, nullptr },
    { "tvf_t1", "T1", "lfo2_rate", "RATE", nullptr, nullptr },
    { "tvf_t2", "T2", "lfo2_delay", "DELAY", nullptr, nullptr },
    { "tvf_t3", "T3", "lfo2_sync", "SYNC", nullptr, nullptr },
    { "tvf_t4", "T4", "lfo3_wave", "WF", nullptr, nullptr },
    { "tvf_t5", "T5", "lfo3_rate", "RATE", nullptr, nullptr },
    { "tvf_env_tkf", "TKF", "lfo3_delay", "DELAY", nullptr, nullptr },
    { "tva_t1", "T1", "lfo3_sync", "SYNC", nullptr, nullptr },
    { "tva_t2", "T2", "penv_t1", "T1", nullptr, nullptr },
    { "tva_t3", "T3", "penv_t2", "T2", nullptr, nullptr },
    { "tva_t4", "T4", "penv_t3", "T3", nullptr, nullptr },
    { "tva_t5", "T5", "penv_t4", "T4", nullptr, nullptr },
    { "tva_tkf", "TKF", "penv_tkf", "TKF", nullptr, nullptr },
};
const La50SlotSpec kLa50Row3[] = {
    { "tva_level", "LEVEL", "eq_low_freq", "FREQ", nullptr, nullptr },
    { "tva_velo", "VELO", "eq_low_gain", "GAIN", nullptr, nullptr },
    { "tva_bias_point", "BIAS PT", "eq_high_freq", "FREQ", nullptr, nullptr },
    { "tva_bias_level", "BIAS LV", "eq_high_q", "Q", nullptr, nullptr },
    { "tva_lfo", "LFO SEL", "eq_high_gain", "GAIN", nullptr, nullptr },
    { "tva_lfo_depth", "LFO D", "chorus_type", "TYPE", nullptr, nullptr },
    { "tva_after", "AFTER", "chorus_rate", "RATE", nullptr, nullptr },
    { "tvf_l1", "L1", "chorus_depth", "DEPTH", nullptr, nullptr },
    { "tvf_l2", "L2", "chorus_balance", "BAL", nullptr, nullptr },
    { "tvf_l3", "L3", nullptr, nullptr, "output_mode", "OUT MODE" },
    { "tvf_sus", "SUS L", nullptr, nullptr, "reverb_type", "REV TYPE" },
    { "tvf_end", "END L", nullptr, nullptr, "reverb_balance", "REV BAL" },
    { "tvf_env_dkf", "DKF", nullptr, nullptr, "total_volume", "VOLUME" },
    { "tva_l1", "L1", "penv_l0", "L0", nullptr, nullptr },
    { "tva_l2", "L2", "penv_l1", "L1", nullptr, nullptr },
    { "tva_l3", "L3", "penv_l2", "L2", nullptr, nullptr },
    { "tva_sus", "SUS L", "penv_sus", "SUS L", nullptr, nullptr },
    { "tva_end", "END L", "penv_end", "END L", nullptr, nullptr },
    { "tva_velo_follow", "VELO", "penv_velo", "VELO", nullptr, nullptr },
};
// group brackets: row, first, last column, kind, title
struct La50GroupSpec { int row, c0, c1, kind; const char* title; };
const La50GroupSpec kLa50Groups[] = {
    { 0, 0, 5, 0, "WG PITCH" }, { 0, 6, 11, 0, "WG WAVEFORM" }, { 0, 13, 14, 2, "KEY" },
    { 1, 0, 9, 0, "TVF" }, { 1, 10, 15, 0, "TVF ENV" }, { 1, 16, 21, 0, "TVA ENV" },
    { 1, 2, 4, 1, "PITCH MOD" }, { 1, 5, 8, 1, "LFO 1" }, { 1, 9, 12, 1, "LFO 2" }, { 1, 13, 16, 1, "LFO 3" },
    { 1, 17, 21, 1, "PITCH ENV" },
    { 2, 0, 6, 0, "TVA" }, { 2, 7, 12, 0, "TVF ENV" }, { 2, 13, 18, 0, "TVA ENV" },
    { 2, 0, 1, 1, "LOW EQ" }, { 2, 2, 4, 1, "HIGH EQ" }, { 2, 5, 8, 1, "CHORUS" }, { 2, 9, 12, 2, "OUTPUT" },
    { 2, 13, 18, 1, "PITCH ENV" },
};

int findParam(const char* symbol);


Layout makeLayout()
{
    Layout L;
    makeNewLayout(L);
    return L;
}

const Layout& layout()
{
    static const Layout l = makeLayout();
    return l;
}

// ---------------------------------------------------------------------------
// zoom: desktop scale detection + a remembered user choice

const float kZooms[] = { 0.75f, 1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f, 3.f };
constexpr int kNumZooms = sizeof(kZooms) / sizeof(kZooms[0]);

int nearestZoom(double z)
{
    int best = 1;
    for (int i = 0; i < kNumZooms; ++i)
        if (std::fabs(kZooms[i] - z) < std::fabs(kZooms[best] - z)) best = i;
    return best;
}

// DPF only knows Xft.dpi on X11; many desktops (and XWayland) set GDK_SCALE
// or QT_SCALE_FACTOR instead.
double desktopScale(double dpfScale)
{
    if (dpfScale > 1.01) return dpfScale;
    for (const char* var : { "GDK_SCALE", "QT_SCALE_FACTOR", "ELM_SCALE" })
        if (const char* v = std::getenv(var)) {
            const double f = std::atof(v);
            if (f > 1.01 && f <= 4.0) return f;
        }
    return dpfScale > 0 ? dpfScale : 1.0;
}

// ~/.config/maquina (macOS: ~/Library/Application Support/Maquina), no
// trailing slash; empty if unknown
std::string configDir() { return maquina::configDir(); } // common/ProgramMap.hpp, shared with the plugin

void makeDirs(const std::string& path) // mkdir -p
{
#ifndef _WIN32
    for (size_t i = 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
#endif
}

std::string configPath()
{
#ifdef _WIN32
    const char* base = std::getenv("APPDATA");
    return base ? std::string(base) + "\\Maquina\\ui.conf" : std::string();
#else
    const std::string dir = configDir();
    return dir.empty() ? dir : dir + "/ui.conf";
#endif
}

// ui.conf: "key=value" lines (zoom, drawer); unknown keys are kept
std::vector<std::pair<std::string, std::string>> readUiConf()
{
    std::vector<std::pair<std::string, std::string>> kv;
    const std::string path = configPath();
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        const size_t eq = line.find('=');
        if (eq != std::string::npos) kv.emplace_back(line.substr(0, eq), line.substr(eq + 1));
    }
    return kv;
}
std::string uiConfGet(const char* key)
{
    for (const auto& e : readUiConf())
        if (e.first == key) return e.second;
    return {};
}
void uiConfSet(const char* key, const std::string& value)
{
    std::string path = configPath();
    if (path.empty()) return;
    auto kv = readUiConf();
    bool found = false;
    for (auto& e : kv)
        if (e.first == key) { e.second = value; found = true; }
    if (!found) kv.emplace_back(key, value);
#ifndef _WIN32
    const std::string dir = path.substr(0, path.rfind('/'));
    mkdir(dir.substr(0, dir.rfind('/')).c_str(), 0755);
    mkdir(dir.c_str(), 0755);
#endif
    if (FILE* f = std::fopen(path.c_str(), "w")) {
        for (const auto& e : kv) std::fprintf(f, "%s=%s\n", e.first.c_str(), e.second.c_str());
        std::fclose(f);
    }
}

// macOS & Linux: zoom is relative to the logical size in points/units (the
// active monitor's backing scale is applied on top via pointScale()), stored
// under "zoom_points" so legacy pixel-scaled "zoom" values don't double-scale.
#if defined(DISTRHO_OS_MAC) || defined(__linux__)
constexpr const char* kZoomKey = "zoom_points";
#else
constexpr const char* kZoomKey = "zoom";
#endif

#ifdef DISTRHO_OS_MAC
// the usable size (points; without menu bar and Dock) of the screen an NSView
// is on, or of the main screen while it is not in a window yet
bool screenVisibleSize(uintptr_t nsview, double& w, double& h)
{
    using MsgId = id (*)(id, SEL);
    const id view = reinterpret_cast<id>(nsview);
    const id win = view ? reinterpret_cast<MsgId>(objc_msgSend)(view, sel_registerName("window")) : nil;
    id screen = win ? reinterpret_cast<MsgId>(objc_msgSend)(win, sel_registerName("screen")) : nil;
    if (!screen)
        screen = reinterpret_cast<MsgId>(objc_msgSend)(reinterpret_cast<id>(objc_getClass("NSScreen")), sel_registerName("mainScreen"));
    if (!screen) return false;
    struct Rect { double x, y, width, height; } r; // = NSRect/CGRect on 64-bit (CGFloat = double)
   #if defined(__x86_64__)
    reinterpret_cast<void (*)(Rect*, id, SEL)>(objc_msgSend_stret)(&r, screen, sel_registerName("visibleFrame"));
   #else
    r = reinterpret_cast<Rect (*)(id, SEL)>(objc_msgSend)(screen, sel_registerName("visibleFrame"));
   #endif
    w = r.width;
    h = r.height;
    return w > 0 && h > 0;
}
#endif

int loadZoom() // -1 if never set
{
    const std::string v = uiConfGet(kZoomKey);
    const float z = v.empty() ? 0.f : float(std::atof(v.c_str()));
    return z > 0.f ? nearestZoom(z) : -1;
}

void saveZoom(int idx)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.2f", kZooms[idx]);
    uiConfSet(kZoomKey, buf);
}

// the new look's random drawer: folded (a slim bar) unless the user opened it
bool loadDrawerOpen() { return uiConfGet("drawer") == "open"; }
void saveDrawerOpen(bool open) { uiConfSet("drawer", open ? "open" : "folded"); }

#include "ui/Layouts.cpp"

} // namespace maquina_ui
using namespace maquina_ui;

// ===========================================================================

class DrumUI : public UI {
public:
    DrumUI()
        : UI(uint(kWidth), uint(layout().height), false),
          fValues(maquina::numAllParams(voiceDef()), 0.f),
          fSections(layout().sections),
          fCtls(layout().ctls),
          fGraphs(layout().graphs),
          fHeight(layout().height)
    {
        loadSharedResources();
        loadThemeFonts(*this);
        for (uint32_t i = 0; i < fValues.size(); ++i)
            fValues[i] = defOf(i);
        loadPresetList();

        const int saved = loadZoom();
       #if defined(DISTRHO_OS_MAC)
        fDesiredZoom = saved >= 0 ? saved : nearestZoom(1.0); // the Retina factor is in pointScale()
       #elif defined(__linux__)
        refreshLinuxMonitor(true);
        fDesiredZoom = saved >= 0 ? saved : nearestZoom(1.0); // monitor scale is in pointScale()
       #else
        fDesiredZoom = saved >= 0 ? saved : nearestZoom(desktopScale(getScaleFactor()));
       #endif
        fZoom = fDesiredZoom;
        fDrawerOpen = loadDrawerOpen();
        fHeight = layoutHeight();
        applyConstraints();
        applyZoom();
        // test hook (screenshots): MAQUINA_UI_SIZE=1 prints the window's size in pixels
        if (std::getenv("MAQUINA_UI_SIZE"))
            std::fprintf(stderr, "maquina-ui-size %u %u\n", getWidth(), getHeight());
    }

    // the window height: the new look's drawer folds to a slim bar
    float layoutHeight() const
    {
        return layout().height - (!fDrawerOpen && !layout().noDrawer ? kChromeDrawerH - kChromeDrawerFoldH : 0.f);
    }
    void setDrawerOpen(bool open)
    {
        fDrawerOpen = open;
        saveDrawerOpen(open);
        fRandHover = -1;
        fHeight = layoutHeight();
        applyConstraints();
        applyZoom();
       #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
        fLinuxSyncState = 1;
        fLastLinuxProbe = std::chrono::steady_clock::now();
       #endif
        repaint();
    }

    // pixels per logical layout unit: the screen's backing scale on macOS (2 on
    // Retina, 1 on non-Retina) and on Linux/Omarchy (per-monitor Hyprland/XRandR
    // effective scale), 1 elsewhere (where zoom includes the desktop scale).
    double pointScale() const
    {
       #ifdef DISTRHO_OS_MAC
        const double s = getScaleFactor();
        return s > 0.0 ? s : 1.0;
       #elif defined(__linux__)
        return fLinuxMon.scale > 0.0 ? fLinuxMon.scale : 1.0;
       #else
        return 1.0;
       #endif
    }

    bool activeScreenVisibleSize(double& w, double& h) const
    {
       #ifdef DISTRHO_OS_MAC
        return screenVisibleSize(getWindow().getNativeWindowHandle(), w, h);
       #elif defined(__linux__)
        if (fLinuxMon.visW > 0.0 && fLinuxMon.visH > 0.0) {
            w = fLinuxMon.visW;
            h = fLinuxMon.visH;
            return true;
        }
        return false;
       #else
        (void)w; (void)h;
        return false;
       #endif
    }

   #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
    bool refreshLinuxMonitor(bool initial)
    {
        ::maquina_ui::LinuxMonitorMetrics m;
        const uintptr_t win = initial ? 0 : getWindow().getNativeWindowHandle();
        fLinuxProbe.probe(win, desktopScale(getScaleFactor()), m);
        const bool changed = std::fabs(m.scale - fLinuxMon.scale) > 0.01 ||
                             std::fabs(m.visW - fLinuxMon.visW) > 1.0 ||
                             std::fabs(m.visH - fLinuxMon.visH) > 1.0;
        fLinuxMon = m;
        fLastLinuxProbe = std::chrono::steady_clock::now();
        return changed;
    }
   #endif

    // pixels per layout unit for drawing and mouse input: from the window's
    // actual size, width and height, so the whole editor stays visible when
    // the host or OS makes the window smaller than the zoom asked for
    // (e.g. a zoom taller than the screen)
    float drawScale() const
    {
        const float sw = getWidth() / kWidth;
        const float sh = fHeight > 0.f ? getHeight() / fHeight : sw;
        return std::min(sw, sh);
    }

    void applyConstraints()
    {
        const double s = pointScale();
        setGeometryConstraints(uint(kWidth * 0.75f * s), uint(fHeight * 0.75f * s), true);
    }

    void applyZoom()
    {
        int zIdx = fDesiredZoom;
        // Keep the editor inside the active screen (macOS & Linux/Omarchy):
        // clamp temporarily without discarding fDesiredZoom so moving back to
        // a larger monitor or closing the drawer restores the user's zoom.
        double sw = 0.0, sh = 0.0;
        if (activeScreenVisibleSize(sw, sh)) {
           #ifdef DISTRHO_OS_MAC
            constexpr double kPadH = 40.0;
           #else
            // Linux: reserved[] already subtracts top/bottom bars, so only leave room for the host titlebar
            constexpr double kPadH = 34.0;
           #endif
            while (zIdx > 0 && (kWidth * kZooms[zIdx] > sw - 16.0 || fHeight * kZooms[zIdx] > sh - kPadH))
                --zIdx;
        }
        fZoom = zIdx;
        const double z = kZooms[fZoom] * pointScale();
        setSize(uint(std::lround(kWidth * z)), uint(std::lround(fHeight * z)));
    }

protected:
    // ------------------------------------------------------- screen changes
    // macOS & Linux: the window moved to a screen with another backing scale
    // (e.g. Retina <-> non-Retina, or Omarchy eDP-1 2x <-> DP-5 1x). Re-size
    // on the next idle (not from inside the configure callback).
    void uiScaleFactorChanged(double) override
    {
       #if defined(DISTRHO_OS_MAC)
        fRescale = true;
       #elif defined(__linux__)
        fLastLinuxProbe = {};
        fRescale = true;
       #endif
    }

    void uiIdle() override
    {
       #ifdef DISTRHO_OS_MAC
        // a new screen scale or screen visible size (window moved between
        // Retina & non-Retina or differently sized monitors): size again
        const double sc = pointScale();
        double sw = 0.0, sh = 0.0;
        activeScreenVisibleSize(sw, sh);
        if (sc != fLastScale || std::fabs(sw - fLastVisW) > 1.0 || std::fabs(sh - fLastVisH) > 1.0) {
            fLastScale = sc;
            fLastVisW = sw;
            fLastVisH = sh;
            fRescale = true;
        }
       #elif defined(__linux__)
        const auto now = std::chrono::steady_clock::now();
        if (now - fLastLinuxProbe >= std::chrono::milliseconds(200)) {
            if (refreshLinuxMonitor(false)) {
                fRescale = true;
            } else if (fLinuxMon.embedded && fLinuxMon.parentW > 64 && fLinuxMon.parentH > 64) {
                const int dw = std::abs(fLinuxMon.parentW - int(getWidth()));
                const int dh = std::abs(fLinuxMon.parentH - int(getHeight()));
                if (dw > 4 || dh > 4) {
                    if (fLinuxSyncState == 1) {
                        // Host may have raced our monitor-move resize (e.g. Bitwig scaling 1x->2x right after):
                        // re-request our desired size once so the host container settles cleanly.
                        fLinuxSyncState = 2;
                        applyConstraints();
                        applyZoom();
                        repaint();
                    } else {
                        // Host kept or resized its own container (e.g. user dragged host window edge or host
                        // ignored/clamped request_resize): fit our child GL view to the host container so
                        // there is never a black L-shaped void.
                        fLinuxSyncState = 0;
                        fLinuxProbe.resizeChildWindow(getWindow().getNativeWindowHandle(),
                                                      unsigned(fLinuxMon.parentW), unsigned(fLinuxMon.parentH));
                        const double sc = pointScale();
                        if (sc > 0.0 && fHeight > 0.f) {
                            const double eff = std::min(double(fLinuxMon.parentW) / (kWidth * sc),
                                                        double(fLinuxMon.parentH) / (fHeight * sc));
                            fZoom = nearestZoom(eff);
                        }
                        repaint();
                    }
                } else {
                    fLinuxSyncState = 0;
                }
            }
        }
       #endif
        if (fRescale) {
            fRescale = false;
            applyConstraints();
            applyZoom();
           #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
            fLinuxSyncState = 1;
            fLastLinuxProbe = std::chrono::steady_clock::now();
           #endif
            repaint();
        }
    }

    // ------------------------------------------------------------- host side
    void parameterChanged(uint32_t index, float value) override
    {
        if (index < fValues.size() && maquina::isExtraParam(voiceDef(), index)
            && maquina::extraIdOf(voiceDef(), index - voiceDef().numParams) == maquina::kExtraMidiProgram) {
            fValues[index] = value;
            midiProgramLoaded(value); // after the sound parameters (lower indexes), so not "edited"
            return;
        }
        if (index < fValues.size()) {
            if (value != fValues[index] && !fApplying) { // edited elsewhere: keep this sound
                endRun();
                // not "edited": the values that follow a restored preset name (a project
                // loading with the editor open delivers the name first, then the knobs)
                if (maquina::isSoundParam(voiceDef(), index) && !justRestored()) fPresetDirty = true;
            }
            fValues[index] = value;
            repaint();
        }
    }

    void programLoaded(uint32_t index) override
    {
        endRun();
        const maquina::VoicePresets& fp = maquina::k_factory_presets[MAQUINA_VOICE_INDEX];
        if (index == 0 || index > fp.count)
            maquina::applyPreset(voiceDef(), nullptr, 0, fValues.data());
        else
            maquina::applyPreset(voiceDef(), fp.presets[index - 1].values, fp.presets[index - 1].numValues, fValues.data());
        fPreset = index == 0 || index > fp.count ? -1 : int(index - 1);
        fPresetName = fPreset < 0 ? "Init" : fPresets[size_t(fPreset)].name;
        fPresetDirty = false;
        repaint();
    }

    // ------------------------------------------------------------- values
    float minOf(uint32_t i) const
    {
        const VoiceParam& p = paramAt(voiceDef(), i);
        return p.kind == ParamKind::Int ? float(p.fwMin + p.offset) : 0.f;
    }
    float maxOf(uint32_t i) const
    {
        const VoiceParam& p = paramAt(voiceDef(), i);
        switch (p.kind) {
        case ParamKind::Int: return float(p.fwMax + p.offset);
        case ParamKind::Toggle:
        case ParamKind::Retrigger: return 1.f;
        default: return float(p.numLabels - 1);
        }
    }
    float defOf(uint32_t i) const { return float(paramAt(voiceDef(), i).def); }
    int intOf(int param) const { return param < 0 ? 0 : int(std::lround(fValues[uint32_t(param)])); }
    int fwOf(int param) const // firmware 0..127 value of an Int parameter
    {
        if (param < 0) return 0;
        return intOf(param) - voiceDef().params[uint32_t(param)].offset;
    }

    void setValue(uint32_t i, float v, bool gesture)
    {
        v = std::clamp(float(std::lround(v)), minOf(i), maxOf(i));
        if (v == fValues[i]) return;
        if (!fApplying) {
            endRun();
            if (maquina::isSoundParam(voiceDef(), i)) fPresetDirty = true;
        }
        fValues[i] = v;
        if (gesture && !fApplying) lxrTouch(i);
        if (gesture) editParameter(i, true);
        setParameterValue(i, v);
        if (gesture) editParameter(i, false);
        repaint();
    }

    void valueText(uint32_t i, char* buf, size_t n) const
    {
        const float v = fValues[i];
        const VoiceParam& p = paramAt(voiceDef(), i);
        const int iv = int(std::lround(v));
        if (maquina::isStrings(voiceDef().voice) && stringsValueText(p, iv, buf, n)) return;
        if (maquina::isSpice(voiceDef().voice) && p.kind == ParamKind::Int &&
            maquina::spice::formatValue(p.symbol, iv, buf, n)) return;
        if (maquina::isArray(voiceDef().voice) && p.kind == ParamKind::Int) {
            if (!std::strcmp(p.symbol, "time")) {
                const int sp = findParam("sync"), sz = findParam("size");
                if (sp >= 0 && sz >= 0 && intOf(sp) != 0 && intOf(sz) >= 127) {
                    std::snprintf(buf, n, "%s", maquina::array_dsp::kSyncDivNames[maquina::array_dsp::timeToSyncDiv(iv)]);
                    return;
                }
            }
            if (maquina::array_dsp::formatValue(p.symbol, iv, buf, n)) return;
        }
        if (maquina::isNebel(voiceDef().voice) && p.kind == ParamKind::Int &&
            maquina::nebel::formatValue(p.symbol, iv, buf, n)) return;
        if (maquina::isAether(voiceDef().voice)) {
            const int sp = findParam("sync");
            const int rp = findParam("rng_mode");
            const int wp = findParam("wog_mode");
            const int ap = findParam("algorithm");
            const bool syncOn = sp >= 0 && intOf(sp) != 0;
            const bool rngClk = rp >= 0 && intOf(rp) != 0;
            const bool wogClk = wp >= 0 && intOf(wp) != 0;
            const int algoIdx = ap >= 0 ? intOf(ap) : 0;
            if (aetherValueText(p, iv, syncOn, rngClk, wogClk, algoIdx, buf, n)) return;
        }
        if (p.kind == ParamKind::Int && !std::strcmp(p.symbol, "osc_pitch")) {
            std::snprintf(buf, n, "%+.1f st", double(iv) / 10.0); // Oneiroi: tenths of a semitone
        } else if (!std::strcmp(p.symbol, "env_attack")) { // Oneiroi's envelope (OneiroiControls.hpp)
            if (iv <= 0) std::snprintf(buf, n, "0 ms");
            else fmtTime(buf, n, maquina::oneiroi::attackSeconds(iv));
        } else if (!std::strcmp(p.symbol, "env_decay") || !std::strcmp(p.symbol, "env_release")) {
            fmtTime(buf, n, maquina::oneiroi::fallSeconds(iv));
        } else if (!std::strcmp(p.symbol, "env_sustain")) {
            std::snprintf(buf, n, "%.0f %%", maquina::oneiroi::sustainLevel(iv) * 100.0);
        } else if (maquina::isMutable(voiceDef().voice) && !std::strcmp(p.symbol, "coarse")) {
            std::snprintf(buf, n, "%+d st", iv);
        } else if (!std::strcmp(p.symbol, "gain")) {
            std::snprintf(buf, n, "%+d dB", iv);
        } else if (p.kind == ParamKind::Int) {
            if (p.offset < 0) std::snprintf(buf, n, "%+d", iv); // bipolar
            else std::snprintf(buf, n, "%d", iv);
        } else if (p.labels && iv >= 0 && iv < p.numLabels) {
            std::snprintf(buf, n, "%s", p.labels[iv]);
        } else {
            std::snprintf(buf, n, "%d", iv);
        }
    }

    // ------------------------------------------------------------- drawing
    void onNanoDisplay() override
    {
        // test hook (screenshots): MAQUINA_UI_PRESET=<factory preset name> loads it at the first draw
        if (!fPresetHookDone) {
            fPresetHookDone = true;
            if (const char* want = std::getenv("MAQUINA_UI_PRESET"))
                for (size_t i = 0; i < fPresets.size(); ++i)
                    if (!fPresets[i].user && strcasecmp(fPresets[i].name.c_str(), want) == 0) { loadPreset(int(i)); break; }
            if (const char* tab = std::getenv("MAQUINA_AETHER_TAB"))
                fAetherTab = std::atoi(tab) ? 1 : 0;
        }
        const float s = drawScale();
        scale(s, s);

        drawNewLook();
        if (fPopup >= 0) drawPopup();
        if (fBrowser) drawBrowser();
        if (fSaveDlg) drawSaveDialog();
    }

    // ------------------------------------------------------------- the new look
    // (docs/ui-redesign.md; geometry: ui/Layouts.cpp, drawing primitives: ui/Controls.cpp)
    void drawNewLook()
    {
        const Theme& T = theme();
        const Layout& L = layout();
        useFace(*this, "mono");
        beginPath();
        rect(0, 0, kWidth, fHeight);
        fillColor(col(T.window));
        fill();
        drawHeaderNew();
        if (kTheme == ThemeId::Silver303) drawSilverPanel(*this, L.panel.x, L.panel.y, L.panel.w, L.panel.h, T.panelRadius);
        if (kTheme == ThemeId::Mutable) drawMutablePanel(*this, L.panel.x, L.panel.y, L.panel.w, L.panel.h, T.panelRadius);
        if (kTheme == ThemeId::Lxr) drawLxrPanel(*this, L.panel.x, L.panel.y, L.panel.w, L.panel.h, T.panelRadius);
        if (kTheme == ThemeId::Graphene) drawGrPanel(*this, L.panel.x, L.panel.y, L.panel.w, L.panel.h, T.panelRadius);
        if (kTheme == ThemeId::DarkMetal) {
            ensureDmBrushTex();
            drawDmPanel(*this, L.panel.x, L.panel.y, L.panel.w, L.panel.h, T.panelRadius, &fDmBrushTex);
        }
        if (kTheme == ThemeId::Erica) {
            boxShadow(*this, L.panel.x, L.panel.y, L.panel.w, L.panel.h, 4, 8, 22, 180);
            beginPath();
            roundedRect(L.panel.x, L.panel.y, L.panel.w, L.panel.h, 4);
            fillColor(col({ 0x0e, 0x0e, 0x0e }));
            fill();
        }
        if (L.bf.used)
            for (const Box& b : { L.panel, Box { L.bf.ex, L.panel.y, L.bf.ew, L.panel.h } }) {
                boxShadow(*this, b.x, b.y, b.w, b.h, 4, 8, 22, 180);
                beginPath();
                roundedRect(b.x, b.y, b.w, b.h, 4);
                fillColor(col({ 0x12, 0x12, 0x12 }));
                fill();
                beginPath();
                moveTo(b.x + 4, b.y + 0.5f);
                lineTo(b.x + b.w - 4, b.y + 0.5f);
                strokeColor(Color(1.f, 1.f, 1.f, 0.06f));
                strokeWidth(1);
                stroke();
            }
        for (const Deco& d : L.decos) drawDeco(d);
        if (L.la50.used) drawLa50New();
        if (L.lxr.used) drawLxrStrip();
        if (L.bf.used) drawBefacoPanel();
        if (L.oled.w > 0) {
            if (maquina::isAether(voiceDef().voice)) drawAetherOled();
            else if (maquina::isElektron(voiceDef().voice)) drawElektronOled();
            else drawDredrumOled();
        }
        if (maquina::isElektron(voiceDef().voice)) {
            drawElektronTrackStrip();
            drawElektronTabStrip();
        }
        if (maquina::isAether(voiceDef().voice)) {
            drawAetherBadges();
            if (voiceDef().voice == maquina::kAetherVoice) drawAetherModStrip();
        }
        drawPanelFooter();
        for (const Graph& g : fGraphs) drawGraph(g);
        for (const Ctl& c : fCtls) {
            if (c.tabGroup != 0 && int(c.tabGroup) != (fAetherTab + 1)) continue;
            if (c.trackGroup != 0 && int(c.trackGroup) != (fElektronTrack + 1)) continue;
            drawCtlNew(c);
        }
        if (!L.noDrawer) drawDrawerNew();
    }

    void drawHeaderNew()
    {
        const Theme& T = theme();
        const HeaderGeo& H = headerGeo();
        beginPath();
        rect(0, 0, kWidth, kChromeHeaderH);
        fillColor(col(kChromeBg));
        fill();
        beginPath();
        rect(0, kChromeHeaderH - 1, kWidth, 1);
        fillColor(col(kChromeLine));
        fill();
        // MAQUINA <NAME>
        useFace(*this, "mono-sb");
        fontPx(*this, 13);
        textLetterSpacing(13 * 0.12f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(col(kChromeText));
        text(H.titleX, H.titleY, "MAQUINA", nullptr);
        std::string name = voiceDef().name;
        for (char& ch : name) ch = char(std::toupper(ch));
        fillColor(col(T.accentText));
        text(H.titleX + 8 * 13 * (kMonoAdv + 0.12f), H.titleY, name.c_str(), nullptr);
        textLetterSpacing(0);
        useFace(*this, "mono");
        // preset bar: [‹] [ name  category ▾ ] [›] [SAVE] [INIT]
        drawChromeButton(*this, H.prev.x, H.prev.y, H.prev.w, H.prev.h, "\xe2\x80\xb9", false);
        drawChromeButton(*this, H.next.x, H.next.y, H.next.w, H.next.h, "\xe2\x80\xba", false);
        const Box& nb = H.name;
        beginPath();
        roundedRect(nb.x + 0.5f, nb.y + 0.5f, nb.w - 1, nb.h - 1, 6);
        fillColor(col(kChromeWell));
        fill();
        strokeColor(col(fBrowser ? T.accent : kChromeBtnLine));
        strokeWidth(1);
        stroke();
        const float my = nb.y + nb.h / 2 + 1;
        fontPx(*this, 12);
        float catW = 0;
        std::string cat;
        if (fPreset >= 0) {
            const PresetEntry& e = fPresets[size_t(fPreset)];
            cat = e.user && e.category != "User" ? "User \xc2\xb7 " + e.category : e.category;
        }
        catW = textWidth(cat.c_str()) + 16;
        textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
        fillColor(col(kChromeText2));
        text(nb.x + nb.w - 26, my, cat.c_str(), nullptr);
        beginPath(); // the list mark ▾
        moveTo(nb.x + nb.w - 18, my - 3);
        lineTo(nb.x + nb.w - 10, my - 3);
        lineTo(nb.x + nb.w - 14, my + 2);
        closePath();
        fill();
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(col(kChromeText));
        lcdText(nb.x + 10, my, nb.w - 20 - catW - 8, fPresetName + (fPresetDirty ? " *" : ""));
        drawChromeButton(*this, H.save.x, H.save.y, H.save.w, H.save.h, "SAVE", fSaveDlg);
        drawChromeButton(*this, H.init.x, H.init.y, H.init.w, H.init.h, "INIT", false);
        // credit (never wraps: cut to the room left of the zoom buttons)
        fontPx(*this, 11);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(col(kChromeText2));
        const float room = H.creditRight - (H.init.x + H.init.w + 12);
        const float cw = std::min(room, textWidth(H.credit));
        lcdText(H.creditRight - cw, my, room, H.credit);
        // zoom: [–] 100% [+]
        drawChromeButton(*this, H.minus.x, H.minus.y, H.minus.w, H.minus.h, "\xe2\x80\x93", false);
        drawChromeButton(*this, H.plus.x, H.plus.y, H.plus.w, H.plus.h, "+", false);
        char zbuf[16];
        std::snprintf(zbuf, sizeof zbuf, "%d%%", int(std::lround(kZooms[fZoom] * 100)));
        fontPx(*this, 12);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col(kChromeText));
        text(H.pct.x + H.pct.w / 2, my, zbuf, nullptr);
    }

    void drawDrawerNew()
    {
        const Theme& T = theme();
        const Layout& L = layout();
        const RandPanel& R = L.rand;
        const float dh = fDrawerOpen ? kChromeDrawerH : kChromeDrawerFoldH;
        beginPath();
        rect(L.drawer.x, L.drawer.y, L.drawer.w, dh);
        fillColor(col(kChromeBg));
        fill();
        beginPath();
        rect(L.drawer.x, L.drawer.y, L.drawer.w, 1);
        fillColor(col(kChromeLine));
        fill();
        // RANDOM (accent) and BACK
        const Box& rb = randomBox();
        const Box& bb = backBox();
        beginPath();
        roundedRect(rb.x, rb.y, rb.w, rb.h, 6);
        fillColor(col(T.accent));
        fill();
        useFace(*this, "mono-sb");
        fontPx(*this, 12);
        textLetterSpacing(12 * 0.08f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col(T.onAccent));
        text(rb.x + rb.w / 2, rb.y + rb.h / 2 + 1, "RANDOM", nullptr);
        textLetterSpacing(0);
        useFace(*this, "mono");
        drawChromeButton(*this, bb.x, bb.y, bb.w, bb.h, "BACK", false, fRunActive);
        // per channel (Plethora): A [RND ON] [ROLL], a rule before them; open drawer only
        if (fDrawerOpen && !fSections.empty()) {
            beginPath();
            rect(fSections[0].x - 16, L.drawer.y + 14, 1, kChromeDrawerH - 28);
            fillColor(col(kChromeLine));
            fill();
            for (const Section& sec : fSections) {
                if (sec.osc < 0) continue;
                static const char* const kCh[3] = { "A", "B", "C" };
                static const char* const kOsc[3] = { "OSC 1", "OSC 2", "OSC 3" };
                const bool on = fRand.oscOn[sec.osc], erica = kTheme == ThemeId::Erica;
                useFace(*this, "mono-sb");
                fontPx(*this, 11);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(col(kChromeText));
                text(sec.x, sec.y + 12, erica ? kOsc[sec.osc] : kCh[sec.osc], nullptr);
                useFace(*this, "mono");
                const Box& o = sec.randOn;
                beginPath();
                roundedRect(o.x + 0.5f, o.y + 0.5f, o.w - 1, o.h - 1, 6);
                fillColor(col(on ? (erica ? Rgb { 0x2a, 0x2c, 0x30 } : Rgb { 0x2a, 0x12, 0x14 }) : kChromeBtn));
                fill();
                strokeColor(col(on ? T.accent : kChromeBtnLine));
                strokeWidth(1);
                stroke();
                fontPx(*this, 11);
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col(on ? (erica ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0xff, 0x8a, 0x8d }) : kChromeText2));
                text(o.x + o.w / 2, o.y + o.h / 2 + 1, on ? "RND ON" : "RND OFF", nullptr);
                drawChromeButton(*this, sec.roll.x, sec.roll.y, sec.roll.w, sec.roll.h, "ROLL", false);
            }
        }
        // the fold toggle: [RANGES ▾] folded, [▴] open
        const Box& tb = fDrawerOpen ? R.openToggle : R.foldToggle;
        drawChromeButton(*this, tb.x, tb.y, tb.w, tb.h, nullptr, false);
        const float tx = fDrawerOpen ? tb.x + tb.w / 2 : tb.x + tb.w - 18, ty = tb.y + tb.h / 2;
        beginPath();
        if (fDrawerOpen) { moveTo(tx - 4, ty + 2); lineTo(tx + 4, ty + 2); lineTo(tx, ty - 3); }
        else { moveTo(tx - 4, ty - 2); lineTo(tx + 4, ty - 2); lineTo(tx, ty + 3); }
        closePath();
        fillColor(col(kChromeText2));
        fill();
        if (!fDrawerOpen) {
            fontPx(*this, 12);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(kChromeText));
            text(tb.x + (tb.w - 18) / 2 + 2, ty + 1, "RANGES", nullptr);
            return;
        }
        for (int g = 0; g < maquina::kNumRandGroups; ++g) {
            if (!R.used[g]) continue;
            const Box& c = R.cell[g];
            const bool locked = fRand.lock[g];
            const Color tc = col(locked ? T.accentText : kChromeText);
            drawPadlock12(*this, c.x, c.y + 1, locked, tc);
            useFace(*this, "mono-sb");
            fontPx(*this, 11);
            textLetterSpacing(11 * 0.08f);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(tc);
            scissor(c.x, c.y, c.w, 17);
            text(c.x + 18, c.y + 8, maquina::kRandGroups[g].title, nullptr);
            resetScissor();
            textLetterSpacing(0);
            useFace(*this, "mono");
            const Bar b = barOf(c);
            const bool hot = fRangeDrag / 2 == g && fRangeDrag >= 0;
            drawRangeBar(*this, b.x, b.y, b.w, fRand.min[g], fRand.max[g], locked, !locked && (fRandHover == g || hot),
                         hot ? fRangeDrag % 2 : -1);
            char buf[32];
            if (locked) std::snprintf(buf, sizeof buf, "locked");
            else std::snprintf(buf, sizeof buf, "%d\xe2\x80\x93%d %%", fRand.min[g], fRand.max[g]);
            fontPx(*this, 11);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(hot ? kChromeText : kChromeText2));
            text(c.x, c.y + 43, buf, nullptr);
        }
    }

    // panel print: upper case, letter-spaced; '\n' = next line; (x, yBottom) = the last
    // line's centre-bottom
    void printLabel(const char* label, float x, float yCentreLast, float px, float spacingEm, Rgb c)
    {
        std::string s = label ? label : "";
        for (char& ch : s) ch = char(std::toupper(ch));
        std::vector<std::string> lines;
        size_t a = 0;
        for (size_t b; (b = s.find('\n', a)) != std::string::npos; a = b + 1) lines.push_back(s.substr(a, b - a));
        lines.push_back(s.substr(a));
        textLetterSpacing(px * spacingEm);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col(c));
        const float lh = px * 1.15f;
        for (size_t k = 0; k < lines.size(); ++k)
            text(x, yCentreLast - lh * float(lines.size() - 1 - k), lines[k].c_str(), nullptr);
        textLetterSpacing(0);
    }

    void drawDeco(const Deco& d)
    {
        const Theme& T = theme();
        switch (d.kind) {
        case Deco::VRule:
        case Deco::HRule:
            beginPath();
            rect(d.b.x, d.b.y, d.b.w, d.b.h);
            fillColor(col(T.print));
            fill();
            break;
        case Deco::Dotted:
            drawDotted(*this, d.b.x, d.b.y, d.b.x + d.b.w, d.b.y + d.b.h, { 0x77, 0x77, 0x6f });
            break;
        case Deco::Divider:
            beginPath();
            rect(d.b.x, d.b.y, d.b.w, d.b.h);
            fillColor(col({ 0xb5, 0xb5, 0xb0 }));
            fill();
            break;
        case Deco::RuleText: // ── TITLE ── (small print); Dredrum: the column name in pixel type
            if (kTheme == ThemeId::Erica) {
                useFace(*this, "pixel-b");
                fontPx(*this, 18);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(col({ 0xff, 0xff, 0xff }));
                text(d.b.x, d.b.y, d.text, nullptr);
                useFace(*this, "mono");
                break;
            }
            {
            useFace(*this, "print-sm");
            fontPx(*this, 10.5f);
            std::string t = d.text ? d.text : "";
            for (char& ch : t) ch = char(std::toupper(ch));
            textLetterSpacing(10.5f * 0.06f);
            const float tw = textWidth(t.c_str()), cx = d.b.x + d.b.w / 2;
            const float ledW = d.led ? 16.f : 0.f; // an LED before the title (Klang's LOW-PASS GATE)
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(cx + ledW / 2, d.b.y, t.c_str(), nullptr);
            textLetterSpacing(0);
            beginPath();
            rect(d.b.x, d.b.y - 0.75f, d.b.w / 2 - tw / 2 - 6 - ledW / 2, 1.5f);
            rect(cx + tw / 2 + 6 + ledW / 2, d.b.y - 0.75f, d.b.w / 2 - tw / 2 - 6 - ledW / 2, 1.5f);
            fill();
            if (d.led) drawSmallLed(cx - tw / 2 - ledW / 2 + 4, d.b.y, true, d.rgb);
            useFace(*this, "mono");
            break;
        }
        case Deco::Heading: { // DISTORTION, underlined (Acida FX)
            useFace(*this, "print-xb");
            fontPx(*this, 11);
            textLetterSpacing(11 * 0.14f);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(d.b.x, d.b.y + 6.5f, d.text, nullptr);
            const float tw = textWidth(d.text);
            textLetterSpacing(0);
            beginPath();
            rect(d.b.x, d.b.y + 15.5f, tw, 1.5f);
            fill();
            useFace(*this, "mono");
            break;
        }
        case Deco::Title: { // Maquina Strings: (LED) TITLE ────────
            float x = d.b.x;
            if (d.led) {
                drawSmallLed(x + 4, d.b.y, true, d.rgb);
                x += 18;
            }
            std::string t = d.text ? d.text : "";
            for (char& ch : t) ch = char(std::toupper(ch));
            useFace(*this, "print");
            fontPx(*this, 13);
            textLetterSpacing(13 * 0.1f);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(x, d.b.y, t.c_str(), nullptr);
            const float tw = textWidth(t.c_str());
            textLetterSpacing(0);
            if (d.b.w > 0 && x + tw + 12 < d.b.x + d.b.w) {
                beginPath();
                rect(x + tw + 12, d.b.y - 0.75f, d.b.x + d.b.w - (x + tw + 12), 1.5f);
                fill();
            }
            useFace(*this, "mono");
            break;
        }
        case Deco::Led:
            drawSmallLed(d.b.x, d.b.y, true, d.rgb);
            if (d.text) { // its label, after (b.w > 0) or before it
                std::string t = d.text;
                for (char& ch : t) ch = char(std::toupper(ch));
                useFace(*this, "print");
                fontPx(*this, 11);
                textLetterSpacing(11 * 0.08f);
                textAlign((d.b.w >= 0 ? ALIGN_LEFT : ALIGN_RIGHT) | ALIGN_MIDDLE);
                fillColor(col(T.print));
                text(d.b.w >= 0 ? d.b.x + 10 : d.b.x - 10, d.b.y + 0.5f, t.c_str(), nullptr);
                textLetterSpacing(0);
                useFace(*this, "mono");
            }
            break;
        case Deco::Pixel: // Dredrum: a grey 7 px square
            beginPath();
            rect(d.b.x, d.b.y, d.b.w, d.b.h);
            fillColor(col({ 0x5a, 0x5a, 0x5a }));
            fill();
            break;
        case Deco::Seam: // the panel's seam: a dark line with a light one under it
            beginPath();
            rect(d.b.x, d.b.y, d.b.w, 1);
            fillColor(col({ 0x8d, 0x8d, 0x89 }));
            fill();
            beginPath();
            rect(d.b.x, d.b.y + 1, d.b.w, 1);
            fillColor(Color(1.f, 1.f, 1.f, 0.75f));
            fill();
            break;
        case Deco::GrSection: { // grey section, title strip
            drawGrSection(*this, d.b.x, d.b.y, d.b.w, d.b.h);
            if (d.text) {
                useFace(*this, "print-xb");
                fontPx(*this, 12);
                textLetterSpacing(12 * 0.12f);
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col(T.print));
                text(d.b.x + d.b.w / 2, d.b.y + 12.5f, d.text, nullptr);
                textLetterSpacing(0);
                useFace(*this, "mono");
            }
            break;
        }
        case Deco::LxrBox: { // outlined section, the title on its top edge
            if (kTheme == ThemeId::DarkMetal) {
                // Sleek recessed matte anodized well for brushed black aluminum
                beginPath();
                roundedRect(d.b.x, d.b.y, d.b.w, d.b.h, 6.f);
                fillColor(Color(0.f, 0.f, 0.f, 0.24f));
                fill();
                strokeColor(col({ 0x2c, 0x30, 0x38 }));
                strokeWidth(1.f);
                stroke();
                if (d.text) {
                    useFace(*this, "print");
                    fontPx(*this, 11.5f);
                    textLetterSpacing(11.5f * 0.08f);
                    const float tw = textWidth(d.text);
                    // Subtle pill backdrop behind title on top border
                    beginPath();
                    roundedRect(d.b.x + d.b.w * 0.5f - tw * 0.5f - 8.f, d.b.y - 7.f, tw + 16.f, 14.f, 3.f);
                    fillColor(col({ 0x16, 0x18, 0x1c }));
                    fill();
                    textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                    fillColor(col({ 0xd0, 0xd4, 0xdc }));
                    text(d.b.x + d.b.w / 2, d.b.y, d.text, nullptr);
                    textLetterSpacing(0);
                    useFace(*this, "mono");
                }
                break;
            }
            useFace(*this, "print");
            fontPx(*this, 12.5f);
            textLetterSpacing(12.5f * 0.06f);
            const float tw = d.text ? textWidth(d.text) : 0.f;
            drawLxrBox(*this, d.b.x, d.b.y, d.b.w, d.b.h, tw);
            if (d.text) {
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col(T.print));
                text(d.b.x + d.b.w / 2, d.b.y, d.text, nullptr);
            }
            textLetterSpacing(0);
            useFace(*this, "mono");
            break;
        }
        case Deco::Logo:
            if (kTheme == ThemeId::Lxr) { // KICK / DIGITAL DRUM VOICE
                std::string n = voiceDef().name;
                for (char& ch : n) ch = char(std::toupper(ch));
                const float y0 = d.b.y + (d.b.h - 49) / 2;
                useFace(*this, "logo");
                float px = 30;
                fontPx(*this, px);
                textLetterSpacing(px * 0.02f);
                if (const float tw = textWidth(n.c_str()); tw > d.b.w) { // CYMBAL: a little smaller
                    px *= d.b.w / tw;
                    fontPx(*this, px);
                    textLetterSpacing(px * 0.02f);
                }
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(col(T.print));
                text(d.b.x, y0 + 15, n.c_str(), nullptr);
                useFace(*this, "print");
                fontPx(*this, 11.5f);
                textLetterSpacing(11.5f * 0.14f);
                fillColor(col({ 0xd8, 0xd8, 0xd8 }));
                text(d.b.x, y0 + 30 + 6 + 6.5f, "DIGITAL DRUM VOICE", nullptr);
                textLetterSpacing(0);
                useFace(*this, "mono");
                break;
            }
            if (kTheme == ThemeId::Erica || kTheme == ThemeId::DarkMetal) { // DREDRUM, AETHER, or ELEKTRON DARKMETAL
                const float top = d.b.y + (d.b.h - 52) / 2;
                if (kTheme == ThemeId::DarkMetal) {
                    const auto ek = maquina::elektron::pluginKindForVoice(voiceDef().voice);
                    std::string up = voiceDef().name;
                    for (char& ch : up) ch = char(std::toupper(static_cast<unsigned char>(ch)));
                    useFace(*this, "pixel-b");
                    float px = 28.f;
                    fontPx(*this, px);
                    textLetterSpacing(px * 0.02f);
                    if (const float tw = textWidth(up.c_str()); tw > d.b.w) {
                        px *= d.b.w / tw;
                        fontPx(*this, px);
                        textLetterSpacing(px * 0.02f);
                    }
                    textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                    fillColor(col({ 0xff, 0xff, 0xff }));
                    text(d.b.x, top + 16.f, up.c_str(), nullptr);
                    useFace(*this, "print");
                    fontPx(*this, 10.5f);
                    textLetterSpacing(10.5f * 0.11f);
                    fillColor(col(T.accentText));
                    text(d.b.x, top + 30.f + 12.f, maquina::elektron::pluginSubtitle(ek), nullptr);
                    textLetterSpacing(0);
                    useFace(*this, "mono");
                    break;
                }
                const bool aether = maquina::isAether(voiceDef().voice);
                const bool aetherFx = voiceDef().voice == maquina::kAetherFxVoice;
                useFace(*this, "pixel-b");
                fontPx(*this, aether ? 34.f : 30.f);
                textLetterSpacing((aether ? 34.f : 30.f) * 0.02f);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(col({ 0xff, 0xff, 0xff }));
                text(d.b.x, top + 15, aether ? "AETHER" : "DREDRUM", nullptr);
                useFace(*this, "print");
                fontPx(*this, 12);
                textLetterSpacing(12 * 0.14f);
                fillColor(col({ 0xbd, 0xbd, 0xbd }));
                char subBuf[40];
                if (!aether) std::snprintf(subBuf, sizeof subBuf, "8-BIT PERCUSSION \xc2\xb7 3 OSC");
                else if (aetherFx) std::snprintf(subBuf, sizeof subBuf, "FX \xc2\xb7 STEREO SPACE");
                else std::snprintf(subBuf, sizeof subBuf, "TEXTURE VOICE \xc2\xb7 %d ALGOS", maquina::aether::kNumAlgos);
                text(d.b.x, top + 30 + 8 + 7, subBuf, nullptr);
                textLetterSpacing(0);
                useFace(*this, "mono");
                break;
            }
            if (kTheme == ThemeId::Mutable) { // black square + the name
                beginPath();
                roundedRect(d.b.x, d.b.y + d.b.h / 2 - 9, 18, 18, 3);
                fillColor(col(T.print));
                fill();
                useFace(*this, "logo");
                fontPx(*this, 24);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                text(d.b.x + 26, d.b.y + d.b.h / 2 + 1, voiceDef().name, nullptr);
                useFace(*this, "mono");
                break;
            }
            {
            // "Acida" / "Spice" / BASS LINE VOICE / the smiley (mockups/acida.html)
            const bool spice = maquina::isSpice(voiceDef().voice);
            const float cx = d.b.x + d.b.w / 2, top = d.b.y + (d.b.h - 136) / 2;
            useFace(*this, "logo");
            fontPx(*this, 32);
            textLetterSpacing(-0.64f);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(cx, top + 16, spice ? "Spice" : "Acida", nullptr);
            textLetterSpacing(0);
            useFace(*this, "mono-sb");
            fontPx(*this, 9.5f);
            textLetterSpacing(9.5f * 0.12f);
            fillColor(col(T.value));
            const char* subtitle = spice ? "DIODE ACID VOICE"
                                 : voiceDef().voice == maquina::kAcidaFxVoice ? "EFFECT CHAIN"
                                                                              : "BASS LINE VOICE";
            text(cx, top + 42, subtitle, nullptr);
            textLetterSpacing(0);
            useFace(*this, "mono");
            drawSmiley(*this, cx, top + 99, voiceDef().voice == maquina::kAcidaFxVoice ? 62.f : 74.f, T.print);
            }
            break;
        }
    }

    float valueFraction(uint32_t i) const
    {
        const float lo = minOf(i), hi = maxOf(i);
        return hi > lo ? (fValues[i] - lo) / (hi - lo) : 0.f;
    }

    // Klang's model banks; Klong's resonator models and polyphony (DESIGN-GUIDE §3.5)
    static Rgb clusterColour(const Ctl& c, int item, int bank)
    {
        static const Rgb kBanks[3] = { { 0x3f, 0xd3, 0x4a }, { 0xff, 0x3b, 0x30 }, { 0xff, 0xb0, 0x20 } };
        static const Rgb kModels[6] = { { 0xf0, 0x62, 0x92 }, { 0x4d, 0xb6, 0xac }, { 0xf5, 0xc2, 0x42 },
                                        { 0x64, 0xb5, 0xf6 }, { 0xff, 0xff, 0xff }, { 0xb3, 0x9d, 0xdb } };
        static const Rgb kPoly[4] = { { 0xf0, 0x62, 0x92 }, { 0x4d, 0xb6, 0xac }, { 0x64, 0xb5, 0xf6 }, { 0xf5, 0xc2, 0x42 } };
        if (c.n == 8) return kBanks[std::clamp(bank, 0, 2)];
        if (c.n == 4) return kPoly[std::clamp(item, 0, 3)];
        return kModels[std::clamp(item, 0, 5)];
    }
    // a cluster shows one bank of n values: the first value of the bank holding the current one
    int clusterBase(const Ctl& c) const
    {
        const int lo = int(minOf(c.param)), range = int(maxOf(c.param)) - lo + 1, cur = intOf(int(c.param));
        return range > c.n && c.n > 0 ? lo + (cur - lo) / c.n * c.n : lo;
    }
    void stepWrap(uint32_t param, int d)
    {
        const int lo = int(minOf(param)), range = int(maxOf(param)) - lo + 1;
        const int v = lo + ((intOf(int(param)) - lo + d) % range + range) % range;
        setValue(param, float(v), true);
    }
    // a click on a new-look control with its own behaviour; false: the type's default
    bool lookClick(const Ctl& c, float x, float y, bool dbl)
    {
        switch (c.look) {
        case Ctl::Seg: { // the option under the mouse
            const VoiceParam& p = paramAt(voiceDef(), c.param);
            const int n = c.n ? c.n : p.numLabels, cols = c.cols ? c.cols : n, rows = (n + cols - 1) / cols;
            const float x0 = c.ax - c.bw / 2, y0 = c.ay - c.bh / 2;
            const int cx = std::clamp(int((x - x0) / (c.bw / float(cols))), 0, cols - 1);
            const int cy = std::clamp(int((y - y0) / (c.bh / float(rows))), 0, rows - 1);
            if (y >= y0 && y < y0 + c.bh) setValue(c.param, float(std::min(n - 1, cy * cols + cx)), true);
            return true;
        }
        case Ctl::LedLabel: setValue(c.param, intOf(int(c.param)) ? 0.f : 1.f, true); return true;
        case Ctl::RoundSel:
            for (int k = 0; k < c.n; ++k)
                if (std::fabs(x - c.xs[k]) <= 13) { setValue(c.param, float(k), true); return true; }
            return true;
        case Ctl::Stations: { // a station's row: REGISTER jumps to it
            const int k = int(std::floor((y - (c.ay - 9.25f)) / 18.5f));
            if (k >= 0 && k < maquina::strings::kNumStations)
                setValue(c.param, float(maquina::strings::stationValue(k)), true);
            return true;
        }
        case Ctl::HFader: // the cap jumps to the mouse, then follows it
            if (dbl) { setValue(c.param, defOf(c.param), true); return true; }
            setValue(c.param, minOf(c.param) + std::clamp((x - c.ax) / c.bw, 0.f, 1.f) * (maxOf(c.param) - minOf(c.param)),
                     true);
            beginDrag(int(c.param), x, y, 0);
            return true;
        case Ctl::Cluster: {
            if (c.prevX > 0 && std::fabs(x - c.prevX) <= 17) { stepWrap(c.param, -1); return true; }
            if (c.stepX > 0 && std::fabs(x - c.stepX) <= 17) { stepWrap(c.param, 1); return true; }
            const int base = clusterBase(c);
            for (int k = 0; k < c.n; ++k)
                if (std::fabs(x - c.xs[k]) <= 9 && base + k <= int(maxOf(c.param))) {
                    setValue(c.param, float(base + k), true);
                    return true;
                }
            return true;
        }
        case Ctl::Window:
            if (dbl) setValue(c.param, defOf(c.param), true);
            else { fPopup = int(c.param); fPopupHover = -1; }
            return true;
        case Ctl::Segments: stepWrap(c.param, 1); return true;
        case Ctl::BfBadge: setValue(c.param, float(c.n), true); return true;
        case Ctl::GrStep: { // [‹] window [›]
            if (x < c.ax - c.bw / 2) setValue(c.param, fValues[c.param] - 1, true);
            else if (x > c.ax + c.bw / 2) setValue(c.param, fValues[c.param] + 1, true);
            else if (dbl) setValue(c.param, defOf(c.param), true);
            else { fPopup = int(c.param); fPopupHover = -1; }
            return true;
        }
        case Ctl::LxrSel: { // [o] window [o]: step buttons, the window opens the list
            if (std::fabs(x - (c.ax - c.bw / 2 - 12)) <= 10) setValue(c.param, fValues[c.param] - 1, true);
            else if (std::fabs(x - (c.ax + c.bw / 2 + 12)) <= 10) setValue(c.param, fValues[c.param] + 1, true);
            else if (dbl) setValue(c.param, defOf(c.param), true);
            else { fPopup = int(c.param); fPopupHover = -1; }
            return true;
        }
        case Ctl::ErButton: {
            if (kTheme == ThemeId::DarkMetal) {
                setValue(c.param, fValues[c.param] >= 0.5f ? 0.f : 1.f, true);
                return true;
            }
            return false;
        }
        default: return false;
        }
    }

    // Maquina Strings: FILTER's knobs read FREQ / FEEDBACK in COMB mode;
    // Maquina Nebel: all 9 knobs re-label dynamically for Oliverb, Loop Delay, Beat Repeat, etc.
    const char* stringsLabel(const Ctl& c) const
    {
        if (maquina::isElektron(voiceDef().voice)) {
            const VoiceParam& vp = paramAt(voiceDef(), c.param);
            const uint16_t loc = vp.fwPar & 0xFF;
            if (loc >= 10 && loc < 18) {
                const auto ek = maquina::elektron::pluginKindForVoice(voiceDef().voice);
                int mp = -1;
                if (maquina::isElektronMulti(voiceDef().voice)) {
                    const int trk = int(vp.fwPar >> 8); // 1..16
                    char ms[20];
                    std::snprintf(ms, sizeof ms, "t%d_model", trk > 0 ? trk : (fElektronTrack + 1));
                    mp = findParam(ms);
                } else {
                    mp = findParam(maquina::isElektronDrum(voiceDef().voice) ? "ed_model" : "em_model");
                }
                const int mIdx = mp >= 0 ? intOf(mp) : 0;
                return maquina::elektron::machineSpec(ek, mIdx).pLabels[loc - 10];
            }
            return c.label;
        }
        if (maquina::isNebel(voiceDef().voice) && c.label) {
            static const int modeP = findParam("mode");
            if (modeP >= 0) {
                const char* sym = paramAt(voiceDef(), c.param).symbol;
                return maquina::nebel::modeKnobLabel(intOf(modeP), sym, c.label);
            }
        }
        if (!maquina::isStrings(voiceDef().voice) || !c.label) return c.label;
        static const int mode = findParam("filter_mode");
        if (mode < 0 || intOf(mode) != 3) return c.label;
        const char* sym = paramAt(voiceDef(), c.param).symbol;
        if (!std::strcmp(sym, "filter_cutoff")) return "Freq";
        if (!std::strcmp(sym, "filter_reso")) return "Feedback";
        return c.label;
    }
    // Maquina Strings: a layer's knobs glow only while it is on (strings amber, wave + filter cyan),
    // the effects' (not GAIN) only while FX is on
    bool layerLit(const Ctl& c) const
    {
        if (!maquina::isStrings(voiceDef().voice)) return true;
        static const int strOn = findParam("strings_on"), waveOn = findParam("wave_on"), fxOn = findParam("fx_on");
        const Rgb ring = c.ledRgb;
        if (ring.r == 0xf0 && ring.g == 0xa0 && strOn >= 0) return intOf(strOn) != 0;
        if (ring.r == 0x3f && ring.g == 0xc1 && waveOn >= 0) return intOf(waveOn) != 0;
        if (fxOn >= 0) {
            const char* sym = paramAt(voiceDef(), c.param).symbol;
            for (const char* fx : { "fx_amount", "fx_slow", "fx_fast", "reverb" })
                if (!std::strcmp(sym, fx)) return intOf(fxOn) != 0;
        }
        return true;
    }
    // an 8 px LED (REGISTER's stations, section titles, the blend fader's ends)
    void drawSmallLed(float cx, float cy, bool on, Rgb c)
    {
        if (on) {
            beginPath();
            circle(cx, cy, 9);
            fillPaint(radialGradient(cx, cy, 2, 9, col(c, 140), col(c, 0)));
            fill();
        }
        beginPath();
        circle(cx, cy, 4);
        fillColor(col(on ? c : Rgb { 0xb4, 0xb4, 0xb0 }));
        fill();
    }

    // Mutable light grey (Klang, Klong, Klong FX, Strings)
    void drawCtlMutable(const Ctl& c)
    {
        const Theme& T = theme();
        const bool hot = fDrag == int(c.param) || fPopup == int(c.param);
        char buf[48];
        valueText(c.param, buf, sizeof buf);
        auto label = [&](const char* l, float x, float y, bool small, bool left) {
            std::string t = l ? l : "";
            for (char& ch : t) ch = char(std::toupper(ch));
            useFace(*this, small ? "print-sm" : "print");
            const float px = small ? 10.5f : 12.5f;
            fontPx(*this, px);
            textLetterSpacing(px * (small ? 0.06f : 0.05f));
            textAlign((left ? ALIGN_LEFT : ALIGN_CENTER) | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(x, y, t.c_str(), nullptr);
            textLetterSpacing(0);
        };
        auto value = [&](const char* v, float x, float y, bool left) {
            useFace(*this, "mono");
            fontPx(*this, 10.5f);
            textAlign((left ? ALIGN_LEFT : ALIGN_CENTER) | ALIGN_MIDDLE);
            fillColor(col(T.value));
            text(x, y, v, nullptr);
        };
        switch (c.look) {
        case Ctl::Plain: { // a knob
            const bool small = c.size < 45 && !c.bigLabel, left = c.labelX > 0;
            drawKnobStyled(*this, T.knob, c.ax, c.ay, c.size, valueFraction(c.param), hot,
                           c.led && layerLit(c) ? &c.ledRgb : nullptr);
            label(stringsLabel(c), left ? c.labelX : c.ax, c.labelY, small, left);
            if (c.valueY > 0) value(buf, left ? c.labelX : c.ax, c.valueY, left);
            break;
        }
        case Ctl::Seg: { // [A | B | C]: a light well, the chosen option black
            const VoiceParam& p = paramAt(voiceDef(), c.param);
            const int n = c.n ? c.n : p.numLabels, cols = c.cols ? c.cols : n, rows = (n + cols - 1) / cols;
            const float x = c.ax - c.bw / 2, y = c.ay - c.bh / 2, pad = 3;
            const float sw = (c.bw - 2 * pad) / float(cols), sh = (c.bh - 2 * pad) / float(rows);
            beginPath();
            roundedRect(x, y, c.bw, c.bh, 6);
            fillColor(col({ 0xd2, 0xd2, 0xce }));
            fill();
            const int cur = intOf(int(c.param));
            for (int k = 0; k < n; ++k) {
                const float sx = x + pad + sw * float(k % cols), sy = y + pad + sh * float(k / cols);
                if (k == cur) {
                    beginPath();
                    roundedRect(sx, sy, sw, sh, 4);
                    fillColor(col(hot ? Rgb { 0x2a, 0x2a, 0x2a } : Rgb { 0x1a, 0x1a, 0x1a }));
                    fill();
                }
                std::string t = c.segLabels ? c.segLabels[k] : (k < p.numLabels ? p.labels[k] : "");
                for (char& ch : t) ch = char(std::toupper(ch));
                useFace(*this, "mono-sb");
                const float px = sh < 24 ? 10.f : 11.f;
                fontPx(*this, px);
                textLetterSpacing(px * 0.06f);
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col(k == cur ? Rgb { 0xf4, 0xf4, 0xf2 } : Rgb { 0x1a, 0x1a, 0x1a }));
                text(sx + sw / 2, sy + sh / 2 + 0.5f, t.c_str(), nullptr);
                textLetterSpacing(0);
            }
            if (c.label) label(c.label, c.labelX > 0 ? c.labelX : c.ax, c.labelY, true, c.labelX > 0);
            break;
        }
        case Ctl::RoundSel: { // BANK (A) (B) (C) (D)
            const VoiceParam& p = paramAt(voiceDef(), c.param);
            const int cur = intOf(int(c.param));
            if (c.label) label(c.label, c.labelX, c.ay, true, true);
            for (int k = 0; k < c.n && k < p.numLabels; ++k) {
                const bool sel = k == cur;
                beginPath();
                circle(c.xs[k], c.ay, 12);
                fillColor(col(sel ? Rgb { 0x1a, 0x1a, 0x1a } : Rgb { 0xfb, 0xfb, 0xf9 }));
                fill();
                strokeColor(col(sel ? Rgb { 0x1a, 0x1a, 0x1a } : Rgb { 0xbd, 0xbd, 0xb9 }));
                strokeWidth(2);
                stroke();
                useFace(*this, "mono-sb");
                fontPx(*this, 11);
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col(sel ? Rgb { 0xf4, 0xf4, 0xf2 } : Rgb { 0x1a, 0x1a, 0x1a }));
                text(c.xs[k], c.ay + 0.5f, p.labels[k], nullptr);
            }
            break;
        }
        case Ctl::Stations: { // REGISTER's stations: the nearest one lit
            const int near = maquina::strings::nearestStation(intOf(int(c.param)));
            for (int k = 0; k < maquina::strings::kNumStations; ++k) {
                const float y = c.ay + 18.5f * float(k);
                drawSmallLed(c.ledX, y, k == near, c.ledRgb);
                std::string t = maquina::strings::kStationNames[k];
                for (char& ch : t) ch = char(std::toupper(ch));
                useFace(*this, k == near ? "mono-sb" : "mono");
                fontPx(*this, 11);
                textLetterSpacing(11 * 0.04f);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(col(k == near ? T.print : Rgb { 0x55, 0x55, 0x4f }));
                text(c.ledX + 12, y + 0.5f, t.c_str(), nullptr);
                textLetterSpacing(0);
            }
            break;
        }
        case Ctl::LedLabel: { // a layer's on / off: its LED lit when on
            const bool on = intOf(int(c.param)) != 0;
            drawSmallLed(c.ledX, c.ay, on, c.ledRgb);
            std::string t = c.label ? c.label : "";
            for (char& ch : t) ch = char(std::toupper(ch));
            useFace(*this, "print");
            fontPx(*this, 11);
            textLetterSpacing(11 * 0.08f);
            textAlign((c.labelX < 0 ? ALIGN_RIGHT : ALIGN_LEFT) | ALIGN_MIDDLE);
            fillColor(col(on ? T.print : Rgb { 0x8d, 0x8d, 0x88 }));
            text(c.labelX < 0 ? c.ledX - 10 : c.labelX, c.ay + 0.5f, t.c_str(), nullptr);
            textLetterSpacing(0);
            break;
        }
        case Ctl::HFader: { // the blend fader: dark up to the cap, light after it
            const float t = valueFraction(c.param), x0 = c.ax, x1 = c.ax + c.bw, cx = x0 + t * c.bw;
            beginPath();
            roundedRect(x0, c.ay - 1.5f, c.bw, 3, 1.5f);
            fillColor(col({ 0xb8, 0xb8, 0xb4 }));
            fill();
            beginPath();
            roundedRect(x0, c.ay - 1.5f, cx - x0, 3, 1.5f);
            fillColor(col(T.print));
            fill();
            (void)x1;
            boxShadow(*this, cx - 11, c.ay - 11, 22, 22, 4, 2, 4, 90);
            beginPath();
            roundedRect(cx - 11, c.ay - 11, 22, 22, 4);
            fillColor(col(hot ? Rgb { 0xf0, 0xf0, 0xee } : Rgb { 0xfb, 0xfb, 0xf9 }));
            fill();
            strokeColor(col(T.print));
            strokeWidth(2);
            stroke();
            beginPath();
            rect(cx - 5, c.ay - 1, 10, 2);
            fillColor(col(T.print));
            fill();
            break;
        }
        case Ctl::Window:
            useFace(*this, "mono");
            drawDarkWindow(*this, c.ax - c.bw / 2, c.ay - c.bh / 2, c.bw, c.bh, buf, hot);
            // small label under Klang's MODE / OUTPUT (104 px), large under Klong FX's NOTES (120)
            if (c.label) label(c.label, c.ax, c.labelY, c.bw < 110, false);
            break;
        case Ctl::Cluster: {
            if (c.label) label(c.label, c.labelX, c.ay, true, true);
            const int cur = intOf(int(c.param)), base = clusterBase(c), lo = int(minOf(c.param));
            const int bank = c.n ? (cur - lo) / c.n : 0;
            for (int k = 0; k < c.n; ++k) {
                const bool sel = cur == base + k;
                if (c.n == 8) drawLed(*this, c.xs[k], c.ay, sel, clusterColour(c, k, bank));
                else drawColourDot(*this, c.xs[k], c.ay, clusterColour(c, k, bank), sel, sel && bank > 0);
                if (c.n == 4) { // polyphony: the number after its dot
                    char n[4];
                    std::snprintf(n, sizeof n, "%d", base + k);
                    value(n, c.xs[k] + 13, c.ay, true);
                }
            }
            if (c.n != 8 && bank > 0) { // the second bank of models: an outer ring on the selected dot
                beginPath();
                circle(c.xs[std::clamp(cur - base, 0, c.n - 1)], c.ay, 12.5f);
                strokeColor(col(T.print));
                strokeWidth(1.2f);
                stroke();
            }
            if (c.ledX > 0) drawLed(*this, c.ledX, c.ay, true, clusterColour(c, cur - base, bank));
            if (c.prevX > 0) drawRoundButton(*this, c.prevX, c.ay, false);
            if (c.stepX > 0) drawRoundButton(*this, c.stepX, c.ay, false);
            break;
        }
        case Ctl::LedButton:
            drawLed(*this, c.ledX, c.ay, fValues[c.param] >= 0.5f, c.led ? c.ledRgb : Rgb { 0x3f, 0xd3, 0x4a });
            drawRoundButton(*this, c.stepX, c.ay, false);
            label(c.label, c.labelX, c.ay, true, true);
            break;
        case Ctl::Segments: { // OUTPUT: [ODD | EVEN] or [MONO]
            const float x = c.ax - c.bw / 2, y = c.ay - c.bh / 2;
            beginPath();
            roundedRect(x, y, c.bw, c.bh, 8);
            fillColor(col({ 0xc9, 0xc9, 0xc5 }));
            fill();
            strokeColor(col({ 0x8d, 0x8d, 0x88 }));
            strokeWidth(1.5f);
            stroke();
            const bool mono = intOf(int(c.param)) != 0;
            const char* segs[2] = { mono ? "MONO" : "ODD", "EVEN" };
            const int n = mono ? 1 : 2;
            const float sw = mono ? c.bw - 12 : 60;
            for (int k = 0; k < n; ++k) {
                const float sx = x + 6 + k * 66;
                beginPath();
                roundedRect(sx, y + 6, sw, c.bh - 12, 5);
                fillColor(col(hot ? Rgb { 0x2a, 0x2a, 0x2a } : Rgb { 0x1a, 0x1a, 0x1a }));
                fill();
                useFace(*this, "print");
                fontPx(*this, 12);
                textLetterSpacing(12 * 0.06f);
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col({ 0xf2, 0xf2, 0xee }));
                text(sx + sw / 2, y + c.bh / 2 + 1, segs[k], nullptr);
                textLetterSpacing(0);
            }
            label(c.label, c.ax, c.labelY, false, false);
            value(buf, c.ax, c.valueY, false);
            break;
        }
        default: break; // LXR looks
        }
        useFace(*this, "mono");
    }

    // ---- LXR black: the value as the red windows / display show it
    void lxrValue(uint32_t i, char* buf, size_t n) const
    {
        const VoiceParam& p = paramAt(voiceDef(), i);
        const int iv = intOf(int(i));
        if (p.kind == ParamKind::Int) std::snprintf(buf, n, p.offset < 0 || !std::strcmp(p.symbol, "gain") ? "%+d" : "%d", iv);
        else if (p.labels && iv >= 0 && iv < p.numLabels) std::snprintf(buf, n, "%s", lxrShortLabel(p.labels[iv]).c_str());
        else std::snprintf(buf, n, "%d", iv);
    }
    // the display follows the last parameter touched: its page and half
    void lxrTouch(uint32_t param)
    {
        if (layout().oled.w > 0) {
            if (maquina::isAether(voiceDef().voice) || maquina::isElektron(voiceDef().voice)) {
                fAetherLast = int(param);
                return;
            }
            const char* sym = paramAt(voiceDef(), param).symbol;
            if (!std::strncmp(sym, "osc", 3) && sym[3] >= '1' && sym[3] <= '3') fDreOsc = sym[3] - '1';
            return;
        }
        const LxrStrip& S = layout().lxr;
        if (!S.used) return;
        for (int k = 0; k < S.pages; ++k)
            for (int j = 0; j < 8; ++j)
                if (S.slot[k][j] == int(param)) { fLxrPage = k; fLxrHalf = j / 4; fLxrLast = int(param); return; }
    }
    bool lxrHasHalf(int page) const
    {
        for (int j = 4; j < 8; ++j)
            if (layout().lxr.slot[page][j] >= 0) return true;
        return false;
    }
    // page buttons (a lit page with a second half: flip it); the display flips halves too
    bool lxrStripClick(float x, float y)
    {
        const LxrStrip& S = layout().lxr;
        if (!S.used) return false;
        if (S.display.hit(x, y)) {
            if (lxrHasHalf(fLxrPage)) fLxrHalf ^= 1;
            return true;
        }
        for (int k = 0; k < S.pages; ++k)
            if (std::fabs(x - S.btnX[k]) <= 22 && y >= S.btnY - 15 && y <= S.labelY + 9) {
                if (k == fLxrPage) fLxrHalf = lxrHasHalf(k) ? fLxrHalf ^ 1 : 0;
                else { fLxrPage = k; fLxrHalf = 0; }
                return true;
            }
        return false;
    }
    void drawLxrStrip()
    {
        const Theme& T = theme();
        const LxrStrip& S = layout().lxr;
        const Box& d = S.display;
        drawLxrMatrix(*this, d.x, d.y, d.w, d.h, false);
        useFace(*this, "lcd");
        fontPx(*this, 32);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        const float colW = (d.w - 32) / 4, y1 = d.y + (d.h - 66) / 2 + 16, y2 = y1 + 34;
        for (int k = 0; k < 4; ++k) {
            const int p = S.slot[fLxrPage][fLxrHalf * 4 + k];
            if (p < 0) continue;
            std::string nm = lxrShortName(paramAt(voiceDef(), uint32_t(p)).symbol);
            if (p == fLxrLast)
                for (char& ch : nm) ch = char(std::toupper(ch));
            char buf[24];
            lxrValue(uint32_t(p), buf, sizeof buf);
            const float x = d.x + 16 + k * colW;
            glowText(*this, x, y1, nm.c_str(), kLxrRed, 6, 150);
            glowText(*this, x, y2, buf, kLxrRed, 6, 150);
        }
        // page buttons, their labels joined by rules
        useFace(*this, "print");
        fontPx(*this, 11.5f);
        textLetterSpacing(11.5f * 0.05f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        float prevEnd = S.lineX0;
        beginPath();
        for (int k = 0; k < S.pages; ++k) {
            drawLxrButton(*this, S.btnX[k], S.btnY, k == fLxrPage, false, false);
            const float tw = textWidth(S.name[k]);
            fillColor(col(T.print));
            text(S.btnX[k], S.labelY, S.name[k], nullptr);
            const float a = S.btnX[k] - tw / 2 - 6;
            if (a > prevEnd + 2) { beginPath(); rect(prevEnd, S.labelY - 0.75f, a - prevEnd, 1.5f); fillColor(col(kLxrLine)); fill(); }
            prevEnd = S.btnX[k] + tw / 2 + 6;
        }
        if (S.lineX1 > prevEnd + 2) { beginPath(); rect(prevEnd, S.labelY - 0.75f, S.lineX1 - prevEnd, 1.5f); fillColor(col(kLxrLine)); fill(); }
        textLetterSpacing(0);
        useFace(*this, "mono");
    }
    void drawCtlLxr(const Ctl& c)
    {
        const Theme& T = theme();
        const bool hot = fDrag == int(c.param) || fPopup == int(c.param);
        char buf[48];
        auto label = [&](const char* l, float x, float yLast) {
            if (!l) return;
            useFace(*this, "print");
            fontPx(*this, 11);
            printLabel(l, x, yLast, 11, 0.05f, T.print);
        };
        auto lcd = [&](const char* s, float x, float y, float px) {
            useFace(*this, "lcd");
            fontPx(*this, px);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            glowText(*this, x, y, s, hot ? mix(kLxrValue, { 0xff, 0xff, 0xff }, 0.3f) : kLxrValue, 5, 140);
        };
        switch (c.look) {
        case Ctl::LxrSel: {
            label(c.label, c.ax, c.labelY);
            const float wx = c.ax - c.bw / 2, wy = c.ay - c.bh / 2;
            drawLxrButton(*this, wx - 5 - 7, c.ay, false, true, false);
            drawLxrButton(*this, wx + c.bw + 5 + 7, c.ay, false, true, false);
            drawLxrMatrix(*this, wx, wy, c.bw, c.bh, false);
            lxrValue(c.param, buf, sizeof buf);
            lcd(buf, c.ax, c.ay + 1, 21);
            break;
        }
        case Ctl::LxrToggle:
            label(c.label, c.ax, c.labelY);
            drawLxrButton(*this, c.ax, c.ay, fValues[c.param] >= 0.5f, false, hot);
            break;
        case Ctl::LxrFader:
            label(c.label, c.ax, c.labelY);
            drawLxrFader(*this, c.ax - c.bw / 2, c.ay - c.bh / 2, c.bw, c.bh, valueFraction(c.param), hot);
            break;
        default: // knob
            label(c.label, c.ax, c.labelY);
            drawKnobStyled(*this, T.knob, c.ax, c.ay, c.size, valueFraction(c.param), hot);
            lxrValue(c.param, buf, sizeof buf);
            lcd(buf, c.ax, c.valueY, 22);
            break;
        }
        useFace(*this, "mono");
    }

    // ---- graphene (BL-101, BL-101 FX)
    // a slide switch lists the options top down from the last value (as printed on the S-1 / SH-101)
    static int grSwitchRow(int n, int value) { return n - 1 - std::clamp(value, 0, n - 1); }
    void drawCtlGraphene(const Ctl& c)
    {
        const Theme& T = theme();
        const bool hot = fDrag == int(c.param) || fPopup == int(c.param);
        char buf[48];
        valueText(c.param, buf, sizeof buf);
        auto label = [&](const char* l, float x, float y, bool left) {
            if (!l) return;
            std::string t = l;
            for (char& ch : t) ch = char(std::toupper(ch));
            useFace(*this, "print");
            fontPx(*this, 10);
            textLetterSpacing(10 * 0.06f);
            textAlign((left ? ALIGN_LEFT : ALIGN_CENTER) | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(x, y, t.c_str(), nullptr);
            textLetterSpacing(0);
        };
        auto value = [&](const char* v, float x, float y, bool left) {
            useFace(*this, "mono");
            fontPx(*this, 10.5f);
            textAlign((left ? ALIGN_LEFT : ALIGN_CENTER) | ALIGN_MIDDLE);
            fillColor(col(T.value));
            text(x, y, v, nullptr);
        };
        auto window = [&](float cx, float cy, float w, float h, const char* v, float px) {
            drawGrWindow(*this, cx - w / 2, cy - h / 2, w, h, hot);
            useFace(*this, "mono");
            fontPx(*this, px);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(kGrWindowText));
            text(cx, cy + 1, v, nullptr);
        };
        switch (c.look) {
        case Ctl::GrSlider:
            label(c.label, c.ax, c.labelY, false);
            drawGrSlider(*this, c.ax, c.ay - c.bh / 2, c.bh, valueFraction(c.param), c.n ? kGrGreen : kGrOrange, hot);
            value(buf, c.ax, c.valueY, false);
            break;
        case Ctl::GrSwitch: {
            const VoiceParam& p = paramAt(voiceDef(), c.param);
            const int n = std::max<int>(1, p.numLabels), cur = intOf(int(c.param));
            const float sy = c.ay - c.bh / 2;
            label(c.label, c.x + c.w / 2, c.labelY, false);
            drawGrSwitch(*this, c.ax - 7, sy, c.bh, grSwitchRow(n, cur), hot);
            useFace(*this, "print");
            fontPx(*this, 9.5f);
            textLetterSpacing(9.5f * 0.04f);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            for (int k = 0; k < n; ++k) {
                const int val = n - 1 - k;
                fillColor(col(val == cur ? T.print : Rgb { 0x8d, 0x8f, 0x94 }));
                text(c.labelX, sy + 20.f * float(k) + 10.5f, grOption(p.labels ? p.labels[val] : "").c_str(), nullptr);
            }
            textLetterSpacing(0);
            break;
        }
        case Ctl::GrLed:
            drawGrLedButton(*this, c.ax, c.ay, fValues[c.param] >= 0.5f, hot);
            label(c.label, c.ax, c.labelY, false);
            break;
        case Ctl::GrStep: {
            const bool left = c.labelX > 0;
            label(c.label, left ? c.labelX : c.ax, left ? c.ay : c.labelY, left);
            const float bx = c.ax - c.bw / 2;
            drawChromeButton(*this, bx - 4 - 26, c.ay - 13, 26, 26, "\xe2\x80\xb9", false);
            drawChromeButton(*this, bx + c.bw + 4, c.ay - 13, 26, 26, "\xe2\x80\xba", false);
            std::string v = buf;
            for (char& ch : v) ch = char(std::toupper(ch));
            window(c.ax, c.ay, c.bw, c.bh, v.c_str(), 12);
            break;
        }
        case Ctl::GrWin: { // MULTIPLY: x N, dragged like a knob
            label(c.label, c.labelX, c.ay, true);
            char m[16];
            std::snprintf(m, sizeof m, "\xc3\x97%d", intOf(int(c.param)));
            window(c.ax, c.ay, c.bw, c.bh, m, 12);
            break;
        }
        case Ctl::GrChip: { // NOISE: PINK / WHITE
            std::string v = buf;
            for (char& ch : v) ch = char(std::toupper(ch));
            window(c.ax, c.ay, c.bw, c.bh, v.c_str(), 9.5f);
            break;
        }
        default: { // knob; labelX > 0: label and value to its right
            const bool left = c.labelX > 0;
            if (c.label) label(c.label, left ? c.labelX : c.ax, c.labelY, left);
            drawKnobStyled(*this, T.knob, c.ax, c.ay, c.size, valueFraction(c.param), hot);
            value(buf, left ? c.labelX : c.ax, c.valueY, left);
            break;
        }
        }
        useFace(*this, "mono");
    }

    // ---- Befaco (Oneiroi, Oneiroi FX)
    // the parameter a control edits now: its SHIFT function while SHIFT is latched
    uint32_t effParam(const Ctl& c) const { return fShift && c.alt >= 0 ? uint32_t(c.alt) : c.param; }
    void bfText(const char* t, float x, float y, float px, Rgb c, const char* face = "print")
    {
        useFace(*this, face);
        fontPx(*this, px);
        textLetterSpacing(px * 0.02f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col(c));
        text(x, y, t, nullptr);
        textLetterSpacing(0);
    }
    // a white rounded box with dark text (SHIFT functions, CLEAR, SHIFT)
    void bfBox(const char* t, float cx, float cy, float px, bool hot)
    {
        useFace(*this, "print-m");
        fontPx(*this, px);
        textLetterSpacing(px * 0.03f);
        const float w = textWidth(t) + 10, h = px * 1.2f + 2;
        beginPath();
        roundedRect(cx - w / 2, cy - h / 2, w, h, 3);
        fillColor(col(hot ? Rgb { 0xff, 0xff, 0xff } : kBfWhite));
        fill();
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col({ 0x12, 0x12, 0x12 }));
        text(cx, cy + 1, t, nullptr);
        textLetterSpacing(0);
    }
    void drawCtlBefaco(const Ctl& c)
    {
        const uint32_t p = effParam(c);
        const bool hot = fDrag == int(p) || fPopup == int(p);
        char buf[48];
        switch (c.look) {
        case Ctl::BfKnob: {
            const float px = c.bh > 0 ? c.bh : 17.f;
            drawBfKnob(*this, c.ax, c.ay, c.size / 2, c.n, valueFraction(p), hot, c.bw);
            if (c.label) bfText(c.label, c.ax, c.labelY, px, kBfWhite, c.n >= 3 ? "print-m" : "print");
            // the value; with a SHIFT function: "main · shift", the edited one first while SHIFT is on
            valueText(c.param, buf, sizeof buf);
            std::string v = buf;
            if (c.alt >= 0) {
                char a[32];
                valueText(uint32_t(c.alt), a, sizeof a);
                v = fShift ? std::string(a) + " \xc2\xb7 " + buf : v + " \xc2\xb7 " + a;
            }
            if (!c.label) v = std::string("GAIN  ") + v; // OUT: GAIN +0 dB on one line
            bfText(v.c_str(), c.ax, c.valueY, c.label ? 10.5f : c.bh > 0 ? c.bh : 13.f, c.label ? kBfGrey : kBfWhite,
                   c.label ? "mono" : c.n >= 3 ? "print-m" : "print"); // Plethora: medium
            break;
        }
        case Ctl::BfShift:
            bfBox(c.label, c.ax, c.ay, 12.5f, hot || (fShift && c.type == CtlType::Knob));
            break;
        case Ctl::BfBadge: {
            const bool on = intOf(int(c.param)) == c.n;
            if (on) {
                beginPath();
                roundedRect(c.ax - c.bw / 2 - 6, c.ay - c.bh / 2 - 6, c.bw + 12, c.bh + 12, 8);
                fillPaint(boxGradient(c.ax - c.bw / 2, c.ay - c.bh / 2, c.bw, c.bh, 3, 8, Color(1.f, 80 / 255.f, 84 / 255.f, 0.6f), Color(1.f, 80 / 255.f, 84 / 255.f, 0.f)));
                fill();
            }
            beginPath();
            roundedRect(c.ax - c.bw / 2, c.ay - c.bh / 2, c.bw, c.bh, 3);
            fillColor(col(on ? Rgb { 0xff, 0x6b, 0x6e } : Rgb { 0x4a, 0x4a, 0x4a }));
            fill();
            bfText(c.label, c.ax, c.ay + 0.5f, 12, on ? Rgb { 0x12, 0x12, 0x12 } : Rgb { 0xe6, 0xe6, 0xe6 }, "print-m");
            break;
        }
        case Ctl::BfFader:
            drawBfFader(*this, c.ax, c.ay - c.bh / 2, c.bh, valueFraction(p), hot);
            bfText(c.label, c.ax, c.labelY, 17, kBfWhite);
            valueText(p, buf, sizeof buf);
            bfText(buf, c.ax, c.valueY, 10.5f, kBfGrey, "mono");
            break;
        case Ctl::BfButton: // RECORD glows while on; the others have an LED (ledX, prevX)
            drawBfButton(*this, c.ax, c.ay, c.size, fValues[c.param] >= 0.5f && c.ledX <= 0, hot);
            bfText(c.label, c.ax, c.labelY, c.bh > 0 ? c.bh : 17.f, kBfWhite, c.bh > 0 ? "print-m" : "print");
            if (c.ledX > 0) drawBfLed(*this, c.ledX, c.prevX, fValues[c.param] >= 0.5f ? 1.f : 0.f);
            break;
        case Ctl::Window: { // Plethora: the algorithm readouts, MODE (click = the list)
            beginPath();
            roundedRect(c.ax - c.bw / 2, c.ay - c.bh / 2, c.bw, c.bh, 3);
            fillColor(col({ 0x0a, 0x0a, 0x0a }));
            fill();
            strokeColor(col(hot ? kBfRed : Rgb { 0x33, 0x33, 0x33 }));
            strokeWidth(1);
            stroke();
            valueText(c.param, buf, sizeof buf);
            useFace(*this, "mono");
            fontPx(*this, 12);
            const float tw = textWidth(buf);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col({ 0xff, 0x6b, 0x6e }));
            text(c.ax - 8, c.ay + 1, buf, nullptr);
            const float ax = c.ax - 8 + tw / 2 + 12;
            beginPath();
            moveTo(ax - 4, c.ay - 2); lineTo(ax + 4, c.ay - 2); lineTo(ax, c.ay + 3); closePath();
            fillColor(col(kBfGrey));
            fill();
            if (c.label) bfText(c.label, c.ax, c.labelY, 12, kBfWhite, "print-m");
            break;
        }
        case Ctl::BfSwitch:
            if (c.n == 3) { // HP / BP / LP, HP on top
                const int cur = intOf(int(c.param));
                drawBfSwitch(*this, c.ax, c.ay, c.bh, 3, 2 - cur, hot);
                static const char* const kT[3] = { "HP", "BP", "LP" };
                for (int k = 0; k < 3; ++k)
                    bfText(kT[k], c.labelX, c.ay - 22 + 22.f * float(k), 13, 2 - k == cur ? kBfWhite : kBfGrey, "print-m");
                break;
            }
            if (c.n == 2) { // SOURCE: GRITTY | WHITE, horizontal
                const int cur = intOf(int(c.param));
                const float x = c.ax - c.bw / 2, y = c.ay - c.bh / 2;
                beginPath();
                roundedRect(x, y, c.bw, c.bh, 3);
                fillColor(col({ 0x05, 0x05, 0x05 }));
                fill();
                strokeColor(col({ 0xe6, 0xe6, 0xe6 }));
                strokeWidth(1.5f);
                stroke();
                const float lx = x + 3 + (cur ? c.bw - 36 : 0.f);
                for (int i = 0; i < 10; ++i) {
                    beginPath();
                    rect(lx + i * 3, y + 3, 3, c.bh - 6);
                    fillColor(col(i % 2 ? Rgb { 0x3a, 0x3a, 0x3a } : hot ? Rgb { 0x80, 0x80, 0x80 } : Rgb { 0x6a, 0x6a, 0x6a }));
                    fill();
                }
                bfBox("SOURCE", c.ax, c.ay + 32, 14, false);
                bfText("GRITTY", c.ax - 50, c.ay + 70, 15, cur == 0 ? kBfWhite : kBfGrey, "print-m");
                bfText("WHITE", c.ax + 50, c.ay + 70, 15, cur == 1 ? kBfWhite : kBfGrey, "print-m");
                break;
            }
            { // Oneiroi: SS / [WT]
            const int cur = intOf(int(c.param));
            drawBfSwitch(*this, c.ax, c.ay, c.bh, 2, cur, hot);
            useFace(*this, "print");
            fontPx(*this, 15);
            textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
            for (int k = 0; k < 2; ++k) { // "SS ●", "[WT] ●" (the dot drawn: not in Oswald)
                const float ly = c.ay + (k ? 12.f : -13.f);
                fillColor(col(cur == k ? kBfWhite : kBfGrey));
                text(c.ax - 36, ly, k ? "[WT]" : "SS", nullptr);
                beginPath();
                circle(c.ax - 26, ly, 3.5f);
                fill();
            }
            break;
        }
        case Ctl::GrStep: { // SYNC, SOURCE: [‹] red window [›]
            if (c.label) bfText(c.label, c.ax, c.labelY, 17, kBfWhite);
            const float bx = c.ax - c.bw / 2;
            useFace(*this, "mono");
            drawChromeButton(*this, bx - 6 - 26, c.ay - 13, 26, 26, "\xe2\x80\xb9", false);
            drawChromeButton(*this, bx + c.bw + 6, c.ay - 13, 26, 26, "\xe2\x80\xba", false);
            beginPath();
            roundedRect(bx, c.ay - c.bh / 2, c.bw, c.bh, 3);
            fillColor(col({ 0x05, 0x05, 0x05 }));
            fill();
            strokeColor(col(hot ? kBfRed : Rgb { 0x33, 0x33, 0x33 }));
            strokeWidth(1);
            stroke();
            valueText(c.param, buf, sizeof buf);
            bfText(buf, c.ax, c.ay + 1, 12.5f, { 0xff, 0x6b, 0x6e }, "mono");
            break;
        }
        default: break;
        }
        useFace(*this, "mono");
    }
    int bfLockGroup(int row) const // the randomizer group behind OSC / LOOPER / FX
    {
        static const char* const kKeys[4] = { nullptr, "oosc", "oloop", "ofx" };
        if (!kKeys[row]) return -1;
        for (int g = 0; g < maquina::kNumRandGroups; ++g)
            if (!std::strcmp(maquina::kRandGroups[g].key, kKeys[row])) return g;
        return -1;
    }
    // Plethora: a channel's program (or bank) step on the digit; wraps inside the bank
    void pleStep(int ch, int d)
    {
        const int p = findParam(ch ? "b_algo" : "a_algo");
        if (p < 0) return;
        const int v = intOf(p), bank = v / 10, prog = v % 10;
        const int nv = fPleBank ? ((bank + d) % 6 + 6) % 6 * 10 + prog : bank * 10 + ((prog + d) % 10 + 10) % 10;
        setValue(uint32_t(p), float(nv), true);
    }
    void drawPlethoraPanel()
    {
        const BfPanel& B = layout().bf;
        const float ox = B.ox, oy = B.oy, ex = B.ex;
        bfText("PLETHORA", ox + 497, oy + 24, 24, kBfWhite, "print-m");
        for (const float lx : { 30.f, 584.f }) {
            beginPath();
            rect(ox + lx, oy + 396, 380, 1.5f);
            fillColor(col(kBfWhite));
            fill();
        }
        // PROG A / PROG B: a red 7-segment-style digit each (program 1-10, 10 as 0; bank mode: 1-6)
        for (int k = 0; k < 2; ++k) {
            const Box& b = B.digit[k];
            beginPath();
            roundedRect(b.x, b.y, b.w, b.h, 3);
            fillColor(col({ 0x0a, 0x02, 0x02 }));
            fill();
            strokeColor(col({ 0x2c, 0x12, 0x12 }));
            strokeWidth(1);
            stroke();
            const int p = findParam(k ? "b_algo" : "a_algo");
            const int v = p >= 0 ? intOf(p) : 0;
            char d[16];
            std::snprintf(d, sizeof d, "%d", fPleBank ? v / 10 + 1 : (v % 10 + 1) % 10);
            useFace(*this, "mono-sb");
            fontPx(*this, 66);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            const bool sel = k == fPleSel;
            glowText(*this, b.x + b.w / 2, b.y + b.h / 2 + 3, d, sel ? Rgb { 0xff, 0x1e, 0x1e } : Rgb { 0x7a, 0x14, 0x14 }, 9, sel ? 190 : 60);
            bfText(k ? "PROG B" : "PROG A", b.x + b.w / 2, oy + 184, 15, sel ? kBfWhite : kBfGrey, "print-m");
        }
        drawBfLed(*this, ox + 470, oy + 218, fPleBank ? 1.f : 0.f, { 0x4a, 0x14, 0x16 });
        bfText("BANK", ox + 506, oy + 218, 12, kBfWhite, "print-m");
        bfText("[TAP=A/B]", ox + 497, oy + 244, 13, kBfWhite, "print-m");
        { // PROGRAM: black button with a white ring
            const float cx = ox + 497, cy = oy + 290;
            circleShadow(*this, cx, cy + 5, 37, 10, 255);
            beginPath();
            circle(cx, cy, 36.5f);
            fillColor(col(kBfWhite));
            fill();
            beginPath();
            circle(cx, cy, 35);
            fillColor(col({ 0x0a, 0x0a, 0x0a }));
            fill();
            beginPath();
            circle(cx, cy, 31);
            fillPaint(radialGradient(cx - 6, cy - 11, 0, 44, col(fPleDown ? Rgb { 0x55, 0x55, 0x55 } : Rgb { 0x3c, 0x3c, 0x3c }), col({ 0x0a, 0x0a, 0x0a })));
            fill();
        }
        bfText("PROGRAM", ox + 497, oy + 342, 17, kBfWhite, "print-m");
        bfText("[HOLD=BANK]", ox + 497, oy + 362, 12, kBfWhite, "print-m");
        useFace(*this, "mono-sb");
        fontPx(*this, 13);
        textLetterSpacing(13 * 0.3f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col(kBfGrey));
        text(ox + 497, oy + 562, "MAQUINA", nullptr);
        textLetterSpacing(0);
        // the expander
        bfText("EXT", ex + 150, oy + 24, 22, kBfWhite, "print-m");
        static const char* const kCh[3] = { "A", "B", "C" };
        for (int k = 0; k < 3; ++k) bfText(kCh[k], ex + 56 + 94.f * float(k), oy + 66, 26, kBfWhite, "print-m");
        beginPath();
        rect(ex + 20, oy + 494, 260, 1.5f);
        fillColor(col({ 0x3a, 0x3a, 0x3a }));
        fill();
        useFace(*this, "mono");
    }
    void drawBefacoPanel()
    {
        const BfPanel& B = layout().bf;
        if (B.plethora) { drawPlethoraPanel(); return; }
        const float ox = B.ox, oy = B.oy, ex = B.ex;
        auto title = [&](const char* t, float x, float y, float px = 27, float sp = 0.02f) {
            useFace(*this, "print-m");
            fontPx(*this, px);
            textLetterSpacing(px * sp);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(kBfWhite));
            text(x, y, t, nullptr);
            textLetterSpacing(0);
        };
        title(B.fx ? "ONEIROI FX" : "ONEIROI", ox + 545, oy + 20, 22, 0.08f);
        title("LOOPER", ox + 178, oy + 46);
        title(B.fx ? "INPUT" : "OSCILLATOR", ox + 178, oy + 272);
        title("FILTER", ox + 656, oy + 54);
        title("RESONATOR", ox + 897, oy + 54);
        title("ECHO", ox + 774, oy + 336);
        title("AMBIENCE", ox + 1017, oy + 326);
        if (B.fx) bfText("what the looper records", ox + 178, oy + 440, 13, kBfGrey);
        for (float lx : { 229.f, 324.f, 420.f, 803.f, 898.f, 993.f }) drawBfLadder(*this, ox + lx, oy + 572, 132);
        // SYNC LED (lit when SYNC is on), MOD LEVEL LED (brightness follows MOD LEVEL)
        const int sp = findParam("sync"), ml = findParam("mod_level");
        drawBfLed(*this, ox + 430, oy + 47, sp >= 0 && intOf(sp) != 0 ? 1.f : 0.f);
        bfText("SYNC", ox + 430, oy + 72, 17, kBfWhite);
        drawBfLed(*this, ox + 537, oy + 299, ml >= 0 ? valueFraction(uint32_t(ml)) : 0.f);
        // SHIFT
        drawBfButton(*this, ox + 430, oy + 415, 58, fShift, false);
        bfBox("SHIFT", ox + 430, oy + 462, 16, fShift);
        // randomizer: target (ALL / OSC / LOOPER / FX, padlocks), AMOUNT, ◀ ● ● ▶, RANDOM
        static const char* const kRows[4] = { "ALL", "OSC", "LOOPER", "FX" };
        const int tgt = fRand.oTarget % 4;
        for (int k = 0; k < 4; ++k) {
            if (B.fx && k == 1) continue;
            const int g = bfLockGroup(k);
            const bool locked = g >= 0 && fRand.lock[g];
            const Rgb c = locked ? kBfRed : k == tgt ? kBfWhite : kBfGrey;
            bfText(kRows[k], ox + (k == 2 ? 532.f : 540.f), B.rowY[k], 16, c);
            if (g >= 0) drawPadlock12(*this, ox + 494 - 6, B.rowY[k] - 8, locked, col(c));
        }
        // the target lever: rows 0..3 (FX: ALL, LOOPER, FX at rows 0, 2, 3)
        drawBfSwitch(*this, ox + 584, oy + 602, 118, 4, tgt, false);
        const int amt = fRand.oAmount % 3;
        for (int k = 0; k < 3; ++k) drawBfLed(*this, ox + 634, oy + 576 + 22.f * float(k), 0.f, k == amt ? kBfWhite : Rgb { 0x55, 0x55, 0x55 });
        drawBfSwitch(*this, ox + 664, oy + 598, 72, 3, amt, false);
        bfText("AMOUNT", ox + 650, oy + 654, 17, kBfWhite);
        const bool canUndo = fRunActive && !fRedo, canRedo = fRunActive && fRedo;
        for (int k = 0; k < 2; ++k) { // ◀ ▶ (drawn: not in Oswald)
            const float cx = ox + (k ? 576.f : 512.f), cy = oy + 680, d = k ? 1.f : -1.f;
            beginPath();
            moveTo(cx + 7 * d, cy);
            lineTo(cx - 6 * d, cy - 8);
            lineTo(cx - 6 * d, cy + 8);
            closePath();
            fillColor(col((k ? canRedo : canUndo) ? kBfWhite : kBfGrey));
            fill();
        }
        drawBfLed(*this, ox + 534, oy + 680, 0.f, canUndo ? kBfWhite : Rgb { 0x55, 0x55, 0x55 });
        drawBfLed(*this, ox + 554, oy + 680, 0.f, canRedo ? kBfWhite : Rgb { 0x55, 0x55, 0x55 });
        drawBfButton(*this, ox + 640, oy + 710, 58, false, false);
        bfText("RANDOM", ox + 640, oy + 760, 17, kBfWhite);
        useFace(*this, "mono-sb");
        fontPx(*this, 15);
        textLetterSpacing(15 * 0.3f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col(kBfGrey));
        text(ox + 545, oy + 806, "MAQUINA", nullptr);
        textLetterSpacing(0);
        // the expander
        title("EXT", ex + 102, oy + 20, 22, 0.08f);
        if (!B.fx) title("ENVELOPE", ex + 102, oy + 72);
        const float dy = B.fx ? 180 : 494;
        beginPath();
        rect(ex + 24, oy + dy, 204 - 48, 1.5f);
        fillColor(col({ 0x3a, 0x3a, 0x3a }));
        fill();
        title("SYNC", ex + 102, oy + (B.fx ? 90 : 530));
        title("OUT", ex + 102, oy + (B.fx ? 230 : 650));
        useFace(*this, "mono");
    }
    // the panel's own buttons: SHIFT, the randomizer
    bool bfClick(float x, float y)
    {
        const BfPanel& B = layout().bf;
        if (!B.used) return false;
        if (B.plethora) {
            for (int k = 0; k < 2; ++k)
                if (B.digit[k].hit(x, y)) { fPleSel = k; repaint(); return true; }
            if (B.program.hit(x, y)) { fPleDown = std::max<uint>(1, fClickTime); repaint(); return true; }
            return false;
        }
        if (B.shift.hit(x, y)) { fShift = !fShift; repaint(); return true; }
        if (B.random.hit(x, y)) { doRandom(); return true; }
        if (B.prev.hit(x, y)) { if (fRunActive && !fRedo) doBack(); return true; }
        if (B.next.hit(x, y)) { if (fRunActive && fRedo) doBack(); return true; }
        auto setTarget = [&](int row) {
            if (B.fx && row == 1) row = y < B.rowY[1] ? 0 : 2; // FX: no oscillators
            fRand.oTarget = uint8_t(row);
            saveRand();
            repaint();
        };
        if (B.target.hit(x, y)) { setTarget(std::clamp(int((y - B.target.y) / (B.target.h / 4)), 0, 3)); return true; }
        if (B.amount.hit(x, y)) {
            fRand.oAmount = uint8_t(std::clamp(int((y - B.amount.y) / (B.amount.h / 3)), 0, 2));
            saveRand();
            repaint();
            return true;
        }
        for (int k = 0; k < 4; ++k) {
            if (std::fabs(y - B.rowY[k]) > 12 || (B.fx && k == 1)) continue;
            if (std::fabs(x - (B.ox + 494)) <= 12) { // padlock
                if (const int g = bfLockGroup(k); g >= 0) {
                    fRand.lock[g] = !fRand.lock[g];
                    saveRand();
                    repaint();
                }
                return true;
            }
            if (x > B.ox + 510 && x < B.ox + 570) { setTarget(k); return true; } // the row's name
        }
        return false;
    }

    // ---- Erica (Dredrum)
    void erText(const char* t, float x, float y, float px, Rgb c, const char* face, int align = ALIGN_CENTER, float sp = 0.04f)
    {
        useFace(*this, face);
        fontPx(*this, px);
        textLetterSpacing(px * sp);
        textAlign(align | ALIGN_MIDDLE);
        fillColor(col(c));
        std::string u = t;
        for (char& ch : u) ch = char(std::toupper(ch));
        text(x, y, u.c_str(), nullptr);
        textLetterSpacing(0);
    }
    void drawCtlErica(const Ctl& c)
    {
        const bool hot = fDrag == int(c.param) || fPopup == int(c.param);
        char buf[48];
        valueText(c.param, buf, sizeof buf);
        const Rgb white { 0xf2, 0xf2, 0xf2 }, val { 0xbd, 0xbd, 0xbd };
        const VoiceParam& vp = paramAt(voiceDef(), c.param);
        switch (c.look) {
        case Ctl::ErKnob: {
            const bool bip = maquina::isAether(voiceDef().voice) && vp.kind == ParamKind::Int && vp.offset < 0 &&
                             std::strcmp(vp.symbol, "gain") != 0 && std::strcmp(vp.symbol, "in_gain") != 0;
            drawErKnob(*this, c.ax, c.ay, c.size, valueFraction(c.param), hot, bip);
            erText(c.label, c.ax, c.labelY, c.n ? 11.f : 13.f, white, "print");
            erText(buf, c.ax, c.valueY, 11, val, "pixel", ALIGN_CENTER, 0);
            break;
        }
        case Ctl::ErButton:
            if (c.n == 1) { // Compact Erica inline header ON/OFF pill (Aether LFO / Shift Reg / Attractor / Wander)
                const bool on = fValues[c.param] >= 0.5f;
                beginPath();
                roundedRect(c.x, c.y, c.w, c.h, 2.f);
                fillColor(col(on ? Rgb { 0x1b, 0x1b, 0x1b } : Rgb { 0x11, 0x11, 0x11 }));
                fill();
                strokeColor(col(hot ? Rgb { 0xff, 0xff, 0xff } : (on ? Rgb { 0x8e, 0x8e, 0x8e } : Rgb { 0x3e, 0x3e, 0x3e })));
                strokeWidth(1.f);
                stroke();
                const float lx = c.x + 9.f, ly = c.ay;
                if (on) {
                    beginPath();
                    circle(lx, ly, 6.5f);
                    fillPaint(radialGradient(lx, ly, 1.5f, 6.5f, Color(1.f, 1.f, 1.f, 0.55f), Color(1.f, 1.f, 1.f, 0.f)));
                    fill();
                }
                beginPath();
                circle(lx, ly, 3.f);
                fillColor(col(on ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x3a, 0x3a, 0x3a }));
                fill();
                char plbl[16];
                if (c.label) std::snprintf(plbl, sizeof plbl, "%s %s", c.label, on ? "ON" : "OFF");
                else std::snprintf(plbl, sizeof plbl, "%s", on ? "ON" : "OFF");
                erText(plbl, c.x + 15.f + (c.w - 17.f) * 0.5f, c.ay + 0.5f, 9.5f,
                       on ? Rgb { 0xf4, 0xf4, 0xf4 } : Rgb { 0x6e, 0x6e, 0x6e }, "pixel", ALIGN_CENTER, 0.03f);
            } else {
                drawErButton(*this, c.ax, c.ay, c.size, fValues[c.param] >= 0.5f, hot);
                erText(c.label, c.ax, c.labelY, 11, white, "print");
            }
            break;
        case Ctl::ErBat: { // 2-position bat toggle (TRIG/GATE, GATE/DRONE, STEREO/MONO)
            const int cur = intOf(int(c.param));
            const char* topLbl = (vp.labels && vp.numLabels >= 2) ? vp.labels[0] : "TRIG";
            const char* botLbl = (vp.labels && vp.numLabels >= 2) ? vp.labels[1] : "GATE";
            erText(c.label, c.labelX, c.labelY, 13, white, "print");
            drawErBat(*this, c.ax, c.ay, cur != 0, hot);
            erText(topLbl, c.ax - 17, c.ay - 12, 11, cur == 0 ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x8a, 0x8a, 0x8a }, "print", ALIGN_RIGHT);
            erText(botLbl, c.ax - 17, c.ay + 12, 11, cur == 1 ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x8a, 0x8a, 0x8a }, "print", ALIGN_RIGHT);
            break;
        }
        case Ctl::LxrSel: { // [o] OLED window [o], optional label above (Aether BANK 1 / PROC)
            if (c.label) {
                char hdr[24];
                if (maquina::isAether(voiceDef().voice) && !std::strcmp(vp.symbol, "algorithm")) {
                    const auto& info = maquina::aether::algoInfo(intOf(int(c.param)));
                    std::snprintf(hdr, sizeof hdr, "BANK %d", int(info.bank));
                    erText(hdr, c.ax, c.labelY, 12, white, "print");
                    std::snprintf(buf, sizeof buf, "%s", info.bankName);
                } else {
                    erText(c.label, c.ax, c.labelY, 12, white, "print");
                }
            }
            drawErButton(*this, c.ax - c.bw / 2 - 12.5f, c.ay, 13, false, false);
            drawErButton(*this, c.ax + c.bw / 2 + 12.5f, c.ay, 13, false, false);
            drawErOled(*this, c.ax - c.bw / 2, c.ay - c.bh / 2, c.bw, c.bh, hot);
            erText(buf, c.ax, c.ay + 1, 11.5f, { 0xff, 0xff, 0xff }, "pixel", ALIGN_CENTER, 0.05f);
            break;
        }
        case Ctl::Window: { // Aether Erica monochrome OLED selector window (proc_mode, sloth_speed, M1..M4 SRC/DST)
            if (maquina::isAether(voiceDef().voice) && !std::strcmp(vp.symbol, "proc_mode") && intOf(int(c.param)) == 0) {
                const int ap = findParam("algorithm");
                const auto& info = maquina::aether::algoInfo(ap >= 0 ? intOf(ap) : 0);
                std::snprintf(buf, sizeof buf, "AUTO\xc2\xb7%s",
                              info.proc == maquina::aether::ProcMode::Chamber ? "CHM" : "DIF");
            }
            const float x = c.ax - c.bw / 2, y = c.ay - c.bh / 2;
            drawErOled(*this, x, y, c.bw, c.bh, hot);
            const bool active = std::strcmp(buf, "Off") != 0;
            const float fpx = std::strlen(buf) >= 9 ? 9.5f : 10.5f;
            erText(buf, c.ax - 5, c.ay + 1, fpx, active ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x78, 0x78, 0x78 },
                   "pixel", ALIGN_CENTER, 0.02f);
            const float ax = x + c.bw - 8.5f;
            beginPath();
            moveTo(ax - 3.f, c.ay - 1.5f); lineTo(ax + 3.f, c.ay - 1.5f); lineTo(ax, c.ay + 2.5f); closePath();
            fillColor(col(hot ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x90, 0x90, 0x90 }));
            fill();
            if (c.label) erText(c.label, c.ax, c.labelY, 10.5f, white, "print");
            break;
        }
        default: break;
        }
        useFace(*this, "mono");
    }
    // the OLED: the last-touched oscillator, its wave as an 8-bit step drawing
    void drawDredrumOled()
    {
        const Box& o = layout().oled;
        drawErOled(*this, o.x, o.y, o.w, o.h, false);
        char sym[24], v[32];
        auto P = [&](const char* f) { std::snprintf(sym, sizeof sym, "osc%d_%s", fDreOsc + 1, f); return findParam(sym); };
        auto val = [&](const char* f) -> std::string {
            const int p = P(f);
            if (p < 0) return "";
            valueText(uint32_t(p), v, sizeof v);
            return v;
        };
        const Rgb w { 0xff, 0xff, 0xff };
        const float l = o.x + 16, r = o.x + o.w - 16, cx = o.x + o.w / 2, t1 = o.y + 10 + 7, t2 = t1 + 14, b = o.y + o.h - 10 - 7;
        char osc[16];
        std::snprintf(osc, sizeof osc, "OSC %d", fDreOsc + 1);
        erText(osc, l, t1, 12, w, "pixel", ALIGN_LEFT, 0.06f);
        erText(val("wave").c_str(), l, t2, 12, w, "pixel", ALIGN_LEFT, 0.06f);
        erText("PITCH", cx, t1, 12, w, "pixel", ALIGN_CENTER, 0.06f);
        erText(val("pitch").c_str(), cx, t2, 12, w, "pixel", ALIGN_CENTER, 0.06f);
        erText("DROP", r, t1, 12, w, "pixel", ALIGN_RIGHT, 0.06f);
        erText(val("drop").c_str(), r, t2, 12, w, "pixel", ALIGN_RIGHT, 0.06f);
        erText(("DECAY " + val("decay")).c_str(), l, b, 12, w, "pixel", ALIGN_LEFT, 0.06f);
        erText(("LEVEL " + val("level")).c_str(), cx, b, 12, w, "pixel", ALIGN_CENTER, 0.06f);
        erText(("OCT " + val("octave")).c_str(), r, b, 12, w, "pixel", ALIGN_RIGHT, 0.06f);
        // the wave: 8 levels, the pitch falling with DROP, the level falling with DECAY
        const int wp = P("wave"), dp = P("drop"), dc = P("decay"), pp = P("pitch");
        const int wave = wp >= 0 ? intOf(wp) : 1;
        const float drop = dp >= 0 ? valueFraction(uint32_t(dp)) : 0.f, decay = dc >= 0 ? valueFraction(uint32_t(dc)) : 0.5f;
        const float pitch = pp >= 0 ? valueFraction(uint32_t(pp)) : 0.3f;
        const float gy0 = t2 + 14, gy1 = b - 14, mid = (gy0 + gy1) / 2, amp = (gy1 - gy0) / 2;
        beginPath(); // the dotted centre line
        for (float x = l; x < r; x += 6) rect(x, mid, 3, 1);
        fillColor(col({ 0x5a, 0x5a, 0x5a }));
        fill();
        const int n = 220;
        float phase = 0;
        uint32_t noise = 0x1234567u;
        beginPath();
        for (int i = 0; i <= n; ++i) {
            const float tt = float(i) / float(n);
            const float f = (8.f + 24.f * pitch) * (1.f + 8.f * drop * std::exp(-tt * 4.f)); // cycles over the width
            phase += f / float(n);
            const float ph = phase - std::floor(phase);
            float s = 0;
            switch (wave) {
            case 0: s = std::sin(ph * 2 * float(M_PI)); break;
            case 1: s = ph < 0.5f ? 1.f : -1.f; break;
            case 2: s = 1.f - 2.f * ph; break;
            default: noise = noise * 1664525u + 1013904223u; s = float(noise >> 8) / float(1u << 24) * 2.f - 1.f; break;
            }
            const float env = std::exp(-tt * (2.5f * (1.f - decay) + 0.2f));
            const float q = std::round(s * env * 4.f) / 4.f; // 8-bit look: few levels
            const float x = l + tt * (r - l), y = mid - q * amp;
            if (i == 0) moveTo(x, y);
            else lineTo(x, y);
            if (i < n) lineTo(l + float(i + 1) / float(n) * (r - l), y); // steps
        }
        strokeColor(col(w));
        strokeWidth(2);
        lineJoin(MITER);
        stroke();
    }

    // Aether & Aether FX read-only section OLED badges on GENERATOR and PROCESSOR title rows (§3.6a)
    void drawAetherBadges()
    {
        const bool fx = voiceDef().voice == maquina::kAetherFxVoice;
        const float px = kChromeInset, py = kChromeHeaderH + kChromeInset, pw = kWidth - 2 * kChromeInset;
        const float x0 = px + 28, x1 = px + pw - 28, cy0 = py + 20 + 150 + 16;
        auto badge = [&](float rightX, const char* text) {
            const float bw = 114, bh = 22, bx = rightX - bw, by = cy0 + 12;
            drawErOled(*this, bx, by, bw, bh, false);
            erText(text, bx + bw / 2, by + bh / 2 + 1, 10.5f, { 0xd8, 0xd8, 0xd8 }, "pixel", ALIGN_CENTER, 0.04f);
        };
        if (!fx) {
            const int ap = findParam("algorithm");
            const auto& info = maquina::aether::algoInfo(ap >= 0 ? intOf(ap) : 0);
            badge(x0 + 404, info.genTag);
            // PROCESSOR badge on Synth is now the clickable proc_mode Ctl::Window in Layouts.cpp
        } else {
            const int fp = findParam("fx_mode");
            const int m = std::clamp(fp >= 0 ? intOf(fp) : 1, 0, 2);
            badge(x1, maquina::aether::kFxProcTags[m]);
        }
        useFace(*this, "mono");
    }

    Box panelFooterBox() const
    {
        const Layout& L = layout();
        const Box& p = L.panel;
        const float w = 156.f, h = 16.f;
        if (L.bf.used) {
            // Befaco panels print "MAQUINA" centered at the bottom; place footer cleanly at bottom-right
            const float cy = L.bf.plethora ? (L.bf.oy + 562.f) : (L.bf.oy + 806.f);
            return { p.x + p.w - w - 20.f, cy - h * 0.5f, w, h };
        }
        return { p.x + (p.w - w) * 0.5f, p.y + p.h - 21.f, w, h };
    }

    static void openExternalUrl(const char* url)
    {
    #if defined(_WIN32)
        ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
    #elif defined(DISTRHO_OS_MAC)
        const pid_t pid = fork();
        if (pid == 0) {
            setsid();
            const pid_t pid2 = fork();
            if (pid2 == 0) {
                execlp("open", "open", url, static_cast<char*>(nullptr));
                _exit(127);
            }
            _exit(0);
        } else if (pid > 0) {
            waitpid(pid, nullptr, 0);
        }
    #else
        const pid_t pid = fork();
        if (pid == 0) {
            setsid();
            const pid_t pid2 = fork();
            if (pid2 == 0) {
                execlp("xdg-open", "xdg-open", url, static_cast<char*>(nullptr));
                _exit(127);
            }
            _exit(0);
        } else if (pid > 0) {
            waitpid(pid, nullptr, 0);
        }
    #endif
    }

    void drawPanelFooter()
    {
        const Box b = panelFooterBox();
        const float cx = b.x + b.w * 0.5f;
        const float cy = b.y + b.h * 0.5f;
        const bool light = (kTheme == ThemeId::Silver303 || kTheme == ThemeId::Mutable);
        const Rgb fg = light
            ? (fFooterHover ? Rgb { 0x18, 0x18, 0x18 } : Rgb { 0x55, 0x55, 0x50 })
            : (fFooterHover ? Rgb { 0xf0, 0xf0, 0xf0 } : Rgb { 0x8a, 0x8a, 0x8a });
        useFace(*this, "mono");
        fontPx(*this, 10.5f);
        textLetterSpacing(10.5f * 0.08f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(col(fg));
        static constexpr const char* kText = "by modular voyage";
        text(cx, cy, kText, nullptr);
        const float tw = monoWidth(kText, 10.5f, 0.08f);
        textLetterSpacing(0);
        if (fFooterHover) {
            beginPath();
            rect(cx - tw * 0.5f, cy + 7.f, tw, 1.f);
            fillColor(col(fg));
            fill();
        }
    }

    // Aether Synth Row 4 tabbed strip geometry ([ CHAOS MOD ] | [ MOD MATRIX (n) ])
    void aetherTabBoxes(Box& tab0, Box& tab1, float& ry4) const
    {
        const float px = kChromeInset, py = kChromeHeaderH + kChromeInset;
        const float x0 = px + 28, y0 = py + 20;
        const float cy0 = y0 + 150 + 16, ky = cy0 + 12 + 26 + 12, by = ky + 106 + 12;
        const float ry0 = by + 76 + 18, rky = ry0 + 38;
        ry4 = rky + 76 + 18;
        tab0 = { x0, ry4 + 2, 128, 22 };
        tab1 = { x0 + 136, ry4 + 2, 152, 22 };
    }

    Box aetherMatrixResetBox(int slot) const
    {
        Box tab0, tab1;
        float ry4 = 0.f;
        aetherTabBoxes(tab0, tab1, ry4);
        const float px = kChromeInset, pw = kWidth - 2 * kChromeInset;
        const float x0 = px + 28, x1 = px + pw - 28;
        const float slotW = (x1 - x0) / 4.f;
        const float sx = x0 + float(slot) * slotW;
        const float subY = ry4 + 36;
        return { sx + 74.f, subY - 9.f, 54.f, 16.f };
    }

    bool aetherMatrixSlotDirty(int slot) const
    {
        static const char* const kSyms[4][4] = {
            { "m1_src", "m1_dst", "m1_amt", "m1_off" },
            { "m2_src", "m2_dst", "m2_amt", "m2_off" },
            { "m3_src", "m3_dst", "m3_amt", "m3_off" },
            { "m4_src", "m4_dst", "m4_amt", "m4_off" },
        };
        for (int k = 0; k < 4; ++k) {
            const int p = findParam(kSyms[slot][k]);
            if (p >= 0 && intOf(p) != 0) return true;
        }
        return false;
    }

    void resetAetherMatrixSlot(int slot)
    {
        static const char* const kSyms[4][4] = {
            { "m1_src", "m1_dst", "m1_amt", "m1_off" },
            { "m2_src", "m2_dst", "m2_amt", "m2_off" },
            { "m3_src", "m3_dst", "m3_amt", "m3_off" },
            { "m4_src", "m4_dst", "m4_amt", "m4_off" },
        };
        if (slot < 0 || slot >= 4) return;
        endRun();
        fPopup = -1;
        for (int k = 0; k < 4; ++k) {
            const int p = findParam(kSyms[slot][k]);
            if (p >= 0 && fValues[uint32_t(p)] != 0.f) setValue(uint32_t(p), 0.f, true);
        }
        repaint();
    }

    void drawAetherModStrip()
    {
        Box tab0, tab1;
        float ry4 = 0.f;
        aetherTabBoxes(tab0, tab1, ry4);
        const float px = kChromeInset, pw = kWidth - 2 * kChromeInset;
        const float x0 = px + 28, x1 = px + pw - 28;

        // Count active routing matrix slots for subtle badge on MOD MATRIX tab
        int activeRoutes = 0;
        static const char* const kDstSyms[4] = { "m1_dst", "m2_dst", "m3_dst", "m4_dst" };
        static const char* const kSrcSyms[4] = { "m1_src", "m2_src", "m3_src", "m4_src" };
        static const char* const kOffSyms[4] = { "m1_off", "m2_off", "m3_off", "m4_off" };
        for (int i = 0; i < 4; ++i) {
            const int dp = findParam(kDstSyms[i]), sp = findParam(kSrcSyms[i]), op = findParam(kOffSyms[i]);
            if (dp >= 0 && intOf(dp) > 0 && ((sp >= 0 && intOf(sp) > 0) || (op >= 0 && intOf(op) != 0)))
                ++activeRoutes;
        }
        char matLbl[24];
        if (activeRoutes > 0) std::snprintf(matLbl, sizeof matLbl, "MOD MATRIX (%d)", activeRoutes);
        else std::snprintf(matLbl, sizeof matLbl, "MOD MATRIX");

        auto drawTab = [&](const Box& b, const char* lbl, bool on) {
            beginPath();
            roundedRect(b.x, b.y, b.w, b.h, 2);
            fillColor(col(on ? Rgb { 0xf0, 0xf0, 0xf0 } : Rgb { 0x16, 0x16, 0x16 }));
            fill();
            strokeColor(col(on ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x60, 0x60, 0x60 }));
            strokeWidth(1.2f);
            stroke();
            erText(lbl, b.x + b.w / 2, b.y + b.h / 2 + 1, 10.5f,
                   on ? Rgb { 0x10, 0x10, 0x10 } : Rgb { 0xb8, 0xb8, 0xb8 }, "pixel", ALIGN_CENTER, 0.04f);
        };
        drawTab(tab0, "CHAOS MOD", fAetherTab == 0);
        drawTab(tab1, matLbl, fAetherTab == 1);

        // White rule extending right of the tabs
        beginPath();
        rect(tab1.x + tab1.w + 12, ry4 + 12, x1 - (tab1.x + tab1.w + 12), 1.5f);
        fillColor(col({ 0xff, 0xff, 0xff }));
        fill();

        const float subY = ry4 + 36;
        if (fAetherTab == 0) {
            const float wRng = 375, wSlo = 210, gap4 = 22;
            const float xRng = x0, xSlo = xRng + wRng + gap4, xWog = xSlo + wSlo + gap4;
            erText("SHIFT REG", xRng, subY, 11.f, { 0xd8, 0xd8, 0xd8 }, "print", ALIGN_LEFT);
            erText("ATTRACTOR", xSlo, subY, 11.f, { 0xd8, 0xd8, 0xd8 }, "print", ALIGN_LEFT);
            erText("WANDER", xWog, subY, 11.f, { 0xd8, 0xd8, 0xd8 }, "print", ALIGN_LEFT);
            // Subtle vertical separators between the 3 chaos modulators
            beginPath();
            rect(xSlo - gap4 * 0.5f, subY - 4, 1.f, 88);
            rect(xWog - gap4 * 0.5f, subY - 4, 1.f, 88);
            fillColor(col({ 0x38, 0x38, 0x38 }));
            fill();
        } else {
            const float slotW = (x1 - x0) / 4.f;
            const float ky4 = ry4 + 36;
            for (int i = 0; i < 4; ++i) {
                const float sx = x0 + float(i) * slotW;
                char sLbl[8];
                std::snprintf(sLbl, sizeof sLbl, "M%d", i + 1);
                erText(sLbl, sx + 4, subY, 11.f, { 0xe6, 0xe6, 0xe6 }, "print", ALIGN_LEFT);
                const Box rb = aetherMatrixResetBox(i);
                const bool dirty = aetherMatrixSlotDirty(i);
                const bool rhot = (fAetherResetHover == i);
                beginPath();
                roundedRect(rb.x, rb.y, rb.w, rb.h, 2.f);
                fillColor(col(rhot ? Rgb { 0x2c, 0x2c, 0x2c } : (dirty ? Rgb { 0x1b, 0x1b, 0x1b } : Rgb { 0x11, 0x11, 0x11 })));
                fill();
                strokeColor(col(rhot ? Rgb { 0xff, 0xff, 0xff } : (dirty ? Rgb { 0x8e, 0x8e, 0x8e } : Rgb { 0x38, 0x38, 0x38 })));
                strokeWidth(1.f);
                stroke();
                erText("RESET", rb.x + rb.w * 0.5f, rb.y + rb.h * 0.5f + 0.5f, 9.f,
                       rhot ? Rgb { 0xff, 0xff, 0xff } : (dirty ? Rgb { 0xe8, 0xe8, 0xe8 } : Rgb { 0x58, 0x58, 0x58 }),
                       "pixel", ALIGN_CENTER, 0.04f);
                erText("SRC", sx + 4, ky4 + 26, 9.5f, { 0xa8, 0xa8, 0xa8 }, "print", ALIGN_LEFT);
                erText("DST", sx + 4, ky4 + 58, 9.5f, { 0xa8, 0xa8, 0xa8 }, "print", ALIGN_LEFT);
                if (i > 0) {
                    beginPath();
                    rect(sx - 4, subY - 4, 1.f, 88);
                    fillColor(col({ 0x38, 0x38, 0x38 }));
                    fill();
                }
            }
        }
        useFace(*this, "mono");
    }

    // Aether / Aether FX OLED (400 x 136): 3 values top + bottom, last-touched in center,
    // overlaid fading sine cluster lines (Aether) or falling smeared delay-tap bars (Aether FX)
    void drawAetherOled()
    {
        const Box& o = layout().oled;
        drawErOled(*this, o.x, o.y, o.w, o.h, false);
        const bool fx = voiceDef().voice == maquina::kAetherFxVoice;
        const Rgb w { 0xff, 0xff, 0xff }, dim { 0x9a, 0x9a, 0x9a };
        const float l = o.x + 14, r = o.x + o.w - 14, cx = o.x + o.w / 2;
        const float t1 = o.y + 15, t2 = t1 + 13, b = o.y + o.h - 15;
        char vbuf[40];
        auto valOf = [&](const char* sym) -> std::string {
            const int p = findParam(sym);
            if (p < 0) return "";
            valueText(uint32_t(p), vbuf, sizeof vbuf);
            return vbuf;
        };

        // Top-left: ALGO 1·n + tag (Synth) or PROC mode (FX)
        if (!fx) {
            const int ap = findParam("algorithm");
            const auto& info = maquina::aether::algoInfo(ap >= 0 ? intOf(ap) : 0);
            char aStr[24];
            std::snprintf(aStr, sizeof aStr, "ALGO %d\xc2\xb7%d", int(info.bank), int(info.slot));
            erText(aStr, l, t1, 11.5f, w, "pixel", ALIGN_LEFT, 0.05f);
            erText(info.genTag, l, t2, 10.5f, dim, "pixel", ALIGN_LEFT, 0.04f);
        } else {
            const int fp = findParam("fx_mode");
            const int m = std::clamp(fp >= 0 ? intOf(fp) : 1, 0, 2);
            erText("SPACE FX", l, t1, 11.5f, w, "pixel", ALIGN_LEFT, 0.05f);
            erText(maquina::aether::kFxProcTags[m], l, t2, 10.5f, dim, "pixel", ALIGN_LEFT, 0.04f);
        }

        // Top-center: last-touched parameter name + value (or full M1..M4 route summary)
        const int lp = (fAetherLast >= 0 && uint32_t(fAetherLast) < maquina::numAllParams(voiceDef()))
                           ? fAetherLast
                           : findParam(fx ? "form" : "morph");
        if (lp >= 0) {
            const VoiceParam& vp = paramAt(voiceDef(), uint32_t(lp));
            valueText(uint32_t(lp), vbuf, sizeof vbuf);
            if (!fx && vp.symbol[0] == 'm' && vp.symbol[1] >= '1' && vp.symbol[1] <= '4' && vp.symbol[2] == '_') {
                char sSym[12], dSym[12], routeStr[48], valStr[48];
                std::snprintf(sSym, sizeof sSym, "m%c_src", vp.symbol[1]);
                std::snprintf(dSym, sizeof dSym, "m%c_dst", vp.symbol[1]);
                std::snprintf(routeStr, sizeof routeStr, "M%c %s > %s", vp.symbol[1],
                              valOf(sSym).c_str(), valOf(dSym).c_str());
                std::snprintf(valStr, sizeof valStr, "%s %s", vp.name, vbuf);
                erText(routeStr, cx, t1, 10.5f, w, "pixel", ALIGN_CENTER, 0.03f);
                erText(valStr, cx, t2, 10.5f, dim, "pixel", ALIGN_CENTER, 0.04f);
            } else {
                erText(vp.name, cx, t1, 11.5f, w, "pixel", ALIGN_CENTER, 0.05f);
                erText(vbuf, cx, t2, 11.5f, w, "pixel", ALIGN_CENTER, 0.05f);
            }
        }

        // Top-right: Shimmer status + Mode/Input
        const int sp = findParam("shimmer_on");
        const bool shmOn = sp >= 0 && intOf(sp) != 0;
        erText(shmOn ? "SHIM ON" : "SHIM OFF", r, t1, 11.5f, shmOn ? w : dim, "pixel", ALIGN_RIGHT, 0.05f);
        erText(valOf(fx ? "input_mode" : "mode").c_str(), r, t2, 10.5f, dim, "pixel", ALIGN_RIGHT, 0.04f);

        // Bottom row: FIELD, TIME, MIX
        erText(("FLD " + valOf("field")).c_str(), l, b, 10.5f, w, "pixel", ALIGN_LEFT, 0.04f);
        erText(("T " + valOf("time")).c_str(), cx, b, 10.5f, w, "pixel", ALIGN_CENTER, 0.04f);
        erText(("MIX " + valOf("mix") + "%").c_str(), r, b, 10.5f, w, "pixel", ALIGN_RIGHT, 0.04f);

        // Center OLED graphic
        const float gy0 = t2 + 12, gy1 = b - 12, mid = 0.5f * (gy0 + gy1), amp = 0.44f * (gy1 - gy0);
        beginPath();
        for (float x = l; x < r; x += 6) rect(x, mid, 3, 1);
        fillColor(col({ 0x45, 0x45, 0x45 }));
        fill();

        if (!fx) {
            // Overlaid fading sine cluster lines (one per oscillator)
            const int mp = findParam("morph"), wp = findParam("warp"), spn = findParam("span");
            const float morph = mp >= 0 ? valueFraction(uint32_t(mp)) : 0.35f;
            const float warp = wp >= 0 ? (valueFraction(uint32_t(wp)) * 2.f - 1.f) : 0.f;
            const float span = spn >= 0 ? (valueFraction(uint32_t(spn)) * 2.f - 1.f) : 0.25f;
            static constexpr float kAlphas[4] = { 1.0f, 0.65f, 0.42f, 0.25f };
            for (int k = 3; k >= 0; --k) {
                const float fk = 2.5f + float(k) * (0.45f + 1.8f * std::fabs(span)) + 2.f * morph;
                const float ph0 = float(k) * 0.9f + warp * 1.4f;
                beginPath();
                for (int i = 0; i <= 140; ++i) {
                    const float tt = float(i) / 140.f;
                    const float env = std::sin(float(M_PI) * tt);
                    const float wv = std::sin(2.f * float(M_PI) * fk * tt + ph0 + warp * 1.5f * std::sin(2.f * float(M_PI) * (fk * 0.5f) * tt));
                    const float x = l + tt * (r - l);
                    const float y = mid - wv * env * amp;
                    if (i == 0) moveTo(x, y);
                    else lineTo(x, y);
                }
                strokeColor(Color(1.f, 1.f, 1.f, kAlphas[k]));
                strokeWidth(k == 0 ? 1.8f : 1.2f);
                stroke();
            }
        } else {
            // Falling stereo delay taps with a faint smear (reacting to TIME, FORM, FEED, SEED)
            const int tp = findParam("time"), fp = findParam("form"), fdp = findParam("feed"), sdp = findParam("seed");
            const float form = fp >= 0 ? valueFraction(uint32_t(fp)) : 0.5f;
            const float feed = fdp >= 0 ? std::fabs(valueFraction(uint32_t(fdp)) * 2.f - 1.f) : 0.4f;
            const int seed = sdp >= 0 ? intOf(sdp) : 17;
            const float timeF = tp >= 0 ? valueFraction(uint32_t(tp)) : 0.4f;
            const int taps = 12;
            const float spanW = r - l - 8.f;
            for (int i = 0; i < taps; ++i) {
                const float frac = float(i) / float(taps - 1);
                const float jitter = float(((seed * 37 + i * 73) & 31) - 16) / 16.f * 0.03f;
                const float x = l + 4.f + std::clamp(frac * (0.45f + 0.55f * timeF) + jitter, 0.f, 1.f) * spanW;
                const float h = (gy1 - gy0) * 0.85f * std::pow(0.52f + 0.42f * feed, float(i));
                // Faint diffuse smear proportional to FORM
                if (form > 0.05f) {
                    const float sw = 4.f + 16.f * form;
                    beginPath();
                    rect(x, gy1 - h, sw, h);
                    fillColor(Color(1.f, 1.f, 1.f, 0.14f * form));
                    fill();
                }
                beginPath();
                rect(x, gy1 - h, 4.f, h);
                fillColor(Color(1.f, 1.f, 1.f, 0.35f + 0.65f * (1.f - frac * 0.6f)));
                fill();
            }
        }
        useFace(*this, "mono");
    }

    // Generate seamless 256x256 anisotropic micro-brushed anodized black aluminum GPU texture once
    void ensureDmBrushTex()
    {
        if (fDmBrushTex.isValid()) return;
        constexpr int W = 256, H = 256;
        std::vector<uint8_t> rgba(size_t(W) * H * 4);
        uint32_t rng = 0x9e3779b9u;
        auto nextF = [&]() -> float {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return float(rng & 0xFFFFu) / 65535.f - 0.5f;
        };
        std::array<float, W> rowBuf{};
        for (int y = 0; y < H; ++y) {
            // Subtle row base variance + long seamless horizontal anisotropic streaks
            const float rowBias = nextF() * 0.25f;
            for (int x = 0; x < W; ++x) rowBuf[x] = nextF();
            // Two circular-wrapped horizontal low-pass passes -> long fine metal brush strokes
            for (int pass = 0; pass < 2; ++pass) {
                float acc = rowBuf[W - 1];
                for (int x = 0; x < W * 2; ++x) {
                    const int ix = x & (W - 1);
                    acc = acc * 0.935f + rowBuf[ix] * 0.065f;
                    if (x >= W) rowBuf[ix] = acc;
                }
            }
            for (int x = 0; x < W; ++x) {
                // Combine fine brush streak + ultra-subtle anodized bead grain
                const float v = rowBias + rowBuf[x] * 2.4f + nextF() * 0.12f;
                const int lum = std::clamp(int(128.f + v * 110.f), 0, 255);
                const size_t off = (size_t(y) * W + size_t(x)) * 4;
                rgba[off + 0] = uint8_t(lum);
                rgba[off + 1] = uint8_t(lum);
                rgba[off + 2] = uint8_t(std::min(255, lum + 4)); // cool aluminum tint
                rgba[off + 3] = 22; // ~8.6% subtle micro-texture, zero harsh stripes
            }
        }
        fDmBrushTex = createImageFromRGBA(W, H, rgba.data(),
                                          NanoVG::IMAGE_REPEAT_X | NanoVG::IMAGE_REPEAT_Y);
    }

    // Elektron DarkMetal (brushed black aluminum + LXR red accents + Dredrum knobs & OLED)
    void drawCtlDarkMetal(const Ctl& c)
    {
        const VoiceParam& vp = paramAt(voiceDef(), c.param);
        const bool hot = fDrag == int(c.param) || fPopup == int(c.param);
        const Rgb white { 0xf2, 0xf2, 0xf2 };
        const Rgb redVal { 0xff, 0x3b, 0x30 };
        const Rgb redLed { 0xff, 0x3d, 0x5a };
        char buf[64];
        valueText(c.param, buf, sizeof buf);

        switch (c.look) {
        case Ctl::ErKnob: {
            const char* lbl = stringsLabel(c);
            const bool unused = lbl && std::strcmp(lbl, "\xe2\x80\x94") == 0;
            const uint16_t loc = vp.fwPar & 0xFF;
            const bool isDrumV = maquina::isElektronDrum(voiceDef().voice);
            const bool bip = !unused && (
                (isDrumV && (loc == 23 || loc == 32)) ||                       // EQ Gain, Pan
                (!isDrumV && (loc == 104 || loc == 106 || loc == 116 || loc == 117 || loc == 121))); // Dist, Pan, BOfs, WOfs, EQG
            drawErKnob(*this, c.ax, c.ay, c.size, unused ? 0.f : valueFraction(c.param), hot, bip,
                       unused ? Rgb { 0x45, 0x48, 0x50 } : (hot ? Rgb { 0xff, 0x62, 0x7c } : redLed));
            erText(lbl ? lbl : vp.name, c.ax, c.labelY, 11.f,
                   unused ? Rgb { 0x55, 0x58, 0x60 } : white, "print");
            erText(unused ? "---" : buf, c.ax, c.valueY, 10.5f,
                   unused ? Rgb { 0x48, 0x4b, 0x52 } : redVal, "pixel", ALIGN_CENTER, 0.f);
            break;
        }
        case Ctl::ErButton: {
            const bool on = fValues[c.param] >= 0.5f;
            if (c.label) erText(c.label, c.ax, c.labelY, 10.5f, white, "print");
            drawLxrButton(*this, c.ax, c.ay, on, false, hot);
            erText(buf, c.ax, c.valueY, 9.5f, on ? redLed : Rgb { 0x90, 0x94, 0x9c }, "pixel", ALIGN_CENTER, 0.02f);
            break;
        }
        case Ctl::LxrSel: {
            if (c.label) erText(c.label, c.ax, c.labelY, 10.5f, white, "print");
            drawLxrButton(*this, c.ax - c.bw / 2 - 12.5f, c.ay, false, true, false);
            drawLxrButton(*this, c.ax + c.bw / 2 + 12.5f, c.ay, false, true, false);
            drawErOled(*this, c.ax - c.bw / 2, c.ay - c.bh / 2, c.bw, c.bh, hot);
            erText(buf, c.ax, c.ay + 1.f, 11.f, redLed, "pixel", ALIGN_CENTER, 0.04f);
            break;
        }
        case Ctl::Window: {
            const float x = c.ax - c.bw / 2, y = c.ay - c.bh / 2;
            drawErOled(*this, x, y, c.bw, c.bh, hot);
            const float fpx = std::strlen(buf) >= 7 ? 9.f : 10.f;
            erText(buf, c.ax - 4.f, c.ay + 1.f, fpx, redLed, "pixel", ALIGN_CENTER, 0.02f);
            const float ax = x + c.bw - 8.f;
            beginPath();
            moveTo(ax - 3.f, c.ay - 1.5f); lineTo(ax + 3.f, c.ay - 1.5f); lineTo(ax, c.ay + 2.5f); closePath();
            fillColor(col(hot ? white : redLed));
            fill();
            if (c.label) erText(c.label, c.ax, c.labelY, 10.5f, white, "print");
            break;
        }
        default: break;
        }
        useFace(*this, "mono");
    }

    // Dredrum-style OLED display for the Elektron DarkMetal plugins: shows active track/machine,
    // 8-bar synthesis meter, and last-touched parameter readout
    void drawElektronOled()
    {
        const Box& o = layout().oled;
        drawErOled(*this, o.x, o.y, o.w, o.h, false);
        const auto ek = maquina::elektron::pluginKindForVoice(voiceDef().voice);
        const bool isDrum = maquina::isElektronDrum(voiceDef().voice);
        const bool isMulti = maquina::isElektronMulti(voiceDef().voice);
        int mp = -1;
        if (isMulti) {
            char ms[20];
            std::snprintf(ms, sizeof ms, "t%d_model", fElektronTrack + 1);
            mp = findParam(ms);
        } else {
            mp = findParam(isDrum ? "ed_model" : "em_model");
        }
        const int mIdx = mp >= 0 ? intOf(mp) : 0;
        const auto& spec = maquina::elektron::machineSpec(ek, mIdx);

        const Rgb white { 0xf5, 0xf5, 0xf5 };
        const Rgb red { 0xff, 0x3d, 0x5a };
        const Rgb dim { 0x80, 0x84, 0x8c };
        const float lx = o.x + 14.f, rx = o.x + o.w - 14.f;
        const float yTop = o.y + 15.f, yBot = o.y + o.h - 14.f;

        // Top-left: active track + hardware machine short & full name
        if (isMulti) {
            char head[40];
            if (isDrum)
                std::snprintf(head, sizeof head, "T%02d %s %s", fElektronTrack + 1,
                              maquina::elektron::kMdTrackNames[fElektronTrack & 15], spec.shortName);
            else
                std::snprintf(head, sizeof head, "T%d %s", fElektronTrack + 1, spec.shortName);
            erText(head, lx, yTop, 12.f, red, "pixel-b", ALIGN_LEFT, 0.03f);
            erText(spec.displayName, lx + 168.f, yTop, 10.f, dim, "pixel", ALIGN_LEFT, 0.02f);
        } else {
            erText(spec.shortName, lx, yTop, 13.f, red, "pixel-b", ALIGN_LEFT, 0.04f);
            erText(spec.displayName, lx + 112.f, yTop, 10.5f, dim, "pixel", ALIGN_LEFT, 0.03f);
        }

        // Top-right: voice / bus / FX mode badge
        const char* badge = "DRUM";
        if (voiceDef().voice == maquina::kDrumFxVoice || voiceDef().voice == maquina::kMonoFxVoice) {
            badge = "STEREO FX";
        } else if (voiceDef().voice == maquina::kDrumAllVoice) {
            char os[16];
            std::snprintf(os, sizeof os, "t%d_out", fElektronTrack + 1);
            const int op = findParam(os);
            static const char* const kOutNames[7] = { "OUT AB", "OUT A", "OUT B", "OUT C", "OUT D", "OUT E", "OUT F" };
            badge = kOutNames[(op >= 0 ? intOf(op) : 0) % 7];
        } else if (voiceDef().voice == maquina::kMonoAllVoice) {
            const int vp = findParam("mm_voicing");
            badge = (vp >= 0 && intOf(vp) != 0) ? "POLY-6" : "MULTI 6";
        } else if (!isDrum) {
            const int vp = findParam("em_voicing");
            badge = (vp >= 0 && intOf(vp) != 0) ? "POLY-6" : "MONO";
        } else {
            const int kp = findParam("ed_key_track");
            badge = (kp >= 0 && intOf(kp) != 0) ? "KEY TRK" : "TRIG";
        }
        erText(badge, rx, yTop, 10.f, white, "pixel", ALIGN_RIGHT, 0.04f);

        // Middle: 8 live synthesis P1..P8 pixel bars
        const float barY0 = o.y + 30.f, barH = o.h - 58.f;
        const float barW = (o.w - 28.f) / 8.f;
        for (int i = 0; i < 8; ++i) {
            char sym[20];
            if (isMulti) std::snprintf(sym, sizeof sym, "t%d_s%d", fElektronTrack + 1, i + 1);
            else         std::snprintf(sym, sizeof sym, isDrum ? "ed_s%d" : "em_s%d", i + 1);
            const int p = findParam(sym);
            const float f = p >= 0 ? valueFraction(uint32_t(p)) : 0.f;
            const bool unused = std::strcmp(spec.pLabels[i], "\xe2\x80\x94") == 0;
            const float bx = lx + float(i) * barW + 4.f;
            const float bw = barW - 8.f;
            beginPath();
            rect(bx, barY0, bw, barH);
            fillColor(col({ 0x16, 0x16, 0x1a }));
            fill();
            if (!unused && f > 0.005f) {
                const float fh = std::max(2.f, barH * f);
                beginPath();
                rect(bx + 1.f, barY0 + barH - fh, bw - 2.f, fh);
                fillColor(col(p == fAetherLast ? white : red));
                fill();
            }
        }

        // Bottom: last-touched parameter & value
        char defSym[20];
        if (isMulti) std::snprintf(defSym, sizeof defSym, "t%d_s1", fElektronTrack + 1);
        else         std::snprintf(defSym, sizeof defSym, "%s", isDrum ? "ed_s1" : "em_s1");
        const int showP = (fAetherLast >= 0 && fAetherLast < int(maquina::numAllParams(voiceDef())))
                              ? fAetherLast
                              : findParam(defSym);
        if (showP >= 0) {
            const VoiceParam& svp = paramAt(voiceDef(), uint32_t(showP));
            const char* lbl = svp.name;
            const uint16_t loc = svp.fwPar & 0xFF;
            if (loc >= 10 && loc < 18) lbl = spec.pLabels[loc - 10];
            char vbuf[48];
            valueText(uint32_t(showP), vbuf, sizeof vbuf);
            char line[80];
            std::snprintf(line, sizeof line, "%s : %s", lbl, vbuf);
            erText(line, lx, yBot, 10.5f, white, "pixel", ALIGN_LEFT, 0.03f);
        }
        erText(isDrum ? "OS 1.63" : "OS 1.32B", rx, yBot, 10.f, dim, "pixel", ALIGN_RIGHT, 0.04f);
        useFace(*this, "mono");
    }

    // Track selector strip for All-in-One Maquina Drum (16 pads + TRIG) and Maquina Mono (6 tracks)
    int elektronTrackCount() const
    {
        if (voiceDef().voice == maquina::kDrumAllVoice) return 16;
        if (voiceDef().voice == maquina::kMonoAllVoice) return 6;
        return 0;
    }

    Box elektronTrackBox(int idx) const
    {
        const Layout& L = layout();
        const float x0 = L.panel.x + 22.f;
        const float innerW = L.panel.w - 44.f;
        const float y = L.oled.y + L.oled.h + 14.f;
        const float h = 38.f;
        const int n = elektronTrackCount();
        if (n == 16) {
            // 16 track pads + 1 red TRIG audition button on the right
            const float trigW = 64.f, gap = 4.f;
            const float padsW = innerW - trigW - 10.f;
            const float pw = (padsW - gap * 15.f) / 16.f;
            if (idx == 16) return { x0 + padsW + 10.f, y, trigW, h }; // TRIG button
            return { x0 + float(idx) * (pw + gap), y, pw, h };
        }
        const float gap = 8.f;
        const float pw = (innerW - gap * 5.f) / 6.f;
        return { x0 + float(idx) * (pw + gap), y, pw, h };
    }

    void drawElektronTrackStrip()
    {
        const int n = elektronTrackCount();
        if (n == 0) return;
        const bool isDrumAll = (n == 16);
        const auto ek = maquina::elektron::pluginKindForVoice(voiceDef().voice);

        for (int i = 0; i < n; ++i) {
            const Box b = elektronTrackBox(i);
            const bool sel = (i == fElektronTrack);
            char ms[20], us[20];
            std::snprintf(ms, sizeof ms, "t%d_model", i + 1);
            std::snprintf(us, sizeof us, "t%d_mute", i + 1);
            const int mp = findParam(ms), up = findParam(us);
            const int mIdx = mp >= 0 ? intOf(mp) : 0;
            const bool muted = up >= 0 && intOf(up) != 0;
            const bool active = mIdx > 0;

            beginPath();
            roundedRect(b.x, b.y, b.w, b.h, 4.f);
            fillColor(col(sel ? Rgb { 0x2a, 0x16, 0x1b } : (muted ? Rgb { 0x14, 0x15, 0x18 } : Rgb { 0x19, 0x1b, 0x20 })));
            fill();
            strokeColor(col(sel ? Rgb { 0xff, 0x3d, 0x5a } : Rgb { 0x2e, 0x32, 0x3b }));
            strokeWidth(sel ? 1.6f : 1.f);
            stroke();

            // Active / Muted status LED dot
            beginPath();
            circle(b.x + b.w - 7.f, b.y + 7.f, 2.5f);
            fillColor(col(muted ? Rgb { 0x55, 0x20, 0x26 } : (active ? Rgb { 0xff, 0x3d, 0x5a } : Rgb { 0x30, 0x34, 0x3c })));
            fill();

            if (isDrumAll) {
                char num[8];
                std::snprintf(num, sizeof num, "%02d", i + 1);
                erText(num, b.x + b.w * 0.5f - 2.f, b.y + 12.f, 9.5f,
                       sel ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x90, 0x95, 0xa0 }, "pixel", ALIGN_CENTER, 0.02f);
                erText(maquina::elektron::kMdTrackNames[i], b.x + b.w * 0.5f, b.y + 27.f, 10.f,
                       muted ? Rgb { 0x60, 0x38, 0x3e } : (sel ? Rgb { 0xff, 0x4c, 0x66 } : (active ? Rgb { 0xd8, 0xdc, 0xe4 } : Rgb { 0x54, 0x58, 0x62 })),
                       "pixel-b", ALIGN_CENTER, 0.02f);
            } else {
                const auto& spec = maquina::elektron::machineSpec(ek, mIdx);
                char hdr[32];
                std::snprintf(hdr, sizeof hdr, "T%d · %s", i + 1, spec.shortName);
                erText(hdr, b.x + b.w * 0.5f - 4.f, b.y + 14.f, 10.5f,
                       muted ? Rgb { 0x66, 0x3a, 0x40 } : (sel ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0xd0, 0xd4, 0xdc }),
                       "pixel-b", ALIGN_CENTER, 0.02f);
                erText(muted ? "MUTED" : spec.displayName, b.x + b.w * 0.5f, b.y + 28.f, 8.5f,
                       sel ? Rgb { 0xff, 0x4c, 0x66 } : Rgb { 0x76, 0x7c, 0x86 }, "pixel", ALIGN_CENTER, 0.02f);
            }
        }

        if (isDrumAll) {
            const Box tb = elektronTrackBox(16);
            beginPath();
            roundedRect(tb.x, tb.y, tb.w, tb.h, 4.f);
            fillColor(col({ 0x8c, 0x18, 0x2c }));
            fill();
            strokeColor(col({ 0xff, 0x4a, 0x66 }));
            strokeWidth(1.4f);
            stroke();
            erText("TRIG", tb.x + tb.w * 0.5f, tb.y + tb.h * 0.5f + 1.f, 11.f,
                   { 0xff, 0xff, 0xff }, "pixel-b", ALIGN_CENTER, 0.05f);
        }
        useFace(*this, "mono");
    }

    bool elektronTrackClick(float x, float y, uint button, bool shift)
    {
        const int n = elektronTrackCount();
        if (n == 0) return false;
        if (n == 16 && elektronTrackBox(16).hit(x, y)) {
#if DISTRHO_PLUGIN_WANT_MIDI_INPUT
            sendNote(0, uint8_t(36 + fElektronTrack), 115);
#endif
            return true;
        }
        for (int i = 0; i < n; ++i) {
            if (elektronTrackBox(i).hit(x, y)) {
                if (button == 3 || shift) {
                    char us[20];
                    std::snprintf(us, sizeof us, "t%d_mute", i + 1);
                    const int up = findParam(us);
                    if (up >= 0) setValue(uint32_t(up), fValues[up] >= 0.5f ? 0.f : 1.f, true);
                } else {
                    fElektronTrack = i;
                    fPopup = -1;
                    fAetherLast = -1;
                }
                return true;
            }
        }
        return false;
    }

    int elektronTabCount() const
    {
        if (voiceDef().voice == maquina::kDrumFxVoice || voiceDef().voice == maquina::kDrumAllVoice ||
            maquina::isElektronMono(voiceDef().voice)) return 4;
        return 0;
    }

    Box elektronTabBox(int idx) const
    {
        const Layout& L = layout();
        const float x0 = L.panel.x + 22.f + 12.f;
        // Tab bar sits inside the top of the bottom LxrBox
        float boxY = 0.f;
        for (const Deco& d : L.decos)
            if (d.kind == Deco::LxrBox && d.b.y > boxY) boxY = d.b.y;
        const float tw = 112.f, th = 20.f, gap = 8.f;
        return { x0 + float(idx) * (tw + gap), boxY + 9.f, tw, th };
    }

    void drawElektronTabStrip()
    {
        const int n = elektronTabCount();
        if (n == 0) return;
        const bool drumFx = (voiceDef().voice == maquina::kDrumFxVoice || voiceDef().voice == maquina::kDrumAllVoice);
        static const char* const kDrumFxTabs[4] = { "DELAY", "REVERB", "MASTER EQ", "DYNAMIX" };
        static const char* const kMonoTabs[4] = { "EFFECTS", "LFO 1", "LFO 2", "LFO 3" };
        const char* const* names = drumFx ? kDrumFxTabs : kMonoTabs;
        for (int i = 0; i < n; ++i) {
            const Box b = elektronTabBox(i);
            const bool on = (fAetherTab == i);
            beginPath();
            roundedRect(b.x, b.y, b.w, b.h, 3.f);
            fillColor(col(on ? Rgb { 0x2c, 0x14, 0x1a } : Rgb { 0x16, 0x18, 0x1c }));
            fill();
            strokeColor(col(on ? Rgb { 0xff, 0x3d, 0x5a } : Rgb { 0x3a, 0x3e, 0x46 }));
            strokeWidth(1.f);
            stroke();
            // LXR red status dot on left
            beginPath();
            circle(b.x + 10.f, b.y + b.h * 0.5f, 3.f);
            fillColor(col(on ? Rgb { 0xff, 0x3d, 0x5a } : Rgb { 0x3c, 0x40, 0x48 }));
            fill();
            erText(names[i], b.x + 18.f + (b.w - 22.f) * 0.5f, b.y + b.h * 0.5f + 0.5f, 9.5f,
                   on ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0x90, 0x94, 0x9c }, "pixel", ALIGN_CENTER, 0.03f);
        }
        useFace(*this, "mono");
    }

    bool elektronTabClick(float x, float y)
    {
        const int n = elektronTabCount();
        for (int i = 0; i < n; ++i) {
            if (elektronTabBox(i).hit(x, y)) {
                fAetherTab = i;
                fPopup = -1;
                return true;
            }
        }
        return false;
    }

    void drawCtlNew(const Ctl& c)
    {
        if (kTheme == ThemeId::DarkMetal) { drawCtlDarkMetal(c); return; }
        if (kTheme == ThemeId::Erica) { drawCtlErica(c); return; }
        if (kTheme == ThemeId::Befaco) { drawCtlBefaco(c); return; }
        if (kTheme == ThemeId::Mutable) { drawCtlMutable(c); return; }
        if (kTheme == ThemeId::Graphene) { drawCtlGraphene(c); return; }
        if (kTheme == ThemeId::Lxr) { drawCtlLxr(c); return; }
        const Theme& T = theme();
        const bool hot = fDrag == int(c.param) || fPopup == int(c.param);
        char buf[48];
        valueText(c.param, buf, sizeof buf);
        switch (c.type) {
        case CtlType::Knob:
            useFace(*this, "print");
            fontPx(*this, 11);
            printLabel(c.label, c.ax, c.labelY, 11, 0.07f, T.print);
            drawKnobStyled(*this, T.knob, c.ax, c.ay, c.size, valueFraction(c.param), hot);
            useFace(*this, "mono");
            fontPx(*this, 11);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(T.value));
            text(c.ax, c.valueY, buf, nullptr);
            break;
        case CtlType::Switch: {
            const VoiceParam& p = paramAt(voiceDef(), c.param);
            const int n = std::max<int>(1, p.numLabels), cur = intOf(int(c.param));
            useFace(*this, "print");
            fontPx(*this, 11);
            printLabel(c.label, c.x + c.w / 2, c.labelY, 11, 0.07f, T.print);
            const float sx = c.ax - c.bw / 2, sy = c.ay - c.bh / 2;
            drawSlideSwitchV(*this, sx, sy, c.bw, c.bh, n, cur, hot);
            fontPx(*this, 10);
            for (int k = 0; k < n; ++k) {
                std::string l = p.labels && k < p.numLabels ? p.labels[k] : "";
                for (char& ch : l) ch = char(std::toupper(ch));
                textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
                fillColor(col(T.print, k == cur ? 255 : 150));
                text(sx - 10, slideSwitchPosY(sy, c.bh, n, k), l.c_str(), nullptr);
            }
            useFace(*this, "mono");
            break;
        }
        case CtlType::Select: {
            useFace(*this, "print");
            fontPx(*this, 11);
            printLabel(c.label, c.ax, c.labelY, 11, 0.07f, T.print);
            float bx, by, bw, bh;
            selectBox(c, bx, by, bw, bh);
            const Rgb btn { 0x2a, 0x2a, 0x28 }, line { 0x1d, 0x1d, 0x1b };
            drawStepButton(*this, bx, by + 1, 22, bh - 2, false, btn, line, kChromeText);
            drawStepButton(*this, bx + bw - 22, by + 1, 22, bh - 2, true, btn, line, kChromeText);
            useFace(*this, "mono");
            std::string v = buf;
            for (char& ch : v) ch = char(std::toupper(ch));
            drawLedWindow(*this, bx + 26, by, bw - 52, bh, v.c_str(), { 0xff, 0x5a, 0x40 }, 14);
            if (hot) {
                beginPath();
                roundedRect(bx + 26 - 1, by - 1, bw - 50, bh + 2, 4);
                strokeColor(col(T.accent, 160));
                strokeWidth(1);
                stroke();
            }
            break;
        }
        case CtlType::Toggle: { // Acida FX "On": label, red LED, a small silver key
            useFace(*this, "print");
            fontPx(*this, 11);
            printLabel(c.label, c.ax, c.labelY, 11, 0.07f, T.print);
            const bool on = fValues[c.param] >= 0.5f;
            const float ly = c.prevX;
            if (on) {
                beginPath();
                circle(c.ax, ly, 14);
                fillPaint(radialGradient(c.ax, ly, 3, 14, Color(1.f, 59 / 255.f, 34 / 255.f, 0.55f), Color(1.f, 59 / 255.f, 34 / 255.f, 0.f)));
                fill();
            }
            static const float kStops[3] = { 0.f, 0.55f, 1.f };
            const Rgb onC[3] = { { 0xff, 0xb4, 0xa6 }, { 0xff, 0x3b, 0x22 }, { 0xb8, 0x1c, 0x0c } };
            const Rgb offC[3] = { { 0x5a, 0x17, 0x12 }, { 0x5a, 0x17, 0x12 }, { 0x4a, 0x12, 0x0e } };
            fillRadialStops(*this, [&] { circle(c.ax, ly, 4.5f); }, c.ax - 0.9f, ly - 1.4f, 6, kStops, on ? onC : offC, 3);
            const float kx = c.ax - c.bw / 2, ky = c.ay - c.bh / 2;
            boxShadow(*this, kx, ky, c.bw, c.bh, 3, 2, 3, 90);
            beginPath();
            roundedRect(kx - 2, ky - 2, c.bw + 4, c.bh + 4, 4);
            fillColor(col({ 0x1d, 0x1d, 0x1b }));
            fill();
            beginPath();
            roundedRect(kx, ky, c.bw, c.bh, 3);
            fillPaint(linearGradient(0, ky, 0, ky + c.bh, col(hot ? Rgb { 0xff, 0xff, 0xff } : Rgb { 0xf4, 0xf4, 0xf2 }), col({ 0xa9, 0xa9, 0xa5 })));
            fill();
            useFace(*this, "mono");
            break;
        }
        default: break;
        }
    }


    // range bar of a group cell
    struct Bar { float x, y, w; };
    static Bar barOf(const Box& c) { return Bar { c.x, c.y + 25, c.w }; }
    static Box titleOf(const Box& c) { return { c.x, c.y, c.w, 17.f }; }

    void drawPadlock(float x, float y, bool closed, Color c) // ~8 x 10
    {
        beginPath();
        rect(x, y + 4, 8, 5.5f);
        fillColor(c);
        fill();
        beginPath();
        if (closed) arc(x + 4, y + 4, 2.6f, float(M_PI), float(2 * M_PI), CW);
        else { arc(x + 6.5f, y + 2, 2.4f, float(M_PI), float(2 * M_PI), CW); }
        strokeColor(c);
        strokeWidth(1.3f);
        stroke();
    }


    // RANDOM / BACK where they are now (the new look: folded bar or open drawer)
    const Box& randomBox() const { return !fDrawerOpen ? layout().rand.foldRandom : layout().rand.random; }
    const Box& backBox() const { return !fDrawerOpen ? layout().rand.foldBack : layout().rand.back; }
    int randCellAt(float x, float y) const
    {
        if (!fDrawerOpen) return -1;
        for (int g = 0; g < maquina::kNumRandGroups; ++g)
            if (layout().rand.cell[g].hit(x, y)) return g;
        return -1;
    }
    void saveRand() { setState("rand_levels", fRand.toString().c_str()); }
    void setRangeFromX(float x)
    {
        const int g = fRangeDrag / 2;
        const Bar b = barOf(layout().rand.cell[g]);
        const int pct = std::clamp(int(std::lround((x - b.x) / b.w * 100.f)), 0, 100);
        if (fRangeDrag % 2 == 0) fRand.min[g] = uint8_t(std::min(pct, int(fRand.max[g])));
        else fRand.max[g] = uint8_t(std::max(pct, int(fRand.min[g])));
        repaint();
    }

    void endRun() { fRunActive = false; }

    void applyValues(const std::vector<float>& v)
    {
        fApplying = true;
        for (uint32_t i = 0; i < fValues.size(); ++i)
            if (v[i] != fValues[i]) setValue(i, v[i], true);
        fApplying = false;
        repaint();
    }
    // onlyOsc >= 0: Maquina Dredrum's per-oscillator ROLL
    void doRandom(int onlyOsc = -1)
    {
        if (maquina::isOneiroi(voiceDef().voice)) {
            // the module: UNDO returns to the sound before the last roll, REDO back again
            fSnapshot = fValues;
            fSnapshotDirty = fPresetDirty;
            fRunActive = true;
            fRedo = false;
            std::vector<float> v = fValues;
            maquina::oneiroiRandomize(voiceDef(), fRand.oTarget, fRand.oAmount, v.data(), fRng, fRand.lock);
            applyValues(v);
            fRunActive = true; // applyValues -> setValue ends a run only for edits made elsewhere
            fPresetDirty = true;
            return;
        }
        if (!fRunActive) {
            fSnapshot = fValues;
            fSnapshotDirty = fPresetDirty;
            fRunActive = true;
        }
        std::vector<float> v = fValues;
        maquina::randomize(voiceDef(), fRand, v.data(), fRng, onlyOsc);
        applyValues(v);
        fPresetDirty = true;
    }
    void doBack()
    {
        if (!fRunActive) return;
        if (maquina::isOneiroi(voiceDef().voice)) {
            std::vector<float> v = fSnapshot;
            fSnapshot = fValues;
            applyValues(v);
            fRunActive = true;
            fRedo = !fRedo;
            std::swap(fPresetDirty, fSnapshotDirty);
            repaint();
            return;
        }
        applyValues(fSnapshot);
        fRunActive = false;
        fPresetDirty = fSnapshotDirty;
        repaint();
    }

    void stateChanged(const char* key, const char* value) override
    {
        if (!std::strcmp(key, "rand_levels")) {
            fRand.fromString(value);
            repaint();
        } else if (!std::strcmp(key, "preset")) { // "name" or "*name" (edited)
            fPresetStateAt = std::chrono::steady_clock::now();
            fPresetDirty = value[0] == '*';
            fPresetName = value + (fPresetDirty ? 1 : 0);
            fPreset = -1;
            for (size_t i = 0; i < fPresets.size(); ++i)
                if (fPresets[i].name == fPresetName) { fPreset = int(i); break; }
            repaint();
        }
    }

    // ------------------------------------------------------------- presets
    struct PresetEntry {
        std::string name, category;
        std::vector<std::string> tags;
        std::vector<maquina::PresetValue> values;
        bool user = false;
        std::string path; // user presets: the file
    };

    std::string userPresetDir() const { return maquina::userPresetDir(voiceDef()); }

    // MIDI Bank Select / Program Change of a browser preset (ProgramMap.hpp): its
    // category's bank (CC 0; user presets of no listed category: the User bank),
    // the page (CC 32) and the program (PC) - its place among that bank's presets
    bool programOf(int idx, int& msb, int& lsb, int& pc) const
    {
        if (idx < 0 || idx >= int(fPresets.size())) return false;
        const PresetEntry& e = fPresets[size_t(idx)];
        int bank = -1;
        for (int c = 0; c < numCats(); ++c)
            if (fCats[size_t(c)] == e.category) { bank = c + 1; break; }
        const bool userBank = bank < 0;
        if (userBank) {
            if (!e.user) return false;
            bank = numCats() + 1;
        }
        int k = 0;
        for (int j = 0; j < idx; ++j)
            if (userBank ? fPresets[size_t(j)].user : fPresets[size_t(j)].category == e.category) ++k;
        msb = bank;
        lsb = k / 128;
        pc = k % 128;
        return true;
    }

    // the plugin loaded a preset by MIDI or from the host's program list: show its name
    void midiProgramLoaded(float value)
    {
        uint32_t msb = 0, lsb = 0, pc = 0;
        if (!maquina::decodeMidiProgram(value, msb, lsb, pc)) return;
        const maquina::ProgramMap map = maquina::buildProgramMap(voiceDef(), maquina::k_factory_presets[MAQUINA_VOICE_INDEX],
                                                                 maquina::loadLibrary(voiceDef()),
                                                                 maquina::loadUserPresets(voiceDef()));
        const maquina::ProgramEntry* e = map.at(msb, lsb, pc);
        if (!e) return;
        endRun();
        fPresetName = e->name;
        fPresetDirty = false;
        fPreset = -1;
        for (size_t i = 0; i < fPresets.size(); ++i)
            if (fPresets[i].name == fPresetName) { fPreset = int(i); break; }
        repaint();
    }

    void loadPresetList()
    {
        loadUserCats();
        loadRatings();
        loadHidden();
        fPresets.clear();
        const maquina::VoicePresets& fp = maquina::k_factory_presets[MAQUINA_VOICE_INDEX];
        for (uint32_t k = 0; k < fp.count; ++k) {
            if (std::find(fHidden.begin(), fHidden.end(), fp.presets[k].name) != fHidden.end()) continue;
            PresetEntry e;
            e.name = fp.presets[k].name;
            e.category = mapLabel("cat", fp.presets[k].category);
            for (const std::string& t : maquina::splitTags(fp.presets[k].tags)) {
                const std::string m = mapLabel("tag", t);
                if (!m.empty() && std::find(e.tags.begin(), e.tags.end(), m) == e.tags.end()) e.tags.push_back(m);
            }
            e.values.assign(fp.presets[k].values, fp.presets[k].values + fp.presets[k].numValues);
            fPresets.push_back(std::move(e));
        }
#ifndef _WIN32
        std::vector<PresetEntry> user;
        const std::string dir = userPresetDir();
        if (DIR* dp = dir.empty() ? nullptr : opendir(dir.c_str())) {
            while (dirent* de = readdir(dp)) {
                const std::string f = de->d_name;
                if (f.size() <= maquina::kPresetExtLen || f.compare(f.size() - maquina::kPresetExtLen, maquina::kPresetExtLen, maquina::kPresetExt) != 0) continue;
                std::ifstream in(dir + "/" + f);
                std::stringstream ss;
                ss << in.rdbuf();
                maquina::PresetFile pf = maquina::parsePreset(voiceDef(), ss.str());
                if (pf.name.empty() || (pf.voice != voiceDef().id)) continue;
                PresetEntry e;
                e.name = pf.name;
                e.category = pf.category;
                e.tags = pf.tags;
                e.values = pf.values;
                e.user = true;
                e.path = dir + "/" + f;
                user.push_back(std::move(e));
            }
            closedir(dp);
        }
        // by name, then file: the order of the MIDI program map (ProgramMap.hpp loadUserPresets)
        std::sort(user.begin(), user.end(), [](const PresetEntry& a, const PresetEntry& b) {
            return a.name != b.name ? a.name < b.name : a.path < b.path;
        });
        for (auto& e : user) fPresets.push_back(std::move(e));
#endif
        fPreset = -1;
        for (size_t i = 0; i < fPresets.size(); ++i)
            if (fPresets[i].name == fPresetName) { fPreset = int(i); break; }
        static bool testDialog = testHook("dialog"); // test hook: the first user preset's edit dialog, in edit mode
        if (testDialog) {
            testDialog = false;
            for (size_t i = 0; i < fPresets.size(); ++i)
                if (fPresets[i].user) { openEditDialog(int(i)); fDlgEdit = true; break; }
        }
    }

    // within 1 s of the host restoring the preset name (stateChanged): the knob values
    // arriving then belong to that preset, not to an edit
    bool justRestored() const
    {
        return std::chrono::steady_clock::now() - fPresetStateAt < std::chrono::seconds(1);
    }

    void savePresetState()
    {
        setState("preset", ((fPresetDirty ? "*" : "") + fPresetName).c_str());
    }

    // INIT: every sound parameter to its default (the init patch); the output gain stays
    void initPatch()
    {
        std::vector<float> v = fValues;
        for (uint32_t i = 0; i < voiceDef().numParams; ++i)
            if (std::strcmp(paramAt(voiceDef(), i).symbol, "gain")) v[i] = defOf(i);
        endRun();
        applyValues(v);
        fPreset = -1;
        fPresetName = "Init";
        fPresetDirty = false;
        fLaLast = -1;
        fLaMsg = maquina::isLa50(voiceDef().voice) ? "patch initialised" : "";
        savePresetState();
        repaint();
    }

    void loadPreset(int idx)
    {
        if (idx < 0 || idx >= int(fPresets.size())) return;
        const PresetEntry& e = fPresets[size_t(idx)];
        std::vector<float> v = fValues;
        maquina::applyPreset(voiceDef(), e.values.data(), uint32_t(e.values.size()), v.data());
        endRun();
        applyValues(v);
        fPreset = idx;
        fPresetName = e.name;
        fPresetDirty = false;
        savePresetState();
        repaint();
    }

    // browser filter
    bool presetVisible(const PresetEntry& e) const
    {
        const int nc = numCats();
        if (fBrowseCat == nc + 1 && !e.user) return false;
        if (fBrowseCat == nc + 2 && ratingOf(e) == 0) return false;
        if (fBrowseCat >= 1 && fBrowseCat <= nc && e.category != saveCatName(fBrowseCat - 1)) return false;
        for (int t = 0; t < numTags(); ++t)
            if (fTagMask & (1u << t))
                if (std::find(e.tags.begin(), e.tags.end(), fTagList[size_t(t)]) == e.tags.end()) return false;
        if (!fSearch.empty()) {
            std::string a = e.name, b = fSearch;
            for (auto& c : a) c = char(std::tolower(c));
            for (auto& c : b) c = char(std::tolower(c));
            if (a.find(b) == std::string::npos) return false;
        }
        return true;
    }

    // ---- small drawing helpers
    // text(): an empty label draws nothing (DPF asserts on empty strings)
    float text(float x, float y, const char* t, const char* end)
    {
        if (t == nullptr || t[0] == '\0' || t == end) return x;
        return UI::text(x, y, t, end);
    }
    float textWidth(const char* t)
    {
        if (t == nullptr || t[0] == '\0') return 0.f;
        Rectangle<float> b;
        textBounds(0, 0, t, nullptr, b);
        return b.getWidth();
    }
    void frame(float x, float y, float w, float h, Color fillC, Color strokeC)
    {
        beginPath();
        rect(x + 0.5f, y + 0.5f, w - 1, h - 1);
        fillColor(fillC);
        fill();
        strokeColor(strokeC);
        strokeWidth(1);
        stroke();
    }
    // chip: returns its width
    float chip(float x, float y, const char* label, bool on, float h = 18.f)
    {
        fontSize(10);
        const float w = textWidth(label) + 14;
        frame(x, y, w, h, on ? col(kAccent) : col(kWell), on ? col(kAccent) : col(kBorder));
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(on ? col(kBg) : col(kText));
        text(x + w / 2, y + h / 2 + 1, label, nullptr);
        return w;
    }
    float chipWidth(const char* label)
    {
        fontSize(10);
        return textWidth(label) + 14;
    }


    // ---- browser geometry (panel units)
    struct BrowserGeo { float x, y, w, h, catX, catW, rightX, rightW; };
    BrowserGeo browserGeo() const
    {
        BrowserGeo g;
        g.x = kMargin; g.y = kHeaderH; g.w = kWidth - 2 * kMargin; g.h = fHeight - kHeaderH - kMargin;
        g.catX = g.x + 10; g.catW = 120;
        g.rightX = g.catX + g.catW + 14; g.rightW = g.x + g.w - 10 - g.rightX;
        return g;
    }
    // category rows that fit above the "+ CATEGORY" row and the footer note
    int catVisibleRows(const BrowserGeo& g) const { return std::max(4, int((g.h - 30 - 2 * kCatRowH - 44) / kCatRowH)); }
    int catScrollMax(const BrowserGeo& g) const { return std::max(0, numCats() + 3 - catVisibleRows(g)); }
    int catScroll(const BrowserGeo& g) const { return std::clamp(fCatScroll, 0, catScrollMax(g)); }
    static constexpr float kCatRowH = 20.f, kListRowH = 19.f, kListColW = 300.f, kListGap = 22.f, kIconW = 18.f, kStarW = 11.f, kRestoreW = 190.f;

    // text cut with an ellipsis to fit w
    void fitText(float x, float y, float w, std::string s)
    {
        if (w <= 0 || s.empty()) return;
        if (textWidth(s.c_str()) > w) {
            while (!s.empty() && textWidth((s + "\xe2\x80\xa6").c_str()) > w) {
                s.pop_back();
                while (!s.empty() && (uint8_t(s.back()) & 0xc0) == 0x80) s.pop_back(); // a whole UTF-8 character
                if (!s.empty() && (uint8_t(s.back()) & 0xc0) == 0xc0) s.pop_back();
            }
            while (!s.empty() && s.back() == ' ') s.pop_back();
            s += "\xe2\x80\xa6";
        }
        text(x, y, s.c_str(), nullptr);
    }
    // a five-pointed star centred in the box: filled, or an outline
    void star(float x, float y, float w, float h, Color c, bool filled)
    {
        const float cx = x + w / 2, cy = y + h / 2 + 0.5f, ro = std::min(w, h) * 0.36f, ri = ro * 0.45f;
        beginPath();
        for (int k = 0; k < 10; ++k) {
            const float a = -1.5707963f + k * 0.62831853f, r = (k & 1) ? ri : ro;
            if (k == 0) moveTo(cx + r * std::cos(a), cy + r * std::sin(a));
            else lineTo(cx + r * std::cos(a), cy + r * std::sin(a));
        }
        closePath();
        if (filled) { fillColor(c); fill(); }
        else { strokeColor(c); strokeWidth(1.2f); stroke(); }
    }
    // a small pencil pointing down-left
    void pen(float x, float y, float w, float h, Color c)
    {
        const float cx = x + w / 2, cy = y + h / 2, r = std::min(w, h) * 0.30f;
        strokeColor(c);
        strokeWidth(2.2f);
        beginPath(); moveTo(cx + r, cy - r); lineTo(cx - r * 0.45f, cy + r * 0.45f); stroke();
        beginPath(); // the tip
        moveTo(cx - r * 0.62f, cy + r * 0.12f); lineTo(cx - r * 0.12f, cy + r * 0.62f);
        lineTo(cx - r, cy + r); closePath();
        fillColor(c); fill();
    }
    // a waste bin
    void bin(float x, float y, float w, float h, Color c)
    {
        const float cx = x + w / 2, cy = y + h / 2 + 0.5f, bw = 7.f, bh = 8.f;
        strokeColor(c);
        strokeWidth(1.2f);
        beginPath();
        moveTo(cx - bw / 2 - 1.5f, cy - bh / 2 - 1.5f); lineTo(cx + bw / 2 + 1.5f, cy - bh / 2 - 1.5f); // lid
        moveTo(cx - 1.5f, cy - bh / 2 - 3); lineTo(cx + 1.5f, cy - bh / 2 - 3);                         // handle
        moveTo(cx - bw / 2, cy - bh / 2); lineTo(cx - bw / 2 + 0.7f, cy + bh / 2);
        lineTo(cx + bw / 2 - 0.7f, cy + bh / 2); lineTo(cx + bw / 2, cy - bh / 2);
        moveTo(cx, cy - bh / 2 + 2); lineTo(cx, cy + bh / 2 - 2);                                       // ribs
        stroke();
    }


    // lays out search, tag chips and the list; calls fn(kind, index, x, y, w, h)
    // kind: 0 category, 1 search box, 2 tag chip, 3 preset row, 4 close, 5 clear tags,
    // 6 + CATEGORY (or its name field), 7 delete the selected user category,
    // 10 / 12 a preset row's pen (edit) / bin (delete), 20..24 its rating stars 1..5 - hit areas
    // only, drawn with the row; 13 restore the hidden factory presets
    template <class F> void browserItems(F&& fn)
    {
        const BrowserGeo g = browserGeo();
        const int nc = numCats();
        // the category column scrolls (mouse wheel) when it has more rows than fit
        const int vis = catVisibleRows(g), top = catScroll(g);
        const int sel = fBrowseCat - top;
        if (fBrowseCat >= 1 && fBrowseCat <= nc && sel >= 0 && sel < vis
            && !(fCatInput && fCatEditIdx == fBrowseCat - 1)) { // before its row: the icons win
            fn(7, fBrowseCat - 1, g.catX + g.catW - 18, g.y + 30 + sel * kCatRowH + 1, 16, kCatRowH - 4);
            fn(14, fBrowseCat - 1, g.catX + g.catW - 36, g.y + 30 + sel * kCatRowH + 1, 16, kCatRowH - 4);
        }
        const int shown = std::min(nc + 3 - top, vis);
        if (catScrollMax(g) > 0) {
            fn(18, 0, g.catX + g.catW - 34, g.y + 6, 16, 16);
            fn(19, 0, g.catX + g.catW - 16, g.y + 6, 16, 16);
        }
        for (int r = 0; r < shown; ++r)
            fn(0, top + r, g.catX, g.y + 30 + r * kCatRowH, g.catW, kCatRowH - 2);
        fn(6, 0, g.catX, g.y + 30 + shown * kCatRowH + 6, g.catW, kCatRowH - 2);
        fn(4, 0, g.x + g.w - 26, g.y + 6, 20, 18);
        if (!fHidden.empty()) fn(13, 0, g.x + g.w - 10 - kRestoreW, g.y + g.h - 30, kRestoreW, 22);
        float ty = g.y + 30;
        fn(1, 0, g.rightX, ty, 180, 20);
        float tx = g.rightX + 190;
        auto place = [&](float w) {
            if (tx + w > g.rightX + g.rightW - 50) { tx = g.rightX + 190; ty += 24; }
            const float x0 = tx;
            tx += w + 5;
            return x0;
        };
        for (int t = 0; t < numTags(); ++t) {
            const bool editing = fTagInput && fTagEditIdx == t;
            const std::string& lbl = editing ? fTagName : fTagList[size_t(t)];
            const float w = std::max(chipWidth((lbl + (editing ? "|" : "")).c_str()), 30.f) + (fTagEdit ? 14 : 0);
            const float x0 = place(w);
            if (fTagEdit && !editing) fn(16, t, x0 + w - 16, ty + 1, 16, 18); // before its chip: the x wins
            fn(2, t, x0, ty + 1, w, 18);
        }
        if (fTagEdit && numTags() < 32) {
            const bool adding = fTagInput && fTagEditIdx < 0;
            const float w = std::max(chipWidth(adding ? (fTagName + "|").c_str() : "+ TAG"), 40.f);
            const float x0 = place(w); // before ty is read: place() may wrap
            fn(17, 0, x0, ty + 1, w, 18);
        }
        {
            const float w = chipWidth(fTagEdit ? "done" : "edit tags");
            const float x0 = place(w);
            fn(15, 0, x0, ty + 1, w, 18);
        }
        fn(5, 0, g.rightX + g.rightW - 44, g.y + 31, 44, 18);
        const float ly = ty + 32;
        const int rows = std::max(1, int((g.y + g.h - 40 - ly) / kListRowH)); // the action bar below
        const int cols = std::max(1, int(g.rightW / kListColW));
        const float cw = (g.rightW + kListGap) / float(cols);
        std::vector<size_t> order;
        for (size_t i = 0; i < fPresets.size(); ++i)
            if (presetVisible(fPresets[i])) order.push_back(i);
        if (fBrowseCat == nc + 2) // Rated: best first
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return ratingOf(fPresets[a]) > ratingOf(fPresets[b]); });
        // the list scrolls by whole columns (mouse wheel); a new filter starts at the top
        const std::string sig = std::to_string(fBrowseCat) + "|" + std::to_string(fTagMask) + "|" + fSearch;
        if (sig != fListSig) { fListSig = sig; fListScroll = 0; }
        const int totalCols = (int(order.size()) + rows - 1) / rows;
        fListScrollMax = std::max(0, totalCols - cols);
        fListScroll = std::clamp(fListScroll, 0, fListScrollMax);
        fListRect[0] = g.rightX; fListRect[1] = ly; fListRect[2] = g.rightW; fListRect[3] = rows * kListRowH;
        const int skip = fListScroll * rows;
        int n = 0;
        for (size_t i : order) {
            const int m = n - skip; // position on screen
            if (m >= 0 && m < rows * cols) {
                const float rx = g.rightX + (m / rows) * cw, ry = ly + (m % rows) * kListRowH;
                const float rw = cw - kListGap, ih = kListRowH - 1;
                fn(12, int(i), rx + rw - kIconW, ry, kIconW, ih); // before its row: the icons win
                fn(10, int(i), rx + rw - 2 * kIconW, ry, kIconW, ih);
                const float sx = rx + rw - 2 * kIconW - 5 * kStarW - 4;
                for (int k = 0; k < 5; ++k) fn(20 + k, int(i), sx + k * kStarW, ry, kStarW, ih);
                fn(3, int(i), rx, ry, rw, ih);
            }
            ++n;
        }
        fListHidden = std::max(0, n - rows * cols); // more than fit (scrollable)
        fListShown = n;
        fListFirst = std::min(n, skip + 1);
        fListLast = std::min(n, skip + rows * cols);
        if (fListScrollMax > 0) {
            const float prRight = g.x + g.w - 10 - (fHidden.empty() ? 0 : kRestoreW + 12);
            fn(25, 0, prRight - 36, g.y + g.h - 27, 16, 16);
            fn(26, 0, prRight - 18, g.y + g.h - 27, 16, 16);
        }
    }

    void drawBrowser()
    {
        const BrowserGeo g = browserGeo();
        beginPath();
        rect(0, kHeaderH - 2, kWidth, fHeight - kHeaderH + 2);
        fillColor(col(kBg, 200));
        fill();
        frame(g.x, g.y, g.w, g.h, col(kPanel), col(kAccent, 160));
        fontSize(10);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(col(kDim));
        text(g.catX, g.y + 14, "CATEGORY", nullptr);
        text(g.rightX, g.y + 14, "PRESETS", nullptr);
        const int nc = numCats();
        const Color kRed(0xe0, 0x5a, 0x4a);

        browserItems([&](int kind, int i, float x, float y, float w, float h) {
            switch (kind) {
            case 0: {
                const char* label = i == 0 ? "All" : i <= nc ? saveCatName(i - 1) : i == nc + 1 ? "User" : "Rated";
                const bool on = fBrowseCat == i;
                if (fCatInput && fCatEditIdx >= 0 && i == fCatEditIdx + 1) { // renaming it
                    frame(x, y, w, h, col(kWell), col(kAccent));
                    fontSize(11);
                    textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                    fillColor(col(kText));
                    fitText(x + 8, y + h / 2 + 1, w - 14, fCatName + "|");
                    break;
                }
                if (on || (fBrowseHoverKind == 0 && fBrowseHover == i)) {
                    beginPath(); rect(x, y, w, h);
                    fillColor(on ? col(kAccent) : col(kTrack)); fill();
                }
                fontSize(11);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(on ? col(kBg) : col(kText));
                const float rightPad = (on && i >= 1 && i <= nc) ? 40.f : (i >= 1 ? 24.f : 8.f);
                fitText(x + 8, y + h / 2 + 1, w - 8 - rightPad, label);
                // the category's MIDI bank (CC 0, ProgramMap.hpp); not under the pen / x icons
                if (i >= 1 && i <= nc + 1 && !(on && i <= nc)) {
                    char num[8];
                    std::snprintf(num, sizeof num, "%d", i);
                    fontSize(9);
                    textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
                    fillColor(on ? col(kBg, 170) : col(kDim));
                    text(x + w - 6, y + h / 2 + 1, num, nullptr);
                    textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                }
                if (i == nc + 2) star(x + w - kIconW - 2, y, kIconW, h, on ? col(kBg) : col(kAccent), true);  // Rated
                if (on && i >= 1 && i <= nc) { // pen (rename) and x (delete; red = click again)
                    pen(x + w - 36, y + 1, 16, h - 2, fBrowseHoverKind == 14 ? col(kText) : col(kBg));
                    const bool armed = fCatDelArm == i - 1;
                    const float bx = x + w - 18, by = y + 1, bw = 16, bh = h - 2;
                    if (armed) { beginPath(); rect(bx, by, bw, bh); fillColor(kRed); fill(); }
                    strokeColor(armed || fBrowseHoverKind == 7 ? col(kText) : col(kBg));
                    strokeWidth(1.5f);
                    beginPath();
                    moveTo(bx + 4, by + 4); lineTo(bx + bw - 4, by + bh - 4);
                    moveTo(bx + bw - 4, by + 4); lineTo(bx + 4, by + bh - 4);
                    stroke();
                }
                break;
            }
            case 1: {
                frame(x, y, w, h, col(kWell), col(fSearchFocus ? kAccent : kBorder));
                fontSize(11);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                if (fSearch.empty() && !fSearchFocus) {
                    fillColor(col(kDim));
                    text(x + 7, y + h / 2 + 1, "Search...", nullptr);
                } else {
                    fillColor(col(kText));
                    const std::string t = fSearch + (fSearchFocus ? "|" : "");
                    text(x + 7, y + h / 2 + 1, t.c_str(), nullptr);
                }
                break;
            }
            case 2:
                if (fTagInput && fTagEditIdx == i) { // renaming it
                    frame(x, y, w, h, col(kWell), col(kAccent));
                    fontSize(10);
                    textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                    fillColor(col(kText));
                    text(x + 7, y + h / 2 + 1, (fTagName + "|").c_str(), nullptr);
                } else if (fTagEdit) {
                    const bool armed = fTagDelArm == i;
                    frame(x, y, w, h, col(kWell), armed ? kRed : col(kBorder));
                    fontSize(10);
                    textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                    fillColor(col(kText));
                    text(x + 7, y + h / 2 + 1, fTagList[size_t(i)].c_str(), nullptr);
                    const float cx = x + w - 8, cy = y + h / 2;
                    if (armed) { beginPath(); rect(x + w - 15, y + 2, 13, h - 4); fillColor(kRed); fill(); }
                    strokeColor(armed || (fBrowseHoverKind == 16 && fBrowseHover == i) ? col(kText) : col(kDim));
                    strokeWidth(1.3f);
                    beginPath();
                    moveTo(cx - 3, cy - 3); lineTo(cx + 3, cy + 3);
                    moveTo(cx + 3, cy - 3); lineTo(cx - 3, cy + 3);
                    stroke();
                } else chip(x, y, fTagList[size_t(i)].c_str(), (fTagMask >> i) & 1u);
                break;
            case 15: chip(x, y, fTagEdit ? "done" : "edit tags", fTagEdit); break;
            case 17:
                fontSize(10);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                if (fTagInput && fTagEditIdx < 0) {
                    frame(x, y, w, h, col(kWell), col(kAccent));
                    fillColor(col(kText));
                    text(x + 7, y + h / 2 + 1, (fTagName + "|").c_str(), nullptr);
                } else {
                    frame(x, y, w, h, col(kPanel), col(kBorder));
                    fillColor(col(kDim));
                    text(x + 7, y + h / 2 + 1, "+ TAG", nullptr);
                }
                break;
            case 3: {
                const PresetEntry& e = fPresets[size_t(i)];
                const int hk = fBrowseHover == i ? fBrowseHoverKind : -1;
                const bool cur = i == fPreset, hot = hk == 3 || hk >= 10;
                const int rating = ratingOf(e), shown = hk >= 20 ? hk - 19 : rating; // hovering a star previews it
                const bool odd = int(std::lround(y / kListRowH)) & 1; // table stripes
                if (cur || hot || odd) {
                    beginPath(); rect(x, y, w, h + 1);
                    fillColor(cur ? col(kAccent) : hot ? col(kTrack) : Color(255, 255, 255, 0.035f)); // alpha is 0..1
                    fill();
                }
                const Color fg = cur ? col(kBg) : col(kText), dim = cur ? col(kBg, 170) : col(kDim);
                auto iconCol = [&](int k) { return hk == k ? (cur ? col(kText) : col(kAccent)) : dim; };
                const float bx = x + w - kIconW, px = bx - kIconW, sx = px - 5 * kStarW - 4;
                if (rating > 0 || cur || hot) {
                    const Color on = hk >= 20 ? (cur ? col(kText) : col(kAccent)) : cur ? col(kBg) : col(kAccent);
                    for (int k = 0; k < 5; ++k)
                        star(sx + k * kStarW - 1, y, kStarW + 2, h, k < shown ? on : dim, k < shown);
                }
                if (cur || hot || fDelArm == i) {
                    pen(px, y, kIconW, h, iconCol(10));
                    const bool armed = fDelArm == i;
                    if (armed) { beginPath(); rect(bx + 1, y + 1, kIconW - 2, h - 2); fillColor(kRed); fill(); }
                    bin(bx, y, kIconW, h, armed ? col(kText) : iconCol(12));
                }
                // the info (category, tags) right-aligned before the icons, the name cut to what's left
                const float iconsW = x + w - sx + 6;
                fontSize(9);
                std::string info = maquina::joinTags(e.tags);
                info = e.category + (info.empty() ? "" : "  " + info);
                int pMsb = 0, pLsb = 0, pPc = 0;
                if ((cur || hot) && programOf(i, pMsb, pLsb, pPc)) { // MIDI: CC 0 (/ CC 32) and PC
                    char bp[32];
                    if (pLsb) std::snprintf(bp, sizeof bp, "B%d/%d P%d  ", pMsb, pLsb, pPc);
                    else std::snprintf(bp, sizeof bp, "B%d P%d  ", pMsb, pPc);
                    info = bp + info;
                }
                const float infoW = std::min(textWidth(info.c_str()), (w - iconsW) * 0.45f);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(dim);
                fitText(x + w - iconsW - infoW, y + h / 2 + 1, infoW, info);
                fontSize(11);
                fillColor(fg);
                fitText(x + 6, y + h / 2 + 1, w - iconsW - infoW - 18, e.name);
                break;
            }
            case 4: {
                strokeColor(col(kDim)); strokeWidth(1.5f);
                beginPath(); moveTo(x + 5, y + 4); lineTo(x + w - 5, y + h - 4);
                moveTo(x + w - 5, y + 4); lineTo(x + 5, y + h - 4); stroke();
                break;
            }
            case 5:
                if (fTagMask) chip(x, y, "clear", false);
                break;
            case 6:
                fontSize(10);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                if (fCatInput && fCatEditIdx < 0) {
                    frame(x, y, w, h, col(kWell), col(kAccent));
                    fillColor(col(kText));
                    text(x + 6, y + h / 2 + 1, (fCatName + "|").c_str(), nullptr);
                } else {
                    fillColor(col(kDim));
                    text(x + 8, y + h / 2 + 1, "+ CATEGORY", nullptr);
                }
                break;
            case 13: {
                const bool h13 = fBrowseHoverKind == 13;
                frame(x, y, w, h, col(kWell), h13 ? col(kAccent) : col(kBorder));
                fontSize(10);
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col(kText));
                const std::string t = "RESTORE " + std::to_string(fHidden.size()) + " FACTORY PRESET" + (fHidden.size() > 1 ? "S" : "");
                text(x + w / 2, y + h / 2 + 1, t.c_str(), nullptr);
                break;
            }
            case 7: break; // drawn with its row
            case 18:
            case 19: {
                const int top = catScroll(g), mx = catScrollMax(g);
                const bool enabled = kind == 18 ? top > 0 : top < mx;
                const bool hot = enabled && fBrowseHoverKind == kind;
                frame(x, y, w, h, col(kWell), hot ? col(kAccent) : col(kBorder));
                const float cx = x + w / 2, cy = y + h / 2;
                beginPath();
                if (kind == 18) { moveTo(cx - 3.5f, cy + 2.f); lineTo(cx + 3.5f, cy + 2.f); lineTo(cx, cy - 2.5f); }
                else { moveTo(cx - 3.5f, cy - 2.f); lineTo(cx + 3.5f, cy - 2.f); lineTo(cx, cy + 2.5f); }
                closePath();
                fillColor(enabled ? (hot ? col(kAccent) : col(kText)) : col(kDim, 100));
                fill();
                break;
            }
            case 25:
            case 26: {
                const bool enabled = kind == 25 ? fListScroll > 0 : fListScroll < fListScrollMax;
                const bool hot = enabled && fBrowseHoverKind == kind;
                frame(x, y, w, h, col(kWell), hot ? col(kAccent) : col(kBorder));
                const float cx = x + w / 2, cy = y + h / 2;
                beginPath();
                if (kind == 25) { moveTo(cx + 2.f, cy - 3.5f); lineTo(cx + 2.f, cy + 3.5f); lineTo(cx - 2.5f, cy); }
                else { moveTo(cx - 2.f, cy - 3.5f); lineTo(cx - 2.f, cy + 3.5f); lineTo(cx + 2.5f, cy); }
                closePath();
                fillColor(enabled ? (hot ? col(kAccent) : col(kText)) : col(kDim, 100));
                fill();
                break;
            }
            }
        });
        // subtle vertical scrollbar for the category list when it scrolls
        if (catScrollMax(g) > 0) {
            const int vis = catVisibleRows(g), total = numCats() + 3, top = catScroll(g);
            const float sx = g.catX + g.catW + 3, sy = g.y + 30, sh = vis * kCatRowH - 2;
            const float th = std::max(16.f, sh * float(vis) / float(total));
            const float ty = sy + (sh - th) * float(top) / float(catScrollMax(g));
            beginPath(); rect(sx, sy, 3.f, sh); fillColor(col(kTrack, 120)); fill();
            beginPath(); rect(sx, ty, 3.f, th); fillColor(col(kAccent, 180)); fill();
        }
        // subtle horizontal scrollbar under the preset columns when it scrolls
        if (fListScrollMax > 0) {
            const int totalCols = fListScrollMax + std::max(1, int(g.rightW / kListColW));
            const int visCols = std::max(1, totalCols - fListScrollMax);
            const float sx = fListRect[0], sy = fListRect[1] + fListRect[3] + 4, sw = fListRect[2];
            const float tw = std::max(28.f, sw * float(visCols) / float(totalCols));
            const float tx = sx + (sw - tw) * float(fListScroll) / float(fListScrollMax);
            beginPath(); rect(sx, sy, sw, 3.f); fillColor(col(kTrack, 120)); fill();
            beginPath(); rect(tx, sy, tw, 3.f); fillColor(col(kAccent, 180)); fill();
        }
        // the action bar's note
        {
            fontSize(10);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(kDim));
            const float ny = g.y + g.h - 19;
            std::string note = fLibMsg;
            if (note.empty()) {
                if (fCatDelArm >= 0) note = std::string("Click the red x to delete \"") + saveCatName(fCatDelArm) + "\" (its presets move to User).";
                else if (fTagDelArm >= 0) note = "Click the red x to delete the tag \"" + fTagList[size_t(fTagDelArm)] + "\" (it's removed from every preset).";
                else if (fCatInput || fTagInput) note = "Type the name, Enter to apply, Esc to cancel.";
                else if (fTagEdit) note = "Click a tag to rename it, its x to delete it, + TAG to add one.  DONE when finished.";
                else if (fDelArm >= 0) note = std::string("Click the red bin again to delete \"") + fPresets[size_t(fDelArm)].name + "\".";
                else note = "Stars: rate 1-5 (click the same star again to clear).  Pen: edit name, category, tags.  Bin: delete (factory presets are only hidden).";
            }
            const float statusReserve = (fListShown == 0 || fListHidden > 0 ? 185.f : 0.f) + (fHidden.empty() ? 0.f : kRestoreW + 12.f);
            fitText(g.rightX, ny, std::max(60.f, g.rightW - statusReserve), note);
        }
        if (fListShown == 0 || fListHidden > 0) {
            char buf[64];
            if (fListShown == 0) std::snprintf(buf, sizeof buf, "No presets match.");
            else std::snprintf(buf, sizeof buf, "%d-%d of %d", fListFirst, fListLast, fListShown);
            fontSize(10);
            textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
            fillColor(col(kDim));
            const float btnReserve = fListScrollMax > 0 ? 44.f : 0.f;
            text(g.x + g.w - 10 - (fHidden.empty() ? 0 : kRestoreW + 12) - btnReserve, g.y + g.h - 19, buf, nullptr);
        }
    }

    bool browserClick(float x, float y)
    {
        bool hit = false;
        const BrowserGeo g = browserGeo();
        browserItems([&](int kind, int i, float bx, float by, float w, float h) {
            if (hit || x < bx || x >= bx + w || y < by || y >= by + h) return;
            hit = true;
            fSearchFocus = kind == 1;
            if (kind != 6 && !(kind == 0 && fCatInput && fCatEditIdx == i - 1)) fCatInput = false;
            if (!((kind == 2 && fTagInput && fTagEditIdx == i) || (kind == 17 && fTagInput && fTagEditIdx < 0))) fTagInput = false;
            if (kind != 7) fCatDelArm = -1;
            if (kind != 16) fTagDelArm = -1;
            if (kind != 12) fDelArm = -1;
            fLibMsg.clear();
            switch (kind) {
            case 0:
                if (!fCatInput) fBrowseCat = i;
                break;
            case 2:
                if (!fTagEdit) fTagMask ^= 1u << i;
                else if (!fTagInput) { fTagInput = true; fTagEditIdx = i; fTagName = fTagList[size_t(i)]; }
                break;
            case 14: fCatInput = true; fCatEditIdx = i; fCatName = saveCatName(i); break;
            case 15: fTagEdit = !fTagEdit; fTagInput = false; break;
            case 16:
                if (fTagDelArm == i) deleteTag(i);
                else fTagDelArm = i;
                break;
            case 17:
                if (!fTagInput) { fTagInput = true; fTagEditIdx = -1; fTagName.clear(); }
                break;
            case 18: fCatScroll = std::max(0, catScroll(g) - 1); break;
            case 19: fCatScroll = std::min(catScrollMax(g), catScroll(g) + 1); break;
            case 25: fListScroll = std::max(0, fListScroll - 1); break;
            case 26: fListScroll = std::min(fListScrollMax, fListScroll + 1); break;
            case 3: loadPreset(i); break;
            case 4: fBrowser = false; break;
            case 5: fTagMask = 0; break;
            case 6: fCatInput = true; fCatEditIdx = -1; fCatName.clear(); break;
            case 7:
                if (fCatDelArm == i) deleteCat(i);
                else fCatDelArm = i;
                break;
            case 10: openEditDialog(i); break;
            case 13: restoreFactory(); break;
            case 20: case 21: case 22: case 23: case 24: setRating(i, kind - 19); break;
            case 12:
                if (fDelArm == i) deletePreset(i);
                else fDelArm = i;
                break;
            }
        });
        if (!hit) { fSearchFocus = false; fCatInput = fTagInput = false; fCatDelArm = fDelArm = fTagDelArm = -1; }
        repaint();
        return true;
    }
    void browserHover(float x, float y)
    {
        int kind = -1, idx = -1;
        browserItems([&](int k, int i, float bx, float by, float w, float h) {
            if ((k == 0 || k == 3 || k >= 10) && (kind < 10 || kind == 13 || kind == 18 || kind == 19 || kind == 25 || kind == 26)
                && x >= bx && x < bx + w && y >= by && y < by + h) { kind = k; idx = i; }
        });
        if (kind != fBrowseHoverKind || idx != fBrowseHover) {
            fBrowseHoverKind = kind;
            fBrowseHover = idx;
            repaint();
        }
    }

    // ---- save dialog
    struct DlgGeo { float x, y, w, h; };
    DlgGeo dlgGeo() const { return { (kWidth - 600) / 2, kHeaderH + 20, 600, fDlgH }; }

    // kind: 0 name box, 1 category chip, 2 tag chip, 3 save, 4 cancel, 5 + CATEGORY, 6 + TAG,
    // 7 edit / done, 8 a category's x, 9 a tag's x (edit mode; before their chips: the x wins)
    template <class F> void dialogItems(F&& fn)
    {
        const DlgGeo g = dlgGeo();
        const float fx = g.x + 96, fw = g.w - 116;
        const float bodyTop = g.y + 62, bodyBot = g.y + g.h - 46;
        fn(0, 0, fx, g.y + 34, fw, 22);
        float cx = fx, cy = g.y + 66 - fDlgScroll;
        auto place = [&](float& x, float& y, float w) {
            if (x + w > fx + fw) { x = fx; y += 24; }
            const float x0 = x;
            x += w + 5;
            return x0;
        };
        auto editW = [&](const std::string& label, bool editing, bool withX) {
            return std::max(chipWidth((label + (editing ? "|" : "")).c_str()), 30.f) + (withX ? 14 : 0);
        };
        auto emitBody = [&](int kind, int i, float x, float y, float w, float h) {
            if (y + h > bodyTop && y < bodyBot) fn(kind, i, x, y, w, h);
        };
        for (int i = 0; i <= numCats(); ++i) {
            const bool editing = fCatInput && fCatEditIdx == i && i < numCats();
            const bool withX = fDlgEdit && i < numCats() && !editing;
            const float w = editW(editing ? fCatName : std::string(saveCatName(i)), editing, withX);
            const float x0 = place(cx, cy, w);
            if (withX) emitBody(8, i, x0 + w - 16, cy, 16, 18);
            emitBody(1, i, x0, cy, w, 18);
        }
        {
            const bool adding = fCatInput && fCatEditIdx < 0;
            const float w = std::max(chipWidth(adding ? (fCatName + "|").c_str() : "+ CATEGORY"), 60.f);
            const float x0 = place(cx, cy, w); // before cy is read: place() may wrap
            emitBody(5, 0, x0, cy, w, 18);
        }
        float tx = fx, ty = cy + 32;
        fDlgTagsY = ty;
        for (int t = 0; t < numTags(); ++t) {
            const bool editing = fTagInput && fTagEditIdx == t;
            const bool withX = fDlgEdit && !editing;
            const float w = editW(editing ? fTagName : fTagList[size_t(t)], editing, withX);
            const float x0 = place(tx, ty, w);
            if (withX) emitBody(9, t, x0 + w - 16, ty, 16, 18);
            emitBody(2, t, x0, ty, w, 18);
        }
        if (numTags() < 32) {
            const bool adding = fTagInput && fTagEditIdx < 0;
            const float w = std::max(chipWidth(adding ? (fTagName + "|").c_str() : "+ TAG"), 40.f);
            const float x0 = place(tx, ty, w);
            emitBody(6, 0, x0, ty, w, 18);
        }
        {
            const char* lbl = fDlgEdit ? "done" : "edit categories & tags";
            const float w = chipWidth(lbl);
            const float x0 = place(tx, ty, w);
            emitBody(7, 0, x0, ty, w, 18);
        }
        fDlgContentH = (ty + fDlgScroll) + 18 - g.y;
        fn(3, 0, g.x + g.w - 16 - 80 - 8 - 80, g.y + g.h - 38, 80, 24);
        fn(4, 0, g.x + g.w - 16 - 80, g.y + g.h - 38, 80, 24);
    }

    // a chip in edit mode: label, an x at its right end (red = armed); or a name field
    void editChip(float x, float y, float w, float h, const std::string& label, bool on, bool field, bool withX, bool armed, bool xHot)
    {
        if (field) {
            frame(x, y, w, h, col(kWell), col(kAccent));
            fontSize(10);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(kText));
            text(x + 7, y + h / 2 + 1, (label + "|").c_str(), nullptr);
            return;
        }
        if (!withX) { chip(x, y, label.c_str(), on); return; }
        frame(x, y, w, h, on ? col(kAccent) : col(kWell), armed ? Color(0xe0, 0x5a, 0x4a) : on ? col(kAccent) : col(kBorder));
        fontSize(10);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(on ? col(kBg) : col(kText));
        text(x + 7, y + h / 2 + 1, label.c_str(), nullptr);
        const float cx = x + w - 8, cy = y + h / 2;
        if (armed) { beginPath(); rect(x + w - 15, y + 2, 13, h - 4); fillColor(Color(0xe0, 0x5a, 0x4a)); fill(); }
        strokeColor(armed || xHot ? col(kText) : on ? col(kBg) : col(kDim));
        strokeWidth(1.3f);
        beginPath();
        moveTo(cx - 3, cy - 3); lineTo(cx + 3, cy + 3);
        moveTo(cx + 3, cy - 3); lineTo(cx - 3, cy + 3);
        stroke();
    }

    void drawSaveDialog()
    {
        dialogItems([](int, int, float, float, float, float) {}); // measure: the height follows the content
        const float maxH = std::max(250.f, fHeight - kHeaderH - 28.f);
        const float wantH = std::max(250.f, fDlgContentH + 80.f);
        fDlgH = std::min(wantH, maxH);
        fDlgScrollMax = std::max(0.f, wantH - fDlgH);
        fDlgScroll = std::clamp(fDlgScroll, 0.f, fDlgScrollMax);
        const DlgGeo g = dlgGeo();
        const float bodyTop = g.y + 62, bodyBot = g.y + g.h - 46;
        beginPath();
        rect(0, 0, kWidth, fHeight);
        fillColor(col(kBg, 170));
        fill();
        frame(g.x, g.y, g.w, g.h, col(kPanel), col(kAccent));
        fontSize(11);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(col(kText));
        text(g.x + 16, g.y + 16, fEditIdx >= 0 ? "EDIT PRESET" : "SAVE PRESET", nullptr);
        fontSize(10);
        fillColor(col(kDim));
        text(g.x + 16, g.y + 45, "Name", nullptr);
        scissor(g.x + 8, bodyTop, g.w - 16, bodyBot - bodyTop);
        text(g.x + 16, g.y + 75 - fDlgScroll, "Category", nullptr);
        text(g.x + 16, fDlgTagsY + 9, "Tags", nullptr);
        dialogItems([&](int kind, int i, float x, float y, float w, float h) {
            if (kind == 0 || kind == 3 || kind == 4) return;
            switch (kind) {
            case 1: {
                const bool field = fCatInput && fCatEditIdx == i && i < numCats();
                editChip(x, y, w, h, field ? fCatName : std::string(saveCatName(i)), fSaveCat == i, field,
                         fDlgEdit && i < numCats(), fCatDelArm == i, fDlgHoverKind == 8 && fDlgHover == i);
                break;
            }
            case 2: {
                const bool field = fTagInput && fTagEditIdx == i;
                editChip(x, y, w, h, field ? fTagName : fTagList[size_t(i)], (fSaveTags >> i) & 1u, field,
                         fDlgEdit, fTagDelArm == i, fDlgHoverKind == 9 && fDlgHover == i);
                break;
            }
            case 5:
            case 6: {
                const bool adding = kind == 5 ? fCatInput && fCatEditIdx < 0 : fTagInput && fTagEditIdx < 0;
                if (adding) editChip(x, y, w, h, kind == 5 ? fCatName : fTagName, false, true, false, false, false);
                else {
                    frame(x, y, w, h, col(kPanel), col(kBorder));
                    fontSize(10); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(col(kDim));
                    text(x + 7, y + h / 2 + 1, kind == 5 ? "+ CATEGORY" : "+ TAG", nullptr);
                }
                break;
            }
            case 7: chip(x, y, fDlgEdit ? "done" : "edit categories & tags", fDlgEdit); break;
            }
        });
        resetScissor();
        if (fDlgScrollMax > 0.f) {
            const float sh = bodyBot - bodyTop;
            const float th = std::max(20.f, sh * sh / (sh + fDlgScrollMax));
            const float ty = bodyTop + (sh - th) * (fDlgScroll / fDlgScrollMax);
            beginPath(); rect(g.x + g.w - 10, bodyTop, 3.f, sh); fillColor(col(kTrack, 120)); fill();
            beginPath(); rect(g.x + g.w - 10, ty, 3.f, th); fillColor(col(kAccent, 180)); fill();
        }
        dialogItems([&](int kind, int, float x, float y, float w, float h) {
            switch (kind) {
            case 0: {
                frame(x, y, w, h, col(kWell), col(kAccent));
                fontSize(12);
                textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
                fillColor(col(kText));
                const std::string t = fSaveName + "|";
                text(x + 7, y + h / 2 + 1, t.c_str(), nullptr);
                break;
            }
            case 3:
                frame(x, y, w, h, col(kAccent), col(kAccent));
                fontSize(11); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(col(kBg));
                text(x + w / 2, y + h / 2 + 1, "SAVE", nullptr);
                break;
            case 4:
                frame(x, y, w, h, col(kWell), col(kBorder));
                fontSize(11); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(col(kText));
                text(x + w / 2, y + h / 2 + 1, "CANCEL", nullptr);
                break;
            }
        });
        fontSize(10);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(fSaveError ? col(kAccent) : col(kDim));
        std::string msg = !fSaveMsg.empty() ? fSaveMsg : saveHint();
        if (fSaveMsg.empty()) {
            if (fCatInput || fTagInput) msg = "Type the name, Enter to apply, Esc to cancel.";
            else if (fCatDelArm >= 0) msg = std::string("Click the red x again to delete the category \"") + saveCatName(fCatDelArm) + "\" (its presets move to User).";
            else if (fTagDelArm >= 0) msg = "Click the red x again to delete the tag \"" + fTagList[size_t(fTagDelArm)] + "\" (removed from every preset).";
            else if (fDlgEdit) msg = "Click a category or tag to rename it, its x to delete it.  Changes apply to all presets.";
        }
        text(g.x + 16, g.y + g.h - 26, msg.c_str(), nullptr);
    }

    std::string saveHint() const
    {
        if (fEditIdx >= 0) return "Changes the name, category and tags; the sound stays as saved.";
        for (const auto& e : fPresets)
            if (e.name == fSaveName) return e.user ? "Replaces your preset of that name." : "Factory name - choose another.";
        return "Saved to " + userPresetDir();
    }

    void openSaveDialog()
    {
        closeSaveDialog();
        fBrowser = false;
        fEditIdx = -1;
        fSaveDlg = true;
        fDlgScroll = 0.f;
        fSaveMsg.clear();
        fSaveError = false;
        fSaveName = fPresetName == "Init" ? std::string("My ") + voiceDef().name : fPresetName;
        fSaveCat = numCats(); // User, unless the preset has one of the voice's categories
        fSaveTags = 0;
        if (fPreset >= 0) {
            const PresetEntry& e = fPresets[size_t(fPreset)];
            for (int i = 0; i < numCats(); ++i)
                if (e.category == saveCatName(i)) fSaveCat = i;
            for (int t = 0; t < numTags(); ++t)
                if (std::find(e.tags.begin(), e.tags.end(), fTagList[size_t(t)]) != e.tags.end()) fSaveTags |= 1u << t;
        }
        repaint();
    }

    // the save dialog's categories: the voice's own, then "User" (index numCats())
    // categories: the plugin's own, then the user's (categories.txt in the preset folder);
    // index numCats() is "User"
    int numVoiceCats() const
    {
        const maquina::VoiceCategories* vc = maquina::categoriesOf(voiceDef().id);
        int nc = 0;
        while (vc && nc < maquina::kMaxVoiceCategories && vc->names[nc]) ++nc;
        return nc;
    }
    int numCats() const { return int(fCats.size()); }
    const char* saveCatName(int i) const { return i >= 0 && i < numCats() ? fCats[size_t(i)].c_str() : "User"; }
    int numTags() const { return int(fTagList.size()); }
    std::string catFile() const { return maquina::libFile(voiceDef(), "categories.txt"); }
    // hidden.txt in the preset folder: factory presets deleted (or replaced by an edited copy), one name per line
    std::string hiddenFile() const { return maquina::libFile(voiceDef(), "hidden.txt"); }
    void loadHidden() { fHidden = maquina::readLines(hiddenFile()); }
    bool hideFactory(const std::string& name)
    {
        const std::string dir = userPresetDir();
        if (dir.empty()) return false;
        makeDirs(dir);
        if (std::find(fHidden.begin(), fHidden.end(), name) == fHidden.end()) fHidden.push_back(name);
        std::ofstream out(hiddenFile());
        for (const auto& h : fHidden) out << h << "\n";
        return bool(out);
    }
    void restoreFactory()
    {
        const size_t n = fHidden.size();
        fHidden.clear();
        std::remove(hiddenFile().c_str());
        fLibMsg = "Restored " + std::to_string(n) + " factory preset(s).";
        loadPresetList();
        repaint();
    }
    // ratings.txt in the preset folder: "<key> <1..5>" per line
    std::string ratingFile() const
    {
        const std::string dir = userPresetDir();
        return dir.empty() ? dir : dir + "/ratings.txt";
    }
    static std::string presetKey(const PresetEntry& e)
    {
        return e.user ? "user:" + e.path.substr(e.path.find_last_of("/\\") + 1) : "factory:" + e.name;
    }
    int ratingOf(const PresetEntry& e) const
    {
        const std::string k = presetKey(e);
        for (const auto& r : fRatings) if (r.first == k) return r.second;
        return 0;
    }
    void loadRatings()
    {
        fRatings.clear();
        std::ifstream in(ratingFile());
        std::string line;
        while (std::getline(in, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            const size_t sp = line.find_last_of(' ');
            if (sp == std::string::npos || sp == 0) continue;
            const int v = std::atoi(line.c_str() + sp + 1);
            if (v >= 1 && v <= 5) fRatings.emplace_back(line.substr(0, sp), v);
        }
    }
    void saveRatings()
    {
        const std::string dir = userPresetDir();
        if (dir.empty()) return;
        makeDirs(dir);
        std::ofstream out(ratingFile());
        for (const auto& r : fRatings) out << r.first << " " << r.second << "\n";
        if (!out) fLibMsg = "Could not write " + ratingFile();
    }
    void setRatingKey(const std::string& k, int v) // v 0 clears
    {
        fRatings.erase(std::remove_if(fRatings.begin(), fRatings.end(), [&](const auto& r) { return r.first == k; }), fRatings.end());
        if (v > 0) fRatings.emplace_back(k, v);
        saveRatings();
    }
    void setRating(int idx, int v) // clicking the current rating again clears it
    {
        if (idx < 0 || idx >= int(fPresets.size())) return;
        const PresetEntry& e = fPresets[size_t(idx)];
        setRatingKey(presetKey(e), ratingOf(e) == v ? 0 : v);
    }
    // categories.txt: "#all" then the full list (older files: the user's own, after the plugin's);
    // tags.txt: the full tag list; labelmap.txt: "cat|tag <TAB> old <TAB> new" renames / deletions
    // applied to the factory presets (user preset files are rewritten instead)
    std::string libFile(const char* name) const { return maquina::libFile(voiceDef(), name); }
    // the library lists, read the same way the plugin's MIDI program map reads them (ProgramMap.hpp)
    void loadUserCats()
    {
        const maquina::PresetLibrary lib = maquina::loadLibrary(voiceDef());
        fCats = lib.cats;
        fTagList = lib.tags;
        fLabelMap = lib.labelMap;
    }
    bool saveUserCats()
    {
        const std::string dir = userPresetDir();
        if (dir.empty()) return false;
        makeDirs(dir);
        std::ofstream out(catFile());
        out << "#all\n";
        for (const auto& c : fCats) out << c << "\n";
        std::ofstream tout(libFile("tags.txt"));
        tout << "#all\n";
        for (const auto& t : fTagList) tout << t << "\n";
        std::ofstream mout(libFile("labelmap.txt"));
        for (const auto& m : fLabelMap) mout << m.kind << "\t" << m.from << "\t" << m.to << "\n";
        return bool(out) && bool(tout) && bool(mout);
    }
    // a factory preset's category / tag after the user's renames and deletions ("" = tag deleted)
    std::string mapLabel(const char* kind, std::string v) const { return maquina::mapLabel(fLabelMap, kind, std::move(v)); }
    void addLabelMap(const std::string& kind, const std::string& from, const std::string& to)
    {
        fLabelMap.erase(std::remove_if(fLabelMap.begin(), fLabelMap.end(),
                                       [&](const LabelMap& m) { return m.kind == kind && m.from == from; }), fLabelMap.end());
        if (from != to) fLabelMap.push_back({ kind, from, to });
    }
    // rewrites every user preset file whose category / tags change; returns how many
    int rewriteUserPresets(const std::function<bool(std::string&, std::vector<std::string>&)>& change)
    {
        int n = 0;
        for (const PresetEntry& e : fPresets) {
            if (!e.user || e.path.empty()) continue;
            std::string cat = e.category;
            std::vector<std::string> tags = e.tags;
            if (!change(cat, tags)) continue;
            const std::string t = withHeader(readFile(e.path), e.name, cat, tags);
            std::ofstream out(e.path);
            out << t;
            n += bool(out);
        }
        return n;
    }
    static std::string trimmed(std::string n)
    {
        while (!n.empty() && n.back() == ' ') n.pop_back();
        while (!n.empty() && n.front() == ' ') n.erase(0, 1);
        return n;
    }
    void commitCatInput()
    {
        const std::string n = trimmed(fCatName);
        const int idx = fCatEditIdx;
        fCatInput = false;
        if (n.empty() || (idx >= 0 && n == fCats[size_t(idx)])) { repaint(); return; }
        bool clash = lower(n) == "all" || lower(n) == "user" || lower(n) == "rated";
        for (int i = 0; i < numCats(); ++i) clash |= i != idx && lower(n) == lower(saveCatName(i));
        if (clash) { fLibMsg = "\"" + n + "\" exists already."; repaint(); return; }
        if (idx < 0) {
            fCats.push_back(n);
            fBrowseCat = numCats(); // the new one
            fCatScroll = numCats() + 3; // scrolled to the end (clamped when drawn)
        } else { // rename
            const std::string old = fCats[size_t(idx)];
            fCats[size_t(idx)] = n;
            for (auto& m : fLabelMap) if (m.kind == "cat" && m.to == old) m.to = n;
            addLabelMap("cat", old, n);
            rewriteUserPresets([&](std::string& c, std::vector<std::string>&) { if (c != old) return false; c = n; return true; });
            fLibMsg = "Category \"" + old + "\" is now \"" + n + "\".";
        }
        if (!saveUserCats()) fLibMsg = "Could not write " + catFile();
        loadPresetList();
        repaint();
    }
    void commitTagInput()
    {
        std::string n = trimmed(fTagName);
        for (auto& c : n) if (c == ',' ) c = ' '; // tags are comma separated in the files
        n = trimmed(n);
        const int idx = fTagEditIdx;
        fTagInput = false;
        if (n.empty() || (idx >= 0 && n == fTagList[size_t(idx)])) { repaint(); return; }
        for (int t = 0; t < numTags(); ++t)
            if (t != idx && lower(n) == lower(fTagList[size_t(t)])) { fLibMsg = "Tag \"" + n + "\" exists already."; repaint(); return; }
        if (idx < 0) {
            if (numTags() >= 32) { fLibMsg = "32 tags at most."; repaint(); return; }
            fTagList.push_back(n);
        } else {
            const std::string old = fTagList[size_t(idx)];
            fTagList[size_t(idx)] = n;
            for (auto& m : fLabelMap) if (m.kind == "tag" && m.to == old) m.to = n;
            addLabelMap("tag", old, n);
            rewriteUserPresets([&](std::string&, std::vector<std::string>& tg) {
                auto it = std::find(tg.begin(), tg.end(), old);
                if (it == tg.end()) return false;
                *it = n;
                return true;
            });
            fLibMsg = "Tag \"" + old + "\" is now \"" + n + "\".";
        }
        if (!saveUserCats()) fLibMsg = "Could not write " + libFile("tags.txt");
        loadPresetList();
        repaint();
    }
    void deleteTag(int idx)
    {
        if (idx < 0 || idx >= numTags()) return;
        const std::string old = fTagList[size_t(idx)];
        fTagList.erase(fTagList.begin() + idx);
        for (auto& m : fLabelMap) if (m.kind == "tag" && m.to == old) m.to.clear();
        addLabelMap("tag", old, "");
        const int n = rewriteUserPresets([&](std::string&, std::vector<std::string>& tg) {
            auto it = std::find(tg.begin(), tg.end(), old);
            if (it == tg.end()) return false;
            tg.erase(it);
            return true;
        });
        fTagDelArm = -1;
        auto dropBit = [idx](uint32_t m) { return (m & ((1u << idx) - 1)) | ((m >> (idx + 1)) << idx); };
        fTagMask = dropBit(fTagMask);
        fSaveTags = dropBit(fSaveTags);
        saveUserCats();
        fLibMsg = "Tag \"" + old + "\" deleted" + (n ? ", removed from " + std::to_string(n) + " of your presets." : ".");
        loadPresetList();
        repaint();
    }
    static std::string lower(std::string t)
    {
        for (auto& c : t) c = char(std::tolower(uint8_t(c)));
        return t;
    }
    // the preset file's name / category / tags lines replaced, its values kept
    static std::string withHeader(const std::string& text, const std::string& name, const std::string& cat,
                                  const std::vector<std::string>& tags)
    {
        std::stringstream in(text);
        std::string out, line;
        while (std::getline(in, line)) {
            std::string key = line.substr(0, line.find('='));
            while (!key.empty() && key.back() == ' ') key.pop_back();
            if (line.find('=') != std::string::npos && key == "name") line = "name = " + name;
            else if (line.find('=') != std::string::npos && key == "category") line = "category = " + cat;
            else if (line.find('=') != std::string::npos && key == "tags") line = "tags = " + maquina::joinTags(tags);
            out += line + "\n";
        }
        return out;
    }
    static std::string readFile(const std::string& path)
    {
        std::ifstream in(path);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }
    void deleteCat(int ci) // any category; its presets move to User
    {
        if (ci < 0 || ci >= numCats()) return;
        const std::string name = fCats[size_t(ci)];
        fCats.erase(fCats.begin() + ci);
        if (fSaveCat == ci) fSaveCat = numCats(); // User
        else if (fSaveCat > ci) --fSaveCat;
        for (auto& m : fLabelMap) if (m.kind == "cat" && m.to == name) m.to = "User";
        addLabelMap("cat", name, "User");
        const int moved = rewriteUserPresets([&](std::string& c, std::vector<std::string>&) {
            if (c != name) return false;
            c = "User";
            return true;
        });
        saveUserCats();
        fCatDelArm = -1;
        fBrowseCat = 0;
        fLibMsg = "Category \"" + name + "\" deleted" + (moved ? ", " + std::to_string(moved) + " of your presets now under User." : ".");
        loadPresetList();
        repaint();
    }
    void deletePreset(int idx)
    {
        if (idx < 0 || idx >= int(fPresets.size())) return;
        const PresetEntry e = fPresets[size_t(idx)];
        if (!e.user) {
            if (!hideFactory(e.name)) { fLibMsg = "Could not write " + hiddenFile(); repaint(); return; }
        } else if (std::remove(e.path.c_str()) != 0) { fLibMsg = "Could not delete " + e.path; repaint(); return; }
        if (ratingOf(e)) setRatingKey(presetKey(e), 0);
        fDelArm = -1;
        fLibMsg = e.user ? "Deleted \"" + e.name + "\"." : "Hid factory preset \"" + e.name + "\" (RESTORE brings it back).";
        const bool loaded = idx == fPreset;
        loadPresetList();
        if (loaded) { fPreset = -1; fPresetDirty = true; savePresetState(); }
        repaint();
    }
    static std::string slugOf(const std::string& name)
    {
        std::string slug;
        for (char c : name) slug += std::isalnum(uint8_t(c)) ? char(std::tolower(c)) : '-';
        if (slug.find_first_not_of('-') == std::string::npos) slug = "preset";
        return slug;
    }
    // EDIT: the save dialog for an existing user preset (its name, category, tags)
    void openEditDialog(int idx)
    {
        if (idx < 0 || idx >= int(fPresets.size())) return;
        closeSaveDialog();
        const PresetEntry& e = fPresets[size_t(idx)];
        fSaveDlg = true;
        fDlgScroll = 0.f;
        fEditIdx = idx;
        fSaveMsg.clear();
        fSaveError = false;
        fSaveName = e.name;
        fSaveCat = numCats();
        for (int i = 0; i < numCats(); ++i)
            if (e.category == saveCatName(i)) fSaveCat = i;
        fSaveTags = 0;
        for (int t = 0; t < numTags(); ++t)
            if (std::find(e.tags.begin(), e.tags.end(), fTagList[size_t(t)]) != e.tags.end()) fSaveTags |= 1u << t;
        repaint();
    }
    void doEdit()
    {
        const PresetEntry e = fPresets[size_t(fEditIdx)];
        std::string name = fSaveName;
        while (!name.empty() && name.back() == ' ') name.pop_back();
        while (!name.empty() && name.front() == ' ') name.erase(0, 1);
        fSaveError = true;
        if (name.empty()) { fSaveMsg = "Please enter a name."; repaint(); return; }
        for (size_t k = 0; k < fPresets.size(); ++k)
            if (const auto& o = fPresets[k]; int(k) != fEditIdx && o.name == name) {
                fSaveMsg = o.user ? "Another preset has that name." : "A factory preset has that name - choose another.";
                repaint();
                return;
            }
        std::vector<std::string> tags;
        for (int t = 0; t < numTags(); ++t)
            if ((fSaveTags >> t) & 1u) tags.push_back(fTagList[size_t(t)]);
        std::string text, path = e.path;
        if (e.user) text = withHeader(readFile(e.path), name, saveCatName(fSaveCat), tags);
        else { // a factory preset: becomes a user preset, the original is hidden
            std::vector<float> v = fValues;
            maquina::applyPreset(voiceDef(), e.values.data(), uint32_t(e.values.size()), v.data());
            text = maquina::writePreset(voiceDef(), name, saveCatName(fSaveCat), tags, v.data());
        }
        if (name != e.name || !e.user) { // renamed: the file follows the name
            const std::string dir = e.user ? e.path.substr(0, e.path.find_last_of('/')) : userPresetDir();
            if (dir.empty()) { fSaveMsg = "No config folder (HOME not set)."; repaint(); return; }
            makeDirs(dir);
            const std::string base = dir + "/" + slugOf(name);
            path = base + maquina::kPresetExt;
            for (int n = 2; n < 100 && path != e.path; ++n) {
                std::ifstream in(path);
                if (!in) break;
                path = base + "-" + std::to_string(n) + maquina::kPresetExt;
            }
        }
        std::ofstream out(path);
        out << text;
        if (!out) { fSaveMsg = "Could not write " + path; repaint(); return; }
        out.close();
        if (!e.user) hideFactory(e.name);
        if (path != e.path) {
            if (e.user) std::remove(e.path.c_str());
            PresetEntry moved = e;
            moved.user = true;
            moved.path = path;
            if (const int r = ratingOf(e)) { setRatingKey(presetKey(e), 0); setRatingKey(presetKey(moved), r); }
        }
        if (fPresetName == e.name) { fPresetName = name; savePresetState(); }
        fSaveError = false;
        fSaveMsg.clear();
        fSaveDlg = false;
        fEditIdx = -1;
        fLibMsg = "Saved \"" + name + "\".";
        loadPresetList();
        repaint();
    }

    void doSave()
    {
        if (fEditIdx >= 0) { doEdit(); return; }
        std::string name = fSaveName;
        while (!name.empty() && name.back() == ' ') name.pop_back();
        while (!name.empty() && name.front() == ' ') name.erase(0, 1);
        fSaveError = true;
        if (name.empty()) { fSaveMsg = "Please enter a name."; repaint(); return; }
        for (const auto& e : fPresets)
            if (e.name == name && !e.user) { fSaveMsg = "A factory preset has that name - choose another."; repaint(); return; }
        const std::string dir = userPresetDir();
        if (dir.empty()) { fSaveMsg = "No config folder (HOME not set)."; repaint(); return; }
        std::string slug;
        for (char c : name) slug += std::isalnum(uint8_t(c)) ? char(std::tolower(c)) : '-';
        if (slug.find_first_not_of('-') == std::string::npos) slug = "preset";
        std::vector<std::string> tags;
        for (int t = 0; t < numTags(); ++t)
            if ((fSaveTags >> t) & 1u) tags.push_back(fTagList[size_t(t)]);
        makeDirs(dir);
#ifdef _WIN32
        const std::string path = dir + "\\" + slug + maquina::kPresetExt;
#else
        const std::string path = dir + "/" + slug + maquina::kPresetExt;
#endif
        // a different preset may own this file name: keep both
        std::string finalPath = path;
        for (int n = 2; n < 100; ++n) {
            std::ifstream in(finalPath);
            if (!in) break;
            std::stringstream ss; ss << in.rdbuf();
            if (maquina::parsePreset(voiceDef(), ss.str()).name == name) break;
            finalPath = path.substr(0, path.size() - maquina::kPresetExtLen) + "-" + std::to_string(n) + maquina::kPresetExt;
        }
        std::ofstream out(finalPath);
        out << maquina::writePreset(voiceDef(), name, saveCatName(fSaveCat), tags,
                                   fValues.data());
        if (!out) { fSaveMsg = "Could not write " + finalPath; repaint(); return; }
        out.close();
        fSaveError = false;
        fSaveMsg.clear();
        fPresetName = name;
        fPresetDirty = false;
        loadPresetList();
        savePresetState();
        fSaveDlg = false;
        repaint();
    }

    bool dialogClick(float x, float y)
    {
        bool hit = false;
        fLibMsg.clear();
        dialogItems([&](int kind, int i, float bx, float by, float w, float h) {
            if (hit || x < bx || x >= bx + w || y < by || y >= by + h) return;
            hit = true;
            const bool keepCat = (kind == 1 && fCatInput && fCatEditIdx == i) || (kind == 5 && fCatInput && fCatEditIdx < 0);
            const bool keepTag = (kind == 2 && fTagInput && fTagEditIdx == i) || (kind == 6 && fTagInput && fTagEditIdx < 0);
            if (!keepCat) fCatInput = false;
            if (!keepTag) fTagInput = false;
            if (kind != 8) fCatDelArm = -1;
            if (kind != 9) fTagDelArm = -1;
            switch (kind) {
            case 1:
                if (keepCat) break;
                if (fDlgEdit && i < numCats()) { fCatInput = true; fCatEditIdx = i; fCatName = saveCatName(i); }
                else fSaveCat = i;
                break;
            case 2:
                if (keepTag) break;
                if (fDlgEdit) { fTagInput = true; fTagEditIdx = i; fTagName = fTagList[size_t(i)]; }
                else fSaveTags ^= 1u << i;
                break;
            case 3: doSave(); return;
            case 4: closeSaveDialog(); break;
            case 5: if (!keepCat) { fCatInput = true; fCatEditIdx = -1; fCatName.clear(); } break;
            case 6: if (!keepTag) { fTagInput = true; fTagEditIdx = -1; fTagName.clear(); } break;
            case 7: fDlgEdit = !fDlgEdit; break;
            case 8:
                if (fCatDelArm == i) deleteCat(i);
                else fCatDelArm = i;
                break;
            case 9:
                if (fTagDelArm == i) deleteTag(i);
                else fTagDelArm = i;
                break;
            }
        });
        if (!hit) { fCatInput = fTagInput = false; fCatDelArm = fTagDelArm = -1; }
        fSaveMsg = fLibMsg;
        fSaveError = false;
        repaint();
        return true;
    }
    void closeSaveDialog()
    {
        fSaveDlg = false;
        fEditIdx = -1;
        fDlgEdit = fCatInput = fTagInput = false;
        fCatDelArm = fTagDelArm = -1;
    }
    void dialogHover(float x, float y)
    {
        int kind = -1, idx = -1;
        dialogItems([&](int k, int i, float bx, float by, float w, float h) {
            if (kind < 0 && (k == 8 || k == 9) && x >= bx && x < bx + w && y >= by && y < by + h) { kind = k; idx = i; }
        });
        if (kind != fDlgHoverKind || idx != fDlgHover) { fDlgHoverKind = kind; fDlgHover = idx; repaint(); }
    }

    // ---- keyboard (save name, browser search)
    static void popUtf8(std::string& s)
    {
        while (!s.empty() && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();
        if (!s.empty()) s.pop_back();
    }
    static std::string utf8(uint cp)
    {
        std::string o;
        if (cp < 0x80) o += char(cp);
        else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
        return o;
    }
    std::string* textTarget()
    {
        return fSaveDlg ? (fCatInput ? &fCatName : fTagInput ? &fTagName : &fSaveName) : (fBrowser && fCatInput) ? &fCatName : (fBrowser && fTagInput) ? &fTagName : (fBrowser && fSearchFocus) ? &fSearch : nullptr;
    }

    // Text entry works from key presses alone (hosts/desktops without an X
    // input method send no character events); a character event, when one
    // follows, replaces the guess (shifted symbols, other keyboard layouts).
    bool typeKey(const KeyboardEvent& ev)
    {
        std::string* t = textTarget();
        if (!t || (ev.mod & (kModifierControl | kModifierAlt | kModifierSuper))) return false;
        uint cp = ev.key;
        if (cp < 32 || cp == 127 || cp == '=' || cp >= 0xE000) return false;
        if ((ev.mod & kModifierShift) && cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';
        if (t->size() >= 40) return true;
        const std::string add = utf8(cp);
        *t += add;
        fTypedKeycode = ev.keycode;
        fTypedLen = add.size();
        fSaveMsg.clear();
        repaint();
        return true;
    }

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (!ev.press || !(fSaveDlg || (fBrowser))) return false;
        if (ev.key == kKeyEscape) {
            if (fSaveDlg && (fCatInput || fTagInput)) fCatInput = fTagInput = false;
            else if (fSaveDlg) closeSaveDialog();
            else if (fCatInput) fCatInput = false;
            else if (fTagInput) fTagInput = false;
            else if (fTagEdit) fTagEdit = false;
            else if (fSearchFocus) fSearchFocus = false;
            else fBrowser = false;
            repaint();
            return true;
        }
        if (fSaveDlg) {
            std::string* t = textTarget();
            if (ev.key == kKeyBackspace) { popUtf8(*t); fTypedLen = 0; fSaveMsg.clear(); repaint(); return true; }
            if (ev.key == kKeyEnter) {
                fLibMsg.clear();
                if (fCatInput) {
                    const bool adding = fCatEditIdx < 0;
                    commitCatInput();
                    if (adding && fLibMsg.empty()) fSaveCat = numCats() - 1;
                } else if (fTagInput) {
                    const bool adding = fTagEditIdx < 0;
                    const int before = numTags();
                    commitTagInput();
                    if (adding && numTags() > before) fSaveTags |= 1u << (numTags() - 1);
                } else { doSave(); return true; }
                fSaveMsg = fLibMsg;
                fSaveError = false;
                repaint();
                return true;
            }
            typeKey(ev);
            return true;
        }
        if (fCatInput) {
            if (ev.key == kKeyBackspace) { popUtf8(fCatName); fTypedLen = 0; repaint(); return true; }
            if (ev.key == kKeyEnter) { commitCatInput(); return true; }
            typeKey(ev);
            return true;
        }
        if (fTagInput) {
            if (ev.key == kKeyBackspace) { popUtf8(fTagName); fTypedLen = 0; repaint(); return true; }
            if (ev.key == kKeyEnter) { commitTagInput(); return true; }
            typeKey(ev);
            return true;
        }
        if (fSearchFocus) {
            if (ev.key == kKeyBackspace) { popUtf8(fSearch); fTypedLen = 0; repaint(); return true; }
            if (ev.key == kKeyEnter) { fSearchFocus = false; repaint(); return true; }
            typeKey(ev);
            return true;
        }
        return false;
    }
    bool onCharacterInput(const CharacterInputEvent& ev) override
    {
        std::string* target = textTarget();
        if (!target) return false;
        if (fTypedLen && ev.keycode == fTypedKeycode && target->size() >= fTypedLen) // replace the guess
            target->resize(target->size() - fTypedLen);
        fTypedLen = 0;
        if (ev.character >= 32 && ev.character != 127 && ev.character != '=' && target->size() < 40)
            *target += ev.string;
        fSaveMsg.clear();
        repaint();
        return true;
    }



    void selectBox(const Ctl& c, float& bx, float& by, float& bw, float& bh) const
    {
        if (c.size > 0) { bx = c.ax - c.bw / 2; bw = c.bw; by = c.ay - c.bh / 2; bh = c.bh; return; }
        bx = c.x + 2; bw = c.w - 4; by = c.y + 18; bh = 22;
    }



    // ---- Maquina LA-50: the PG-1000 field
    int la50Param(const La50Slot& sl) const
    {
        if (!sl.field[0] && !sl.field[1]) return sl.param[6]; // KEY MODE, SPLIT: patch only, always
        return fLaMode == 0 ? sl.param[fLaPartial] : fLaMode == 1 ? sl.param[4 + fLaTone] : sl.param[6];
    }
    int la50MuteParam() const { return findParam(fLaTone ? "l_partial_mute" : "u_partial_mute"); }


    // one LCD line, cut with an ellipsis to fit w
    void lcdText(float x, float y, float w, std::string s)
    {
        if (textWidth(s.c_str()) > w) {
            while (!s.empty() && textWidth((s + "\xe2\x80\xa6").c_str()) > w) s.pop_back();
            while (!s.empty() && (s.back() & 0xc0) == 0x80) s.pop_back(); // not inside a UTF-8 character
            if (!s.empty() && (s.back() & 0x80)) s.pop_back();
            s += "\xe2\x80\xa6";
        }
        text(x, y, s.c_str(), nullptr);
    }

    // the PCM wave of the selected partial (in COMMON / PATCH: the selected tone's partial)
    int la50PcmPart() const { return fLaMode == 0 ? fLaPartial : fLaTone * 2 + (fLaPartial & 1); }
    int la50PcmParam() const
    {
        static const char* const kSym[4] = { "u_p1_wg_pcm_wave", "u_p2_wg_pcm_wave", "l_p1_wg_pcm_wave", "l_p2_wg_pcm_wave" };
        return findParam(kSym[la50PcmPart()]);
    }

    // envelope shapes: the selected partial's TVF and TVA, its tone's pitch envelope; each
    // point has a handle: drag sideways for its segment's time, up / down for its level
    struct EnvHandle { float x, y; int tParam, lParam; };
    struct EnvGeo {
        Box b;
        float yTop = 0, yBot = 0;
        bool centre = false;
        std::vector<EnvHandle> pts; // the curve's points in order (the first: the start)
        int susAfter = -1;          // the sustain follows this point (index into pts)
        float susW = 0;             // the sustain's width
        std::string title;
    };
    EnvGeo la50EnvGeo(int e) const // 0 TVF, 1 TVA, 2 P-ENV
    {
        const La50Panel& P = layout().la50;
        static const char* const kPart[4] = { "u_p1_", "u_p2_", "l_p1_", "l_p2_" };
        static const char* const kPartName[4] = { "U1", "U2", "L1", "L2" };
        const int part = fLaMode == 0 ? fLaPartial : fLaTone * 2 + (fLaPartial & 1);
        EnvGeo g;
        g.b = P.env[e];
        const float x0 = g.b.x + 8, x1 = g.b.x + g.b.w - 8;
        g.yTop = g.b.y + 18;
        g.yBot = g.b.y + g.b.h - 6;
        std::vector<int> tP, lP;
        int startL = -1;
        if (e < 2) {
            const std::string pre = std::string(kPart[part]) + (e ? "tva_" : "tvf_");
            for (const char* t : { "t1", "t2", "t3", "t4", "t5" }) tP.push_back(findParam((pre + t).c_str()));
            for (const char* l : { "l1", "l2", "l3", "sus", "end" }) lP.push_back(findParam((pre + l).c_str()));
            g.susAfter = 4;
            g.title = std::string(e ? "TVA ENV  " : "TVF ENV  ") + kPartName[part];
        } else {
            const std::string pre = fLaTone ? "l_penv_" : "u_penv_";
            for (const char* t : { "t1", "t2", "t3", "t4" }) tP.push_back(findParam((pre + t).c_str()));
            for (const char* l : { "l1", "l2", "sus", "end" }) lP.push_back(findParam((pre + l).c_str()));
            startL = findParam((pre + "l0").c_str());
            g.susAfter = 3;
            g.centre = true;
            g.title = std::string("PITCH ENV  ") + (fLaTone ? "LOWER" : "UPPER");
        }
        auto frac = [&](int prm) {
            if (prm < 0) return 0.f;
            const float lo = minOf(uint32_t(prm)), hi = maxOf(uint32_t(prm));
            return hi > lo ? (fValues[uint32_t(prm)] - lo) / (hi - lo) : 0.f;
        };
        auto ly = [&](float f) { return g.yBot - (g.yBot - g.yTop) * std::clamp(f, 0.f, 1.f); };
        // segment widths: exponential in the time value; the sustain a fixed share
        std::vector<float> w;
        float total = 0;
        for (int t : tP) {
            w.push_back(std::pow(2.f, frac(t) * 100.f / 14.f));
            total += w.back();
        }
        const float sus = 0.16f, span = (x1 - x0) * (1 - sus);
        g.susW = (x1 - x0) * sus;
        float x = x0;
        g.pts.push_back({ x, startL >= 0 ? ly(frac(startL)) : g.yBot, -1, startL });
        for (size_t k = 0; k < tP.size(); ++k) {
            x += span * w[k] / total;
            g.pts.push_back({ x, ly(frac(lP[k])), tP[k], lP[k] });
            if (int(k) + 1 == g.susAfter) x += (x1 - x0) * sus;
        }
        return g;
    }
    void drawGraph(const Graph& g)
    {
        if (isDisplayGraph(g.kind)) { drawStringsDisplay(g); return; }
        if (g.kind == GraphKind::Draw) drawDrawGraphGr(g);
        else if (g.kind == GraphKind::Chop) drawChopGraphGr(g);
        else drawGraphLxr(g);
    }
    // ---- Maquina Strings' black displays
    // the wave layer's colour (WAVE, FILTER), the strings' (STRINGS)
    static constexpr Rgb kStringsAmber { 0xf0, 0xa0, 0x30 }, kWaveCyan { 0x3f, 0xc1, 0xc9 };
    void drawStringsDisplay(const Graph& g)
    {
        namespace su = maquina::strings;
        beginPath();
        roundedRect(g.x, g.y, g.w, g.h, 4);
        fillColor(col({ 0x14, 0x14, 0x14 }));
        fill();
        save();
        scissor(g.x + 1, g.y + 1, g.w - 2, g.h - 2);
        lineJoin(ROUND);
        lineCap(ROUND);
        auto val = [&](int k) { return g.p[k] >= 0 ? fValues[uint32_t(g.p[k])] : 0.f; };
        if (g.kind == GraphKind::WaveTerrain) {
            // a stand-in for the bank's 8 x 8 waves (the engine brings Plaits' tables): rows of
            // waves receding up and to the right; MORPH Y picks the row drawn in cyan, POS X and
            // the bank shape the waves
            const int bank = int(val(0)), rows = 7;
            const float px = val(1) / 100.f, py = val(2) / 100.f;
            const int front = std::clamp(int(std::lround(py * float(rows - 1))), 0, rows - 1);
            const float sx = g.w / 236.f, sy = g.h / 112.f;
            auto wave = [&](float t, float m) {
                const float saw = 2.f * (t - std::floor(t + 0.5f));
                const float sine = std::sin(2.f * float(M_PI) * t);
                const float fold = std::sin(2.f * float(M_PI) * t +
                                            (1.2f + 0.6f * float(bank)) * m * (0.4f + 1.6f * px) *
                                                std::sin(float(2 + bank) * float(M_PI) * t));
                return (1.f - m) * sine + m * (0.5f * saw + 0.5f * fold);
            };
            for (int j = rows - 1; j >= 0; --j) {
                const float m = float(j) / float(rows - 1), ox = g.x + (12 + j * 13) * sx, oy = g.y + (40 + j * 9) * sy;
                const bool lit = j == front;
                beginPath();
                for (int i = 0; i <= 60; ++i) {
                    const float t = float(i) / 60.f, x = ox + t * 132 * sx, y = oy - wave(t, m) * (lit ? 24 : 16) * sy;
                    if (i == 0) moveTo(x, y);
                    else lineTo(x, y);
                }
                strokeColor(col(lit ? kWaveCyan : Rgb { 0x4a, 0x55, 0x58 }));
                strokeWidth(lit ? 2.2f : 1.1f);
                stroke();
            }
        } else if (g.kind == GraphKind::BlendCurve) {
            // the strings (amber) and wave (cyan) levels over a note: from BLEND, moved by SHIFT
            // over TIME (shown over 1.5 x TIME)
            // (the engine's rule: SHIFT fades out over the fader's last 5 % at either end)
            const float b0 = val(0) / 100.f, reach = std::min(1.f, 20.f * std::min(b0, 1.f - b0));
            const float b1 = std::clamp(b0 + reach * val(1) / 100.f, 0.f, 1.f);
            const float T = su::logValue(su::kBlendTime, int(val(2))), span = 1.5f * T;
            for (int layer = 0; layer < 2; ++layer) {
                beginPath();
                for (int i = 0; i <= 40; ++i) {
                    const float t = float(i) / 40.f * span;
                    const float w = b0 + (b1 - b0) * (1.f - std::exp(-3.f * t / std::max(T, 1e-3f)));
                    const float lvl = layer ? w : 1.f - w;
                    const float x = g.x + 4 + float(i) / 40.f * (g.w - 8), y = g.y + g.h - 6 - lvl * (g.h - 12);
                    if (i == 0) moveTo(x, y);
                    else lineTo(x, y);
                }
                strokeColor(col(layer ? kWaveCyan : kStringsAmber));
                strokeWidth(1.8f);
                stroke();
            }
        } else { // FilterResp: |H| on a log axis 20 Hz .. 20 kHz
            const int mode = int(val(0));
            const float fc = su::logValue(su::kFilterCutoff, int(val(1))), reso = val(2) / 100.f;
            const float q = 0.5f + reso * reso * 9.5f, fb = std::min(0.97f, reso * 0.97f);
            const float top = 16.f, bottom = -30.f; // dB
            const float zero = g.y + 6 + (g.h - 12) * top / (top - bottom);
            beginPath(); // the 0 dB line
            rect(g.x + 4, zero, g.w - 8, 1);
            fillColor(col({ 0x2e, 0x2e, 0x2e }));
            fill();
            beginPath();
            const int N = 160;
            for (int i = 0; i <= N; ++i) {
                const float u = float(i) / float(N), f = 20.f * std::pow(1000.f, u);
                float db;
                if (mode == 3) { // comb: 1 / (1 - g e^-jwT), teeth at multiples of the frequency
                    const float ph = 2.f * float(M_PI) * f / fc;
                    const float re = 1.f - fb * std::cos(ph), im = fb * std::sin(ph);
                    db = -20.f * std::log10(std::sqrt(re * re + im * im)) - 6.f;
                } else { // 2-pole state variable: LP / BP / HP
                    const float w = f / fc, w2 = w * w;
                    const float den = std::sqrt((1 - w2) * (1 - w2) + (w / q) * (w / q));
                    const float numr = mode == 0 ? 1.f : mode == 2 ? w2 : w / q;
                    db = 20.f * std::log10(numr / den + 1e-6f);
                }
                db = std::clamp(db, bottom, top);
                const float x = g.x + 4 + u * (g.w - 8), y = g.y + 6 + (g.h - 12) * (top - db) / (top - bottom);
                if (i == 0) moveTo(x, y);
                else lineTo(x, y);
            }
            strokeColor(col(kWaveCyan));
            strokeWidth(1.8f);
            stroke();
        }
        restore();
    }

    // LA-50: an orange line in a dark window, the release mark dotted, small handles
    void drawEnvShape(const EnvGeo& g, bool hot)
    {
        drawGrWindow(*this, g.b.x, g.b.y, g.b.w, g.b.h, false);
        if (g.centre) {
            beginPath();
            rect(g.b.x + 4, (g.yTop + g.yBot) / 2, g.b.w - 8, 1);
            fillColor(col({ 0x3a, 0x3b, 0x3e }));
            fill();
        }
        lineJoin(ROUND);
        beginPath();
        moveTo(g.pts[0].x, g.pts[0].y);
        for (size_t k = 1; k < g.pts.size(); ++k) {
            lineTo(g.pts[k].x, g.pts[k].y);
            if (int(k) == g.susAfter) lineTo(g.pts[k].x + g.susW, g.pts[k].y);
        }
        strokeColor(col(kGrOrange, hot ? 255 : 120));
        strokeWidth(2);
        stroke();
        if (g.susAfter > 0) {
            const float rx = g.pts[size_t(g.susAfter)].x + g.susW;
            fillColor(col({ 0xd8, 0xd8, 0xd4 }, 150));
            for (float yy = g.yTop; yy < g.yBot; yy += 6) {
                beginPath();
                rect(rx, yy, 1, 3);
                fill();
            }
        }
        for (const EnvHandle& h : g.pts) {
            if (h.tParam < 0 && h.lParam < 0) continue;
            const bool on = fEnvDrag && (h.tParam == fEnvT && h.lParam == fEnvL);
            beginPath();
            circle(h.x, h.y, on ? 3.5f : 2.5f);
            fillColor(on ? col({ 0xff, 0xff, 0xff }) : col(kGrWindowText, hot ? 230 : 120));
            fill();
        }
        useFace(*this, "print");
        fontPx(*this, 9.5f);
        textLetterSpacing(0.4f);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        fillColor(col(hot ? theme().print : Rgb { 0x8d, 0x8f, 0x94 }));
        std::string t = g.title;
        for (char& ch : t) ch = char(std::toupper(ch));
        text(g.b.x + 6, g.b.y + 4, t.c_str(), nullptr);
        textLetterSpacing(0);
        useFace(*this, "mono");
    }

    // LA-50, graphene: the PATCH column, the slots' labels and sliders, the brackets
    void drawLa50New()
    {
        const Theme& T = theme();
        const La50Panel& P = layout().la50;
        static const char* const kPartialNames[4] = { "U1", "U2", "L1", "L2" };
        const Rgb dim { 0x8d, 0x8f, 0x94 };
        // LCD (amber)
        drawGrWindow(*this, P.lcd.x, P.lcd.y, P.lcd.w, P.lcd.h, false);
        {
            const char* modeName = fLaMode == 0 ? kPartialNames[fLaPartial] : fLaMode == 1 ? (fLaTone ? "LOWER COM" : "UPPER COM")
                                                                                           : "PATCH";
            std::string name = fPresetName, bank;
            const size_t paren = name.find(" (");
            if (paren != std::string::npos && name.back() == ')') {
                bank = name.substr(paren + 2, name.size() - paren - 3);
                name.resize(paren);
            }
            if (fPresetDirty) name += " *";
            useFace(*this, "mono-sb");
            fontPx(*this, 13);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(kGrWindowText));
            const float lw = P.lcd.w - 16;
            lcdText(P.lcd.x + 8, P.lcd.y + 13, lw, name);
            useFace(*this, "mono");
            fontPx(*this, 10.5f);
            std::string line = !fLaMsg.empty() ? fLaMsg : std::string("EDIT ") + modeName;
            if (fLaMsg.empty() && fLaLast >= 0) {
                char v[48];
                valueText(uint32_t(fLaLast), v, sizeof v);
                line += std::string("  ") + paramAt(voiceDef(), uint32_t(fLaLast)).name + " " + v;
            } else if (fLaMsg.empty() && !bank.empty()) {
                line = bank + " \xc2\xb7 " + line;
            }
            lcdText(P.lcd.x + 8, P.lcd.y + 38, lw, line);
        }
        auto caption = [&](const Box& b, const char* t) {
            useFace(*this, "print");
            fontPx(*this, 10);
            textLetterSpacing(0.3f);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(P.lcd.x, b.y - 11 - 6 - 12, t, nullptr);
            textLetterSpacing(0);
        };
        auto button = [&](const Box& b, const char* name, bool on) {
            drawGrLedButton(*this, b.x + b.w / 2, b.y + b.h / 2, on, false);
            useFace(*this, "print");
            fontPx(*this, 9.5f);
            textLetterSpacing(9.5f * 0.06f);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(b.x + b.w / 2, b.y + b.h + 10, name, nullptr);
            textLetterSpacing(0);
        };
        caption(P.patch, "Patch");
        button(P.patch, "PATCH", fLaMode == 2);
        caption(P.common[0], "Common select");
        button(P.common[0], "UPPER", fLaMode == 1 && fLaTone == 0);
        button(P.common[1], "LOWER", fLaMode == 1 && fLaTone == 1);
        caption(P.partial[0], "Partial select");
        for (int k = 0; k < 4; ++k) button(P.partial[k], kPartialNames[k], fLaMode == 0 && fLaPartial == k);
        const int mp = la50MuteParam(), mute = mp >= 0 ? intOf(mp) : 3;
        caption(P.mute[0], fLaTone ? "Lower partials on" : "Upper partials on");
        button(P.mute[0], "P1", (mute & 1) != 0);
        button(P.mute[1], "P2", (mute & 2) != 0);
        useFace(*this, "mono");
        drawChromeButton(*this, P.init.x, P.init.y, P.init.w, P.init.h, "INIT", false);
        drawChromeButton(*this, P.import.x, P.import.y, P.import.w, P.import.h, "IMPORT .SYX", false);
        drawLa50Envs();
        // PCM wave: [‹] "N name ▾" [›], its caption under it
        if (const int p = la50PcmParam(); p >= 0) {
            static const char* const kPartName[4] = { "U1", "U2", "L1", "L2" };
            useFace(*this, "mono");
            drawChromeButton(*this, P.pcmPrev.x, P.pcmPrev.y, P.pcmPrev.w, P.pcmPrev.h, "\xe2\x80\xb9", false);
            drawChromeButton(*this, P.pcmNext.x, P.pcmNext.y, P.pcmNext.w, P.pcmNext.h, "\xe2\x80\xba", false);
            const Box& n = P.pcmName;
            drawGrWindow(*this, n.x, n.y, n.w, n.h, fPopup == p);
            const VoiceParam& vp = paramAt(voiceDef(), uint32_t(p));
            const int v = intOf(p);
            char buf[64];
            std::snprintf(buf, sizeof buf, "%d %s", v + 1, vp.labels && v >= 0 && v < vp.numLabels ? vp.labels[v] : "");
            useFace(*this, "mono");
            fontPx(*this, 12);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(kGrWindowText));
            scissor(n.x + 4, n.y, n.w - 8, n.h);
            text(n.x + n.w / 2 - 6, n.y + n.h / 2 + 1, buf, nullptr);
            resetScissor();
            { // ▾ (not in the mono face)
                const float ax = n.x + n.w / 2 - 6 + textWidth(buf) / 2 + 10, ay = n.y + n.h / 2;
                beginPath();
                moveTo(ax - 4, ay - 2); lineTo(ax + 4, ay - 2); lineTo(ax, ay + 3); closePath();
                fillColor(col(kGrWindowText));
                fill();
            }
            char cap[32];
            std::snprintf(cap, sizeof cap, "PCM WAVE %s", kPartName[la50PcmPart()]);
            useFace(*this, "print");
            fontPx(*this, 10);
            textLetterSpacing(0.6f);
            fillColor(col(T.print));
            text(n.x + n.w / 2, n.y + n.h + 14, cap, nullptr);
            textLetterSpacing(0);
        }
        if (P.gainBox.w > 0) { // OUTPUT over the gain knob
            useFace(*this, "print-xb");
            fontPx(*this, 10.5f);
            textLetterSpacing(10.5f * 0.08f);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(T.print));
            text(P.gainBox.x + P.gainBox.w / 2, P.gainBox.y + 22, "OUTPUT", nullptr);
            textLetterSpacing(0);
        }
        // brackets: ── PITCH MOD ──
        for (const La50Group& g : P.groups) {
            const bool on = g.kind == 1 ? fLaMode == 1 : fLaMode == 2;
            useFace(*this, "print-xb");
            fontPx(*this, 9.5f);
            textLetterSpacing(9.5f * 0.08f);
            const float tw = textWidth(g.title), cx = (g.x0 + g.x1) / 2;
            beginPath();
            rect(g.x0, g.y - 0.5f, std::max(0.f, cx - tw / 2 - 6 - g.x0), 1);
            rect(cx + tw / 2 + 6, g.y - 0.5f, std::max(0.f, g.x1 - (cx + tw / 2 + 6)), 1);
            fillColor(col(kGrOrange, on ? 255 : 170));
            fill();
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            text(cx, g.y, g.title, nullptr);
            textLetterSpacing(0);
        }
        // a label in a 42 px column: two lines when one does not fit (up from y, or down)
        auto colLabel = [&](const char* l, float cx, float y, bool up, Rgb c) {
            if (!l) return;
            useFace(*this, "print");
            fontPx(*this, 9);
            textLetterSpacing(9 * 0.04f);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(c));
            std::string s = l;
            const size_t sp = s.find(' ');
            if (textWidth(s.c_str()) > kLaColW - 2 && sp != std::string::npos) {
                const std::string a = s.substr(0, sp), b = s.substr(sp + 1);
                text(cx, up ? y - 10 : y, a.c_str(), nullptr);
                text(cx, up ? y : y + 10, b.c_str(), nullptr);
            } else {
                text(cx, y, s.c_str(), nullptr);
            }
            textLetterSpacing(0);
        };
        for (const La50Slot& sl : P.slots) {
            const float cx = sl.box.x + sl.box.w / 2, top = sl.box.y + 13, h = sl.box.h - 27;
            const int p = la50Param(sl);
            colLabel(sl.label[0], cx, top - 34, true, fLaMode == 0 || (!sl.field[0] && !sl.field[1]) ? T.print : dim);
            if (p >= 0) {
                char v[32];
                valueText(uint32_t(p), v, sizeof v);
                useFace(*this, "mono");
                fontPx(*this, 10.5f);
                textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
                fillColor(col(T.value));
                text(cx, top - 14, v, nullptr);
                drawGrSlider(*this, cx, top, h, valueFraction(uint32_t(p)), sl.green ? kGrGreen : kGrOrange, fDrag == p);
            } else { // nothing to edit in this mode: the empty slot
                beginPath();
                roundedRect(cx - 1, top, 5, h, 2.5f);
                fillColor(col({ 0x0b, 0x0b, 0x0c }, 140));
                fill();
            }
            float by = top + h + 12;
            if (sl.label[1]) { colLabel(sl.label[1], cx, by, false, fLaMode == 1 ? T.print : dim); by += 11; }
            const bool patchOnly = !sl.field[0] && !sl.field[1]; // KEY MODE, SPLIT: always edited
            if (sl.label[2]) colLabel(sl.label[2], cx, by, false, fLaMode == 2 || patchOnly ? T.print : dim);
        }
        useFace(*this, "mono");
    }

    void drawLa50Envs()
    {
        for (int e = 0; e < 3; ++e) drawEnvShape(la50EnvGeo(e), e < 2 ? fLaMode == 0 : fLaMode == 1);
    }
    // a press on an envelope graph: grab the nearest handle
    bool la50EnvPress(float x, float y)
    {
        const La50Panel& P = layout().la50;
        for (int e = 0; e < 3; ++e) {
            if (!P.env[e].hit(x, y)) continue;
            const EnvGeo g = la50EnvGeo(e);
            const EnvHandle* best = nullptr;
            float bd = 14.f * 14.f;
            for (const EnvHandle& h : g.pts) {
                if (h.tParam < 0 && h.lParam < 0) continue;
                const float d = (h.x - x) * (h.x - x) + (h.y - y) * (h.y - y);
                if (d < bd) { bd = d; best = &h; }
            }
            if (best) {
                fEnvDrag = true;
                fEnvT = best->tParam;
                fEnvL = best->lParam;
                fEnvX = x;
                fEnvY = y;
                fEnvT0 = fEnvT >= 0 ? fValues[uint32_t(fEnvT)] : 0;
                fEnvL0 = fEnvL >= 0 ? fValues[uint32_t(fEnvL)] : 0;
                fEnvH = g.yBot - g.yTop;
                fLaLast = fEnvL >= 0 ? fEnvL : fEnvT;
                fLaMsg.clear();
                if (fEnvT >= 0) editParameter(uint32_t(fEnvT), true);
                if (fEnvL >= 0) editParameter(uint32_t(fEnvL), true);
                repaint();
            }
            return true;
        }
        return false;
    }
    void la50EnvMotion(float x, float y)
    {
        if (fEnvT >= 0) { // sideways: the time (the whole range over ~200 px)
            const float range = maxOf(uint32_t(fEnvT)) - minOf(uint32_t(fEnvT));
            setEnvValue(fEnvT, fEnvT0 + (x - fEnvX) * range / 200.f);
        }
        if (fEnvL >= 0) { // up / down: the level (the graph's height = the whole range)
            const float range = maxOf(uint32_t(fEnvL)) - minOf(uint32_t(fEnvL));
            setEnvValue(fEnvL, fEnvL0 + (fEnvY - y) / std::max(fEnvH, 1.f) * range);
            fLaLast = fEnvL;
        }
        repaint();
    }
    void setEnvValue(int prm, float v) // inside a gesture (begun at the press)
    {
        const uint32_t i = uint32_t(prm);
        v = std::clamp(float(std::lround(v)), minOf(i), maxOf(i));
        if (v == fValues[i]) return;
        endRun();
        if (maquina::isSoundParam(voiceDef(), i)) fPresetDirty = true;
        fValues[i] = v;
        setParameterValue(i, v);
    }
    void la50EnvRelease()
    {
        if (fEnvT >= 0) editParameter(uint32_t(fEnvT), false);
        if (fEnvL >= 0) editParameter(uint32_t(fEnvL), false);
        fEnvDrag = false;
        fEnvT = fEnvL = -1;
        repaint();
    }


    bool la50Click(float x, float y, bool dbl, uint time)
    {
        const La50Panel& P = layout().la50;
        (void)time;
        if (P.patch.hit(x, y)) { fLaMode = 2; fLaMsg.clear(); repaint(); return true; }
        for (int k = 0; k < 2; ++k)
            if (P.common[k].hit(x, y)) { fLaMode = 1; fLaTone = k; fLaMsg.clear(); repaint(); return true; }
        for (int k = 0; k < 4; ++k)
            if (P.partial[k].hit(x, y)) {
                fLaMode = 0;
                fLaPartial = k;
                fLaTone = k / 2;
                fLaMsg.clear();
                repaint();
                return true;
            }
        for (int k = 0; k < 2; ++k)
            if (P.mute[k].hit(x, y)) {
                const int mp = la50MuteParam();
                if (mp >= 0) setValue(uint32_t(mp), float(intOf(mp) ^ (1 << k)), true);
                return true;
            }
        if (P.init.hit(x, y)) { initPatch(); return true; }
        if (la50EnvPress(x, y)) return true;
        if (const int pw = la50PcmParam(); pw >= 0) { // the PCM wave: < previous, > next, the name: the list
            if (P.pcmPrev.hit(x, y) || P.pcmNext.hit(x, y)) {
                const float d = P.pcmNext.hit(x, y) ? 1.f : -1.f;
                setValue(uint32_t(pw), std::clamp(fValues[uint32_t(pw)] + d, 0.f, 99.f), true);
                fLaLast = pw;
                repaint();
                return true;
            }
            if (P.pcmName.hit(x, y)) {
                fPopup = pw;
                fPopupHover = -1;
                fPopupAX = P.pcmName.x + P.pcmName.w - 2 * kItemW;
                fPopupAY = P.pcmName.y + P.pcmName.h + 2;
                fLaLast = pw;
                repaint();
                return true;
            }
        }
        if (P.import.hit(x, y)) {
#if DISTRHO_UI_FILE_BROWSER
            FileBrowserOptions opts;
            opts.title = "Import D-50 patches (.syx)";
            openFileBrowser(opts);
#endif
            return true;
        }
        for (const La50Slot& sl : P.slots) {
            if (!sl.box.hit(x, y)) continue;
            const int p = la50Param(sl);
            if (p < 0) return true;
            fLaLast = p;
            fLaMsg.clear();
            if (dbl) { setValue(uint32_t(p), defOf(uint32_t(p)), true); return true; }
            fLaDragPixels = sl.box.h - 40;
            beginDrag(p, x, y, 1);
            repaint();
            return true;
        }
        return false;
    }

#if DISTRHO_UI_FILE_BROWSER && MAQUINA_LA50
    // IMPORT: every patch of a .syx file -> a user preset ("Imported")
    void uiFileBrowserSelected(const char* filename) override
    {
        if (!filename) return;
        std::ifstream in(filename, std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const la50::SysexResult r = la50::parseSysex(data.data(), data.size());
        std::string stem = filename;
        stem = stem.substr(stem.find_last_of("/\\") + 1);
        if (stem.size() > 4 && (stem.compare(stem.size() - 4, 4, ".syx") == 0 || stem.compare(stem.size() - 4, 4, ".SYX") == 0))
            stem.resize(stem.size() - 4);
        const std::string dir = userPresetDir();
        if (r.patches.empty() || dir.empty()) {
            fLaMsg = r.patches.empty() ? "no D-50 patches found" : "no preset folder";
            repaint();
            return;
        }
        makeDirs(dir);
        int written = 0;
        std::string lastName;
        for (const la50::SysexPatch& sp : r.patches) {
            std::vector<float> v(maquina::numAllParams(voiceDef()), 0.f);
            for (uint32_t i = 0; i < voiceDef().numParams; ++i) {
                const VoiceParam& p = voiceDef().params[i];
                const int b = p.fwPar < la50::kPatchBytes ? sp.data[p.fwPar] : 0;
                v[i] = float(p.kind == ParamKind::Int ? b + p.offset : b);
            }
            char num[8];
            std::snprintf(num, sizeof num, "%02d", sp.number);
            const std::string name = std::string(num) + " " + (sp.name.empty() ? "Patch" : sp.name) + " (" + stem + ")";
            std::string slug;
            for (char c : stem + "-" + num) slug += std::isalnum((unsigned char)c) ? char(std::tolower(c)) : '-';
            std::ofstream out(dir + "/" + slug + maquina::kPresetExt);
            out << maquina::writePreset(voiceDef(), name, "Imported", {}, v.data());
            if (out) { ++written; lastName = name; }
        }
        loadPresetList();
        fLaMsg = "imported " + std::to_string(written) + " patches";
        if (r.badChecksums) fLaMsg += " (" + std::to_string(r.badChecksums) + " bad)";
        if (written == 1)
            for (size_t i = 0; i < fPresets.size(); ++i)
                if (fPresets[i].name == lastName) loadPreset(int(i));
        repaint();
    }
#endif

    // ---- Maquina BL-101: the panel's sliders and slide switches
    // slider geometry: the slot from top to bottom (panel units)
    void sliderSlot(const Ctl& c, float& x, float& y0, float& y1) const
    {
        if (c.look == Ctl::GrSlider) { // the cap's centre travel
            x = c.ax;
            y0 = c.ay - c.bh / 2 + 6.5f;
            y1 = c.ay + c.bh / 2 - 6.5f;
            return;
        }
        x = c.x + c.w / 2;
        y0 = c.y + 24;
        y1 = c.y + c.h - 22;
    }


    // the position a click at y picks
    int switchPosAt(const Ctl& c, float y, float x = 0) const
    {
        if (c.look == Ctl::ErBat) return y < c.ay ? 0 : 1; // TRIG up, GATE down
        if (c.look == Ctl::BfSwitch) {
            if (c.n == 3) return 2 - std::clamp(int((y - (c.ay - c.bh / 2)) / (c.bh / 3)), 0, 2); // HP on top
            if (c.n == 2) return x >= c.ax ? 1 : 0;                                                // GRITTY | WHITE
            return y < c.ay ? 0 : 1;                                                              // SS / [WT]
        }
        if (c.look == Ctl::GrSwitch) { // graphene: 20 px a position, the last value on top
            const int n = std::max<int>(1, paramAt(voiceDef(), c.param).numLabels);
            const int row = std::clamp(int((y - (c.ay - c.bh / 2)) / 20.f), 0, n - 1);
            return n - 1 - row;
        }
        if (c.size > 0) { // the new look: nearest lever position
            const int n = std::max<int>(1, paramAt(voiceDef(), c.param).numLabels);
            int best = 0;
            for (int k = 1; k < n; ++k)
                if (std::fabs(slideSwitchPosY(c.ay - c.bh / 2, c.bh, n, k) - y) <
                    std::fabs(slideSwitchPosY(c.ay - c.bh / 2, c.bh, n, best) - y))
                    best = k;
            return best;
        }
        return 0;
    }

    // ---- Maquina BL-101: the OSC DRAW table (16 bars) and the CHOP masks

    // graphene: orange bars above the line, darker below, on a dark window
    static constexpr float kDrawPad = 6.f;
    void drawDrawGraphGr(const Graph& g)
    {
        drawGrWindow(*this, g.x, g.y, g.w, g.h, fGraphDrag == 1);
        if (g.first < 0) return;
        const bool on = g.mode >= 0 && intOf(g.mode) != 0;
        const float pad = kDrawPad, bw = (g.w - 2 * pad) / 16.f, mid = g.y + g.h / 2, half = g.h / 2 - pad;
        beginPath();
        rect(g.x + pad, mid - 0.5f, g.w - 2 * pad, 1);
        fillColor(col({ 0x4a, 0x4b, 0x4f }));
        fill();
        float py[16];
        for (int k = 0; k < 16; ++k) {
            const float v = float(intOf(g.first + k)) / 128.f;
            const float x = g.x + pad + k * bw, y = mid - v * half;
            py[k] = y;
            if (std::fabs(y - mid) < 0.5f) continue;
            beginPath();
            rect(x + 1.5f, std::min(y, mid), bw - 3, std::fabs(y - mid));
            fillColor(col(v > 0 ? kGrOrange : Rgb { 0xa6, 0x5c, 0x16 }, on ? 255 : 90));
            fill();
        }
        if (on && intOf(g.mode) == 2) { // SLOPE: the smoothed wave through the steps
            beginPath();
            for (int k = 0; k <= 16 * 8; ++k) {
                const int i = (k / 8) % 16, j = (i + 1) % 16;
                const float t = float(k % 8) / 8.f, st = t * t * (3 - 2 * t);
                const float x = g.x + pad + float(k) / 8.f * bw, y = py[i] + (py[j] - py[i]) * st;
                if (k == 0) moveTo(x, y); else lineTo(x, y);
            }
            strokeColor(col(kGrWindowText, 220));
            strokeWidth(1.2f);
            stroke();
        }
    }


    uint16_t chopMaskOf(const Graph& g, int s) const
    {
        const int sel = g.mask[s] >= 0 ? intOf(g.mask[s]) : 1;
        static const uint16_t kPresets[6] = { 0xFFFF, 0x5555, 0xAAAA, 0x1111, 0x8888, 0x0000 }; // Bl101Dsp.hpp
        if (sel >= 1 && sel <= 6) return kPresets[sel - 1];
        const int lo = g.bitsLo[s] >= 0 ? intOf(g.bitsLo[s]) : 255, hi = g.bitsHi[s] >= 0 ? intOf(g.bitsHi[s]) : 255;
        return uint16_t((hi & 255) << 8 | (lo & 255));
    }
    struct ChopGeo { float x0, cellW, rowH, y0, nameX; };
    ChopGeo chopGeo(const Graph& g) const
    {
        ChopGeo c; // pads 22 x 18, 4 / 6 px apart; the mask window after them
        c.x0 = g.x + 52;
        c.cellW = 26;
        c.rowH = 24;
        c.y0 = g.y;
        c.nameX = c.x0 + 16 * 26 + 4;
        return c;
    }

    // graphene: S-1 style rubber pads, the mask name in a window after each row
    void drawChopGraphGr(const Graph& g)
    {
        const ChopGeo c = chopGeo(g);
        const bool on = g.amount >= 0 && intOf(g.amount) > 0;
        static const char* const kRows[4] = { "PULSE", "SAW", "SUB", "NOISE" };
        for (int s = 0; s < 4; ++s) {
            const float y = c.y0 + s * c.rowH;
            const uint16_t m = chopMaskOf(g, s);
            useFace(*this, "print");
            fontPx(*this, 10);
            textLetterSpacing(0.6f);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(col(theme().print));
            text(g.x, y + 9.5f, kRows[s], nullptr);
            textLetterSpacing(0);
            for (int k = 0; k < 16; ++k) {
                const bool lit = m >> k & 1u;
                const float px = c.x0 + k * c.cellW;
                if (lit && on) {
                    beginPath();
                    rect(px - 6, y - 6, 34, 30);
                    fillPaint(boxGradient(px, y, 22, 18, 3, 6, col(kGrOrange, 110), col(kGrOrange, 0)));
                    fill();
                }
                beginPath();
                roundedRect(px, y, 22, 18, 3);
                fillColor(lit ? col(kGrOrange, on ? 255 : 110) : col({ 0x3a, 0x3b, 0x3e }));
                fill();
                beginPath();
                rect(px + 1, y + 16, 20, 2);
                fillColor(Color(0, 0, 0, 0.3f));
                fill();
            }
            // the mask: click = next, wheel = step
            const VoiceParam* mp = g.mask[s] >= 0 ? &paramAt(voiceDef(), uint32_t(g.mask[s])) : nullptr;
            const int sel = g.mask[s] >= 0 ? intOf(g.mask[s]) : 1;
            drawGrWindow(*this, c.nameX, y, 56, 18, false);
            std::string n = mp && mp->labels && sel >= 0 && sel < mp->numLabels ? mp->labels[sel] : "";
            for (char& ch : n) ch = char(std::toupper(ch));
            useFace(*this, "mono");
            fontPx(*this, 9.5f);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(col(kGrWindowText, sel == 0 ? 255 : 200));
            text(c.nameX + 28, y + 9.5f, n.c_str(), nullptr);
        }
        useFace(*this, "mono");
    }


    // envelope geometry in panel coordinates
    struct EgPoints { float x0, xPeak, xEnd, yTop, yBot; };
    EgPoints egPoints(const Graph& g) const
    {
        EgPoints e;
        const float pad = 6.f;
        const float gx = g.x + pad, gw = g.w - 2 * pad;
        e.yTop = g.y + 6; e.yBot = g.y + g.h - 6;
        e.x0 = gx;
        if (g.kind == GraphKind::Amp) {
            const double ta = g.attack >= 0 ? egSeconds(fwOf(g.attack), kAttackK) : 0.0;
            const double td = egSeconds(fwOf(g.decay), kDecayK);
            e.xPeak = gx + timeToX(ta) * gw * 0.35f;
            e.xEnd = e.xPeak + timeToX(td) * (gx + gw - e.xPeak);
        } else {
            e.xPeak = gx;
            e.xEnd = gx + timeToX(egSeconds(fwOf(g.decay), kPitchK)) * gw;
        }
        return e;
    }

    void egCurve(float xs, float xe, float yTop, float yBot, int slope, double scale, bool rising, float height)
    {
        const int n = 48;
        for (int i = 0; i <= n; ++i) {
            const double t = double(i) / n;
            // firmware: linear ramp through the slope shaper
            const double val = rising ? t : 1.0 - t;
            const double out = std::clamp(slopeShape(val, slope, scale), 0.0, 1.0);
            const float x = xs + float(t) * (xe - xs);
            const float y = yBot - float(out) * (yBot - yTop) * height;
            if (i == 0) moveTo(x, y); else lineTo(x, y);
        }
    }

    // LXR: red curve with a glow on the dot-matrix grid, time text top right
    void drawGraphLxr(const Graph& g)
    {
        drawLxrMatrix(*this, g.x, g.y, g.w, g.h, true);
        const EgPoints e = egPoints(g);
        const int slope = g.slope >= 0 ? fwOf(g.slope) : 64;
        const float height = g.kind == GraphKind::Pitch && g.amount >= 0 ? 0.08f + 0.92f * float(fwOf(g.amount)) / 127.f : 1.f;
        auto curve = [&] {
            beginPath();
            if (g.kind == GraphKind::Amp) {
                moveTo(e.x0, e.yBot);
                egCurve(e.x0, e.xPeak, e.yTop, e.yBot, 127 - slope, 1.999, true, 1.f);
                egCurve(e.xPeak, e.xEnd, e.yTop, e.yBot, slope, 1.999, false, 1.f);
            } else {
                egCurve(e.x0, e.xEnd, e.yTop, e.yBot, slope, 2.0, false, height);
            }
            lineTo(g.x + g.w - 6, e.yBot);
        };
        scissor(g.x, g.y, g.w, g.h);
        lineCap(ROUND);
        lineJoin(ROUND);
        curve();
        strokeColor(col(kLxrRed, 70));
        strokeWidth(6);
        stroke();
        curve();
        strokeColor(col(kLxrRed));
        strokeWidth(2.5f);
        stroke();
        // drag handles: small, bright while dragged
        auto handle = [&](float x, float y, bool hot) {
            beginPath();
            circle(x, y, hot ? 3.5f : 2.5f);
            fillColor(col(hot ? Rgb { 0xff, 0xff, 0xff } : kLxrTime, hot ? 255 : 170));
            fill();
        };
        if (g.kind == GraphKind::Amp) {
            if (g.attack >= 0) handle(e.xPeak, e.yTop, fDrag == g.attack);
            handle(e.xEnd, e.yBot, fDrag == g.decay);
        } else {
            handle(e.x0, e.yBot - (e.yBot - e.yTop) * height, fDrag == g.amount);
            handle(e.xEnd, e.yBot, fDrag == g.decay);
        }
        resetScissor();
        char buf[64], t1[16], t2[16];
        if (g.kind == GraphKind::Amp) {
            fmtTime(t1, sizeof t1, g.attack >= 0 ? egSeconds(fwOf(g.attack), kAttackK) : 0.0);
            fmtTime(t2, sizeof t2, egSeconds(fwOf(g.decay), kDecayK));
            std::snprintf(buf, sizeof buf, "A%s D%s", t1, t2);
        } else {
            fmtTime(t2, sizeof t2, egSeconds(fwOf(g.decay), kPitchK));
            std::snprintf(buf, sizeof buf, "D%s", t2);
        }
        std::string t = buf; // "1 ms" -> "1ms"
        for (size_t k; (k = t.find(" ms")) != std::string::npos || (k = t.find(" s")) != std::string::npos;) t.erase(k, 1);
        useFace(*this, "lcd");
        fontPx(*this, 15);
        textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
        fillColor(col(kLxrTime));
        text(g.x + g.w - 6, g.y + 4 + 7.5f, t.c_str(), nullptr);
        useFace(*this, "mono");
    }


    // list popup for selectors
    static constexpr float kItemH = 16.f, kItemW = 112.f;
    void popupGeometry(float& px, float& py, int& cols, int& rows) const
    {
        const Ctl* c = ctlFor(uint32_t(fPopup));
        const VoiceParam& p = paramAt(voiceDef(), uint32_t(fPopup));
        const int n = p.numLabels;
        const int maxRows = int((fHeight - kHeaderH - 2 * kMargin) / kItemH);
        cols = (n + maxRows - 1) / maxRows;
        rows = (n + cols - 1) / cols;
        const bool fixed = c && c->size > 0;
        px = std::clamp(c ? (fixed ? c->ax - c->bw / 2 : c->x) : fPopupAX, kMargin, kWidth - kMargin - cols * kItemW);
        py = c ? (fixed ? c->ay + c->bh / 2 + 4 : c->y + 40) : fPopupAY;
        if (py + rows * kItemH > fHeight - kMargin)
            py = std::max(kHeaderH, fHeight - kMargin - rows * kItemH);
    }
    void drawPopup()
    {
        float px, py; int cols, rows;
        popupGeometry(px, py, cols, rows);
        const VoiceParam& p = paramAt(voiceDef(), uint32_t(fPopup));
        beginPath();
        rect(px - 0.5f, py - 0.5f, cols * kItemW + 1, rows * kItemH + 1);
        fillColor(col(kPanel));
        fill();
        strokeColor(col(kAccent));
        strokeWidth(1);
        stroke();
        const int cur = intOf(fPopup);
        fontSize(11);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        for (int i = 0; i < p.numLabels; ++i) {
            const float x = px + (i / rows) * kItemW, y = py + (i % rows) * kItemH;
            if (i == cur || i == fPopupHover) {
                beginPath();
                rect(x, y, kItemW, kItemH);
                fillColor(i == cur ? col(kAccent) : col(kTrack));
                fill();
            }
            fillColor(i == cur ? col(kBg) : col(kText));
            text(x + 6, y + kItemH / 2 + 1, p.labels[i], nullptr);
        }
    }
    int popupItemAt(float x, float y) const
    {
        float px, py; int cols, rows;
        popupGeometry(px, py, cols, rows);
        if (x < px || y < py || x >= px + cols * kItemW || y >= py + rows * kItemH) return -1;
        const int i = int((x - px) / kItemW) * rows + int((y - py) / kItemH);
        return i < paramAt(voiceDef(), uint32_t(fPopup)).numLabels ? i : -1;
    }

    // ---- Maquina BL-101 editors: paint the DRAW bars / the CHOP cells
    void paintDraw(const Graph& g, float x, float y)
    {
        const float pad = kDrawPad, bw = (g.w - 2 * pad) / 16.f, mid = g.y + g.h / 2, half = g.h / 2 - pad;
        const int k = std::clamp(int((x - g.x - pad) / bw), 0, 15);
        const int v = std::clamp(int(std::lround((mid - y) / half * 128.f)), -128, 127);
        // fill the bars between the last point and this one (fast strokes)
        const int k0 = fPaintLast < 0 ? k : fPaintLast, v0 = fPaintLast < 0 ? v : fPaintLastV;
        const int n = std::abs(k - k0);
        for (int j = 0; j <= n; ++j) {
            const int kk = k0 + (k > k0 ? j : -j);
            const int vv = n ? v0 + (v - v0) * j / n : v;
            setValue(uint32_t(g.first + kk), float(vv), true);
        }
        fPaintLast = k;
        fPaintLastV = v;
    }

    void setChopMask(const Graph& g, int src, uint16_t m)
    {
        if (g.mask[src] < 0 || g.bitsLo[src] < 0 || g.bitsHi[src] < 0) return;
        setValue(uint32_t(g.bitsLo[src]), float(m & 255), true);
        setValue(uint32_t(g.bitsHi[src]), float(m >> 8), true);
        setValue(uint32_t(g.mask[src]), 0.f, true); // Custom
    }

    // a CHOP cell (source * 16 + slice) at x, y; -1 outside
    int chopCellAt(const Graph& g, float x, float y) const
    {
        const ChopGeo c = chopGeo(g);
        if (x < c.x0 || x >= c.x0 + 16 * c.cellW || y < c.y0 || y >= c.y0 + 4 * c.rowH) return -1;
        return int((y - c.y0) / c.rowH) * 16 + int((x - c.x0) / c.cellW);
    }
    // a CHOP mask name (the source) at x, y; -1 outside
    int chopNameAt(const Graph& g, float x, float y) const
    {
        const ChopGeo c = chopGeo(g);
        if (x < c.nameX || y < c.y0 || y >= c.y0 + 4 * c.rowH) return -1;
        return int((y - c.y0) / c.rowH);
    }
    void stepChopName(const Graph& g, int src, int step)
    {
        if (g.mask[src] < 0) return;
        const int n = int(maxOf(uint32_t(g.mask[src]))) + 1;
        setValue(uint32_t(g.mask[src]), float((intOf(g.mask[src]) + step + n) % n), true);
    }
    void paintChop(const Graph& g, float x, float y)
    {
        const int cell = chopCellAt(g, x, y);
        if (cell < 0) return;
        const int src = cell / 16, bit = cell % 16;
        uint16_t m = chopMaskOf(g, src);
        const uint16_t want = fChopPaint ? uint16_t(m | 1u << bit) : uint16_t(m & ~(1u << bit));
        if (want != m || intOf(g.mask[src]) != 0) setChopMask(g, src, want);
    }

    // ------------------------------------------------------------- input
    const Ctl* ctlFor(uint32_t param) const
    {
        for (const Ctl& c : fCtls)
            if (c.param == param) return &c;
        return nullptr;
    }
    const Ctl* ctlAt(float x, float y) const
    {
        for (const Ctl& c : fCtls) {
            if (c.tabGroup != 0 && int(c.tabGroup) != (fAetherTab + 1)) continue;
            if (c.trackGroup != 0 && int(c.trackGroup) != (fElektronTrack + 1)) continue;
            if (x >= c.x && x < c.x + c.w && y >= c.y && y < c.y + c.h) return &c;
        }
        return nullptr;
    }
    const Graph* graphAt(float x, float y) const
    {
        for (const Graph& g : fGraphs)
            if (x >= g.x && x < g.x + g.w && y >= g.y && y < g.y + g.h) return &g;
        return nullptr;
    }

    void beginDrag(int param, float x, float y, int axis)
    {
        endRun();
        lxrTouch(uint32_t(param));
        fDrag = param;
        fDragAxis = axis;
        fDragStartX = x;
        fDragStartY = y;
        fDragStartValue = fValues[uint32_t(param)];
        editParameter(uint32_t(param), true);
    }

    bool onMouse(const MouseEvent& ev) override
    {
        const float s = drawScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;

        if (!ev.press) {
            if (fPleDown) { // Plethora PROGRAM: tap = A / B, hold (0.5 s) = bank mode
                if (ev.time - fPleDown >= 500) fPleBank = !fPleBank;
                else fPleSel ^= 1;
                fPleDown = 0;
                repaint();
                return true;
            }
            if (fEnvDrag) { la50EnvRelease(); return true; }
            if (fMomentary >= 0) { // Oneiroi's CLEAR: a button
                setValue(uint32_t(fMomentary), 0.f, true);
                fMomentary = -1;
                return true;
            }
            if (fRangeDrag >= 0) {
                fRangeDrag = -1;
                saveRand();
                repaint();
                return true;
            }
            if (fDrag >= 0) {
                editParameter(uint32_t(fDrag), false);
                fDrag = -1;
                fLaDragPixels = 0;
                repaint();
                return true;
            }
            if (fGraphDrag) {
                fGraphDrag = 0;
                fPaintGraph = nullptr;
                repaint();
                return true;
            }
            return false;
        }
        if (fSaveDlg) return ev.button == kMouseButtonLeft ? dialogClick(x, y) : true;
        const HeaderGeo& H = headerGeo();
        if (ev.button == kMouseButtonLeft) {
            if (H.prev.hit(x, y)) {
                if (!fPresets.empty()) loadPreset(fPreset < 0 ? int(fPresets.size()) - 1 : (fPreset + int(fPresets.size()) - 1) % int(fPresets.size()));
                return true;
            }
            if (H.next.hit(x, y)) {
                if (!fPresets.empty()) loadPreset(fPreset < 0 ? 0 : (fPreset + 1) % int(fPresets.size()));
                return true;
            }
            if (H.name.hit(x, y)) {
                fBrowser = !fBrowser;
                fSearchFocus = false;
                fPopup = -1;
                if (fBrowser) loadPresetList(); // pick up files added meanwhile
                repaint();
                return true;
            }
            if (H.save.hit(x, y)) { openSaveDialog(); return true; }
            if (H.init.hit(x, y)) { initPatch(); return true; }
            // zoom: here, before the browser takes the clicks, so [-]/[+] also work with it open
            if (H.minus.hit(x, y) || H.plus.hit(x, y)) {
                const int z = H.minus.hit(x, y) ? std::max(0, fZoom - 1) : std::min(kNumZooms - 1, fZoom + 1);
                if (z != fZoom) {
                    fDesiredZoom = z;
                    applyZoom();
                    fDesiredZoom = fZoom;
                    saveZoom(fZoom);
                   #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
                    fLinuxSyncState = 1;
                    fLastLinuxProbe = std::chrono::steady_clock::now();
                   #endif
                }
                return true;
            }
        }
        if (fBrowser) return ev.button == kMouseButtonLeft && y >= kHeaderH ? browserClick(x, y) : true;
        if (fPopup < 0 && ev.button == kMouseButtonLeft) {
            const RandPanel& R = layout().rand;
            if ((fDrawerOpen ? R.openToggle : R.foldToggle).hit(x, y)) { setDrawerOpen(!fDrawerOpen); return true; }
        }
        if (fPopup < 0 && ev.button == kMouseButtonLeft) {
            const int g = randCellAt(x, y);
            if (g >= 0) {
                const Box& c = layout().rand.cell[g];
                if (titleOf(c).hit(x, y)) {
                    fRand.lock[g] = !fRand.lock[g];
                    saveRand();
                    repaint();
                } else if (!fRand.lock[g]) { // grab the nearer handle
                    const Bar b = barOf(c);
                    const float x0 = b.x + b.w * fRand.min[g] / 100.f, x1 = b.x + b.w * fRand.max[g] / 100.f;
                    const bool useMax = std::fabs(x - x1) < std::fabs(x - x0) || (x0 == x1 && x > x1);
                    fRangeDrag = g * 2 + (useMax ? 1 : 0);
                    setRangeFromX(x);
                }
                return true;
            }
        }
        if (ev.button != kMouseButtonLeft)
            return false;

        if (fPopup >= 0) {
            const int item = popupItemAt(x, y);
            if (item >= 0) setValue(uint32_t(fPopup), float(item), true);
            fPopup = -1;
            repaint();
            return true;
        }

        if (randomBox().hit(x, y)) { doRandom(); return true; }
        if (panelFooterBox().hit(x, y)) {
            openExternalUrl("https://modularvoyage.com");
            return true;
        }
        if (voiceDef().voice == maquina::kAetherVoice) {
            Box tab0, tab1;
            float ry4 = 0.f;
            aetherTabBoxes(tab0, tab1, ry4);
            if (tab0.hit(x, y)) { fAetherTab = 0; fAetherResetHover = -1; fPopup = -1; repaint(); return true; }
            if (tab1.hit(x, y)) { fAetherTab = 1; fAetherResetHover = -1; fPopup = -1; repaint(); return true; }
            if (fAetherTab == 1) {
                for (int i = 0; i < 4; ++i)
                    if (aetherMatrixResetBox(i).hit(x, y)) { resetAetherMatrixSlot(i); return true; }
            }
        }
        if (maquina::isOneiroi(voiceDef().voice)) {
            const RandPanel& R = layout().rand;
            for (int k = 0; k < 2; ++k) {
                const Box& b = k ? R.oAmount : R.oTarget;
                if (!b.hit(x, y)) continue;
                const int n = k ? 3 : 4;
                uint8_t& v = k ? fRand.oAmount : fRand.oTarget;
                v = uint8_t((v + (x < b.x + b.w / 2 ? n - 1 : 1)) % n); // left half: back, right half: on
                if (!k && v == maquina::kOneiroiOsc && voiceDef().voice == maquina::kOneiroiFxVoice) // FX: no oscillators
                    v = uint8_t((v + (x < b.x + b.w / 2 ? n - 1 : 1)) % n);
                saveRand();
                repaint();
                return true;
            }
        }
        for (const Section& sec : fSections) {
            if (sec.osc < 0 || !fDrawerOpen) continue;
            if (sec.roll.hit(x, y)) { doRandom(sec.osc); return true; }
            if (sec.randOn.hit(x, y)) {
                fRand.oscOn[sec.osc] = !fRand.oscOn[sec.osc];
                saveRand();
                repaint();
                return true;
            }
        }
        if (backBox().hit(x, y)) { doBack(); return true; }

        if (layout().la50.used) {
            const bool dblLa = (ev.time - fLastClickTime < 350) && fLastClickParam == UINT32_MAX - 1;
            fLastClickParam = UINT32_MAX - 1;
            fLastClickTime = ev.time;
            if (la50Click(x, y, dblLa, ev.time)) return true;
        }
        if (const Graph* g = graphAt(x, y); g && g->kind == GraphKind::Draw) {
            if (g->first >= 0) {
                endRun();
                fGraphDrag = 1;
                fPaintGraph = g;
                fPaintLast = -1;
                paintDraw(*g, x, y);
            }
            return true;
        }
        if (const Graph* g = graphAt(x, y); g && g->kind == GraphKind::Chop) {
            const int name = chopNameAt(*g, x, y);
            if (name >= 0) { stepChopName(*g, name, 1); return true; }
            const int cell = chopCellAt(*g, x, y);
            if (cell >= 0) {
                endRun();
                fChopPaint = !(chopMaskOf(*g, cell / 16) >> (cell % 16) & 1u);
                fGraphDrag = 2;
                fPaintGraph = g;
                paintChop(*g, x, y);
            }
            return true;
        }
        if (const Graph* g = graphAt(x, y); g && isDisplayGraph(g->kind)) return true; // displays only
        if (const Graph* g = graphAt(x, y)) {
            const EgPoints e = egPoints(*g);
            const float height = (g->kind == GraphKind::Pitch && g->amount >= 0)
                                     ? 0.08f + 0.92f * float(fwOf(g->amount)) / 127.f : 1.f;
            auto near = [&](float hx, float hy) { return std::fabs(x - hx) < 8 && std::fabs(y - hy) < 10; };
            if (g->kind == GraphKind::Amp) {
                if (near(e.xEnd, e.yBot)) beginDrag(g->decay, x, y, 0);
                else if (g->attack >= 0 && near(e.xPeak, e.yTop)) beginDrag(g->attack, x, y, 0);
                else if (g->slope >= 0) beginDrag(g->slope, x, y, 1);
            } else {
                if (near(e.x0, e.yBot - (e.yBot - e.yTop) * height) && g->amount >= 0) beginDrag(g->amount, x, y, 1);
                else if (near(e.xEnd, e.yBot)) beginDrag(g->decay, x, y, 0);
                else if (g->slope >= 0) beginDrag(g->slope, x, y, 1);
            }
            repaint();
            return true;
        }

        if (kTheme == ThemeId::Lxr && lxrStripClick(x, y)) { repaint(); return true; }
        if (kTheme == ThemeId::DarkMetal &&
            (elektronTrackClick(x, y, ev.button, (ev.mod & kModifierShift) != 0) || elektronTabClick(x, y))) {
            repaint();
            return true;
        }
        fClickTime = ev.time;
        if (kTheme == ThemeId::Befaco && bfClick(x, y)) return true;
        const Ctl* c = ctlAt(x, y);
        if (c == nullptr)
            return false;
        Ctl shifted; // Befaco: while SHIFT is latched, a control edits its SHIFT function
        if (fShift && c->alt >= 0) {
            shifted = *c;
            shifted.param = uint32_t(c->alt);
            c = &shifted;
        }
        lxrTouch(c->param);

        const bool dbl = (c->param == fLastClickParam) && (ev.time - fLastClickTime < 350);
        fLastClickParam = c->param;
        fLastClickTime = ev.time;

        if (lookClick(*c, x, y, dbl)) { repaint(); return true; }
        switch (c->type) {
        case CtlType::Knob:
        case CtlType::Slider:
            if (dbl) { setValue(c->param, defOf(c->param), true); return true; }
            beginDrag(int(c->param), x, y, 1);
            if (c->look == Ctl::LxrFader) fLaDragPixels = c->bh - 26; // the cap follows the mouse
            break;
        case CtlType::Switch:
            setValue(c->param, float(switchPosAt(*c, y, x)), true);
            break;
        case CtlType::Toggle:
            if (!std::strcmp(paramAt(voiceDef(), c->param).symbol, "loop_clear")) { // momentary
                setValue(c->param, 1.f, true);
                fMomentary = int(c->param);
                break;
            }
            setValue(c->param, fValues[c->param] >= 0.5f ? 0.f : 1.f, true);
            break;
        case CtlType::Select: {
            float bx, by, bw, bh;
            selectBox(*c, bx, by, bw, bh);
            if (x < bx + 16) setValue(c->param, fValues[c->param] - 1, true);
            else if (x > bx + bw - 16) setValue(c->param, fValues[c->param] + 1, true);
            else if (dbl) setValue(c->param, defOf(c->param), true);
            else if (paramAt(voiceDef(), c->param).numLabels <= 48) { fPopup = int(c->param); fPopupHover = -1; }
            else beginDrag(int(c->param), x, y, 1);
            break;
        }
        }
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = drawScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (fSaveDlg) { dialogHover(x, y); return true; }
        if (fEnvDrag) { la50EnvMotion(x, y); return true; }
        if (fBrowser) { browserHover(x, y); return true; }
        if (fPopup >= 0) {
            const int h = popupItemAt(x, y);
            if (h != fPopupHover) { fPopupHover = h; repaint(); }
            return true;
        }
        if (const int h = randCellAt(x, y); h != fRandHover) { fRandHover = h; repaint(); }
        const bool fh = panelFooterBox().hit(x, y);
        if (fh != fFooterHover) { fFooterHover = fh; repaint(); }
        if (voiceDef().voice == maquina::kAetherVoice) {
            int rh = -1;
            if (fAetherTab == 1)
                for (int i = 0; i < 4; ++i)
                    if (aetherMatrixResetBox(i).hit(x, y)) { rh = i; break; }
            if (rh != fAetherResetHover) { fAetherResetHover = rh; repaint(); }
        }
        if (fRangeDrag >= 0) {
            setRangeFromX(x);
            return true;
        }
        if (fGraphDrag && fPaintGraph) {
            if (fGraphDrag == 1) paintDraw(*fPaintGraph, x, y);
            else paintChop(*fPaintGraph, x, y);
            return true;
        }
        if (fDrag < 0)
            return false;
        const uint32_t i = uint32_t(fDrag);
        const float range = maxOf(i) - minOf(i);
        const bool fine = (ev.mod & kModifierShift) != 0;
        float v;
        if (fDragAxis == 1) {
            float pixels = typeOf(i) == CtlType::Select ? 8.f * range : 160.f; // selects: 8 px per step
            if (fLaDragPixels > 0) pixels = fLaDragPixels; // LA-50: the slot's travel; LXR: the fader's
            else if (typeOf(i) == CtlType::Slider) // a slider: its cap follows the mouse
                if (const Ctl* c = ctlFor(i)) {
                    float sx, y0, y1;
                    sliderSlot(*c, sx, y0, y1);
                    pixels = y1 - y0;
                }
            v = fDragStartValue + (fDragStartY - y) * range / (fine ? pixels * 6 : pixels);
        } else {
            float pixels = 150.f;
            if (const Ctl* c = ctlFor(i); c && c->look == Ctl::HFader) pixels = c->bw; // the cap follows the mouse
            v = fDragStartValue + (x - fDragStartX) * range / (fine ? pixels * 6 : pixels);
        }
        v = std::clamp(float(std::lround(v)), minOf(i), maxOf(i));
        if (v != fValues[i]) {
            fValues[i] = v;
            if (maquina::isSoundParam(voiceDef(), i)) fPresetDirty = true;
            setParameterValue(i, v);
            repaint();
        }
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = drawScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (fSaveDlg) {
            if (fDlgScrollMax > 0.f && ev.delta.getY() != 0.f) {
                const float ns = std::clamp(fDlgScroll + (ev.delta.getY() > 0 ? -24.f : 24.f), 0.f, fDlgScrollMax);
                if (ns != fDlgScroll) { fDlgScroll = ns; repaint(); }
            }
            return true;
        }
        if (fBrowser && !fSaveDlg) {
            const BrowserGeo g = browserGeo();
            if (x >= g.rightX && x <= g.rightX + g.rightW && y >= g.y + 30 && y <= g.y + g.h
                && fListScrollMax > 0) {
                const int dy = ev.delta.getY() > 0 ? -1 : ev.delta.getY() < 0 ? 1 : 0;
                const int dx = ev.delta.getX() > 0 ? 1 : ev.delta.getX() < 0 ? -1 : 0;
                const int d = dy != 0 ? dy : dx;
                const int ns = std::clamp(fListScroll + d, 0, fListScrollMax);
                if (ns != fListScroll) { fListScroll = ns; repaint(); }
            } else if (x >= g.catX && x <= g.catX + g.catW + 8 && y >= g.y + 20 && y <= g.y + g.h && catScrollMax(g) > 0) {
                const int d = ev.delta.getY() > 0 ? -1 : ev.delta.getY() < 0 ? 1 : 0;
                const int ns = std::clamp(catScroll(g) + d, 0, catScrollMax(g));
                if (ns != fCatScroll) { fCatScroll = ns; repaint(); }
            }
            return true;
        }
        if (fSaveDlg || fBrowser) return true;
        if (fPopup >= 0) return false;
        if (randCellAt(x, y) >= 0) return true;
        const float step = ev.delta.getY() > 0 ? 1.f : ev.delta.getY() < 0 ? -1.f : 0.f;
        if (layout().la50.used)
            for (const La50Slot& sl : layout().la50.slots)
                if (sl.box.hit(x, y)) {
                    const int p = la50Param(sl);
                    if (p >= 0 && step != 0.f) {
                        fLaLast = p;
                        fLaMsg.clear();
                        setValue(uint32_t(p), fValues[uint32_t(p)] + step, true);
                    }
                    return true;
                }
        if (const Graph* g = graphAt(x, y)) {
            if (g->kind == GraphKind::Chop) {
                const int name = chopNameAt(*g, x, y);
                if (name >= 0 && step != 0.f) stepChopName(*g, name, int(step));
            } else if (g->kind == GraphKind::Draw && g->first >= 0 && step != 0.f) {
                const int k = std::clamp(int((x - g->x - 4) / ((g->w - 8) / 16.f)), 0, 15);
                setValue(uint32_t(g->first + k), fValues[uint32_t(g->first + k)] + 4 * step, true);
            }
            return true;
        }
        if (layout().bf.plethora)
            for (int k = 0; k < 2; ++k)
                if (layout().bf.digit[k].hit(x, y)) {
                    if (step != 0.f) { fPleSel = k; pleStep(k, int(step)); }
                    return true;
                }
        const Ctl* c = ctlAt(x, y);
        if (c == nullptr) return false;
        if (step != 0.f) setValue(effParam(*c), fValues[effParam(*c)] + step, true);
        return true;
    }

private:
    std::vector<float> fValues;
    const std::vector<Section>& fSections;
    const std::vector<Ctl>& fCtls;
    const std::vector<Graph>& fGraphs;
    float fHeight;
    bool fDrawerOpen = false; // the new look: random drawer folded / open
    // LXR: the display's page, its half (slots 0-3 / 4-7) and the last parameter touched
    int fLxrPage = 0, fLxrHalf = 0, fLxrLast = layout().lxr.used ? layout().lxr.slot[0][0] : -1;

    int fDrag = -1;
    int fDragAxis = 1; // 1 = vertical, 0 = horizontal
    // Maquina LA-50: edit mode (0 partial, 1 common, 2 patch), selected partial / tone,
    // the last touched parameter, a message for the LCD, a slider drag's travel
    int fLaMode = 0, fLaPartial = 0, fLaTone = 0, fLaLast = -1;
    std::string fLaMsg;
    float fLaDragPixels = 0;
    // Maquina BL-101 editors: 1 painting DRAW bars, 2 painting CHOP cells
    int fGraphDrag = 0;
    const Graph* fPaintGraph = nullptr;
    int fPaintLast = -1, fPaintLastV = 0;
    bool fChopPaint = true;
    float fDragStartX = 0, fDragStartY = 0, fDragStartValue = 0;
    uint32_t fLastClickParam = UINT32_MAX;
    uint fLastClickTime = 0;
    int fPopup = -1, fPopupHover = -1;
    bool fEnvDrag = false; // LA-50: an envelope handle is held
    int fEnvT = -1, fEnvL = -1;
    float fEnvX = 0, fEnvY = 0, fEnvT0 = 0, fEnvL0 = 0, fEnvH = 1;
    float fPopupAX = 0, fPopupAY = 0; // the popup's place when its control isn't a layout control
    int fZoom = 1;
    int fDesiredZoom = 1;
   #ifdef DISTRHO_OS_MAC
    bool fRescale = true; // once on the first idle: the view is in its window (and on its screen) by then
    double fLastScale = 0.0, fLastVisW = 0.0, fLastVisH = 0.0;
   #elif defined(__linux__)
    bool fRescale = false;
    ::maquina_ui::LinuxDisplayProbe fLinuxProbe;
    ::maquina_ui::LinuxMonitorMetrics fLinuxMon;
    std::chrono::steady_clock::time_point fLastLinuxProbe {};
    int fLinuxSyncState = 0; // 0 = settled, 1 = waiting after resize, 2 = retried once
   #else
    bool fRescale = false;
   #endif

    maquina::RandSettings fRand;
    int fRangeDrag = -1;          // group * 2 + (0 min / 1 max) being dragged
    int fRandHover = -1;          // the new look: the drawer group under the mouse (handles shown)
    bool fSnapshotDirty = false;

    // presets
    std::vector<PresetEntry> fPresets; // factory, then user (sorted)
    int fPreset = -1;                  // loaded entry, -1 = Init / unknown
    std::string fPresetName { "Init" };
    bool fPresetDirty = false;         // edited since loading
    // test hook: MAQUINA_UI_BROWSER=1 starts with the browser open, =edit also in tag edit mode,
    // =dialog with the edit dialog of the first user preset (edit mode)
    static bool testHook(const char* v = nullptr)
    {
        const char* e = std::getenv("MAQUINA_UI_BROWSER");
        return e && (!v || std::strcmp(e, v) == 0);
    }
    bool fBrowser = testHook();
    bool fPresetHookDone = false;
    int fCatScroll = 0;                                         // first category row shown (wheel)
    int fBrowseCat = testHook("edit") ? 1 : 0;                // 0 All, 1..n categories (the plugin's, then the user's), n+1 User, n+2 Rated
    std::vector<std::string> fHidden;  // hidden factory presets (hidden.txt)
    std::vector<std::pair<std::string, int>> fRatings; // "factory:<name>" / "user:<file>" -> 1..5 (ratings.txt)
    std::vector<std::string> fCats;    // the categories, in order (categories.txt)
    std::vector<std::string> fTagList; // the tags (tags.txt; at most 32: bit masks)
    using LabelMap = maquina::LabelMap;
    std::vector<LabelMap> fLabelMap;   // renamed / deleted categories and tags, for the factory presets
    bool fCatInput = false;            // the + CATEGORY / rename field is open
    int fCatEditIdx = -1;              // renaming this category (-1: adding one)
    std::string fCatName;
    bool fTagEdit = testHook("edit"), fTagInput = false; // tag edit mode / its name field is open
    int fTagEditIdx = -1, fTagDelArm = -1;   // renaming this tag (-1: adding) / a tag delete waiting for its confirm
    std::string fTagName;
    bool fDlgEdit = false;             // the save dialog's categories / tags in edit mode
    float fDlgH = 250, fDlgContentH = 0, fDlgTagsY = 0, fDlgScroll = 0, fDlgScrollMax = 0;
    int fDlgHover = -1, fDlgHoverKind = -1;
    int fCatDelArm = -1, fDelArm = -1; // a category / preset delete waiting for its confirm click
    int fEditIdx = -1;                 // the save dialog edits this user preset (-1: saves a new one)
    std::string fLibMsg;               // the browser's action bar note
    uint32_t fTagMask = 0;
    std::string fSearch;
    bool fSearchFocus = false;
    int fBrowseHover = -1, fBrowseHoverKind = -1;
    int fListHidden = 0, fListShown = 0, fListFirst = 0, fListLast = 0;
    std::chrono::steady_clock::time_point fPresetStateAt {}; // the host last restored "preset" (justRestored)
    int fListScroll = 0, fListScrollMax = 0;                    // preset list: first column shown (wheel)
    float fListRect[4] = {};                                    // the list area (for the wheel)
    std::string fListSig;                                       // filter the scroll belongs to
    bool fSaveDlg = false;
    std::string fSaveName, fSaveMsg;
    bool fSaveError = false;
    int fSaveCat = 0;
    uint32_t fSaveTags = 0;
    uint fTypedKeycode = 0;  // last key typed as text, and its byte count
    size_t fTypedLen = 0;
    std::vector<float> fSnapshot; // the sound before the first RANDOM of a run
    bool fRunActive = false;      // BACK available
    bool fRedo = false;           // Oneiroi: the next UNDO press is a REDO
    bool fShift = false;          // Oneiroi (new look): SHIFT latched
    int fDreOsc = 0;              // Dredrum (new look): the OLED's oscillator
    int fAetherLast = -1;         // Aether / Aether FX: last-touched parameter shown on OLED
    int fAetherTab = []() {
        const char* e = std::getenv("MAQUINA_AETHER_TAB");
        return (e && std::strcmp(e, "1") == 0) ? 1 : 0;
    }();                          // Aether Synth Row 4 tab: 0 = CHAOS MOD, 1 = MOD MATRIX
    int fAetherResetHover = -1;   // hovered M1..M4 reset button (-1 = none)
    int fElektronTrack = 0;       // All-in-One Elektron active track (0..15 Drum, 0..5 Mono)
    NanoImage fDmBrushTex;        // seamless 256x256 GPU micro-brushed anodized aluminum texture
    bool fFooterHover = false;       // hovered "by modular voyage" panel footer link
    int fPleSel = 0;              // Plethora (new look): the program display's channel (A / B)
    bool fPleBank = false;        //   bank mode (PROGRAM held)
    uint fPleDown = 0;            //   PROGRAM pressed at (0: not pressed)
    uint fClickTime = 0;          // the press being handled (its event time)
    int fMomentary = -1;          // Oneiroi CLEAR held down
    bool fApplying = false;       // our own randomize/back edits in flight
    std::mt19937 fRng { std::random_device {}() };

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DrumUI)
};

UI* createUI() { return new DrumUI(); }

END_NAMESPACE_DISTRHO
