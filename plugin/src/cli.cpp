// uixl-cli: the same core as UIXL.dll, as a command-line program for mod authors and for the tests.
//
// Commands (usage() lists them; docs/modding/11-cli.md explains the ones for mod authors):
//   for mod authors   compile, new, check, schema, and browsing: list, classes, show, search, textures, where, where-set
//   for the tests     yaml, unpack, pack, tags, roundtrip-*, runtime, patch, pack-content, mods, build
//   not listed        game-classes, uixl-ws (tests/test_game.py), insert-check, hash-text (diagnosis)
//
// GAME and FFDEC come from the arguments, the environment or local_paths.json (local_path below).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "uixl.hpp"
#include "version.hpp"

using namespace uixl;

static int usage() {
    std::fprintf(stderr,
                 "usage: uixl-cli <command>\n"
                 "  version\n"
                 "  yaml <file.yaml>                           the documents of a YAML file as JSON (for the tests)\n"
                 "  unpack <file.redswf | name> <out.swf>      the SWF of a .redswf, uncompressed (FWS); a name (\"hud\"):\n"
                 "                                             the UI file as the game reads it (for FFDec)\n"
                 "  pack <base.redswf> <in.swf> <out.redswf>   the .redswf with another SWF, compressed as the base\n"
                 "  tags <file.redswf> [--all]                 the SWF's tags (--all: inside sprites too)\n"
                 "  roundtrip-redswf --game <game folder>      every .redswf of the game: container, SWF, tags, ABC\n"
                 "  roundtrip-redswf --bundles <folder>        the same for every .bundle below a folder (mods)\n"
                 "  roundtrip-abc <file.abc>...                loose ABC files read, checked and written again\n"
                 "  runtime [<out.abc>]                        the embedded runtime (package uixl); its ABC written out\n"
                 "  patch <in.redswf> <out.redswf> --mod <name> <code.abc> ... --hook <class>.<method>=<kind>:<mod>:<function> ...\n"
                 "        [--texture <name>=<mod>:<image.dds|.png>] ...\n"
                 "                                             hooks into one file, without YAML (tests)\n"
                 "  pack-content <folder> <content folder>     loose files (depot paths below the folder) into a bundle\n"
                 "  mods <mods folder> [--settings <mods.settings>]\n"
                 "                                             the mods' UIXL files: order, code, hooks, errors\n"
                 "  build --mods <folder> --out <mod folder> [--game <folder>] [--settings <mods.settings>] [--modio <folder>] [--force]\n"
                 "                                             the build of the game start, without the game\n"
                 "for mod authors:\n"
                 "  compile <source folder> <out.swf> [--ffdec <ffdec-cli.exe>]\n"
                 "                                             the mod's AS3 into its $code .swf (FFDec, Java); uixl.* known\n"
                 "  new <file> <class> <method> [--kind after] [--mod <name>] [--out <mod folder>]\n"
                 "                                             YAML and AS3 skeleton of a hook, with the method's signature\n"
                 "  check <mod folder> [--game <folder>] [--settings <mods.settings>]\n"
                 "                                             the build's checks against the game and the mods next to it,\n"
                 "                                             nothing written\n"
                 "  schema [<out.json>] [--vscode <folder>]    JSON schema for VS Code (default uixl.schema.json); with\n"
                 "                                             --vscode in <folder>\\.vscode, with a settings.json using it\n"
                 "browsing (the files as the game reads them: mods in load order over the game):\n"
                 "  list                                       every UI file and where it comes from\n"
                 "  classes <file>                             the classes of a file (\"hud\", \"panel_character_dupe\")\n"
                 "  show <file> <class>                        its members, with the keys a UIXL YAML uses\n"
                 "  search <text>                              classes and members whose name contains the text\n"
                 "  textures <file> [--export <folder>]        its textures: .dds name, size, format, images (texture: key);\n"
                 "                                             --export writes each as a .dds\n"
                 "  where <class>                              the files that define a class, and which copies are equal\n"
                 "  where-set <file> <name> [--class <text>]   the methods that set the field <name>, or x, y, width, height,\n"
                 "                                             scaleX, scaleY, visible or alpha of the object read as <name>\n"
                 "  options: --game <folder>, --mods <folder> (default <game>\\Mods, \"none\": the game alone),\n"
                 "           --settings <mods.settings>\n");
    return 2;
}

static std::string arg(const std::vector<std::string>& a, const std::string& name) {
    for (size_t i = 0; i + 1 < a.size(); i++)
        if (a[i] == name) return a[i + 1];
    return "";
}

static int cmd_yaml(const std::string& path) {
    Bytes b;
    if (!read_file(path, b)) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); return 1; }
    std::string error;
    auto docs = yaml_load_all(std::string(b.begin(), b.end()), error);
    if (!error.empty()) { std::printf("ERROR %s\n", error.c_str()); return 1; }
    std::string out = "[";
    for (size_t i = 0; i < docs.size(); i++) out += (i ? ", " : "") + to_json(docs[i]);
    std::printf("%s]\n", out.c_str());
    return 0;
}

static bool load_redswf(const std::string& path, RedSwf& r, SwfFile& s) {
    Bytes b;
    std::string error;
    if (!read_file(path, b)) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); return false; }
    if (!r.read(b, error) || !swf_unpack(r.swf(), s, error)) {
        std::fprintf(stderr, "%s: %s\n", path.c_str(), error.c_str());
        return false;
    }
    return true;
}

static bool load_index(const std::vector<std::string>& a, UiIndex& idx);

// unpack <file.redswf | UI file name> <out.swf>: a name ("hud") is taken as the game reads it (mods over the game)
static int cmd_unpack(const std::vector<std::string>& a) {
    const std::string &in = a[1], &out = a[2];
    RedSwf r;
    SwfFile s;
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::u8path(in), ec)) {
        UiIndex idx;
        if (!load_index(a, idx)) return 2;
        std::string error;
        const UiFile* f = idx.find(in, error);
        Bytes b;
        if (!f) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
        if (!bundle_read(f->sources.front().entry, b) || !r.read(b, error) || !swf_unpack(r.swf(), s, error)) {
            std::fprintf(stderr, "%s: %s\n", f->depot.c_str(), error.empty() ? "cannot read" : error.c_str());
            return 1;
        }
    } else if (!load_redswf(in, r, s)) {
        return 1;
    }
    Bytes swf = swf_pack(s, "FWS");
    if (!write_file(out, swf.data(), swf.size())) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    std::printf("%s: %s version %u, %zu bytes uncompressed, %zu chunks\n", out.c_str(), s.sig.c_str(), s.version,
                s.body.size() + 8, r.chunks.size());
    return 0;
}

static int cmd_pack(const std::string& base, const std::string& in, const std::string& out) {
    RedSwf r;
    SwfFile old, s;
    if (!load_redswf(base, r, old)) return 1;
    Bytes b;
    std::string error;
    if (!read_file(in, b) || !swf_unpack(b, s, error)) {
        std::fprintf(stderr, "%s: %s\n", in.c_str(), error.empty() ? "cannot read" : error.c_str());
        return 1;
    }
    Bytes red = r.with_swf(swf_pack(s, old.sig));
    if (!write_file(out, red.data(), red.size())) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    std::printf("%s: %zu bytes, SWF as %s\n", out.c_str(), red.size(), old.sig.c_str());
    return 0;
}

// Pool additions on a copy: existing entries are found again, new ones appended once; the result writes, reads back
// and keeps every old index. Returns "" or what went wrong.
static std::string abc_additions_check(const Abc& original) {
    Abc a = original;
    size_t s0 = a.strings.size(), n0 = a.namespaces.size(), m0 = a.multinames.size(), ss0 = a.ns_sets.size();
    if (s0 > 1 && a.string(a.strings[1]) != 1) return "existing string not found";
    if (m0 > 1 && a.multinames[1].kind == ABC_QNAME && a.multiname(a.multinames[1]) != 1) return "existing multiname not found";
    uint32_t pub = a.ns(ABC_PACKAGE_NS, "uixl");
    uint32_t q1 = a.qname(pub, "uixl$test"), q2 = a.qname(pub, "uixl$test");
    uint32_t p1 = a.ns(ABC_PRIVATE_NS, "uixl"), p2 = a.ns(ABC_PRIVATE_NS, "uixl");
    uint32_t set = a.ns_set({pub, p1});
    if (q1 != q2) return "the same QName added twice";
    if (p1 == p2) return "a private namespace was shared";
    if (a.ns_set({pub, p1}) != set) return "the same ns_set added twice";
    Bytes out = a.write();
    Abc b;
    std::string error;
    if (!b.read(out, error)) return "does not read back: " + error;
    if (b.strings.size() < s0 || b.namespaces.size() != a.namespaces.size() || b.multinames.size() != a.multinames.size() ||
        b.ns_sets.size() != ss0 + 1 || a.namespaces.size() < n0 + 2 || a.multinames.size() != m0 + 1)
        return "unexpected pool sizes";
    for (size_t k = 1; k < original.strings.size(); k++) if (b.strings[k] != original.strings[k]) return "old string moved";
    if (b.full_name_of(q1) != "uixl.uixl$test") return "new name reads back as " + b.full_name_of(q1);
    return "";
}

