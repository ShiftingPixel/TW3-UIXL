// Hooks into a UI file (plan 3.2, 3.3, phase 8): trampolines in the game's ABC, the runtime and the mods' code as
// DoABC tags of their own.
//
// Trampoline for method M of class C:
//   1. the trait M is renamed uixl$orig$M, in a private namespace of its own (never shared: no clash with the same
//      name in a base or derived class), without Override and with disp_id 0; its body stays byte for byte
//   2. a new method with M's signature goes in under the old name, with the old trait's attributes:
//        getlocal0; pushscope
//        getlex uixl.Hooks; pushstring <chain>; getlocal0
//        getlocal0; getproperty uixl$orig$M          (the bound original)
//        getlocal1 .. getlocalN; newarray N          (with ...rest: .concat(rest))
//        callproperty call, 4
//        returnvoid after pop | coerce <type>; returnvalue
//      A chain with only !before and !after and no ...rest: the arguments as one array, Hooks.before(chain, this,
//      array), this.uixl$orig$M(args...) called directly (no bound original), Hooks.after(chain, this, array).
// No existing bytecode is decoded or changed.
#include "uixl.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace uixl {

namespace {

const uint8_t OP_GETLOCAL0 = 0xD0, OP_PUSHSCOPE = 0x30, OP_GETLEX = 0x60, OP_PUSHSTRING = 0x2C, OP_GETLOCAL = 0x62,
              OP_GETPROPERTY = 0x66, OP_NEWARRAY = 0x56, OP_CALLPROPERTY = 0x46, OP_COERCE = 0x80,
              OP_RETURNVALUE = 0x48, OP_RETURNVOID = 0x47, OP_POP = 0x29;

void u30(Bytes& b, uint32_t v) {
    do {
        uint8_t x = v & 0x7F;
        v >>= 7;
        b.push_back(v ? (x | 0x80) : x);
    } while (v);
}

void getlocal(Bytes& b, uint32_t n) {
    if (n < 4) b.push_back((uint8_t)(OP_GETLOCAL0 + n));
    else { b.push_back(OP_GETLOCAL); u30(b, n); }
}

uint32_t new_method(Abc& a, const AbcMethod& sig, uint8_t flags, Bytes code, uint32_t max_stack, uint32_t locals,
                    uint32_t init_scope) {
    AbcMethod m;
    m.params = sig.params;
    m.ret = sig.ret;
    m.flags = flags;
    m.options = sig.options;
    a.methods.push_back(m);
    uint32_t index = (uint32_t)a.methods.size() - 1;
    AbcBody b;
    b.method = index;
    b.max_stack = max_stack;
    b.locals = locals;
    b.init_scope = init_scope;
    b.max_scope = init_scope + 1;
    b.code = std::move(code);
    a.bodies.push_back(std::move(b));
    return index;
}

}  // namespace

bool add_constructor_hook(Abc& a, int k, const std::string& chain, std::string& error);

