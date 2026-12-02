// UIXL as a TW3SE plugin: UIXL.dll in <game>\bin\x64_dx12\tw3se\plugins\.
//
// TW3SE calls TW3SE_PluginLoad on the game's main thread before the engine starts up, so the build below is done
// before the game reads its mods. When nothing changed since the last start (uixl.stamp), it only compares the
// stamp; otherwise it rebuilds <game>\Mods\mod00000_UIXL (build.cpp).
//
// Console command (TW3SE console / pipe):
//   /uixl            summary of the last build
//   /uixl version    UIXL, TW3SE and game build
//   /uixl report    errors, conflicts and warnings of the last build (all of it: uixl_report.txt)
//   /uixl rebuild   builds again now; the game reads the result at its next start
//   /uixl reload     builds now while the game runs, as a change of a file does (see "changes while the game runs")
//   /uixl live on|off   watch the mods' uixl folders while the game runs (on by default, for this session)
//
// Native for WitcherScript (uixl.ws, script.cpp): UIXL_Log(text) writes a message of the runtime to the TW3SE log.
// Settings: UIXL.ini next to UIXL.dll; [UIXL] debug=1 makes the runtime report every hook call (phase 17); stats=1 logs
// slow frames with the hooks in them and a summary every 10 s; live=0 turns the watching off from the start.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "tw3se/tw3se.h"
#include "uixl.hpp"
#include "version.hpp"

static const TW3SE_Interface* g_api = nullptr;
static std::string g_summary = "UIXL has not run yet";
static std::string g_env;
static uixl::BuildOptions g_opt;
static int g_messages = 0;
static std::vector<std::wstring> g_watch_files;   // the mods' files the start's build read (live changes)
static std::wstring wide(const std::string& s);

static std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

// <game>\bin\x64_dx12\witcher3.exe -> <game>
static std::string game_folder() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    std::wstring p(buf, n);
    for (int up = 0; up < 3; up++) {
        size_t s = p.find_last_of(L"\\/");
        if (s == std::wstring::npos) return {};
        p.resize(s);
    }
    return utf8(p);
}

// the folder of UIXL.dll (under MO2: the mod's folder through its virtual file system)
static std::string dll_folder() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&dll_folder), &self);
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(self, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    std::wstring p(buf, n);
    size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? std::string() : utf8(p.substr(0, s));
}

static std::string documents_folder() {
    PWSTR path = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path))) out = utf8(path);
    CoTaskMemFree(path);
    return out;
}

static void log_line(const std::string& m) {
    if (g_api) g_api->Log("UIXL", "%s", m.c_str());
}

// UIXL.ini: [UIXL] debug=1, stats=1 (anything else, or no file: off), live=0 (anything else, or no file: on). Read as a
// plain file: GetPrivateProfileInt did not see the file under MO2's virtual file system (game test T5), plain reads do
// (UIXL reads the mods the same way). Returns the key's value, or def without the file or the key.
static std::string ini_value(const char* key, const char* def) {
    uixl::Bytes b;
    if (!uixl::read_file(dll_folder() + "\\UIXL.ini", b)) return def;
    std::string all(b.begin(), b.end()), section;
    size_t p = 0;
    while (p < all.size()) {
        size_t e = all.find('\n', p);
        if (e == std::string::npos) e = all.size();
        std::string line = uixl::trim(all.substr(p, e - p));
        p = e + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') { section = uixl::lower(line); continue; }
        size_t eq = line.find('=');
        if (section != "[uixl]" || eq == std::string::npos) continue;
        if (uixl::lower(uixl::trim(line.substr(0, eq))) == key) return uixl::trim(line.substr(eq + 1));
    }
    return def;
}
static bool ini_flag(const char* key) { return ini_value(key, "0") == "1"; }
static bool ini_debug() { return ini_flag("debug"); }

