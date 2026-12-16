// The mods' UIXL files: Mods\<mod>\uixl\*.yaml and the compiled .swf each names in $code.
//
// Order of the hooks: the chain the runtime runs starts with the mod that wins the load order (its wrap is the
// outermost, its replace wins). $after: [modX] puts a mod after modX in the load order, so it wins over
// modX, as in ItemXL. $requires, $if and several documents per file work as in ItemXL; $if knows {mod: X}, {not: ...}
// and {any: [...]}.
#include <cctype>
#include <cstring>

#include "uixl.hpp"

#include <algorithm>
#include <filesystem>
#include <set>

namespace fs = std::filesystem;

namespace uixl {

static const char* KINDS[] = {"before", "after", "wrap", "replace", "add", "set", "filter"};

static std::string rel_path(const std::string& path, const std::string& dir) {
    std::string r = fs::u8path(path).lexically_relative(fs::u8path(dir)).u8string();
    std::replace(r.begin(), r.end(), '/', '\\');
    return r;
}

static std::vector<std::string> names_of(const Value& v) {
    std::vector<std::string> out;
    if (v.is_list()) for (auto& x : v.list) out.push_back(x.text());
    else if (!v.is_null()) out.push_back(v.text());
    return out;
}

// the classes of the runtime this UIXL carries ("uixl.Pixel"), read once (thread-safe: a function-local static)
static const std::set<std::string>& runtime_class_set() {
    static const std::set<std::string> names = [] {
        std::set<std::string> n;
        Abc a;
        std::string error;
        if (a.read(runtime_abc(), error))
            for (auto& in : a.instances) n.insert(a.full_name_of(in.name));
        return n;
    }();
    return names;
}

bool read_mod_swf(const Bytes& data, ModSwf& out, std::string& error) {
    SwfFile f;
    if (!swf_unpack(data, f, error)) return false;
    Swf s;
    if (!swf_parse(f.body, s, error)) return false;
    for (auto& t : s.tags) {
        DoAbc d;
        if (!swf_doabc(t, d)) continue;
        Abc a;
        if (!a.read(d.abc, error)) { error = "ABC block " + std::to_string(out.abcs.size() + 1) + ": " + error; return false; }
        for (size_t c = 0; c < a.instances.size(); c++) {
            std::string cls = a.full_name_of(a.instances[c].name);
            // a class the mod only uses (UIXL's runtime, compiled with --extern) has no script that defines it
            bool defined = false;
            for (auto& sc : a.scripts)
                for (auto& tr : sc.traits)
                    if (tr.kind == ABC_CLASS && tr.index == c) defined = true;
            if (!defined) continue;
            out.classes.push_back(cls);
            for (int stat = 1; stat >= 0; stat--)
                for (auto& tr : stat ? a.classes[c].traits : a.instances[c].traits) {
                    if (tr.kind != ABC_METHOD) continue;
                    ModFunction f;
                    f.is_static = stat;
                    f.is_public = a.ns_kind_of(tr.name) == ABC_PACKAGE_NS;
                    const AbcMethod& m = a.methods[tr.index];
                    f.max = (int)m.params.size();
                    f.min = f.max - (int)m.options.size();
                    if (m.flags & (ABC_NEED_REST | ABC_NEED_ARGUMENTS)) f.max = -1;
                    std::string name = cls + "." + a.name_of(tr.name);
                    if (out.methods.count(name)) continue;   // a static one goes first
                    out.methods[name] = f;
                    if (f.is_static && f.is_public) out.functions.push_back(name);
                }
        }
        // runtime classes it names (package uixl or below, a class name starts upper case)
        for (uint32_t i = 1; i < a.multinames.size(); i++) {
            if (a.ns_kind_of(i) != ABC_PACKAGE_NS) continue;
            std::string full = a.full_name_of(i);
            size_t dot = full.rfind('.');
            if (full.compare(0, 5, "uixl.") != 0 || dot == std::string::npos || dot + 1 >= full.size()) continue;
            if (!std::isupper((unsigned char)full[dot + 1])) continue;
            if (std::find(out.uses.begin(), out.uses.end(), full) == out.uses.end()) out.uses.push_back(full);
        }
        // what its code does (`uses` has every class of the runtime it was compiled against; code of the runtime in it
        // is emptied when a mod is compiled)
        for (auto& b : a.bodies) {
            std::vector<AbcInstr> ins;
            std::string e;
            if (out.captures || !abc_decode(b.code, ins, e)) continue;
            for (auto& x : ins) {
                bool find = x.op == 0x5D || x.op == 0x5E || x.op == 0x60;        // findpropstrict, findproperty, getlex
                bool call = x.op == 0x46 || x.op == 0x4F || x.op == 0x66;        // callproperty, callpropvoid, getproperty
                if ((!find && !call) || x.args.empty()) continue;
                out.captures |= a.name_of((uint32_t)x.args[0]) == (find ? "TextEntry" : "capture");
            }
        }
        out.abcs.push_back(std::move(d.abc));
    }
    if (out.abcs.empty()) { error = "no ActionScript 3 code (DoABC tag)"; return false; }
    out.fps = s.fps;
    return mod_graphics(s, out.graphics, error);
}

// UIXL's YAML tags, for the shared yaml.cpp: the hook kinds, !set and !filter (places inside a method)
bool yaml_tag_known(const std::string& name) {
    static const char* const TAGS[] = {"before", "after", "wrap", "replace", "add", "set", "filter"};
    for (auto* t : TAGS)
        if (name == t) return true;
    return false;
}

namespace {

// a file a mod names ($code, texture) must lie in the mod's own folder: "..\..\x" would read another mod's or any file
bool inside(const std::string& full, const std::string& dir) {
    std::string f = lower(fs::u8path(full).lexically_normal().u8string());
    std::string d = lower(fs::u8path(dir).lexically_normal().u8string());
    return f.size() > d.size() && f.compare(0, d.size(), d) == 0 && (f[d.size()] == '\\' || f[d.size()] == '/');
}

struct Doc {
    std::string mod, file;       // file: relative to the mod folder ("uixl\clock.yaml")
    int number = 0;              // document in the file, from 1
    Value body, requires_, incompatible, after, cond, code;
};

}  // namespace

ModSet load_mods(const std::string& mods_dir, const ModSettings& ms, const std::vector<std::string>* order,
                 const std::vector<std::vector<Found>>* files) {
    ModSet set;
    std::vector<std::string> applied = order ? *order : mod_order(mods_dir, ms);   // winner last
    std::set<std::string> installed;
    for (auto& m : applied) installed.insert(lower(m));

    std::vector<Doc> docs;
    for (size_t i = 0; i < applied.size(); i++) {
        const std::string& m = applied[i];
        std::string dir = mods_dir + "\\" + m;
        const std::vector<Found> found = files ? (*files)[i] : scan_files(dir + "\\uixl", "", true);
        // the runtime's chain strings separate hooks with ';' (hooks.cpp): such a name would lose its hooks quietly
        if (m.find(';') != std::string::npos) {
            if (!found.empty())
                set.errors.push_back(m + ": a mod folder with ';' in its name cannot have UIXL files; rename the folder");
            continue;
        }
        for (auto& f : found) {
            std::string l = lower(f.path);
            if (!ends_with(l, ".yaml") && !ends_with(l, ".yml")) continue;
            std::string rel = rel_path(f.path, dir);
            Bytes b;
            if (!read_file(f.path, b)) { set.errors.push_back(m + ": " + rel + ": cannot read"); continue; }
            std::string err;
            auto values = yaml_load_all(std::string(b.begin(), b.end()), err);
            if (!err.empty()) { set.errors.push_back(m + ": " + rel + ": " + err); continue; }
            int n = 0;
            for (auto& v : values) {
                n++;
                if (v.is_null()) continue;
                Doc d;
                d.mod = m;
                d.file = rel;
                d.number = n;
                std::string where = m + ": " + rel + (values.size() > 1 ? " (document " + std::to_string(n) + ")" : "");
                if (!v.is_map()) { set.errors.push_back(where + ": the document is not a mapping"); continue; }
                bool bad = false;
                for (auto& kv : v.map) {
                    if (kv.first == "$requires") d.requires_ = kv.second;
                    else if (kv.first == "$incompatible") d.incompatible = kv.second;
                    else if (kv.first == "$after") d.after = kv.second;
                    else if (kv.first == "$if") d.cond = kv.second;
                    else if (kv.first == "$code") d.code = kv.second;
                    else if (kv.first == "swf") d.body = kv.second;
                    else { set.errors.push_back(where + ": unknown key '" + kv.first + "'"); bad = true; }
                }
                if (!bad) docs.push_back(std::move(d));
            }
        }
    }

    // $after: move a mod behind the mods it names (ItemXL's way)
    {
        std::vector<std::string> order;
        for (auto& m : applied) order.push_back(m);
        std::map<std::string, std::set<std::string>> after;
        for (auto& d : docs)
            for (auto& n : names_of(d.after)) after[d.mod].insert(lower(n));
        bool moved = !after.empty();
        for (size_t round = 0; moved && round <= order.size(); round++) {
            moved = false;
            for (size_t i = 0; i < order.size(); i++) {
                auto it = after.find(order[i]);
                if (it == after.end()) continue;
                size_t last = i;
                for (size_t j = i + 1; j < order.size(); j++)
                    if (it->second.count(lower(order[j]))) last = j;
                if (last != i) {
                    std::string m = order[i];
                    order.erase(order.begin() + i);
                    order.insert(order.begin() + last, m);
                    moved = true;
                    break;
                }
            }
        }
        if (moved) set.errors.push_back("$after: the mods' $after lists contradict each other; the order is not changed further");
        for (auto& kv : after)
            for (auto& n : kv.second)
                for (auto& m : applied)
                    if (lower(m) == n) set.report.push_back("[after] " + kv.first + " after " + m);
        set.order.assign(order.rbegin(), order.rend());   // winner first: the order of the chain
        std::stable_sort(docs.begin(), docs.end(), [&](const Doc& a, const Doc& b) {
            return std::find(set.order.begin(), set.order.end(), a.mod) < std::find(set.order.begin(), set.order.end(), b.mod);
        });
    }

    std::function<bool(const Value&, std::string&)> holds = [&](const Value& c, std::string& err) -> bool {
        if (c.is_list()) {
            for (auto& x : c.list) if (!holds(x, err)) return false;
            return true;
        }
        if (!c.is_map()) { err = "$if must be a mapping"; return false; }
        for (auto& kv : c.map) {
            if (kv.first == "not") { if (holds(kv.second, err)) return false; }
            else if (kv.first == "any") {
                if (!kv.second.is_list()) { err = "$if: any needs a list"; return false; }
                bool one = false;
                for (auto& x : kv.second.list) if (holds(x, err)) { one = true; break; }
                if (!one) return false;
            } else if (kv.first == "mod") {
                for (auto& n : names_of(kv.second)) if (!installed.count(lower(n))) return false;
            } else { err = "$if: unknown condition '" + kv.first + "' (mod, not, any)"; return false; }
            if (!err.empty()) return false;
        }
        return true;
    };

    std::map<std::string, size_t> code_by_path;   // lower full path -> index in set.code
    std::set<std::string> used_mods;
    for (auto& d : docs) {
        std::string where = d.mod + ": " + d.file;
        if (d.number > 1 || std::count_if(docs.begin(), docs.end(), [&](const Doc& o) { return o.mod == d.mod && o.file == d.file; }) > 1)
            where += " (document " + std::to_string(d.number) + ")";
        std::vector<std::string> missing;
        for (auto& n : names_of(d.requires_)) if (!installed.count(lower(n))) missing.push_back(n);
        if (!missing.empty()) {
            std::string l;
            for (auto& n : missing) l += (l.empty() ? "" : ", ") + n;
            set.errors.push_back(where + ": needs " + l + " (not installed or disabled); this document is skipped");
            continue;
        }
        // $incompatible: the author says the mod does not work with these; an error, so the whole mod is left out
        // (build.cpp), and the notice in the game names both mods
        std::vector<std::string> present;
        for (auto& n : names_of(d.incompatible))
            for (auto& m : applied)
                if (lower(m) == lower(n)) present.push_back(m);
        if (!present.empty()) {
            std::string l;
            for (auto& n : present) l += (l.empty() ? "" : ", ") + n;
            set.errors.push_back(where + ": does not work with " + l + " (installed and enabled), says its $incompatible; " +
                                 d.mod + " is left out. Remove or disable one of them");
            for (auto& n : present) {
                std::string pair = d.mod + "|" + n;
                if (std::find(set.incompatible.begin(), set.incompatible.end(), pair) == set.incompatible.end())
                    set.incompatible.push_back(pair);
            }
            continue;
        }
        std::string err;
        if (!d.cond.is_null() && !holds(d.cond, err)) {
            if (!err.empty()) set.errors.push_back(where + ": " + err);
            else set.report.push_back("[if] " + where + ": skipped, its $if does not hold");
            continue;
        }
        if (d.body.is_null()) continue;
        if (!d.body.is_map()) { set.errors.push_back(where + ": swf must be a mapping"); continue; }

        // $code: one .swf or a list, relative to the YAML file
        std::vector<size_t> code;
        bool code_ok = true;
        std::string base = fs::u8path(mods_dir + "\\" + d.mod + "\\" + d.file).parent_path().u8string();
        for (auto& c : names_of(d.code)) {
            std::string full = fs::u8path(base + "\\" + c).lexically_normal().u8string();
            if (!inside(full, mods_dir + "\\" + d.mod)) {
                set.errors.push_back(where + ": $code " + c + ": outside the mod's folder");
                code_ok = false;
                continue;
            }
            std::string rel = rel_path(full, mods_dir + "\\" + d.mod);
            auto it = code_by_path.find(lower(full));
            if (it == code_by_path.end()) {
                ModSwf s;
                s.mod = d.mod;
                s.path = rel;
                Bytes b;
                std::string e;
                if (!read_file(full, b)) e = "cannot read";
                else read_mod_swf(b, s, e);
                if (e.empty()) {
                    // a mod built for a newer UIXL: name what is missing instead of failing in the game
                    std::string missing;
                    const std::set<std::string>& have = runtime_class_set();
                    for (auto& u : s.uses)
                        if (!have.count(u)) missing += (missing.empty() ? "" : ", ") + u;
                    if (!missing.empty())
                        e = "uses " + missing + ", which this UIXL (runtime " + RUNTIME_VERSION +
                            ") does not have; update UIXL";
                }
                if (!e.empty()) { set.errors.push_back(where + ": $code " + c + ": " + e); code_ok = false; continue; }
                for (auto& other : set.code)
                    for (auto& cls : s.classes)
                        if (std::find(other.classes.begin(), other.classes.end(), cls) != other.classes.end())
                            set.errors.push_back(d.mod + ": " + rel + " defines " + cls + ", which " + other.mod + ": " +
                                                 other.path + " defines too");
                for (auto& cls : s.classes) {
                    std::string pkg = cls.substr(0, cls.rfind('.') == std::string::npos ? 0 : cls.rfind('.'));
                    if (locked_package(pkg))
                        set.errors.push_back(d.mod + ": " + rel + " defines " + cls + " in a package reserved for the game "
                                             "or UIXL (use mods.<modname>)");
                }
                it = code_by_path.emplace(lower(full), set.code.size()).first;
                set.code.push_back(std::move(s));
            }
            code.push_back(it->second);
        }
        bool needs_code = false;   // class and access need code; texture and !set alone do not
        for (auto& file : d.body.map) {
            if (!file.second.is_map()) continue;
            if (file.second.has("access")) needs_code = true;
            const Value* cl = file.second.get("class");
            if (cl && cl->is_map())
                for (auto& c : cl->map)
                    for (auto& mm : c.second.map) {
                        if (mm.second.type == Value::Op && mm.second.s == "set") continue;
                        if (mm.second.is_list() && std::all_of(mm.second.list.begin(), mm.second.list.end(),
                                                               [](const Value& x) { return x.type == Value::Op && x.s == "set"; }))
                            continue;
                        needs_code = true;
                    }
        }
        if (needs_code && names_of(d.code).empty()) { set.errors.push_back(where + ": hooks without $code (the mod's compiled .swf)"); continue; }
        if (!code_ok) continue;   // its hooks would only repeat the error

        // "" when fn is a public static function of this document's code, else why not
        auto function_problem = [&](const std::string& fn) -> std::string {
            for (size_t i : code) {
                auto it = set.code[i].methods.find(fn);
                if (it == set.code[i].methods.end()) continue;
                if (!it->second.is_static) return fn + " is not static (hook functions are public static)";
                if (!it->second.is_public) return fn + " is not public (hook functions are public static)";
                return "";
            }
            std::string cls = fn.substr(0, fn.rfind('.'));
            for (size_t i : code)
                if (std::find(set.code[i].classes.begin(), set.code[i].classes.end(), cls) != set.code[i].classes.end()) {
                    std::string have;
                    for (auto& f : set.code[i].functions)
                        if (starts_with(f, cls + ".")) have += (have.empty() ? "" : ", ") + f.substr(cls.size() + 1);
                    return fn + " not found; " + cls + " has " + (have.empty() ? "no public static functions" : have);
                }
            return fn + " not found: no class " + cls + " in the $code of this document";
        };
        for (auto& file : d.body.map) {
            // class: {<class>: {<method>: !tag function}}, access: [<class>, ...] (uixl.Access for more classes)
            const Value* classes = file.second.is_map() ? file.second.get("class") : nullptr;
            const Value* access = file.second.is_map() ? file.second.get("access") : nullptr;
            const Value* textures = file.second.is_map() ? file.second.get("texture") : nullptr;
            bool shape = file.second.is_map() && (classes || access || textures) &&
                         file.second.map.size() == (size_t)(classes != nullptr) + (access != nullptr) + (textures != nullptr) &&
                         (!classes || classes->is_map()) && (!textures || textures->is_map());
            if (!shape) {
                set.errors.push_back(where + ": swf '" + file.first + "' needs the key class with a mapping (and "
                                     "optionally access with a list of classes, texture with a mapping of images)");
                continue;
            }
            if (textures) {   // texture: {<export or .dds name>: <image file, relative to the YAML>}
                for (auto& t : textures->map) {
                    std::string img = fs::u8path(base + "\\" + t.second.text()).lexically_normal().u8string();
                    if (!inside(img, mods_dir + "\\" + d.mod)) {
                        set.errors.push_back(where + ": " + file.first + " texture " + t.first + ": " + t.second.text() +
                                             " is outside the mod's folder");
                        continue;
                    }
                    std::error_code ec;
                    if (t.second.type != Value::Str || !fs::is_regular_file(fs::u8path(img), ec)) {
                        set.errors.push_back(where + ": " + file.first + " texture " + t.first + ": no image file " +
                                             t.second.text() + " next to the YAML");
                        continue;
                    }
                    set.hooks.push_back({file.first, "", t.first, "texture", d.mod, img, where});
                    used_mods.insert(d.mod);
                }
            }
            if (access) {
                for (auto& c : names_of(*access)) {
                    set.hooks.push_back({file.first, c, "", "access", d.mod, "", where});
                    used_mods.insert(d.mod);
                }
            }
            if (!classes) continue;
            for (auto& cls : classes->map) {
                if (!cls.second.is_map()) {
                    set.errors.push_back(where + ": class " + cls.first + " needs a mapping of methods");
                    continue;
                }
                for (auto& mem : cls.second.map) {
                    std::string at = where + ": " + file.first + " " + cls.first + "." + mem.first;
                    // the key: name, get name, set name, static name, constructor, override name and
                    // places inside a method: "<member> call|const|read|write <target>[#n]"
                    std::string key = mem.first;
                    InnerKey ik;
                    bool is_inner = parse_inner_key(key, ik);
                    bool key_ok = is_inner ? member_key_ok(ik.member) && !starts_with(ik.member, "override ") &&
                                                 !ik.target.empty() &&
                                                 (ik.what != "const" || !const_literal(ik.target).empty())
                                           : member_key_ok(key);
                    if (!key_ok) {
                        set.errors.push_back(at + ": a key is a method name, 'get name', 'set name', 'static name', "
                                             "'override name', 'constructor', or one of these with 'call <name>', "
                                             "'const <value>', 'read <name>' or 'write <name>' after it");
                        continue;
                    }
                    bool special = key.find(' ') != std::string::npos;
                    // the kinds each key takes
                    std::vector<std::string> allowed = {"before", "after", "wrap", "replace"};
                    if (key == "constructor") allowed = {"after"};
                    else if (is_inner && ik.what == "const") allowed = {"set"};
                    else if (is_inner && (ik.what == "read" || ik.what == "write")) allowed = {"filter"};
                    else if (!special) allowed.push_back("add");
                    std::vector<const Value*> ops;
                    if (mem.second.is_list()) for (auto& x : mem.second.list) ops.push_back(&x);
                    else ops.push_back(&mem.second);
                    for (const Value* op : ops) {
                        if (op->type != Value::Op || std::find(std::begin(KINDS), std::end(KINDS), op->s) == std::end(KINDS)) {
                            set.errors.push_back(at + ": expected !before, !after, !wrap, !replace, !add, !set or !filter");
                            continue;
                        }
                        if (std::find(allowed.begin(), allowed.end(), op->s) == allowed.end()) {
                            std::string l;
                            for (auto& x : allowed) l += (l.empty() ? "!" : ", !") + x;
                            set.errors.push_back(at + ": takes " + l + ", not !" + op->s);
                            continue;
                        }
                        if (op->s == "set") {   // a new constant of the same type as the old one
                            // (a tagged scalar may come as text: the old constant's type decides how to read it)
                            const Value* v = op->op.get();
                            char type = const_literal(ik.target)[0];
                            std::string text = !v ? "" : v->type == Value::Bool ? (v->b ? "true" : "false")
                                               : v->type == Value::Int ? std::to_string(v->i)
                                               : v->type == Value::Float ? fmt_double(v->f) : v->type == Value::Str ? v->s : "";
                            std::string nv = !v || v->is_null() || v->is_map() || v->is_list() ? ""
                                             : type == 's' ? "s:" + text : const_literal(text);
                            if (type == 's' && v && v->type != Value::Str) nv = "";
                            if (nv.empty() || nv[0] != const_literal(ik.target)[0]) {
                                set.errors.push_back(at + ": !set needs a value of the same type as " + ik.target +
                                                     " (a number, true/false or a text)");
                                continue;
                            }
                            set.hooks.push_back({file.first, cls.first, mem.first, "set", d.mod, nv, where});
                            continue;
                        }
                        std::string fn = op->op ? op->op->text() : "";
                        if (!op->op || op->op->type != Value::Str || fn.find('.') == std::string::npos) {
                            set.errors.push_back(at + ": !" + op->s + " needs a function as package.Class.function");
                            continue;
                        }
                        std::string why = function_problem(fn);
                        if (!why.empty()) {
                            set.errors.push_back(at + ": " + why);
                            continue;
                        }
                        set.hooks.push_back({file.first, cls.first, mem.first, op->s, d.mod, fn, where});
                        used_mods.insert(d.mod);
                    }
                }
            }
        }
    }
    for (auto& c : set.code)
        if (!used_mods.count(c.mod))
            set.report.push_back("[code] " + c.mod + ": " + c.path + " has no hooks and is not added anywhere");
    return set;
}

}  // namespace uixl
