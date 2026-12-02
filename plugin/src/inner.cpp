// Hooks inside a method and !override (plan phase 16b).
//
// Keys inside a method: "<member> call <name>[#n]", "<member> const <value>[#n]", "<member> read <name>[#n]",
// "<member> write <name>[#n]"; <member> as everywhere ("name", "get name", "set name", "static name",
// "constructor"); #n picks the n-th place (from 1), without it every place is hooked. Each place is replaced by:
//
//   call   (callproperty, callpropvoid, callproplex with a fixed name; stack: receiver, args)
//            newarray N; setlocal r1; setlocal r0
//            getlex uixl.Hooks; pushstring <chain>; getlocal0; getlocal r0; getlocal r0; getproperty <name>; getlocal r1
//            callproperty site, 5                    (callpropvoid: then pop)
//   read   (getproperty with a fixed name; stack: object)
//            dup; setlocal r0; getproperty <name>; setlocal r1
//            getlex uixl.Hooks; pushstring <chain>; getlocal0; getlocal r0; getlocal r1; callproperty filter, 4
//          (getlex <name>: the same with null as the object)
//   write  (setproperty with a fixed name; stack: object, value)
//            setlocal r1; dup; setlocal r0
//            getlex uixl.Hooks; pushstring <chain>; getlocal0; getlocal r0; getlocal r1; callproperty filter, 4
//            setproperty <name>
//   const  (pushbyte, pushshort, pushint, pushuint, pushdouble, pushstring, pushtrue, pushfalse)
//            the new value: pushint, pushdouble, pushstring, pushtrue or pushfalse (no runtime involved)
// r0, r1 are two new registers of the method. The places are found in the method as it is before UIXL changes it.
//
// !override <name> in a class that inherits name: a new method forwards to super (callsuper), with the inherited
// signature; it then gets a trampoline like any method (hooks.cpp).
#include "uixl.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace uixl {

namespace {

const uint8_t OP_CALLPROPERTY = 0x46, OP_CALLPROPVOID = 0x4F, OP_CALLPROPLEX = 0x4C, OP_GETPROPERTY = 0x66,
              OP_SETPROPERTY = 0x61, OP_GETLEX = 0x60, OP_PUSHBYTE = 0x24, OP_PUSHSHORT = 0x25, OP_PUSHINT = 0x2D,
              OP_PUSHUINT = 0x2E, OP_PUSHDOUBLE = 0x2F, OP_PUSHSTRING = 0x2C, OP_PUSHTRUE = 0x26, OP_PUSHFALSE = 0x27,
              OP_NEWARRAY = 0x56, OP_DUP = 0x2A, OP_POP = 0x29, OP_PUSHNULL = 0x20, OP_GETLOCAL0 = 0xD0,
              OP_PUSHSCOPE = 0x30, OP_CALLSUPER = 0x45, OP_CALLSUPERVOID = 0x4E, OP_RETURNVALUE = 0x48,
              OP_RETURNVOID = 0x47;

void u30(Bytes& b, uint32_t v) {
    do {
        uint8_t x = v & 0x7F;
        v >>= 7;
        b.push_back(v ? (x | 0x80) : x);
    } while (v);
}

void getlocal(Bytes& b, uint32_t n) {
    if (n < 4) b.push_back((uint8_t)(0xD0 + n));
    else { b.push_back(0x62); u30(b, n); }
}

void setlocal(Bytes& b, uint32_t n) {
    if (n < 4) b.push_back((uint8_t)(0xD4 + n));
    else { b.push_back(0x63); u30(b, n); }
}

// the name of a multiname with a fixed name (QName, Multiname), "" otherwise (runtime names)
std::string fixed_name(const Abc& a, uint32_t mn) {
    if (!mn || mn >= a.multinames.size()) return "";
    const AbcMultiname& m = a.multinames[mn];
    if (m.kind != ABC_QNAME && m.kind != ABC_QNAME_A && m.kind != ABC_MULTINAME && m.kind != ABC_MULTINAME_A) return "";
    return m.name < a.strings.size() ? a.strings[m.name] : "";
}

bool is_call(uint8_t op) { return op == OP_CALLPROPERTY || op == OP_CALLPROPVOID || op == OP_CALLPROPLEX; }
bool is_read(uint8_t op) { return op == OP_GETPROPERTY || op == OP_GETLEX; }
bool is_push(uint8_t op) {
    return op == OP_PUSHBYTE || op == OP_PUSHSHORT || op == OP_PUSHINT || op == OP_PUSHUINT || op == OP_PUSHDOUBLE ||
           op == OP_PUSHSTRING || op == OP_PUSHTRUE || op == OP_PUSHFALSE;
}

// a constant as text with its type: "n:30", "s:abc", "b:true"; "" if the instruction pushes no constant
std::string pushed(const Abc& a, const AbcInstr& x) {
    switch (x.op) {
        case OP_PUSHBYTE: return "n:" + fmt_double((double)(int8_t)(uint8_t)x.args[0]);
        case OP_PUSHSHORT: return "n:" + fmt_double((double)(int16_t)(uint16_t)x.args[0]);
        case OP_PUSHINT: return x.args[0] < (int64_t)a.ints.size() ? "n:" + fmt_double(a.ints[x.args[0]]) : "";
        case OP_PUSHUINT: return x.args[0] < (int64_t)a.uints.size() ? "n:" + fmt_double(a.uints[x.args[0]]) : "";
        case OP_PUSHDOUBLE: return x.args[0] < (int64_t)a.doubles.size() ? "n:" + fmt_double(a.doubles[x.args[0]]) : "";
        case OP_PUSHSTRING: return x.args[0] < (int64_t)a.strings.size() ? "s:" + a.strings[x.args[0]] : "";
        case OP_PUSHTRUE: return "b:true";
        case OP_PUSHFALSE: return "b:false";
        default: return "";
    }
}

}  // namespace