static void run_build(bool force) {
    try {
        g_opt.force = force;
        g_opt.debug = ini_debug();
        g_opt.stats = ini_flag("stats");
        uixl::BuildResult r = uixl::build(g_opt);
        for (auto& w : r.watch) g_watch_files.push_back(wide(w));
        if (!r.built) {
            g_summary = "UIXL: nothing changed since the last start";
        } else {
            char buf[320];
            std::snprintf(buf, sizeof buf,
                          "UIXL: %d files hooked, %d hooks, %d conflicts, %d errors, %d warnings%s. Report: %s\\uixl_report.txt",
                          r.files_written, r.hooks, r.conflicts, r.errors, r.warnings, g_opt.debug ? ", debug on" : g_opt.stats ? ", stats on" : "",
                          g_opt.out_mod.c_str());
            g_summary = buf;
        }
    } catch (const std::exception& e) {
        g_summary = std::string("UIXL failed: ") + e.what();
    } catch (...) {
        g_summary = "UIXL failed with an unknown error";
    }
    log_line(g_summary);
}

// the sections CONFLICTS, ERRORS and WARNINGS of uixl_report.txt
static std::string report_problems() {
    uixl::Bytes b;
    if (!uixl::read_file(g_opt.out_mod + "\\uixl_report.txt", b)) return "no report yet (" + g_opt.out_mod + ")";
    std::string text(b.begin(), b.end()), out;
    bool in = false;
    for (auto& line : uixl::split(text, '\n')) {
        if (!line.empty() && line[0] != ' ')
            in = uixl::starts_with(line, "CONFLICTS") || uixl::starts_with(line, "ERRORS") || uixl::starts_with(line, "WARNINGS");
        if (in) out += line + "\n";
    }
    return out + "runtime messages this session: " + std::to_string(g_messages) + " (TW3SE log)";
}

// ---- changes while the game runs (as ItemXL does it) --------------------------------------------------------------
// A thread of the lowest priority looks once a second at the size and date of exactly the files in the mods' uixl
// folders that the start's build read (no folder listing while the game runs; a new file or mod is seen at the next
// start or with /uixl reload). When one changed and stays the same for a second, it runs the build's checks in memory
// (nothing is written) and logs the errors and conflicts at once; the game takes the change at its next start, when
// the build writes mod00000_UIXL. Should LOOK_STRIKES looks in a row cost more than LOOK_LIMIT, the watching stops
// for the session. A look's cost is the thread's own CPU time, not the time on the clock: the thread runs at the lowest
// CPU and I/O priority, so while the game is busy (loading, compiling scripts) it waits long, and waiting costs the
// game nothing (game test: 236 ms on the clock for 10 files during the game's start).
static std::thread* g_watch = nullptr;
static std::atomic<bool> g_stop{false}, g_reload{false}, g_live_on{true};
static std::mutex g_logs_m;
static std::vector<std::string> g_logs;
static const double LOOK_LIMIT_MS = 50;   // CPU time of one look; GetThreadTimes counts in steps of about 16 ms
static const int LOOK_STRIKES = 3;

// the CPU time this thread has used, in ms
static double thread_cpu_ms() {
    FILETIME created, exited, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)) return 0;
    auto ticks = [](const FILETIME& t) { return (double)(((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime); };
    return (ticks(kernel) + ticks(user)) / 10000.0;   // 100 ns units
}

static void flush_logs(void*) {
    std::vector<std::string> l;
    {
        std::lock_guard<std::mutex> g(g_logs_m);
        l.swap(g_logs);
    }
    for (auto& m : l) log_line(m);
}

static void live_log(const std::string& m) {
    {
        std::lock_guard<std::mutex> g(g_logs_m);
        g_logs.push_back(m);
    }
    g_api->RunOnMainThread(&flush_logs, nullptr);
}

static std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

// size and date of each file: one call per file, no folder listing
static std::vector<std::string> signature(const std::vector<std::wstring>& files) {
    std::vector<std::string> s;
    for (auto& f : files) {
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d))
            s.push_back(std::to_string(d.nFileSizeLow) + ":" + std::to_string(d.ftLastWriteTime.dwLowDateTime));
        else s.push_back("-");
    }
    return s;
}

