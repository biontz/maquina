// Maquina ES Out - sends the Maquina CV Tools bus to one ES-3 stereo pair.
//
// Load one instance per ES-3 pair you use and route its track / chain at unity
// gain and centre pan to the matching ADAT outputs of the interface. The
// instance on the pair that feeds the ES-5 (settings: es5_pair) sends the ES-5
// data (ES-5 gates, ESX-8GT, ESX-8CV); the others send two CV outputs.
//
// The hardware setup file (cvtools/common/CvSettings.hpp) is watched by a
// background thread and reloaded when it changes; the audio thread only picks
// up a finished copy.
//
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPlugin.hpp"

#include "CvBus.hpp"
#include "CvSettings.hpp"
#include "EsOutEngine.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <sys/stat.h>
#include <thread>
#include <time.h>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Params {
    kParamPair,
    kParamTest,
    kParamTestVolts,
    // outputs (read-only)
    kParamRole,
    kParamFinderPair,
    kParamWriters,
    kParamStatus,
    kParamCount
};

class EsOutPlugin : public Plugin {
public:
    EsOutPlugin()
        : Plugin(kParamCount, 0, 0)
    {
        fBusOk = fBus.open();
        fEngine.setSetup(loadSettings(fPath, &fSettingsErrors));
        fMtime = mtimeOf(fPath);
        fWatcher = std::thread([this] { watch(); });
    }

