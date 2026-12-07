// LinuxDisplay.hpp - Per-monitor backing scale and visible screen size on Linux
// (Hyprland / Omarchy XWayland + X11/XRandR fallback). Zero extra link flags:
// libX11 and libXrandr are resolved lazily via dlopen, and Hyprland's IPC
// socket is queried directly over AF_UNIX (no subprocesses).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#if defined(__linux__) && !defined(DISTRHO_OS_MAC)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

#if __has_include(<X11/Xlib.h>) && __has_include(<X11/extensions/Xrandr.h>)
#define MAQUINA_HAVE_XRANDR_HDR 1
#include <X11/Xlib.h>
#include <X11/extensions/Xrandr.h>
// Clean up notorious X11 macros so DrumUI.cpp / DGL identifiers stay untouched
#ifdef None
#undef None
#endif
#ifdef Status
#undef Status
#endif
#ifdef Success
#undef Success
#endif
#ifdef Bool
#undef Bool
#endif
#ifdef True
#undef True
#endif
#ifdef False
#undef False
#endif
#ifdef Always
#undef Always
#endif
#ifdef Above
#undef Above
#endif
#ifdef Below
#undef Below
#endif
#ifdef KeyPress
#undef KeyPress
#endif
#ifdef KeyRelease
#undef KeyRelease
#endif
#ifdef FocusIn
#undef FocusIn
#endif
#ifdef FocusOut
#undef FocusOut
#endif
#ifdef FontChange
#undef FontChange
#endif
#ifdef Expose
#undef Expose
#endif
#ifdef ButtonPress
#undef ButtonPress
#endif
#ifdef ButtonRelease
#undef ButtonRelease
#endif
#ifdef MotionNotify
#undef MotionNotify
#endif
#ifdef EnterNotify
#undef EnterNotify
#endif
#ifdef LeaveNotify
#undef LeaveNotify
#endif
#ifdef CurrentTime
#undef CurrentTime
#endif
#endif

namespace maquina_ui {

struct LinuxMonitorMetrics {
    double scale = 1.0;  // X11 pixels per logical layout unit (e.g. 2.0 on eDP-1 force_zero_scaling, 1.0 on DP-5)
    double visW = 0.0;   // usable monitor width in logical units (0 if unknown)
    double visH = 0.0;   // usable monitor height in logical units (0 if unknown)
    bool embedded = false; // true when xwin is embedded inside a non-root host container window
    int parentW = 0;     // available host container width in X11 pixels (when embedded)
    int parentH = 0;     // available host container height in X11 pixels (when embedded)
};

class LinuxDisplayProbe {
public:
    LinuxDisplayProbe() = default;
    ~LinuxDisplayProbe()
    {
#ifdef MAQUINA_HAVE_XRANDR_HDR
        if (fDpy && fXCloseDisplay) fXCloseDisplay(fDpy);
        fDpy = nullptr;
        if (fLibRR) dlclose(fLibRR);
        if (fLibX11) dlclose(fLibX11);
#endif
    }

    LinuxDisplayProbe(const LinuxDisplayProbe&) = delete;
    LinuxDisplayProbe& operator=(const LinuxDisplayProbe&) = delete;