// Loose .abc files (e.g. compiled by FFDec): read, check, written again the same
static int cmd_roundtrip_abc(const std::vector<std::string>& files) {
    int problems = 0;
    for (auto& f : files) {
        Bytes data;
        Abc a;
        std::string error;
        if (!read_file(f, data) || !a.read(data, error)) { std::printf("FAIL %s: %s\n", f.c_str(), error.c_str()); problems++; continue; }
        bool same = a.write() == data;
        std::string why = abc_additions_check(a);
        if (!same && !a.noncanonical) { std::printf("FAIL %s: written again differs\n", f.c_str()); problems++; }
        if (!why.empty()) { std::printf("FAIL %s: pool additions: %s\n", f.c_str(), why.c_str()); problems++; }
        std::printf("%s: %zu classes, %zu methods, %zu long u30 forms%s\n", f.c_str(), a.instances.size(),
                    a.methods.size(), a.noncanonical, same ? ", same bytes" : "");
    }
    return problems ? 1 : 0;
}

// The tags of a .redswf: top level one per line, sprites summed up (--all: their tags too)
static int cmd_tags(const std::string& path, bool all) {
    RedSwf r;
    SwfFile s;
    if (!load_redswf(path, r, s)) return 1;
    Swf w;
    std::string error;
    if (!swf_parse(s.body, w, error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    std::printf("%s version %u, %dx%d, %g fps, %d frames, %zu top-level tags\n", s.sig.c_str(), s.version, w.width,
                w.height, w.fps, w.frames, w.tags.size());
    swf_walk(w.tags, [&](SwfTag& t, int depth) {
        if (depth && !all) return;
        std::string info;
        int id = swf_character_id(t);
        if (id >= 0) info += " id " + std::to_string(id);
        if (t.is_sprite) info += ", " + std::to_string(t.sprite_frames) + " frames, " + std::to_string(t.children.size()) + " tags";
        if (t.code == SWF_FRAME_LABEL) info += " \"" + swf_frame_label(t) + "\"";
        DoAbc d;
        if (swf_doabc(t, d)) info += " \"" + d.name + "\", " + std::to_string(d.abc.size()) + " bytes ABC";
        if (t.code == SWF_SYMBOL_CLASS || t.code == SWF_EXPORT_ASSETS) info += ", " + std::to_string(swf_symbols(t).size()) + " entries";
        size_t len = t.is_sprite ? 0 : t.payload.size();
        std::printf("%*s%u%s%s\n", depth * 2, "", t.code, t.is_sprite ? "" : (" (" + std::to_string(len) + " bytes)").c_str(), info.c_str());
    });
    return 0;
}

// Every .redswf in <game>\content and <game>\dlc: the file written again with its own SWF is the same file; the
// SWF unpacked, packed in its own format and unpacked again gives the same body. With a folder instead of the game:
// every .bundle below it (mods), each file on its own.
static int cmd_roundtrip(const std::string& game, const std::string& folder) {
    auto t0 = std::chrono::steady_clock::now();
    std::vector<Found> bundles;
    if (!folder.empty()) {
        bundles = scan_files(folder, ".bundle", true);
    } else {
        bundles = scan_files(game + "\\content", ".bundle", true);
        auto dlc = scan_files(game + "\\dlc", ".bundle", true);
        bundles.insert(bundles.end(), dlc.begin(), dlc.end());
    }
    std::set<std::string> seen;
    std::map<uint32_t, int> versions;
    std::map<std::string, int> sigs;
    int files = 0, problems = 0, stale = 0;
    size_t bytes = 0, padding = 0;
    size_t tags = 0, sprites = 0, abcs = 0, symbols = 0, scaleform = 0, swf_tail = 0, sprite_tail = 0;
    int max_depth = 0;
    size_t abc_long = 0, abc_classes = 0, abc_methods = 0;
    auto bad = [&](const std::string& name, const std::string& what) {
        problems++;
        std::printf("FAIL %s: %s\n", name.c_str(), what.c_str());
    };
    for (auto& bf : bundles) {
        for (auto& e : bundle_entries(bf.path)) {
            if (!ends_with(lower(e.name), ".redswf")) continue;
            if (folder.empty() && !seen.insert(lower(e.name)).second) continue;
            Bytes data;
            if (!bundle_read(e, data)) { bad(e.name, "cannot read from " + bf.path); continue; }
            files++;
            bytes += data.size();
            std::string where = folder.empty() ? e.name : bf.path + ": " + e.name;
            RedSwf r;
            SwfFile s, again;
            std::string error;
            if (!r.read(data, error)) { bad(where, error); continue; }
            if (!r.stale.empty()) stale++;
            versions[r.version]++;
            Bytes swf = r.swf();
            if (r.stale.empty() && r.version == 164 && r.with_swf(swf) != data) bad(where, "written again, the file differs");
            if (!swf_unpack(swf, s, error)) { bad(where, error); continue; }
            sigs[s.sig]++;
            padding += s.padding;
            Bytes packed = swf_pack(s, s.sig);
            if (!swf_unpack(packed, again, error)) { bad(where, "packed SWF: " + error); continue; }
            if (again.body != s.body || again.version != s.version) bad(where, "packed and unpacked, the SWF differs");
            RedSwf r2;
            if (!r2.read(r.with_swf(packed), error) || !r2.stale.empty()) bad(where, "the new file does not read back");
            // tags
            Swf w;
            if (!swf_parse(s.body, w, error)) { bad(where, "tags: " + error); continue; }
            if (swf_write(w) != s.body) bad(where, "tags written again differ");
            swf_tail += w.tail.size();
            swf_walk(w.tags, [&](SwfTag& t, int depth) {
                tags++;
                if (t.is_sprite) { sprites++; sprite_tail += t.tail.size(); }
                if (depth > max_depth) max_depth = depth;
                if (t.code == SWF_DO_ABC || t.code == SWF_DO_ABC1) {
                    DoAbc d;
                    if (depth || !swf_doabc(t, d)) { bad(where, "DoABC tag not readable or inside a sprite"); return; }
                    abcs++;
                    Abc abc;
                    std::string aerr;
                    if (!abc.read(d.abc, aerr)) { bad(where, "ABC: " + aerr); return; }
                    Bytes again = abc.write();
                    if (abc.noncanonical) {
                        // long u30 forms are written short: the result must read back to the same and stay stable
                        abc_long++;
                        Abc b;
                        if (!b.read(again, aerr) || b.write() != again || b.noncanonical)
                            bad(where, "ABC with long u30 forms not stable when written again");
                    } else if (again != d.abc) {
                        bad(where, "ABC written again differs");
                    }
                    abc_classes += abc.instances.size();
                    abc_methods += abc.methods.size();
                    std::string why = abc_additions_check(abc);
                    if (!why.empty()) bad(where, "pool additions: " + why);
                    // name resolution: every class found by its name, each of its method traits found by name
                    for (size_t k = 0; k < abc.instances.size(); k++) {
                        std::string cname = abc.full_name_of(abc.instances[k].name);
                        int found = abc.find_class(cname);
                        if (found < 0) { bad(where, "class " + cname + " not found by name"); break; }
                        bool members = !abc.instances[k].traits.empty() || !abc.classes[k].traits.empty();
                        if (members && abc.class_namespaces((int)k).empty()) { bad(where, "class " + cname + " has no namespaces"); break; }
                    }
                }
                if (t.code == SWF_SYMBOL_CLASS || t.code == SWF_EXPORT_ASSETS) {
                    auto entries = swf_symbols(t);
                    symbols += entries.size();
                    if (swf_symbol_tag(t.code, entries).payload != t.payload) bad(where, "symbol table written again differs");
                }
                if (t.code >= 1000) scaleform++;
            });
        }
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%d files, %.1f MB, %d with stale CRCs, %zu bytes padding dropped, %d problems, %.1fs\n", files,
                bytes / 1e6, stale, padding, problems, secs);
    std::string v, g;
    for (auto& kv : versions) v += " " + std::to_string(kv.first) + ":" + std::to_string(kv.second);
    for (auto& kv : sigs) g += " " + kv.first + ":" + std::to_string(kv.second);
    std::printf("CR2W versions%s; signatures%s\n", v.c_str(), g.c_str());
    std::printf("tags: %zu (%zu sprites, nesting up to %d, %zu Scaleform tags), %zu DoABC, %zu symbols; bytes after End: "
                "%zu in files, %zu in sprites\n", tags, sprites, max_depth, scaleform, abcs, symbols, swf_tail, sprite_tail);
    std::printf("abc: %zu blocks, %zu classes, %zu methods, %zu blocks with long u30 forms\n", abcs, abc_classes,
                abc_methods, abc_long);
    return problems || files == 0 ? 1 : 0;
}

// ----- browsing -----
// Output lines are made so an author can copy the file name, class and member key into the YAML.

static bool is_game(const std::string& dir) {
    std::error_code ec;
    return !dir.empty() && std::filesystem::is_directory(std::filesystem::u8path(dir + "\\content\\content0"), ec);
}

static std::string reg_text(HKEY root, const char* key, const char* value) {
    char buf[1024];
    DWORD size = sizeof buf - 1;
    if (RegGetValueA(root, key, value, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6432KEY, nullptr, buf, &size) != ERROR_SUCCESS &&
        RegGetValueA(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return "";
    buf[sizeof buf - 1] = 0;
    return buf;
}

// The game folder (as ItemXL's CLI finds it): a folder above this program, GOG's registry entry, Steam's libraries
static std::string local_path(const std::string& name);   // below: a path from local_paths.json

static std::string find_game() {
    wchar_t exe[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof exe / sizeof exe[0]));
    for (auto p = std::filesystem::path(std::wstring(exe, n)).parent_path(); !p.empty(); p = p.parent_path()) {
        if (is_game(p.u8string())) return p.u8string();
        if (p == p.root_path()) break;
    }
    for (const char* id : {"1495134320", "1207664663", "1207664643"}) {
        std::string p = reg_text(HKEY_LOCAL_MACHINE, (std::string("SOFTWARE\\GOG.com\\Games\\") + id).c_str(), "path");
        if (is_game(p)) return p;
    }
    std::string steam = reg_text(HKEY_LOCAL_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath");
    if (steam.empty()) steam = reg_text(HKEY_CURRENT_USER, "SOFTWARE\\Valve\\Steam", "SteamPath");
    std::vector<std::string> libs;
    if (!steam.empty()) libs.push_back(steam);
    Bytes vdf;
    if (!steam.empty() && read_file(steam + "\\steamapps\\libraryfolders.vdf", vdf)) {
        for (auto& line : split(std::string(vdf.begin(), vdf.end()), '\n')) {
            size_t k = line.find("\"path\"");
            if (k == std::string::npos) continue;
            size_t q1 = line.find('"', k + 6), q2 = q1 == std::string::npos ? q1 : line.find('"', q1 + 1);
            if (q2 == std::string::npos) continue;
            std::string p;
            for (size_t i = q1 + 1; i < q2; i++) {
                if (line[i] == '\\' && i + 1 < q2 && line[i + 1] == '\\') i++;
                p += line[i];
            }
            libs.push_back(p);
        }
    }
    for (auto& l : libs)
        if (is_game(l + "\\steamapps\\common\\The Witcher 3")) return l + "\\steamapps\\common\\The Witcher 3";
    return "";
}

// --game, --mods (default <game>\Mods; "none" for the game alone), --settings
static bool load_index(const std::vector<std::string>& a, UiIndex& idx) {
    std::string game = arg(a, "--game");
    if (game.empty()) game = local_path("GAME");
    if (game.empty()) game = find_game();
    if (!is_game(game)) { std::fprintf(stderr, "the game folder was not found; add --game \"<game folder>\"\n"); return false; }
    std::string mods = arg(a, "--mods");
    if (mods.empty()) mods = game + "\\Mods";
    if (mods == "none") mods.clear();
    idx.load(game, mods, arg(a, "--settings"));
    return true;
}

static std::string source_name(const UiSource& s) { return s.mod.empty() ? "game" : s.mod; }

static std::string visibility(const Abc& abc, uint32_t name) {
    switch (abc.ns_kind_of(name)) {
        case ABC_PACKAGE_NS: return "public";
        case ABC_PRIVATE_NS: return "private";
        case ABC_PROTECTED_NS: case ABC_STATIC_PROTECTED_NS: return "protected";
        case ABC_PACKAGE_INTERNAL_NS: return "internal";
        case ABC_NAMESPACE: return "namespace " + abc.strings[abc.namespaces[abc.multinames[name].ns].name];
        default: return "?";
    }
}

static std::string signature(const Abc& abc, uint32_t method) {
    const AbcMethod& m = abc.methods[method];
    std::string s = "(";
    size_t first_optional = m.params.size() - std::min(m.options.size(), m.params.size());
    for (size_t k = 0; k < m.params.size(); k++) {
        s += (k ? ", " : "") + abc.name_of(m.params[k]);
        if (k >= first_optional) s += "=";
    }
    if (m.flags & ABC_NEED_REST) s += std::string(m.params.empty() ? "" : ", ") + "...";
    return s + "):" + abc.name_of(m.ret);
}

// the YAML key of a member: "name", "get name", "set name", "static name"
static std::string member_key(const Abc& abc, const AbcTrait& t, bool is_static) {
    std::string key = abc.name_of(t.name);
    if (t.kind == ABC_GETTER) key = "get " + key;
    if (t.kind == ABC_SETTER) key = "set " + key;
    if (is_static) key = "static " + key;
    return key;
}

struct Located { const UiFile* file; size_t abc; int cls; };

static const UiFile* open_file(UiIndex& idx, const std::string& name, std::vector<Abc>& abcs) {
    std::string error;
    const UiFile* f = idx.find(name, error);
    if (!f) { std::fprintf(stderr, "%s\n", error.c_str()); return nullptr; }
    if (!ui_read_abcs(f->sources.front().entry, abcs, error)) { std::fprintf(stderr, "%s: %s\n", f->depot.c_str(), error.c_str()); return nullptr; }
    return f;
}

static int cmd_list(const std::vector<std::string>& a) {
    UiIndex idx;
    if (!load_index(a, idx)) return 2;
    for (auto& kv : idx.files) {
        const UiFile& f = kv.second;
        std::string also;
        for (size_t k = 1; k < f.sources.size(); k++) also += (k > 1 ? ", " : "") + source_name(f.sources[k]);
        std::printf("%-40s %-12s %s%s\n", f.name().c_str(), source_name(f.sources.front()).c_str(), f.depot.c_str(),
                    also.empty() ? "" : ("   (also: " + also + ")").c_str());
    }
    std::printf("%zu files, %zu mods in load order\n", idx.files.size(), idx.mods.size());
    return 0;
}

static int cmd_classes(const std::vector<std::string>& a) {
    UiIndex idx;
    std::vector<Abc> abcs;
    if (!load_index(a, idx)) return 2;
    const UiFile* f = open_file(idx, a[1], abcs);
    if (!f) return 1;
    std::printf("%s (%s, from %s)\n", f->name().c_str(), f->depot.c_str(), source_name(f->sources.front()).c_str());
    size_t n = 0;
    for (auto& abc : abcs)
        for (size_t k = 0; k < abc.instances.size(); k++, n++) {
            const AbcInstance& in = abc.instances[k];
            std::printf("  %s < %s  (%zu members, %zu static)%s\n", abc.full_name_of(in.name).c_str(),
                        abc.full_name_of(in.super_name).c_str(), in.traits.size(), abc.classes[k].traits.size(),
                        in.flags & ABC_CLASS_INTERFACE ? "  interface" : "");
        }
    std::printf("%zu classes\n", n);
    return 0;
}

static int cmd_show(const std::vector<std::string>& a) {
    UiIndex idx;
    std::vector<Abc> abcs;
    if (!load_index(a, idx)) return 2;
    const UiFile* f = open_file(idx, a[1], abcs);
    if (!f) return 1;
    for (auto& abc : abcs) {
        int k = abc.find_class(a[2]);
        if (k < 0) continue;
        const AbcInstance& in = abc.instances[k];
        std::printf("%s < %s   in %s (from %s)\n", a[2].c_str(), abc.full_name_of(in.super_name).c_str(),
                    f->name().c_str(), source_name(f->sources.front()).c_str());
        std::printf("  %-34s %-8s %-10s %-9s %s\n", "key", "kind", "access", "", "signature");
        std::printf("  %-34s %-8s %-10s %-9s %s\n", "constructor", "method", "public", "", signature(abc, in.iinit).c_str());
        for (int st = 0; st < 2; st++) {
            const std::vector<AbcTrait>& ts = st ? abc.classes[k].traits : in.traits;
            for (auto& t : ts) {
                static const char* kinds[] = {"var", "method", "getter", "setter", "class", "function", "const"};
                std::string sig, attrs;
                if (t.kind == ABC_SLOT || t.kind == ABC_CONST) sig = ":" + abc.name_of(t.type_name);
                else if (t.kind != ABC_CLASS) sig = signature(abc, t.index);
                if (t.attrs & ABC_ATTR_OVERRIDE) attrs = "override";
                if (t.attrs & ABC_ATTR_FINAL) attrs += attrs.empty() ? "final" : " final";
                std::printf("  %-34s %-8s %-10s %-9s %s\n", member_key(abc, t, st == 1).c_str(), kinds[t.kind < 7 ? t.kind : 0],
                            visibility(abc, t.name).c_str(), attrs.c_str(), sig.c_str());
            }
        }
        return 0;
    }
    std::fprintf(stderr, "%s has no class %s (uixl-cli classes %s lists them)\n", f->name().c_str(), a[2].c_str(),
                 f->name().c_str());
    return 1;
}

// classes and members whose name contains the text (no case), in the files as the game reads them
static int cmd_search(const std::vector<std::string>& a) {
    UiIndex idx;
    if (!load_index(a, idx)) return 2;
    std::string text = lower(a[1]);
    size_t hits = 0;
    for (auto& kv : idx.files) {
        std::vector<Abc> abcs;
        std::string error;
        if (!ui_read_abcs(kv.second.sources.front().entry, abcs, error)) continue;
        for (auto& abc : abcs)
            for (size_t k = 0; k < abc.instances.size(); k++) {
                std::string cname = abc.full_name_of(abc.instances[k].name);
                if (lower(cname).find(text) != std::string::npos) {
                    std::printf("%-32s %s\n", kv.second.name().c_str(), cname.c_str());
                    hits++;
                }
                for (int st = 0; st < 2; st++)
                    for (auto& t : st ? abc.classes[k].traits : abc.instances[k].traits)
                        if (lower(abc.name_of(t.name)).find(text) != std::string::npos) {
                            std::printf("%-32s %s  %s\n", kv.second.name().c_str(), cname.c_str(),
                                        member_key(abc, t, st == 1).c_str());
                            hits++;
                        }
            }
    }
    std::printf("%zu hits\n", hits);
    return 0;
}

// every file the game reads that defines the class, and which copies are the same
static int cmd_where(const std::vector<std::string>& a) {
    UiIndex idx;
    if (!load_index(a, idx)) return 2;
    std::map<uint64_t, std::vector<std::string>> by_hash;
    for (auto& kv : idx.files) {
        std::vector<Abc> abcs;
        std::string error;
        if (!ui_read_abcs(kv.second.sources.front().entry, abcs, error)) continue;
        for (auto& abc : abcs) {
            int k = abc.find_class(a[1]);
            if (k >= 0) by_hash[abc_class_hash(abc, k)].push_back(kv.second.name() + (kv.second.sources.front().mod.empty() ? "" : " (" + kv.second.sources.front().mod + ")"));
        }
    }
    size_t n = 0, group = 0;
    for (auto& kv : by_hash) {
        char h[17];
        std::snprintf(h, sizeof h, "%016llx", (unsigned long long)kv.first);
        std::printf("copy %zu  [%s]  %zu files:\n", ++group, h, kv.second.size());
        for (auto& f : kv.second) std::printf("  %s\n", f.c_str());
        n += kv.second.size();
    }
    if (!n) { std::fprintf(stderr, "no file defines %s\n", a[1].c_str()); return 1; }
    std::printf("%s: %zu files, %zu different %s\n", a[1].c_str(), n, by_hash.size(), by_hash.size() == 1 ? "copy" : "copies");
    return 0;
}

// game-classes: every class of the UI files read, with the hashes of its copies ("<class> <hash>,<hash> <files>
// <first file>"),
// sorted; tests/test_game.py compares it with the last game version's
static int cmd_game_classes(const std::vector<std::string>& a) {
    UiIndex idx;
    if (!load_index(a, idx)) return 2;
    std::map<std::string, std::map<uint64_t, int>> copies;   // class -> hash -> files
    std::map<std::string, std::string> first;                // class -> the first file (by name) that defines it
    for (auto& kv : idx.files) {
        std::vector<Abc> abcs;
        std::string error;
        if (!ui_read_abcs(kv.second.sources.front().entry, abcs, error)) {
            std::printf("! %s: %s\n", kv.second.name().c_str(), error.c_str());
            continue;
        }
        for (auto& abc : abcs)
            for (size_t k = 0; k < abc.instances.size(); k++)
            {
                std::string n = abc.full_name_of(abc.instances[k].name);
                copies[n][abc_class_hash(abc, (int)k)]++;
                if (!first.count(n) || kv.second.name() < first[n]) first[n] = kv.second.name();
            }
    }
    for (auto& kv : copies) {
        std::string hashes;
        int files = 0;
        for (auto& h : kv.second) {
            char b[17];
            std::snprintf(b, sizeof b, "%016llx", (unsigned long long)h.first);
            hashes += (hashes.empty() ? "" : ",") + std::string(b);
            files += h.second;
        }
        std::printf("%s %s %d %s\n", kv.first.c_str(), hashes.c_str(), files, first[kv.first].c_str());
    }
    return 0;
}

// where the code of a file sets the field <name> itself, or a size or place of the object read as <name> (x, y, width,
// height, scaleX, scaleY, visible, alpha): the methods to hook for a layout fix
static int cmd_where_set(const std::vector<std::string>& a) {
    UiIndex idx;
    std::vector<Abc> abcs;
    if (!load_index(a, idx)) return 2;
    const UiFile* f = open_file(idx, a[1], abcs);
    if (!f) return 1;
    const std::string& name = a[2];
    static const std::set<std::string> props = {"x", "y", "width", "height", "scaleX", "scaleY", "visible", "alpha"};
    const size_t LOOKBACK = 40;   // instructions between reading the object and setting its value
    std::map<std::string, std::set<std::string>> found;   // method -> what it sets
    for (auto& abc : abcs) {
        std::map<uint32_t, std::string> owner;
        for (size_t k = 0; k < abc.instances.size(); k++) {
            std::string cname = abc.full_name_of(abc.instances[k].name);
            owner[abc.instances[k].iinit] = cname + ".constructor";
            for (int st = 0; st < 2; st++)
                for (auto& t : st ? abc.classes[k].traits : abc.instances[k].traits)
                    if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER)
                        owner[t.index] = cname + "." + member_key(abc, t, st == 1);
        }
        for (auto& b : abc.bodies) {
            std::vector<AbcInstr> ins;
            std::string error;
            if (!abc_decode(b.code, ins, error)) continue;
            for (size_t i = 0; i < ins.size(); i++) {
                if ((ins[i].op != 0x61 && ins[i].op != 0x68) || ins[i].args.empty()) continue;   // setproperty, initproperty
                std::string prop = abc.name_of((uint32_t)ins[i].args[0]);
                std::string what;
                if (prop == name) what = name;
                else if (props.count(prop)) {
                    for (size_t j = i; j-- > 0 && i - j <= LOOKBACK;) {
                        if ((ins[j].op == 0x66 || ins[j].op == 0x60) && !ins[j].args.empty() &&
                            abc.name_of((uint32_t)ins[j].args[0]) == name) { what = name + "." + prop; break; }
                    }
                }
                if (what.empty()) continue;
                auto o = owner.find(b.method);
                found[o != owner.end() ? o->second : "(a function inside a method)"].insert(what);
            }
        }
    }
    std::string only = arg(a, "--class");   // only methods whose class contains this text
    if (!only.empty())
        for (auto it = found.begin(); it != found.end();)
            it = it->first.find(only) == std::string::npos ? found.erase(it) : std::next(it);
    std::printf("%s (from %s): where %s is set\n", f->name().c_str(), source_name(f->sources.front()).c_str(), name.c_str());
    for (auto& kv : found) {
        std::string list;
        for (auto& w : kv.second) list += (list.empty() ? "" : ", ") + w;
        std::printf("  %-56s sets %s\n", kv.first.c_str(), list.c_str());
    }
    std::printf("%zu methods\n", found.size());
    return found.empty() ? 1 : 0;
}

static int cmd_mods(const std::vector<std::string>& a) {
    ModSet set = load_mods(a[1], read_mods_settings(arg(a, "--settings")));
    std::string order;
    for (auto& m : set.order) order += (order.empty() ? "" : ", ") + m;
    std::printf("order: %s\n", order.c_str());
    for (auto& c : set.code)
        std::printf("code %s: %s: %zu blocks, classes %zu, functions %zu\n", c.mod.c_str(), c.path.c_str(),
                    c.abcs.size(), c.classes.size(), c.functions.size());
    for (auto& h : set.hooks)
        std::printf("hook %s %s.%s !%s %s (%s)\n", h.swf.c_str(), h.cls.c_str(), h.member.c_str(), h.kind.c_str(),
                    h.function.c_str(), h.where.c_str());
    for (auto& r : set.report) std::printf("report %s\n", r.c_str());
    for (auto& e : set.errors) std::printf("error %s\n", e.c_str());
    return set.errors.empty() ? 0 : 1;
}

// textures <file.redswf | name>: the file's textures, the images that show them and how many pieces an atlas has
static int cmd_textures(const std::vector<std::string>& a) {
    Bytes data;
    std::string error, label = a[1];
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::u8path(a[1]), ec)) {
        if (!read_file(a[1], data)) { std::fprintf(stderr, "cannot read %s\n", a[1].c_str()); return 1; }
    } else {
        UiIndex idx;
        if (!load_index(a, idx)) return 2;
        const UiFile* f = idx.find(a[1], error);
        if (!f) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
        if (!bundle_read(f->sources.front().entry, data)) { std::fprintf(stderr, "cannot read %s\n", f->depot.c_str()); return 1; }
        label = f->depot + " (from " + source_name(f->sources.front()) + ")";
    }
    RedSwf r;
    SwfFile s;
    Swf w;
    if (!r.read(data, error) || !swf_unpack(r.swf(), s, error) || !swf_parse(s.body, w, error)) {
        std::fprintf(stderr, "%s: %s\n", a[1].c_str(), error.c_str());
        return 1;
    }
    struct Image { uint16_t id; std::string exp; };
    std::map<std::string, std::vector<Image>> images;   // lower .dds name -> images
    std::map<uint16_t, int> pieces;                     // image id -> DefineSubImage count
    for (auto& t : w.tags) {
        const Bytes& p = t.payload;
        if (t.code == 1009 && p.size() >= 12) {
            size_t n1 = p[10];
            if (12 + n1 > p.size()) continue;
            size_t n2 = p[11 + n1];
            if (12 + n1 + n2 > p.size()) continue;
            images[lower(std::string((const char*)&p[12 + n1], n2))].push_back(
                {(uint16_t)(p[0] | p[1] << 8), std::string((const char*)&p[11], n1)});
        } else if (t.code == 1008 && p.size() >= 4) {
            pieces[(uint16_t)(p[2] | p[3] << 8)]++;
        }
    }
    auto texs = swf_textures(r);
    std::printf("%s: %zu textures\n", label.c_str(), texs.size());
    for (auto& t : texs) {
        std::string shown;
        for (auto& im : images[lower(t.linkage)])
            shown += (shown.empty() ? "" : ", ") + im.exp + (pieces[im.id] ? " (atlas, " + std::to_string(pieces[im.id]) + " pieces)" : "");
        std::printf("  %-40s %5u x %-5u %s  %s\n", t.linkage.c_str(), t.width, t.height, t.dxt5 ? "DXT5" : "DXT1",
                    shown.empty() ? "(no image tag)" : shown.c_str());
    }
    // --export <folder>: each texture as a .dds (to edit and give back with texture:)
    std::string dir = arg(a, "--export");
    if (!dir.empty()) {
        make_dirs(dir);
        for (auto& t : texs) {
            Bytes dds(128, 0);
            auto put = [&](size_t at, uint32_t v) { for (int k = 0; k < 4; k++) dds[at + k] = (uint8_t)(v >> (8 * k)); };
            std::memcpy(dds.data(), "DDS ", 4);
            put(4, 124);
            put(8, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000);   // caps, height, width, pixel format, linear size
            put(12, t.height);
            put(16, t.width);
            put(20, t.data_size);
            put(28, 1);
            put(76, 32);
            put(80, 0x4);                                 // fourCC
            std::memcpy(&dds[84], t.dxt5 ? "DXT5" : "DXT1", 4);
            put(108, 0x1000);                             // texture
            Bytes data(r.data.begin() + t.body + 24, r.data.begin() + t.body + 24 + t.data_size);
            dxt_swap_order(data);   // DDS order, readable by image tools
            dds.insert(dds.end(), data.begin(), data.end());
            std::string out = dir + "\\" + t.linkage;
            if (!write_file(out, dds.data(), dds.size())) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
        }
        std::printf("wrote %zu .dds files to %s\n", texs.size(), dir.c_str());
    }
    return 0;
}

static std::string jstr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += (char)c;
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}

