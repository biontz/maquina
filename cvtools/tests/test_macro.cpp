// CV Macro: knob -> volts -> bus -> ES Out, slew, MIDI CC, socket changes.
#include "CvBus.hpp"
#include "CvMacroEngine.hpp"
#include "CvSettings.hpp"
#include "EsOutEngine.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main()
{
    const std::string name = "/maquina-cv-macro-" + std::to_string(getpid());
    CvBus reader, writer;
    CHECK(reader.open(name.c_str()) && writer.open(name.c_str()) && writer.registerWriter("CV Macro 1"), "open");
    CvMacroEngine m;
    const double sr = 48000.0;
    const uint32_t n = 128;

    // Ranges.
    MacroChannel c;
    c.value = 0.5f; c.range = MacroRange::Bi5;
    CHECK(CvMacroEngine::targetVolts(c) == 0.f, "bi5 middle = 0 V");
    c.value = 0.25f; c.range = MacroRange::Uni10;
    CHECK(CvMacroEngine::targetVolts(c) == 2.5f, "uni10 quarter = 2.5 V");
    c.value = 1.f; c.range = MacroRange::Uni8;
    CHECK(CvMacroEngine::targetVolts(c) == 8.f, "uni8 top = 8 V");
    c.value = 7.f; c.range = MacroRange::Bi10;
    CHECK(CvMacroEngine::targetVolts(c) == 10.f, "clamped");

    // Knob 1 -> ESX-8CV 3, knob 2 -> ES-5 Gate 4, knob 3 -> ES-3 1.
    m.ch[0] = {0.75f, kEsx8CvFirst + 2, MacroRange::Bi5, 0.f, 0};
    m.ch[1] = {0.6f, kEs5GateFirst + 3, MacroRange::Uni5, 0.f, 0};
    m.ch[2] = {0.2f, kEs3First, MacroRange::Uni10, 0.f, 74};
    m.process(writer, n, sr);
    reader.tick();
    CHECK(reader.read(kEsx8CvFirst + 2) == 2.5f, "knob 1 = 2.5 V: %g", reader.read(kEsx8CvFirst + 2));
    CHECK(reader.read(kEs5GateFirst + 3) == 1.f, "knob 2 above half -> gate on");
    CHECK(reader.read(kEs3First) == 2.f, "knob 3 = 2 V");
    float v; bool smooth;
    reader.readSlot(kEsx8CvFirst + 2, v, smooth);
    CHECK(smooth, "macro CV is smooth (ES Out ramps it)");

    // ES Out on 1/2 turns knob 3 into the ES-3 sample.
    EsOutEngine es;
    es.setSetup(parseSettings("es5_pair = 7/8\nesx8gt_header = 2\nesx8cv_header = 4\n"));
    es.setPair(0);
    std::vector<float> l(n), r(n);
    es.process(reader, l.data(), r.data(), n, 0.0);
    CHECK(std::fabs(l[n - 1] - 0.2f) < 1e-6f, "ES-3 1 sample %g", l[n - 1]);

    // MIDI CC 74 moves knob 3 only.
    bool changed[kMacroChannels];
    CHECK(m.midiCc(74, 127, changed) && changed[2] && !changed[0], "cc 74 -> knob 3");
    CHECK(!m.midiCc(75, 10, changed), "cc 75 unmapped");
    m.process(writer, n, sr);
    CHECK(reader.read(kEs3First) == 10.f, "cc moved knob 3 to 10 V");

    // Slew: 100 ms time constant -> after 100 ms about 63 %.
    m.ch[0].slewMs = 100.f;
    m.ch[0].value = 1.f; // target 5 V from 2.5 V
    const int blocks100ms = int(0.1 * sr / n);
    for (int b = 0; b < blocks100ms; ++b) m.process(writer, n, sr);
    const float got = reader.read(kEsx8CvFirst + 2);
    const float expect = 2.5f + 2.5f * float(1.0 - std::exp(-double(blocks100ms * n) / (0.1 * sr)));
    CHECK(std::fabs(got - expect) < 0.01f, "slew %g expect %g", got, expect);

    // Changing Output releases the old socket at once.
    m.ch[1].socket = kEsx8GtFirst;
    m.process(writer, n, sr);
    CHECK(reader.read(kEs5GateFirst + 3, -1.f) == -1.f, "old socket released");
    CHECK(reader.read(kEsx8GtFirst) == 1.f, "new socket written");

    // Output Off writes nothing.
    m.ch[1].socket = kSocketOff;
    m.process(writer, n, sr);
    CHECK(reader.read(kEsx8GtFirst, -1.f) == -1.f, "off releases too");

    reader.close(); writer.close();
    shm_unlink(name.c_str());
    std::printf(failures ? "test_macro: %d failures\n" : "test_macro: OK\n", failures);
    return failures ? 1 : 0;
}
