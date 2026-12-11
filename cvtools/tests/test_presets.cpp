// CV Tools presets: parse/format, save, same-name replace, file name clash,
// rename, delete, list order, name cleaning.
#include "CvPresets.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <unistd.h>

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main()
{
    // parse / format round trip
    {
        CvPreset p;
        p.name = "Slow Pad";
        p.values = {{"env1_attack", 850.f}, {"glide_time", 120.5f}, {"retrigger", 0.f}};
        const std::string text = formatCvPreset("cv-voice", p);
        CvPreset q;
        CHECK(parseCvPreset(text, q), "parses");
        CHECK(q.name == "Slow Pad" && q.values.size() == 3 && q.values[1].first == "glide_time" && q.values[1].second == 120.5f,
              "round trip: %s %zu", q.name.c_str(), q.values.size());
        CHECK(!parseCvPreset("# nothing\nfoo = 1\n", q), "no name: not a preset");
        CHECK(parseCvPreset("name = X\ncategory = User\ntags = a\nbad = nope\nok = -3\n", q) && q.values.size() == 1 && q.values[0].second == -3.f,
              "skips category / tags / non-numbers");
    }
    // names
    CHECK(cleanPresetName("  a\tb\n ") == "a b", "clean: '%s'", cleanPresetName("  a\tb\n ").c_str());
    CHECK(cleanPresetName(std::string(40, 'x')).size() == kPresetNameMax, "max length");
    CHECK(cleanPresetName(std::string(31, 'x') + "\xc3\xa9").size() == 31, "no cut UTF-8");
    CHECK(presetFileStem("Slow Pad / 2") == "Slow_Pad___2", "file stem %s", presetFileStem("Slow Pad / 2").c_str());

    // files
    {
        const std::string root = std::filesystem::temp_directory_path().string() + "/maquina-preset-test-" + std::to_string(::getpid());
        setenv("MAQUINA_PRESET_DIR", root.c_str(), 1);
        const std::string dir = cvPresetDir("cv-voice");
        CHECK(dir == root + "/cv-voice", "dir %s", dir.c_str());
        CHECK(listCvPresets(dir).empty(), "no folder: empty list");

        CvPreset a{"beta", "", {{"x", 1.f}}}, b{"Alpha", "", {{"x", 2.f}}}, c{"beta?", "", {{"x", 3.f}}};
        CHECK(saveCvPreset(dir, "cv-voice", a) && saveCvPreset(dir, "cv-voice", b) && saveCvPreset(dir, "cv-voice", c), "saved");
        CHECK(a.path != c.path, "same file stem: second file '%s' '%s'", a.path.c_str(), c.path.c_str());
        auto l = listCvPresets(dir);
        CHECK(l.size() == 3 && l[0].name == "Alpha" && l[1].name == "beta" && l[2].name == "beta?", "sorted, case ignored");

        CvPreset a2{"beta", "", {{"x", 9.f}}}; // same name: replaces
        CHECK(saveCvPreset(dir, "cv-voice", a2) && a2.path == a.path, "same name: same file");
        l = listCvPresets(dir);
        CHECK(l.size() == 3 && l[1].values[0].second == 9.f, "replaced");

        CHECK(renameCvPreset(dir, "cv-voice", b, "Zeta") && b.name == "Zeta", "rename");
        l = listCvPresets(dir);
        CHECK(l.size() == 3 && l[2].name == "Zeta" && l[2].values[0].second == 2.f, "renamed, values kept");

        CHECK(deleteCvPreset(c) && listCvPresets(dir).size() == 2, "delete");
        std::filesystem::remove_all(root);
    }

    std::printf(failures ? "test_presets: %d failures\n" : "test_presets: OK\n", failures);
    return failures ? 1 : 0;
}
