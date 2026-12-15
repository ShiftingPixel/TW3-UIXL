// The build at game start, from ItemXL's build.cpp.
//
//   1. stamp: UIXL's build, the runtime, the game's and the mods' bundles, the mods' uixl folders, mods.settings;
//      the same stamp as last time -> nothing to do
//   2. the mods' YAML and code (mods.cpp)
//   3. checks of each hook against the file it goes into (class, method, number of arguments, a whole-file mod that
//      changed the method, the class in other files); a mod with an error is left out, the others are built
//   4. each hooked file: its base (the copy that wins without UIXL), hooks, code and runtime in (hooks.cpp)
//   5. written into <out_mod>.tmp, moved into <out_mod> file by file, leftovers of older builds removed:
//        <out_mod>\content\blob0.bundle + metadata.store    the hooked files
//        <out_mod>\uixl_report.txt                          what was done, conflicts, errors, warnings
//        <out_mod>\uixl.stamp                               the state of the inputs
//      With no hook at all the output has no content: removing every UIXL mod leaves the game as it was.
#include "uixl.hpp"
#include "version.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <set>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace uixl {

namespace {

size_t distance(const std::string& a_in, const std::string& b_in) {
    std::string a = lower(a_in), b = lower(b_in);
    std::vector<size_t> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++) row[j] = j;
    for (size_t i = 1; i <= a.size(); i++) {
        size_t prev = row[0];
        row[0] = i;
        for (size_t j = 1; j <= b.size(); j++) {
            size_t cur = row[j];
            row[j] = std::min({row[j] + 1, row[j - 1] + 1, prev + (a[i - 1] == b[j - 1] ? 0 : 1)});
            prev = cur;
        }
    }
    return row[b.size()];
}

std::string short_name(const std::string& full) {
    size_t d = full.rfind('.');
    return d == std::string::npos ? full : full.substr(d + 1);
}

// "; did you mean X, Y?" for the closest names (typing errors, other case, the short name of a full one)
std::string suggest(const std::string& name, const std::vector<std::string>& candidates) {
    std::vector<std::pair<size_t, std::string>> near;
    for (auto& c : candidates) {
        size_t d = std::min(distance(name, c), distance(short_name(name), short_name(c)) + (name.find('.') != std::string::npos));
        if (d <= std::max<size_t>(2, short_name(name).size() / 4)) near.push_back({d, c});
    }
    std::sort(near.begin(), near.end());
    std::string out;
    for (size_t i = 0; i < near.size() && i < 3; i++) out += (i ? ", " : "") + near[i].second;
    return out.empty() ? "" : "; did you mean " + out + "?";
}

const char* kind_word(uint8_t kind) {
    switch (kind) {
        case ABC_SLOT: return "a variable";
        case ABC_CONST: return "a constant";
        case ABC_GETTER: return "a getter (key 'get <name>')";
        case ABC_SETTER: return "a setter (key 'set <name>')";
        case ABC_METHOD: return "a method (key '<name>', 'static <name>' for a static one)";
        default: return "no method";
    }
}

// the member keys of a class (for suggestions)
std::vector<std::string> names_of_members(const Abc& a, int c) {
    std::vector<std::string> out{"constructor"};
    for (auto& tr : a.instances[c].traits) {
        std::string n = a.name_of(tr.name);
        out.push_back(tr.kind == ABC_GETTER ? "get " + n : tr.kind == ABC_SETTER ? "set " + n : n);
    }
    for (auto& tr : a.classes[c].traits) out.push_back("static " + a.name_of(tr.name));
    return out;
}

// the ABC blocks of a UI file; false (with the error) when it cannot be read. Never throws: it runs in a thread
bool read_abcs_safe(const BundleEntry& e, std::vector<Abc>& out, std::string& error) {
    try {
        return ui_read_abcs(e, out, error);
    } catch (const std::exception& ex) {
        error = std::string("internal error: ") + ex.what();
        return false;
    }
}

}  // namespace

