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
    auto widen = [](const std::string& s) {
        std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0);
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size());
        return w;
    };
    std::wstring cmd = L"\"" + widen(exe) + L"\"";
    for (auto& a : args) cmd += L" \"" + widen(a) + L"\"";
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

std::string class_name_of(const Abc& abc, const AbcScript& sc, const AbcTrait& t) {
    (void)sc;
    return abc.full_name_of(abc.instances[t.index].name);
}

// After the runtime's scripts are left out, the code of its classes (compiled along so the mod's code can use them)
// is still in the ABC, though nothing can run it: their classes are never defined here, the real ones come from UIXL.
// Every method that the kept scripts cannot reach (script init, the classes they define, closures made by
// newfunction) gets the shortest body, returnvoid. Indices stay as they are; the method entries stay.
// Returns how many bodies were emptied.
size_t empty_unreached(Abc& abc, std::string& error) {
    std::vector<char> reach(abc.methods.size(), 0);
    std::vector<uint32_t> todo;
    auto add = [&](uint32_t m) {
        if (m < reach.size() && !reach[m]) { reach[m] = 1; todo.push_back(m); }
    };
    std::vector<char> cls_done(abc.instances.size(), 0);
    std::function<void(const std::vector<AbcTrait>&)> traits = [&](const std::vector<AbcTrait>& ts) {
        for (auto& t : ts) {
            if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER || t.kind == ABC_FUNCTION) add(t.index);
            else if (t.kind == ABC_CLASS && t.index < abc.instances.size() && !cls_done[t.index]) {
                cls_done[t.index] = 1;
                add(abc.instances[t.index].iinit);
                add(abc.classes[t.index].cinit);
                traits(abc.instances[t.index].traits);
                traits(abc.classes[t.index].traits);
            }
        }
    };
    for (auto& sc : abc.scripts) {
        add(sc.init);
        traits(sc.traits);
    }
    std::vector<int> body_of(abc.methods.size(), -1);
    for (size_t i = 0; i < abc.bodies.size(); i++)
        if (abc.bodies[i].method < body_of.size()) body_of[abc.bodies[i].method] = (int)i;
    while (!todo.empty()) {
        uint32_t m = todo.back();
        todo.pop_back();
        if (body_of[m] < 0) continue;
        const AbcBody& b = abc.bodies[body_of[m]];
        std::vector<AbcInstr> code;
        if (!abc_decode(b.code, code, error)) return (size_t)-1;
        for (auto& in : code) {
            if (in.op == 0x40 && !in.args.empty()) add((uint32_t)in.args[0]);   // newfunction
            if (in.op == 0x58 && !in.args.empty()) {                            // newclass
                uint32_t c = (uint32_t)in.args[0];
                if (c < abc.instances.size()) {
                    AbcTrait t;
                    t.kind = ABC_CLASS;
                    t.index = c;
                    traits({t});
                }
            }
        }
    }
    // the trait lists of classes no kept script defines are never read either
    for (size_t c = 0; c < abc.instances.size(); c++)
        if (!cls_done[c]) {
            abc.instances[c].traits.clear();
            abc.classes[c].traits.clear();
        }
    size_t emptied = 0;
    for (auto& b : abc.bodies) {
        if (b.method >= reach.size() || reach[b.method]) continue;
        b.code = Bytes{0x47};   // returnvoid
        b.exceptions.clear();
        b.traits.clear();
        b.max_stack = 0;
        b.max_scope = b.init_scope;
        emptied++;
    }
    return emptied;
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

}  // namespace

bool compile_mod(const std::string& source, const std::string& ffdec, const std::string& out_swf, std::string& error,
                 std::string& ffdec_output) {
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
            error = "a file holds only one public class, named like the file; also defined:";
            for (auto& n : extra) error += " " + n;
            error += " (move it into a file of its own, or make it a class after the package block)";
            return false;
        }
        error = "the package and class in a file must match its path below the source folder, case included:";
        for (auto& n : missing) {
            std::string rel = n;
            std::replace(rel.begin(), rel.end(), '.', '\\');
            error += " " + rel + ".as does not define " + n + ";";
        }
        if (!extra.empty()) {
            error += " defined instead:";
            for (auto& n : extra) error += " " + n;
        }
        return false;
    }
    if (!stubs.empty()) {
        error = "compile errors";
        if (!stubs.empty()) {
            error += " in";
            for (auto& n : stubs) error += " " + n;
        }
        return false;
    }
    // leave out the scripts that define the runtime's classes (their class entries stay, never defined here)
    std::vector<AbcScript> kept;
    for (auto& sc : abc.scripts) {
        bool rt = false, mine = false;
        for (auto& t : sc.traits)
            if (t.kind == ABC_CLASS) (runtime.count(class_name_of(abc, sc, t)) ? rt : mine) = true;
        if (rt && mine) { error = "a script defines the mod's and UIXL's classes together"; return false; }
        if (!rt) kept.push_back(sc);
    }
    abc.scripts = kept;
    if (empty_unreached(abc, error) == (size_t)-1) { error = "FFDec's output: " + error; return false; }
    std::string block = fs::u8path(out_swf).stem().u8string();
    Bytes swf = swf_with_abcs({DoAbc{1, block, abc.write()}});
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
    static const std::set<std::string> kinds = {"before", "after", "wrap", "replace", "add", "filter", "set"};
    if (!kinds.count(h.kind)) { error = "kind " + h.kind + ": before, after, wrap, replace, add, filter or set"; return false; }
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
