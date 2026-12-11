// UI.cpp - the CV Macro editor: 8 macro strips (Value, live volts, Range, Slew,
// CC, Output). Graphene look, cvtools/ui/CvEditor.hpp; mockup board "Macro".
// SPDX-License-Identifier: GPL-3.0-only

#include "CvEditor.hpp"
#include "Params.hpp"

START_NAMESPACE_DISTRHO

using namespace cvui;

namespace {
constexpr float kH = 506.f;
constexpr float kTop = 70.f;
constexpr float kSecH = 386.f;
constexpr float kColW = 126.f, kGap = 6.f;
} // namespace

class CvMacroUI : public CvEditor {
public:
    CvMacroUI()
        : CvEditor("CV MACRO", kH, kParamCount, paramDef)
    {
        static const char *const titles[] = {"MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4", "MACRO 5", "MACRO 6", "MACRO 7", "MACRO 8"};
        for (int i = 0; i < kMacroChannels; ++i) {
            const float x = 24 + float(i) * (kColW + kGap), in = x + 10, w = kColW - 20;
            const int value = kValue * kMacroChannels + i, out = kOutput * kMacroChannels + i,
                      range = kRange * kMacroChannels + i, slew = kSlew * kMacroChannels + i, cc = kCc * kMacroChannels + i;
            section(x, kTop, kColW, kSecH, titles[i]);
            knob(value, "Value", x + kColW / 2, kTop + 82, 56, [](float v) { return fmtNum(v * 100.f, "%.0f %%"); });
            // the volts this macro puts out now: from the bus, else from Value and Range
            readout(in, kTop + 140, w, 24, [this, value, out, range] {
                float lo = 0, hi = 5;
                macroRangeVolts(MacroRange(ivalue(range)), lo, hi);
                float v = lo + (hi - lo) * this->value(value);
                if (ivalue(out) > 0) v = bus().read(ivalue(out), v);
                return fmtNum(v, "%+.2f V");
            }, 12.f);
            menu(range, "Range", in, kTop + 186, w);
            box(slew, "Slew", in, kTop + 238, w, [](float v) { return fmtMs(v); });
            box(cc, "CC", in, kTop + 290, w, [](float v) { return v < 0.5f ? std::string("Off") : fmtNum(v, "%.0f"); });
            menu(out, "Output", in, kTop + 342, w);
            ownerLine(out, in, kTop + 370, w);
        }
    }

protected:
    // presets: values, ranges, slew, CC (not the output sockets)
    const char *presetId() const override { return "cv-macro"; }

private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvMacroUI)
};

UI *createUI() { return new CvMacroUI(); }

END_NAMESPACE_DISTRHO
