// UI.cpp - Interactive NanoVG Ensoniq ASR-10 rack UI for Maquina ASR.
// Brushed dark anodized aluminum Maquina chassis with glowing 22-char VFD/LCD,
// authentic ASR-10 annunciators, Track 1-8 dual LEDs, Volume & Data Entry faders,
// Input Level knob + stereo peak meters, Patch Select, full panel buttons,
// keyboard shortcuts, and native file browser for Floppy / EFE / SCSI / State files.
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPluginInfo.h"
#include "DistrhoUI.hpp"
#include "AsrParams.hpp"
#include "EnsoniqHost.hpp"
#include "input_level.h"

#include "../../../common/ui/fonts/IBMPlexMono/IBMPlexMono-Medium.ttf.hpp"
#include "../../../common/ui/fonts/IBMPlexMono/IBMPlexMono-SemiBold.ttf.hpp"
#include "../../../common/ui/fonts/ChakraPetch/ChakraPetch-SemiBold.subset.ttf.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

using namespace maquina::ensoniq;

namespace {

constexpr float kBaseW = 1040.0f;
constexpr float kBaseH = 380.0f;

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool hit(float px, float py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

struct PanelBtn {
    int code;           // Btn::* code (or negative for UI actions)
    const char* label;
    const char* sub;    // secondary printed legend (optional)
    Rect r;
    int style;          // 0=normal, 1=mode/blue, 2=track, 3=rec, 4=confirm, 5=audio
    int trackIdx;       // 0..7 for track LEDs, -1 otherwise
};

enum UiAction : int {
    kActLoadDisk = -1,
    kActEject    = -2,
    kActFxBypass = -3,
    kActAuxSplit = -4,
    kActColor    = -5,
    kActReset    = -6,
    kActPatchL   = -7,
    kActPatchR   = -8,
};

struct VfdTheme {
    const char* name;
    Color bg;
    Color text;
    Color glow;
    Color dim;
    Color accent;
};

inline Color rgba(int r, int g, int b, int a) noexcept
{
    return Color(r, g, b, static_cast<float>(a) / 255.0f);
}

const VfdTheme kVfdThemes[3] = {
    { "VFD", Color(8, 17, 20),  Color(92, 245, 224), rgba(40, 220, 205, 85), Color(25, 58, 56), Color(74, 178, 226) },
    { "LCD", Color(26, 13, 44), Color(214, 170, 255), rgba(165, 95, 255, 80), Color(58, 34, 88), Color(176, 128, 242) },
    { "AMB", Color(22, 13, 6),  Color(255, 188, 72), rgba(255, 145, 30, 80), Color(66, 40, 16), Color(236, 152, 58) },
};

} // namespace

class MaquinaAsrUI final : public UI {
public:
    MaquinaAsrUI()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT)
    {
        std::memset(fParams, 0, sizeof(fParams));
        fParams[kParamVolume]     = 98.0f;
        fParams[kParamInputLevel] = 66.7f;
        fParams[kParamDataEntry]  = 50.0f;
        fParams[kParamTrack]      = 1.0f;
        fParams[kParamFastDisk]   = 1.0f;
        fParams[kParamAutoSleep]  = 1.0f;

        createFontFromMemory("mono", k_font_ibmplexmono_medium, k_font_ibmplexmono_medium_size, false);
        createFontFromMemory("mono-sb", k_font_ibmplexmono_semibold, k_font_ibmplexmono_semibold_size, false);
        createFontFromMemory("print", k_font_chakrapetch_semibold, k_font_chakrapetch_semibold_size, false);

        buildLayout();
        if (EnsoniqHost* h = host())
            fSnap = h->snapshot();
    }

    ~MaquinaAsrUI() override
    {
        releaseHeldButton();
    }

protected:
    void parameterChanged(uint32_t index, float value) override
    {
        if (index < kParamCount) {
            fParams[index] = value;
            repaint();
        }
    }

    void stateChanged(const char*, const char*) override
    {
        repaint();
    }

    void uiIdle() override
    {
        const auto now = std::chrono::steady_clock::now();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - fStart).count();
        fBlinkOn = ((ms / 280) & 1) == 0;

