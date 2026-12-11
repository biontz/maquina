// Maquina CV Voice - a monophonic MIDI-to-CV voice for Expert Sleepers ES-3 /
// ES-5 / ESX-8CV / ESX-8GT sockets (through Maquina ES Out): 1 V/oct pitch with
// glide, gate, trigger, velocity and two mod CVs.
//
// Parameter pages of 8 (Push / remote pages): Outputs, Glide & tuning, Mod A/B,
// then bend, velocity range, trigger length and the readouts; Env 1 / Env 2
// (appended later) after those.
//
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPlugin.hpp"

#include "Params.hpp"
#include "CvBus.hpp"
#include "CvSettings.hpp"
#include "CvVoiceEngine.hpp"
#include "CvVcoProfiles.hpp"
#include "CvCalibration.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <thread>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

class CvVoicePlugin : public Plugin {
public:
    CvVoicePlugin()
        : Plugin(pCount, 0, 0)
    {
        for (int i = 0; i < pCount; ++i) fValues[i] = kDefs[i].def;
        for (int i = 0; i < pCount; ++i) apply(uint32_t(i));
        fEngine.s.cvGateVolts = loadSettings().cvGateVolts;
        fEngine.setSampleRate(getSampleRate());
        fEngine.reset();
        fCal.prepare(getSampleRate());
        if (fBus.open() && fBus.registerWriter("CV Voice"))
            fBus.setWriterName("CV Voice " + std::to_string(fBus.writerId() + 1));
        loadVcoProfiles(fProfiles, nullptr, fProfilePath);
        fProfileMtime = mtimeOf(fProfilePath);
        updateTuning();
        fWatcher = std::thread([this] { watch(); });
    }