    // Query the monitor currently hosting xwin (or the focused/pointer monitor
    // before the window is mapped). fallbackScale is desktopScale(getScaleFactor()).
    bool probe(uintptr_t xwin, double fallbackScale, LinuxMonitorMetrics& out)
    {
        out = {};
        out.scale = fallbackScale > 0.0 ? fallbackScale : 1.0;

        double envScale = 0.0;
        if (const char* env = std::getenv("DPF_SCALE_FACTOR")) {
            const double v = std::atof(env);
            if (v > 0.25 && v <= 4.0) envScale = v;
        }

        const auto hypr = queryHyprlandMonitors();
        std::vector<XOutput> xouts;
        int winX = 0, winY = 0;
        bool hasWinPos = false;
        bool embedded = false;
        int parentW = 0, parentH = 0;
        queryX11(xwin, xouts, winX, winY, hasWinPos, embedded, parentW, parentH);
        out.embedded = embedded;
        out.parentW = parentW;
        out.parentH = parentH;

        const XOutput* matchedX = hasWinPos ? findOutputAt(xouts, winX, winY) : nullptr;

        if (!hypr.empty()) {
            const HyprMon* m = nullptr;
            if (matchedX) m = findHyprByName(hypr, matchedX->name);
            if (!m) {
                for (const auto& hm : hypr)
                    if (hm.focused) { m = &hm; break; }
                if (!m) m = &hypr[0];
            }
            if (!matchedX) matchedX = findOutputByName(xouts, m->name);

            const double hyprScale = m->scale > 0.1 ? m->scale : 1.0;
            // Exact effective X11 scale:
            //   force_zero_scaling=true  -> matchedX->w == physW -> effScale = hyprScale (e.g. 2.0 on eDP-1, 1.0 on DP-5)
            //   force_zero_scaling=false -> matchedX->w == physW / hyprScale -> effScale = 1.0 (no double scaling!)
            double effScale = hyprScale;
            if (matchedX && matchedX->w > 0 && m->physW > 0) {
                const double ratio = double(matchedX->w) / double(m->physW);
                effScale = std::clamp(hyprScale * ratio, 0.5, 4.0);
                // Snap tiny rounding noise (e.g. 1.999 -> 2.0)
                const double q = std::round(effScale * 4.0) / 4.0;
                if (std::fabs(effScale - q) < 0.04) effScale = q;
            }
            if (envScale > 0.0) effScale = envScale;

            out.scale = effScale;
            const double logW = double(m->physW) / hyprScale;
            const double logH = double(m->physH) / hyprScale;
            out.visW = std::max(320.0, logW - double(m->resL + m->resR));
            out.visH = std::max(240.0, logH - double(m->resT + m->resB));
            return true;
        }

        // Non-Hyprland Linux (X11 / GNOME / KDE / Sway / i3): keep desktopScale,
        // and still report the active monitor's logical size from XRandR for clamping.
        if (envScale > 0.0) out.scale = envScale;
        if (!matchedX && !xouts.empty()) matchedX = &xouts[0];
        if (matchedX && matchedX->w > 0 && matchedX->h > 0) {
            out.visW = double(matchedX->w) / out.scale;
            out.visH = double(matchedX->h) / out.scale;
            return true;
        }
        return false;
    }

    // Resize the embedded X11 child window directly (without requesting a host resize)
    // when the DAW host container stays at a different size than our child window.
    void resizeChildWindow(uintptr_t xwin, unsigned w, unsigned h)
    {
#ifdef MAQUINA_HAVE_XRANDR_HDR
        if (!xwin || !w || !h || !ensureX11() || !fXResizeWindow) return;
        fXResizeWindow(fDpy, Window(xwin), w, h);
        if (fXFlush) fXFlush(fDpy);
#else
        (void)xwin; (void)w; (void)h;
#endif
    }

private:
    struct HyprMon {
        std::string name;
        int physW = 0, physH = 0;
        int transform = 0;
        int resL = 0, resT = 0, resR = 0, resB = 0;
        double scale = 1.0;
        bool focused = false;
    };

    struct XOutput {
        std::string name;
        int x = 0, y = 0, w = 0, h = 0;
    };

    static const HyprMon* findHyprByName(const std::vector<HyprMon>& list, const std::string& name)
    {
        for (const auto& m : list)
            if (m.name == name) return &m;
        return nullptr;
    }

    static const XOutput* findOutputByName(const std::vector<XOutput>& list, const std::string& name)
    {
        for (const auto& o : list)
            if (o.name == name) return &o;
        return nullptr;
    }