// ------------------------------------------------------------------------------------------ keys ----

bool member_key_ok(const std::string& key) {
    if (key.empty()) return false;
    if (key == "constructor") return true;
    for (const char* p : {"get ", "set ", "static ", "override "})
        if (starts_with(key, p)) return key.size() > strlen(p) && key.find(' ', strlen(p)) == std::string::npos;
    return key.find(' ') == std::string::npos;
}

// "30" -> "n:30", "\"abc\"" or "'abc'" -> "s:abc", "true" -> "b:true"; "" if it is none of them
std::string const_literal(const std::string& text) {
    std::string t = trim(text);
    if (t.size() >= 2 && (t[0] == '"' || t[0] == '\'') && t.back() == t[0]) return "s:" + t.substr(1, t.size() - 2);
    if (t == "true" || t == "false") return "b:" + t;
    if (t.empty()) return "";
    char* end = nullptr;
    double d = std::strtod(t.c_str(), &end);
    if (end && *end == 0 && std::isfinite(d)) return "n:" + fmt_double(d);
    return "";
}

bool parse_inner_key(const std::string& key, InnerKey& out) {
    size_t best = std::string::npos;
    std::string what;
    for (const char* w : {"call", "const", "read", "write"}) {
        size_t p = key.find(std::string(" ") + w + " ");
        if (p != std::string::npos && p < best) { best = p; what = w; }
    }
    if (best == std::string::npos) return false;
    out = InnerKey();
    out.member = key.substr(0, best);
    out.what = what;
    out.target = trim(key.substr(best + what.size() + 2));
    // #n at the end (after a quoted text: after its closing quote)
    size_t hash = out.target.rfind('#');
    if (hash != std::string::npos && hash + 1 < out.target.size() &&
        out.target.find_first_not_of("0123456789", hash + 1) == std::string::npos &&
        !(what == "const" && !out.target.empty() && (out.target[0] == '"' || out.target[0] == '\'') &&
          out.target.find(out.target[0], 1) > hash)) {
        out.nth = std::atoi(out.target.c_str() + hash + 1);
        out.target = trim(out.target.substr(0, hash));
    }
    return true;
}

