// Mod folders, load order, mods.settings and the build stamp. Taken from ItemXL's build.cpp (commit 8937cf9).
//
// Load order: mods.settings (Enabled=0 is skipped; the lowest Priority wins, so it is applied last); mods missing
// there come after the listed ones, by name, like the game does without mods.settings.
#include <windows.h>

#include "uixl.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

namespace uixl {

static std::string u8(const fs::path& p) { return p.u8string(); }

std::vector<std::string> list_dirs(const std::string& dir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(fs::u8path(dir), ec))
        if (e.is_directory(ec)) out.push_back(u8(e.path().filename()));
    std::sort(out.begin(), out.end());
    return out;
}

std::string own_binary_stamp() {
    HMODULE h = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&own_binary_stamp), &h))
        return "";
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(h, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return "";
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a)) return "";
    return std::to_string(((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow) + " " +
           std::to_string(((uint64_t)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime);
}

std::vector<Found> scan_files(const std::string& dir, const char* ext, bool recursive) {
    std::vector<Found> out;
    std::error_code ec;
    auto take = [&](const fs::directory_entry& e) {
        if (!e.is_regular_file(ec)) return;
        if (*ext && !ends_with(lower(u8(e.path().filename())), ext)) return;
        Found f;
        f.path = u8(e.path());
        f.size = e.file_size(ec);
        f.time = (long long)e.last_write_time(ec).time_since_epoch().count();
        out.push_back(std::move(f));
    };
    if (recursive) {
        for (auto it = fs::recursive_directory_iterator(fs::u8path(dir), ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) take(*it);
    } else {
        for (auto it = fs::directory_iterator(fs::u8path(dir), ec);
             !ec && it != fs::directory_iterator(); it.increment(ec)) take(*it);
    }
    std::sort(out.begin(), out.end(), [](const Found& a, const Found& b) { return a.path < b.path; });
    return out;
}

ModSettings read_mods_settings(const std::string& path) {
    ModSettings ms;
    Bytes b;
    if (path.empty() || !read_file(path, b)) return ms;
    std::istringstream in(std::string(b.begin(), b.end()));
    std::string line, section;
    while (std::getline(in, line)) {
        line = trim(line);
        if (starts_with(line, "\xEF\xBB\xBF")) line = line.substr(3);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[' && line.back() == ']') { section = lower(line.substr(1, line.size() - 2)); ms.by_name[section]; continue; }
        size_t eq = line.find('=');
        if (eq == std::string::npos || section.empty()) continue;
        std::string k = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
        if (k == "enabled") ms.by_name[section].enabled = v != "0";
        if (k == "priority") ms.by_name[section].priority = std::strtol(v.c_str(), nullptr, 10);
    }
    return ms;
}

std::vector<std::string> mod_order(const std::string& mods_dir, const ModSettings& ms) {
    const std::string own = lower(UIXL_OUTPUT_MOD);
    std::vector<std::string> listed, rest;
    for (auto& d : list_dirs(mods_dir)) {
        std::string l = lower(d);
        if (l == own || l == own + ".tmp" || l == own + ".old" || l == "mod0000_mergedfiles") continue;
        auto it = ms.by_name.find(l);
        if (it != ms.by_name.end()) { if (it->second.enabled) listed.push_back(d); }
        else rest.push_back(d);
    }
    // the same priority: the lower-case names decide, as without one (as Smooth UI's merger reads the game)
    std::sort(listed.begin(), listed.end(), [&](auto& a, auto& b) {
        long pa = ms.by_name.at(lower(a)).priority, pb = ms.by_name.at(lower(b)).priority;
        return pa != pb ? pa < pb : lower(a) < lower(b);
    });
    std::sort(rest.begin(), rest.end(), [](auto& a, auto& b) { return lower(a) < lower(b); });
    std::vector<std::string> win_first = listed;
    win_first.insert(win_first.end(), rest.begin(), rest.end());
    std::reverse(win_first.begin(), win_first.end());
    return win_first;
}

std::string now_text() {
    std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return buf;
}

}  // namespace uixl
