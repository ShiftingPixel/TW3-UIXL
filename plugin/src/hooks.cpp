// Hooks into a UI file: trampolines in the game's ABC, the runtime and the mods' code as
// DoABC tags of their own.
//
// Trampoline for method M of class C:
//   1. the trait M is renamed uixl$orig$<C>$M, in a private namespace of its own, without Override and with disp_id 0;
//      its body stays byte for byte. The class is in the name because the namespace alone may not keep it apart from
//      M's original in a base or derived class: a player that compares the names of private namespaces would call the
//      derived one for both, and its super call would never end
//   2. a new method with M's signature goes in under the old name, with the old trait's attributes:
//        getlocal0; pushscope
//        getlex uixl.Hooks; pushstring <chain>; getlocal0
//        getlocal0; getproperty uixl$orig$<C>$M      (the bound original)
//        getlocal1 .. getlocalN; newarray N          (with ...rest: .concat(rest))
//        callproperty call, 4
//        returnvoid after pop | coerce <type>; returnvalue
//      A chain with only !before and !after and no ...rest: the arguments as one array, Hooks.before(chain, this,
//      array), this.uixl$orig$<C>$M(args...) called directly (no bound original), Hooks.after(chain, this, array).
// No existing bytecode is decoded or changed.
#include "uixl.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace uixl {

// ----- emitting code -----

void emit_u30(Bytes& code, uint32_t v) {
    for (; v > 0x7F; v >>= 7) code.push_back((uint8_t)(v & 0x7F) | 0x80);
    code.push_back((uint8_t)v);
}

void emit_getlocal(Bytes& code, uint32_t n) {
    if (n < 4) { code.push_back((uint8_t)(OP_GETLOCAL0 + n)); return; }
    code.push_back(OP_GETLOCAL);
    emit_u30(code, n);
}

void emit_setlocal(Bytes& code, uint32_t n) {
    if (n < 4) { code.push_back((uint8_t)(OP_SETLOCAL0 + n)); return; }
    code.push_back(OP_SETLOCAL);
    emit_u30(code, n);
}

void emit_hooks(Abc& a, Bytes& code, const std::string& chain) {
    code.push_back(OP_GETLEX);
    emit_u30(code, a.qname(a.ns(ABC_PACKAGE_NS, "uixl"), "Hooks"));
    code.push_back(OP_PUSHSTRING);
    emit_u30(code, a.string(chain));
    code.push_back(OP_GETLOCAL0);
}

void emit_call(Abc& a, Bytes& code, uint8_t op, const char* function, uint32_t args) {
    code.push_back(op);
    emit_u30(code, a.qname(a.ns(ABC_PACKAGE_NS, ""), function));
    emit_u30(code, args);
}