    ~EsOutPlugin() override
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
        return "Sends Maquina CV Tools outputs to one Expert Sleepers ES-3 pair (ES-5, ESX-8GT, ESX-8CV on the ES-5 pair).";
    }
    const char *getMaker() const override { return "Maquina"; }
    const char *getHomePage() const override { return "https://github.com/biontz/drum02"; }
    const char *getLicense() const override { return "GPL-3.0-only"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    void initParameter(uint32_t index, Parameter &p) override
    {
        switch (index) {
        case kParamPair: {
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.name = "ES-3 Pair";
            p.symbol = "pair";
            p.ranges = ParameterRanges(3, 0, 3);
            static ParameterEnumerationValue v[] = {{0, "1/2"}, {1, "3/4"}, {2, "5/6"}, {3, "7/8"}};
            p.enumValues.count = 4;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case kParamTest: {
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.name = "Test";
            p.symbol = "test";
            p.ranges = ParameterRanges(0, 0, kNumTestModes - 1);
            static ParameterEnumerationValue v[] = {{0, "Off"}, {1, "DC"}, {2, "Walk"}, {3, "Ramp"}, {4, "Pair finder"}, {5, "Tone"}};
            p.enumValues.count = kNumTestModes;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case kParamTestVolts:
            p.hints = kParameterIsAutomatable;
            p.name = "Test Volts";
            p.symbol = "test_volts";
            p.unit = "V";
            p.ranges = ParameterRanges(0.f, -10.f, 10.f);
            break;
        case kParamRole: {
            p.hints = kParameterIsOutput | kParameterIsInteger;
            p.name = "Role";
            p.symbol = "role";
            p.ranges = ParameterRanges(0, 0, 1);
            static ParameterEnumerationValue v[] = {{0, "CV pair"}, {1, "ES-5"}};
            p.enumValues.count = 2;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case kParamFinderPair: {
            p.hints = kParameterIsOutput | kParameterIsInteger;
            p.name = "Finder Pair";
            p.symbol = "finder_pair";
            p.ranges = ParameterRanges(0, 0, 4);
            static ParameterEnumerationValue v[] = {{0, "-"}, {1, "1/2"}, {2, "3/4"}, {3, "5/6"}, {4, "7/8"}};
            p.enumValues.count = 5;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case kParamWriters:
            p.hints = kParameterIsOutput | kParameterIsInteger;
            p.name = "Active Outputs";
            p.symbol = "active_outputs";
            p.ranges = ParameterRanges(0, 0, kNumSockets - 1);
            break;
        case kParamStatus: {
            p.hints = kParameterIsOutput | kParameterIsInteger;
            p.name = "Status";
            p.symbol = "status";
            p.ranges = ParameterRanges(0, 0, 2);
            static ParameterEnumerationValue v[] = {{0, "OK"}, {1, "Settings errors"}, {2, "No bus"}};
            p.enumValues.count = 3;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        }
    }

    float getParameterValue(uint32_t index) const override
    {
        switch (index) {
        case kParamPair: return float(fEngine.pair());
        case kParamTest: return float(fTest);
        case kParamTestVolts: return fTestVolts;
        case kParamRole: return fEngine.isEs5Pair() ? 1.f : 0.f;
        case kParamFinderPair: return fFinderPair;
        case kParamWriters: return fActive;
        case kParamStatus: return !fBusOk ? 2.f : fSettingsErrors > 0 ? 1.f : 0.f;
        }
        return 0.f;
    }

    void setParameterValue(uint32_t index, float value) override
    {
        switch (index) {
        case kParamPair: fEngine.setPair(int(value + 0.5f)); break;
        case kParamTest: fTest = std::max(0, std::min(kNumTestModes - 1, int(value + 0.5f))); break;
        case kParamTestVolts: fTestVolts = std::max(-10.f, std::min(10.f, value)); break;
        default: return;
        }
        fEngine.setTest(TestMode(fTest), fTestVolts);
    }

    // Test patterns follow sample time, anchored to the shared monotonic clock at
    // activation: real-time instances run in step with each other, and offline
    // renders (faster than real time) still see the right timing.
    void activate() override
    {
        fEngine.reset();
        fT0 = monotonicSeconds();
        fSamples = 0;
    }

    void run(const float **, float **outputs, uint32_t frames, const MidiEvent *, uint32_t) override
    {
        // A new settings file from the watcher thread (copy, no allocation).
        if (fStagedReady.load(std::memory_order_acquire)) {
            fEngine.setSetup(fStaged);
            fSettingsErrors = fStagedErrors;
            fStagedReady.store(false, std::memory_order_release);
        }
        const double t = fT0 + double(fSamples) / getSampleRate();
        fSamples += frames;

        fEngine.process(fBus, outputs[0], outputs[1], frames, t);
        fBus.tick();

        fFinderPair = fTest == int(TestMode::PairFinder) ? float(EsOutEngine::finderPair(t) + 1) : 0.f;
        if (++fCountDown <= 0 || fCountDown > 64) { // about 6 times a second
            fCountDown = 1;
            int active = 0;
            float v;
            bool smooth;
            for (int s = 1; s < kNumSockets; ++s) active += fBus.readSlot(s, v, smooth) ? 1 : 0;
            fActive = float(active);
        }
    }

private:
    static double monotonicSeconds()
    {
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return double(ts.tv_sec) + double(ts.tv_nsec) * 1e-9;
    }

    static int64_t mtimeOf(const std::string &path)
    {
        struct stat st{};
        if (stat(path.c_str(), &st) != 0) return -1;
        return int64_t(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec;
    }

    // Reload the settings file when it changes (polled every 500 ms).
    void watch()
    {
        std::unique_lock<std::mutex> lock(fWatchMutex);
        while (!fWatchCv.wait_for(lock, std::chrono::milliseconds(500), [this] { return fQuit; })) {
            const int64_t m = mtimeOf(fPath);
            if (m == fMtime || fStagedReady.load(std::memory_order_acquire)) continue;
            fMtime = m;
            int errors = 0;
            fStaged = loadSettings(fPath, &errors);
            fStagedErrors = errors;
            fStagedReady.store(true, std::memory_order_release);
        }
    }

    CvBus fBus;
    bool fBusOk = false;
    EsOutEngine fEngine;
    int fTest = 0;
    float fTestVolts = 0.f;
    float fFinderPair = 0.f;
    float fActive = 0.f;
    int fCountDown = 0;
    int fSettingsErrors = 0;
    double fT0 = 0.0;
    uint64_t fSamples = 0;

    const std::string fPath = settingsPath();
    int64_t fMtime = -1;
    HardwareSetup fStaged{};
    int fStagedErrors = 0;
    std::atomic<bool> fStagedReady{false};
    std::thread fWatcher;
    std::mutex fWatchMutex;
    std::condition_variable fWatchCv;
    bool fQuit = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EsOutPlugin)
};

Plugin *createPlugin() { return new EsOutPlugin(); }

END_NAMESPACE_DISTRHO
