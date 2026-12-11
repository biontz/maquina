// UI.cpp - the ES Out editor: OUTPUT (pair, test) | SOCKET MAP of the rack with
// each socket's owner and live value from the CV bus.
// Graphene look, cvtools/ui/CvEditor.hpp; mockup board "EsOut".
// SPDX-License-Identifier: GPL-3.0-only

#include "CvEditor.hpp"
#include "Params.hpp"

START_NAMESPACE_DISTRHO

using namespace cvui;

namespace {
constexpr float kH = 470.f;
constexpr float kTop = 70.f;
constexpr float kSecH = 350.f;
constexpr float kMapX = 296.f, kMapW = 780.f;
constexpr float kRowY = kTop + 64.f, kRowH = 33.f;

const char *headerName(int h)
{
    static const char *const n[] = {"-", "GT1", "GT2", "GT3", "GT4", "GT5", "GT6"};
    return h >= 0 && h <= 6 ? n[h] : "?";
}
} // namespace

class EsOutUI : public CvEditor {
public:
    EsOutUI()
        : CvEditor("ES OUT", kH, kParamCount, paramDef)
    {
        section(24, kTop, 260, kSecH, "OUTPUT");
        seg(kParamPair, "ES-3 Pair", 36, kTop + 50, 236, {"1/2", "3/4", "5/6", "7/8"});
        readout(36, kTop + 84, 236, 24, [this] {
            return ivalue(kParamRole) ? std::string("feeds the ES-5 + expanders") : std::string("CV pair (ES-3 sockets)");
        }, 11.f);
        menu(kParamTest, "Test", 36, kTop + 140, 236);
        box(kParamTestVolts, "Test Volts", 36, kTop + 192, 236, [](float v) { return fmtNum(v, "%+.2f V"); });
        caption(36, kTop + 230, "Status");
        readout(36, kTop + 248, 236, 24, [this] {
            const int st = ivalue(kParamStatus);
            std::string s = st == 2 ? "no bus" : st == 1 ? "settings errors" : "ok";
            if (ivalue(kParamTest) == 4) { // pair finder
                const int f = ivalue(kParamFinderPair);
                s += f > 0 ? std::string("  -  finder on ") + kFinderMenu[f].label.buffer() : "  -  finder: none";
            }
            return s;
        }, 11.f).textColor = [this] { return ivalue(kParamStatus) ? kWarn : kOrange; };
        caption(36, kTop + 284, "Active outputs");
        readout(36, kTop + 302, 236, 24, [this] { return std::to_string(ivalue(kParamWriters)); }, 11.f);

        section(kMapX, kTop, kMapW, kSecH, "SOCKET MAP");
    }

protected:
    void drawExtras() override
    {
        static const char *const groups[] = {"ES-3", "ES-5 GATES", "ESX-8CV", "ESX-8GT"};
        static const int first[] = {maquina::cv::kEs3First, maquina::cv::kEs5GateFirst, maquina::cv::kEsx8CvFirst,
                                    maquina::cv::kEsx8GtFirst};
        const float colW = (kMapW - 24) / 4;
        for (int g = 0; g < 4; ++g) {
            const float x = kMapX + 12 + colW * float(g);
            label(x + 4, kTop + 44, groups[g], ALIGN_LEFT, kOrange, 11);
            for (int i = 0; i < 8; ++i) {
                const int s = first[g] + i;
                const float y = kRowY + kRowH * float(i);
                const bool avail = maquina::cv::socketAvailable(s, hw());
                const bool gate = maquina::cv::socketInfo(s).kind == maquina::cv::SocketKind::Gate;
                float v = 0;
                bool smooth = false;
                const bool live = avail && bus().readSlot(s, v, smooth);
                beginPath();
                roundedRect(x, y, colW - 8, kRowH - 5, 3);
                fillColor(rgba(live ? Rgb {0x10, 0x11, 0x12} : Rgb {0x24, 0x25, 0x28}));
                fill();
                const float cy = y + (kRowH - 5) / 2;
                mono(x + 10, cy + 1, std::to_string(i + 1), ALIGN_LEFT, avail ? kChromeText : Rgb {0x4b, 0x50, 0x58}, 12, true);
                if (!avail) {
                    mono(x + 30, cy + 1, "not in rack", ALIGN_LEFT, Rgb {0x4b, 0x50, 0x58}, 10);
                    continue;
                }
                const std::string owner = live ? bus().ownerName(s) : std::string();
                if (!owner.empty()) {
                    scissor(x + 28, y, colW - 100, kRowH);
                    mono(x + 30, cy + 1, owner, ALIGN_LEFT, Rgb {0xa9, 0xab, 0xb0}, 10);
                    resetScissor();
                }
                if (!live) continue;
                if (gate) {
                    drawLedSmall(x + colW - 24, cy, v > 0.5f);
                } else {
                    mono(x + colW - 14, cy + 1, fmtNum(v, "%+.2f V"), ALIGN_RIGHT, kOrange, 11);
                }
            }
        }
        // the rack (maquina-cv.conf)
        const HardwareSetup &h = hw();
        char b[160];
        if (h.es5Pair < 0) std::snprintf(b, sizeof b, "rack: ES-3 only (no ES-5)   -   ~/.config/maquina-cv.conf");
        else
            std::snprintf(b, sizeof b, "rack: ES-5 on ES-3 %s  -  ESX-8CV on %s  -  ESX-8GT on %s  -  %s",
                          kPairMenu[std::max(0, std::min(3, h.es5Pair))].label.buffer(), headerName(h.esx8CvHeader),
                          headerName(h.esx8GtHeader), h.es5SafeMode ? "safe mode" : "all headers");
        mono(kMapX + 16, kRowY + kRowH * 8 + 12, b, ALIGN_LEFT, Rgb {0x7d, 0x86, 0x92}, 11);
    }

private:
    void drawLedSmall(float cx, float cy, bool on)
    {
        beginPath();
        circle(cx, cy, 5);
        fillColor(on ? rgba(kLedRed) : rgba({0x3a, 0x3b, 0x3f}));
        fill();
        if (on) {
            beginPath();
            circle(cx, cy, 11);
            fillPaint(radialGradient(cx, cy, 3, 11, rgba(kLedRed, 120), rgba(kLedRed, 0)));
            fill();
        }
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EsOutUI)
};

UI *createUI() { return new EsOutUI(); }

END_NAMESPACE_DISTRHO