// ------------------------------------------------------------------------------------- places ----

int member_method(Abc& a, int k, const std::string& member, std::string& error) {
    if (member == "constructor") return (int)a.instances[k].iinit;
    int kind = ABC_METHOD;
    std::string name = member;
    bool is_static = false;
    if (starts_with(member, "get ")) { kind = ABC_GETTER; name = member.substr(4); }
    else if (starts_with(member, "set ")) { kind = ABC_SETTER; name = member.substr(4); }
    else if (starts_with(member, "static ")) { is_static = true; name = member.substr(7); }
    else if (starts_with(member, "override ")) { error = "inside an !override: hook the method where it is defined"; return -1; }
    AbcTrait* t = a.find_trait(is_static ? a.classes[k].traits : a.instances[k].traits, name, kind);
    if (!t) { error = "no such member " + member; return -1; }
    return (int)t->index;
}

bool inner_places(const Abc& a, const AbcBody& body, const InnerKey& key, std::vector<size_t>& places,
                  std::vector<std::string>& seen, std::string& error) {
    std::vector<AbcInstr> ins;
    if (!abc_decode(body.code, ins, error)) { error = "its code cannot be read: " + error; return false; }
    std::string want = key.what == "const" ? const_literal(key.target) : key.target;
    if (want.empty()) { error = "'" + key.target + "' is no constant (a number, true, false or a quoted text)"; return false; }
    std::vector<size_t> all;
    std::set<std::string> names;
    for (size_t i = 0; i < ins.size(); i++) {
        const AbcInstr& x = ins[i];
        std::string got;
        if (key.what == "call" && is_call(x.op)) got = fixed_name(a, (uint32_t)x.args[0]);
        else if (key.what == "read" && is_read(x.op)) got = fixed_name(a, (uint32_t)x.args[0]);
        else if (key.what == "write" && x.op == OP_SETPROPERTY) got = fixed_name(a, (uint32_t)x.args[0]);
        else if (key.what == "const" && is_push(x.op)) got = pushed(a, x);
        if (got.empty()) continue;
        names.insert(key.what == "const" ? got.substr(2) : got);
        if (got == want) all.push_back(i);
    }
    seen.assign(names.begin(), names.end());
    if (all.empty()) { error = "no " + key.what + " " + key.target + " in it"; return false; }
    if (key.nth > 0) {
        if ((size_t)key.nth > all.size()) {
            error = key.what + " " + key.target + " is there " + std::to_string(all.size()) + " time(s), not " + std::to_string(key.nth);
            return false;
        }
        places = {all[key.nth - 1]};
    } else {
        places = all;
    }
    return true;
}

// ------------------------------------------------------------------------------------ rewrite ----

