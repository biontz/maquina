// RomCache.hpp - Process-wide ROM loader & baseline state snapshot cache for MD 1.63 / MM 1.32b.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace maquina {
namespace elektron {

struct RomEntry {
    std::shared_ptr<const std::vector<uint8_t>> data;
    std::string path;
    bool valid() const { return data && !data->empty(); }
};

class RomCache {
public:
    static RomCache& instance();

    // Silence upstream gearmulator console loggers once per process.
    static void silenceLoggers();

    // Returns cached 8 MiB ROM bytes for Machinedrum (isMono=false) or Monomachine (isMono=true).
    RomEntry getRom(bool isMono);

    // Optional cached post-boot baseline state (loaded from / saved to ~/.cache/maquina/elektron/).
    std::shared_ptr<const std::vector<uint8_t>> getBaselineState(bool isMono);
    void saveBaselineState(bool isMono, const std::vector<uint8_t>& state);

    // User-facing hint path where ROMs should be placed.
    static std::string defaultRomDir();

private:
    RomCache() = default;
    std::string cacheFilePath(bool isMono) const;
    RomEntry loadRomLocked(bool isMono);

    std::mutex fMutex;
    bool fSearched[2] = { false, false };
    RomEntry fRom[2];
    bool fBaselineLoaded[2] = { false, false };
    std::shared_ptr<const std::vector<uint8_t>> fBaseline[2];
};

} // namespace elektron
} // namespace maquina
