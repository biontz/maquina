// SPDX-License-Identifier: GPL-3.0-only
// Maquina Ritmo - DPF plugin: MIDI in (clock, thru) -> drum notes out.
// Parameters in the order of RitmoLayout.hpp: groups of four, one Zynthian screen each, two per
// Push 2 / CLAP page; musical pages first, setup last. fValues stays in the engine's order.
#include "DistrhoPlugin.hpp"

#include <cstdlib>
#include <cstring>

#include "RitmoLayout.hpp"
#include "RitmoParams.hpp"
#include "RitmoPresets.generated.hpp"


START_NAMESPACE_DISTRHO

using namespace ritmo;

// The plugin's parameter index -> the engine's Param, and the port groups, from RitmoLayout.hpp
struct RitmoOrder {
    int param[kNumParams];
    char groupSymbol[2 * kNumParams / 8][24];
    const char* groupName[2 * kNumParams / 8];
    RitmoOrder()
    {
        static const char* const syms[] = {
#define RITMO_SYMS(title, zynA, zynB, a, b, c, d, e, f, g, h) a, b, c, d, e, f, g, h,
            RITMO_PAGES(RITMO_SYMS)
#undef RITMO_SYMS
        };
        static const char* const names[] = {
#define RITMO_NAMES(title, zynA, zynB, ...) zynA, zynB,
            RITMO_PAGES(RITMO_NAMES)
#undef RITMO_NAMES
        };
        static_assert(sizeof syms / sizeof syms[0] == kNumParams, "RitmoLayout.hpp must place every parameter once");
        for (int i = 0; i < kNumParams; ++i) param[i] = params().find(syms[i]);
        for (int g = 0; g < 2 * kNumParams / 8; ++g) {
            groupName[g] = names[g];
            int n = 0;
            for (const char* c = names[g]; *c && n < 23; ++c)
                if ((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9')) groupSymbol[g][n++] = *c;
                else if (*c >= 'A' && *c <= 'Z') groupSymbol[g][n++] = char(*c - 'A' + 'a');
                else if (n && groupSymbol[g][n - 1] != '_') groupSymbol[g][n++] = '_';
            while (n && groupSymbol[g][n - 1] == '_') --n;
            groupSymbol[g][n] = '\0';
        }
    }
};

static const RitmoOrder& order()
{
    static const RitmoOrder o;
    return o;
}

// Setup parameters a preset never touches (tools/ritmo_presets.py is_setup says the same)
static bool isSetup(const char* s)
{
    if (s[0] == 't' && s[1] >= '1' && s[1] <= '8' && s[2] == '_')
        return !std::strcmp(s + 3, "note") || !std::strcmp(s + 3, "channel") || !std::strcmp(s + 3, "role");
    static const char* const setup[] = {"clock_source", "tempo", "run", "midi_thru", "capture", "capture_to",
                                        "capture_bars", "tom_mode", "choke"};
    for (const char* x : setup)
        if (!std::strcmp(s, x)) return true;
    return false;
}

class RitmoPlugin : public Plugin {
public:
    RitmoPlugin()
        : Plugin(kNumParams, 1 + kNumFactoryPresets, 0)
    {
        for (uint32_t i = 0; i < kNumParams; ++i) fValues[i] = params().def[i].def;
        applySettings();
    }

protected:
    const char* getLabel() const override { return DISTRHO_PLUGIN_LABEL; }
    const char* getDescription() const override
    {
        return "Semi-random drum patterns on 8 tracks as MIDI notes: density and syncopation per track, Energy, "
               "Evolve and branches after Omnitone Rhythmi, and the Mutable Instruments Grids drum map "
               "(unofficial; not affiliated with Omnitone or Mutable Instruments).";
    }
    const char* getMaker() const override { return "Maquina"; }
    const char* getHomePage() const override { return "https://github.com/biontz/maquina"; }
    const char* getLicense() const override { return "GPL-3.0-only"; }
    uint32_t getVersion() const override { return d_version(0, 3, 0); }

    void initPortGroup(uint32_t groupId, PortGroup& group) override
    {
        group.symbol = order().groupSymbol[groupId];
        group.name = order().groupName[groupId];
    }

    void initProgramName(uint32_t index, String& name) override
    {
        name = index == 0 ? "Init" : kFactoryPresets[index - 1].name;
    }

    // groove parameters to their defaults, then the preset's; setup stays as it is
    void loadProgram(uint32_t index) override
    {
        for (int i = 0; i < kNumParams; ++i)
            if (!isSetup(params().def[i].symbol)) fValues[i] = params().def[i].def;
        if (index >= 1 && index <= uint32_t(kNumFactoryPresets)) {
            for (const char* c = kFactoryPresets[index - 1].values; *c;) {
                char sym[24];
                int n = 0;
                while (*c && *c != '=' && n < 23) sym[n++] = *c++;
                sym[n] = '\0';
                if (*c == '=') ++c;
                const float v = float(std::atof(c));
                while (*c && *c != ' ') ++c;
                while (*c == ' ') ++c;
                const int i = params().find(sym);
                if (i >= 0 && !isSetup(sym)) {
                    const ParamDef& d = params().def[i];
                    fValues[i] = v < d.min ? d.min : v > d.max ? d.max : v;
                }
            }
        }
        fDirty = true;
    }

    void initParameter(uint32_t index, Parameter& p) override
    {
        const ParamDef& d = params().def[order().param[index]];
        p.symbol = d.symbol;
        p.name = d.name;
        p.unit = d.unit;
        p.groupId = index / 4;
        p.ranges.min = d.min;
        p.ranges.max = d.max;
        p.ranges.def = d.def;
        p.hints = kParameterIsAutomatable;
        if (d.kind == kInt || d.kind == kEnum) p.hints |= kParameterIsInteger;
        if (d.kind == kToggle) p.hints |= kParameterIsBoolean | kParameterIsInteger;
        if (d.labels) {
            uint8_t n = 0;
            while (d.labels[n]) ++n;
            ParameterEnumerationValue* ev = new ParameterEnumerationValue[n];
            for (uint8_t i = 0; i < n; ++i) ev[i] = ParameterEnumerationValue(d.min + i, d.labels[i]);
            p.enumValues.count = n;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = ev;
        }
    }

    float getParameterValue(uint32_t index) const override
    {
        return index < kNumParams ? fValues[order().param[index]] : 0.f;
    }

    void setParameterValue(uint32_t index, float value) override
    {
        if (index >= kNumParams) return;
        float& v = fValues[order().param[index]];
        if (v == value) return;
        v = value;
        fDirty = true;
    }

    void activate() override
    {
        fClock = 0;
        fWasRolling = false;
        fMidiRunning = false;
        fLastMidiClock = UINT64_MAX;
    }

    void run(const float**, float**, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        if (fDirty) {
            applySettings();
            fDirty = false;
        }
        const double sr = getSampleRate();
        const int div = std::max(0, std::min(5, int(fValues[pDivision] + 0.5f)));
        const double spb = double(kStepsPerBeat[div]);
        const int source = int(fValues[pClockSource] + 0.5f);
        fSeq.beginBlock(fClock, frames);

        // MIDI in: clock / start / stop, everything else through
        bool midiClockActive = fLastMidiClock != UINT64_MAX && fClock - fLastMidiClock < uint64_t(sr);
        for (uint32_t i = 0; i < midiCount; ++i) {
            const MidiEvent& ev = midi[i];
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            const uint8_t st = d[0];
            if (st >= 0xF8 || st == 0xF2) {
                if (source != kClockAuto && source != kClockMidi) continue;
                handleMidiClock(st, d, ev.frame, spb, sr);
                midiClockActive = true;
                continue;
            }
            if (fValues[pThru] >= 0.5f && ev.size <= 3) {
                uint8_t b[3] = {d[0], ev.size > 1 ? d[1] : uint8_t(0), ev.size > 2 ? d[2] : uint8_t(0)};
                fSeq.pushThrough(ev.frame, b);
            }
        }

        // the play head for this block, from the chosen clock
        // Auto: MIDI clock only once it was started (a router may pass bare F8 ticks)
        const bool useMidi = source == kClockMidi || (source == kClockAuto && midiClockActive && fMidiRunning);
        if (!useMidi) {
            const TimePosition& pos = getTimePosition();
            // a host whose bar/beat position stands still while 'rolling' is stopped (Zynthian: Stop
            // on the Push stops zynseq, the JACK transport keeps 'rolling' with a frozen BBT)
            const bool bbtOk = pos.bbt.valid && pos.bbt.ticksPerBeat > 0.0 && pos.bbt.beatsPerMinute > 0.0;
            double bbtBeat = 0.0;
            if (bbtOk)
                bbtBeat = double(pos.bbt.bar - 1) * pos.bbt.beatsPerBar + double(pos.bbt.beat - 1) +
                          pos.bbt.tick / pos.bbt.ticksPerBeat;
            if (pos.playing && bbtOk) {
                if (bbtBeat == fLastBbtBeat) fStaleFrames += frames;
                else fStaleFrames = 0;
                fLastBbtBeat = bbtBeat;
            } else {
                fStaleFrames = 0;
                fLastBbtBeat = -1.0;
            }
            const bool bbtStale = fStaleFrames > 0;   // a playing host moves every block
            const bool hostPlaying = pos.playing && !bbtStale;
            const bool useHost = source == kClockHost || (source == kClockAuto && hostPlaying);
            bool rolling = false;
            double p0 = 0.0, rate = 0.0;
            if (useHost) {
                if (hostPlaying) {
                    rolling = true;
                    double bpm = fValues[pTempo], beat;
                    if (bbtOk) {
                        bpm = pos.bbt.beatsPerMinute;
                        beat = double(pos.bbt.bar - 1) * pos.bbt.beatsPerBar + double(pos.bbt.beat - 1) +
                               pos.bbt.tick / pos.bbt.ticksPerBeat;
                    } else {
                        beat = double(pos.frame) / sr * bpm / 60.0;
                    }
                    p0 = beat * spb;
                    rate = bpm / 60.0 / sr * spb;
                }
            } else if ((source == kClockInternal || source == kClockAuto) && fValues[pRun] >= 0.5f) {
                rolling = true;
                if (!fWasRolling) fPos = 0.0;
                p0 = fPos;
                rate = double(fValues[pTempo]) / 60.0 / sr * spb;
            }
            if (rolling) {
                // continuous: keep exactly where the last block ended (no double or lost steps)
                if (fWasRolling && std::abs(p0 - fExpected) < 0.01) p0 = fExpected;
                else if (fWasRolling) fSeq.allNotesOff(0); // relocated
                const double p1 = p0 + rate * frames;
                fSeq.advance(p0, p1, 0, frames, 1.0 / rate);
                fExpected = fPos = p1;
            } else if (fWasRolling) {
                fSeq.allNotesOff(0);
            }
            fWasRolling = rolling;
        } else {
            fWasRolling = false;
        }

        fSeq.sortEvents();
        for (int i = 0; i < fSeq.count(); ++i) {
            const MidiOut& o = fSeq.event(i);
            MidiEvent me;
            me.frame = o.frame;
            me.size = (o.data[0] & 0xF0) == 0xC0 || (o.data[0] & 0xF0) == 0xD0 ? 2 : 3;
            if (o.data[0] >= 0xF0) me.size = 1;
            std::memcpy(me.data, o.data, 3);
            me.data[3] = 0;
            me.dataExt = nullptr;
            if (!writeMidiEvent(me)) break;
        }
        fClock += frames;
    }

private:
    void handleMidiClock(uint8_t st, const uint8_t* d, uint32_t frame, double spb, double sr)
    {
        const uint64_t now = fClock + frame;
        switch (st) {
        case 0xFA: // start
            fMidiTicks = 0;
            fMidiRunning = true;
            fSeq.allNotesOff(frame);
            break;
        case 0xFB: fMidiRunning = true; break; // continue
        case 0xFC: // stop
            fMidiRunning = false;
            fSeq.allNotesOff(frame);
            break;
        case 0xF2: // song position: 16ths = 6 clocks each
            fMidiTicks = (uint64_t(d[1]) | (uint64_t(d[2]) << 7)) * 6;
            break;
        case 0xF8:
            if (fLastMidiClock != UINT64_MAX && now > fLastMidiClock) {
                const double interval = double(now - fLastMidiClock);
                fTickFrames = fTickFrames > 0.0 ? 0.8 * fTickFrames + 0.2 * interval : interval;
            }
            fLastMidiClock = now;
            if (!fMidiRunning) break;
            {
                const double p0 = double(fMidiTicks) / 24.0 * spb;
                ++fMidiTicks;
                const double p1 = double(fMidiTicks) / 24.0 * spb;
                const double stepFrames = fTickFrames > 0.0 ? fTickFrames * 24.0 / spb : sr * 0.125;
                fSeq.advance(p0, p1, frame, frame, stepFrames);
            }
            break;
        default: break;
        }
    }

    void applySettings()
    {
        applyParams(fValues, fSeq.settings);
        fSeq.setChaosSeed(chaosSeedOf(fValues));
        fSeq.invalidate();
    }

    float fValues[kNumParams];
    bool fDirty = false;
    Sequencer fSeq;
    uint64_t fClock = 0;      // samples since activate
    double fPos = 0.0;        // internal clock, in steps
    double fExpected = 0.0;   // where the last block ended
    bool fWasRolling = false;
    // MIDI clock
    bool fMidiRunning = false;
    uint64_t fMidiTicks = 0;
    uint64_t fLastMidiClock = UINT64_MAX;
    double fTickFrames = 0.0;
    // host position watch (frozen BBT)
    double fLastBbtBeat = -1.0;
    uint64_t fStaleFrames = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RitmoPlugin)
};

Plugin* createPlugin() { return new RitmoPlugin(); }

#if DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS
struct ClapRemotePage { const char* name; const char* symbols[8]; };
#include "RitmoPages.hpp"
const ClapRemotePage* d_clapRemotePages(uint32_t* count)
{
    *count = sizeof k_ritmo_remote_pages / sizeof k_ritmo_remote_pages[0];
    return k_ritmo_remote_pages;
}
#endif

END_NAMESPACE_DISTRHO