// the mod folder a watched file lies in (lower case): Mods\<mod>\uixl\...
static std::string mod_of(const std::wstring& file) {
    std::wstring dir = wide(g_opt.mods_dir) + L"\\";
    if (file.size() <= dir.size() || _wcsnicmp(file.c_str(), dir.c_str(), dir.size()) != 0) return "";
    std::wstring rest = file.substr(dir.size());
    std::wstring mod = rest.substr(0, rest.find(L'\\'));
    int n = WideCharToMultiByte(CP_UTF8, 0, mod.c_str(), (int)mod.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, mod.c_str(), (int)mod.size(), &out[0], n, nullptr, nullptr);
    return uixl::lower(out);
}

// /uixl reload: the files as the folders have them now (the one time the thread lists folders)
static std::vector<std::wstring> list_watch() {
    std::vector<std::wstring> out;
    std::error_code ec;
    namespace fs = std::filesystem;
    for (auto& d : fs::directory_iterator(fs::u8path(g_opt.mods_dir), ec)) {
        std::error_code de;
        fs::path u = d.path() / "uixl";
        if (!d.is_directory(de) || !fs::is_directory(u, de)) continue;
        std::error_code fe;
        for (auto it = fs::recursive_directory_iterator(u, fe); !fe && it != fs::recursive_directory_iterator(); it.increment(fe)) {
            std::error_code re;
            if (it->is_regular_file(re)) out.push_back(it->path().wstring());
        }
    }
    return out;
}

// the build's checks with nothing written. changed: the mods whose files changed (lower case); only the UI files
// they hook are read and patched, so a check takes seconds even with many UIXL mods (empty: all, as /uixl reload)
static void live_build(const std::set<std::string>& changed = {}) {
    uixl::BuildOptions o = g_opt;
    o.force = true;
    o.dry_run = true;
    o.live = true;
    o.only_mods = changed;
    o.log = nullptr;
    try {
        uixl::BuildResult r = uixl::build(o);
        live_log("live: checked, " + std::to_string(r.errors) + " error(s), " + std::to_string(r.conflicts) +
                 " conflict(s), " + std::to_string(r.warnings) + " warning(s); the game takes the change at its next start");
        bool in = false;
        int shown = 0;
        for (auto& line : uixl::split(r.report, '\n')) {   // the errors and conflicts themselves
            if (!line.empty() && line[0] != ' ') in = uixl::starts_with(line, "CONFLICTS") || uixl::starts_with(line, "ERRORS");
            else if (in && !uixl::trim(line).empty() && shown++ < 20) live_log("live:   " + uixl::trim(line));
        }
    } catch (const std::exception& e) {
        live_log(std::string("live: build failed: ") + e.what());
    }
}

