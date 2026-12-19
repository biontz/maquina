// RomCache.cpp - Process-wide ROM discovery & baseline state persistence.
// SPDX-License-Identifier: GPL-3.0-only

#include "RomCache.hpp"

#include "dsp56kBase/logging.h"
#undef LOGTOCONSOLE
#undef LOGTOFILE
#undef LOG
#undef LOGF
#undef HEX
#include "baseLib/logging.h"
#include "baseLib/filesystem.h"
#include "mdLib/mdromloader.h"
#include "mdLib/mdtypes.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

namespace maquina {
namespace elektron {

namespace {

void noopLog(const std::string&) {}

std::string homeDir()
{
    if (const char* h = std::getenv("HOME"))
        return h;
    return {};
}

std::string findRomInDir(const fs::path& dir, md::MachineModel model, int maxDepth = 1)
{
    std::error_code ec;
    if (dir.empty() || !fs::exists(dir, ec) || !fs::is_directory(dir, ec))
        return {};

    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (entry.is_regular_file(ec)) {
            if (entry.file_size(ec) != md::g_romSize)
                continue;
            std::vector<uint8_t> data;
            if (!baseLib::filesystem::readFile(data, entry.path().string()))
                continue;
            if (md::RomLoader::isRomForModel(data, model))
                return entry.path().string();
        } else if (maxDepth > 0 && entry.is_directory(ec)) {
            std::string found = findRomInDir(entry.path(), model, maxDepth - 1);
            if (!found.empty())
                return found;
        }
    }
    return {};
}

} // namespace

RomCache& RomCache::instance()
{
    static RomCache cache;
    return cache;
}

void RomCache::silenceLoggers()
{
    static std::once_flag once;
    std::call_once(once, []() {
        Logging::setLogFunc(&noopLog);
        baseLib::logging::setLogFunc(&noopLog);
    });
}

std::string RomCache::defaultRomDir()
{
    if (const char* env = std::getenv("MAQUINA_ROM_DIR")) {
        if (*env) return env;
    }
    std::string h = homeDir();
    if (!h.empty())
        return h + "/.local/share/maquina/roms";
    return "./roms";
}

RomEntry RomCache::loadRomLocked(bool isMono)
{
    const auto model = isMono ? md::MachineModel::Monomachine : md::MachineModel::Machinedrum;
    std::vector<std::pair<fs::path, int>> searchDirs;

    if (const char* env = std::getenv("MAQUINA_ROM_DIR")) {
        if (*env) searchDirs.emplace_back(env, 1);
    }
    const std::string h = homeDir();
    if (!h.empty()) {
        searchDirs.emplace_back(fs::path(h) / ".local/share/maquina/roms", 1);
    }
    if (const char* gm = std::getenv("GEARMULATOR_DATA_ROOT")) {
        if (*gm) {
            searchDirs.emplace_back(fs::path(gm) / "roms", 1);
            searchDirs.emplace_back(fs::path(gm), 1);
        }
    }
    if (!h.empty()) {
        searchDirs.emplace_back(fs::path(h) / ".local/share/The Usual Suspects", 2);
    }

    for (const auto& [dir, depth] : searchDirs) {
        std::string found = findRomInDir(dir, model, depth);
        if (!found.empty()) {
            auto buf = std::make_shared<std::vector<uint8_t>>();
            if (baseLib::filesystem::readFile(*buf, found) &&
                md::RomLoader::isRomForModel(*buf, model)) {
                return RomEntry{ std::move(buf), std::move(found) };
            }
        }
    }
    return {};
}

RomEntry RomCache::getRom(bool isMono)
{
    silenceLoggers();
    std::lock_guard<std::mutex> lock(fMutex);
    const int idx = isMono ? 1 : 0;
    if (!fSearched[idx] || !fRom[idx].valid()) {
        fRom[idx] = loadRomLocked(isMono);
        fSearched[idx] = true;
    }
    return fRom[idx];
}

std::string RomCache::cacheFilePath(bool isMono) const
{
    std::string h = homeDir();
    if (h.empty()) return {};
    fs::path dir = fs::path(h) / ".cache/maquina/elektron";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return (dir / (isMono ? "mm-1.32b-baseline-v1.state" : "md-1.63-baseline-v1.state")).string();
}

std::shared_ptr<const std::vector<uint8_t>> RomCache::getBaselineState(bool isMono)
{
    std::lock_guard<std::mutex> lock(fMutex);
    const int idx = isMono ? 1 : 0;
    if (fBaselineLoaded[idx])
        return fBaseline[idx];
    fBaselineLoaded[idx] = true;
    const std::string path = cacheFilePath(isMono);
    if (path.empty()) return {};
    auto buf = std::make_shared<std::vector<uint8_t>>();
    if (baseLib::filesystem::readFile(*buf, path) && !buf->empty()) {
        fBaseline[idx] = std::move(buf);
    }
    return fBaseline[idx];
}

void RomCache::saveBaselineState(bool isMono, const std::vector<uint8_t>& state)
{
    if (state.empty()) return;
    std::lock_guard<std::mutex> lock(fMutex);
    const int idx = isMono ? 1 : 0;
    auto buf = std::make_shared<std::vector<uint8_t>>(state);
    fBaseline[idx] = buf;
    fBaselineLoaded[idx] = true;
    const std::string path = cacheFilePath(isMono);
    if (!path.empty()) {
        const std::string tmp = path + ".tmp";
        if (baseLib::filesystem::writeFile(tmp, state)) {
            std::error_code ec;
            fs::rename(tmp, path, ec);
        }
    }
}

} // namespace elektron
} // namespace maquina
