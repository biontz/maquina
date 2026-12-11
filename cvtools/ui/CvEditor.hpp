// CvEditor.hpp - the editor shared by the Maquina CV Tools plugins: a Graphene
// panel (the BL-101 / LA-50 look) built from a list of widgets each plugin's
// UI.cpp lays out, with live state from the CV bus.
//
// The drawing parts, colours, fonts and the Linux HiDPI handling come from
// common/ui (Theme.hpp, Controls.cpp, Fonts.hpp, LinuxDisplay.hpp), unchanged:
// the CV plugins only use them. Parameters come from each plugin's Params.hpp
// (ParamDef tables), the same tables the DSP side uses.
//
// Editor-only state (tabs, zoom) never changes what the plugin outputs.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#ifndef MAQUINA_THEME
#define MAQUINA_THEME 2 // MAQUINA_THEME_GRAPHENE (common/ui/Theme.hpp)
#endif
#ifndef MAQUINA_VOICE_INDEX
#define MAQUINA_VOICE_INDEX -1 // not a voice plugin
#endif

#if defined(__linux__) && !defined(DISTRHO_OS_MAC)
#include "ui/LinuxDisplay.hpp"
#endif
#include "DistrhoUI.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "CvBus.hpp"
#include "CvSettings.hpp"
#include "../plugins/PluginParams.hpp"

START_NAMESPACE_DISTRHO

namespace maquina_ui {
#include "ui/Theme.hpp"
#include "ui/Fonts.hpp"
#include "ui/Controls.cpp"
} // namespace maquina_ui

namespace cvui {

using namespace maquina_ui;
using maquina::cv::CvBus;
using maquina::cv::HardwareSetup;

constexpr float kWidth = 1100.f;
constexpr float kHeaderH = 46.f;
constexpr float kFooterH = 26.f;
constexpr Rgb kOrange { 0xf0, 0x8a, 0x24 };
constexpr Rgb kPrint { 0xf2, 0xf2, 0xee };
constexpr Rgb kValueText { 0xc9, 0xcb, 0xd0 };
constexpr Rgb kDimText { 0x6b, 0x74, 0x80 };
constexpr Rgb kWarn { 0xff, 0x6a, 0x55 };
constexpr Rgb kLedRed { 0xff, 0x3b, 0x22 };
constexpr Rgb kGreen { 0x3f, 0xd3, 0x4a };

enum class Kind { Knob, Menu, Seg, Box, Readout, Led, Env, Text };

struct Ctl {
    Kind kind = Kind::Knob;
    int param = -1;
    float x = 0, y = 0, w = 0, h = 0; // box (Knob: x, y = centre, w = size)
    std::string label;
    int tabGroup = -1, tab = -1;       // shown only while that tab is open
    std::function<std::string(float)> fmt; // value text (Knob, Box, Menu)
    std::function<std::string()> text;     // Readout / Text
    std::function<bool()> lit;             // Led
    std::function<Rgb()> textColor;        // Readout / Text colour (default orange / grey)
    std::vector<std::string> segs;         // Seg labels; the value is min + index
    int envParams[4] = {-1, -1, -1, -1};   // Env: attack, decay, sustain (%), release
    std::function<float()> envNow;         // Env: live level 0..1 (optional)
    float fontPx = 12.f;
    bool labelLeft = false;                // Menu/Box: label left of the window, not above
    bool print = false;                    // Text: printed caps (a column header), not mono
};

struct Section {
    float x, y, w, h;
    std::string title;
    int tabGroup = -1;               // >= 0: a tab strip instead of the title
    std::vector<std::string> tabs;
};

struct PopupItem {
    int value;
    std::string label, note;
    bool dim = false;
    int col = 0;
};

// ~/.config/maquina/ui.conf (shared with the other Maquina editors); key cv_zoom
inline std::string uiConfPath()
{
    const char *xdg = std::getenv("XDG_CONFIG_HOME");
    const char *home = std::getenv("HOME");
    const std::string base = xdg && *xdg ? xdg : home && *home ? std::string(home) + "/.config" : std::string();
    return base.empty() ? base : base + "/maquina/ui.conf";
}

inline std::string uiConfGet(const char *key)
{
    std::ifstream in(uiConfPath());
    for (std::string line; std::getline(in, line);) {
        const size_t eq = line.find('=');
        if (eq != std::string::npos && line.substr(0, eq) == key) return line.substr(eq + 1);
    }
    return {};
}

inline void uiConfSet(const char *key, const std::string &value)
{
    const std::string path = uiConfPath();
    if (path.empty()) return;
    std::vector<std::pair<std::string, std::string>> kv;
    {
        std::ifstream in(path);
        for (std::string line; std::getline(in, line);) {
            const size_t eq = line.find('=');
            if (eq != std::string::npos) kv.emplace_back(line.substr(0, eq), line.substr(eq + 1));
        }
    }
    bool found = false;
    for (auto &e : kv)
        if (e.first == key) { e.second = value; found = true; }
    if (!found) kv.emplace_back(key, value);
    const std::string dir = path.substr(0, path.rfind('/'));
    mkdir(dir.substr(0, dir.rfind('/')).c_str(), 0755);
    mkdir(dir.c_str(), 0755);
    if (FILE *f = std::fopen(path.c_str(), "w")) {
        for (const auto &e : kv) std::fprintf(f, "%s=%s\n", e.first.c_str(), e.second.c_str());
        std::fclose(f);
    }
}

const float kZooms[] = {0.75f, 1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f, 3.f};
constexpr int kNumZooms = sizeof(kZooms) / sizeof(kZooms[0]);

inline int nearestZoom(double z)
{
    int best = 1;
    for (int i = 0; i < kNumZooms; ++i)
        if (std::fabs(kZooms[i] - z) < std::fabs(kZooms[best] - z)) best = i;
    return best;
}

inline double desktopScale(double dpfScale)
{
    if (dpfScale > 1.01) return dpfScale;
    for (const char *var : {"GDK_SCALE", "QT_SCALE_FACTOR", "ELM_SCALE"})
        if (const char *v = std::getenv(var)) {
            const double f = std::atof(v);
            if (f > 1.01 && f <= 4.0) return f;
        }
    return dpfScale > 0 ? dpfScale : 1.0;
}

// "150 ms", "1.20 s"
inline std::string fmtMs(float ms)
{
    char b[32];
    if (ms < 0.005f) return "0 ms";
    if (ms >= 1000.f) std::snprintf(b, sizeof b, "%.2f s", ms / 1000.f);
    else if (ms >= 100.f) std::snprintf(b, sizeof b, "%.0f ms", ms);
    else if (ms >= 10.f) std::snprintf(b, sizeof b, "%.1f ms", ms);
    else std::snprintf(b, sizeof b, "%.2f ms", ms);
    return b;
}

inline std::string fmtNum(float v, const char *f)
{
    char b[48];
    std::snprintf(b, sizeof b, f, v);
    return b;
}

inline std::string noteName(int n)
{
    static const char *const names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (n < 0 || n > 127) return "-";
    return std::string(names[n % 12]) + std::to_string(n / 12 - 1);
}

class CvEditor : public UI {
public:
    // name: the plugin's name in the header ("CV VOICE"); height: the panel's
    // layout height (header and footer included).
    CvEditor(const char *name, float height, uint32_t paramCount, std::function<ParamDef(uint32_t)> defOf)
        : UI(uint(kWidth), uint(height), false),
          fName(name),
          fHeight(height)
    {
        for (uint32_t i = 0; i < paramCount; ++i) fDefs.push_back(defOf(i));
        fValues.resize(paramCount);
        for (uint32_t i = 0; i < paramCount; ++i) fValues[i] = fDefs[i].def;
        loadThemeFonts(*this);
        fBusOk = fBus.open();
        fHw = maquina::cv::loadSettings();

        const std::string z = uiConfGet("cv_zoom");
        const int saved = z.empty() ? -1 : nearestZoom(std::atof(z.c_str()));
       #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
        refreshLinuxMonitor(true);
        fDesiredZoom = saved >= 0 ? saved : nearestZoom(1.0);
       #elif defined(DISTRHO_OS_MAC)
        fDesiredZoom = saved >= 0 ? saved : nearestZoom(1.0);
       #else
        fDesiredZoom = saved >= 0 ? saved : nearestZoom(desktopScale(getScaleFactor()));
       #endif
        applyConstraints();
        applyZoom();
        if (std::getenv("MAQUINA_UI_SIZE")) std::fprintf(stderr, "maquina-ui-size %u %u\n", getWidth(), getHeight());
    }

protected:
    // ------------------------------------------------------------ layout API
    std::vector<Section> fSections;
    std::vector<Ctl> fWidgets;
    std::vector<int> fTabs; // open tab per tab group