bool add_trampoline(Abc& a, const std::string& cls, const std::string& method, const std::string& chain,
                    std::string& error) {
    int k = a.find_class(cls);
    if (k < 0) { error = "class " + cls + " not found"; return false; }
    if (method == "constructor") return add_constructor_hook(a, k, chain, error);
    // the key: "name", "get name", "set name", "static name" (phase 16)
    int kind = ABC_METHOD;
    std::string name = method, tag;
    bool is_static = false;
    if (starts_with(method, "get ")) { kind = ABC_GETTER; name = method.substr(4); tag = "get$"; }
    else if (starts_with(method, "set ")) { kind = ABC_SETTER; name = method.substr(4); tag = "set$"; }
    else if (starts_with(method, "static ")) { is_static = true; name = method.substr(7); tag = "static$"; }
    std::vector<AbcTrait>& traits = is_static ? a.classes[k].traits : a.instances[k].traits;
    AbcTrait* t = a.find_trait(traits, name, kind);
    if (!t) {
        if (a.find_trait(traits, name))
            error = cls + "." + name + " is not a" + (kind == ABC_GETTER ? " getter" : kind == ABC_SETTER ? " setter" : " method");
        else
            error = cls + " has no " + (is_static ? "static " : "") + (kind == ABC_GETTER ? "getter " : kind == ABC_SETTER ? "setter " : "method ") + name;
        return false;
    }
    if (a.name_of(t->name).rfind("uixl$", 0) == 0) { error = "already hooked"; return false; }
    AbcBody* body = a.body_of(t->index);
    if (!body) { error = cls + "." + method + " has no body (native or interface)"; return false; }
    AbcMethod sig = a.methods[t->index];
    uint32_t init_scope = body->init_scope;
    uint32_t old_name = t->name;
    uint8_t attrs = t->attrs & (ABC_ATTR_FINAL | ABC_ATTR_OVERRIDE);
    uint32_t disp = t->slot_id;

    uint32_t orig = a.qname(a.ns(ABC_PRIVATE_NS, "uixl"), "uixl$orig$" + tag + name);
    t->name = orig;
    t->kind = ABC_METHOD;   // a getter's or setter's body as a plain method: the trampoline takes it as a function
    t->attrs &= ~(ABC_ATTR_OVERRIDE | ABC_ATTR_FINAL);
    t->slot_id = 0;

    uint32_t n = (uint32_t)sig.params.size();
    bool rest = sig.flags & ABC_NEED_REST;
    bool is_void = sig.ret && a.full_name_of(sig.ret) == "void";
    // only !before and !after (no wrap, no replace) and a fixed number of arguments: the trampoline calls the original
    // itself, between Hooks.before and Hooks.after, with one array of the arguments for both; no bound original
    bool has_before = chain.find(";b|") != std::string::npos, has_after = chain.find(";a|") != std::string::npos;
    bool direct = !rest && chain.find(";w|") == std::string::npos && chain.find(";r|") == std::string::npos;
    if (direct) {
        const uint8_t OP_SETLOCAL = 0x63, OP_CALLPROPVOID = 0x4F, OP_PUSHUNDEFINED = 0x21;
        uint32_t arr = n + 1, res = n + 2;
        auto local_set = [&](Bytes& b, uint32_t i) { b.push_back(OP_SETLOCAL); u30(b, i); };
        auto local_get = [&](Bytes& b, uint32_t i) { b.push_back(OP_GETLOCAL); u30(b, i); };
        Bytes c{OP_GETLOCAL0, OP_PUSHSCOPE};
        for (uint32_t i = 1; i <= n; i++) getlocal(c, i);
        c.push_back(OP_NEWARRAY);
        u30(c, n);
        local_set(c, arr);
        auto hooks_call = [&](const char* fn) {
            c.push_back(OP_GETLEX);
            u30(c, a.qname(a.ns(ABC_PACKAGE_NS, "uixl"), "Hooks"));
            c.push_back(OP_PUSHSTRING);
            u30(c, a.string(chain));
            getlocal(c, 0);
            local_get(c, arr);
            c.push_back(OP_CALLPROPVOID);
            u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), fn));
            u30(c, 3);
        };
        if (has_before) hooks_call("before");
        getlocal(c, 0);
        for (uint32_t i = 1; i <= n; i++) getlocal(c, i);
        if (is_void) {
            c.push_back(OP_CALLPROPVOID);
            u30(c, orig);
            u30(c, n);
            c.push_back(OP_PUSHUNDEFINED);
        } else {
            c.push_back(OP_CALLPROPERTY);
            u30(c, orig);
            u30(c, n);
        }
        local_set(c, res);
        if (has_after) hooks_call("after");
        if (is_void) c.push_back(OP_RETURNVOID);
        else {
            local_get(c, res);
            if (sig.ret) { c.push_back(OP_COERCE); u30(c, sig.ret); }
            c.push_back(OP_RETURNVALUE);
        }
        uint32_t m = new_method(a, sig, sig.flags & ABC_HAS_OPTIONAL, std::move(c), 4 + std::max<uint32_t>(n, 1), n + 3,
                                init_scope);
        AbcTrait nt;
        nt.name = old_name;
        nt.kind = (uint8_t)kind;
        nt.attrs = attrs;
        nt.slot_id = disp;
        nt.index = m;
        traits.push_back(nt);
        return true;
    }
    Bytes c{OP_GETLOCAL0, OP_PUSHSCOPE};
    c.push_back(OP_GETLEX);
    u30(c, a.qname(a.ns(ABC_PACKAGE_NS, "uixl"), "Hooks"));
    c.push_back(OP_PUSHSTRING);
    u30(c, a.string(chain));
    getlocal(c, 0);
    getlocal(c, 0);
    c.push_back(OP_GETPROPERTY);
    u30(c, orig);
    for (uint32_t i = 1; i <= n; i++) getlocal(c, i);
    c.push_back(OP_NEWARRAY);
    u30(c, n);
    if (rest) {
        getlocal(c, n + 1);
        c.push_back(OP_CALLPROPERTY);
        u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "concat"));
        u30(c, 1);
    }
    c.push_back(OP_CALLPROPERTY);
    u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "call"));
    u30(c, 4);
    if (is_void) {
        c.push_back(OP_POP);
        c.push_back(OP_RETURNVOID);
    } else {
        if (sig.ret) { c.push_back(OP_COERCE); u30(c, sig.ret); }
        c.push_back(OP_RETURNVALUE);
    }
    // stack: Hooks, chain, this, original, then args (or the array and rest)
    uint32_t max_stack = 4 + std::max<uint32_t>(n, 1) + (rest ? 1 : 0);
    uint32_t m = new_method(a, sig, sig.flags & (ABC_NEED_REST | ABC_HAS_OPTIONAL), std::move(c), max_stack,
                            n + 1 + (rest ? 1 : 0), init_scope);
    AbcTrait nt;
    nt.name = old_name;
    nt.kind = (uint8_t)kind;
    nt.attrs = attrs;
    nt.slot_id = disp;
    nt.index = m;
    traits.push_back(nt);   // (t may be invalid now: traits can have moved)
    return true;
}