bool add_inner_hooks(Abc& a, const std::string& cls, const std::string& member,
                     const std::vector<std::pair<InnerKey, std::string>>& keys, std::string& error) {
    int k = a.find_class(cls);
    if (k < 0) { error = "class " + cls + " not found"; return false; }
    int m = member_method(a, k, member, error);
    if (m < 0) return false;
    AbcBody* body = a.body_of((uint32_t)m);
    if (!body) { error = cls + "." + member + " has no body"; return false; }
    std::vector<AbcInstr> ins;
    if (!abc_decode(body->code, ins, error)) return false;
    uint32_t r0 = body->locals, r1 = body->locals + 1;
    uint32_t hooks = a.qname(a.ns(ABC_PACKAGE_NS, "uixl"), "Hooks");
    std::map<size_t, Bytes> edits;
    std::map<size_t, std::string> by;   // place -> key, for two keys on one place
    for (auto& kp : keys) {
        const InnerKey& key = kp.first;
        const std::string& payload = kp.second;
        std::vector<size_t> places;
        std::vector<std::string> seen;
        if (!inner_places(a, *body, key, places, seen, error)) { error = cls + "." + member + ": " + error; return false; }
        for (size_t p : places) {
            std::string id = key.what + " " + key.target;
            if (by.count(p)) { error = cls + "." + member + ": " + id + " and " + by[p] + " are the same place"; return false; }
            by[p] = id;
            const AbcInstr& x = ins[p];
            Bytes c;
            if (key.what == "const") {
                char type = payload[0];
                std::string v = payload.substr(2);
                if (type == 's') { c.push_back(OP_PUSHSTRING); u30(c, a.string(v)); }
                else if (type == 'b') c.push_back(v == "true" ? OP_PUSHTRUE : OP_PUSHFALSE);
                else {
                    double d = std::strtod(v.c_str(), nullptr);
                    if (d == std::floor(d) && d >= -2147483648.0 && d <= 2147483647.0) {
                        int32_t iv = (int32_t)d;
                        auto it = std::find(a.ints.begin(), a.ints.end(), iv);
                        uint32_t idx = (uint32_t)(it - a.ints.begin());
                        if (it == a.ints.end() || idx == 0) { a.ints.push_back(iv); idx = (uint32_t)a.ints.size() - 1; }
                        c.push_back(OP_PUSHINT);
                        u30(c, idx);
                    } else {
                        uint32_t idx = 0;
                        for (size_t q = 1; q < a.doubles.size(); q++)
                            if (a.doubles[q] == d) { idx = (uint32_t)q; break; }
                        if (!idx) { a.doubles.push_back(d); idx = (uint32_t)a.doubles.size() - 1; }
                        c.push_back(OP_PUSHDOUBLE);
                        u30(c, idx);
                    }
                }
                edits[p] = c;
                continue;
            }
            uint32_t mn = (uint32_t)x.args[0];
            auto head = [&](Bytes& b) {
                b.push_back(OP_GETLEX);
                u30(b, hooks);
                b.push_back(OP_PUSHSTRING);
                u30(b, a.string(payload));
                b.push_back(OP_GETLOCAL0);
            };
            if (key.what == "call") {
                c.push_back(OP_NEWARRAY);
                u30(c, (uint32_t)x.args[1]);
                setlocal(c, r1);
                setlocal(c, r0);
                head(c);
                getlocal(c, r0);
                getlocal(c, r0);
                c.push_back(OP_GETPROPERTY);
                u30(c, mn);
                getlocal(c, r1);
                c.push_back(OP_CALLPROPERTY);
                u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "site"));
                u30(c, 5);
                if (x.op == OP_CALLPROPVOID) c.push_back(OP_POP);
            } else if (key.what == "read") {
                if (x.op == OP_GETLEX) {
                    c.push_back(OP_GETLEX);
                    u30(c, mn);
                    setlocal(c, r1);
                    head(c);
                    c.push_back(OP_PUSHNULL);
                } else {
                    c.push_back(OP_DUP);
                    setlocal(c, r0);
                    c.push_back(OP_GETPROPERTY);
                    u30(c, mn);
                    setlocal(c, r1);
                    head(c);
                    getlocal(c, r0);
                }
                getlocal(c, r1);
                c.push_back(OP_CALLPROPERTY);
                u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "filter"));
                u30(c, 4);
            } else {   // write
                setlocal(c, r1);
                c.push_back(OP_DUP);
                setlocal(c, r0);
                head(c);
                getlocal(c, r0);
                getlocal(c, r1);
                c.push_back(OP_CALLPROPERTY);
                u30(c, a.qname(a.ns(ABC_PACKAGE_NS, ""), "filter"));
                u30(c, 4);
                c.push_back(OP_SETPROPERTY);
                u30(c, mn);
            }
            edits[p] = c;
        }
    }
    if (!abc_rewrite(*body, edits, error)) { error = cls + "." + member + ": " + error; return false; }
    body->locals += 2;
    body->max_stack += 6;
    return true;
}

// ----------------------------------------------------------------------------------- override ----