// schema [<out.json>] [--vscode <folder>]: a JSON schema for the YAML extension of VS Code (Red Hat): the UI files,
// their classes and the classes' methods as the game reads them. Unknown files and classes are underlined; unknown
// methods are not (!add). --vscode <folder>: the schema into <folder>\.vscode, and settings that use it for every
// uixl\*.yaml there, as ItemXL does; an existing settings.json is left alone and the lines to add are printed
static int cmd_schema(const std::vector<std::string>& a) {
    UiIndex idx;
    if (!load_index(a, idx)) return 2;
    std::map<std::string, int> name_count;
    for (auto& kv : idx.files) name_count[lower(kv.second.name())]++;
    std::map<std::string, std::string> class_defs;            // class -> its members object
    std::map<std::string, std::set<std::string>> file_classes;  // YAML file key -> classes
    std::map<std::string, std::set<std::string>> file_textures; // YAML file key -> texture names
    std::set<std::string> all_classes;
    for (auto& kv : idx.files) {
        const UiFile& f = kv.second;
        std::string key = name_count[lower(f.name())] == 1 ? f.name() : kv.first;
        // one read per file for both: the classes (ABC blocks) and the texture names a YAML may use (the .dds name of
        // each texture, the export name of each DefineExternalImage2), as the build matches them (hooks.cpp)
        std::vector<Abc> abcs;
        std::string error;
        Bytes data;
        RedSwf r;
        SwfFile sf;
        Swf w;
        if (!bundle_read(f.sources.front().entry, data) || !r.read(data, error) || !swf_unpack(r.swf(), sf, error) ||
            !swf_parse(sf.body, w, error))
            continue;
        file_classes[key];   // listed even without classes: a file with textures only can still be hooked
        for (auto& t : swf_textures(r)) { file_textures[key].insert(t.linkage); file_textures[key].insert(texture_key(t.linkage)); }
        for (auto& t : w.tags) {
            DoAbc d;
            if (swf_doabc(t, d)) {
                Abc abc;
                if (abc.read(d.abc, error)) abcs.push_back(std::move(abc));
            } else if (t.code == 1009 && t.payload.size() >= 11 && 11 + (size_t)t.payload[10] <= t.payload.size()) {
                std::string exp((const char*)&t.payload[11], t.payload[10]);
                if (!exp.empty()) file_textures[key].insert(exp);
            }
        }
        for (auto& abc : abcs)
            for (size_t k = 0; k < abc.instances.size(); k++) {
                std::string cls = abc.full_name_of(abc.instances[k].name);
                file_classes[key].insert(cls);
                all_classes.insert(cls);
                if (class_defs.count(cls)) continue;
                std::string props = "\"constructor\": {\"type\": [\"string\", \"array\"], \"description\": \"!after only: runs at the end of the constructor\"}";
                for (int st = 0; st < 2; st++)
                    for (auto& t : st ? abc.classes[k].traits : abc.instances[k].traits) {
                        if (t.kind != ABC_METHOD && t.kind != ABC_GETTER && t.kind != ABC_SETTER) continue;   // getters, setters
                        std::string mk = member_key(abc, t, st == 1);
                        props += (props.empty() ? "" : ", ") + jstr(mk) + ": {\"type\": [\"string\", \"array\"], \"description\": " +
                                 jstr(visibility(abc, t.name) + " " + abc.name_of(t.name) + signature(abc, t.index) +
                                      " < " + abc.full_name_of(abc.instances[k].super_name)) + "}";
                    }
                class_defs[cls] = "{\"type\": \"object\", \"description\": " +
                                  jstr("hooks on " + cls + ": <method>: !before|!after|!wrap|!replace|!add "
                                       "mods.<mod>.<Class>.<function>; 'override <name>' for an inherited method; "
                                       "inside a method (only where nothing else will do): '<method> call <name>', "
                                       "'<method> const <value>: !set <new>', '<method> read|write <field>: !filter'") +
                                  ", \"properties\": {" + props + "}, \"additionalProperties\": {\"type\": [\"string\", \"array\"]}}";
            }
    }
    std::map<std::string, int> def_id;
    std::string o = "{\n  \"$schema\": \"http://json-schema.org/draft-07/schema#\",\n";
    o += "  \"title\": \"UIXL " UIXL_VERSION "\",\n";
    o += "  \"description\": \"UIXL YAML: the game's UI files, classes and methods, read from its own files\",\n";
    o += "  \"type\": \"object\",\n  \"additionalProperties\": false,\n  \"properties\": {\n";
    std::string names = "{\"anyOf\": [{\"type\": \"string\"}, {\"type\": \"array\", \"items\": {\"type\": \"string\"}}]";
    o += "    \"$code\": " + names + ", \"description\": \"the mod's compiled .swf (uixl-cli compile), relative to "
         "this file\"},\n";
    o += "    \"$requires\": " + names + ", \"description\": \"mods this file needs; without them it is skipped and "
         "reported\"},\n";
    o += "    \"$incompatible\": " + names + ", \"description\": \"mods this mod does not work with; when one is "
         "installed, this mod is left out and the notice in the game names both\"},\n";
    o += "    \"$after\": " + names + ", \"description\": \"this mod's hooks run as if it won over these mods\"},\n";
    o += "    \"$if\": {\"$ref\": \"#/definitions/condition\", \"description\": \"the whole document is used only when "
         "this holds: {mod: X}, {not: ...}, {any: [...]}, or a list that must all hold\"},\n";
    o += "    \"swf\": {\"type\": \"object\", \"additionalProperties\": false, \"properties\": {\n";
    int n = 0;
    for (auto& c : class_defs) def_id[c.first] = n++;
    bool first = true;
    for (auto& fc : file_classes) {
        std::string props, list, tex_list;
        for (auto& t : file_textures[fc.first]) tex_list += (tex_list.empty() ? "" : ", ") + jstr(t);
        for (auto& c : fc.second) {
            props += (props.empty() ? "" : ", ") + jstr(c) + ": {\"$ref\": \"#/definitions/c" +
                     std::to_string(def_id[c]) + "\"}";
            list += (list.empty() ? "" : ", ") + jstr(c);
        }
        o += std::string(first ? "" : ",\n") + "      " + jstr(fc.first) +
             ": {\"type\": \"object\", \"additionalProperties\": false, \"properties\": {"
             "\"class\": {\"type\": \"object\", \"additionalProperties\": false, \"properties\": {" + props + "}}, "
             "\"access\": {\"type\": \"array\", \"description\": \"more classes for uixl.Access\", \"items\": "
             "{\"enum\": [" + list + "]}}, "
             "\"texture\": {\"type\": \"object\", \"description\": \"images of the game replaced: <texture name "
             "(uixl-cli textures <file>)>: <PNG or DDS next to the YAML>\", \"propertyNames\": {\"enum\": [" +
             tex_list + "]}, \"additionalProperties\": {\"type\": \"string\"}}}}";
        first = false;
    }
    o += ",\n      \"*\": {\"type\": \"object\", \"description\": \"every UI file that has the class\", "
         "\"additionalProperties\": false, \"properties\": {\"class\": {\"type\": \"object\", \"propertyNames\": "
         "{\"$ref\": \"#/definitions/class_name\"}}, \"access\": {\"type\": \"array\", \"items\": {\"$ref\": "
         "\"#/definitions/class_name\"}}}}";
    o += "\n    }}\n  },\n  \"definitions\": {\n";
    // $if: {mod: name or list}, {not: condition}, {any: [conditions]}, or a list of conditions that must all hold
    o += "    \"condition\": {\"anyOf\": [{\"type\": \"array\", \"items\": {\"$ref\": \"#/definitions/condition\"}}, "
         "{\"type\": \"object\", \"minProperties\": 1, \"additionalProperties\": false, \"properties\": {\"mod\": " +
         names + "}, \"not\": {\"$ref\": \"#/definitions/condition\"}, \"any\": {\"type\": \"array\", \"items\": "
         "{\"$ref\": \"#/definitions/condition\"}}}}]},\n";
    o += "    \"class_name\": {\"enum\": [";
    first = true;
    for (auto& c : all_classes) { o += (first ? "" : ", ") + jstr(c); first = false; }
    o += "]}";
    for (auto& c : class_defs) o += ",\n    \"c" + std::to_string(def_id[c.first]) + "\": " + c.second;
    o += "\n  }\n}\n";
    std::string vscode = arg(a, "--vscode");
    std::string out = a.size() >= 2 && a[1].rfind("--", 0) != 0 ? a[1]
                      : vscode.empty() ? "uixl.schema.json" : vscode + "\\.vscode\\uixl.schema.json";
    if (!vscode.empty()) make_dirs(vscode + "\\.vscode");
    if (!write_file(out, o.data(), o.size())) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    std::printf("wrote %s: %zu files, %zu classes\n", out.c_str(), file_classes.size(), class_defs.size());
    if (!vscode.empty()) {
        std::string fwd = std::filesystem::absolute(std::filesystem::u8path(out)).u8string();
        std::replace(fwd.begin(), fwd.end(), '\\', '/');
        std::string st = "{\n  \"yaml.schemas\": {\"" + fwd + "\": [\"**/uixl/*.yaml\", \"**/uixl/*.yml\"]},\n"
                         "  \"yaml.customTags\": [";
        bool first_tag = true;
        for (const char* t : {"before", "after", "wrap", "replace", "add", "set", "filter"}) {
            st += std::string(first_tag ? "" : ", ") + "\"!" + t + " scalar\"";
            first_tag = false;
        }
        st += "],\n  \"yaml.maxItemsComputed\": 20000\n}\n";
        std::string sp = vscode + "\\.vscode\\settings.json";
        Bytes old;
        if (read_file(sp, old)) {
            std::printf("%s exists, not changed. Add this to it:\n%s", sp.c_str(), st.c_str());
        } else {
            write_file(sp, st.data(), st.size());
            std::printf("wrote %s\n", sp.c_str());
        }
    }
    return 0;
}