    float value(int p) const { return p >= 0 && p < int(fValues.size()) ? fValues[size_t(p)] : 0.f; }
    int ivalue(int p) const { return int(std::lround(value(p))); }
    const ParamDef &def(int p) const { return fDefs[size_t(p)]; }
    CvBus &bus() { return fBus; }
    const HardwareSetup &hw() const { return fHw; }
    bool busOk() const { return fBusOk; }
    // the bus is ticking (an ES Out is running)
    bool esOutRunning() const { return fEsOutRunning; }

    Ctl &knob(int p, const char *label, float cx, float cy, float size, std::function<std::string(float)> fmt = nullptr)
    {
        Ctl w;
        w.kind = Kind::Knob; w.param = p; w.label = label; w.x = cx; w.y = cy; w.w = size; w.fmt = std::move(fmt);
        return add(w);
    }
    Ctl &menu(int p, const char *label, float x, float y, float w, bool labelLeft = false)
    {
        Ctl m;
        m.kind = Kind::Menu; m.param = p; m.label = label; m.x = x; m.y = y; m.w = w; m.h = 26; m.labelLeft = labelLeft;
        return add(m);
    }
    Ctl &seg(int p, const char *label, float x, float y, float w, std::vector<std::string> segs)
    {
        Ctl s;
        s.kind = Kind::Seg; s.param = p; s.label = label; s.x = x; s.y = y; s.w = w; s.h = 24; s.segs = std::move(segs);
        return add(s);
    }
    Ctl &box(int p, const char *label, float x, float y, float w, std::function<std::string(float)> fmt, bool labelLeft = false)
    {
        Ctl b;
        b.kind = Kind::Box; b.param = p; b.label = label; b.x = x; b.y = y; b.w = w; b.h = 26; b.fmt = std::move(fmt); b.labelLeft = labelLeft;
        return add(b);
    }
    Ctl &readout(float x, float y, float w, float h, std::function<std::string()> text, float px = 12.f)
    {
        Ctl r;
        r.kind = Kind::Readout; r.x = x; r.y = y; r.w = w; r.h = h; r.text = std::move(text); r.fontPx = px;
        return add(r);
    }
    Ctl &textAt(float x, float y, float w, std::function<std::string()> text, float px = 11.f)
    {
        Ctl t;
        t.kind = Kind::Text; t.x = x; t.y = y; t.w = w; t.h = px + 4; t.text = std::move(text); t.fontPx = px;
        return add(t);
    }
    Ctl &caption(float x, float y, const char *s, float px = 11.f)
    {
        Ctl &t = textAt(x, y, 200, [s] { return std::string(s); }, px);
        t.print = true;
        return t;
    }
    Ctl &led(float cx, float cy, std::function<bool()> lit, const char *label = "")
    {
        Ctl l;
        l.kind = Kind::Led; l.x = cx; l.y = cy; l.lit = std::move(lit); l.label = label;
        return add(l);
    }
    Ctl &envView(float x, float y, float w, float h, int a, int d, int s, int r)
    {
        Ctl e;
        e.kind = Kind::Env; e.x = x; e.y = y; e.w = w; e.h = h;
        e.envParams[0] = a; e.envParams[1] = d; e.envParams[2] = s; e.envParams[3] = r;
        return add(e);
    }
    Ctl &add(Ctl w)
    {
        w.tabGroup = fCurGroup;
        w.tab = fCurTab;
        fWidgets.push_back(std::move(w));
        return fWidgets.back();
    }
    // under a socket menu: the plugin writing that socket now, "free", or that
    // the rack lacks it
    Ctl &ownerLine(int p, float x, float y, float w = 170)
    {
        Ctl &t = textAt(x, y, w, [this, p] {
            const int s = ivalue(p);
            if (s == 0) return std::string();
            if (!maquina::cv::socketAvailable(s, fHw)) return std::string("not in this rack");
            const std::string o = fBus.ownerName(s);
            return o.empty() ? std::string("free") : "-> " + o;
        }, 10.f);
        t.textColor = [this, p] {
            const int s = ivalue(p);
            return s > 0 && !maquina::cv::socketAvailable(s, fHw) ? kWarn : Rgb {0x7d, 0x86, 0x92};
        };
        return t;
    }
    // the header status line: bus and ES Out state
    std::string busStatus() const
    {
        if (!fBusOk) return "no CV bus";
        return fEsOutRunning ? "bus ok  -  ES Out running" : "bus ok  -  no ES Out running";
    }
    Section &section(float x, float y, float w, float h, const char *title)
    {
        fSections.push_back({x, y, w, h, title, -1, {}});
        return fSections.back();
    }
    Section &tabSection(float x, float y, float w, float h, int group, std::vector<std::string> tabs)
    {
        if (int(fTabs.size()) <= group) fTabs.resize(size_t(group) + 1, 0);
        fSections.push_back({x, y, w, h, "", group, std::move(tabs)});
        return fSections.back();
    }
    // widgets added after this call belong to tab `tab` of `group` (-1: always shown)
    void inTab(int group, int tab) { fCurGroup = group; fCurTab = tab; }