    static const XOutput* findOutputAt(const std::vector<XOutput>& list, int x, int y)
    {
        if (list.empty()) return nullptr;
        for (const auto& o : list)
            if (x >= o.x && x < o.x + o.w && y >= o.y && y < o.y + o.h) return &o;
        // Partially off-screen: pick nearest output box
        const XOutput* best = &list[0];
        long long bestD = (1LL << 60);
        for (const auto& o : list) {
            const int cx = std::clamp(x, o.x, o.x + std::max(1, o.w) - 1);
            const int cy = std::clamp(y, o.y, o.y + std::max(1, o.h) - 1);
            const long long dx = x - cx, dy = y - cy;
            const long long d = dx * dx + dy * dy;
            if (d < bestD) { bestD = d; best = &o; }
        }
        return best;
    }

    // Minimal depth-aware parser for Hyprland's "j/monitors" JSON array (top-level fields only)
    static std::vector<HyprMon> parseHyprMonitors(const std::string& js)
    {
        std::vector<HyprMon> out;
        const size_t n = js.size();
        size_t i = 0;

        auto skipWs = [&]() {
            while (i < n && (js[i] == ' ' || js[i] == '\t' || js[i] == '\n' || js[i] == '\r')) ++i;
        };
        auto readString = [&]() -> std::string {
            std::string s;
            if (i >= n || js[i] != '"') return s;
            ++i;
            while (i < n && js[i] != '"') {
                if (js[i] == '\\' && i + 1 < n) { ++i; s.push_back(js[i++]); }
                else s.push_back(js[i++]);
            }
            if (i < n && js[i] == '"') ++i;
            return s;
        };
        auto readNumber = [&]() -> double {
            skipWs();
            const size_t start = i;
            if (i < n && (js[i] == '-' || js[i] == '+')) ++i;
            while (i < n && ((js[i] >= '0' && js[i] <= '9') || js[i] == '.' || js[i] == 'e' || js[i] == 'E' ||
                             js[i] == '-' || js[i] == '+'))
                ++i;
            return start < i ? std::atof(js.substr(start, i - start).c_str()) : 0.0;
        };
        auto skipValue = [&](auto& self) -> void {
            skipWs();
            if (i >= n) return;
            if (js[i] == '"') {
                (void)readString();
            } else if (js[i] == '{' || js[i] == '[') {
                const char close = js[i] == '{' ? '}' : ']';
                int d = 0;
                while (i < n) {
                    if (js[i] == '"') { (void)readString(); continue; }
                    if (js[i] == '{' || js[i] == '[') ++d;
                    else if (js[i] == '}' || js[i] == ']') {
                        if (--d <= 0) { ++i; break; }
                    }
                    ++i;
                }
                (void)close;
            } else {
                while (i < n && js[i] != ',' && js[i] != '}' && js[i] != ']') ++i;
            }
            (void)self;
        };

        while (i < n && js[i] != '[') ++i;
        if (i >= n) return out;
        ++i;

        while (i < n) {
            skipWs();
            if (i >= n || js[i] == ']') break;
            if (js[i] == ',') { ++i; continue; }
            if (js[i] != '{') { ++i; continue; }
            ++i;

            HyprMon m;
            while (i < n) {
                skipWs();
                if (i >= n || js[i] == '}') { if (i < n) ++i; break; }
                if (js[i] == ',') { ++i; continue; }
                if (js[i] != '"') { ++i; continue; }
                const std::string key = readString();
                skipWs();
                if (i < n && js[i] == ':') ++i;
                skipWs();

                if (key == "name" && i < n && js[i] == '"') {
                    m.name = readString();
                } else if (key == "width") {
                    m.physW = int(std::lround(readNumber()));
                } else if (key == "height") {
                    m.physH = int(std::lround(readNumber()));
                } else if (key == "transform") {
                    m.transform = int(std::lround(readNumber()));
                } else if (key == "scale") {
                    m.scale = readNumber();
                } else if (key == "focused") {
                    if (js.compare(i, 4, "true") == 0) { m.focused = true; i += 4; }
                    else if (js.compare(i, 5, "false") == 0) { m.focused = false; i += 5; }
                    else skipValue(skipValue);
                } else if (key == "reserved" && i < n && js[i] == '[') {
                    ++i;
                    int vals[4] = {};
                    for (int k = 0; k < 4; ++k) {
                        skipWs();
                        vals[k] = int(std::lround(readNumber()));
                        skipWs();
                        if (i < n && js[i] == ',') ++i;
                    }
                    while (i < n && js[i] != ']') ++i;
                    if (i < n) ++i;
                    m.resL = vals[0]; m.resT = vals[1]; m.resR = vals[2]; m.resB = vals[3];
                } else {
                    skipValue(skipValue);
                }
            }
            if (!m.name.empty() && m.physW > 0 && m.physH > 0) {
                if ((m.transform % 2) != 0) std::swap(m.physW, m.physH);
                out.push_back(std::move(m));
            }
        }
        return out;
    }