// A path from local_paths.json (the repository's, as tools\paths.py reads it): in the current folder, or next to this
// program or up to two folders above it (plugin\out -> the repository root). A list: the first path that exists.
static std::string local_path(const std::string& name) {
    wchar_t exe[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof exe / sizeof exe[0]));
    std::filesystem::path dir = std::filesystem::path(std::wstring(exe, n)).parent_path();
    std::vector<std::filesystem::path> places = {std::filesystem::current_path(), dir, dir.parent_path(),
                                                 dir.parent_path().parent_path()};
    for (auto& place : places) {
        Bytes b;
        if (!read_file((place / "local_paths.json").u8string(), b)) continue;
        std::string t(b.begin(), b.end());
        size_t k = t.find("\"" + name + "\"");
        if (k == std::string::npos) continue;
        size_t p = t.find(':', k);
        if (p == std::string::npos) continue;
        p = t.find_first_not_of(" \t\r\n", p + 1);
        if (p == std::string::npos) continue;
        size_t end = t[p] == '[' ? t.find(']', p) : t.find_first_of(",}", p);
        std::string value = t.substr(p, end == std::string::npos ? std::string::npos : end - p);
        std::vector<std::string> paths;
        for (size_t q = value.find('"'); q != std::string::npos; q = value.find('"', q + 1)) {
            std::string one;
            for (q++; q < value.size() && value[q] != '"'; q++) {
                if (value[q] == '\\' && q + 1 < value.size()) q++;
                one += value[q];
            }
            paths.push_back(one);
        }
        for (auto& one : paths)
            if (std::filesystem::exists(std::filesystem::u8path(one))) return one;
        if (!paths.empty()) return paths.front();
    }
    return "";
}