BuildResult build(const BuildOptions& opt) {
    BuildResult res;
    const unsigned threads = opt.live ? 1 : build_threads();   // the files of a build are read and patched on these
    auto log = [&](const std::string& m) { if (opt.log) opt.log(m); };
    auto t0 = std::chrono::steady_clock::now();
    auto lap_start = t0;
    auto lap = [&](const char* what) {
        auto now = std::chrono::steady_clock::now();
        char b[48];
        std::snprintf(b, sizeof b, "%s %.2f  ", what, std::chrono::duration<double>(now - lap_start).count());
        res.laps += b;
        lap_start = now;
    };

    // ----- stamp -----
    ModSettings ms = read_mods_settings(opt.mods_settings);
    std::vector<std::string> applied = mod_order(opt.mods_dir, ms);
    std::string stamp = std::string("UIXL ") + UIXL_VERSION + "\nbuilt " + own_binary_stamp() + "\nruntime " +
                        RUNTIME_VERSION + " " + RUNTIME_SOURCES_SHA256 + "\n";
    if (!opt.environment.empty()) stamp += opt.environment + "\n";
    stamp += std::string("debug ") + (opt.debug ? "1" : "0") + "\nstats " + (opt.stats ? "1" : "0") + "\nscript " +
             std::to_string(fnv1a64(uixl_script("", 0, 0))) + "\n";
    set_hook_debug(opt.debug);
    set_hook_stats(opt.stats);
    Bytes msb;
    if (read_file(opt.mods_settings, msb))
        stamp += "mods.settings " + std::to_string(fnv1a64(std::string(msb.begin(), msb.end()))) + "\n";
    auto add_found = [&](const std::vector<Found>& list) {
        for (auto& f : list) stamp += f.path + "|" + std::to_string(f.size) + "|" + std::to_string(f.time) + "\n";
    };
    std::vector<Found> game_bundles = scan_files(opt.game + "\\content", ".bundle", true);
    for (auto& f : scan_files(opt.game + "\\dlc", ".bundle", true)) game_bundles.push_back(f);
    add_found(game_bundles);
    // mod.io mods: the game loads them before every mod in Mods, so a UI file of theirs hides UIXL's
    std::string modio = opt.modio_dir;
    if (modio.empty()) {
        const char* pub = std::getenv("PUBLIC");
        if (pub) modio = std::string(pub) + "\\mod.io\\8254\\mods";
    }
    std::vector<Found> modio_bundles = modio.empty() ? std::vector<Found>{} : scan_files(modio, ".bundle", true);
    add_found(modio_bundles);
    std::vector<std::pair<std::string, std::vector<Found>>> of_mods;   // kept: listing the folders again takes seconds under MO2
    std::vector<std::vector<Found>> bundles_of(applied.size()), uixl_of(applied.size());
    parallel_for(applied.size(), [&](size_t i) {
        bundles_of[i] = mod_bundles(opt.mods_dir + "\\" + applied[i]);
        uixl_of[i] = scan_files(opt.mods_dir + "\\" + applied[i] + "\\uixl", "", true);
    }, threads);
    for (size_t i = 0; i < applied.size(); i++) {
        const std::string& m = applied[i];
        of_mods.emplace_back(m, std::move(bundles_of[i]));
        // ItemXL's output (XML only, no UI files) is rewritten at every start in which ItemXL builds; ItemXL in turn
        // sees UIXL's output change. Stamping it would make both rebuild at every start
        if (lower(m) == "mod00000_itemxl") continue;
        stamp += "mod " + m + "\n";
        add_found(of_mods.back().second);
        add_found(uixl_of[i]);
        for (auto& f : uixl_of[i]) res.watch.push_back(f.path);
    }
    std::string stamp_path = opt.out_mod + "\\uixl.stamp";
    Bytes old_stamp;
    lap("stamp");
    if (!opt.force && !opt.dry_run && read_file(stamp_path, old_stamp) &&
        std::string(old_stamp.begin(), old_stamp.end()) == stamp + output_stamp(opt.out_mod)) {
        log("nothing changed, keeping " + opt.out_mod + " (" + res.laps + ")");
        return res;
    }

    // ----- the mods -----
    ModSet set = load_mods(opt.mods_dir, ms, &applied, &uixl_of);
    std::vector<std::string> errors = set.errors, warnings, conflicts, report = set.report;
    std::set<std::string> failed;   // mods with an error: left out
    auto mod_error = [&](const std::string& mod, const std::string& text) {
        errors.push_back(text);
        failed.insert(mod);
    };
    for (auto& e : set.errors)
        for (auto& m : set.order)
            if (starts_with(e, m + ": ")) failed.insert(m);
    lap("mods");

    // ----- checks -----
    std::map<std::string, Bytes> out_files;   // depot path -> hooked .redswf
    std::vector<std::string> lines;           // per file: base and chains
    UiIndex idx;
    std::string classes_cache;                                   // the next uixl.classes
    std::map<std::string, std::vector<size_t>> by_file;          // lower depot path -> hooks
    if (!set.hooks.empty()) {
        idx.load(of_mods, std::move(game_bundles), threads);
        lap("index");
        // the classes of every file's base: for "*" and for the warning about a class in several files
        // Reading every file takes seconds, so the lists are kept in <out_mod>\uixl.classes, by bundle entry (bundle
        // path, its size and time, offset, size): only new or changed files are read again.
        std::map<std::string, std::set<std::string>> classes_of;   // lower depot path -> classes
        std::map<std::string, std::string> cache_old;               // key -> "class,class,..."
        {
            Bytes cb;
            if (read_file(opt.out_mod + "\\uixl.classes", cb)) {
                std::istringstream in(std::string(cb.begin(), cb.end()));
                std::string line;
                while (std::getline(in, line)) {
                    size_t tab = line.find('\t');
                    if (tab != std::string::npos) cache_old[line.substr(0, tab)] = line.substr(tab + 1);
                }
            }
        }
        std::map<std::string, std::string> bundle_ids;   // bundle path -> "size|time"
        std::vector<std::string> keys;                   // per file of idx.files, in order: its cache key
        std::vector<const BundleEntry*> to_read;         // the files the cache does not have, read in threads
        std::vector<size_t> to_read_at;                  // their places in keys
        for (auto& kv : idx.files) {
            const BundleEntry& be = kv.second.sources.front().entry;
            auto bid = bundle_ids.find(be.bundle);
            if (bid == bundle_ids.end()) {
                std::error_code ec;
                auto p = fs::u8path(be.bundle);
                bid = bundle_ids.emplace(be.bundle, std::to_string(fs::file_size(p, ec)) + "|" +
                                                        std::to_string((long long)fs::last_write_time(p, ec).time_since_epoch().count())).first;
            }
            keys.push_back(be.bundle + "|" + bid->second + "|" + be.name + "|" + std::to_string(be.offset) + "|" +
                           std::to_string(be.size));
            if (!cache_old.count(keys.back())) {
                to_read.push_back(&be);
                to_read_at.push_back(keys.size() - 1);
            }
        }
        std::vector<std::set<std::string>> read_classes(to_read.size());
        parallel_for(to_read.size(), [&](size_t i) {   // the files of a build are independent
            std::vector<Abc> abcs;
            std::string e;
            if (read_abcs_safe(*to_read[i], abcs, e))
                for (auto& a : abcs)
                    for (auto& in : a.instances) read_classes[i].insert(a.full_name_of(in.name));
        }, threads);
        size_t read_now = to_read.size(), n_file = 0, n_read = 0;
        for (auto& kv : idx.files) {
            const std::string& key = keys[n_file];
            auto& cs = classes_of[kv.first];
            if (n_read < to_read_at.size() && to_read_at[n_read] == n_file) {
                cs = std::move(read_classes[n_read++]);
            } else {
                for (auto& c : split(cache_old[key], ',')) if (!c.empty()) cs.insert(c);
            }
            n_file++;
            std::string list;
            for (auto& c : cs) list += (list.empty() ? "" : ",") + c;
            classes_cache += key + "\t" + list + "\n";
        }
        res.laps += "(" + std::to_string(read_now) + " of " + std::to_string(idx.files.size()) + " files read) ";
        lap("classes");
        std::set<std::pair<std::string, std::string>> told_elsewhere;   // (class, file)
        // every hook is checked, also those of a mod that already has an error: the report lists all at once
        for (size_t i = 0; i < set.hooks.size(); i++) {
            const ModHook& h = set.hooks[i];
            if (h.swf == "*" && h.kind == "texture") {
                mod_error(h.mod, h.where + ": texture needs the file it is in, not \"*\"");
                continue;
            }
            if (h.swf == "*") {
                size_t n = 0;
                for (auto& kv : classes_of)
                    if (kv.second.count(h.cls)) { by_file[kv.first].push_back(i); n++; }
                if (!n) {
                    std::vector<std::string> all;
                    for (auto& kv : classes_of) all.insert(all.end(), kv.second.begin(), kv.second.end());
                    std::sort(all.begin(), all.end());
                    all.erase(std::unique(all.begin(), all.end()), all.end());
                    mod_error(h.mod, h.where + ": no UI file defines " + h.cls + suggest(h.cls, all));
                }
                continue;
            }
            std::string e;
            const UiFile* f = idx.find(h.swf, e);
            if (!f) {
                std::vector<std::string> names;
                for (auto& kv : idx.files) names.push_back(kv.second.name());
                std::string near = e.find("did you mean") == std::string::npos ? suggest(h.swf, names) : "";
                mod_error(h.mod, h.where + ": swf '" + h.swf + "': " + e + near);
                continue;
            }
            by_file[lower(f->depot)].push_back(i);
            // the class in other files too: only this file's copy is hooked
            std::vector<std::string> others;
            for (auto& kv : classes_of)
                if (kv.first != lower(f->depot) && kv.second.count(h.cls)) others.push_back(idx.files.at(kv.first).name());
            if (!others.empty() && !h.cls.empty() && told_elsewhere.insert({h.cls, f->depot}).second)
                warnings.push_back(h.where + ": " + h.cls + " is defined in " + std::to_string(others.size()) +
                                   " other file(s) too (first: " + others[0] + "); only " + f->name() + "'s copy is "
                                   "hooked. Where another file's copy is used, the hook does not run; to hook every copy, put the class under "
                                   "\"*\" instead of " + f->name());
        }
        // the check while the game runs after a mod changed: only the files that mod hooks (the others are as at the
        // start, and reading all of them on one thread of low priority takes a minute)
        if (!opt.only_mods.empty())
            for (auto it = by_file.begin(); it != by_file.end();) {
                bool keep = false;
                for (size_t i : it->second) keep |= opt.only_mods.count(lower(set.hooks[i].mod)) > 0;
                it = keep ? std::next(it) : by_file.erase(it);
            }
        // each hook against the file's base: class, method, arguments; the game's copy against a mod's base. The files
        // are read in threads first (the slow part), then checked in order
        struct Read {
            std::vector<Abc> base, game;
            std::string error;
            bool ok = false;
        };
        std::map<size_t, std::vector<std::string>> star_missing;   // "*" hook -> why each file left it out
        std::set<size_t> star_ok;                                    // "*" hooks that fit at least one file
        std::vector<std::pair<const std::string, std::vector<size_t>>*> files_to_check;
        for (auto& kv : by_file) files_to_check.push_back(&kv);
        std::vector<Read> reads(files_to_check.size());
        parallel_for(files_to_check.size(), [&](size_t i) {
            const UiFile& f = idx.files.at(files_to_check[i]->first);
            Read& r = reads[i];
            r.ok = read_abcs_safe(f.sources.front().entry, r.base, r.error);
            std::string e;
            if (r.ok && !f.sources.front().mod.empty() && f.sources.back().mod.empty())
                read_abcs_safe(f.sources.back().entry, r.game, e);
        }, threads);
        for (size_t fi = 0; fi < files_to_check.size(); fi++) {
            auto& kv = *files_to_check[fi];
            const UiFile& f = idx.files.at(kv.first);
            std::vector<Abc>& base = reads[fi].base;
            std::vector<Abc>& game = reads[fi].game;
            if (!reads[fi].ok) {
                errors.push_back(f.name() + ": cannot read its base: " + reads[fi].error);
                kv.second.clear();
                continue;
            }
            std::vector<size_t> kept;   // the hooks that go into this file
            for (size_t i : kv.second) {
                const ModHook& h = set.hooks[i];
                // under "*", a target missing in one file only leaves that file out: it is an error when it is
                // missing in every file that defines the class (checked after the loop)
                bool bad = false;
                auto hook_error = [&](const std::string& msg) {
                    if (h.swf != "*") { mod_error(h.mod, msg); return; }
                    bad = true;
                    star_missing[i].push_back(msg);
                };
                struct Keep {
                    std::vector<size_t>& kept; size_t i; bool& bad; const ModHook& h; std::set<size_t>& ok;
                    ~Keep() { if (!bad) { kept.push_back(i); if (h.swf == "*") ok.insert(i); } }
                } keep{kept, i, bad, h, star_ok};
                if (h.kind == "texture") continue;   // checked when the file is written (patch_ui_file)
                std::string at = h.where + ": " + f.name() + " " + h.cls + "." + h.member;
                Abc* a = nullptr;
                int c = -1;
                for (auto& x : base)
                    if ((c = x.find_class(h.cls)) >= 0) { a = &x; break; }
                if (!a) {
                    std::vector<std::string> all;
                    for (auto& x : base)
                        for (auto& in : x.instances) all.push_back(x.full_name_of(in.name));
                    hook_error(h.where + ": " + f.name() + " has no class " + h.cls + suggest(h.cls, all));
                    continue;
                }
                if (h.kind == "access") continue;   // the class is there: its accessors go in
                // the number of arguments the mod's function takes against what the hook passes
                auto arity = [&](int passed, const std::string& what) {
                    for (auto& c2 : set.code) {
                        if (c2.mod != h.mod) continue;
                        auto fn = c2.methods.find(h.function);
                        if (fn == c2.methods.end()) continue;
                        if (passed < fn->second.min || (fn->second.max >= 0 && passed > fn->second.max)) {
                            std::string takes = fn->second.min == fn->second.max ? std::to_string(fn->second.min)
                                                : std::to_string(fn->second.min) + " to " +
                                                      (fn->second.max < 0 ? std::string("any") : std::to_string(fn->second.max));
                            hook_error(at + ": " + h.function + " takes " + takes + " argument(s), !" + h.kind +
                                                 " passes " + std::to_string(passed) + " (" + what + ")");
                        }
                        break;
                    }
                };
                // a place inside a method: the member, then the place in its code as it is in the base
                InnerKey ik;
                if (parse_inner_key(h.member, ik)) {
                    std::string e2;
                    int mi = member_method(*a, c, ik.member, e2);
                    if (mi < 0) { hook_error(at + ": " + e2 + suggest(ik.member, names_of_members(*a, c))); continue; }
                    AbcBody* bd = a->body_of((uint32_t)mi);
                    std::vector<size_t> places;
                    std::vector<std::string> seen;
                    if (!bd) { hook_error(at + ": " + ik.member + " has no code"); continue; }
                    if (!inner_places(*a, *bd, ik, places, seen, e2)) {
                        std::string near = ik.what == "const" ? "" : suggest(ik.target, seen);
                        if (ik.what == "const" && !seen.empty() && seen.size() <= 12) {
                            near = "; its constants: ";
                            for (size_t q = 0; q < seen.size(); q++) near += (q ? ", " : "") + seen[q];
                        }
                        hook_error(at + ": " + e2 + near);
                        continue;
                    }
                    if (h.kind == "filter") arity(3, "self, target, value");
                    if (places.size() > 1 && ik.nth == 0)
                        report.push_back("[places] " + at + ": " + std::to_string(places.size()) + " places");
                    continue;
                }
                // override name: a method the class inherits from a base class in this file
                if (starts_with(h.member, "override ")) {
                    std::string nm = h.member.substr(9);
                    bool own = false;
                    for (auto& tr : a->instances[c].traits) own |= a->name_of(tr.name) == nm;
                    if (own) {
                        hook_error(at + ": " + h.cls + " defines " + nm + " itself; use the key '" + nm + "'");
                        continue;
                    }
                    const AbcMethod* inherited = nullptr;
                    std::string from;
                    for (std::string cn = a->instances[c].super_name ? a->full_name_of(a->instances[c].super_name) : "";
                         !cn.empty() && !inherited;) {
                        Abc* b = nullptr;
                        int bc = -1;
                        for (auto& x : base)
                            if ((bc = x.find_class(cn)) >= 0) { b = &x; break; }
                        if (!b) break;
                        for (auto& tr : b->instances[bc].traits)
                            if (b->name_of(tr.name) == nm && tr.kind == ABC_METHOD) { inherited = &b->methods[tr.index]; from = cn; }
                        cn = b->instances[bc].super_name ? b->full_name_of(b->instances[bc].super_name) : "";
                    }
                    if (!inherited) {
                        hook_error(at + ": no base class of " + h.cls + " in " + f.name() + " has a method " + nm);
                        continue;
                    }
                    arity((h.kind == "wrap" ? 2 : 1) + (int)inherited->params.size(),
                          std::string("self") + (h.kind == "wrap" ? ", original" : "") + " and " + from + "." + nm + "'s " +
                              std::to_string(inherited->params.size()));
                    continue;
                }
                // the key: name, get name, set name, static name, constructor
                int want = ABC_METHOD;
                std::string name = h.member;
                bool is_static = false;
                if (starts_with(name, "get ")) { want = ABC_GETTER; name = name.substr(4); }
                else if (starts_with(name, "set ")) { want = ABC_SETTER; name = name.substr(4); }
                else if (starts_with(name, "static ")) { is_static = true; name = name.substr(7); }
                AbcTrait* t = nullptr;
                AbcTrait ctor;
                std::vector<std::string> names;   // the keys there are, for suggestions
                for (int st = 0; st < 2; st++)
                    for (auto& tr : st ? a->classes[c].traits : a->instances[c].traits) {
                        std::string n = a->name_of(tr.name);
                        std::string k = st ? "static " + n : tr.kind == ABC_GETTER ? "get " + n : tr.kind == ABC_SETTER ? "set " + n : n;
                        names.push_back(k);
                        if (k == h.member) t = &tr;
                        else if (!t && st == is_static && n == name && h.kind != "add") t = &tr;   // the kind is checked below
                    }
                names.push_back("constructor");
                if (h.member == "constructor") {
                    ctor.kind = ABC_METHOD;
                    ctor.index = a->instances[c].iinit;
                    t = &ctor;
                }
                if (h.kind == "add") {
                    // a new method: no member of that name in the class or its bases in this file
                    std::string owner;
                    for (std::string cn = h.cls; !cn.empty() && owner.empty();) {
                        Abc* b = nullptr;
                        int bc = -1;
                        for (auto& x : base)
                            if ((bc = x.find_class(cn)) >= 0) { b = &x; break; }
                        if (!b) break;
                        for (auto* ts : {&b->instances[bc].traits, &b->classes[bc].traits})
                            for (auto& tr : *ts)
                                if (b->name_of(tr.name) == h.member) owner = cn;
                        cn = b->instances[bc].super_name ? b->full_name_of(b->instances[bc].super_name) : "";
                    }
                    if (!owner.empty())
                        hook_error(at + ": !add makes a new method, but " + owner + " has a member " + h.member);
                    continue;
                }
                if (!t) { hook_error(at + ": no such member" + suggest(h.member, names)); continue; }
                if (t->kind != want) { hook_error(at + ": is " + kind_word(t->kind)); continue; }
                const AbcMethod& m = a->methods[t->index];
                int passed = (h.kind == "wrap" ? 2 : 1) + (int)m.params.size() + ((m.flags & ABC_NEED_REST) ? 1 : 0);
                arity(passed, std::string("self") + (h.kind == "wrap" ? ", original" : "") + " and the method's " +
                                  std::to_string(m.params.size()) + ((m.flags & ABC_NEED_REST) ? " + rest" : ""));
                // a whole-file mod as the base that changed the hooked method
                if (!game.empty()) {
                    std::string mine = abc_method_text(*a, t->index), theirs = "(missing)";
                    for (auto& x : game) {
                        int gc = x.find_class(h.cls);
                        if (gc < 0) continue;
                        if (h.member == "constructor") theirs = abc_method_text(x, x.instances[gc].iinit);
                        for (auto& tr : is_static ? x.classes[gc].traits : x.instances[gc].traits)
                            if (tr.kind == want && x.name_of(tr.name) == name) theirs = abc_method_text(x, tr.index);
                    }
                    if (theirs != mine)
                        warnings.push_back(at + ": the base of " + f.name() + " (" + f.sources.front().mod + ") " +
                                           (theirs == "(missing)" ? "adds this method" : "changed this method") +
                                           "; " + h.mod + "'s hook acts on that mod's version");
                }
            }
            kv.second = std::move(kept);
        }
        for (auto& [i, msgs] : star_missing) {
            const ModHook& h = set.hooks[i];
            if (!star_ok.count(i)) { mod_error(h.mod, msgs.front()); continue; }
            std::string first = msgs.front();
            if (starts_with(first, h.where + ": ")) first = first.substr(h.where.size() + 2);
            report.push_back("[*] " + h.where + ": " + h.cls + "." + h.member + " left out of " + std::to_string(msgs.size()) +
                             " file(s) that do not fit (first: " + first + ")");
        }
        reads.clear();   // the parsed files are not needed any more: free them before the patching
        lap("check");
    }

    // ----- the files -----
    // the hooked methods' fingerprints of the last build ("<file> <class>.<key> <hash>" per line)
    std::string fingerprints;
    std::map<std::string, std::string> old_fingerprints;
    {
        Bytes fb;
        if (read_file(opt.out_mod + "\\uixl.fingerprints", fb)) {
            std::string all(fb.begin(), fb.end());
            size_t p = 0;
            while (p < all.size()) {
                size_t e = all.find('\n', p);
                if (e == std::string::npos) e = all.size();
                std::string line = all.substr(p, e - p);
                size_t sp = line.rfind(' ');
                if (sp != std::string::npos) old_fingerprints[line.substr(0, sp)] = line.substr(sp + 1);
                p = e + 1;
            }
        }
    }
    std::set<std::string> left_out(failed.begin(), failed.end());
    // each file's hooks and code, then the files patched in threads (the slow part), then the results in order
    struct Patch {
        const UiFile* f = nullptr;
        std::vector<HookSpec> specs;
        std::vector<ModCode> code;
        Bytes out;
        std::vector<std::string> errs, notes;
        bool read = false, ok = false;
    };
    std::vector<Patch> patches;
    for (auto& kv : by_file) {
        if (kv.second.empty()) continue;
        Patch p;
        p.f = &idx.files.at(kv.first);
        std::set<std::string> mods_here;
        for (size_t i : kv.second) {
            const ModHook& h = set.hooks[i];
            if (failed.count(h.mod)) continue;
            p.specs.push_back({h.cls, h.member, h.kind, h.mod, h.function});
            mods_here.insert(h.mod);
        }
        if (p.specs.empty()) continue;
        for (auto& m : set.order)   // the code of each mod with a hook here, in the order of the chain
            if (mods_here.count(m))
                for (auto& c : set.code)
                    if (c.mod == m)
                        for (size_t k = 0; k < c.abcs.size(); k++)
                            p.code.push_back({m, c.abcs[k], k ? std::vector<SwfTag>{} : c.graphics, c.fps});
        patches.push_back(std::move(p));
    }
    parallel_for(patches.size(), [&](size_t i) {
        Patch& p = patches[i];
        Bytes in;
        try {   // an error in one file leaves the others
            if (!bundle_read(p.f->sources.front().entry, in)) return;
            p.read = true;
            p.ok = patch_ui_file(in, p.specs, p.code, p.out, p.errs, p.notes);
        } catch (const std::exception& ex) {
            p.errs.push_back(std::string("internal error: ") + ex.what());
        }
    }, threads);
    for (auto& p : patches) {
        const UiFile& f = *p.f;
        const UiSource& base = f.sources.front();
        const std::vector<HookSpec>& specs = p.specs;
        if (!p.read && p.errs.empty()) {
            errors.push_back(f.name() + ": cannot read from " + base.entry.bundle);
            continue;
        }
        bool ok = p.ok;
        std::vector<std::string>& errs = p.errs;
        std::vector<std::string>& notes = p.notes;
        Bytes& out = p.out;
        for (auto& e : errs) {
            errors.push_back(f.name() + ": " + e);
            // Smooth UI's merger patched UIXL's output (UIXL loaded first) and UIXL takes the merger's result as
            // its base: each would build on the other's output
            if (lower(base.mod) == "mod0000_smoothui_mergedpatches" && e.find("runtime already") != std::string::npos)
                errors.back() += "; Smooth UI's merger patched UIXL's output, and UIXL would hook that again. UIXL and "
                                 "the merger cannot yet build on each other's copy of this file";
        }
        for (auto& n : notes) {
            if (starts_with(n, "fingerprint: ")) {   // "<class>.<key> <hash>": compared with the last build's
                std::string rest = n.substr(13);
                size_t sp = rest.rfind(' ');
                std::string key = f.name() + " " + rest.substr(0, sp), hash = rest.substr(sp + 1);
                fingerprints += key + " " + hash + "\n";
                auto old = old_fingerprints.find(key);
                if (old != old_fingerprints.end() && old->second != hash) {
                    std::string who;
                    for (auto& s : specs)
                        if (s.cls + "." + s.method == rest.substr(0, sp) && who.find(s.mod) == std::string::npos)
                            who += (who.empty() ? "" : ", ") + s.mod;
                    warnings.push_back(f.name() + ": " + rest.substr(0, sp) + " has changed since the last build (a game "
                                       "update or a new base from another mod); check that the hooks of " + who +
                                       " still fit");
                }
                continue;
            }
            if (starts_with(n, "conflict: ")) {
                std::string c = n.substr(10);
                if (std::find(conflicts.begin(), conflicts.end(), c) == conflicts.end()) conflicts.push_back(c);
            } else if (starts_with(n, "warning: ")) {
                warnings.push_back(f.name() + ": " + n.substr(9));
            } else report.push_back("[note] " + f.name() + ": " + n);
        }
        if (!ok) continue;
        out_files[f.depot] = std::move(out);
        lines.push_back(f.name() + "  " + f.depot + "  (base: " + (base.mod.empty() ? std::string("the game") : base.mod) + ")");
        std::vector<std::string> methods;
        auto label = [](const HookSpec& s) {
            return s.kind == "access" ? s.cls + "  (uixl.Access)" : s.kind == "texture" ? "texture " + s.method : s.cls + "." + s.method;
        };
        for (auto& s : specs)
            if (std::find(methods.begin(), methods.end(), label(s)) == methods.end()) methods.push_back(label(s));
        for (auto& m : methods) {
            lines.push_back("  " + m);
            for (auto& s : specs)
                if (label(s) == m) lines.push_back("    " + s.mod + (s.kind == "access" ? ""
                                                        : s.kind == "texture" ? "  " + fs::u8path(s.function).filename().u8string()
                                                                              : "  !" + s.kind + "  " + s.function));
        }
    }
    lap("patch");

    // ----- does the game read the output? -----
    {
        for (auto& n : ms.notes) warnings.push_back(n);
        const ModSettings::Entry* self = settings_of(OUTPUT_MOD, ms);
        if (self && !self->enabled)
            warnings.push_back(std::string(OUTPUT_MOD) + " is disabled in mods.settings (Enabled=0 or false): the game does "
                               "not read UIXL's result");
        std::set<std::string> told;
        for (auto& kv : out_files) {
            const UiFile& f = idx.files.at(lower(kv.first));
            std::vector<std::string> shippers;   // the mods with this file, UIXL's output among them
            for (auto& s : f.sources) if (!s.mod.empty()) shippers.push_back(s.mod);
            shippers.push_back(OUTPUT_MOD);
            if (order_undetermined(shippers, ms))
                warnings.push_back(kv.first + ": a mod with this file has a section in mods.settings without a valid "
                                   "Priority, so it is not known whether the game reads UIXL's result. Give every mod "
                                   "there a Priority, and " + std::string(OUTPUT_MOD) + " the lowest");
            for (auto& s : f.sources) {
                if (s.mod.empty()) continue;
                const ModSettings::Entry* e = settings_of(s.mod, ms);
                if (e && !e->enabled) continue;
                if (loads_before(OUTPUT_MOD, s.mod, ms)) continue;
                if (!told.insert(s.mod).second) continue;
                warnings.push_back(s.mod + " replaces " + kv.first + " and is listed in mods.settings before " +
                                   OUTPUT_MOD + ": the game reads that mod's file, not UIXL's result. Add [" +
                                   OUTPUT_MOD + "] with Enabled=1 and a Priority below every other mod's to mods.settings");
            }
        }
    }

    // ----- mod.io mods that ship a hooked file -----
    for (auto& b : modio_bundles)
        for (auto& e : bundle_entries(b.path))
            if (std::any_of(out_files.begin(), out_files.end(), [&](auto& kv) { return lower(kv.first) == lower(e.name); }))
                warnings.push_back("a mod.io mod changes " + e.name + " (" + b.path + "): mod.io mods load before "
                                   "every mod in Mods, so the game reads its file, not UIXL's result");

    // ----- output -----
    std::string stage = opt.out_mod + ".tmp";
    std::error_code sec;
    if (!opt.dry_run) fs::remove_all(fs::u8path(stage), sec);
    if (!opt.dry_run) make_dirs(stage);
    if (!out_files.empty() && !opt.dry_run) {
        std::string err;
        if (!write_content(stage + "\\content", out_files, err)) { res.ok = false; errors.push_back(err); }
    }
    lap("pack");

    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    char tbuf[32];
    std::snprintf(tbuf, sizeof tbuf, "%.2f", secs);
    std::ostringstream r;
    r << "UIXL " << UIXL_VERSION << " (runtime " << RUNTIME_VERSION << ") build " << now_text() << "  (" << tbuf << "s: "
      << res.laps << ")\n";
    if (!opt.environment.empty()) r << opt.environment << "\n";
    std::string order;
    for (auto& m : set.order)
        if (std::any_of(set.code.begin(), set.code.end(), [&](const ModSwf& c) { return c.mod == m; }) ||
            std::any_of(set.hooks.begin(), set.hooks.end(), [&](const ModHook& h) { return h.mod == m; }))
            order += (order.empty() ? "" : ", ") + m;
    r << "\nmods with UIXL files, chain order (winner first): " << (order.empty() ? "none" : order) << "\n";
    for (auto& l : report) r << l << "\n";
    r << "\nfiles written: " << out_files.size() << "\n";
    for (auto& l : lines) r << "  " << l << "\n";
    r << "\nleft out (mods with errors): " << left_out.size() << "\n";
    for (auto& m : left_out) r << "  " << m << "\n";
    r << "\nCONFLICTS: " << conflicts.size() << "\n";
    for (auto& c : conflicts) r << "  " << c << "\n";
    r << "\nERRORS: " << errors.size() << "\n";
    for (auto& e : errors) r << "  " << e << "\n";
    r << "\nWARNINGS: " << warnings.size() << "\n";
    for (auto& w : warnings) r << "  " << w << "\n";
    res.built = true;
    res.files_written = (int)out_files.size();
    res.hooks = (int)set.hooks.size();
    res.errors = (int)errors.size();
    res.conflicts = (int)conflicts.size();
    res.warnings = (int)warnings.size();
    res.report = r.str();
    if (opt.dry_run) return res;
    write_file(stage + "\\uixl_report.txt", res.report.data(), res.report.size());
    write_file(stage + "\\uixl.fingerprints", fingerprints.data(), fingerprints.size());
    // the WitcherScript part (script.cpp): the runtime's messages to the log, a hint after loading a save
    std::string ws = uixl_script(now_text() + " " + std::to_string(fnv1a64(res.report)), (int)errors.size(),
                                 (int)conflicts.size(), set.incompatible);
    make_dirs(stage + "\\content\\scripts\\local");
    res.ok &= write_file(stage + "\\content\\scripts\\local\\uixl.ws", ws.data(), ws.size());
    if (!classes_cache.empty()) write_file(stage + "\\uixl.classes", classes_cache.data(), classes_cache.size());
    if (res.ok) {
        stamp += output_stamp(stage);
        res.ok = write_file(stage + "\\uixl.stamp", stamp.data(), stamp.size());
    }
    if (!res.ok) {
        std::string msg = "cannot write " + stage + ": no rights to write there, or a program blocks it (a virus scanner, "
                                        "Windows' controlled folder access)";
        res.report += "\nERROR: " + msg + "\n";
        log(msg);
    }

    if (res.ok) {
        // file by file into the output folder (ItemXL's way): the folder keeps its place, a locked file fails alone.
        // Each file is moved (the stage is next to the output, on the same drive: no copy of the large bundle); where
        // that fails, it is copied
        auto st = fs::u8path(stage), dest = fs::u8path(opt.out_mod);
        std::vector<std::pair<fs::path, fs::path>> moves;
        std::set<std::string> fresh;
        std::vector<std::string> failed_files;
        for (auto& f : fs::recursive_directory_iterator(st, sec)) {
            if (!f.is_regular_file(sec)) continue;
            auto rel = fs::relative(f.path(), st, sec);
            fresh.insert(lower(rel.u8string()));
            moves.push_back({f.path(), dest / rel});
        }
        for (auto& mv : moves) {   // after the listing: moving files out while iterating the folder is not safe
            fs::create_directories(mv.second.parent_path(), sec);
            std::error_code ce;
            fs::rename(mv.first, mv.second, ce);   // replaces an existing file
            if (ce) {
                ce.clear();
                fs::copy_file(mv.first, mv.second, fs::copy_options::overwrite_existing, ce);
            }
            if (ce) failed_files.push_back(fs::relative(mv.first, st, sec).u8string());
        }
        if (!failed_files.empty()) {
            res.ok = false;
            std::string msg = "cannot write " + std::to_string(failed_files.size()) + " file(s) of the output (first: " +
                              failed_files[0] + "); is the game or a tool holding them?";
            res.report += "\nERROR: " + msg + "\n";
            log(msg);
            fs::remove(dest / "uixl.stamp", sec);   // so the next start builds again
        } else {
            std::vector<fs::path> stale;
            for (auto& f : fs::recursive_directory_iterator(dest, sec))
                if (f.is_regular_file(sec) && !fresh.count(lower(fs::relative(f.path(), dest, sec).u8string())) &&
                    lower(f.path().filename().u8string()) != "uixl_mo2.txt")   // kept: a placeholder a mod manager may use
                    stale.push_back(f.path());
            for (auto& p : stale) fs::remove(p, sec);
        }
        write_file(opt.out_mod + "\\uixl_report.txt", res.report.data(), res.report.size());
    } else {
        make_dirs(opt.out_mod);
        write_file(opt.out_mod + "\\uixl_report.txt", res.report.data(), res.report.size());
    }
    fs::remove_all(fs::u8path(stage), sec);
    log("built: " + std::to_string(out_files.size()) + " files, " + std::to_string(set.hooks.size()) + " hooks, " +
        std::to_string(conflicts.size()) + " conflicts, " + std::to_string(errors.size()) + " errors, " +
        std::to_string(warnings.size()) + " warnings (" + tbuf + "s: " + res.laps + ")");
    return res;
}

}  // namespace uixl
