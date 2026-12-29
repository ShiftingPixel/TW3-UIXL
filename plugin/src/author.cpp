// Tools for mod authors: compiling a mod's AS3 with FFDec, a skeleton for a new hook.
//
// compile: FFDec's -importScript only replaces classes a SWF already has, so a stub SWF with an empty class for each
// .as file is made first and the sources are compiled over it (the way of dev-tools/build-as3.py in Smooth UI
// Remastered, MIT, https://github.com/exscape/SmoothUIRemastered; tools/as3build.py does the same in Python).
// UIXL's runtime sources (package uixl) are compiled along, so a mod can use uixl.Access, uixl.State, uixl.Log; their
// scripts are left out of the result, at run time the names resolve to the runtime block UIXL adds to the file.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include <regex>
#include <set>

#include "uixl.hpp"

namespace fs = std::filesystem;

namespace uixl {

namespace {

const uint8_t EMPTY_METHOD[] = {0xD0, 0x30, 0x47};   // getlocal0, pushscope, returnvoid

// an ABC with an empty class (extending Object) for each qualified name
Bytes stub_abc(const std::vector<std::string>& names) {
    Abc a;
    a.strings.push_back("");
    a.namespaces.push_back({0, 0});
    a.ns_sets.push_back({});
    a.multinames.push_back({});
    a.ints.push_back(0);
    a.uints.push_back(0);
    a.doubles.push_back(0);
    uint32_t object = a.qname(a.ns(ABC_PACKAGE_NS, ""), "Object");
    uint32_t count = (uint32_t)names.size();
    for (uint32_t i = 0; i < 3 * count; i++) a.methods.push_back({});   // instance init, class init, script init
    for (uint32_t i = 0; i < count; i++) {
        size_t dot = names[i].rfind('.');
        std::string pkg = dot == std::string::npos ? "" : names[i].substr(0, dot);
        uint32_t mn = a.qname(a.ns(ABC_PACKAGE_NS, pkg), names[i].substr(dot == std::string::npos ? 0 : dot + 1));
        AbcInstance in;
        in.name = mn;
        in.super_name = object;
        in.iinit = i;
        a.instances.push_back(in);
        a.classes.push_back({count + i, {}});
        AbcScript sc;
        sc.init = 2 * count + i;
        AbcTrait t;
        t.name = mn;
        t.kind = ABC_CLASS;
        t.index = i;
        sc.traits.push_back(t);
        a.scripts.push_back(sc);
    }
    for (uint32_t m = 0; m < 3 * count; m++) {
        AbcBody b;
        b.method = m;
        b.max_stack = 1;
        b.locals = 1;
        b.max_scope = 1;
        b.code.assign(EMPTY_METHOD, EMPTY_METHOD + sizeof EMPTY_METHOD);
        a.bodies.push_back(b);
    }
    return a.write();
}

SwfTag tag(uint16_t code, Bytes payload) {
    SwfTag t;
    t.code = code;
    t.long_header = payload.size() >= 0x3F;
    t.payload = std::move(payload);
    return t;
}

// an uncompressed AS3 SWF with these DoABC blocks
Bytes swf_with_abcs(const std::vector<DoAbc>& abcs) {
    Swf s;
    s.header = {0x00, 0x00, 30, 0x01, 0x00};   // empty frame rectangle, 30 fps, 1 frame
    s.tags.push_back(tag(69, {0x08, 0, 0, 0}));   // FileAttributes: AS3
    for (auto& d : abcs) s.tags.push_back(swf_doabc_tag(d));
    s.tags.push_back(tag(SWF_SHOW_FRAME, {}));
    s.tags.push_back(tag(SWF_END, {}));
    SwfFile f;
    f.version = 15;
    f.body = swf_write(s);
    return swf_pack(f, "FWS");
}

// the .as files below a folder as class names ("mods.uixlexampleclock.Clock") -> file
std::map<std::string, std::string> class_files(const std::string& dir) {
    std::map<std::string, std::string> out;
    std::error_code ec;
    fs::path root = fs::u8path(dir);
    for (auto& e : fs::recursive_directory_iterator(root, ec)) {
        if (!e.is_regular_file(ec) || lower(e.path().extension().u8string()) != ".as") continue;
        std::string rel = fs::relative(e.path(), root, ec).u8string();
        std::string name = rel.substr(0, rel.size() - 3);
        std::replace(name.begin(), name.end(), '\\', '.');
        std::replace(name.begin(), name.end(), '/', '.');
        out[name] = e.path().u8string();
    }
    return out;
}

// runs a program, waits; its stdout and stderr together
int run_program(const std::string& exe, const std::vector<std::string>& args, std::string& output) {
    std::wstring cmd = L"\"" + to_wide(exe) + L"\"";
    for (auto& a : args) cmd += L" \"" + to_wide(a) + L"\"";
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = wr;
    si.hStdError = wr;
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(rd); return -1; }
    char buf[4096];
    DWORD n;
    while (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n) output.append(buf, n);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}

// AS3's reserved words, which cannot name a package; with contextual, also the words reserved only in some places
// (get, set, static, ...), which new avoids too
bool as3_reserved(const std::string& w, bool contextual) {
    static const std::set<std::string> reserved = {
        "as", "break", "case", "catch", "class", "const", "continue", "default", "delete", "do", "else", "extends",
        "false", "finally", "for", "function", "if", "implements", "import", "in", "instanceof", "interface",
        "internal", "is", "new", "null", "package", "private", "protected", "public", "return", "super", "switch",
        "this", "throw", "true", "try", "typeof", "use", "var", "void", "while", "with"};
    static const std::set<std::string> context = {"each", "get", "set", "namespace", "include", "dynamic", "final",
                                                  "native", "override", "static", "to"};
    return reserved.count(w) || (contextual && context.count(w));
}

// The runtime version that has everything the mod's code names: its classes of the package uixl, and for each of those
// the members whose names occur in the code. A member name of something else counts too: rather one version too high.
int runtime_for(const Abc& mod) {
    std::set<std::string> classes, names;
    for (uint32_t i = 1; i < mod.multinames.size(); i++) {
        classes.insert(mod.full_name_of(i));
        names.insert(mod.name_of(i));
    }
    int need = 1;
    for (auto& kv : runtime_api()) {
        size_t dot = kv.first.rfind('.');
        bool uses = classes.count(kv.first) || (classes.count(kv.first.substr(0, dot)) && names.count(kv.first.substr(dot + 1)));
        if (uses) need = std::max(need, kv.second);
    }
    return need;
}

// AS3's functions and constants without a package, and what every object has. FFDec knows the classes (Math, Array,
// ...), but not these
bool as3_global(const std::string& name) {
    static const std::set<std::string> names = {
        "trace", "parseInt", "parseFloat", "isNaN", "isFinite", "isXMLName", "escape", "unescape", "encodeURI",
        "encodeURIComponent", "decodeURI", "decodeURIComponent", "describeType", "NaN", "Infinity", "undefined", "arguments",
        "constructor"};
    return names.count(name) != 0;
}

// The names the mod's code looks up that nothing defines. FFDec says nothing about them, and the game stops there with
// Error #1065. FFDec writes a name it knows as a QName and one it does not know as a Multiname with every open namespace,
// so one pass over the code finds them. `errors`: names without a package and base classes; `warnings`: classes of other
// packages, which the game finds if the UI file has them.
void unknown_names(const Abc& mod, const std::map<std::string, std::string>& own,
                   const std::map<std::string, std::string>& runtime, std::vector<std::string>& errors,
                   std::vector<std::string>& warnings) {
    const uint8_t OP_PUSHWITH = 0x1C, OP_NEWFUNCTION = 0x40;
    auto foreign = [&](uint32_t mn) {   // a class of a package that is neither the mod's nor the runtime's nor Flash's
        if (mod.ns_kind_of(mn) != ABC_PACKAGE_NS) return false;
        const std::string full = mod.full_name_of(mn);
        return full.find('.') != std::string::npos && !own.count(full) && !runtime.count(full) &&
               !starts_with(full, "flash.") && !starts_with(full, "__AS3__.");
    };
    std::set<std::string> known;                  // variables that closures share, and classes private to a file
    std::map<uint32_t, std::string> where;        // method -> "mods.a.A.show"
    std::map<uint32_t, const AbcBody*> bodies;
    for (auto& b : mod.bodies) {
        bodies[b.method] = &b;
        for (auto& t : b.traits) known.insert(mod.name_of(t.name));
        for (auto& x : b.exceptions) if (x.var) known.insert(mod.name_of(x.var));
    }
    std::set<uint32_t> in_with;                   // functions defined where any name can be a member of an object
    std::vector<uint32_t> todo;
    auto add = [&](uint32_t method, const std::string& name) { if (where.emplace(method, name).second) todo.push_back(method); };
    for (size_t c = 0; c < mod.instances.size(); c++) {
        const AbcInstance& in = mod.instances[c];
        const std::string cls = mod.full_name_of(in.name);
        if (!own.count(cls)) known.insert(mod.name_of(in.name));
        if (in.super_name && foreign(in.super_name))
            errors.push_back(cls + ": its base class " + mod.full_name_of(in.super_name) +
                             " is not in the source folder. FFDec cannot compile a class without its base class");
        add(in.iinit, cls);
        add(mod.classes[c].cinit, cls);
        for (auto* traits : {&in.traits, &mod.classes[c].traits})
            for (auto& t : *traits)
                if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER) add(t.index, cls + "." + mod.name_of(t.name));
    }
    auto own_class = [&](const AbcMultiname& m) {   // a class of the mod in one of the namespaces the code sees there
        for (uint32_t n : mod.ns_sets[m.ns_set]) {
            const std::string& package = mod.strings[mod.namespaces[n].name];
            if (own.count(package.empty() ? mod.strings[m.name] : package + "." + mod.strings[m.name])) return true;
        }
        return false;
    };
    std::set<std::string> said;
    while (!todo.empty()) {
        const uint32_t method = todo.back();
        todo.pop_back();
        const std::string at = where[method];
        auto b = bodies.find(method);
        std::vector<AbcInstr> code;
        std::string e;
        if (b == bodies.end() || !abc_decode(b->second->code, code, e)) continue;
        bool with = in_with.count(method) != 0;   // a with block: any name can be a member of its object
        for (auto& x : code) with |= x.op == OP_PUSHWITH;
        for (auto& x : code) {
            if (x.op != OP_NEWFUNCTION) continue;
            if (with) in_with.insert((uint32_t)x.args[0]);
            add((uint32_t)x.args[0], at);
        }
        for (auto& x : code) {
            if (x.op != OP_FINDPROPSTRICT && x.op != OP_FINDPROPERTY && x.op != OP_GETLEX) continue;
            const uint32_t mn = (uint32_t)x.args[0];
            const std::string name = mod.name_of(mn);
            if (mod.multinames[mn].kind == ABC_MULTINAME && !with && !known.count(name) && !as3_global(name) &&
                !own_class(mod.multinames[mn])) {
                std::string text = at + ": " + name + " is not defined";
                if (!said.insert(text).second) continue;
                for (auto& kv : own)
                    if (kv.first.size() > name.size() && kv.first.compare(kv.first.size() - name.size() - 1, std::string::npos, "." + name) == 0)
                        text += " (import " + kv.first + " is missing)";
                errors.push_back(text);
            } else if (foreign(mn)) {
                const std::string text = at + ": " + mod.full_name_of(mn) + " is not in the source folder. The game finds it only "
                                         "if the UI file has it";
                if (said.insert(text).second) warnings.push_back(text);
            }
        }
    }
    std::sort(errors.begin(), errors.end());
    std::sort(warnings.begin(), warnings.end());
}

}  // namespace