// compile <source> <out.swf> [--ffdec <path>]: FFDec from --ffdec, UIXL_FFDEC, local_paths.json's FFDEC or
// ffdec\ffdec-cli.exe next to this program
static int cmd_compile(const std::vector<std::string>& a) {
    std::string ffdec = arg(a, "--ffdec");
    if (ffdec.empty()) {
        const char* env = std::getenv("UIXL_FFDEC");
        if (env) ffdec = env;
    }
    if (ffdec.empty()) ffdec = local_path("FFDEC");
    if (ffdec.empty()) {
        wchar_t exe[MAX_PATH * 2];
        DWORD n = GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof exe / sizeof exe[0]));
        auto p = std::filesystem::path(std::wstring(exe, n)).parent_path() / "ffdec" / "ffdec-cli.exe";
        if (std::filesystem::exists(p)) ffdec = p.u8string();
    }
    std::string error, output;
    if (!compile_mod(a[1], ffdec, a[2], error, output)) {
        std::printf("error: %s\n", error.c_str());
        // FFDec's own lines about the sources (it names file, line and message)
        for (auto& l : split(output, '\n')) {
            std::string t = trim(l);
            if (!t.empty()) std::printf("  ffdec: %s\n", t.c_str());
        }
        return 1;
    }
    std::printf("wrote %s\n", a[2].c_str());
    return 0;
}