    // a subclass may add a status line in the header (right side)
    virtual std::string statusText() const { return busStatus(); }
    virtual Rgb statusColor() const { return fBusOk && fEsOutRunning ? Rgb {0x9a, 0xa4, 0xb1} : kWarn; }
    // a subclass may draw extras on top of the widgets (ES Out's socket map)
    virtual void drawExtras() {}
    virtual bool extrasMouse(float, float) { return false; }

    // write a parameter (from the editor)
    void setParam(int p, float v)
    {
        if (p < 0 || p >= int(fValues.size()) || isOutputKind(def(p).kind)) return;
        const ParamDef &d = def(p);
        v = std::max(d.min, std::min(d.max, v));
        if (d.kind != kPkFloat) v = float(std::lround(v));
        if (v == fValues[size_t(p)]) return;
        fValues[size_t(p)] = v;
        setParameterValue(uint32_t(p), v);
        repaint();
    }

    // value text for a widget
    std::string valueText(const Ctl &w) const
    {
        const float v = value(w.param);
        if (w.fmt) return w.fmt(v);
        const ParamDef &d = def(w.param);
        const int iv = int(std::lround(v));
        switch (d.kind) {
        case kPkSocket: return maquina::cv::socketName(iv);
        case kPkRange: return cvRangeMenu()[std::max(0, std::min(maquina::cv::kNumMacroRanges - 1, iv))].label.buffer();
        case kPkMenu:
            if (d.menu && iv >= int(d.min) && iv <= int(d.max)) return d.menu[iv - int(d.min)].label.buffer();
            return std::to_string(iv);
        case kPkInt:
        case kPkBool: return std::to_string(iv);
        default: break;
        }
        char b[48];
        if (!std::strcmp(d.unit, "ms")) return fmtMs(v);
        std::snprintf(b, sizeof b, "%.2f%s%s", v, *d.unit ? " " : "", d.unit);
        return b;
    }

    // ------------------------------------------------------------- DPF side
    void parameterChanged(uint32_t index, float value) override
    {
        if (index < fValues.size() && fValues[index] != value) {
            fValues[index] = value;
            repaint();
        }
    }

    void onNanoDisplay() override
    {
        // test hooks (screenshots): MAQUINA_CV_TAB=<n> opens that tab, MAQUINA_CV_POPUP=<param> its menu
        if (!fHooksDone) {
            fHooksDone = true;
            if (const char *t = std::getenv("MAQUINA_CV_TAB"))
                if (!fTabs.empty()) fTabs[0] = std::atoi(t);
            if (const char *pp = std::getenv("MAQUINA_CV_POPUP"))
                for (const Ctl &w : fWidgets)
                    if (w.kind == Kind::Menu && w.param == std::atoi(pp) && visible(w)) { openPopup(w); break; }
        }
        const float s = drawScale();
        scale(s, s);
        drawChrome();
        for (const Section &sec : fSections) drawSection(sec);
        for (size_t i = 0; i < fWidgets.size(); ++i)
            if (visible(fWidgets[i])) drawWidget(fWidgets[i], int(i) == fHot);
        drawExtras();
        if (fPopupParam >= 0) drawPopup();
    }