    static std::vector<HyprMon> queryHyprlandMonitors()
    {
        const char* sig = std::getenv("HYPRLAND_INSTANCE_SIGNATURE");
        const char* xdg = std::getenv("XDG_RUNTIME_DIR");
        if (!sig || !sig[0] || !xdg || !xdg[0]) return {};

        std::string sockPath = std::string(xdg) + "/hypr/" + sig + "/.socket.sock";
        if (sockPath.size() >= sizeof(sockaddr_un::sun_path)) return {};

        const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return {};

        timeval tv { 0, 50000 }; // 50 ms hard cap so UI thread can never stall
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

        sockaddr_un addr {};
        addr.sun_family = AF_UNIX;
        std::memcpy(addr.sun_path, sockPath.c_str(), sockPath.size() + 1);
        if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
            close(fd);
            return {};
        }

        static constexpr char kReq[] = "j/monitors";
        if (write(fd, kReq, sizeof(kReq) - 1) != ssize_t(sizeof(kReq) - 1)) {
            close(fd);
            return {};
        }

        std::string resp;
        resp.reserve(4096);
        char buf[2048];
        for (;;) {
            const ssize_t r = read(fd, buf, sizeof buf);
            if (r <= 0) break;
            resp.append(buf, size_t(r));
            if (resp.size() > 131072) break;
        }
        close(fd);
        return resp.empty() ? std::vector<HyprMon>{} : parseHyprMonitors(resp);
    }

#ifdef MAQUINA_HAVE_XRANDR_HDR
    using FnOpenDisplay = Display* (*)(const char*);
    using FnCloseDisplay = int (*)(Display*);
    using FnDefaultRootWindow = Window (*)(Display*);
    using FnGetWindowAttributes = int (*)(Display*, Window, XWindowAttributes*);
    using FnTranslateCoordinates = int (*)(Display*, Window, Window, int, int, int*, int*, Window*);
    using FnQueryPointer = int (*)(Display*, Window, Window*, Window*, int*, int*, int*, int*, unsigned int*);
    using FnQueryTree = int (*)(Display*, Window, Window*, Window*, Window**, unsigned int*);
    using FnFree = int (*)(void*);
    using FnResizeWindow = int (*)(Display*, Window, unsigned int, unsigned int);
    using FnFlush = int (*)(Display*);
    using FnRRGetRes = XRRScreenResources* (*)(Display*, Window);
    using FnRRFreeRes = void (*)(XRRScreenResources*);
    using FnRRGetOut = XRROutputInfo* (*)(Display*, XRRScreenResources*, RROutput);
    using FnRRFreeOut = void (*)(XRROutputInfo*);
    using FnRRGetCrtc = XRRCrtcInfo* (*)(Display*, XRRScreenResources*, RRCrtc);
    using FnRRFreeCrtc = void (*)(XRRCrtcInfo*);