bool compile_mod(const std::string& source, const std::string& ffdec, const std::string& out_swf, int& runtime_needed,
                 std::string& error, std::string& ffdec_output, std::vector<std::string>& warnings) {
    auto own = class_files(source);
    if (own.empty()) { error = "no .as files in " + source; return false; }
    std::map<std::string, std::string> runtime;   // class -> text
    for (auto& s : runtime_sources()) {
        std::string name = s.first.substr(0, s.first.size() - 3);
        std::replace(name.begin(), name.end(), '/', '.');
        runtime[name] = s.second;
    }
    std::vector<std::string> names;
    for (auto& kv : own) {
        if (runtime.count(kv.first) || starts_with(kv.first, "uixl.")) {
            error = kv.first + ": the package uixl is UIXL's own (put the mod's classes into mods.<modname>)";
            return false;
        }
        names.push_back(kv.first);
        for (auto& part : split(kv.first, '.'))
            if (as3_reserved(part, false)) {   // FFDec then compiles nothing and says nothing
                error = kv.second + ": '" + part + "' is a reserved word of AS3 and cannot be part of a package name";
                return false;
            }
        // the package and class it declares against its path: FFDec compiles a mismatch under the declared name and
        // often reports only a later error (another class of the package "is not an existing type")
        Bytes text;
        if (read_file(kv.second, text)) {
            static const std::regex pkg_re(R"(\bpackage\s+([\w.]*))"),
                cls_re(R"(\bpublic\s+(?:(?:final|dynamic)\s+)*(?:class|interface)\s+(\w+))");
            std::string t(text.begin(), text.end());
            std::smatch pm, cm;
            if (std::regex_search(t, pm, pkg_re) && std::regex_search(t, cm, cls_re)) {
                std::string declared = pm[1].str().empty() ? cm[1].str() : pm[1].str() + "." + cm[1].str();
                if (declared != kv.first) {
                    error = kv.second + ": declares " + declared + ", but its path makes it " + kv.first +
                            " (the package and class must match the folders and the file name, case included)";
                    return false;
                }
            }
        }
    }
    for (auto& kv : runtime) names.push_back(kv.first);
    std::sort(names.begin(), names.end());
    if (ffdec.empty() || !fs::is_regular_file(fs::u8path(ffdec))) {
        error = "FFDec not found: pass --ffdec <ffdec-cli.exe>, set UIXL_FFDEC or FFDEC in local_paths.json (JPEXS FFDec, needs Java)";
        return false;
    }

    std::error_code ec;
    fs::path tmp = fs::temp_directory_path(ec) / ("uixl-compile-" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / "scripts", ec);
    std::string stub = (tmp / "stub.swf").u8string(), out = (tmp / "out.swf").u8string();
    Bytes stub_bytes = swf_with_abcs({DoAbc{1, "", stub_abc(names)}});
    bool ok = write_file(stub, stub_bytes.data(), stub_bytes.size());
    for (auto& n : names) {
        std::string rel = n;
        std::replace(rel.begin(), rel.end(), '.', '\\');
        fs::path dst = tmp / "scripts" / fs::u8path(rel + ".as");
        fs::create_directories(dst.parent_path(), ec);
        if (own.count(n)) {
            fs::copy_file(fs::u8path(own[n]), dst, fs::copy_options::overwrite_existing, ec);
            ok = ok && !ec;
        } else {
            ok = ok && write_file(dst.u8string(), runtime[n].data(), runtime[n].size());
        }
    }
    if (!ok) { error = "cannot write the temporary files in " + tmp.u8string(); fs::remove_all(tmp, ec); return false; }

    std::string raw;
    int code = run_program(ffdec, {"-importScript", stub, out, (tmp / "scripts").u8string()}, raw);
    Bytes result;
    bool have = read_file(out, result);
    fs::remove_all(tmp, ec);
    // FFDec's messages, with the source's paths instead of the temporary ones, without Java's logger headers
    std::string scripts = (tmp / "scripts").u8string() + "\\", src = fs::absolute(fs::u8path(source), ec).u8string();
    if (!src.empty() && src.back() != '\\') src += "\\";
    bool severe = false;
    for (auto& line : split(raw, '\n')) {
        std::string t = trim(line);
        if (t.empty() || t.find("com.jpexs.") != std::string::npos) continue;
        for (size_t k; (k = t.find(scripts)) != std::string::npos;) t.replace(k, scripts.size(), src);
        if (starts_with(t, "SEVERE")) severe = true;
        ffdec_output += t + "\n";
    }
    if (code != 0 || !have) {
        error = code == -1 ? "cannot start " + ffdec
                : severe   ? "compile errors"
                           : "FFDec failed (exit code " + std::to_string(code) + ")";
        return false;
    }

    // the ABC out of FFDec's output; a class whose constructor is still the stub's did not compile
    SwfFile f;
    Swf s;
    if (!swf_unpack(result, f, error) || !swf_parse(f.body, s, error)) { error = "FFDec's output: " + error; return false; }
    std::vector<Bytes> blocks;
    for (auto& t : s.tags) {
        DoAbc d;
        if (swf_doabc(t, d)) blocks.push_back(d.abc);
    }
    Abc abc;
    if (blocks.size() != 1 || !abc.read(blocks[0], error)) {
        error = "FFDec's output: " + (error.empty() ? std::to_string(blocks.size()) + " ABC blocks" : error);
        return false;
    }
    std::vector<std::string> defined, stubs;
    for (auto& in : abc.instances) {
        std::string n = abc.full_name_of(in.name);
        if (n.find('$') != std::string::npos) continue;   // a class outside the package block: private to its file
        defined.push_back(n);
        AbcBody* b = abc.body_of(in.iinit);
        if (b && b->code == Bytes(EMPTY_METHOD, EMPTY_METHOD + sizeof EMPTY_METHOD)) stubs.push_back(defined.back());
    }
    std::sort(defined.begin(), defined.end());
    if (defined != names && stubs.empty()) {
        // FFDec compiled a class under another name than its file's path: the package or class name in the file
        // does not match the path, often only in case (FFDec says nothing then)
        std::vector<std::string> missing, extra;
        std::set_difference(names.begin(), names.end(), defined.begin(), defined.end(), std::back_inserter(missing));
        std::set_difference(defined.begin(), defined.end(), names.begin(), names.end(), std::back_inserter(extra));
        if (missing.empty()) {   // all files compiled as named: a file has a second public class
            error = "a file holds only one public class, named like the file. Also defined: " + join(extra, " ") +
                    " (move it into a file of its own, or make it a class after the package block)";
            return false;
        }
        error = "the package and class in a file must match its path below the source folder, case included:";
        for (auto& n : missing) {
            std::string rel = n;
            std::replace(rel.begin(), rel.end(), '.', '\\');
            error += " " + rel + ".as does not define " + n + ";";
        }
        if (!extra.empty()) error += " defined instead: " + join(extra, " ");
        return false;
    }
    if (!stubs.empty()) {
        error = "compile errors in " + join(stubs, " ");
        if (!severe) error += " (FFDec gave no reason)";
        return false;
    }
    // FFDec defines an internal class in the package's internal namespace, but looks it up in the public one where
    // its static members are used (Error #1065 in the game): those names get the namespace of the class
    for (auto& in : abc.instances) {
        if (abc.ns_kind_of(in.name) != ABC_PACKAGE_INTERNAL_NS) continue;
        const std::string name = abc.full_name_of(in.name);
        const uint32_t ns = abc.multinames[in.name].ns;
        for (uint32_t i = 1; i < abc.multinames.size(); i++)
            if (abc.ns_kind_of(i) == ABC_PACKAGE_NS && abc.full_name_of(i) == name) abc.multinames[i].ns = ns;
    }
    // leave out the scripts that define the runtime's classes, and with them everything of the runtime: the mod's code
    // keeps only the names of what it uses, and at run time they resolve to the runtime block UIXL adds to the file
    std::vector<AbcScript> kept;
    for (auto& sc : abc.scripts) {
        bool rt = false, mine = false;
        for (auto& t : sc.traits)
            if (t.kind == ABC_CLASS) (runtime.count(abc.full_name_of(abc.instances[t.index].name)) ? rt : mine) = true;
        if (rt && mine) { error = "a script defines the mod's and UIXL's classes together"; return false; }
        if (!rt) kept.push_back(sc);
    }
    abc.scripts = kept;
    Abc mod;
    if (!abc_prune(abc, mod, error)) { error = "FFDec's output: " + error; return false; }
    std::vector<std::string> unknown;
    unknown_names(mod, own, runtime, unknown, warnings);
    if (!unknown.empty()) {
        error = "the code uses names that nothing defines. Look for typos and missing imports, and get classes of the game "
                "with getDefinitionByName:";
        for (auto& u : unknown) error += "\n  " + u;
        return false;
    }
    if (!runtime_needed) runtime_needed = runtime_for(mod);
    if (runtime_needed > RUNTIME_UNMARKED) {
        std::string mark = RUNTIME_MARK + std::to_string(runtime_needed);
        size_t dot = mark.rfind('.');
        mod.qname(mod.ns(ABC_PACKAGE_NS, mark.substr(0, dot)), mark.substr(dot + 1));
    }
    std::string block = fs::u8path(out_swf).stem().u8string();
    Bytes swf = swf_with_abcs({DoAbc{1, block, mod.write()}});
    if (!write_file(out_swf, swf.data(), swf.size())) { error = "cannot write " + out_swf; return false; }
    return true;
}