namespace {

// the n arguments of the method as one array, with ...rest: .concat(rest)
void emit_arguments(Abc& a, Bytes& code, uint32_t n, bool rest) {
    for (uint32_t i = 1; i <= n; i++) emit_getlocal(code, i);
    code.push_back(OP_NEWARRAY);
    emit_u30(code, n);
    if (!rest) return;
    emit_getlocal(code, n + 1);
    emit_call(a, code, OP_CALLPROPERTY, "concat", 1);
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

void add_public_method(Abc& a, int cls, const std::string& name, uint32_t method) {
    AbcTrait t;
    t.name = a.qname(a.ns(ABC_PACKAGE_NS, ""), name);
    t.kind = ABC_METHOD;
    t.index = method;
    a.instances[cls].traits.push_back(t);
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
    Bytes c;
    emit_hooks(a, c, chain);
    emit_arguments(a, c, n, rest);
    emit_call(a, c, OP_CALLPROPVOID, "after", 3);
    if (!abc_insert_before(*body, OP_RETURNVOID, c, error)) { error = "the constructor's code: " + error; return false; }
    body->max_stack = std::max<uint32_t>(body->max_stack, 3 + std::max<uint32_t>(n, 1) + (rest ? 1 : 0));
    return true;
}

}  // namespace

std::string accessor_key(const std::string& cls) {
    std::string k = cls;
    for (auto& ch : k) if (ch == '.' || ch == ':') ch = '_';
    return k;
}

bool add_trampoline(Abc& a, const std::string& cls, const std::string& method, const std::string& chain,
                    std::string& error) {
    int k = a.find_class(cls);
    if (k < 0) { error = "class " + cls + " not found"; return false; }
    if (method == "constructor") return add_constructor_hook(a, k, chain, error);
    const MemberKey key = parse_member_key(method);
    std::vector<AbcTrait>& traits = key.is_static ? a.classes[k].traits : a.instances[k].traits;
    AbcTrait* t = a.find_trait(traits, key.name, key.kind);
    if (!t) {
        const std::string kind = key.kind == ABC_GETTER ? "getter" : key.kind == ABC_SETTER ? "setter" : "method";
        if (a.find_trait(traits, key.name)) error = cls + "." + key.name + " is not a " + kind;
        else error = cls + " has no " + (key.is_static ? "static " : "") + kind + " " + key.name;
        return false;
    }
    if (starts_with(a.name_of(t->name), "uixl$")) { error = "already hooked"; return false; }
    AbcBody* body = a.body_of(t->index);
    if (!body) { error = cls + "." + method + " has no body (native or interface)"; return false; }
    const AbcMethod sig = a.methods[t->index];
    const uint32_t init_scope = body->init_scope;
    AbcTrait hooked = *t;   // the new method under the old name
    hooked.attrs &= ABC_ATTR_FINAL | ABC_ATTR_OVERRIDE;
    hooked.metadata.clear();

    const char* tag = key.kind == ABC_GETTER ? "get$" : key.kind == ABC_SETTER ? "set$" : key.is_static ? "static$" : "";
    const uint32_t orig = a.qname(a.ns(ABC_PRIVATE_NS, "uixl"), "uixl$orig$" + accessor_key(cls) + "$" + tag + key.name);
    t->name = orig;
    t->kind = ABC_METHOD;   // a getter's or setter's body as a plain method: the trampoline takes it as a function
    t->attrs &= ~(ABC_ATTR_OVERRIDE | ABC_ATTR_FINAL);
    t->slot_id = 0;

    const uint32_t n = (uint32_t)sig.params.size();
    const bool rest = sig.flags & ABC_NEED_REST;
    const bool is_void = sig.ret && a.full_name_of(sig.ret) == "void";
    // only !before and !after (no wrap, no replace) and a fixed number of arguments: the trampoline calls the original
    // itself, between Hooks.before and Hooks.after, with one array of the arguments for both; no bound original
    const bool direct = !rest && chain.find(";w|") == std::string::npos && chain.find(";r|") == std::string::npos;
    Bytes c{OP_GETLOCAL0, OP_PUSHSCOPE};
    uint32_t locals = n + 1 + (rest ? 1 : 0);
    if (direct) {
        const uint32_t arr = n + 1, res = n + 2;
        locals = n + 3;
        auto hooks_call = [&](const char* fn) {
            emit_hooks(a, c, chain);
            emit_getlocal(c, arr);
            emit_call(a, c, OP_CALLPROPVOID, fn, 3);
        };
        emit_arguments(a, c, n, false);
        emit_setlocal(c, arr);
        if (chain.find(";b|") != std::string::npos) hooks_call("before");
        for (uint32_t i = 0; i <= n; i++) emit_getlocal(c, i);
        c.push_back(is_void ? OP_CALLPROPVOID : OP_CALLPROPERTY);
        emit_u30(c, orig);
        emit_u30(c, n);
        if (!is_void) emit_setlocal(c, res);
        if (chain.find(";a|") != std::string::npos) hooks_call("after");
        if (!is_void) emit_getlocal(c, res);
    } else {
        emit_hooks(a, c, chain);
        c.push_back(OP_GETLOCAL0);
        c.push_back(OP_GETPROPERTY);
        emit_u30(c, orig);
        emit_arguments(a, c, n, rest);
        emit_call(a, c, OP_CALLPROPERTY, "call", 4);
        if (is_void) c.push_back(OP_POP);
    }
    if (is_void) {
        c.push_back(OP_RETURNVOID);
    } else {
        if (sig.ret) { c.push_back(OP_COERCE); emit_u30(c, sig.ret); }
        c.push_back(OP_RETURNVALUE);
    }
    // stack: Hooks, chain, this, original, then args (or the array and rest)
    const uint32_t max_stack = 4 + std::max<uint32_t>(n, 1) + (rest ? 1 : 0);
    hooked.index = new_method(a, sig, sig.flags & (ABC_NEED_REST | ABC_HAS_OPTIONAL), std::move(c), max_stack, locals, init_scope);
    traits.push_back(hooked);
    return true;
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
    const uint32_t scope = a.method_scope(k);
    AbcMethod sig;
    sig.params = {0};
    Bytes get{OP_GETLOCAL0, OP_PUSHSCOPE, OP_GETLOCAL0, OP_GETLOCAL0 + 1, OP_GETPROPERTY};
    emit_u30(get, mnl);
    get.push_back(OP_RETURNVALUE);
    uint32_t getter = new_method(a, sig, 0, get, 2, 2, scope);
    sig.params = {0, 0};
    sig.ret = a.qname(pub, "void");
    Bytes set{OP_GETLOCAL0, OP_PUSHSCOPE, OP_GETLOCAL0, OP_GETLOCAL0 + 1, OP_GETLOCAL0 + 2, OP_SETPROPERTY};
    emit_u30(set, mnl);
    set.push_back(OP_RETURNVOID);
    uint32_t setter = new_method(a, sig, 0, set, 3, 3, scope);
    add_public_method(a, k, "uixl$get$" + key, getter);
    add_public_method(a, k, "uixl$set$" + key, setter);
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
    // public function <method>(...rest):* { return uixl.Hooks.added(chain, this, rest); }
    Bytes c{OP_GETLOCAL0, OP_PUSHSCOPE};
    emit_hooks(a, c, chain);
    emit_getlocal(c, 1);
    emit_call(a, c, OP_CALLPROPERTY, "added", 3);
    c.push_back(OP_RETURNVALUE);
    add_public_method(a, k, method, new_method(a, AbcMethod(), ABC_NEED_REST, std::move(c), 4, 2, a.method_scope(k)));
    return true;
}

// ----- the file -----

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
    if (g_hook_debug) chain += ";d";   // the runtime reports every call of this chain (UIXL.ini debug=1)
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
        if (mod == "UIXL") return true;   // its own hook (build.cpp): the function is in the runtime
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
            notes.push_back("warning: " + t.first + "." + m + " is called many times per frame. Keep the hook minimal");
    }
    // fingerprints of the hooked methods as the base file has them (signature and code): build.cpp compares them with
    // the last build's and warns when one changed (a game update, another mod's new base)
    for (auto& t : targets) {
        InnerKey ik;
        std::string none;   // a member that is not there is reported below
        ClassAt at = class_in(abcs, t.first);
        int m = at.abc ? member_method(*at.abc, at.cls, parse_inner_key(t.second, ik) ? ik.member : t.second, none) : -1;
        if (m < 0) continue;
        char hex[17];
        std::snprintf(hex, sizeof hex, "%016llx", (unsigned long long)abc_method_hash(*at.abc, (uint32_t)m));
        notes.push_back("fingerprint: " + t.first + "." + t.second + " " + hex);
    }
    std::vector<bool> changed(abcs.size(), false);
    int done = 0;
    auto block_with = [&](const std::string& cls) {
        size_t k = 0;
        while (k < abcs.size() && abcs[k].find_class(cls) < 0) k++;
        return k;
    };
    // hooks inside a method first: their places are found in the method as it is, before a trampoline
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
                notes.push_back("conflict: " + t.first + "." + t.second + " is replaced by two mods. " + h.mod +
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
        size_t k = block_with(t.first);
        if (k == abcs.size()) { errors.push_back("class " + t.first + " not found in the file"); continue; }
        std::string member = t.second;
        if (starts_with(member, "override ")) {   // a method that forwards to super, then hooked like any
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
    // !add: a new public method that hands its arguments to the mod's function
    std::map<std::string, std::string> added;   // class.method -> mod
    for (auto& h : hooks) {
        if (h.kind != "add" || !mod_used(h.mod)) continue;
        std::string id = h.cls + "." + h.method;
        if (added.count(id)) {
            errors.push_back(h.mod + ": !add " + id + ": " + added[id] + " adds it too");
            continue;
        }
        size_t k = block_with(h.cls);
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
            size_t k = block_with(c);
            if (k == abcs.size()) {
                if (c == h.cls && h.kind == "access") errors.push_back("class " + c + " not found in the file");
                break;
            }
            if (std::find(access.begin(), access.end(), c) == access.end()) access.push_back(c);
            c = abcs[k].super_of(abcs[k].find_class(c));
        }
    }
    for (auto& c : access) {
        size_t k = block_with(c);
        if ((abcs[k].instances[abcs[k].find_class(c)].flags & ABC_CLASS_INTERFACE)) continue;
        if (!add_accessors(abcs[k], c, error)) { errors.push_back(error); continue; }
        changed[k] = true;
    }
    // texture: an image of a mod replaces a texture of the file; the first in the order wins
    std::map<int, Bytes> replaced;
    std::map<std::string, std::string> tex_by;   // texture linkage -> mod
    const std::vector<SwfTexture> textures = plain ? std::vector<SwfTexture>() : swf_textures(r);
    bool code = done || !access.empty();
    for (auto& h : hooks) {
        if (h.kind != "texture") continue;
        if (plain) { errors.push_back(h.mod + ": texture " + h.method + ": the file is a plain SWF"); continue; }
        // the name: a DefineExternalImage2's export name or file name, or the texture's .dds name; each with or without
        // the {...} of the game's export, which changes with a patch
        std::string want = texture_key(h.method), linkage;
        SwfTag* image = nullptr;
        ExternalImage ext;
        for (auto& t : w.tags)
            if (swf_external_image(t, ext) && (texture_key(ext.export_name) == want || texture_key(ext.file) == want)) {
                image = &t;
                break;
            }
        linkage = texture_key(image ? ext.file : h.method);
        const SwfTexture* tex = nullptr;
        for (auto& x : textures)
            if (texture_key(x.linkage) == linkage) tex = &x;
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
            bool atlas = false;
            for (auto& t : w.tags)
                if (t.code == SWF_DEFINE_SUB_IMAGE && t.payload.size() >= 4 && (t.payload[2] | t.payload[3] << 8) == ext.id) atlas = true;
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
    // each block has a name of its own, also those of one mod (several .swf in $code): the game does not load a
    // second block of the same name
    std::set<std::string> names = {"uixl"};
    for (auto& h : heads) names.insert(h.name);
    for (auto* m : used) {
        std::string name = m->mod;
        for (int n = 2; !names.insert(name).second; n++) name = m->mod + " " + std::to_string(n);
        ours.push_back(swf_doabc_tag(DoAbc{1, name, m->abc}));
    }
    // the mods' graphics: new ids above the file's, then one SymbolClass and ExportAssets for all mods
    uint32_t next = 1;
    std::set<std::string> export_names;
    swf_walk(w.tags, [&](SwfTag& t, int) {
        int id = swf_character_id(t);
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
