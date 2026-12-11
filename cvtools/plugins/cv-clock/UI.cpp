// UI.cpp - the CV Clock editor: TRANSPORT | CLOCKS (4 rows)
// (Graphene look, cvtools/ui/CvEditor.hpp; mockup board "Clock").
// SPDX-License-Identifier: GPL-3.0-only

#include "CvEditor.hpp"
#include "Params.hpp"

START_NAMESPACE_DISTRHO

using namespace cvui;

namespace {
constexpr float kH = 400.f;
constexpr float kTop = 70.f;
constexpr float kSecH = 280.f;
} // namespace

class CvClockUI : public CvEditor {
public:
    CvClockUI()
        : CvEditor("CV CLOCK", kH, pCount, paramDef)
    {
        // ------------------------------------------------------------ TRANSPORT
        section(24, kTop, 300, kSecH, "TRANSPORT");
        led(300, kTop + 13, [this] { return state() & 32; });
        seg(pSource, "Source", 36, kTop + 50, 276, {"HOST", "INTERNAL"});
        box(pBpm, "BPM", 36, kTop + 104, 130, [](float v) { return fmtNum(v, "%.1f"); });
        readout(178, kTop + 104, 134, 26, [this] { return fmtNum(value(pBpmUsed), "%.1f bpm"); });
        caption(178, kTop + 86, "Now");
        seg(pRun, "Run", 36, kTop + 158, 130, {"STOP", "RUN"});
        seg(pResetOnJump, "Reset on Jump", 178, kTop + 158, 134, {"OFF", "ON"});
        menu(pResetOut, "Reset Out", 36, kTop + 212, 130);
        menu(pRunOut, "Run Out", 178, kTop + 212, 134);
        led(152, kTop + 203, [this] { return state() & 16; });
        ownerLine(pResetOut, 36, kTop + 240, 130);
        ownerLine(pRunOut, 178, kTop + 240, 134);

        // ------------------------------------------------------------ CLOCKS
        section(336, kTop, 740, kSecH, "CLOCKS");
        static const char *const heads[] = {"Output", "Rate", "Width", "Swing", "Shift"};
        static const float cols[] = {380, 586, 718, 832, 946};
        for (int c = 0; c < 5; ++c)
            caption(cols[c], kTop + 32, heads[c]);
        for (int i = 0; i < kClockOutputs; ++i) {
            const float y = kTop + 52 + 56.f * float(i);
            led(356, y + 13, [this, i] { return state() & (1 << i); });
            menu(pOut1 + i, "", cols[0], y, 194);
            ownerLine(pOut1 + i, cols[0], y + 28, 194);
            menu(pRate1 + i, "", cols[1], y, 120);
            box(pWidth1 + i, "", cols[2], y, 102, [](float v) { return fmtNum(v, "%.0f %%"); });
            box(pSwing1 + i, "", cols[3], y, 102, [](float v) { return fmtNum(v, "%.0f %%"); });
            box(pShift1 + i, "", cols[4], y, 110, [](float v) { return fmtNum(v, "%.0f %%"); });
        }
    }

protected:
    // presets: rates, widths, swing, shift, source, BPM, reset on jump (not Run or the sockets)
    const char *presetId() const override { return "cv-clock"; }
    bool presetParam(int p) const override { return p != pRun && CvEditor::presetParam(p); }

private:
    int state() const { return ivalue(pState); }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvClockUI)
};

UI *createUI() { return new CvClockUI(); }

END_NAMESPACE_DISTRHO