    bool ensureX11()
    {
        if (fInitDone) return fDpy != nullptr;
        fInitDone = true;
        fLibX11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!fLibX11) return false;
        fXOpenDisplay = reinterpret_cast<FnOpenDisplay>(dlsym(fLibX11, "XOpenDisplay"));
        fXCloseDisplay = reinterpret_cast<FnCloseDisplay>(dlsym(fLibX11, "XCloseDisplay"));
        fXDefaultRootWindow = reinterpret_cast<FnDefaultRootWindow>(dlsym(fLibX11, "XDefaultRootWindow"));
        fXGetWindowAttributes = reinterpret_cast<FnGetWindowAttributes>(dlsym(fLibX11, "XGetWindowAttributes"));
        fXTranslateCoordinates = reinterpret_cast<FnTranslateCoordinates>(dlsym(fLibX11, "XTranslateCoordinates"));
        fXQueryPointer = reinterpret_cast<FnQueryPointer>(dlsym(fLibX11, "XQueryPointer"));
        fXQueryTree = reinterpret_cast<FnQueryTree>(dlsym(fLibX11, "XQueryTree"));
        fXFree = reinterpret_cast<FnFree>(dlsym(fLibX11, "XFree"));
        fXResizeWindow = reinterpret_cast<FnResizeWindow>(dlsym(fLibX11, "XResizeWindow"));
        fXFlush = reinterpret_cast<FnFlush>(dlsym(fLibX11, "XFlush"));
        if (!fXOpenDisplay || !fXCloseDisplay || !fXDefaultRootWindow) return false;

        fDpy = fXOpenDisplay(nullptr);
        if (!fDpy) return false;