namespace {

uint32_t import_ns(Abc& to, const Abc& from, uint32_t n) {
    if (!n || n >= from.namespaces.size()) return 0;
    const AbcNamespace& s = from.namespaces[n];
    return to.ns(s.kind, s.name < from.strings.size() ? from.strings[s.name] : "");
}

uint32_t import_mn(Abc& to, const Abc& from, uint32_t m) {
    if (!m || m >= from.multinames.size()) return 0;
    const AbcMultiname& x = from.multinames[m];
    AbcMultiname y;
    y.kind = x.kind;
    auto str = [&](uint32_t s) { return s && s < from.strings.size() ? to.string(from.strings[s]) : 0; };
    auto set = [&](uint32_t s) {
        std::vector<uint32_t> v;
        if (s < from.ns_sets.size())
            for (uint32_t n : from.ns_sets[s]) v.push_back(import_ns(to, from, n));
        return to.ns_set(v);
    };
    switch (x.kind) {
        case ABC_QNAME: case ABC_QNAME_A: y.ns = import_ns(to, from, x.ns); y.name = str(x.name); break;
        case ABC_RTQNAME: case ABC_RTQNAME_A: y.name = str(x.name); break;
        case ABC_MULTINAME: case ABC_MULTINAME_A: y.name = str(x.name); y.ns_set = set(x.ns_set); break;
        case ABC_MULTINAME_L: case ABC_MULTINAME_LA: y.ns_set = set(x.ns_set); break;
        case ABC_TYPENAME:
            y.base = import_mn(to, from, x.base);
            for (uint32_t p : x.params) y.params.push_back(import_mn(to, from, p));
            break;
        default: break;
    }
    return to.multiname(y);
}

// a default value (optional parameter) into another block
std::pair<uint32_t, uint8_t> import_value(Abc& to, const Abc& from, std::pair<uint32_t, uint8_t> v) {
    uint32_t i = v.first;
    switch (v.second) {
        case 0x03:
            if (i < from.ints.size()) { to.ints.push_back(from.ints[i]); return {(uint32_t)to.ints.size() - 1, v.second}; }
            break;
        case 0x04:
            if (i < from.uints.size()) { to.uints.push_back(from.uints[i]); return {(uint32_t)to.uints.size() - 1, v.second}; }
            break;
        case 0x06:
            if (i < from.doubles.size()) { to.doubles.push_back(from.doubles[i]); return {(uint32_t)to.doubles.size() - 1, v.second}; }
            break;
        case 0x01: return {i < from.strings.size() ? to.string(from.strings[i]) : 0, v.second};
        case 0x08: case 0x16: case 0x17: case 0x18: case 0x19: case 0x1A: case 0x05:
            return {import_ns(to, from, i), v.second};
        default: break;
    }
    return v;   // true, false, null, undefined: the kind says it all
}

}  // namespace

