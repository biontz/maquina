// Tests for CvSockets.hpp (Output menu, setup rules, calibration) and CvBus.hpp
// (shared-memory bus, including between two processes).
#include "CvBus.hpp"
#include "CvSockets.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static void testNames()
{
    CHECK(socketName(0) == "Off", "off");
    CHECK(socketName(kEs3First) == "ES-3 1", "%s", socketName(kEs3First).c_str());
    CHECK(socketName(kEs5GateFirst + 7) == "ES-5 Gate 8", "es5");
    CHECK(socketName(kEsx8CvFirst + 2) == "ESX-8CV 3", "cv");
    CHECK(socketName(kEsx8GtFirst + 4) == "ESX-8GT 5", "gt");
    CHECK(socketName(kNumSockets) == "Off", "out of range");
    CHECK(socketInfo(kEsx8GtFirst).kind == SocketKind::Gate && socketInfo(kEsx8CvFirst).kind == SocketKind::Cv, "kinds");
}

static void testAvailability()
{
    HardwareSetup hw; // ES-5 on ES-3 7/8, no expanders
    CHECK(socketAvailable(kEs3First + 5, hw) && !socketAvailable(kEs3First + 6, hw) && !socketAvailable(kEs3First + 7, hw), "ES-3 7/8 taken by ES-5");
    CHECK(socketAvailable(kEs5GateFirst, hw), "ES-5 gates");
    CHECK(!socketAvailable(kEsx8CvFirst, hw) && !socketAvailable(kEsx8GtFirst, hw), "no expanders set");
    hw.esx8CvHeader = 2; hw.esx8GtHeader = 4;
    CHECK(socketAvailable(kEsx8CvFirst, hw) && socketAvailable(kEsx8GtFirst + 7, hw), "expanders on 2 and 4");
    hw.esx8GtHeader = 3;
    CHECK(!socketAvailable(kEsx8GtFirst, hw), "header 3 not in safe mode");
    hw.es5SafeMode = false;
    CHECK(socketAvailable(kEsx8GtFirst, hw), "header 3 in full mode");
    hw.esx8GtHeader = 2;
    CHECK(!socketAvailable(kEsx8GtFirst, hw) && !socketAvailable(kEsx8CvFirst, hw), "same header twice");
    // The user's setup: ESX-8GT on header 1 (mirrors the ES-5 gates), ESX-8CV on 2.
    hw.es5SafeMode = true; hw.esx8GtHeader = 1; hw.esx8CvHeader = 2;
    CHECK(socketAvailable(kEsx8GtFirst, hw) && !socketAvailable(kEs5GateFirst, hw), "GT on header 1 replaces the ES-5 gate entries");
    CHECK(socketAvailable(kEsx8CvFirst + 7, hw), "CV on header 2");
    hw.esx8CvHeader = 1; hw.esx8GtHeader = 4;
    CHECK(!socketAvailable(kEsx8CvFirst, hw) && socketAvailable(kEs5GateFirst, hw), "CV cannot use header 1");
    hw.es5Pair = -1;
    CHECK(socketAvailable(kEs3First + 7, hw) && !socketAvailable(kEs5GateFirst, hw) && !socketAvailable(kEsx8CvFirst, hw), "no ES-5");
}

// The user's rack (2026-12-09): ES-5 on ES-3 7/8, ESX-8GT on GT2, ESX-8CV on GT4.
static void testUserRack()
{
    HardwareSetup hw;
    hw.es5Pair = 3; hw.esx8GtHeader = 2; hw.esx8CvHeader = 4;
    int cv = 0, gates = 0, es3 = 0;
    for (int s = 1; s < kNumSockets; ++s) {
        if (!socketAvailable(s, hw)) continue;
        const SocketInfo i = socketInfo(s);
        if (i.group == SocketGroup::Es3) ++es3;
        else if (i.kind == SocketKind::Cv) ++cv;
        else ++gates;
    }
    CHECK(es3 == 6 && cv == 8 && gates == 16, "user rack: %d ES-3, %d ESX-8CV, %d gates", es3, cv, gates);
}

static void testVoltsAndCalibration()
{
    HardwareSetup hw;
    CHECK(std::fabs(voltsToUnits(kEs3First, 5.f, hw) - 0.5f) < 1e-6f, "ES-3 default 10 V");
    CHECK(voltsToUnits(kEs3First, 20.f, hw) == 1.f, "ES-3 clamp");
    CHECK(voltsToUnits(kEsx8CvFirst, 0.f, hw) == 0.f, "ESX-8CV 0 V");
    const float c1 = voltsToUnits(kEsx8CvFirst, 1.f, hw);
    CHECK(std::fabs(c1 - std::nearbyint(2048.f / 5.33f)) < 0.5f, "ESX-8CV 1 V = %g", c1);
    CHECK(voltsToUnits(kEsx8CvFirst, 9.f, hw) == 2047.f && voltsToUnits(kEsx8CvFirst, -9.f, hw) == -2048.f, "ESX-8CV clamp");
    CHECK(voltsToUnits(kEs5GateFirst, 5.f, hw) == 0.f, "gates have no units");

    // Wizard: ES-3 socket really gives 9.8 V full scale and +0.02 V offset.
    SocketCal &c = hw.cal[kEs3First];
    CHECK(calibrateFromTwoPoints(c, 0.f, 0.02f, 0.4f, 0.4f * 9.8f + 0.02f), "wizard ok");
    const float u = voltsToUnits(kEs3First, 3.f, hw);
    CHECK(std::fabs(u * 9.8f + 0.02f - 3.f) < 1e-5f, "calibrated 3 V -> %g", u);
    SocketCal bad;
    CHECK(!calibrateFromTwoPoints(bad, 0.f, 1.f, 0.f, 2.f) && !calibrateFromTwoPoints(bad, 0.f, 1.f, 0.5f, -1.f), "wizard rejects nonsense");
}