        fLibRR = dlopen("libXrandr.so.2", RTLD_LAZY | RTLD_LOCAL);
        if (fLibRR) {
            fRRGetRes = reinterpret_cast<FnRRGetRes>(dlsym(fLibRR, "XRRGetScreenResourcesCurrent"));
            if (!fRRGetRes) fRRGetRes = reinterpret_cast<FnRRGetRes>(dlsym(fLibRR, "XRRGetScreenResources"));
            fRRFreeRes = reinterpret_cast<FnRRFreeRes>(dlsym(fLibRR, "XRRFreeScreenResources"));
            fRRGetOut = reinterpret_cast<FnRRGetOut>(dlsym(fLibRR, "XRRGetOutputInfo"));
            fRRFreeOut = reinterpret_cast<FnRRFreeOut>(dlsym(fLibRR, "XRRFreeOutputInfo"));
            fRRGetCrtc = reinterpret_cast<FnRRGetCrtc>(dlsym(fLibRR, "XRRGetCrtcInfo"));
            fRRFreeCrtc = reinterpret_cast<FnRRFreeCrtc>(dlsym(fLibRR, "XRRFreeCrtcInfo"));
        }
        return true;
    }

    void queryX11(uintptr_t xwin, std::vector<XOutput>& outs, int& outX, int& outY, bool& hasPos,
                  bool& outEmbedded, int& outParentW, int& outParentH)
    {
        hasPos = false;
        outEmbedded = false;
        outParentW = 0;
        outParentH = 0;
        if (!ensureX11()) return;
        const Window root = fXDefaultRootWindow(fDpy);

        if (xwin != 0 && fXGetWindowAttributes && fXTranslateCoordinates) {
            XWindowAttributes attr {};
            if (fXGetWindowAttributes(fDpy, Window(xwin), &attr) && attr.map_state == IsViewable &&
                attr.width > 0 && attr.height > 0) {
                int rx = 0, ry = 0;
                Window child = 0;
                if (fXTranslateCoordinates(fDpy, Window(xwin), root, attr.width / 2, attr.height / 2,
                                           &rx, &ry, &child)) {
                    outX = rx;
                    outY = ry;
                    hasPos = true;
                }
                if (fXQueryTree) {
                    Window rootRet = 0, parent = 0;
                    Window* children = nullptr;
                    unsigned int nchildren = 0;
                    if (fXQueryTree(fDpy, Window(xwin), &rootRet, &parent, &children, &nchildren)) {
                        if (children && fXFree) fXFree(children);
                        if (parent != 0 && parent != rootRet) {
                            XWindowAttributes pAttr {};
                            if (fXGetWindowAttributes(fDpy, parent, &pAttr) &&
                                pAttr.width > 0 && pAttr.height > 0 && attr.x >= 0 && attr.y >= 0) {
                                outEmbedded = true;
                                outParentW = std::max(0, pAttr.width - attr.x);
                                outParentH = std::max(0, pAttr.height - attr.y);
                            }
                        }
                    }
                }
            }
        }
        if (!hasPos && fXQueryPointer) {
            // Non-Hyprland fallback before window is mapped: use pointer's monitor
            if (!std::getenv("HYPRLAND_INSTANCE_SIGNATURE")) {
                Window rRet = 0, cRet = 0;
                int rx = 0, ry = 0, wx = 0, wy = 0;
                unsigned int mask = 0;
                if (fXQueryPointer(fDpy, root, &rRet, &cRet, &rx, &ry, &wx, &wy, &mask)) {
                    outX = rx;
                    outY = ry;
                    hasPos = true;
                }
            }
        }

        if (fRRGetRes && fRRFreeRes && fRRGetOut && fRRFreeOut && fRRGetCrtc && fRRFreeCrtc) {
            if (XRRScreenResources* res = fRRGetRes(fDpy, root)) {
                for (int i = 0; i < res->noutput; ++i) {
                    XRROutputInfo* oi = fRRGetOut(fDpy, res, res->outputs[i]);
                    if (!oi) continue;
                    if (oi->connection == RR_Connected && oi->crtc != 0) {
                        if (XRRCrtcInfo* ci = fRRGetCrtc(fDpy, res, oi->crtc)) {
                            if (ci->width > 0 && ci->height > 0) {
                                XOutput xo;
                                xo.name.assign(oi->name, size_t(oi->nameLen));
                                xo.x = ci->x;
                                xo.y = ci->y;
                                xo.w = int(ci->width);
                                xo.h = int(ci->height);
                                outs.push_back(std::move(xo));
                            }
                            fRRFreeCrtc(ci);
                        }
                    }
                    fRRFreeOut(oi);
                }
                fRRFreeRes(res);
            }
        }
    }

    bool fInitDone = false;
    void* fLibX11 = nullptr;
    void* fLibRR = nullptr;
    Display* fDpy = nullptr;
    FnOpenDisplay fXOpenDisplay = nullptr;
    FnCloseDisplay fXCloseDisplay = nullptr;
    FnDefaultRootWindow fXDefaultRootWindow = nullptr;
    FnGetWindowAttributes fXGetWindowAttributes = nullptr;
    FnTranslateCoordinates fXTranslateCoordinates = nullptr;
    FnQueryPointer fXQueryPointer = nullptr;
    FnQueryTree fXQueryTree = nullptr;
    FnFree fXFree = nullptr;
    FnResizeWindow fXResizeWindow = nullptr;
    FnFlush fXFlush = nullptr;
    FnRRGetRes fRRGetRes = nullptr;
    FnRRFreeRes fRRFreeRes = nullptr;
    FnRRGetOut fRRGetOut = nullptr;
    FnRRFreeOut fRRFreeOut = nullptr;
    FnRRGetCrtc fRRGetCrtc = nullptr;
    FnRRFreeCrtc fRRFreeCrtc = nullptr;
#else
    void queryX11(uintptr_t, std::vector<XOutput>&, int&, int&, bool& hasPos,
                  bool& outEmbedded, int& outParentW, int& outParentH)
    {
        hasPos = false;
        outEmbedded = false;
        outParentW = 0;
        outParentH = 0;
    }
#endif
};

} // namespace maquina_ui

#endif // __linux__ && !DISTRHO_OS_MAC