    bool onMouse(const MouseEvent &ev) override
    {
        const float s = drawScale();
        const float mx = float(ev.pos.getX()) / s, my = float(ev.pos.getY()) / s;
        if (ev.button != 1) return false;
        if (!ev.press) {
            if (fDrag >= 0) {
                endEdit();
                fDrag = -1;
            }
            return true;
        }
        if (fPopupParam >= 0) {
            const int v = popupHit(mx, my);
            if (v != kPopupMiss) setParam(fPopupParam, float(v));
            fPopupParam = -1;
            repaint();
            return true;
        }
        // header: zoom
        if (my < kHeaderH) {
            if (inRect(mx, my, kWidth - 140, 9, 30, 28)) zoomBy(-1);
            else if (inRect(mx, my, kWidth - 46, 9, 30, 28)) zoomBy(+1);
            return true;
        }
        // tabs
        for (const Section &sec : fSections)
            if (sec.tabGroup >= 0 && inRect(mx, my, sec.x, sec.y, sec.w, 30)) {
                const int n = int(sec.tabs.size());
                const int t = std::max(0, std::min(n - 1, int((mx - sec.x) / (sec.w / float(n)))));
                fTabs[size_t(sec.tabGroup)] = t;
                repaint();
                return true;
            }
        if (extrasMouse(mx, my)) return true;
        const int hit = hitWidget(mx, my);
        if (hit < 0) return false;
        Ctl &w = fWidgets[size_t(hit)];
        const auto now = std::chrono::steady_clock::now();
        const bool dbl = hit == fLastClick && now - fLastClickTime < std::chrono::milliseconds(350);
        fLastClick = hit;
        fLastClickTime = now;
        switch (w.kind) {
        case Kind::Knob:
        case Kind::Box:
            if (dbl) { setParam(w.param, def(w.param).def); return true; }
            beginDrag(hit, mx, my, -1);
            return true;
        case Kind::Menu: openPopup(w); return true;
        case Kind::Seg: {
            const int n = int(w.segs.size());
            const int k = std::max(0, std::min(n - 1, int((mx - w.x) / (w.w / float(n)))));
            setParam(w.param, def(w.param).min + float(k));
            return true;
        }
        case Kind::Env: {
            const int handle = envHandleAt(w, mx, my);
            if (handle >= 0) beginDrag(hit, mx, my, handle);
            return true;
        }
        default: return false;
        }
    }

    bool onMotion(const MotionEvent &ev) override
    {
        const float s = drawScale();
        const float mx = float(ev.pos.getX()) / s, my = float(ev.pos.getY()) / s;
        if (fDrag >= 0) {
            const Ctl &w = fWidgets[size_t(fDrag)];
            const bool fine = ev.mod & kModifierShift;
            const float k = fine ? 1200.f : 200.f;
            if (w.kind == Kind::Env) {
                const int h = fDragHandle;
                const float dx = (mx - fDragX) / k * 2.f, dy = (fDragY - my) / (w.h - 20.f);
                if (h == 0) setNorm(w.envParams[0], fDragNorm[0] + dx);
                if (h == 1) { setNorm(w.envParams[1], fDragNorm[1] + dx); setNorm(w.envParams[2], fDragNorm[2] + dy); }
                if (h == 2) setNorm(w.envParams[2], fDragNorm[2] + dy);
                if (h == 3) setNorm(w.envParams[3], fDragNorm[3] + dx);
            } else {
                setNorm(w.param, fDragNorm[0] + (fDragY - my) / k);
            }
            return true;
        }
        const int hot = fPopupParam >= 0 ? -1 : hitWidget(mx, my);
        if (fPopupParam >= 0) {
            const int ph = popupHit(mx, my);
            if (ph != fPopupHot) { fPopupHot = ph; repaint(); }
        }
        if (hot != fHot) {
            fHot = hot;
            repaint();
        }
        return false;
    }

    bool onScroll(const ScrollEvent &ev) override
    {
        const float s = drawScale();
        const int hit = hitWidget(float(ev.pos.getX()) / s, float(ev.pos.getY()) / s);
        if (hit < 0 || fPopupParam >= 0) return false;
        const Ctl &w = fWidgets[size_t(hit)];
        if (w.param < 0) return false;
        const ParamDef &d = def(w.param);
        const float dir = ev.delta.getY() > 0 ? 1.f : -1.f;
        beginEditOnce(w.param);
        if (d.kind == kPkFloat) setNorm(w.param, norm(w.param, value(w.param)) + dir * ((ev.mod & kModifierShift) ? 0.002f : 0.02f));
        else setParam(w.param, value(w.param) + dir);
        editParameter(uint32_t(w.param), false);
        return true;
    }

    void uiScaleFactorChanged(double) override
    {
       #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
        fLastLinuxProbe = {};
       #endif
        fRescale = true;
    }

