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
        caption(846, kTop + 124, "Profile"); // the profile bar: drawExtras / overlayMouse
        seg(pProfileTune, "Tune Root", 846, kTop + 200, 104, {"OFF", "ON"});
        seg(pCalibrate, "Calibrate", 960, kTop + 200, 104, {"OFF", "RUN"});
        Ctl &info = textAt(596, kTop + 262, 468, [this] { return calShown() ? calInfo() : tuningInfo(); });
        info.textColor = [this] {
            if (calShown()) return ivalue(pCalState) >= int(CalState::NoSignal) ? kWarn : kOrange;
            return ivalue(pProfileState) >= kProfileEmpty ? kWarn : Rgb {0x7d, 0x86, 0x92};
        };
        inTab(-1, -1);
    }

protected:
    // ================================================ VCO profiles: header bar + panel
    // TUNE tab:  Profile [‹] [ 1  Mother-32 ▾ ] [›] [SAVE]
    // ‹ › step through the used slots (Tuning -> VCO); the name opens the panel:
    // 16 slots (2 x 8) with name, V/oct, Hz at 0 V, socket; click = load,
    // pen = rename (type, Enter / Esc), bin = clear (click twice). SAVE opens the
    // panel in save mode: click a slot to store the current tuning there.
    static constexpr float kBarY = kTop + 140, kBarH = 26;
    static constexpr float kPrevX = 846, kNameX = 872, kNameW = 120, kNextX = 994, kSaveX = 1020, kBtnW = 24, kSaveW = 44;
    static constexpr float kPanX = 24, kPanY = kHeaderH + 6, kPanW = kWidth - 48, kPanH = 340;
    static constexpr float kRowY = kPanY + 44, kRowH = 30, kColW = (kPanW - 36) / 2;
    enum class Panel { Closed, Load, Save };

    static bool hit(float mx, float my, float x, float y, float w, float h) { return mx >= x && mx < x + w && my >= y && my < y + h; }
    bool tuneTabOpen() const { return openTab(0) == 4; }
    int profileSlot() const { return std::max(1, std::min(kVcoProfiles, ivalue(pProfile))); }
    void rowRect(int slot, float &x, float &y) const
    {
        x = kPanX + 12 + float((slot - 1) / 8) * (kColW + 12);
        y = kRowY + float((slot - 1) % 8) * kRowH;
    }
    std::string slotName(int slot) const
    {
        const std::string &n = fNames[size_t(slot - 1)];
        return !n.empty() ? n : fProfiles[size_t(slot - 1)].used ? "VCO " + std::to_string(slot) : "(empty)";
    }

    bool overlayOpen() const override { return fPanel != Panel::Closed; }

    void drawExtras() override
    {
        if (!fPanelHookDone) { // test hook (screenshots): MAQUINA_CV_PANEL=load|save opens the profile panel
            fPanelHookDone = true;
            if (const char *e = std::getenv("MAQUINA_CV_PANEL")) fPanel = !std::strcmp(e, "save") ? Panel::Save : Panel::Load;
        }
        refreshProfiles();
        const int cur = profileSlot();
        const bool vco = ivalue(pTuning) == int(TuningMode::Vco);
        if (!tuneTabOpen() && fPanel == Panel::Closed) return;
        // ---- the bar (TUNE tab)
        drawChromeButton(*this, kPrevX, kBarY, kBtnW, kBarH, "\xe2\x80\xb9", false);
        drawChromeButton(*this, kNextX, kBarY, kBtnW, kBarH, "\xe2\x80\xba", false);
        drawChromeButton(*this, kSaveX, kBarY, kSaveW, kBarH, "SAVE", fPanel == Panel::Save);
        beginPath();
        roundedRect(kNameX + 0.5f, kBarY + 0.5f, kNameW - 1, kBarH - 1, 6);
        fillColor(rgba(kChromeWell));
        fill();
        strokeColor(rgba(fPanel == Panel::Load ? kOrange : kChromeBtnLine));
        strokeWidth(1);
        stroke();
        const float my = kBarY + kBarH / 2 + 1;
        beginPath(); // ▾
        moveTo(kNameX + kNameW - 18, my - 3);
        lineTo(kNameX + kNameW - 10, my - 3);
        lineTo(kNameX + kNameW - 14, my + 2);
        closePath();
        fillColor(rgba(kChromeText2));
        fill();
        mono(kNameX + 8, my, fitMono(std::to_string(cur) + " " + slotName(cur), kNameW - 30, 12.f), ALIGN_LEFT,
             vco ? kChromeText : kChromeText2, 12);
        if (fPanel == Panel::Closed) return;

        // ---- panel
        boxShadow(*this, kPanX, kPanY, kPanW, kPanH, 6, 8, 24, 160);
        beginPath();
        roundedRect(kPanX, kPanY, kPanW, kPanH, 6);
        fillColor(rgba({0x17, 0x18, 0x1a}));
        fill();
        strokeColor(rgba({0x3a, 0x3b, 0x3f}));
        strokeWidth(1);
        stroke();
        label(kPanX + 14, kPanY + 20, fPanel == Panel::Save ? "Save tuning to profile" : "VCO profiles", ALIGN_LEFT, kOrange, 12);
        mono(kPanX + kPanW - 40, kPanY + 20, fitMono(vcoProfilesPath(), 520, 10.f), ALIGN_RIGHT, kDimText, 10);
        drawChromeButton(*this, kPanX + kPanW - 32, kPanY + 8, 24, 24, "\xc3\x97", false);
        for (int s = 1; s <= kVcoProfiles; ++s) {
            float x, y;
            rowRect(s, x, y);
            const VcoProfile &p = fProfiles[size_t(s - 1)];
            const bool sel = s == cur, editing = s == fEdit.target, armed = s == fArmSlot;
            beginPath();
            roundedRect(x, y + 2, kColW, kRowH - 4, 4);
            fillColor(rgba(sel && fPanel == Panel::Load ? Rgb {0x2e, 0x26, 0x1c} : Rgb {0x1f, 0x22, 0x27}));
            fill();
            if (sel || armed) {
                strokeColor(rgba(armed ? kWarn : kOrange));
                strokeWidth(1);
                stroke();
            }
            const float cy = y + kRowH / 2;
            mono(x + 10, cy, std::to_string(s), ALIGN_LEFT, sel ? kOrange : kChromeText2, 12);
            if (editing) {
                beginPath();
                rect(x + 34, y + 5, 178, kRowH - 10);
                fillColor(rgba(kChromeWell));
                fill();
                mono(x + 38, cy, fitTail(fEdit.text + "_", 170), ALIGN_LEFT, kPrint, 12);
            } else
                mono(x + 38, cy, fitMono(slotName(s), 170, 12.f), ALIGN_LEFT, p.used || !fNames[size_t(s - 1)].empty() ? kChromeText : kDimText, 12);
            if (armed)
                mono(x + 218, cy, fPanel == Panel::Save ? "click again: overwrite" : "click bin again: clear", ALIGN_LEFT, kWarn, 11);
            else if (p.used) {
                char b[96];
                std::snprintf(b, sizeof b, "%.4f V/oct  %.2f Hz  %s", p.voltsPerOct, p.hzAt0V, p.socket > 0 ? socketName(p.socket).c_str() : "");
                mono(x + 218, cy, fitMono(b, kColW - 218 - 58, 11.f), ALIGN_LEFT, kChromeText2, 11);
            }
            drawPen(x + kColW - 44, cy, editing ? kOrange : kChromeText2); // rename
            if (p.used || !fNames[size_t(s - 1)].empty())
                mono(x + kColW - 16, cy, "\xc3\x97", ALIGN_CENTER, armed && fPanel == Panel::Load ? kWarn : kChromeText2, 14); // × clear
        }
        mono(kPanX + 14, kPanY + kPanH - 16,
             fPanel == Panel::Save ? "click a slot: stores the current tuning (Default, Manual or VCO) there, on Pitch Out's socket"
                                   : "click: load (Tuning -> VCO)    pen: rename    \xc3\x97: clear    Esc: close",
             ALIGN_LEFT, kDimText, 11);
    }

    bool overlayMouse(float mx, float my) override
    {
        if (fPanel == Panel::Closed) {
            if (!tuneTabOpen()) return false;
            if (hit(mx, my, kPrevX, kBarY, kBtnW, kBarH)) { step(-1); return true; }
            if (hit(mx, my, kNextX, kBarY, kBtnW, kBarH)) { step(+1); return true; }
            if (hit(mx, my, kNameX, kBarY, kNameW, kBarH)) { togglePanel(Panel::Load); return true; }
            if (hit(mx, my, kSaveX, kBarY, kSaveW, kBarH)) { togglePanel(Panel::Save); return true; }
            return false;
        }
        if (!hit(mx, my, kPanX, kPanY, kPanW, kPanH) || hit(mx, my, kPanX + kPanW - 32, kPanY + 8, 24, 24)) {
            closePanel();
            return true; // the click that closes does nothing else
        }
        for (int s = 1; s <= kVcoProfiles; ++s) {
            float x, y;
            rowRect(s, x, y);
            if (!hit(mx, my, x, y, kColW, kRowH)) continue;
            if (fEdit.active() && fEdit.target != s) commitName();
            const bool hasData = fProfiles[size_t(s - 1)].used || !fNames[size_t(s - 1)].empty();
            if (mx >= x + kColW - 58 && mx < x + kColW - 30) { // rename
                if (fEdit.target != s) { fEdit.start(s, fNames[size_t(s - 1)]); fArmSlot = 0; }
            } else if (mx >= x + kColW - 30 && hasData && fPanel == Panel::Load) { // clear
                if (fArmSlot == s) { clearSlot(s); fArmSlot = 0; }
                else fArmSlot = s;
            } else if (fEdit.target == s) {
                // a click in the name being edited: keep editing
            } else if (fPanel == Panel::Save) {
                if (fProfiles[size_t(s - 1)].used && fArmSlot != s) fArmSlot = s;
                else { saveTuning(s); fArmSlot = 0; }
            } else {
                fArmSlot = 0;
                if (fProfiles[size_t(s - 1)].used) loadSlot(s);
            }
            repaint();
            return true;
        }
        if (fEdit.active()) commitName();
        fArmSlot = 0;
        repaint();
        return true;
    }

    bool onCharacterInput(const CharacterInputEvent &ev) override
    {
        if (!fEdit.active()) return CvEditor::onCharacterInput(ev);
        fEdit.character(ev);
        repaint();
        return true;
    }

    bool onKeyboard(const KeyboardEvent &ev) override
    {
        if (fPanel == Panel::Closed) return CvEditor::onKeyboard(ev);
        if (fEdit.active()) {
            const int k = fEdit.key(ev);
            if (k == 1) commitName();
            else if (k == 2) fEdit.stop();
        } else if (ev.press && ev.key == kKeyEscape) closePanel();
        repaint();
        return true;
    }

    // ---- presets: settings only (no sockets, MIDI channel, tuning or calibration)
    const char *presetId() const override { return "cv-voice"; }
    bool presetParam(int p) const override
    {
        switch (p) {
        case pChannel: case pRootNote: case pTuning: case pScaleTrim: case pTuneOffset: case pProfile: case pProfileTune:
        case pCalibrate: return false;
        default: return CvEditor::presetParam(p);
        }
    }
    void presetPanelOpening() override { closePanel(); }

    void togglePanel(Panel p)
    {
        if (fPanel == p) { closePanel(); return; }
        if (fEdit.active()) commitName();
        closePresetPanel();
        fPanel = p;
        fArmSlot = 0;
        fProfilesRead = {};
        repaint();
    }
    void closePanel()
    {
        if (fEdit.active()) commitName();
        fPanel = Panel::Closed;
        fArmSlot = 0;
        repaint();
    }

    void loadSlot(int s)
    {
        setParam(pProfile, float(s));
        setParam(pTuning, float(int(TuningMode::Vco)));
    }

    // ‹ ›: the previous / next used slot
    void step(int dir)
    {
        refreshProfiles();
        int s = profileSlot();
        for (int i = 0; i < kVcoProfiles; ++i) {
            s = (s - 1 + dir + kVcoProfiles) % kVcoProfiles + 1;
            if (fProfiles[size_t(s - 1)].used) { loadSlot(s); return; }
        }
    }

    // the current tuning as a profile: Default = 1 V/oct, Manual = its trims,
    // VCO = a copy of the current profile; 0 V = the Root Note's pitch.
    void saveTuning(int s)
    {
        VcoProfiles profiles;
        VcoNames names;
        loadVcoProfiles(profiles, &names);
        VcoProfile p;
        p.used = true;
        const float rootHz = noteHz(float(ivalue(pRootNote)));
        switch (TuningMode(ivalue(pTuning))) {
        case TuningMode::Manual: {
            p.voltsPerOct = (1200.f + value(pScaleTrim)) / 1200.f;
            p.hzAt0V = rootHz * std::exp2(-(value(pTuneOffset) / 1200.f) / p.voltsPerOct);
            break;
        }
        case TuningMode::Vco: p = profiles[size_t(profileSlot() - 1)]; break;
        default: p.voltsPerOct = 1.f; p.hzAt0V = rootHz; break;
        }
        if (!p.used) return; // VCO mode on an empty slot: nothing to copy
        p.socket = ivalue(pPitchOut) > 0 ? ivalue(pPitchOut) : p.socket;
        const std::string from = names[size_t(profileSlot() - 1)];
        profiles[size_t(s - 1)] = p;
        if (names[size_t(s - 1)].empty())
            names[size_t(s - 1)] = TuningMode(ivalue(pTuning)) == TuningMode::Vco && !from.empty() ? from + " copy" : "VCO " + std::to_string(s);
        writeProfiles(profiles, names);
        fEdit.start(s, names[size_t(s - 1)]); // name it right away
        setParam(pProfile, float(s));
    }

    void clearSlot(int s)
    {
        VcoProfiles profiles;
        VcoNames names;
        loadVcoProfiles(profiles, &names);
        profiles[size_t(s - 1)] = VcoProfile{};
        names[size_t(s - 1)].clear();
        writeProfiles(profiles, names);
    }

    void commitName()
    {
        const int s = fEdit.target;
        const std::string typed = fEdit.text;
        fEdit.stop();
        if (s <= 0) return;
        std::string n = typed;
        for (char &c : n) if (c == '\n' || c == '\r') c = ' ';
        while (!n.empty() && n.back() == ' ') n.pop_back();
        while (!n.empty() && n.front() == ' ') n.erase(0, 1);
        VcoProfiles profiles;
        VcoNames names;
        loadVcoProfiles(profiles, &names);
        if (names[size_t(s - 1)] == n) return;
        names[size_t(s - 1)] = n;
        writeProfiles(profiles, names);
    }

    // one file for every CV Voice (all tracks); each reloads it when it changes
    void writeProfiles(const VcoProfiles &profiles, const VcoNames &names)
    {
        if (!saveVcoProfiles(profiles, names)) d_stderr2("CV Voice: could not write %s", vcoProfilesPath().c_str());
        fProfiles = profiles;
        fNames = names;
        fProfilesRead = std::chrono::steady_clock::now();
        repaint();
    }

    Panel fPanel = Panel::Closed;
    bool fPanelHookDone = false;
    int fArmSlot = 0;  // > 0: a clear / overwrite waiting for its second click
    LineEdit fEdit; // target: the profile slot being renamed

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

    // Calibration progress / result while Calibrate is on (or a run is going).
    bool calShown() const { return ivalue(pCalibrate) != 0 || ivalue(pCalState) == int(CalState::Running); }

    std::string calInfo()
    {
        char b[200];
        const int slot = std::max(1, std::min(kVcoProfiles, ivalue(pProfile)));
        switch (CalState(ivalue(pCalState))) {
        case CalState::Running:
            std::snprintf(b, sizeof b, "calibrating %s: step %d/%d  %s", socketName(ivalue(pPitchOut)).c_str(), ivalue(pCalStep),
                          kCalSteps, value(pCalHz) > 0.f ? fmtNum(value(pCalHz), "%.1f Hz").c_str() : "");
            return b;
        case CalState::Done:
            refreshProfiles();
            std::snprintf(b, sizeof b, "done: %.4f V/oct, %.2f Hz at 0 V - Calibrate off", fProfiles[size_t(slot - 1)].voltsPerOct,
                          fProfiles[size_t(slot - 1)].hzAt0V);
            return b;
        case CalState::NoSignal: return "no signal on VCO In (sidechain)";
        case CalState::Unstable: return "no steady pitch - check the VCO";
        case CalState::OutOfRange: return "pitch does not follow the CV - check the patch";
        default: return "RUN: sweep Pitch Out, listen on VCO In, save profile " + std::to_string(slot);
        }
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
            if (!p.used) return "profile " + std::to_string(slot) + " is empty: 1 V/oct until calibrated";
            std::snprintf(b, sizeof b, "%.4f V/oct, %.2f Hz at 0 V, %s%s", p.voltsPerOct, p.hzAt0V,
                          p.socket > 0 ? socketName(p.socket).c_str() : "?",
                          ivalue(pProfileState) == kProfileOtherSocket ? " (not Pitch Out!)" : "");
            return b;
        }
        default: return "1 V/oct (socket calibration only)";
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