static std::string busName() { return "/maquina-cv-test-" + std::to_string(getpid()); }

static void testBusInProcess()
{
    const std::string name = busName();
    CvBus reader, lfo, env;
    CHECK(reader.open(name.c_str()) && lfo.open(name.c_str()) && env.open(name.c_str()), "open");
    CHECK(lfo.registerWriter("LFO 1") && env.registerWriter("Env 1") && lfo.writerId() != env.writerId(), "register");
    CHECK(reader.read(kEsx8CvFirst, -1.f) == -1.f, "unwritten slot -> fallback");
    lfo.write(kEsx8CvFirst, 2.5f);
    reader.tick();
    CHECK(reader.read(kEsx8CvFirst) == 2.5f, "read");
    CHECK(reader.ownerName(kEsx8CvFirst) == "LFO 1", "owner %s", reader.ownerName(kEsx8CvFirst).c_str());
    CHECK(lfo.conflicts() == 0, "no conflict yet");
    env.write(kEsx8CvFirst, -1.f);
    CHECK(env.conflicts() == 1 && reader.read(kEsx8CvFirst) == -1.f && reader.ownerName(kEsx8CvFirst) == "Env 1", "last writer wins + conflict");
    for (uint32_t i = 0; i <= kStaleBlocks; ++i) reader.tick();
    CHECK(reader.read(kEsx8CvFirst, 0.f) == 0.f && reader.ownerName(kEsx8CvFirst).empty(), "stale -> fallback");
    env.write(kEsx8GtFirst, 1.f);
    env.unregisterWriter();
    CHECK(reader.read(kEsx8GtFirst, 0.f) == 0.f, "unregister frees sockets");
    lfo.write(-3, 1.f); lfo.write(kNumSockets, 1.f); lfo.write(kSocketOff, 1.f); // ignored, no crash
    reader.close(); lfo.close(); env.close();
    shm_unlink(name.c_str());
}

// A quiet but live writer (bypassed plugin) must keep its id, however long.
static void testQuietWriterKeepsId()
{
    const std::string name = busName() + "-q";
    CvBus reader, quiet;
    CHECK(reader.open(name.c_str()) && quiet.open(name.c_str()) && quiet.registerWriter("Quiet"), "open");
    for (uint32_t i = 0; i <= 20 * kStaleBlocks; ++i) reader.tick();
    CvBus others[kMaxWriters];
    int ok = 0;
    for (auto &b : others) ok += b.open(name.c_str()) && b.registerWriter("other");
    CHECK(ok == kMaxWriters - 1, "only the free ids are taken: %d", ok);
    for (auto &b : others) CHECK(b.writerId() != quiet.writerId(), "quiet writer's id not taken");
    for (auto &b : others) b.close();
    quiet.close(); reader.close();
    shm_unlink(name.c_str());
}

static void testBusAcrossProcesses()
{
    const std::string name = busName() + "-x";
    CvBus reader;
    CHECK(reader.open(name.c_str()), "open");
    const pid_t pid = fork();
    if (pid == 0) {
        CvBus w;
        if (!w.open(name.c_str()) || !w.registerWriter("Clock")) _exit(2);
        w.write(kEs5GateFirst + 2, 1.f);
        w.write(kEs3First + 1, 3.25f);
        _exit(0); // no unregister: like a crashed or killed plugin process
    }
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0, "child");
    reader.tick();
    CHECK(reader.read(kEs5GateFirst + 2) == 1.f && reader.read(kEs3First + 1) == 3.25f, "values from another process");
    CHECK(reader.ownerName(kEs3First + 1) == "Clock", "owner from another process");
    for (uint32_t i = 0; i <= kStaleBlocks; ++i) reader.tick();
    CHECK(reader.read(kEs5GateFirst + 2, 0.f) == 0.f, "dead process's gate goes off");
    // Its writer id is reusable because its process is gone.
    CvBus again[kMaxWriters];
    int ok = 0;
    for (auto &b : again) ok += b.open(name.c_str()) && b.registerWriter("w");
    CHECK(ok == kMaxWriters, "all writer ids usable after crash: %d", ok);
    for (auto &b : again) b.close();
    reader.close();
    shm_unlink(name.c_str());
}

int main()
{
    testNames();
    testAvailability();
    testUserRack();
    testVoltsAndCalibration();
    testBusInProcess();
    testQuietWriterKeepsId();
    testBusAcrossProcesses();
    std::printf(failures ? "test_bus: %d failures\n" : "test_bus: OK\n", failures);
    return failures ? 1 : 0;
}