// constructor !after: before each returnvoid of the instance initializer, uixl.Hooks.after(chain, this, [args])
bool add_constructor_hook(Abc& a, int k, const std::string& chain, std::string& error) {
    uint32_t init = a.instances[k].iinit;
    AbcBody* body = a.body_of(init);
    if (!body) { error = "the constructor has no body"; return false; }
    if (std::find(a.strings.begin(), a.strings.end(), chain) != a.strings.end()) { error = "already hooked"; return false; }
    const AbcMethod& sig = a.methods[init];
    uint32_t n = (uint32_t)sig.params.size();
    bool rest = sig.flags & ABC_NEED_REST;
    if (sig.flags & ABC_NEED_ARGUMENTS) { error = "the constructor uses 'arguments' (not supported)"; return false; }
    Bytes c{OP_GETLEX};
    u30(c, a.qname(a.ns(ABC_PACKAGE_NS, "uixl"), "Hooks"));
    c.push_back(OP_PUSHSTRING);
    u30(c, a.string(chain));
    getlocal(c, 0);
    for (uint32_t i = 1; i <= n; i++) getlocal(c, i);
    c.push_back(OP_NEWARRAY);
    u30(c, n);
    if (rest) {
        getlocal(c, n + 1);
        c.push_back(OP_CALLPROPERTY);
        u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "concat"));
        u30(c, 1);
    }
    c.push_back(0x4F);   // callpropvoid
    u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "after"));
    u30(c, 3);
    if (!abc_insert_before(*body, OP_RETURNVOID, c, error)) { error = "the constructor's code: " + error; return false; }
    body->max_stack = std::max<uint32_t>(body->max_stack, 3 + std::max<uint32_t>(n, 1) + (rest ? 1 : 0));
    return true;
}

std::string accessor_key(const std::string& cls) {
    std::string k = cls;
    for (auto& ch : k) if (ch == '.' || ch == ':') ch = '_';
    return k;
}

bool add_accessors(Abc& a, const std::string& cls, std::string& error) {
    int k = a.find_class(cls);
    if (k < 0) { error = "class " + cls + " not found"; return false; }
    std::string key = accessor_key(cls);
    uint32_t pub = a.ns(ABC_PACKAGE_NS, "");
    if (a.find_trait(a.instances[k].traits, "uixl$get$" + key)) return true;   // there already
    if (a.instances[k].flags & ABC_CLASS_INTERFACE) { error = cls + " is an interface"; return false; }
    std::vector<uint32_t> nss = a.class_namespaces(k);
    if (std::find(nss.begin(), nss.end(), pub) == nss.end()) nss.push_back(pub);
    AbcMultiname ml;
    ml.kind = ABC_MULTINAME_L;
    ml.ns_set = a.ns_set(nss);
    uint32_t mnl = a.multiname(ml);
    // the scope depth of the class's own methods
    uint32_t scope = 0;
    for (auto& t : a.instances[k].traits)
        if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER)
            if (AbcBody* b = a.body_of(t.index)) scope = std::max(scope, b->init_scope);
    if (AbcBody* b = a.body_of(a.instances[k].iinit)) scope = std::max(scope, b->init_scope);
    AbcMethod sig;
    sig.params = {0};
    Bytes get{OP_GETLOCAL0, OP_PUSHSCOPE, OP_GETLOCAL0, 0xD1, OP_GETPROPERTY};
    u30(get, mnl);
    get.push_back(OP_RETURNVALUE);
    uint32_t g = new_method(a, sig, 0, get, 2, 2, scope);
    sig.params = {0, 0};
    sig.ret = a.qname(pub, "void");
    Bytes set{OP_GETLOCAL0, OP_PUSHSCOPE, OP_GETLOCAL0, 0xD1, 0xD2, 0x61 /* setproperty */};
    u30(set, mnl);
    set.push_back(OP_RETURNVOID);
    uint32_t s = new_method(a, sig, 0, set, 3, 3, scope);
    for (auto& [name, m] : {std::pair<std::string, uint32_t>{"uixl$get$" + key, g}, {"uixl$set$" + key, s}}) {
        AbcTrait t;
        t.name = a.qname(pub, name);
        t.kind = ABC_METHOD;
        t.index = m;
        a.instances[k].traits.push_back(t);
    }
    return true;
}