    void uiIdle() override
    {
        // live state: the bus ticks while an ES Out runs; repaint ~25 Hz
        if (fBusOk && fBus.layout()) {
            // idle runs faster than the audio blocks (and big buffers make blocks
            // slow), so an unchanged tick between two idles means nothing: ES Out
            // counts as running while the tick moved within the last 500 ms
            const uint32_t tick = fBus.layout()->readerBlock.load(std::memory_order_relaxed);
            const auto t = std::chrono::steady_clock::now();
            if (tick != fLastTick) {
                fLastTick = tick;
                fLastTickChange = t;
            }
            fEsOutRunning = t - fLastTickChange < std::chrono::milliseconds(500);
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - fLastLive >= std::chrono::milliseconds(40)) {
            fLastLive = now;
            repaint();
        }
       #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
        if (now - fLastLinuxProbe >= std::chrono::milliseconds(200)) {
            if (refreshLinuxMonitor(false)) fRescale = true;
            else if (fLinuxMon.embedded && fLinuxMon.parentW > 64 && fLinuxMon.parentH > 64) {
                const int dw = std::abs(fLinuxMon.parentW - int(getWidth()));
                const int dh = std::abs(fLinuxMon.parentH - int(getHeight()));
                if (dw > 4 || dh > 4) {
                    if (fLinuxSyncState == 1) {
                        fLinuxSyncState = 2;
                        applyConstraints();
                        applyZoom();
                    } else {
                        fLinuxSyncState = 0;
                        fLinuxProbe.resizeChildWindow(getWindow().getNativeWindowHandle(), unsigned(fLinuxMon.parentW), unsigned(fLinuxMon.parentH));
                    }
                } else
                    fLinuxSyncState = 0;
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

private:
    static constexpr int kPopupMiss = -99999;

    bool visible(const Ctl &w) const
    {
        return w.tabGroup < 0 || (w.tabGroup < int(fTabs.size()) && fTabs[size_t(w.tabGroup)] == w.tab);
    }
    static bool inRect(float mx, float my, float x, float y, float w, float h) { return mx >= x && mx < x + w && my >= y && my < y + h; }

    void widgetBox(const Ctl &w, float &x, float &y, float &bw, float &bh) const
    {
        if (w.kind == Kind::Knob) {
            x = w.x - std::max(w.w, 56.f) / 2; y = w.y - w.w / 2 - 18; bw = std::max(w.w, 56.f); bh = w.w + 36;
        } else if (w.kind == Kind::Led) {
            x = w.x - 8; y = w.y - 8; bw = 16; bh = 16;
        } else {
            x = w.x; y = w.y; bw = w.w; bh = w.h;
        }
    }

    int hitWidget(float mx, float my) const
    {
        for (int i = int(fWidgets.size()) - 1; i >= 0; --i) {
            const Ctl &w = fWidgets[size_t(i)];
            if (!visible(w) || (w.param < 0 && w.kind != Kind::Env)) continue;
            if (w.kind == Kind::Readout || w.kind == Kind::Text || w.kind == Kind::Led) continue;
            float x, y, bw, bh;
            widgetBox(w, x, y, bw, bh);
            if (inRect(mx, my, x, y, bw, bh)) return i;
        }
        return -1;
    }

    // ------------------------------------------------------------ values
    float norm(int p, float v) const
    {
        const ParamDef &d = def(p);
        if (d.max <= d.min) return 0.f;
        if (d.log && d.min > 0.f) return std::log(std::max(v, d.min) / d.min) / std::log(d.max / d.min);
        return (v - d.min) / (d.max - d.min);
    }
    float denorm(int p, float t) const
    {
        const ParamDef &d = def(p);
        t = std::max(0.f, std::min(1.f, t));
        if (d.log && d.min > 0.f) return d.min * std::pow(d.max / d.min, t);
        return d.min + t * (d.max - d.min);
    }
    void setNorm(int p, float t) { if (p >= 0) setParam(p, denorm(p, t)); }

    void beginDrag(int hit, float mx, float my, int handle)
    {
        const Ctl &w = fWidgets[size_t(hit)];
        fDrag = hit;
        fDragX = mx;
        fDragY = my;
        fDragHandle = handle;
        if (w.kind == Kind::Env) {
            for (int i = 0; i < 4; ++i) {
                fDragNorm[i] = norm(w.envParams[i], value(w.envParams[i]));
                editParameter(uint32_t(w.envParams[i]), true);
            }
        } else {
            fDragNorm[0] = norm(w.param, value(w.param));
            editParameter(uint32_t(w.param), true);
        }
    }
    void endEdit()
    {
        const Ctl &w = fWidgets[size_t(fDrag)];
        if (w.kind == Kind::Env)
            for (int i = 0; i < 4; ++i) editParameter(uint32_t(w.envParams[i]), false);
        else
            editParameter(uint32_t(w.param), false);
    }
    void beginEditOnce(int p) { editParameter(uint32_t(p), true); }

    // ------------------------------------------------------------ zoom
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
   #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
    bool refreshLinuxMonitor(bool initial)
    {
        ::maquina_ui::LinuxMonitorMetrics m;
        const uintptr_t win = initial ? 0 : getWindow().getNativeWindowHandle();
        fLinuxProbe.probe(win, desktopScale(getScaleFactor()), m);
        const bool changed = std::fabs(m.scale - fLinuxMon.scale) > 0.01 || std::fabs(m.visW - fLinuxMon.visW) > 1.0
            || std::fabs(m.visH - fLinuxMon.visH) > 1.0;
        fLinuxMon = m;
        fLastLinuxProbe = std::chrono::steady_clock::now();
        return changed;
    }
   #endif
    float drawScale() const
    {
        const float sw = getWidth() / kWidth;
        const float sh = getHeight() / fHeight;
        return std::min(sw, sh);
    }
    void applyConstraints()
    {
        const double s = pointScale();
        setGeometryConstraints(uint(kWidth * 0.75f * s), uint(fHeight * 0.75f * s), true);
    }
    void applyZoom()
    {
        int z = fDesiredZoom;
       #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
        if (fLinuxMon.visW > 0.0 && fLinuxMon.visH > 0.0)
            while (z > 0 && (kWidth * kZooms[z] > fLinuxMon.visW - 16.0 || fHeight * kZooms[z] > fLinuxMon.visH - 34.0)) --z;
       #endif
        fZoom = z;
        const double k = kZooms[fZoom] * pointScale();
        setSize(uint(std::lround(kWidth * k)), uint(std::lround(fHeight * k)));
    }
    void zoomBy(int d)
    {
        fDesiredZoom = std::max(0, std::min(kNumZooms - 1, fZoom + d));
        char b[16];
        std::snprintf(b, sizeof b, "%.2f", kZooms[fDesiredZoom]);
        uiConfSet("cv_zoom", b);
        applyZoom();
        repaint();
    }

protected:
    // ------------------------------------------------------------ drawing
    // printed labels: Inter ExtraBold caps, a little letter spacing (as the mockup)
    void label(float x, float y, const char *s, int align, Rgb c = kPrint, float px = 11.f)
    {
        if (!s || !*s) return; // controls without a label (NanoVG asserts on "")
        std::string up(s);
        for (char &ch : up) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        useFace(*this, "print-xb");
        fontPx(*this, px);
        textLetterSpacing(px * 0.08f);
        textAlign(align | ALIGN_MIDDLE);
        fillColor(rgba(c));
        text(x, y, up.c_str(), nullptr);
        textLetterSpacing(0);
    }
    float labelWidth(const std::string &s, float px = 11.f)
    {
        std::string up(s);
        for (char &ch : up) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        useFace(*this, "print-xb");
        fontPx(*this, px);
        textLetterSpacing(px * 0.08f);
        Rectangle<float> b;
        const float w = textBounds(0, 0, up.c_str(), nullptr, b);
        textLetterSpacing(0);
        return w;
    }
    void mono(float x, float y, const std::string &s, int align, Rgb c, float px = 12.f, bool semi = false)
    {
        if (s.empty()) return;
        useFace(*this, semi ? "mono-sb" : "mono");
        fontPx(*this, px);
        textAlign(align | ALIGN_MIDDLE);
        fillColor(rgba(c));
        text(x, y, s.c_str(), nullptr);
    }

private:

    void drawChrome()
    {
        beginPath();
        rect(0, 0, kWidth, fHeight);
        fillColor(rgba(kChromeBg));
        fill();
        beginPath();
        rect(0, kHeaderH - 1, kWidth, 1);
        fillColor(rgba(kChromeLine));
        fill();
        // MAQUINA <NAME>
        useFace(*this, "mono-sb");
        fontPx(*this, 17);
        textLetterSpacing(1.5f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(rgba(kChromeText));
        Rectangle<float> b;
        const float w = textBounds(16, kHeaderH / 2, "MAQUINA ", nullptr, b);
        text(16, kHeaderH / 2, "MAQUINA ", nullptr);
        fillColor(rgba(kOrange));
        text(16 + w, kHeaderH / 2, fName, nullptr);
        textLetterSpacing(0);
        // status
        const std::string st = statusText();
        if (!st.empty()) mono(kWidth - 156, kHeaderH / 2, st, ALIGN_RIGHT, statusColor(), 12);
        // zoom - 100% +
        drawChromeButton(*this, kWidth - 140, 9, 30, 28, "", false);
        drawChromeButton(*this, kWidth - 46, 9, 30, 28, "", false);
        mono(kWidth - 125, kHeaderH / 2 + 1, "-", ALIGN_CENTER, kChromeText, 14);
        mono(kWidth - 31, kHeaderH / 2 + 1, "+", ALIGN_CENTER, kChromeText, 14);
        char z[16];
        std::snprintf(z, sizeof z, "%d%%", int(std::lround(kZooms[fZoom] * 100)));
        mono(kWidth - 78, kHeaderH / 2 + 1, z, ALIGN_CENTER, kChromeText, 13);
        // panel + footer
        drawGrPanel(*this, 10, kHeaderH + 10, kWidth - 20, fHeight - kHeaderH - 20 - kFooterH + 8, 6);
        mono(kWidth / 2, fHeight - kFooterH / 2 - 2, "by modular voyage", ALIGN_CENTER, kDimText, 12);
    }

    void drawSection(const Section &s)
    {
        if (s.tabGroup < 0) {
            drawGrSection(*this, s.x, s.y, s.w, s.h);
            label(s.x + s.w / 2, s.y + 13, s.title.c_str(), ALIGN_CENTER, kPrint, 13);
            return;
        }
        beginPath();
        roundedRect(s.x, s.y, s.w, s.h, 3);
        fillColor(rgba({0x2b, 0x2c, 0x2f}));
        fill();
        const int n = int(s.tabs.size());
        const float tw = s.w / float(n);
        const int open = fTabs[size_t(s.tabGroup)];
        for (int i = 0; i < n; ++i) {
            beginPath();
            rect(s.x + tw * float(i), s.y, tw, 26);
            fillColor(rgba(i == open ? Rgb {0x2b, 0x2c, 0x2f} : Rgb {0x32, 0x33, 0x36}));
            fill();
            label(s.x + tw * (float(i) + 0.5f), s.y + 13, s.tabs[size_t(i)].c_str(), ALIGN_CENTER, i == open ? kOrange : Rgb {0xa9, 0xab, 0xb0}, 12);
        }
    }

    void drawWindow(float x, float y, float w, float h, const std::string &s, bool hot, Rgb c, bool arrow, int align = ALIGN_LEFT, float px = 12.f)
    {
        drawGrWindow(*this, x, y, w, h, hot);
        const float tx = align == ALIGN_CENTER ? x + w / 2 : x + 8;
        scissor(x + 2, y, w - (arrow ? 20 : 4), h);
        mono(tx, y + h / 2 + 1, s, align, c, px);
        resetScissor();
        if (arrow) { // ▾
            const float cx = x + w - 12, cy = y + h / 2 + 1;
            beginPath();
            moveTo(cx - 4, cy - 2);
            lineTo(cx + 4, cy - 2);
            lineTo(cx, cy + 3);
            closePath();
            fillColor(rgba(kOrange));
            fill();
        }
    }

    void drawWidget(const Ctl &w, bool hot)
    {
        switch (w.kind) {
        case Kind::Knob: {
            label(w.x, w.y - w.w / 2 - 10, w.label.c_str(), ALIGN_CENTER);
            drawKnobStyled(*this, theme().knob, w.x, w.y, w.w, norm(w.param, value(w.param)), hot);
            mono(w.x, w.y + w.w / 2 + 12, valueText(w), ALIGN_CENTER, kValueText, 12);
            break;
        }
        case Kind::Menu:
        case Kind::Box: {
            float x = w.x, ww = w.w;
            if (!w.label.empty()) {
                if (w.labelLeft) {
                    label(w.x, w.y + w.h / 2, w.label.c_str(), ALIGN_LEFT);
                    const float lw = labelWidth(w.label) + 10;
                    x += lw;
                    ww -= lw;
                } else
                    label(w.x, w.y - 9, w.label.c_str(), ALIGN_LEFT);
            }
            Rgb c = kOrange;
            const ParamDef &d = def(w.param);
            if (d.kind == kPkSocket && ivalue(w.param) == 0) c = kDimText;
            if (d.kind == kPkSocket && ivalue(w.param) > 0 && !maquina::cv::socketAvailable(ivalue(w.param), fHw)) c = kWarn;
            drawWindow(x, w.y, ww, w.h, valueText(w), hot, c, w.kind == Kind::Menu, w.kind == Kind::Box ? ALIGN_CENTER : ALIGN_LEFT);
            break;
        }
        case Kind::Seg: {
            if (!w.label.empty()) label(w.x, w.y - 9, w.label.c_str(), ALIGN_LEFT);
            const int n = int(w.segs.size());
            const float sw = (w.w - 2.f * float(n - 1)) / float(n);
            const int cur = ivalue(w.param) - int(def(w.param).min);
            for (int i = 0; i < n; ++i) {
                const float x = w.x + float(i) * (sw + 2);
                beginPath();
                roundedRect(x, w.y, sw, w.h, 3);
                fillColor(rgba(i == cur ? kOrange : Rgb {0x10, 0x11, 0x12}));
                fill();
                mono(x + sw / 2, w.y + w.h / 2 + 1, w.segs[size_t(i)], ALIGN_CENTER, i == cur ? Rgb {0x1b, 0x1d, 0x21} : Rgb {0xa9, 0xab, 0xb0}, 11, true);
            }
            break;
        }
        case Kind::Readout:
            drawWindow(w.x, w.y, w.w, w.h, w.text ? w.text() : "", false, w.textColor ? w.textColor() : kOrange, false, ALIGN_LEFT, w.fontPx);
            break;
        case Kind::Text:
            if (w.print) {
                label(w.x, w.y + w.h / 2, w.text ? w.text().c_str() : "", ALIGN_LEFT, w.textColor ? w.textColor() : kPrint, w.fontPx);
                break;
            }
            mono(w.x, w.y + w.h / 2, w.text ? w.text() : "", ALIGN_LEFT, w.textColor ? w.textColor() : Rgb {0x9a, 0xa4, 0xb1}, w.fontPx);
            break;
        case Kind::Led:
            drawLed(*this, w.x, w.y, w.lit && w.lit(), kLedRed);
            if (!w.label.empty()) label(w.x + 12, w.y, w.label.c_str(), ALIGN_LEFT);
            break;
        case Kind::Env: drawEnv(w, hot); break;
        }
    }

    // ------------------------------------------------------------ envelope view
    void envPoints(const Ctl &w, float pts[5][2]) const
    {
        const float x0 = w.x + 8, top = w.y + 12, bot = w.y + w.h - 10, W = w.w - 16, hold = W * 0.2f;
        const auto seg = [&](int p) { return 0.06f + 0.94f * norm(p, value(p)); };
        const float wa = seg(w.envParams[0]), wd = seg(w.envParams[1]), wr = seg(w.envParams[3]);
        const float k = (W - hold) / (wa + wd + wr);
        const float sus = std::max(0.f, std::min(1.f, value(w.envParams[2]) / 100.f));
        const float ys = bot - (bot - top) * sus;
        pts[0][0] = x0; pts[0][1] = bot;
        pts[1][0] = x0 + wa * k; pts[1][1] = top;
        pts[2][0] = pts[1][0] + wd * k; pts[2][1] = ys;
        pts[3][0] = pts[2][0] + hold; pts[3][1] = ys;
        pts[4][0] = pts[3][0] + wr * k; pts[4][1] = bot;
    }
    int envHandleAt(const Ctl &w, float mx, float my) const
    {
        float p[5][2];
        envPoints(w, p);
        int best = -1;
        float bd = 14.f * 14.f;
        for (int i = 1; i < 5; ++i) {
            const float d = (mx - p[i][0]) * (mx - p[i][0]) + (my - p[i][1]) * (my - p[i][1]);
            if (d < bd) { bd = d; best = i - 1; }
        }
        return best;
    }
    void drawEnv(const Ctl &w, bool hot)
    {
        drawGrWindow(*this, w.x, w.y, w.w, w.h, hot);
        float p[5][2];
        envPoints(w, p);
        // curve: linear attack, RC decay and release (as the engine)
        beginPath();
        moveTo(p[0][0], p[0][1]);
        lineTo(p[1][0], p[1][1]);
        bezierTo(p[1][0] + (p[2][0] - p[1][0]) * 0.15f, p[2][1], p[1][0] + (p[2][0] - p[1][0]) * 0.5f, p[2][1], p[2][0], p[2][1]);
        lineTo(p[3][0], p[3][1]);
        bezierTo(p[3][0] + (p[4][0] - p[3][0]) * 0.15f, p[4][1], p[3][0] + (p[4][0] - p[3][0]) * 0.5f, p[4][1], p[4][0], p[4][1]);
        lineTo(p[0][0], p[0][1]);
        closePath();
        fillColor(rgba(kOrange, 30));
        fill();
        beginPath();
        moveTo(p[0][0], p[0][1]);
        lineTo(p[1][0], p[1][1]);
        bezierTo(p[1][0] + (p[2][0] - p[1][0]) * 0.15f, p[2][1], p[1][0] + (p[2][0] - p[1][0]) * 0.5f, p[2][1], p[2][0], p[2][1]);
        lineTo(p[3][0], p[3][1]);
        bezierTo(p[3][0] + (p[4][0] - p[3][0]) * 0.15f, p[4][1], p[3][0] + (p[4][0] - p[3][0]) * 0.5f, p[4][1], p[4][0], p[4][1]);
        strokeColor(rgba(kOrange));
        strokeWidth(2);
        stroke();
        for (int i = 1; i < 5; ++i) {
            beginPath();
            rect(p[i][0] - 4, p[i][1] - 4, 8, 8);
            fillColor(rgba({0x10, 0x11, 0x12}));
            fill();
            strokeColor(rgba(kOrange));
            strokeWidth(1.5f);
            stroke();
        }
        // live level: a line across
        if (w.envNow) {
            const float lv = std::max(0.f, std::min(1.f, w.envNow()));
            if (lv > 0.001f) {
                const float y = w.y + w.h - 10 - (w.h - 22) * lv;
                beginPath();
                moveTo(w.x + 4, y);
                lineTo(w.x + w.w - 4, y);
                strokeColor(rgba({0xff, 0xff, 0xff}, 60));
                strokeWidth(1);
                stroke();
            }
        }
    }

    // ------------------------------------------------------------ popup menus
    void openPopup(const Ctl &w)
    {
        fPopupParam = w.param;
        fPopupHot = kPopupMiss;
        fPopupItems.clear();
        const ParamDef &d = def(w.param);
        if (d.kind == kPkSocket) {
            fHw = maquina::cv::loadSettings(); // the rack may have changed
            fPopupCols = 4;
            const int cur = ivalue(w.param);
            for (int s = 0; s < maquina::cv::kNumSockets; ++s) {
                const maquina::cv::SocketInfo in = maquina::cv::socketInfo(s);
                PopupItem it {s, maquina::cv::socketName(s), "", false, 0};
                switch (in.group) {
                case maquina::cv::SocketGroup::Off:
                case maquina::cv::SocketGroup::Es3: it.col = 0; break;
                case maquina::cv::SocketGroup::Es5Gate: it.col = 1; break;
                case maquina::cv::SocketGroup::Esx8Cv: it.col = 2; break;
                case maquina::cv::SocketGroup::Esx8Gt: it.col = 3; break;
                }
                if (s > 0) {
                    it.dim = !maquina::cv::socketAvailable(s, fHw);
                    if (it.dim) it.note = "not in rack";
                    else if (s == cur) it.note = "this";
                    else it.note = fBusOk ? fBus.ownerName(s) : std::string();
                }
                fPopupItems.push_back(it);
            }
        } else {
            const int n = int(d.max - d.min) + 1;
            fPopupCols = n > 12 ? 2 : 1;
            const int per = (n + fPopupCols - 1) / fPopupCols;
            for (int i = 0; i < n; ++i) {
                Ctl tmp = w;
                const int v = int(d.min) + i;
                std::string lab;
                if (d.kind == kPkRange) lab = cvRangeMenu()[i].label.buffer();
                else if (d.menu) lab = d.menu[i].label.buffer();
                else lab = std::to_string(v);
                fPopupItems.push_back({v, lab, "", false, i / per});
            }
        }
        // geometry
        int rows[4] = {};
        for (const PopupItem &it : fPopupItems) ++rows[it.col];
        int maxRows = 0;
        for (int c = 0; c < fPopupCols; ++c) maxRows = std::max(maxRows, rows[c]);
        fPopupColW = d.kind == kPkSocket ? 180.f : std::max(140.f, w.w);
        fPopupW = fPopupColW * float(fPopupCols) + 16;
        fPopupH = float(maxRows) * 22.f + (d.kind == kPkSocket ? 28.f : 12.f);
        fPopupX = std::max(6.f, std::min(w.x, kWidth - fPopupW - 6));
        fPopupY = w.y + w.h + 4;
        if (fPopupY + fPopupH > fHeight - 6) fPopupY = std::max(kHeaderH, w.y - fPopupH - 4);
        repaint();
    }

    void itemRect(const PopupItem &it, int row, float &x, float &y) const
    {
        const bool sockets = def(fPopupParam).kind == kPkSocket;
        x = fPopupX + 8 + fPopupColW * float(it.col);
        y = fPopupY + (sockets ? 24.f : 6.f) + 22.f * float(row);
    }

    int popupHit(float mx, float my) const
    {
        int row[4] = {};
        for (const PopupItem &it : fPopupItems) {
            float x, y;
            itemRect(it, row[it.col]++, x, y);
            if (inRect(mx, my, x, y, fPopupColW - 6, 22)) return it.value;
        }
        return kPopupMiss;
    }

    void drawPopup()
    {
        boxShadow(*this, fPopupX, fPopupY, fPopupW, fPopupH, 6, 8, 24, 160);
        beginPath();
        roundedRect(fPopupX, fPopupY, fPopupW, fPopupH, 6);
        fillColor(rgba({0x17, 0x18, 0x1a}));
        fill();
        strokeColor(rgba({0x3a, 0x3b, 0x3f}));
        strokeWidth(1);
        stroke();
        const bool sockets = def(fPopupParam).kind == kPkSocket;
        if (sockets) {
            static const char *const titles[] = {"ES-3", "ES-5 GATES", "ESX-8CV", "ESX-8GT"};
            for (int c = 0; c < 4; ++c) label(fPopupX + 14 + fPopupColW * float(c), fPopupY + 13, titles[c], ALIGN_LEFT, kOrange, 11);
        }
        const int cur = ivalue(fPopupParam);
        int row[4] = {};
        for (const PopupItem &it : fPopupItems) {
            float x, y;
            itemRect(it, row[it.col]++, x, y);
            const bool sel = it.value == cur, hot = it.value == fPopupHot;
            if (sel || hot) {
                beginPath();
                roundedRect(x, y + 1, fPopupColW - 6, 20, 3);
                fillColor(sel ? rgba(kOrange) : rgba({0x2e, 0x34, 0x3d}));
                fill();
            }
            const Rgb fg = sel ? Rgb {0x1b, 0x1d, 0x21} : it.dim ? Rgb {0x4b, 0x50, 0x58} : kChromeText;
            mono(x + 6, y + 12, it.label, ALIGN_LEFT, fg, 12);
            if (!it.note.empty()) mono(x + fPopupColW - 12, y + 12, it.note, ALIGN_RIGHT, sel ? fg : it.dim ? fg : Rgb {0x9a, 0xa4, 0xb1}, 10);
        }
    }

    // ------------------------------------------------------------ state
    const char *fName;
    bool fHooksDone = false;
    float fHeight;
    std::vector<ParamDef> fDefs;
    std::vector<float> fValues;
    int fCurGroup = -1, fCurTab = -1;
    CvBus fBus;
    bool fBusOk = false;
    HardwareSetup fHw;
    uint32_t fLastTick = 0;
    std::chrono::steady_clock::time_point fLastTickChange{};
    bool fEsOutRunning = false;
    std::chrono::steady_clock::time_point fLastLive {};

    int fHot = -1;
    int fDrag = -1, fDragHandle = -1;
    float fDragX = 0, fDragY = 0, fDragNorm[4] = {};
    int fLastClick = -1;
    std::chrono::steady_clock::time_point fLastClickTime {};

    int fPopupParam = -1, fPopupHot = kPopupMiss, fPopupCols = 1;
    float fPopupX = 0, fPopupY = 0, fPopupW = 0, fPopupH = 0, fPopupColW = 140;
    std::vector<PopupItem> fPopupItems;

    int fZoom = 1, fDesiredZoom = 1;
    bool fRescale = false;
   #if defined(__linux__) && !defined(DISTRHO_OS_MAC)
    ::maquina_ui::LinuxDisplayProbe fLinuxProbe;
    ::maquina_ui::LinuxMonitorMetrics fLinuxMon;
    std::chrono::steady_clock::time_point fLastLinuxProbe {};
    int fLinuxSyncState = 0;
   #endif

};

} // namespace cvui

END_NAMESPACE_DISTRHO