// new <file> <class> <method> [--kind] [--mod] [--out]
static int cmd_new(const std::vector<std::string>& a) {
    NewHook h;
    h.file = a[1];
    h.cls = a[2];
    h.method = a[3];
    if (!arg(a, "--kind").empty()) h.kind = arg(a, "--kind");
    h.out = arg(a, "--out");
    if (h.out.empty()) h.out = ".";
    h.mod = arg(a, "--mod");
    if (h.mod.empty()) {
        auto d = std::filesystem::absolute(std::filesystem::u8path(h.out)).lexically_normal();
        h.mod = (d.has_filename() ? d : d.parent_path()).filename().u8string();
    }
    UiIndex idx;
    std::vector<Abc> abcs;
    if (!load_index(a, idx)) return 2;
    const UiFile* f = open_file(idx, h.file, abcs);
    if (!f) return 1;
    const Abc* abc = nullptr;
    int k = -1;
    for (auto& x : abcs)
        if ((k = x.find_class(h.cls)) >= 0) { abc = &x; break; }
    if (!abc) {
        std::fprintf(stderr, "%s has no class %s (uixl-cli classes %s lists them)\n", f->name().c_str(), h.cls.c_str(),
                     h.file.c_str());
        return 1;
    }
    std::vector<std::string> written;
    std::string note, error;
    if (!new_hook(h, abc, k, written, note, error)) { std::printf("error: %s\n", error.c_str()); return 1; }
    for (auto& w : written) std::printf("wrote %s\n", w.c_str());
    if (!note.empty()) std::printf("%s", note.c_str());
    return 0;
}