bool add_method(Abc& a, const std::string& cls, const std::string& method, const std::string& chain,
                std::string& error) {
    int k = a.find_class(cls);
    if (k < 0) { error = "class " + cls + " not found"; return false; }
    if (a.find_trait(a.instances[k].traits, method) || a.find_trait(a.classes[k].traits, method)) {
        error = cls + " has a member " + method + " already (!add makes a new one)";
        return false;
    }
    uint32_t scope = 0;
    for (auto& t : a.instances[k].traits)
        if (t.kind == ABC_METHOD)
            if (AbcBody* b = a.body_of(t.index)) scope = std::max(scope, b->init_scope);
    if (AbcBody* b = a.body_of(a.instances[k].iinit)) scope = std::max(scope, b->init_scope);
    // public function <method>(...rest):* { return uixl.Hooks.added(chain, this, rest); }
    Bytes c{OP_GETLOCAL0, OP_PUSHSCOPE, OP_GETLEX};
    u30(c, a.qname(a.ns(ABC_PACKAGE_NS, "uixl"), "Hooks"));
    c.push_back(OP_PUSHSTRING);
    u30(c, a.string(chain));
    c.push_back(OP_GETLOCAL0);
    c.push_back(0xD1);
    c.push_back(OP_CALLPROPERTY);
    u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "added"));
    u30(c, 3);
    c.push_back(OP_RETURNVALUE);
    AbcMethod sig;
    uint32_t m = new_method(a, sig, ABC_NEED_REST, std::move(c), 4, 2, scope);
    AbcTrait t;
    t.name = a.qname(a.ns(ABC_PACKAGE_NS, ""), method);
    t.kind = ABC_METHOD;
    t.index = m;
    a.instances[k].traits.push_back(t);
    return true;
}

// ------------------------------------------------------------------------------------- the file ----

bool locked_package(const std::string& pkg) {
    static const char* locked[] = {"uixl", "red", "scaleform", "flash", "fl", "com", "mx", "adobe"};
    std::string p = pkg.substr(0, pkg.find('.'));
    for (auto* l : locked) if (p == l) return true;
    return false;
}

namespace {

std::string package_of(const std::string& full) {
    size_t dot = full.rfind('.');
    return dot == std::string::npos ? "" : full.substr(0, dot);
}

}  // namespace

static bool g_hook_debug = false;
void set_hook_debug(bool on) { g_hook_debug = on; }
static bool g_hook_stats = false;
void set_hook_stats(bool on) { g_hook_stats = on; }

std::string hook_chain(const std::string& cls, const std::string& method, const std::vector<HookSpec>& hooks) {
    std::string chain = cls + "." + method;
    if (g_hook_debug) chain += ";d";   // the runtime reports every call of this chain (phase 17, UIXL.ini debug=1)
    if (g_hook_stats) chain += ";s";   // UIXL.ini stats=1: calls and time per hook, logged every 10 s
    for (auto& h : hooks) {
        const char* k = h.kind == "before" ? "b" : h.kind == "after" ? "a" : h.kind == "wrap" ? "w" :
                        h.kind == "filter" ? "f" : "r";
        chain += ";" + std::string(k) + "|" + h.mod + "|" + h.function;
    }
    return chain;
}

