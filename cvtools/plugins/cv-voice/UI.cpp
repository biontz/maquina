// UI.cpp - the CV Voice editor: GATE | PITCH | ENV 1 / ENV 2 / MOD / MIDI tabs
// (Graphene look, cvtools/ui/CvEditor.hpp; mockup board "Main").
// SPDX-License-Identifier: GPL-3.0-only

#include "CvEditor.hpp"
#include "Params.hpp"

#include <chrono>

START_NAMESPACE_DISTRHO

using namespace cvui;

namespace {
constexpr float kH = 420.f;
constexpr float kTop = 70.f;  // sections
constexpr float kSecH = 300.f;

ParamDef voiceDef(uint32_t i) { return kDefs[i]; }

std::string volts(float v)
{
    char b[24];
    std::snprintf(b, sizeof b, "%+.3f V", v);
    return b;
}
} // namespace

class CvVoiceUI : public CvEditor {
public:
    CvVoiceUI()
        : CvEditor("CV VOICE", kH, pCount, voiceDef)
    {
        // ------------------------------------------------------------ GATE
        section(24, kTop, 196, kSecH, "GATE");
        led(196, kTop + 13, [this] { return ivalue(pGate) != 0; });
        menu(pGateOut, "Gate Out", 36, kTop + 42, 172);
        ownerLine(pGateOut, 36, kTop + 70);
        seg(pRetrigger, "Retrigger", 36, kTop + 108, 172, {"OFF", "ON"});
        menu(pTrigOut, "Trigger Out", 36, kTop + 160, 172);
        ownerLine(pTrigOut, 36, kTop + 188);
        knob(pTrigLength, "Length", 122, kTop + 246, 40);

        // ------------------------------------------------------------ PITCH
        section(232, kTop, 340, kSecH, "PITCH");
        readout(244, kTop + 36, 316, 40, [this] {
            // the note played (before tuning) and the volts sent (after it)
            const int note = int(std::lround(value(pNoteNow)));
            return noteName(note) + "   " + volts(value(pPitchVolts));
        }, 20.f);
        knob(pGlideTime, "Glide", 294, kTop + 136, 52);
        seg(pGlideMode, "", 350, kTop + 104, 210, {"OFF", "ALWAYS", "LEGATO"});
        seg(pGlideShape, "", 350, kTop + 150, 100, {"LIN", "EXP"});
        box(pRootNote, "Root", 462, kTop + 149, 98, [](float v) { return noteName(int(std::lround(v))) + " = 0 V"; });
        knob(pBendRange, "Bend", 272, kTop + 226, 34, [](float v) { return fmtNum(v, "%.0f st"); });
        knob(pTranspose, "Octave", 340, kTop + 226, 34, [](float v) { return fmtNum(v, "%+.0f"); });
        knob(pSemitone, "Semi", 408, kTop + 226, 34, [](float v) { return fmtNum(v, "%+.0f st"); });
        knob(pFine, "Fine", 476, kTop + 226, 34, [](float v) { return fmtNum(v, "%+.0f ct"); });
        menu(pPitchOut, "Pitch Out", 244, kTop + 264, 316, true);

        // ------------------------------------------------------------ tabs
        tabSection(584, kTop, 492, kSecH, 0, {"ENV 1", "ENV 2", "MOD", "MIDI", "TUNE"});
        for (int e = 0; e < 2; ++e) {
            inTab(0, e);
            const int base = e == 0 ? pEnv1Out : pEnv2Out; // Out, A, D, S, R, Range, Vel
            const int voltsP = e == 0 ? pEnv1Volts : pEnv2Volts;
            Ctl &view = envView(596, kTop + 40, 290, 150, base + 1, base + 2, base + 3, base + 4);
            view.envNow = [this, base, voltsP] {
                float lo = 0, hi = 5;
                macroRangeVolts(MacroRange(ivalue(base + 5)), lo, hi);
                return hi > lo ? (value(voltsP) - lo) / (hi - lo) : 0.f;
            };
            knob(base + 1, "Attack", 626, kTop + 246, 36);
            knob(base + 2, "Decay", 702, kTop + 246, 36);
            knob(base + 3, "Sustain", 778, kTop + 246, 36, [](float v) { return fmtNum(v, "%.0f %%"); });
            knob(base + 4, "Release", 854, kTop + 246, 36);
            menu(base + 0, "CV Out", 902, kTop + 52, 162);
            ownerLine(base + 0, 902, kTop + 80);
            menu(base + 5, "Range", 902, kTop + 118, 162);
            knob(base + 6, "Velocity", 942, kTop + 220, 40, [](float v) { return fmtNum(v, "%.0f %%"); });
            readout(992, kTop + 208, 72, 24, [this, voltsP] { return fmtNum(value(voltsP), "%+.2f V"); }, 11.f);
        }
        inTab(0, 2);
        modColumn("MOD A", pModASource, pModACc, pModASlew, pModARange, pModAOut, 596);
        modColumn("MOD B", pModBSource, pModBCc, pModBSlew, pModBRange, pModBOut, 836);
        inTab(0, 3);
        menu(pChannel, "MIDI Channel", 596, kTop + 52, 150);
        seg(pPriority, "Note Priority", 766, kTop + 52, 298, {"LAST", "LOW", "HIGH"});
        menu(pVelOut, "Velocity Out", 596, kTop + 120, 228);
        ownerLine(pVelOut, 596, kTop + 148);
        menu(pVelRange, "Velocity Range", 846, kTop + 120, 218);
        textAt(596, kTop + 200, 468, [this] {
            char b[96];
            std::snprintf(b, sizeof b, "gate %s  -  pitch %+.3f V  -  root %s = 0 V", ivalue(pGate) ? "on " : "off",
                          value(pPitchVolts), noteName(ivalue(pRootNote)).c_str());
            return std::string(b);
        });
        inTab(0, 4);
        seg(pTuning, "Tuning", 596, kTop + 52, 468, {"DEFAULT", "MANUAL", "VCO"});
        textAt(596, kTop + 106, 228, [] { return std::string("MANUAL"); }, 12.f).textColor = [] { return kOrange; };
        knob(pScaleTrim, "Scale Trim", 650, kTop + 180, 40, [](float v) { return fmtNum(v, "%+.1f ct/oct"); });
        knob(pTuneOffset, "Offset", 770, kTop + 180, 40, [](float v) { return fmtNum(v, "%+.0f ct"); });
        textAt(846, kTop + 106, 218, [] { return std::string("VCO PROFILE"); }, 12.f).textColor = [] { return kOrange; };
        box(pProfile, "Profile", 846, kTop + 140, 218, [this](float v) { return profileLabel(int(std::lround(v))); });
        seg(pProfileTune, "Tune Root", 846, kTop + 200, 218, {"OFF", "ON"});
        Ctl &info = textAt(596, kTop + 262, 468, [this] { return tuningInfo(); });
        info.textColor = [this] { return ivalue(pProfileState) >= kProfileEmpty ? kWarn : Rgb {0x7d, 0x86, 0x92}; };
        inTab(-1, -1);
    }

private:
    // The profile file, re-read at most once a second (Calibrate in another
    // instance, or an edit by hand).
    void refreshProfiles()
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - fProfilesRead < std::chrono::seconds(1)) return;
        fProfilesRead = now;
        loadVcoProfiles(fProfiles, &fNames);
    }

    std::string profileLabel(int slot)
    {
        refreshProfiles();
        slot = std::max(1, std::min(kVcoProfiles, slot));
        const std::string &n = fNames[size_t(slot - 1)];
        if (!fProfiles[size_t(slot - 1)].used) return std::to_string(slot) + "  (empty)";
        return std::to_string(slot) + "  " + (n.empty() ? "VCO " + std::to_string(slot) : n);
    }

    std::string tuningInfo()
    {
        refreshProfiles();
        char b[160];
        switch (ivalue(pTuning)) {
        case 1:
            std::snprintf(b, sizeof b, "manual: %.4f V/oct, offset %+.3f V", (1200.f + value(pScaleTrim)) / 1200.f,
                          value(pTuneOffset) / 1200.f);
            return b;
        case 2: {
            const int slot = std::max(1, std::min(kVcoProfiles, ivalue(pProfile)));
            const VcoProfile &p = fProfiles[size_t(slot - 1)];
            if (!p.used) return "profile " + std::to_string(slot) + " is empty: 1 V/oct (calibrate, or " + vcoProfilesPath() + ")";
            std::snprintf(b, sizeof b, "%.4f V/oct, %.2f Hz at 0 V, measured on %s%s", p.voltsPerOct, p.hzAt0V,
                          p.socket > 0 ? socketName(p.socket).c_str() : "?",
                          ivalue(pProfileState) == kProfileOtherSocket ? "  -  Pitch Out is another socket" : "");
            return b;
        }
        default: return "1 V/oct (the socket's calibration from maquina-cv.conf only)";
        }
    }

    void modColumn(const char *title, int src, int cc, int slew, int range, int out, float x)
    {
        textAt(x, kTop + 36, 228, [title] { return std::string(title); }, 12.f).textColor = [] { return kOrange; };
        menu(src, "Source", x, kTop + 72, 140);
        box(cc, "CC", x + 152, kTop + 72, 76, [](float v) { return fmtNum(v, "%.0f"); });
        knob(slew, "Slew", x + 60, kTop + 160, 40);
        menu(range, "Range", x, kTop + 222, 108);
        menu(out, "CV Out", x + 116, kTop + 222, 112);
        ownerLine(out, x + 116, kTop + 250);
    }

    VcoProfiles fProfiles{};
    VcoNames fNames{};
    std::chrono::steady_clock::time_point fProfilesRead{};

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvVoiceUI)
};

UI *createUI() { return new CvVoiceUI(); }

END_NAMESPACE_DISTRHO