// ----- new -----

namespace {

std::string cap(std::string s) {
    if (!s.empty()) s[0] = (char)std::toupper((unsigned char)s[0]);
    return s;
}

// a type the mod's code can name: top-level and flash.* types; the game's own types are untyped (Object)
std::string as3_type(const Abc& abc, uint32_t mn, std::set<std::string>& imports) {
    if (!mn) return "*";
    std::string full = abc.full_name_of(mn), name = abc.name_of(mn);
    if (full == name) return name;
    if (starts_with(full, "flash.")) { imports.insert(full); return name; }
    return "Object";
}

std::string default_return(const std::string& type) {
    if (type == "void") return "";
    if (type == "Boolean") return "false";
    if (type == "int" || type == "uint" || type == "Number") return "0";
    return "null";
}

}  // namespace

bool new_hook(const NewHook& h, const Abc* abc, int cls, std::vector<std::string>& written, std::string& note,
              std::string& error) {
    if (!yaml_tag_known(h.kind)) { error = "kind " + h.kind + ": before, after, wrap, replace, add, filter or set"; return false; }
    // a place inside a method ("configUI call dispatchEvent", "configUI read SPEED", "configUI const 30")
    InnerKey ik;
    bool inner = parse_inner_key(h.method, ik);
    if (inner) {
        bool fits = ik.what == "call"    ? h.kind == "before" || h.kind == "after" || h.kind == "wrap" || h.kind == "replace"
                    : ik.what == "const" ? h.kind == "set"
                                         : h.kind == "filter";
        if (!fits) {
            error = "'" + ik.what + "' takes " +
                    (ik.what == "call" ? std::string("before, after, wrap or replace") : ik.what == "const" ? "set" : "filter");
            return false;
        }
    } else if (h.kind == "filter" || h.kind == "set") {
        error = h.kind + " is for a place inside a method: \"" + h.method +
                (h.kind == "set" ? " const <value>\"" : " read <field>\" or \"" + h.method + " write <field>\"");
        return false;
    }
    const std::string method = inner ? ik.member : h.method;
    std::string pkg;
    std::string mod = h.mod;
    for (char c : lower(starts_with(lower(mod), "mod") && mod.size() > 3 ? mod.substr(3) : mod))
        if (std::isalnum((unsigned char)c)) pkg += c;
    if (pkg.empty() || std::isdigit((unsigned char)pkg[0]) || as3_reserved(pkg, true)) pkg = "m" + pkg;
    std::string cls_name = cap(pkg), fqcn = "mods." + pkg + "." + cls_name;
    std::string fn = h.kind == "add" ? h.method : h.kind + cap(inner ? ik.target : h.method);
    for (auto& c : fn) if (!std::isalnum((unsigned char)c) && c != '_') c = '_';

    // the hook function, with the game method's signature
    std::set<std::string> imports;
    std::string params = "self:Object", call, ret = "void", sig = "(a new method)";
    if (h.kind == "add") {
        params += ", ... args";
        ret = "*";
    } else {
        const AbcTrait* t = nullptr;
        for (auto& tr : abc->instances[cls].traits)
            if (abc->name_of(tr.name) == method && tr.kind == ABC_METHOD) t = &tr;
        if (!t) { error = h.cls + " has no method " + method + " (uixl-cli show " + h.file + " " + h.cls + ")"; return false; }
        const AbcMethod& m = abc->methods[t->index];
        if (h.kind == "wrap") params += ", original:Function";
        size_t first_optional = m.params.size() - std::min(m.options.size(), m.params.size());
        sig = "(";
        for (size_t k = 0; k < m.params.size(); k++) {
            std::string pn = k < m.param_names.size() && (m.flags & ABC_HAS_PARAM_NAMES) && m.param_names[k] &&
                                     m.param_names[k] < abc->strings.size()
                                 ? abc->strings[m.param_names[k]]
                                 : "arg" + std::to_string(k + 1);
            std::string ty = as3_type(*abc, m.params[k], imports);
            params += ", " + pn + ":" + ty + (k >= first_optional ? " = " + (default_return(ty).empty() ? "null" : default_return(ty)) : "");
            call += (k ? ", " : "") + pn;
            sig += (k ? ", " : "") + abc->name_of(m.params[k]);
        }
        if (m.flags & ABC_NEED_REST) {
            params += ", ... rest";
            sig += std::string(m.params.empty() ? "" : ", ") + "...";
        }
        sig += "):" + abc->name_of(m.ret);
        if (h.kind == "replace" || h.kind == "wrap") ret = m.ret ? as3_type(*abc, m.ret, imports) : "*";
    }
    std::string body;
    if (inner) {   // a place inside the method: the function gets the place's values, not the method's arguments
        sig = "(a place in " + method + ")";
        call.clear();
        if (h.kind == "filter") {
            params = "self:Object, target:Object, value:*";
            ret = "*";
            body = "\t\t\treturn value;\r\n";
        } else if (h.kind == "wrap") {
            params = "self:Object, target:Object, original:Function, ... args";
            ret = "*";
            body = "\t\t\treturn original.apply(null, args);\r\n";
        } else {
            params = "self:Object, target:Object, ... args";
            ret = h.kind == "replace" ? "*" : "void";
            body = h.kind == "replace" ? "\t\t\treturn null;\r\n" : "";
        }
    } else if (h.kind == "wrap") {
        body = ret == "void" ? "\t\t\toriginal(" + call + ");\r\n" : "\t\t\treturn original(" + call + ");\r\n";
    } else if (h.kind == "replace" && ret != "void") {
        body = "\t\t\treturn " + (default_return(ret).empty() ? "null" : default_return(ret)) + ";\r\n";
    } else if (h.kind == "add") {
        body = "\t\t\treturn null;\r\n";
    }
    std::string function = "\t\t// " + h.file + ": " + h.cls + "." + h.method + " !" + h.kind + ", the game's method " +
                           sig + "\r\n\t\tpublic static function " + fn + "(" + params + "):" + ret + "\r\n\t\t{\r\n" +
                           body + "\t\t}\r\n";

    // the AS3 file: new, or the function added before the class's closing brace
    fs::path dir = fs::u8path(h.out);
    std::error_code ec;
    fs::path as = dir / "src" / "mods" / fs::u8path(pkg) / fs::u8path(cls_name + ".as");
    Bytes old;
    if (h.kind == "set") {   // a new constant: no code
    } else if (read_file(as.u8string(), old)) {
        std::string text(old.begin(), old.end());
        if (text.find("function " + fn + "(") != std::string::npos) {
            error = as.u8string() + " has a function " + fn + " already";
            return false;
        }
        size_t end = text.rfind('}');
        size_t cls_end = end == std::string::npos ? end : text.rfind('}', end - 1);
        if (cls_end == std::string::npos) { error = "cannot find the end of the class in " + as.u8string(); return false; }
        size_t line = text.rfind('\n', cls_end);
        line = line == std::string::npos ? cls_end : line + 1;
        text.insert(line, "\r\n" + function);
        for (auto& imp : imports)
            if (text.find("import " + imp + ";") == std::string::npos) note += "add to the imports: import " + imp + ";\n";
        if (!write_file(as.u8string(), text.data(), text.size())) { error = "cannot write " + as.u8string(); return false; }
    } else {
        std::string text = "package mods." + pkg + "\r\n{\r\n";
        for (auto& imp : imports) text += "\timport " + imp + ";\r\n";
        if (!imports.empty()) text += "\r\n";
        text += "\t/** " + mod + ": UIXL hooks (uixl\\" + pkg + ".yaml). */\r\n\tpublic class " + cls_name +
                "\r\n\t{\r\n" + function + "\t}\r\n}\r\n";
        fs::create_directories(as.parent_path(), ec);
        if (!write_file(as.u8string(), text.data(), text.size())) { error = "cannot write " + as.u8string(); return false; }
    }
    if (h.kind != "set") written.push_back(as.u8string());

    // the YAML: new, or the lines to add
    fs::path yaml = dir / "uixl" / fs::u8path(pkg + ".yaml");
    std::string entry = h.kind == "set" ? h.method + ": !set " + ik.target   // the same value: to be changed
                                        : h.method + ": !" + h.kind + " " + fqcn + "." + fn;
    if (h.kind == "set") note += "!set: replace " + ik.target + " with the new value (of the same type)\n";
    if (fs::exists(yaml, ec)) {
        note += "add to " + yaml.u8string() + " (below swf: " + h.file + ": class: " + h.cls + "):\n  " + entry + "\n";
    } else {
        std::string text = (h.kind == "set" ? "# " + mod + ": UIXL hooks\r\n"
                                            : "# " + mod + ": UIXL hooks. Compile the code: uixl-cli compile src uixl\\" +
                                                  pkg + ".swf\r\n$code: " + pkg + ".swf\r\n") +
                           "swf:\r\n  " + h.file + ":\r\n    class:\r\n      " + h.cls +
                           ":\r\n        " + entry + "\r\n";
        fs::create_directories(yaml.parent_path(), ec);
        if (!write_file(yaml.u8string(), text.data(), text.size())) { error = "cannot write " + yaml.u8string(); return false; }
        written.push_back(yaml.u8string());
    }
    return true;
}

}  // namespace uixl