        if (EnsoniqHost* h = host()) {
            fSnap = h->snapshot();
            repaint();
        }
    }

    void uiFileBrowserSelected(const char* filename) override
    {
        if (!filename || !filename[0]) return;
        setState("disk", filename);
        if (EnsoniqHost* h = host()) {
            if (h->currentDiskPath() != filename)
                h->loadFile(filename);
            // Automatically scan the newly inserted floppy/EFE on the ASR-10 VFD
            // so the user immediately sees the instruments instead of the stale boot message.
            std::string ext = std::filesystem::u8path(filename).extension().u8string();
            for (char& c : ext)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (ext != ".asrstate" && ext != ".state")
                h->tapButton(Btn::kLoad);
            fSnap = h->snapshot();
        }
        repaint();
    }

    bool onMouse(const MouseEvent& ev) override
    {
        const float sx = static_cast<float>(getWidth()) / kBaseW;
        const float sy = static_cast<float>(getHeight()) / kBaseH;
        const float x = static_cast<float>(ev.pos.getX()) / std::max(0.01f, sx);
        const float y = static_cast<float>(ev.pos.getY()) / std::max(0.01f, sy);

        if (!ev.press) {
            releaseHeldButton();
            if (fDragKind != kDragNone) {
                if (fDragKind == kDragVol)   editParameter(kParamVolume, false);
                if (fDragKind == kDragData)  editParameter(kParamDataEntry, false);
                if (fDragKind == kDragInput) editParameter(kParamInputLevel, false);
                fDragKind = kDragNone;
            }
            repaint();
            return true;
        }

        // Check faders & input knob
        if (fVolTrack.hit(x, y)) {
            if (ev.button == 3 || isDoubleClick(1)) {
                updateParam(kParamVolume, 98.0f);
                return true;
            }
            fDragKind = kDragVol;
            editParameter(kParamVolume, true);
            setFaderFromY(kParamVolume, fVolTrack, y);
            return true;
        }
        if (fDataTrack.hit(x, y)) {
            if (ev.button == 3 || isDoubleClick(2)) {
                updateParam(kParamDataEntry, 50.0f);
                return true;
            }
            fDragKind = kDragData;
            editParameter(kParamDataEntry, true);
            setFaderFromY(kParamDataEntry, fDataTrack, y);
            return true;
        }
        if (fInputKnob.hit(x, y)) {
            if (ev.button == 3 || isDoubleClick(3)) {
                updateParam(kParamInputLevel, 66.7f);
                return true;
            }
            fDragKind = kDragInput;
            fDragStartY = y;
            fDragStartVal = fParams[kParamInputLevel];
            editParameter(kParamInputLevel, true);
            return true;
        }

        // Check header action buttons
        for (const auto& b : fHeaderBtns) {
            if (!b.r.hit(x, y)) continue;
            handleUiAction(b.code);
            return true;
        }

        // Check Patch Select buttons
        for (const auto& b : fPatchBtns) {
            if (!b.r.hit(x, y)) continue;
            handleUiAction(b.code);
            return true;
        }

        // Check hardware panel buttons
        for (const auto& b : fPanelBtns) {
            if (!b.r.hit(x, y)) continue;
            // Right-click on Up or Down = press both together (ASR-10 mid-value jump!)
            if (ev.button == 3 && (b.code == Btn::kUp || b.code == Btn::kDown)) {
                if (EnsoniqHost* h = host()) {
                    h->button(Btn::kUp, true);
                    h->button(Btn::kDown, true);
                    fHeldCode = Btn::kUp;
                    fHeldCode2 = Btn::kDown;
                }
                repaint();
                return true;
            }
            if (EnsoniqHost* h = host()) {
                h->button(b.code, true);
                fHeldCode = b.code;
                fHeldCode2 = -1;
            }
            repaint();
            return true;
        }

        return false;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        if (fDragKind == kDragNone) return false;
        const float sy = static_cast<float>(getHeight()) / kBaseH;
        const float y = static_cast<float>(ev.pos.getY()) / std::max(0.01f, sy);

        if (fDragKind == kDragVol) {
            setFaderFromY(kParamVolume, fVolTrack, y);
        } else if (fDragKind == kDragData) {
            setFaderFromY(kParamDataEntry, fDataTrack, y);
        } else if (fDragKind == kDragInput) {
            const float delta = (fDragStartY - y) * 0.65f;
            updateParam(kParamInputLevel, std::clamp(fDragStartVal + delta, 0.0f, 100.0f));
        }
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float sx = static_cast<float>(getWidth()) / kBaseW;
        const float sy = static_cast<float>(getHeight()) / kBaseH;
        const float x = static_cast<float>(ev.pos.getX()) / std::max(0.01f, sx);
        const float y = static_cast<float>(ev.pos.getY()) / std::max(0.01f, sy);
        const float d = static_cast<float>(ev.delta.getY()) * 3.0f;

        if (fVolTrack.hit(x, y)) {
            updateParam(kParamVolume, std::clamp(fParams[kParamVolume] + d, 0.0f, 100.0f));
            return true;
        }
        if (fDataTrack.hit(x, y)) {
            updateParam(kParamDataEntry, std::clamp(fParams[kParamDataEntry] + d, 0.0f, 100.0f));
            return true;
        }
        if (fInputKnob.hit(x, y)) {
            updateParam(kParamInputLevel, std::clamp(fParams[kParamInputLevel] + d, 0.0f, 100.0f));
            return true;
        }
        return false;
    }

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        int code = -1;
        switch (ev.key) {
        case kKeyUp:    code = Btn::kUp; break;
        case kKeyDown:  code = Btn::kDown; break;
        case kKeyLeft:  code = Btn::kLeft; break;
        case kKeyRight: code = Btn::kRight; break;
        case '\r': case '\n': code = Btn::kEnter; break;
        case 27:        code = Btn::kCancel; break;
        case ' ':       code = Btn::kPlay; break;
        case '1': case '2': case '3': case '4':
        case '5': case '6': case '7': case '8':
            code = Btn::kTrack[ev.key - '1'];
            break;
        case 'l': case 'L': code = Btn::kLoad; break;
        case 'e': case 'E': code = Btn::kEdit; break;
        case 'c': case 'C': code = Btn::kCommand; break;
        case 'g': case 'G': code = Btn::kInst; break;
        case 'h': case 'H': code = Btn::kSeqSong; break;
        case 'j': case 'J': code = Btn::kSysMidi; break;
        case 'k': case 'K': code = Btn::kEffects; break;
        case 'r': case 'R': code = Btn::kRecord; break;
        case 's': case 'S': code = Btn::kStop; break;
        case 'n': case 'N': code = Btn::kAudioA; break;
        case 'm': case 'M': code = Btn::kAudioB; break;
        default: break;
        }
        if (code >= 0) {
            if (EnsoniqHost* h = host())
                h->button(code, ev.press);
            return true;
        }
        return false;
    }

    void onNanoDisplay() override
    {
        const float w = static_cast<float>(getWidth());
        const float h = static_cast<float>(getHeight());
        const VfdTheme& th = kVfdThemes[fThemeIdx % 3];

        save();
        scale(w / kBaseW, h / kBaseH);

        // ---- Brushed dark anodized aluminum chassis
        Paint bg = linearGradient(0, 0, 0, kBaseH, Color(26, 28, 32), Color(14, 15, 18));
        beginPath();
        rect(0, 0, kBaseW, kBaseH);
        fillPaint(bg);
        fill();

        // Subtle horizontal brushed-metal lines
        strokeColor(rgba(255, 255, 255, 6));
        strokeWidth(1.0f);
        for (float y = 2.0f; y < kBaseH; y += 3.0f) {
            beginPath();
            moveTo(0, y);
            lineTo(kBaseW, y);
            stroke();
        }

        // Top metallic highlight bevel
        beginPath();
        moveTo(0, 1); lineTo(kBaseW, 1);
        strokeColor(rgba(255, 255, 255, 28));
        strokeWidth(1.5f);
        stroke();

        // ---- Header strip
        beginPath();
        rect(0, 0, kBaseW, 44);
        fillColor(rgba(11, 12, 15, 210));
        fill();
        beginPath();
        moveTo(0, 44); lineTo(kBaseW, 44);
        strokeColor(rgba(255, 255, 255, 18));
        strokeWidth(1.0f);
        stroke();

        // Brand title
        fontFace("print");
        fontSize(19.0f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(Color(235, 238, 242));
        text(18, 22, "MAQUINA ASR", nullptr);

        fontFace("mono");
        fontSize(10.5f);
        fillColor(th.accent);
        text(154, 23, "ENSONIQ ASR-10", nullptr);

        // Status pill (OS 3.53 / SLEEP / NO ROM)
        {
            const bool ok = fSnap.booted;
            const bool slp = fSnap.sleeping;
            const char* tag = !ok ? "NO ROM" : (slp ? "SLEEP" : "OS 3.53");
            const Color c = !ok ? Color(235, 72, 68) : (slp ? Color(140, 155, 170) : Color(76, 224, 156));
            beginPath();
            roundedRect(268, 12, 68, 20, 4);
            fillColor(Color(c.red, c.green, c.blue, 0.14f));
            fill();
            strokeColor(Color(c.red, c.green, c.blue, 0.55f));
            strokeWidth(1.0f);
            stroke();
            fontFace("mono-sb");
            fontSize(10.0f);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(c);
            text(268 + 34, 22, tag, nullptr);
        }

        // Header action buttons
        for (const auto& b : fHeaderBtns) {
            bool active = false;
            const char* lbl = b.label;
            if (b.code == kActFxBypass) {
                active = fParams[kParamFxBypass] >= 0.5f;
                lbl = active ? "FX: BYP" : "FX: ON";
            } else if (b.code == kActAuxSplit) {
                active = fParams[kParamAuxSplit] >= 0.5f;
                lbl = active ? "OUT: SPLIT" : "OUT: MAIN";
            } else if (b.code == kActColor) {
                lbl = th.name;
            }
            drawPillButton(b.r, lbl, active, b.code == kActLoadDisk ? th.accent : Color(190, 198, 208));
        }

        // ---- Left section frame: Faders, Input Level & Patch Select
        drawSectionBox({ 14, 54, 214, 294 }, "CONTROLS");
        drawFader(fVolTrack, fParams[kParamVolume] / 100.0f, "VOL", th.accent);
        drawFader(fDataTrack, fParams[kParamDataEntry] / 100.0f, "DATA", th.accent);
        drawInputKnobAndMeters(th);

        // Patch Select L / R buttons
        fontFace("mono");
        fontSize(9.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(Color(150, 158, 170));
        text(171, 292, "PATCH SELECT", nullptr);
        for (int i = 0; i < 2; ++i) {
            const auto& b = fPatchBtns[i];
            const bool lit = fSnap.patchSelect[i];
            drawHardwareButton(b.r, b.label, nullptr, lit, lit ? th.accent : Color(0, 0, 0, 0), 0, th);
        }

        // ---- Center section: VFD Display + Edit Keypad + Mode + Tracks 1-8
        drawVfdDisplay(th);

        // Section separators for keypad & mode/tracks
        drawSectionLabel(240, 162, "EDIT PAGES", th.accent);
        drawSectionLabel(456, 162, "SYSTEM / MODE", th.accent);
        drawSectionLabel(456, 260, "INSTRUMENTS / TRACKS", Color(210, 214, 222));

        // Right section: Transport & Navigation
        drawSectionBox({ 798, 54, 228, 294 }, "SEQ / NAV");

        // Draw all hardware buttons
        for (const auto& b : fPanelBtns) {
            const bool down = (fHeldCode == b.code) || (fHeldCode2 == b.code);
            Color led(0, 0, 0, 0);
            if (b.code == Btn::kAudioA) {
                led = fSnap.audioLed[2] ? Color(255, 68, 64) : (fSnap.audioLed[0] ? Color(250, 205, 58) : Color(0, 0, 0, 0));
            } else if (b.code == Btn::kAudioB) {
                led = fSnap.audioLed[3] ? Color(255, 68, 64) : (fSnap.audioLed[1] ? Color(250, 205, 58) : Color(0, 0, 0, 0));
            } else if (b.code == Btn::kPlay && fSnap.ind3[12]) {
                led = Color(68, 232, 130);
            } else if (b.code == Btn::kRecord && fSnap.ind3[3]) {
                led = Color(248, 66, 60);
            }
            if (b.trackIdx >= 0) {
                drawTrackButton(b, down, th);
            } else {
                drawHardwareButton(b.r, b.label, b.sub, down, led, b.style, th);
            }
        }

        // ---- Footer status bar
        beginPath();
        rect(0, 354, kBaseW, 26);
        fillColor(rgba(9, 10, 12, 220));
        fill();
        beginPath();
        moveTo(0, 354); lineTo(kBaseW, 354);
        strokeColor(rgba(255, 255, 255, 16));
        strokeWidth(1.0f);
        stroke();

        fontFace("mono");
        fontSize(10.0f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        if (!fSnap.errorText.empty()) {
            fillColor(Color(248, 96, 88));
            text(16, 367, fSnap.errorText.c_str(), nullptr);
        } else {
            std::string foot = fSnap.statusText.empty() ? "Ready" : fSnap.statusText;
            if (!fSnap.floppyPath.empty()) {
                foot += "  |  Disk: " + std::filesystem::u8path(fSnap.floppyPath).filename().u8string();
            }
            fillColor(Color(168, 176, 188));
            text(16, 367, foot.c_str(), nullptr);
        }

        textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
        fillColor(Color(102, 110, 122));
        text(kBaseW - 16, 367, "Keys: 1-8 Tracks | L/E/C/G/H/J/K | Arrows | Enter/Esc | Space Play", nullptr);

        restore();
    }

private:
    enum DragKind { kDragNone = 0, kDragVol, kDragData, kDragInput };

    EnsoniqHost* host() const noexcept
    {
        return getAsrHostFromPluginPtr(getPluginInstancePointer());
    }

    bool isDoubleClick(int id)
    {
        const auto now = std::chrono::steady_clock::now();
        const auto dt = std::chrono::duration_cast<std::chrono::milliseconds>(now - fLastClickTime).count();
        const bool dbl = (id == fLastClickId && dt < 320);
        fLastClickTime = now;
        fLastClickId = dbl ? -1 : id;
        return dbl;
    }

    void updateParam(uint32_t idx, float val)
    {
        fParams[idx] = val;
        setParameterValue(idx, val);
        repaint();
    }

    void setFaderFromY(uint32_t idx, const Rect& track, float y)
    {
        const float top = track.y + 12.0f;
        const float bot = track.y + track.h - 12.0f;
        const float norm = std::clamp((bot - y) / std::max(1.0f, bot - top), 0.0f, 1.0f);
        updateParam(idx, norm * 100.0f);
    }

    void releaseHeldButton()
    {
        if (EnsoniqHost* h = host()) {
            if (fHeldCode >= 0) h->button(fHeldCode, false);
            if (fHeldCode2 >= 0) h->button(fHeldCode2, false);
        }
        fHeldCode = -1;
        fHeldCode2 = -1;
    }

    void handleUiAction(int act)
    {
        switch (act) {
        case kActLoadDisk: {
#if DISTRHO_UI_FILE_BROWSER
            FileBrowserOptions opts;
            opts.title = "Load ASR-10 Floppy (.img/.ede/.hfe), Instrument (.efe/.efa), or State";
            if (const char* home = std::getenv("HOME")) {
                std::error_code ec;
                const auto docDir = std::filesystem::u8path(home) / "Documents/Maquina_ASR_Transwaves";
                const auto dataDir = std::filesystem::u8path(home) / ".local/share/maquina/asr10";
                if (std::filesystem::is_directory(docDir, ec)) {
                    fLastBrowserDir = docDir.u8string();
                    opts.startDir = fLastBrowserDir.c_str();
                } else if (std::filesystem::is_directory(dataDir, ec)) {
                    fLastBrowserDir = dataDir.u8string();
                    opts.startDir = fLastBrowserDir.c_str();
                }
            }
            openFileBrowser(opts);
#endif
            break;
        }
        case kActEject:
            if (EnsoniqHost* h = host()) h->ejectDisk();
            break;
        case kActFxBypass:
            updateParam(kParamFxBypass, fParams[kParamFxBypass] >= 0.5f ? 0.0f : 1.0f);
            break;
        case kActAuxSplit:
            updateParam(kParamAuxSplit, fParams[kParamAuxSplit] >= 0.5f ? 0.0f : 1.0f);
            break;
        case kActColor:
            fThemeIdx = (fThemeIdx + 1) % 3;
            repaint();
            break;
        case kActReset:
            if (EnsoniqHost* h = host()) h->powerReset(false);
            break;
        case kActPatchL:
        case kActPatchR: {
            int cur = static_cast<int>(std::lround(fParams[kParamPatchSelect]));
            const int bit = (act == kActPatchL) ? 1 : 2;
            cur ^= bit;
            updateParam(kParamPatchSelect, static_cast<float>(cur));
            break;
        }
        default: break;
        }
    }

    void buildLayout()
    {
        // Header utility buttons
        fHeaderBtns = {
            { kActLoadDisk, "LOAD DISK / EFE", nullptr, { 516, 10, 126, 24 }, 0, -1 },
            { kActEject,    "EJECT",           nullptr, { 648, 10,  58, 24 }, 0, -1 },
            { kActFxBypass, "FX: ON",          nullptr, { 712, 10,  72, 24 }, 0, -1 },
            { kActAuxSplit, "OUT: MAIN",       nullptr, { 790, 10,  88, 24 }, 0, -1 },
            { kActColor,    "VFD",             nullptr, { 884, 10,  56, 24 }, 0, -1 },
            { kActReset,    "RESET",           nullptr, { 946, 10,  78, 24 }, 0, -1 },
        };

        // Left controls
        fVolTrack  = {  28,  84, 34, 242 };
        fDataTrack = {  76,  84, 34, 242 };
        fInputKnob = { 132,  84, 78, 114 };

        fPatchBtns = {
            { kActPatchL, "L", nullptr, { 132, 304, 36, 30 }, 0, -1 },
            { kActPatchR, "R", nullptr, { 174, 304, 36, 30 }, 0, -1 },
        };

        // Edit page keypad (3x4 + Audio A/B)
        struct PadDef { int code; const char* lbl; const char* sub; };
        const PadDef pads[12] = {
            { Btn::kEnv1,     "ENV 1",  "1" }, { Btn::kEnv2,    "ENV 2",  "2" }, { Btn::kEnv3,    "ENV 3",  "3" },
            { Btn::kPitch,    "PITCH",  "4" }, { Btn::kFilter,  "FILTER", "5" }, { Btn::kAmp,     "AMP",    "6" },
            { Btn::kLfo,      "LFO",    "7" }, { Btn::kWave,    "WAVE",   "8" }, { Btn::kLayer,   "LAYER",  "9" },
            { Btn::kSample,   "SAMPLE", "*" }, { Btn::kTrack0,  "TRACK",  "0" }, { Btn::kFxSelect,"FX SEL", "#" },
        };
        for (int i = 0; i < 12; ++i) {
            const int c = i % 3, r = i / 3;
            fPanelBtns.push_back({
                pads[i].code, pads[i].lbl, pads[i].sub,
                { 240.0f + c * 68.0f, 174.0f + r * 33.0f, 64.0f, 28.0f }, 0, -1
            });
        }
        // Audio Track A / B under keypad
        fPanelBtns.push_back({ Btn::kAudioA, "AUDIO A", nullptr, { 240.0f, 309.0f, 96.0f, 32.0f }, 5, -1 });
        fPanelBtns.push_back({ Btn::kAudioB, "AUDIO B", nullptr, { 344.0f, 309.0f, 96.0f, 32.0f }, 5, -1 });

        // System / Mode row (Load, Cmd, Edit | Inst, Seq, Sys, FX)
        const PadDef modes[7] = {
            { Btn::kLoad,    "LOAD",  nullptr },
            { Btn::kCommand, "CMD",   nullptr },
            { Btn::kEdit,    "EDIT",  nullptr },
            { Btn::kInst,    "INST",  nullptr },
            { Btn::kSeqSong, "SEQ",   "SONG"  },
            { Btn::kSysMidi, "SYS",   "MIDI"  },
            { Btn::kEffects, "FX",    "EDIT"  },
        };
        for (int i = 0; i < 7; ++i) {
            const float gap = (i >= 3) ? 10.0f : 0.0f;
            fPanelBtns.push_back({
                modes[i].code, modes[i].lbl, modes[i].sub,
                { 456.0f + i * 45.5f + gap, 174.0f, 42.5f, 38.0f }, 1, -1
            });
        }

        // Instrument / Track 1-8 buttons
        static const char* kTrkLbl[8] = { "1", "2", "3", "4", "5", "6", "7", "8" };
        for (int i = 0; i < 8; ++i) {
            fPanelBtns.push_back({
                Btn::kTrack[i], kTrkLbl[i], nullptr,
                { 456.0f + i * 41.2f, 272.0f, 38.2f, 69.0f }, 2, i
            });
        }

        // Right column: Transport (REC / STOP / PLAY)
        fPanelBtns.push_back({ Btn::kRecord, "REC",  nullptr, { 812,  84, 64, 34 }, 3, -1 });
        fPanelBtns.push_back({ Btn::kStop,   "STOP", "CONT",  { 880,  84, 64, 34 }, 0, -1 });
        fPanelBtns.push_back({ Btn::kPlay,   "PLAY", nullptr, { 948,  84, 64, 34 }, 0, -1 });

        // Navigation cross (Up / Left / Down / Right)
        fPanelBtns.push_back({ Btn::kUp,    "UP",    "+",     { 880, 144, 64, 36 }, 0, -1 });
        fPanelBtns.push_back({ Btn::kLeft,  "LEFT",  "<",     { 812, 186, 64, 36 }, 0, -1 });
        fPanelBtns.push_back({ Btn::kDown,  "DOWN",  "-",     { 880, 186, 64, 36 }, 0, -1 });
        fPanelBtns.push_back({ Btn::kRight, "RIGHT", ">",     { 948, 186, 64, 36 }, 0, -1 });

        // Cancel / No and Enter / Yes
        fPanelBtns.push_back({ Btn::kCancel, "CANCEL", "NO",  { 812, 272, 96, 66 }, 4, -1 });
        fPanelBtns.push_back({ Btn::kEnter,  "ENTER",  "YES", { 916, 272, 96, 66 }, 4, -1 });
    }

    void drawSectionBox(const Rect& r, const char* title)
    {
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 6);
        fillColor(rgba(10, 11, 14, 150));
        fill();
        strokeColor(rgba(255, 255, 255, 20));
        strokeWidth(1.0f);
        stroke();

        fontFace("mono-sb");
        fontSize(9.5f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(Color(126, 134, 148));
        text(r.x + 10, r.y + 13, title, nullptr);
    }

    void drawSectionLabel(float x, float y, const char* title, Color c)
    {
        fontFace("mono-sb");
        fontSize(9.5f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(c);
        text(x, y, title, nullptr);
    }

    void drawPillButton(const Rect& r, const char* label, bool active, Color accent)
    {
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 4);
        fillColor(active ? Color(accent.red, accent.green, accent.blue, 0.22f) : Color(32, 35, 42));
        fill();
        strokeColor(active ? accent : rgba(255, 255, 255, 34));
        strokeWidth(1.0f);
        stroke();

        fontFace("mono-sb");
        fontSize(10.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(active ? accent : Color(216, 222, 232));
        text(r.x + r.w * 0.5f, r.y + r.h * 0.5f + 0.5f, label, nullptr);
    }

    void drawFader(const Rect& r, float norm, const char* label, Color accent)
    {
        const float cx = r.x + r.w * 0.5f;
        const float top = r.y + 12.0f;
        const float bot = r.y + r.h - 24.0f;

        // Tick marks
        strokeColor(rgba(255, 255, 255, 28));
        strokeWidth(1.0f);
        for (int i = 0; i <= 10; ++i) {
            const float ty = top + (bot - top) * (i / 10.0f);
            const float len = (i == 0 || i == 5 || i == 10) ? 7.0f : 4.0f;
            beginPath();
            moveTo(cx - 12.0f, ty); lineTo(cx - 12.0f + len, ty);
            moveTo(cx + 12.0f - len, ty); lineTo(cx + 12.0f, ty);
            stroke();
        }

        // Slot
        beginPath();
        roundedRect(cx - 3.0f, top, 6.0f, bot - top, 3.0f);
        fillColor(Color(5, 6, 8));
        fill();

        // Active fill
        const float ky = bot - std::clamp(norm, 0.0f, 1.0f) * (bot - top);
        beginPath();
        roundedRect(cx - 2.0f, ky, 4.0f, bot - ky, 2.0f);
        fillColor(Color(accent.red, accent.green, accent.blue, 0.55f));
        fill();

        // Fader cap
        beginPath();
        roundedRect(cx - 12.0f, ky - 8.0f, 24.0f, 16.0f, 3.0f);
        fillPaint(linearGradient(0, ky - 8.0f, 0, ky + 8.0f, Color(68, 72, 80), Color(36, 39, 45)));
        fill();
        strokeColor(rgba(255, 255, 255, 55));
        strokeWidth(1.0f);
        stroke();

        beginPath();
        moveTo(cx - 9.0f, ky); lineTo(cx + 9.0f, ky);
        strokeColor(accent);
        strokeWidth(2.0f);
        stroke();

        fontFace("mono-sb");
        fontSize(9.5f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(Color(168, 176, 188));
        text(cx, r.y + r.h - 7.0f, label, nullptr);
    }

    void drawInputKnobAndMeters(const VfdTheme& th)
    {
        const float cx = fInputKnob.x + fInputKnob.w * 0.5f;
        const float cy = fInputKnob.y + 40.0f;
        const float rad = 24.0f;
        const float norm = std::clamp(fParams[kParamInputLevel] / 100.0f, 0.0f, 1.0f);

        fontFace("mono-sb");
        fontSize(9.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(Color(150, 158, 170));
        text(cx, fInputKnob.y + 6.0f, "INPUT GAIN", nullptr);

        // Track arc
        const float a0 = 2.356f, a1 = 7.068f;
        const float ang = a0 + norm * (a1 - a0);
        beginPath();
        arc(cx, cy, rad + 5.0f, a0, a1, CW);
        strokeColor(rgba(255, 255, 255, 22));
        strokeWidth(3.0f);
        stroke();

        beginPath();
        arc(cx, cy, rad + 5.0f, a0, ang, CW);
        strokeColor(th.accent);
        strokeWidth(3.0f);
        stroke();

        // Knob cap
        beginPath();
        circle(cx, cy, rad);
        fillPaint(linearGradient(cx, cy - rad, cx, cy + rad, Color(56, 60, 68), Color(26, 28, 34)));
        fill();
        strokeColor(rgba(255, 255, 255, 42));
        strokeWidth(1.2f);
        stroke();

        // Pointer
        beginPath();
        moveTo(cx + std::cos(ang) * 7.0f, cy + std::sin(ang) * 7.0f);
        lineTo(cx + std::cos(ang) * (rad - 3.0f), cy + std::sin(ang) * (rad - 3.0f));
        strokeColor(Color(245, 248, 252));
        strokeWidth(2.2f);
        stroke();

        // Readout in dB
        const float db = input_level_db(norm);
        char buf[24];
        if (db <= -99.0f) std::snprintf(buf, sizeof(buf), "OFF");
        else std::snprintf(buf, sizeof(buf), "%+.1f dB", db);
        fontFace("mono");
        fontSize(9.5f);
        fillColor(Color(210, 218, 228));
        text(cx, cy + rad + 16.0f, buf, nullptr);

        // Stereo Input LED bars (L & R)
        auto drawMeter = [&](float mx, float peak, const char* ch) {
            const int segs = 10;
            const float dbv = peak > 1e-5f ? 20.0f * std::log10(peak) : -60.0f;
            const float lvl = std::clamp((dbv + 42.0f) / 42.0f, 0.0f, 1.0f);
            const int lit = static_cast<int>(lvl * segs + 0.5f);
            for (int i = 0; i < segs; ++i) {
                const float sy = 258.0f - i * 6.0f;
                const bool on = i < lit;
                Color c = (i >= 8) ? Color(245, 62, 58) : (i >= 6 ? Color(248, 196, 52) : Color(64, 224, 132));
                beginPath();
                roundedRect(mx, sy, 14, 4, 1);
                fillColor(on ? c : Color(c.red, c.green, c.blue, 0.14f));
                fill();
            }
            fontFace("mono");
            fontSize(8.5f);
            fillColor(Color(135, 142, 154));
            text(mx + 7, 272, ch, nullptr);
        };
        drawMeter(cx - 19, fSnap.inPeakL, "L");
        drawMeter(cx +  5, fSnap.inPeakR, "R");
    }

    void drawVfdDisplay(const VfdTheme& th)
    {
        const Rect bezel{ 240, 54, 545, 96 };

        // Recessed dark glass bezel
        beginPath();
        roundedRect(bezel.x, bezel.y, bezel.w, bezel.h, 6);
        fillColor(Color(6, 7, 9));
        fill();
        strokeColor(rgba(255, 255, 255, 26));
        strokeWidth(1.2f);
        stroke();

        // Inner VFD screen
        const Rect scr{ bezel.x + 6, bezel.y + 6, bezel.w - 12, bezel.h - 12 };
        beginPath();
        roundedRect(scr.x, scr.y, scr.w, scr.h, 4);
        fillColor(th.bg);
        fill();

        // Subtle glass sheen
        beginPath();
        roundedRect(scr.x, scr.y, scr.w, scr.h * 0.42f, 4);
        fillPaint(linearGradient(0, scr.y, 0, scr.y + scr.h * 0.42f, rgba(255, 255, 255, 14), rgba(255, 255, 255, 0)));
        fill();

        // Top annunciator strip (ind2 left + ind3 edit/mode)
        struct Ann { const char* lbl; const uint8_t* bank; int idx; };
        const Ann topAnn[] = {
            { "LOAD",   fSnap.ind2, 15 }, { "INST",   fSnap.ind2, 14 }, { "CMD",    fSnap.ind2, 13 },
            { "SYS",    fSnap.ind2, 12 }, { "LAYER",  fSnap.ind2, 11 }, { "PITCH",  fSnap.ind2, 10 },
            { "LFO",    fSnap.ind2,  9 }, { "WAVE",   fSnap.ind2,  8 }, { "BANK",   fSnap.ind2,  7 },
            { "FILT",   fSnap.ind2,  6 }, { "EDIT",   fSnap.ind2,  5 }, { "SONG",   fSnap.ind2,  4 },
            { "MIDI",   fSnap.ind2,  3 }, { "SEQ",    fSnap.ind2,  2 }, { "AMP",    fSnap.ind3, 13 },
            { "ENV",    fSnap.ind3, 15 }, { "TRK",    fSnap.ind3,  5 },
        };
        fontFace("mono-sb");
        fontSize(8.2f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        const float annStep = (scr.w - 16.0f) / 17.0f;
        for (int i = 0; i < 17; ++i) {
            const uint8_t st = topAnn[i].bank[topAnn[i].idx] % 3;
            const bool lit = (st == 1) || (st == 2 && fBlinkOn);
            fillColor(lit ? th.text : th.dim);
            text(scr.x + 8.0f + (i + 0.5f) * annStep, scr.y + 12.0f, topAnn[i].lbl, nullptr);
        }

        // Main 22-character VFD display
        const float cellW = (scr.w - 24.0f) / 22.0f;
        const float textY = scr.y + 44.0f;
        fontFace("mono-sb");
        fontSize(25.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);

        for (int i = 0; i < 22; ++i) {
            const float cx = scr.x + 12.0f + (i + 0.5f) * cellW;
            const uint8_t at = fSnap.attr[i];
            const bool blink = (at & 4) != 0;
            const bool under = (at & 1) != 0;
            const bool cursor = (at & 2) != 0;
            const bool marked = (at & 8) != 0;

            // Dim background matrix cell
            beginPath();
            roundedRect(cx - cellW * 0.43f, textY - 15.0f, cellW * 0.86f, 28.0f, 2.0f);
            fillColor(marked ? Color(th.text.red, th.text.green, th.text.blue, 0.20f) : rgba(0, 0, 0, 55));
            fill();

            // Bar meter cell when sampling
            if (fSnap.meterOn && i < fSnap.meter && (fSnap.disp[i] == ' ' || fSnap.disp[i] == '^')) {
                beginPath();
                roundedRect(cx - cellW * 0.34f, textY - 10.0f, cellW * 0.68f, 18.0f, 1.5f);
                fillColor(th.text);
                fill();
            }

            char ch[2] = { fSnap.disp[i] ? fSnap.disp[i] : ' ', '\0' };
            if (ch[0] != ' ' && (!blink || fBlinkOn)) {
                // Soft VFD glow pass
                fillColor(th.glow);
                text(cx, textY + 1.0f, ch, nullptr);
                // Bright phosphor foreground
                fillColor(th.text);
                text(cx, textY, ch, nullptr);
            }

            if (under || (cursor && fBlinkOn)) {
                beginPath();
                rect(cx - cellW * 0.38f, textY + 13.0f, cellW * 0.76f, cursor ? 2.5f : 1.5f);
                fillColor(th.text);
                fill();
            }
        }

        // Bottom VFD transport & drive status row
        const Ann botAnn[] = {
            { "PLAY",  fSnap.ind3, 12 }, { "STOP",  fSnap.ind3, 11 }, { "REC",   fSnap.ind3,  3 },
            { "ODUB",  fSnap.ind3, 14 }, { "STEP",  fSnap.ind3, 10 }, { "CLK",   fSnap.ind3,  9 },
            { "BAR",   fSnap.ind3,  1 }, { "BEAT",  fSnap.ind3,  7 },
        };
        fontFace("mono-sb");
        fontSize(8.5f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        for (int i = 0; i < 8; ++i) {
            const uint8_t st = botAnn[i].bank[botAnn[i].idx] % 3;
            const bool lit = (st == 1) || (st == 2 && fBlinkOn);
            fillColor(lit ? th.text : th.dim);
            text(scr.x + 12.0f + i * 42.0f, scr.y + scr.h - 11.0f, botAnn[i].lbl, nullptr);
        }

        // DISK & SCSI LEDs on right side of VFD
        auto drawMiniLed = [&](float lx, const char* lbl, bool on, Color col) {
            beginPath();
            circle(lx, scr.y + scr.h - 11.0f, 3.5f);
            fillColor(on ? col : Color(col.red, col.green, col.blue, 0.18f));
            fill();
            fontFace("mono-sb");
            fontSize(8.5f);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(on ? col : th.dim);
            text(lx + 7.0f, scr.y + scr.h - 11.0f, lbl, nullptr);
        };
        drawMiniLed(scr.x + scr.w - 118.0f, "DISK", fSnap.driveBusy, Color(76, 232, 130));
        drawMiniLed(scr.x + scr.w - 58.0f,  "SCSI", fSnap.scsiBusy,  Color(250, 82, 68));
    }

    void drawHardwareButton(const Rect& r, const char* lbl, const char* sub,
                            bool down, Color led, int style, const VfdTheme& th)
    {
        const float dy = down ? 1.5f : 0.0f;
        Color topC(48, 52, 60), botC(30, 33, 39), txtC(222, 227, 235), brdC = rgba(255, 255, 255, 30);
        if (style == 1) { // System/mode blue-accented
            topC = Color(38, 46, 58); botC = Color(24, 30, 38);
            brdC = Color(th.accent.red, th.accent.green, th.accent.blue, 0.45f);
        } else if (style == 3) { // REC red
            topC = Color(78, 30, 32); botC = Color(48, 18, 20);
            brdC = rgba(235, 78, 74, 140);
        } else if (style == 4) { // Enter/Cancel
            topC = Color(54, 58, 66); botC = Color(32, 35, 42);
            brdC = rgba(255, 255, 255, 46);
        }
        if (down) {
            topC = Color(26, 29, 34);
            botC = Color(22, 24, 28);
            brdC = th.accent;
        }

        beginPath();
        roundedRect(r.x, r.y + dy, r.w, r.h - dy, 4);
        fillPaint(linearGradient(0, r.y + dy, 0, r.y + r.h, topC, botC));
        fill();
        strokeColor(brdC);
        strokeWidth(1.0f);
        stroke();

        // Optional LED indicator in top-right corner
        if (led.alpha > 0.01f) {
            beginPath();
            circle(r.x + r.w - 8.0f, r.y + 7.5f + dy, 3.2f);
            fillColor(led);
            fill();
        }

        fontFace("mono-sb");
        fontSize(sub ? 9.8f : 10.2f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(txtC);
        const float cy = r.y + r.h * (sub ? 0.36f : 0.50f) + dy;
        text(r.x + r.w * 0.5f, cy, lbl, nullptr);

        if (sub) {
            fontFace("mono");
            fontSize(8.5f);
            fillColor(th.accent);
            text(r.x + r.w * 0.5f, r.y + r.h * 0.72f + dy, sub, nullptr);
        }
    }

    void drawTrackButton(const PanelBtn& b, bool down, const VfdTheme& th)
    {
        const float dy = down ? 1.5f : 0.0f;
        const uint8_t redSt = fSnap.ind[b.trackIdx] % 3;
        const uint8_t yelSt = fSnap.ind[8 + b.trackIdx] % 3;
        const bool redOn = (redSt == 1) || (redSt == 2 && fBlinkOn);
        const bool yelOn = (yelSt == 1) || (yelSt == 2 && fBlinkOn);

        beginPath();
        roundedRect(b.r.x, b.r.y + dy, b.r.w, b.r.h - dy, 4);
        fillPaint(linearGradient(0, b.r.y + dy, 0, b.r.y + b.r.h,
                                 down ? Color(28, 30, 36) : Color(46, 50, 58),
                                 down ? Color(22, 24, 28) : Color(28, 31, 37)));
        fill();
        strokeColor(yelOn ? rgba(250, 206, 62, 180) : (down ? th.accent : rgba(255, 255, 255, 32)));
        strokeWidth(yelOn ? 1.4f : 1.0f);
        stroke();

        // Dual LEDs: top = yellow (selected), below = red (loaded)
        const float cx = b.r.x + b.r.w * 0.5f;
        beginPath();
        circle(cx, b.r.y + 13.0f + dy, 4.0f);
        fillColor(yelOn ? Color(252, 208, 60) : Color(70, 58, 22));
        fill();

        beginPath();
        circle(cx, b.r.y + 26.0f + dy, 3.2f);
        fillColor(redOn ? Color(248, 66, 60) : Color(64, 24, 24));
        fill();

        fontFace("print");
        fontSize(15.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(yelOn ? Color(255, 244, 204) : Color(220, 224, 232));
        text(cx, b.r.y + 50.0f + dy, b.label, nullptr);
    }

    float fParams[kParamCount];
    AsrSnapshot fSnap;
    int fThemeIdx = 0;
    bool fBlinkOn = true;
    std::chrono::steady_clock::time_point fStart = std::chrono::steady_clock::now();

    std::vector<PanelBtn> fHeaderBtns;
    std::vector<PanelBtn> fPatchBtns;
    std::vector<PanelBtn> fPanelBtns;
    Rect fVolTrack, fDataTrack, fInputKnob;

    DragKind fDragKind = kDragNone;
    float fDragStartY = 0.0f;
    float fDragStartVal = 0.0f;

    int fHeldCode = -1;
    int fHeldCode2 = -1;

    std::chrono::steady_clock::time_point fLastClickTime = std::chrono::steady_clock::now();
    int fLastClickId = -1;
    std::string fLastBrowserDir;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MaquinaAsrUI)
};

UI* createUI()
{
    return new MaquinaAsrUI();
}

END_NAMESPACE_DISTRHO