bool patch_ui_file(const Bytes& redswf, const std::vector<HookSpec>& hooks, const std::vector<ModCode>& mods,
                   Bytes& out, std::vector<std::string>& errors, std::vector<std::string>& notes) {
    std::string error;
    RedSwf r;
    SwfFile s;
    Swf w;
    // a plain SWF (FWS, CWS) is taken as well: tests outside the game (tests/test_runtime_logic.py)
    bool plain = redswf.size() > 3 && (redswf[0] == 'F' || redswf[0] == 'C') && redswf[1] == 'W' && redswf[2] == 'S';
    if (!(plain || r.read(redswf, error)) || !swf_unpack(plain ? redswf : r.swf(), s, error) || !swf_parse(s.body, w, error)) {
        errors.push_back(error);
        return false;
    }
    // the file's own ABC blocks; a class is hooked in the block that defines it
    std::vector<size_t> tags;
    std::vector<Abc> abcs;
    std::vector<DoAbc> heads;
    for (size_t i = 0; i < w.tags.size(); i++) {
        DoAbc d;
        if (!swf_doabc(w.tags[i], d)) continue;
        Abc a;
        if (!a.read(d.abc, error)) { errors.push_back("ABC block " + std::to_string(tags.size()) + ": " + error); return false; }
        tags.push_back(i);
        abcs.push_back(std::move(a));
        heads.push_back(d);
    }
    if (tags.empty()) { errors.push_back("the file has no ActionScript"); return false; }
    // the classes the file's scripts define (code compiled against the runtime only refers to uixl.*)
    std::map<std::string, std::string> owner;   // class -> "the game" or mod
    for (auto& a : abcs)
        for (auto& sc : a.scripts)
            for (auto& t : sc.traits)
                if (t.kind == ABC_CLASS) owner[a.full_name_of(a.instances[t.index].name)] = "the game";
    for (auto& kv : owner)
        if (package_of(kv.first) == "uixl") {
            errors.push_back("the file has UIXL's runtime already (written by UIXL?)");
            return false;
        }

    // the mods' blocks: their classes must not clash with the file's, the runtime's or each other's
    Abc runtime;
    if (!runtime.read(runtime_abc(), error)) { errors.push_back("runtime: " + error); return false; }
    for (auto& in : runtime.instances) owner[runtime.full_name_of(in.name)] = "UIXL";
    std::vector<const ModCode*> used;
    for (auto& m : mods) {
        bool needed = false;
        for (auto& h : hooks) needed |= h.mod == m.mod;
        if (!needed) continue;
        Abc a;
        if (!a.read(m.abc, error)) { errors.push_back(m.mod + ": its code: " + error); continue; }
        bool ok = true;
        // the classes its scripts define (a mod compiled against the runtime has entries for uixl.* that no
        // script defines: tools/as3build.py --extern)
        std::vector<std::string> defined;
        for (auto& sc : a.scripts)
            for (auto& t : sc.traits)
                if (t.kind == ABC_CLASS) defined.push_back(a.full_name_of(a.instances[t.index].name));
        for (auto& c : defined) {
            if (locked_package(package_of(c))) {
                errors.push_back(m.mod + ": class " + c + " is in a package mods cannot use (" + package_of(c) + ")");
                ok = false;
            } else if (owner.count(c)) {
                errors.push_back(m.mod + ": class " + c + " is defined by " + owner[c] + " too");
                ok = false;
            }
        }
        if (!ok) continue;
        for (auto& c : defined) owner[c] = m.mod;
        used.push_back(&m);
    }

    // trampolines: hooks grouped by class and method, in the order given (the load order)
    std::vector<std::pair<std::string, std::string>> targets;
    auto mod_used = [&](const std::string& mod) {
        for (auto* m : used) if (m->mod == mod) return true;
        return false;
    };
    for (auto& h : hooks) {
        if (!mod_used(h.mod)) continue;   // reported above
        if (h.kind == "add" || h.kind == "access" || h.kind == "texture") continue;
        std::pair<std::string, std::string> t{h.cls, h.method};
        if (std::find(targets.begin(), targets.end(), t) == targets.end()) targets.push_back(t);
    }
    // methods the game calls many times per frame (every invalid component, every frame): a hook there runs as often
    for (auto& t : targets) {
        const std::string& m = t.second;
        if (m == "validateNow" || m == "draw" || m.find("EnterFrame") != std::string::npos)
            notes.push_back("warning: " + t.first + "." + m + " is called many times per frame; keep the hook minimal");
    }
    // fingerprints of the hooked methods as the base file has them (signature and code): build.cpp compares them with
    // the last build's and warns when one changed (a game update, another mod's new base)
    for (auto& t : targets) {
        std::string member = t.second, tag;
        InnerKey ik;
        if (parse_inner_key(member, ik)) member = ik.member;
        int kind = ABC_METHOD;
        bool is_static = false;
        if (starts_with(member, "get ")) { kind = ABC_GETTER; member = member.substr(4); }
        else if (starts_with(member, "set ")) { kind = ABC_SETTER; member = member.substr(4); }
        else if (starts_with(member, "static ")) { is_static = true; member = member.substr(7); }
        for (auto& a : abcs) {
            int k = a.find_class(t.first);
            if (k < 0) continue;
            uint32_t m = UINT32_MAX;
            if (member == "constructor") m = a.instances[k].iinit;
            else if (AbcTrait* tr = a.find_trait(is_static ? a.classes[k].traits : a.instances[k].traits, member, kind)) m = tr->index;
            if (m == UINT32_MAX) break;
            char hex[17];
            std::snprintf(hex, sizeof hex, "%016llx", (unsigned long long)abc_method_hash(a, m));
            notes.push_back("fingerprint: " + t.first + "." + t.second + " " + hex);
            break;
        }
    }
    std::vector<bool> changed(abcs.size(), false);
    int done = 0;
    auto block_with = [&](const std::string& cls) {
        size_t k = 0;
        while (k < abcs.size() && abcs[k].find_class(cls) < 0) k++;
        return k;
    };
    // hooks inside a method first (phase 16b): their places are found in the method as it is, before a trampoline
    // moves it; all keys of one method go in at once
    std::vector<std::pair<std::string, std::string>> inner_methods;   // (class, member)
    std::map<std::pair<std::string, std::string>, std::vector<std::pair<InnerKey, std::string>>> inner;
    for (auto& t : targets) {
        InnerKey key;
        if (!parse_inner_key(t.second, key)) continue;
        std::vector<HookSpec> list;
        std::string value, value_by;
        for (auto& h : hooks) {
            if (h.cls != t.first || h.method != t.second || !mod_used(h.mod)) continue;
            if (h.kind == "set") {
                if (value.empty()) { value = h.function; value_by = h.mod; }
                else if (value != h.function)
                    notes.push_back("conflict: " + t.first + "." + t.second + " is set to " + value.substr(2) + " by " +
                                    value_by + " and to " + h.function.substr(2) + " by " + h.mod + "; " + value_by +
                                    "'s value is used");
                continue;
            }
            if (h.kind == "replace" && std::any_of(list.begin(), list.end(), [](const HookSpec& x) { return x.kind == "replace"; })) {
                notes.push_back("conflict: " + t.first + "." + t.second + " is replaced by two mods; " + h.mod +
                                "'s replace is left out");
                continue;
            }
            list.push_back(h);
        }
        std::pair<std::string, std::string> id{t.first, key.member};
        if (!inner.count(id)) inner_methods.push_back(id);
        inner[id].push_back({key, key.what == "const" ? value : hook_chain(t.first, t.second, list)});
    }
    for (auto& id : inner_methods) {
        size_t k = block_with(id.first);
        if (k == abcs.size()) { errors.push_back("class " + id.first + " not found in the file"); continue; }
        if (!add_inner_hooks(abcs[k], id.first, id.second, inner[id], error)) { errors.push_back(error); continue; }
        changed[k] = true;
        done++;
    }
    for (auto& t : targets) {
        InnerKey ik;
        if (parse_inner_key(t.second, ik)) continue;
        std::vector<HookSpec> list;
        std::string replacer;
        for (auto& h : hooks) {
            if (h.cls != t.first || h.method != t.second || h.kind == "add" || h.kind == "access" || h.kind == "texture") continue;
            if (!mod_used(h.mod)) continue;
            if (h.kind == "replace" && !replacer.empty()) {
                notes.push_back("conflict: " + t.first + "." + t.second + " is replaced by " + replacer + " and " +
                                h.mod + "; " + h.mod + "'s replace is left out");
                continue;
            }
            if (h.kind == "replace") replacer = h.mod;
            list.push_back(h);
        }
        size_t k = 0;
        while (k < abcs.size() && abcs[k].find_class(t.first) < 0) k++;
        if (k == abcs.size()) { errors.push_back("class " + t.first + " not found in the file"); continue; }
        std::string member = t.second;
        if (starts_with(member, "override ")) {   // a method that forwards to super, then hooked like any (16b)
            member = member.substr(9);
            if (!add_override(abcs, k, t.first, member, error)) { errors.push_back(error); continue; }
        }
        if (!add_trampoline(abcs[k], t.first, member, hook_chain(t.first, t.second, list), error)) {
            errors.push_back(error);
            continue;
        }
        changed[k] = true;
        done++;
    }
    auto block_of = [&](const std::string& cls) {
        size_t k = 0;
        while (k < abcs.size() && abcs[k].find_class(cls) < 0) k++;
        return k;
    };
    // !add: a new public method that hands its arguments to the mod's function
    std::map<std::string, std::string> added;   // class.method -> mod
    for (auto& h : hooks) {
        if (h.kind != "add" || !mod_used(h.mod)) continue;
        std::string id = h.cls + "." + h.method;
        if (added.count(id)) {
            errors.push_back(h.mod + ": !add " + id + ": " + added[id] + " adds it too");
            continue;
        }
        size_t k = block_of(h.cls);
        if (k == abcs.size()) { errors.push_back("class " + h.cls + " not found in the file"); continue; }
        HookSpec r = h;
        r.kind = "replace";
        if (!add_method(abcs[k], h.cls, h.method, hook_chain(h.cls, h.method, {r}), error)) {
            errors.push_back(h.mod + ": !add " + id + ": " + error);
            continue;
        }
        added[id] = h.mod;
        changed[k] = true;
        done++;
    }
    // uixl.Access: accessors for every class with a hook or an access entry, and their base classes in this file
    std::vector<std::string> access;
    for (auto& h : hooks) {
        if (!mod_used(h.mod)) continue;
        for (std::string c = h.cls; !c.empty();) {
            size_t k = block_of(c);
            if (k == abcs.size()) {
                if (c == h.cls && h.kind == "access") errors.push_back("class " + c + " not found in the file");
                break;
            }
            if (std::find(access.begin(), access.end(), c) == access.end()) access.push_back(c);
            int ci = abcs[k].find_class(c);
            uint32_t super = abcs[k].instances[ci].super_name;
            c = super ? abcs[k].full_name_of(super) : "";
        }
    }
    for (auto& c : access) {
        size_t k = block_of(c);
        if ((abcs[k].instances[abcs[k].find_class(c)].flags & ABC_CLASS_INTERFACE)) continue;
        if (!add_accessors(abcs[k], c, error)) { errors.push_back(error); continue; }
        changed[k] = true;
    }
    // texture: an image of a mod replaces a texture of the file (phase 15); the first in the order wins
    std::map<int, Bytes> replaced;
    std::map<std::string, std::string> tex_by;   // texture linkage -> mod
    bool code = done || !access.empty();
    for (auto& h : hooks) {
        if (h.kind != "texture") continue;
        if (plain) { errors.push_back(h.mod + ": texture " + h.method + ": the file is a plain SWF"); continue; }
        // the name: a DefineExternalImage2's export name or file name, or the texture's .dds name; each with or without
        // the {...} of the game's export, which changes with a patch
        std::string want = texture_key(h.method), linkage;
        SwfTag* image = nullptr;
        for (auto& t : w.tags) {
            if (t.code != 1009 || t.payload.size() < 11) continue;
            const Bytes& p = t.payload;
            size_t n1 = p[10];
            if (11 + n1 >= p.size()) continue;
            std::string exp((const char*)&p[11], n1), file;
            size_t n2 = p[11 + n1];
            if (12 + n1 + n2 <= p.size()) file.assign((const char*)&p[12 + n1], n2);
            if (texture_key(exp) == want || texture_key(file) == want) { image = &t; linkage = file; break; }
        }
        if (!image) linkage = h.method;
        std::vector<SwfTexture> texs = swf_textures(r);
        const SwfTexture* tex = nullptr;
        for (auto& x : texs)
            if (texture_key(x.linkage) == texture_key(linkage)) tex = &x;
        if (!tex) {
            errors.push_back(h.mod + ": texture " + h.method + ": the file has no such texture (uixl-cli textures lists them)");
            continue;
        }
        if (tex_by.count(lower(tex->linkage))) {
            notes.push_back("warning: texture " + h.method + " is replaced by " + tex_by[lower(tex->linkage)] + " and " +
                            h.mod + "; " + tex_by[lower(tex->linkage)] + "'s image is used");
            continue;
        }
        Bytes file, data;
        uint32_t iw = 0, ih = 0;
        if (!read_file(h.function, file)) { errors.push_back(h.mod + ": texture " + h.method + ": cannot read " + h.function); continue; }
        if (!image_as_dxt(file, tex->dxt5, iw, ih, data, error)) {
            errors.push_back(h.mod + ": texture " + h.method + ": " + error);
            continue;
        }
        if (iw != tex->width || ih != tex->height) {
            // a new size: the image tag says it too; an atlas (pieces cut out by DefineSubImage) has to keep its size
            uint16_t id = image ? (uint16_t)(image->payload[0] | image->payload[1] << 8) : 0;
            bool atlas = false;
            for (auto& t : w.tags)
                if (t.code == 1008 && t.payload.size() >= 4 && (t.payload[2] | t.payload[3] << 8) == id) atlas = true;
            if (!image || atlas) {
                errors.push_back(h.mod + ": texture " + h.method + ": the image is " + std::to_string(iw) + " x " +
                                 std::to_string(ih) + ", the texture " + std::to_string(tex->width) + " x " +
                                 std::to_string(tex->height) + (atlas ? " and an atlas" : "") + "; keep its size");
                continue;
            }
            image->payload[6] = iw & 0xFF; image->payload[7] = (iw >> 8) & 0xFF;
            image->payload[8] = ih & 0xFF; image->payload[9] = (ih >> 8) & 0xFF;
        }
        replaced[tex->chunk] = texture_chunk(r, *tex, iw, ih, data);
        tex_by[lower(tex->linkage)] = h.mod;
        done++;
    }
    if (!done && access.empty()) {
        if (errors.empty()) errors.push_back("nothing to hook");   // otherwise the errors above say why
        return false;
    }

    // write: the changed game blocks, then right after the last of them the runtime and the mods' blocks
    for (size_t k = 0; k < abcs.size(); k++) {
        if (!changed[k]) continue;
        std::string why;
        if (!abcs[k].check(why)) { errors.push_back("internal: the hooked ABC is not valid: " + why); return false; }
        heads[k].abc = abcs[k].write();
        if (w.tags[tags[k]].code == SWF_DO_ABC1) {
            w.tags[tags[k]].payload = heads[k].abc;
        } else {
            w.tags[tags[k]] = swf_doabc_tag(heads[k]);
            w.tags[tags[k]].long_header = true;
        }
    }
    std::vector<SwfTag> ours;
    ours.push_back(swf_doabc_tag(DoAbc{1, "uixl", runtime_abc()}));
    for (auto* m : used) ours.push_back(swf_doabc_tag(DoAbc{1, m->mod, m->abc}));
    // the mods' graphics (phase 14): new ids above the file's, then one SymbolClass and ExportAssets for all mods
    uint32_t next = 1;
    std::set<std::string> export_names;
    swf_walk(w.tags, [&](SwfTag& t, int) {
        int id = t.code == 87 && t.payload.size() >= 2 ? (t.payload[0] | t.payload[1] << 8) : swf_character_id(t);
        if (id >= 0 && (uint32_t)id + 1 > next) next = (uint32_t)id + 1;
        if (t.code == SWF_EXPORT_ASSETS)
            for (auto& e : swf_symbols(t)) export_names.insert(e.second);
    });
    std::vector<std::pair<uint16_t, std::string>> classes, exports;
    for (auto* m : used) {
        if (m->graphics.empty()) continue;
        std::vector<SwfTag> g = m->graphics;
        std::vector<std::pair<uint16_t, std::string>> c, e;
        if (!remap_graphics(g, next, c, e, error)) { errors.push_back(m->mod + ": its graphics: " + error); continue; }
        bool ok = true;
        for (auto& x : e)
            if (!export_names.insert(x.second).second) {
                errors.push_back(m->mod + ": its graphics: the export name " + x.second + " is in the file already");
                ok = false;
            }
        if (!ok) continue;
        // a symbol's timeline plays at the file's frame rate, not the mod's (Smooth UI raises it to 60 fps and more)
        bool timeline = std::any_of(g.begin(), g.end(), [](const SwfTag& t) { return t.is_sprite && t.sprite_frames > 1; });
        if (timeline && m->fps > 0 && w.fps > 0 && std::abs(m->fps - w.fps) > 0.5) {
            char b[200];
            std::snprintf(b, sizeof b, "warning: %s: its symbols' timelines are made at %g fps, the file plays at %g "
                          "fps, so they run %.2g times as fast", m->mod.c_str(), m->fps, w.fps, w.fps / m->fps);
            notes.push_back(b);
        }
        ours.insert(ours.end(), g.begin(), g.end());
        classes.insert(classes.end(), c.begin(), c.end());
        exports.insert(exports.end(), e.begin(), e.end());
    }
    if (!exports.empty()) ours.push_back(swf_symbol_tag(SWF_EXPORT_ASSETS, exports));
    if (!classes.empty()) ours.push_back(swf_symbol_tag(SWF_SYMBOL_CLASS, classes));
    if (code) w.tags.insert(w.tags.begin() + tags.back() + 1, ours.begin(), ours.end());   // not for textures alone
    s.body = swf_write(w);
    out = plain ? swf_pack(s, s.sig) : r.with_swf(swf_pack(s, s.sig), replaced);
    return true;
}

}  // namespace uixl
