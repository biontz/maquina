// The OS floppy image in a folder (the "roms" folder): os353.img if it is there, otherwise the best of the
// floppy images (.img, .ede, .eda, .hfe). Shared by the program and the plug-in.
//  - files whose names start with "." are skipped: macOS leaves "._name" copies (AppleDouble metadata, 4 KB)
//    next to files that came from a zip or an exFAT/FAT drive, and "._ASR-10 OS.img" sorted before the real
//    image - the machine then started from a 4 KB file and never booted
//  - only floppy-sized images (up to 2 MB; an .hfe can be bigger): a SCSI drive image left in the folder is
//    not a floppy
//  - a name with "OS" as a word in it (os353.img, "ASR-10 OS v3.53.img", OS-V350.hfe) is preferred, then the
//    alphabetical order
#pragma once
#include "hfe_image.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

inline bool os_disk_name(const std::string &stem) {
    std::string s = stem;
    for (auto &c : s) c = (char)tolower((unsigned char)c);
    for (size_t i = s.find("os"); i != std::string::npos; i = s.find("os", i + 1)) {
        const bool before = i == 0 || !isalpha((unsigned char)s[i - 1]);
        const bool after = i + 2 >= s.size() || !isalpha((unsigned char)s[i + 2]);
        if (before && after) return true;
    }
    return false;
}

inline std::string find_os_disk(const std::string &dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path d = fs::u8path(dir);
    if (fs::is_regular_file(d / "os353.img", ec)) return (d / "os353.img").u8string();
    std::vector<fs::path> imgs;
    for (auto &e : fs::directory_iterator(d, ec)) {
        const std::string name = e.path().filename().u8string();
        if (name.empty() || name[0] == '.') continue;
        std::string ext = e.path().extension().u8string();
        for (auto &c : ext) c = (char)tolower((unsigned char)c);
        if (!hfe::is_floppy_image_ext(ext) || !e.is_regular_file(ec)) continue;
        const auto size = fs::file_size(e.path(), ec);
        if (ec || size < 1024 || (size > 2u * 1024 * 1024 && ext != ".hfe")) continue;
        imgs.push_back(e.path());
    }
    std::sort(imgs.begin(), imgs.end(), [](const fs::path &a, const fs::path &b) {
        const bool oa = os_disk_name(a.stem().u8string()), ob = os_disk_name(b.stem().u8string());
        if (oa != ob) return oa;
        return a.filename().u8string() < b.filename().u8string();
    });
    return imgs.empty() ? std::string() : imgs[0].u8string();
}