    ~CvVoicePlugin() override
    {
        {
            std::lock_guard<std::mutex> lock(fWatchMutex);
            fQuit = true;
        }
        fWatchCv.notify_all();
        if (fWatcher.joinable()) fWatcher.join();
    }

protected:
    const char *getLabel() const override { return DISTRHO_PLUGIN_LABEL; }
    const char *getDescription() const override
    {
        return "Monophonic MIDI to CV: 1 V/oct pitch with glide, gate, trigger, velocity and 2 mod CVs on Expert Sleepers ES-3 / ES-5 / ESX-8CV / ESX-8GT sockets (needs Maquina ES Out).";
    }
    const char *getMaker() const override { return "Maquina"; }
    const char *getHomePage() const override { return "https://github.com/biontz/drum02"; }
    const char *getLicense() const override { return "GPL-3.0-only"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    void initParameter(uint32_t index, Parameter &p) override
    {
        fillParameter(kDefs[index], p);
        p.groupId = paramGroup(index);
    }

    void initPortGroup(uint32_t groupId, PortGroup &g) override { fillPortGroup(kGroups, kNumGroups, groupId, g); }

    // Inputs: the sidechain (the VCO's audio back from an interface input, for
    // Calibrate). Sidechain, so Machinista still treats CV Voice as an instrument.
    // No port group: DPF's CLAP and VST3 wrappers check the group before the
    // sidechain flag, and a grouped first input becomes the main input (Bitwig
    // then shows no sidechain selector).
    void initAudioPort(bool input, uint32_t index, AudioPort &port) override
    {
        if (!input) {
            Plugin::initAudioPort(input, index, port); // keep audio_out_1/2
            return;
        }
        port.hints = kAudioPortIsSidechain;
        port.name = index == 0 ? "VCO In L" : "VCO In R";
        port.symbol = index == 0 ? "vco_in_l" : "vco_in_r";
    }

    float getParameterValue(uint32_t index) const override
    {
        switch (index) {
        case pPitchVolts: return fEngine.lastPitchVolts();
        case pGate: return fEngine.gate() ? 1.f : 0.f;
        case pConflicts: return float(fBus.conflicts());
        case pEnv1Volts: return fEngine.envVolts(0);
        case pEnv2Volts: return fEngine.envVolts(1);
        case pProfileState: return float(fProfileState);
        case pNoteNow: return float(fEngine.s.rootNote) + fEngine.nominalSemis();
        case pCalState: return float(int(fCal.state()));
        case pCalStep: return float(fCal.step());
        case pCalHz: return fCal.lastHz();
        default: return fValues[index];
        }
    }

    void setParameterValue(uint32_t index, float v) override
    {
        if (isOutput(index)) return;
        fValues[index] = v;
        apply(index);
    }

    void sampleRateChanged(double sr) override
    {
        fEngine.setSampleRate(sr);
        fCal.prepare(sr);
    }

    void activate() override
    {
        fEngine.setSampleRate(getSampleRate());
        fEngine.reset();
        fCal.prepare(getSampleRate()); // also cancels a run
    }

    void deactivate() override { fCal.cancel(); }

    void run(const float **inputs, float **outputs, uint32_t frames, const MidiEvent *midi, uint32_t midiCount) override
    {
        for (uint32_t i = 0; i < midiCount; ++i) {
            const MidiEvent &e = midi[i];
            if (e.size <= MidiEvent::kDataSize) fEngine.midi(e.data, e.size);
        }
        if (fStagedReady.load(std::memory_order_acquire)) { // the profile file changed
            fProfiles = fStaged;
            fStagedReady.store(false, std::memory_order_release);
            updateTuning();
        }
        const CalibrationRun::Output c = fCal.process(inputs[0], inputs[1], frames);
        fEngine.cal.active = c.active;
        fEngine.cal.volts = c.volts;
        fEngine.cal.gate = c.gate;
        fEngine.process(fBus, frames, getSampleRate());
        for (uint32_t i = 0; i < frames; ++i) outputs[0][i] = outputs[1][i] = 0.f;
    }

private:
    static bool isOutput(uint32_t index) { return index >= pCount || isOutputKind(kDefs[index].kind); }

    static int64_t mtimeOf(const std::string &path)
    {
        struct stat st{};
        if (stat(path.c_str(), &st) != 0) return -1;
        return int64_t(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec;
    }

    // Background thread: reload the VCO profile file when it changes (polled
    // every 500 ms; the audio thread picks up the finished copy in run()), and
    // during a calibration (polled every 20 ms) analyse each step and save the
    // result into the profile slot.
    void watch()
    {
        std::unique_lock<std::mutex> lock(fWatchMutex);
        for (;;) {
            const auto period = std::chrono::milliseconds(fCal.running() || fCal.analysisPending() ? 20 : 500);
            if (fWatchCv.wait_for(lock, period, [this] { return fQuit; })) break;
            if (fCal.analysisPending()) fCal.analyze();
            CalFit fit;
            if (fCal.takeResult(fit)) saveCalibration(fit);
            const int64_t m = mtimeOf(fProfilePath);
            if (m == fProfileMtime || fStagedReady.load(std::memory_order_acquire)) continue;
            fProfileMtime = m;
            loadVcoProfiles(fStaged, nullptr, fProfilePath);
            fStagedReady.store(true, std::memory_order_release);
        }
    }

    // A good calibration into the slot chosen when it started (background thread).
    // The file watcher then reloads it, so every instance gets the new profile.
    void saveCalibration(const CalFit &fit)
    {
        VcoProfiles profiles;
        VcoNames names;
        loadVcoProfiles(profiles, &names, fProfilePath);
        const size_t i = size_t(fCalSlot - 1);
        profiles[i].used = true;
        profiles[i].voltsPerOct = fit.voltsPerOct;
        profiles[i].hzAt0V = fit.hzAt0V;
        profiles[i].socket = fCalSocket;
        if (names[i].empty()) names[i] = "VCO " + std::to_string(fCalSlot);
        if (!saveVcoProfiles(profiles, names, fProfilePath)) d_stderr2("CV Voice: could not write %s", fProfilePath.c_str());
    }

    // Calibrate switched on: start a run (slot and socket fixed now); off: cancel.
    void calibrateChanged(bool on)
    {
        if (on == fCalOn) return;
        fCalOn = on;
        if (!on) {
            fCal.cancel();
            return;
        }
        fCalSlot = clampInt(fValues[pProfile], 1, kVcoProfiles);
        fCalSocket = fEngine.s.pitchOut;
        fCal.start(fEngine.s.rootNote, fValues[pProfileTune] >= 0.5f);
    }

    // Tuning mode -> the engine's pitch scale and offset (docs/calibration.md).
    void updateTuning()
    {
        VoiceSettings &s = fEngine.s;
        const TuningMode mode = TuningMode(clampInt(fValues[pTuning], 0, int(TuningMode::Count) - 1));
        PitchTuning t;
        fProfileState = kProfileOff;
        if (mode == TuningMode::Manual)
            t = manualTuning(clampFloat(fValues[pScaleTrim], -100.f, 100.f), clampFloat(fValues[pTuneOffset], -1200.f, 1200.f));
        else if (mode == TuningMode::Vco) {
            const VcoProfile &p = fProfiles[size_t(clampInt(fValues[pProfile], 1, kVcoProfiles) - 1)];
            t = profileTuning(p, s.rootNote, fValues[pProfileTune] >= 0.5f);
            fProfileState = !p.used ? kProfileEmpty : p.socket > 0 && p.socket != s.pitchOut ? kProfileOtherSocket : kProfileOk;
        }
        s.pitchScale = t.scale;
        s.pitchOffsetVolts = t.offsetVolts;
    }

    void apply(uint32_t index)
    {
        VoiceSettings &s = fEngine.s;
        const ParamDef &d = kDefs[index];
        const float v = fValues[index];
        const int iv = clampInt(v, int(d.min), int(d.max));
        const float fv = clampFloat(v, d.min, d.max);
        switch (index) {
        case pPitchOut: s.pitchOut = iv; break;
        case pGateOut: s.gateOut = iv; break;
        case pTrigOut: s.trigOut = iv; break;
        case pVelOut: s.velOut = iv; break;
        case pModAOut: s.modOut[0] = iv; break;
        case pModBOut: s.modOut[1] = iv; break;
        case pChannel: s.channel = iv; break;
        case pPriority: s.priority = NotePriority(iv); break;
        case pGlideMode: s.glideMode = GlideMode(iv); break;
        case pGlideShape: s.glideShape = GlideShape(iv); break;
        case pGlideTime: s.glideMs = fv; break;
        case pRetrigger: s.retrigger = iv != 0; break;
        case pRootNote: s.rootNote = iv; break;
        case pTranspose: s.transposeOct = iv; break;
        case pSemitone: s.semitone = iv; break;
        case pFine: s.fineCents = fv; break;
        case pModASource: s.modSource[0] = ModSource(iv); break;
        case pModACc: s.modCc[0] = iv; break;
        case pModARange: s.modRange[0] = MacroRange(iv); break;
        case pModASlew: s.modSlewMs[0] = fv; break;
        case pModBSource: s.modSource[1] = ModSource(iv); break;
        case pModBCc: s.modCc[1] = iv; break;
        case pModBRange: s.modRange[1] = MacroRange(iv); break;
        case pModBSlew: s.modSlewMs[1] = fv; break;
        case pBendRange: s.bendRange = iv; break;
        case pVelRange: s.velRange = MacroRange(iv); break;
        case pTrigLength: s.trigMs = fv; break;
        case pEnv1Out: case pEnv2Out: s.envOut[index == pEnv2Out] = iv; break;
        case pEnv1Attack: case pEnv2Attack: s.env[index == pEnv2Attack].attackMs = fv; break;
        case pEnv1Decay: case pEnv2Decay: s.env[index == pEnv2Decay].decayMs = fv; break;
        case pEnv1Sustain: case pEnv2Sustain: s.env[index == pEnv2Sustain].sustain = fv * 0.01f; break;
        case pEnv1Release: case pEnv2Release: s.env[index == pEnv2Release].releaseMs = fv; break;
        case pEnv1Range: case pEnv2Range: s.envRange[index == pEnv2Range] = MacroRange(iv); break;
        case pEnv1Vel: case pEnv2Vel: s.envVel[index == pEnv2Vel] = fv * 0.01f; break;
        default: break;
        }
        if (index == pCalibrate) calibrateChanged(iv != 0);
        // tuning depends on these (Root Note: profile tune; Pitch Out: socket check)
        if (index == pTuning || index == pScaleTrim || index == pTuneOffset || index == pProfile || index == pProfileTune
            || index == pRootNote || index == pPitchOut)
            updateTuning();
    }

    CvBus fBus;
    CvVoiceEngine fEngine;
    float fValues[pCount] = {};

    CalibrationRun fCal;
    bool fCalOn = false;
    int fCalSlot = 1;          // set when a run starts (audio thread), read by saveCalibration
    int fCalSocket = kSocketOff; // after takeResult (acquire): no race

    const std::string fProfilePath = vcoProfilesPath();
    VcoProfiles fProfiles{};
    int fProfileState = kProfileOff;
    int64_t fProfileMtime = -1;
    VcoProfiles fStaged{};
    std::atomic<bool> fStagedReady{false};
    std::thread fWatcher;
    std::mutex fWatchMutex;
    std::condition_variable fWatchCv;
    bool fQuit = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvVoicePlugin)
};

Plugin *createPlugin() { return new CvVoicePlugin(); }

#if DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS
// CLAP remote-controls pages (Bitwig): tools/pages.py CV_PAGES, generated by
// tools/gen_cv_pages.py; the hook and page struct come from patches/dpf/0002.
struct ClapRemotePage { const char *name; const char *symbols[8]; };
#include "../RemotePages.generated.hpp"

const ClapRemotePage *d_clapRemotePages(uint32_t *const count)
{
    *count = uint32_t(sizeof k_cv_voice_remote_pages / sizeof k_cv_voice_remote_pages[0]);
    return k_cv_voice_remote_pages;
}
#endif

END_NAMESPACE_DISTRHO