// check <mod folder>: the build's checks with the mods next to it; exit 1 when an error or conflict names the mod
static int cmd_check(const std::vector<std::string>& a) {
    auto dir = std::filesystem::absolute(std::filesystem::u8path(a[1])).lexically_normal();
    if (!dir.has_filename()) dir = dir.parent_path();
    if (!std::filesystem::is_directory(dir)) { std::fprintf(stderr, "no folder %s\n", a[1].c_str()); return 2; }
    std::string mod = dir.filename().u8string();
    BuildOptions opt;
    opt.game = arg(a, "--game");
    if (opt.game.empty()) opt.game = find_game();
    if (!is_game(opt.game)) { std::fprintf(stderr, "the game folder was not found; add --game \"<game folder>\"\n"); return 2; }
    opt.mods_dir = dir.parent_path().u8string();
    opt.out_mod = opt.mods_dir + "\\" UIXL_OUTPUT_MOD;   // only its class cache is read
    opt.mods_settings = arg(a, "--settings");
    opt.dry_run = true;
    opt.only_mods = {lower(mod)};   // only the UI files this mod hooks; conflicts with other mods are in them too
    BuildResult r = build(opt);
    std::printf("%s", r.report.c_str());
    int mine = 0;
    std::string section;
    for (auto& l : split(r.report, '\n')) {
        if (!l.empty() && l[0] != ' ') section = l.substr(0, l.find(':'));
        // an error is the mod's when its line starts with the mod ("modX: ..."); a conflict names both mods
        else if (section == "ERRORS" && starts_with(trim(l), mod + ": ")) mine++;
        else if (section == "CONFLICTS" && l.find(mod) != std::string::npos) mine++;
    }
    if (!std::filesystem::exists(dir / "uixl")) { std::printf("\n%s has no uixl folder\n", mod.c_str()); return 1; }
    std::printf("\n%s: %s\n", mod.c_str(), mine ? (std::to_string(mine) + " errors or conflicts").c_str() : "OK");
    return mine ? 1 : 0;
}