bool add_override(std::vector<Abc>& abcs, size_t block, const std::string& cls, const std::string& name,
                  std::string& error) {
    Abc& a = abcs[block];
    int k = a.find_class(cls);
    if (k < 0) { error = "class " + cls + " not found"; return false; }
    for (auto& t : a.instances[k].traits)
        if (a.name_of(t.name) == name) {
            error = cls + " defines " + name + " itself: hook it with the key '" + name + "', not 'override " + name + "'";
            return false;
        }
    // the nearest base class in the file that has the method, and the first one that declared it (for super)
    const Abc* found_abc = nullptr;
    const AbcTrait* found = nullptr;
    const Abc* decl_abc = nullptr;
    const AbcTrait* decl = nullptr;
    std::string base = a.instances[k].super_name ? a.full_name_of(a.instances[k].super_name) : "";
    for (int depth = 0; !base.empty() && depth < 64; depth++) {
        const Abc* ba = nullptr;
        int bk = -1;
        for (auto& x : abcs)
            if ((bk = x.find_class(base)) >= 0) { ba = &x; break; }
        if (!ba) break;
        for (auto& t : ba->instances[bk].traits)
            if (ba->name_of(t.name) == name && ba->multinames[t.name].kind == ABC_QNAME) {
                if (!found) { found = &t; found_abc = ba; }
                decl = &t;
                decl_abc = ba;
            }
        base = ba->instances[bk].super_name ? ba->full_name_of(ba->instances[bk].super_name) : "";
    }
    if (!found) { error = "no base class of " + cls + " in this file has a method " + name; return false; }
    if (found->kind != ABC_METHOD) { error = name + " is not a method in the base class (getters and setters: not supported)"; return false; }
    if (found->attrs & ABC_ATTR_FINAL) { error = name + " is final in the base class"; return false; }
    const AbcMethod& sig = found_abc->methods[found->index];
    if (sig.flags & ABC_NEED_REST) { error = name + " takes ...rest (not supported by !override)"; return false; }
    uint8_t nk = found_abc->namespaces[found_abc->multinames[found->name].ns].kind;
    uint32_t trait_ns = 0, super_ns = 0;
    if (nk == ABC_PACKAGE_NS) {
        trait_ns = super_ns = a.ns(ABC_PACKAGE_NS, "");
    } else if (nk == ABC_PROTECTED_NS) {
        // as the compiler writes it: the trait in the class's own protected namespace, super by the declaring one's
        trait_ns = (a.instances[k].flags & ABC_CLASS_PROTECTED_NS) && a.instances[k].protected_ns
                       ? a.instances[k].protected_ns
                       : a.ns(ABC_PROTECTED_NS, cls.substr(0, cls.rfind('.') == std::string::npos ? 0 : cls.rfind('.')) +
                                                    ":" + cls.substr(cls.rfind('.') + 1));
        super_ns = import_ns(a, *decl_abc, decl_abc->multinames[decl->name].ns);
    } else if (nk == ABC_PACKAGE_INTERNAL_NS) {
        trait_ns = super_ns = import_ns(a, *found_abc, found_abc->multinames[found->name].ns);
    } else {
        error = name + " is private or in a namespace of its own in the base class";
        return false;
    }
    AbcMethod m;
    for (uint32_t p : sig.params) m.params.push_back(import_mn(a, *found_abc, p));
    m.ret = import_mn(a, *found_abc, sig.ret);
    for (auto& o : sig.options) m.options.push_back(import_value(a, *found_abc, o));
    m.flags = sig.flags & ABC_HAS_OPTIONAL;
    uint32_t n = (uint32_t)m.params.size();
    bool is_void = sig.ret && found_abc->full_name_of(sig.ret) == "void";
    uint32_t super_mn = a.qname(super_ns, name);
    Bytes c{OP_GETLOCAL0, OP_PUSHSCOPE, OP_GETLOCAL0};
    for (uint32_t i = 1; i <= n; i++) getlocal(c, i);
    c.push_back(is_void ? OP_CALLSUPERVOID : OP_CALLSUPER);
    u30(c, super_mn);
    u30(c, n);
    c.push_back(is_void ? OP_RETURNVOID : OP_RETURNVALUE);
    // the scope depth of the class's own methods
    uint32_t scope = 0;
    for (auto& t : a.instances[k].traits)
        if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER)
            if (AbcBody* b = a.body_of(t.index)) scope = std::max(scope, b->init_scope);
    if (AbcBody* b = a.body_of(a.instances[k].iinit)) scope = std::max(scope, b->init_scope);
    a.methods.push_back(m);
    uint32_t mi = (uint32_t)a.methods.size() - 1;
    AbcBody b;
    b.method = mi;
    b.max_stack = n + 1;
    b.locals = n + 1;
    b.init_scope = scope;
    b.max_scope = scope + 1;
    b.code = std::move(c);
    a.bodies.push_back(std::move(b));
    AbcTrait t;
    t.name = a.qname(trait_ns, name);
    t.kind = ABC_METHOD;
    t.attrs = ABC_ATTR_OVERRIDE;
    t.index = mi;
    a.instances[k].traits.push_back(t);
    return true;
}

}  // namespace uixl