static void watch_loop() {
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
    std::vector<std::string> seen = signature(g_watch_files), last = seen;
    int strikes = 0;
    while (!g_stop) {
        for (int i = 0; i < 10 && !g_stop && !g_reload; i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (g_stop) break;
        if (g_reload.exchange(false)) {
            g_watch_files = list_watch();
            seen = last = signature(g_watch_files);
            live_build();
            continue;
        }
        if (!g_live_on) continue;
        double cpu0 = thread_cpu_ms();
        std::vector<std::string> now = signature(g_watch_files);
        double cpu = thread_cpu_ms() - cpu0;
        strikes = cpu > LOOK_LIMIT_MS ? strikes + 1 : 0;
        if (strikes >= LOOK_STRIKES) {
            g_live_on = false;
            live_log("live: watching off for this session, " + std::to_string(LOOK_STRIKES) + " looks in a row at " +
                     std::to_string(g_watch_files.size()) + " file(s) cost " + std::to_string((int)cpu) +
                     " ms of CPU time or more; /uixl reload still builds");
            continue;
        }
        if (now != seen && now == last) {   // build once the files stay the same for a second
            std::set<std::string> changed;
            for (size_t i = 0; i < now.size() && i < seen.size() && i < g_watch_files.size(); i++)
                if (now[i] != seen[i]) changed.insert(mod_of(g_watch_files[i]));
            seen = now;
            changed.erase("");
            live_build(changed);
        }
        last = now;
    }
}

static void cmd_uixl(const char* args, char* reply, uint32_t size) {
    std::string a = args ? uixl::trim(args) : "";
    std::string out;
    if (a.empty()) out = g_summary;
    else if (a == "version") out = "UIXL " UIXL_VERSION " (runtime " + std::string(uixl::RUNTIME_VERSION) + "), " + g_env;
    else if (a == "report") out = report_problems();
    else if (a == "rebuild") {
        run_build(true);
        out = g_summary + "\n(the game reads it at its next start)";
    } else if (a == "reload") {
        if (!g_watch) out = "live changes are off (UIXL found no mods folder)";
        else { g_reload = true; out = "UIXL builds now; the TW3SE log says what was rebuilt"; }
    } else if (a == "live on" || a == "live off") {
        g_live_on = a == "live on";
        out = std::string("live changes ") + (g_live_on ? "on" : "off") + " for this session";
    } else out = "usage: uixl [version | report | rebuild | reload | live on | live off]";
    std::snprintf(reply, size, "%s", out.c_str());
}

// import function UIXL_Log(text : string) : bool;
static void native_log(void* self, void* frame, void* result) {
    (void)self;
    unsigned char buf[16] = {0};
    g_api->ReadParam(frame, buf);
    g_api->EndParams(frame);
    char* text = nullptr;
    std::memcpy(&text, buf, sizeof text);
    g_messages++;
    log_line(std::string("[runtime] ") + (text ? text : ""));
    if (result) *static_cast<bool*>(result) = true;
}

TW3SE_EXPORT int TW3SE_PluginQuery(TW3SE_PluginInfo* info) {
    info->name = "UIXL";
    info->author = "UIXL";
    info->version = (UIXL_VERSION_MAJOR << 16) | (UIXL_VERSION_MINOR << 8) | UIXL_VERSION_PATCH;
    info->minInterface = 2;       // Log, RegisterCommand, RegisterNative
    return 1;
}

TW3SE_EXPORT int TW3SE_PluginLoad(const TW3SE_Interface* api) {
    g_api = api;
    api->RegisterCommand("uixl", &cmd_uixl, "UIXL: summary | version | report | rebuild | reload | live on|off");
    api->RegisterNative("UIXL_Log", &native_log, 1);
    char env[128];
    std::snprintf(env, sizeof env, "TW3SE %u.%u.%u (interface %u), game build %08x", api->extenderVersion >> 16,
                  (api->extenderVersion >> 8) & 0xFF, api->extenderVersion & 0xFF, api->interfaceVersion,
                  api->gameBuild);
    g_env = env;
    log_line("UIXL " UIXL_VERSION " (runtime " + std::string(uixl::RUNTIME_VERSION) + "), " + g_env);
    g_opt.game = game_folder();
    g_opt.mods_dir = g_opt.game + "\\Mods";
    std::string docs = documents_folder();
    g_opt.mods_settings = docs.empty() ? "" : docs + "\\The Witcher 3\\mods.settings";
    g_opt.out_mod = g_opt.mods_dir + "\\" UIXL_OUTPUT_MOD;
    g_opt.environment = g_env;
    g_opt.log = log_line;
    log_line("game: " + g_opt.game);
    run_build(false);
    g_live_on = ini_value("live", "1") != "0";   // live=0: no watching; /uixl reload and /uixl live on still work
    if (!g_live_on) log_line("live: watching off (UIXL.ini live=0); /uixl reload still builds");
    if (!g_opt.mods_dir.empty()) g_watch = new std::thread(watch_loop);
    return 1;   // stay loaded even after a failed build: the game starts with the last good output
}

// `plugin reload UIXL`: the thread ends before the DLL goes
TW3SE_EXPORT int TW3SE_PluginUnload(void) {
    g_stop = true;
    if (g_watch && g_watch->joinable()) g_watch->join();
    delete g_watch;
    g_watch = nullptr;
    return 0;
}