int main(int argc, char** argv) {
    std::vector<std::string> a(argv + 1, argv + argc);
    if (a.empty()) return usage();
    const std::string& c = a[0];
    if (c == "version") { std::printf("UIXL %s\n", UIXL_VERSION); return 0; }
    if (c == "list") return cmd_list(a);
    if (c == "patch" && a.size() >= 3) {
        // patch <in.redswf> <out.redswf> --mod <name> <code.abc> ... --hook <class>.<method>=<kind>:<mod>:<function> ...
        std::vector<ModCode> mods;
        std::vector<HookSpec> hooks;
        for (size_t i = 3; i < a.size(); i++) {
            if (a[i] == "--mod" && i + 2 < a.size()) {
                ModCode m{a[i + 1], {}, {}};
                Bytes data;
                if (!read_file(a[i + 2], data)) { std::fprintf(stderr, "cannot read %s\n", a[i + 2].c_str()); return 1; }
                if (data.size() > 3 && (data[0] == 'F' || data[0] == 'C') && data[1] == 'W' && data[2] == 'S') {
                    // a mod's .swf: its code blocks, its graphics with the first
                    ModSwf ms;
                    std::string error;
                    if (!read_mod_swf(data, ms, error)) { std::fprintf(stderr, "%s: %s\n", a[i + 2].c_str(), error.c_str()); return 1; }
                    for (size_t k = 0; k < ms.abcs.size(); k++)
                        mods.push_back({a[i + 1], ms.abcs[k], k ? std::vector<SwfTag>{} : ms.graphics, ms.fps});
                } else {
                    m.abc = std::move(data);
                    mods.push_back(std::move(m));
                }
                i += 2;
            } else if (a[i] == "--texture" && i + 1 < a.size()) {   // <name>=<mod>:<image file>
                const std::string& t = a[++i];
                size_t eq = t.find('='), colon = eq == std::string::npos ? eq : t.find(':', eq);
                if (colon == std::string::npos) { std::fprintf(stderr, "bad --texture %s (name=mod:image)\n", t.c_str()); return 2; }
                hooks.push_back({"", t.substr(0, eq), "texture", t.substr(eq + 1, colon - eq - 1), t.substr(colon + 1)});
            } else if (a[i] == "--hook" && i + 1 < a.size()) {
                const std::string& h = a[++i];
                size_t eq = h.find('='), sp = h.find(' ');
                size_t dot = h.rfind('.', sp < eq ? sp : eq);   // a key may hold dots after a space ("const 1.5")
                auto parts = split(eq == std::string::npos ? "" : h.substr(eq + 1), ':');
                if (eq == std::string::npos || dot == std::string::npos || parts.size() != 3) {
                    std::fprintf(stderr, "bad --hook %s (class.method=kind:mod:function)\n", h.c_str());
                    return 2;
                }
                // !set: the value as the build has it ("60" -> "n:60", "'abc'" -> "s:abc")
                std::string fn = parts[0] == "set" ? const_literal(parts[2]) : parts[2];
                hooks.push_back({h.substr(0, dot), h.substr(dot + 1, eq - dot - 1), parts[0], parts[1], fn});
            } else {
                std::fprintf(stderr, "unknown argument %s\n", a[i].c_str());
                return 2;
            }
        }
        Bytes in, out;
        if (!read_file(a[1], in)) { std::fprintf(stderr, "cannot read %s\n", a[1].c_str()); return 1; }
        std::vector<std::string> errors, notes;
        bool ok = patch_ui_file(in, hooks, mods, out, errors, notes);
        for (auto& n : notes)
            if (!starts_with(n, "fingerprint: ")) std::printf("note: %s\n", n.c_str());
        for (auto& e : errors) std::printf("error: %s\n", e.c_str());
        if (!ok) return 1;
        if (!write_file(a[2], out.data(), out.size())) { std::fprintf(stderr, "cannot write %s\n", a[2].c_str()); return 1; }
        std::printf("%s: %zu hooks, %zu mods\n", a[2].c_str(), hooks.size(), mods.size());
        return errors.empty() ? 0 : 1;
    }
    if (c == "runtime") {   // the embedded runtime: version, source hash; with a path, its ABC written there
        Bytes abc = runtime_abc();
        Abc parsed;
        std::string error;
        if (!parsed.read(abc, error)) { std::fprintf(stderr, "embedded runtime: %s\n", error.c_str()); return 1; }
        std::printf("runtime %s, %zu bytes, %zu classes, sources %s\n", RUNTIME_VERSION, abc.size(),
                    parsed.instances.size(), RUNTIME_SOURCES_SHA256);
        if (a.size() == 2 && !write_file(a[1], abc.data(), abc.size())) { std::fprintf(stderr, "cannot write %s\n", a[1].c_str()); return 1; }
        return 0;
    }
    if (c == "pack-content" && a.size() == 3) {   // loose files below a folder -> blob0.bundle + metadata.store
        std::map<std::string, Bytes> files;
        for (auto& f : scan_files(a[1], "", true)) {
            Bytes b;
            if (!read_file(f.path, b)) { std::fprintf(stderr, "cannot read %s\n", f.path.c_str()); return 1; }
            files[f.path.substr(a[1].size() + 1)] = std::move(b);
        }
        std::string error;
        if (!write_content(a[2], files, error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
        std::printf("%zu files\n", files.size());
        return 0;
    }
    if (c == "mods" && a.size() >= 2) return cmd_mods(a);
    if (c == "build") {
        BuildOptions opt;
        opt.game = arg(a, "--game");
        if (opt.game.empty()) opt.game = find_game();
        if (!is_game(opt.game)) { std::fprintf(stderr, "the game folder was not found; add --game \"<game folder>\"\n"); return 2; }
        opt.mods_dir = arg(a, "--mods");
        opt.out_mod = arg(a, "--out");
        if (opt.mods_dir.empty() || opt.out_mod.empty()) return usage();
        opt.mods_settings = arg(a, "--settings");
        opt.modio_dir = arg(a, "--modio");
        opt.force = std::find(a.begin(), a.end(), "--force") != a.end();
        opt.log = [](const std::string& m) { std::printf("%s\n", m.c_str()); };
        BuildResult r = build(opt);
        if (!r.built) return 0;
        std::printf("%s", r.report.c_str());
        return r.ok && !r.errors ? 0 : 1;
    }
    if (c == "compile" && a.size() >= 3) return cmd_compile(a);
    if (c == "new" && a.size() >= 4) return cmd_new(a);
    if (c == "check" && a.size() >= 2) return cmd_check(a);
    if (c == "schema") return cmd_schema(a);
    if (c == "textures" && a.size() >= 2) return cmd_textures(a);
    if (c == "classes" && a.size() >= 2) return cmd_classes(a);
    if (c == "show" && a.size() >= 3) return cmd_show(a);
    if (c == "search" && a.size() >= 2) return cmd_search(a);
    if (c == "where" && a.size() >= 2) return cmd_where(a);
    if (c == "game-classes") return cmd_game_classes(a);   // tests: the game's UI classes and their copies
    if (c == "uixl-ws") { std::printf("%s", uixl_script("", 0, 0).c_str()); return 0; }   // tests: the script UIXL writes
    if (c == "where-set" && a.size() >= 3) return cmd_where_set(a);
    if (c == "insert-check") {   // not in the usage: code before every return of every method of the game
        UiIndex idx;
        if (!load_index(a, idx)) return 2;
        size_t bodies = 0, bad = 0;
        for (auto& kv : idx.files) {
            std::vector<Abc> abcs;
            std::string error;
            if (!ui_read_abcs(kv.second.sources.front().entry, abcs, error)) continue;
            for (auto& abc : abcs)
                for (auto& b0 : abc.bodies) {
                    AbcBody b = b0;
                    bodies++;
                    std::vector<AbcInstr> ins;
                    bool ok = abc_insert_before(b, 0x47, {0x02, 0x02}, error) && abc_insert_before(b, 0x48, {0x02}, error) &&
                              abc_decode(b.code, ins, error);
                    std::vector<AbcInstr> old;
                    abc_decode(b0.code, old, error);
                    // each branch target is an instruction, unless it was none before (dead branches, abc_code.cpp)
                    auto valid = [](const std::vector<AbcInstr>& list, size_t end) {
                        std::set<int64_t> starts;
                        for (auto& x : list) starts.insert(x.offset);
                        starts.insert((int64_t)end);
                        std::vector<bool> v;
                        for (auto& x : list) {
                            if (x.op >= 0x0C && x.op <= 0x1A) v.push_back(starts.count(x.offset + x.size + x.args[0]) > 0);
                            if (x.op == 0x1B)
                                for (size_t k = 0; k < x.args.size(); k++)
                                    if (k != 1) v.push_back(starts.count(x.offset + x.args[k]) > 0);
                        }
                        return v;
                    };
                    std::vector<bool> vo = valid(old, b0.code.size()), vn = valid(ins, b.code.size());
                    if (vo.size() != vn.size()) ok = false;
                    for (size_t k = 0; ok && k < vo.size(); k++)
                        if (vo[k] && !vn[k]) ok = false;
                    std::set<int64_t> starts;
                    for (auto& x : ins) starts.insert(x.offset);
                    starts.insert((int64_t)b.code.size());
                    for (auto& e : b.exceptions)
                        if (!starts.count(e.from) || !starts.count(e.to) || !starts.count(e.target)) ok = false;
                    // the instructions other than the inserted nops are the same, in order
                    size_t n = 0;
                    for (auto& x : ins) n += x.op != 0x02;
                    size_t m = 0;
                    for (auto& x : old) m += x.op != 0x02;
                    if (n != m) ok = false;
                    if (!ok) {
                        if (bad++ < 2) {
                            std::printf("bad: %s, method %u: %s\n", kv.second.name().c_str(), b0.method, error.c_str());
                            for (auto& x : old) {
                                std::printf("  %4u %-14s", x.offset, abc_op_name(x.op));
                                for (auto v : x.args) std::printf(" %lld", (long long)v);
                                std::printf("\n");
                            }
                        }
                    }
                }
        }
        std::printf("%zu bodies, %zu bad\n", bodies, bad);
        return bad ? 1 : 0;
    }
    if (c == "hash-text" && a.size() >= 3) {   // not in the usage: diagnosis of `where`
        UiIndex idx;
        std::vector<Abc> abcs;
        if (!load_index(a, idx) || !open_file(idx, a[1], abcs)) return 1;
        for (auto& abc : abcs) {
            int k = abc.find_class(a[2]);
            if (k >= 0) { std::printf("%s\n", abc_class_text(abc, k).c_str()); return 0; }
        }
        return 1;
    }
    if (c == "yaml" && a.size() == 2) return cmd_yaml(a[1]);
    if (c == "unpack" && a.size() >= 3) return cmd_unpack(a);
    if (c == "pack" && a.size() == 4) return cmd_pack(a[1], a[2], a[3]);
    if (c == "roundtrip-abc" && a.size() >= 2) return cmd_roundtrip_abc(std::vector<std::string>(a.begin() + 1, a.end()));
    if (c == "tags" && a.size() >= 2) return cmd_tags(a[1], a.size() == 3 && a[2] == "--all");
    if (c == "roundtrip-redswf" && (!arg(a, "--game").empty() || !arg(a, "--bundles").empty()))
        return cmd_roundtrip(arg(a, "--game"), arg(a, "--bundles"));
    std::fprintf(stderr, "unknown command or arguments missing: %s\n", c.c_str());
    return usage();
}
