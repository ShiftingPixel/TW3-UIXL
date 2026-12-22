// ABC, the AVM2 bytecode file of a DoABC tag: read, change, write.
//
// Layout (AVM2 overview, chapter 4): u16 minor, u16 major, constant pools (int, uint, double, string, namespace,
// ns_set, multiname; each stored as count+1 with an implicit entry 0), methods, metadata, instances and classes
// (the same count), scripts, method bodies. Integers are variable-length u30/s32 (7 bits per byte, low first).
//
// Everything is kept, so an unchanged file writes the same bytes. One exception the format allows: a u30 written
// with more bytes than needed. Such a file is read correctly; written again, the number is in its short form. The
// reader counts those (`noncanonical`), so a test can tell them apart from real differences.
// Metadata entries store their keys first, then their values (as Flash writes them; the AVM2 overview says pairs).
#include "uixl.hpp"

#include <cstring>

namespace uixl {

namespace {

struct Reader {
    const uint8_t* p;
    size_t n, i = 0;
    std::string* error;
    size_t noncanonical = 0;
    bool ok = true;

    bool need(size_t k) {
        if (ok && k <= n - i) return true;
        if (ok) *error = "ABC cut off at byte " + std::to_string(i);
        ok = false;
        return false;
    }
    uint8_t u8() { return need(1) ? p[i++] : 0; }
    uint16_t u16() { if (!need(2)) return 0; uint16_t v = (uint16_t)(p[i] | p[i + 1] << 8); i += 2; return v; }
    uint32_t u30() {
        uint32_t v = 0;
        size_t start = i;
        for (int k = 0; k < 5; k++) {
            if (!need(1)) return 0;
            uint8_t b = p[i++];
            v |= (uint32_t)(b & 0x7F) << (7 * k);
            if (!(b & 0x80)) break;
        }
        // shorter encoding possible?
        size_t len = i - start, need_len = 1;
        for (uint32_t x = v >> 7; x; x >>= 7) need_len++;
        if (len > need_len) noncanonical++;
        return v;
    }
    int32_t s32() { return (int32_t)u30(); }
    double d64() { double v = 0; if (need(8)) { std::memcpy(&v, p + i, 8); i += 8; } return v; }
    std::string str(size_t len) {
        if (!need(len)) return {};
        std::string s((const char*)p + i, len);
        i += len;
        return s;
    }
    // a count of items that each take at least `min_bytes`: more than the rest of the file can hold is an error
    uint32_t count(size_t min_bytes = 1) {
        uint32_t c = u30();
        if (ok && (uint64_t)c * min_bytes > n - i) {
            *error = "count " + std::to_string(c) + " larger than the rest of the ABC";
            ok = false;
            return 0;
        }
        return c;
    }
};

struct Writer {
    Bytes& o;
    void u8(uint8_t v) { o.push_back(v); }
    void u16(uint16_t v) { o.push_back(v & 0xFF); o.push_back(v >> 8); }
    void u30(uint32_t v) {
        do {
            uint8_t b = v & 0x7F;
            v >>= 7;
            o.push_back(v ? (b | 0x80) : b);
        } while (v);
    }
    void d64(double v) { uint8_t b[8]; std::memcpy(b, &v, 8); o.insert(o.end(), b, b + 8); }
    void str(const std::string& s) { u30((uint32_t)s.size()); o.insert(o.end(), s.begin(), s.end()); }
};

std::vector<AbcTrait> read_traits(Reader& r) {
    std::vector<AbcTrait> out;
    uint32_t n = r.count(2);
    out.reserve(n);
    for (uint32_t k = 0; k < n && r.ok; k++) {
        AbcTrait t;
        t.name = r.u30();
        uint8_t kb = r.u8();
        t.kind = kb & 0xF;
        t.attrs = kb >> 4;
        if (t.kind == ABC_SLOT || t.kind == ABC_CONST) {
            t.slot_id = r.u30();
            t.type_name = r.u30();
            t.vindex = r.u30();
            if (t.vindex) t.vkind = r.u8();
        } else if (t.kind <= ABC_CONST) {
            t.slot_id = r.u30();
            t.index = r.u30();
        } else {
            *r.error = "bad trait kind " + std::to_string(t.kind);
            r.ok = false;
        }
        if (t.attrs & ABC_ATTR_METADATA) {
            uint32_t m = r.count();
            for (uint32_t j = 0; j < m && r.ok; j++) t.metadata.push_back(r.u30());
        }
        out.push_back(std::move(t));
    }
    return out;
}

void write_traits(Writer& w, const std::vector<AbcTrait>& traits) {
    w.u30((uint32_t)traits.size());
    for (auto& t : traits) {
        w.u30(t.name);
        uint8_t attrs = t.attrs;
        if (!t.metadata.empty()) attrs |= ABC_ATTR_METADATA;
        w.u8((uint8_t)((t.kind & 0xF) | attrs << 4));
        if (t.kind == ABC_SLOT || t.kind == ABC_CONST) {
            w.u30(t.slot_id);
            w.u30(t.type_name);
            w.u30(t.vindex);
            if (t.vindex) w.u8(t.vkind);
        } else {
            w.u30(t.slot_id);
            w.u30(t.index);
        }
        if (attrs & ABC_ATTR_METADATA) {
            w.u30((uint32_t)t.metadata.size());
            for (uint32_t m : t.metadata) w.u30(m);
        }
    }
}

bool is_qname(uint8_t k) { return k == ABC_QNAME || k == ABC_QNAME_A; }

}  // namespace

bool Abc::read(const Bytes& data, std::string& error) {
    *this = Abc();
    Reader r{data.data(), data.size(), 0, &error};
    minor = r.u16();
    major = r.u16();
    uint32_t n;
    n = r.count();
    ints.assign(1, 0);
    for (uint32_t k = 1; k < n && r.ok; k++) ints.push_back(r.s32());
    n = r.count();
    uints.assign(1, 0);
    for (uint32_t k = 1; k < n && r.ok; k++) uints.push_back(r.u30());
    n = r.count(8);
    doubles.assign(1, 0.0);
    for (uint32_t k = 1; k < n && r.ok; k++) doubles.push_back(r.d64());
    n = r.count();
    strings.assign(1, "");
    for (uint32_t k = 1; k < n && r.ok; k++) { uint32_t len = r.u30(); strings.push_back(r.str(len)); }
    n = r.count(2);
    namespaces.assign(1, {0, 0});
    for (uint32_t k = 1; k < n && r.ok; k++) { uint8_t kind = r.u8(); namespaces.push_back({kind, r.u30()}); }
    n = r.count();
    ns_sets.assign(1, {});
    for (uint32_t k = 1; k < n && r.ok; k++) {
        std::vector<uint32_t> s;
        uint32_t c = r.count();
        for (uint32_t j = 0; j < c && r.ok; j++) s.push_back(r.u30());
        ns_sets.push_back(std::move(s));
    }
    n = r.count();
    multinames.assign(1, AbcMultiname());
    for (uint32_t k = 1; k < n && r.ok; k++) {
        AbcMultiname m;
        m.kind = r.u8();
        switch (m.kind) {
            case ABC_QNAME: case ABC_QNAME_A: m.ns = r.u30(); m.name = r.u30(); break;
            case ABC_RTQNAME: case ABC_RTQNAME_A: m.name = r.u30(); break;
            case ABC_RTQNAME_L: case ABC_RTQNAME_LA: break;
            case ABC_MULTINAME: case ABC_MULTINAME_A: m.name = r.u30(); m.ns_set = r.u30(); break;
            case ABC_MULTINAME_L: case ABC_MULTINAME_LA: m.ns_set = r.u30(); break;
            case ABC_TYPENAME: {
                m.base = r.u30();
                uint32_t c = r.count();
                for (uint32_t j = 0; j < c && r.ok; j++) m.params.push_back(r.u30());
                break;
            }
            default:
                error = "bad multiname kind " + std::to_string(m.kind);
                r.ok = false;
        }
        multinames.push_back(std::move(m));
    }
    n = r.count(4);
    for (uint32_t k = 0; k < n && r.ok; k++) {
        AbcMethod m;
        uint32_t pc = r.count();
        m.ret = r.u30();
        for (uint32_t j = 0; j < pc && r.ok; j++) m.params.push_back(r.u30());
        m.name = r.u30();
        m.flags = r.u8();
        if (m.flags & ABC_HAS_OPTIONAL) {
            uint32_t oc = r.count(2);
            for (uint32_t j = 0; j < oc && r.ok; j++) { uint32_t v = r.u30(); m.options.push_back({v, r.u8()}); }
        }
        if (m.flags & ABC_HAS_PARAM_NAMES)
            for (uint32_t j = 0; j < pc && r.ok; j++) m.param_names.push_back(r.u30());
        methods.push_back(std::move(m));
    }
    n = r.count(2);
    for (uint32_t k = 0; k < n && r.ok; k++) {
        AbcMetadata md;
        md.name = r.u30();
        uint32_t c = r.count(2);
        std::vector<uint32_t> keys;
        for (uint32_t j = 0; j < c && r.ok; j++) keys.push_back(r.u30());
        for (uint32_t j = 0; j < c && r.ok; j++) md.items.push_back({keys[j], r.u30()});
        metadata.push_back(std::move(md));
    }
    n = r.count(5);
    for (uint32_t k = 0; k < n && r.ok; k++) {
        AbcInstance in;
        in.name = r.u30();
        in.super_name = r.u30();
        in.flags = r.u8();
        if (in.flags & ABC_CLASS_PROTECTED_NS) in.protected_ns = r.u30();
        uint32_t c = r.count();
        for (uint32_t j = 0; j < c && r.ok; j++) in.interfaces.push_back(r.u30());
        in.iinit = r.u30();
        in.traits = read_traits(r);
        instances.push_back(std::move(in));
    }
    for (uint32_t k = 0; k < n && r.ok; k++) {
        AbcClass c;
        c.cinit = r.u30();
        c.traits = read_traits(r);
        classes.push_back(std::move(c));
    }
    n = r.count(2);
    for (uint32_t k = 0; k < n && r.ok; k++) {
        AbcScript s;
        s.init = r.u30();
        s.traits = read_traits(r);
        scripts.push_back(std::move(s));
    }
    n = r.count(7);
    for (uint32_t k = 0; k < n && r.ok; k++) {
        AbcBody b;
        b.method = r.u30();
        b.max_stack = r.u30();
        b.locals = r.u30();
        b.init_scope = r.u30();
        b.max_scope = r.u30();
        uint32_t len = r.count();
        if (r.need(len)) { b.code.assign(r.p + r.i, r.p + r.i + len); r.i += len; }
        uint32_t ec = r.count(5);
        for (uint32_t j = 0; j < ec && r.ok; j++) {
            AbcException e;
            e.from = r.u30(); e.to = r.u30(); e.target = r.u30(); e.type = r.u30(); e.var = r.u30();
            b.exceptions.push_back(e);
        }
        b.traits = read_traits(r);
        bodies.push_back(std::move(b));
    }
    if (r.ok && r.i != data.size()) { error = std::to_string(data.size() - r.i) + " bytes after the ABC"; r.ok = false; }
    noncanonical = r.noncanonical;
    if (!r.ok) return false;
    return check(error);
}

Bytes Abc::write() const {
    Bytes out;
    Writer w{out};
    w.u16(minor);
    w.u16(major);
    auto count = [&](size_t n) { w.u30(n > 1 ? (uint32_t)n : 0); };
    count(ints.size());
    for (size_t k = 1; k < ints.size(); k++) w.u30((uint32_t)ints[k]);
    count(uints.size());
    for (size_t k = 1; k < uints.size(); k++) w.u30(uints[k]);
    count(doubles.size());
    for (size_t k = 1; k < doubles.size(); k++) w.d64(doubles[k]);
    count(strings.size());
    for (size_t k = 1; k < strings.size(); k++) w.str(strings[k]);
    count(namespaces.size());
    for (size_t k = 1; k < namespaces.size(); k++) { w.u8(namespaces[k].kind); w.u30(namespaces[k].name); }
    count(ns_sets.size());
    for (size_t k = 1; k < ns_sets.size(); k++) {
        w.u30((uint32_t)ns_sets[k].size());
        for (uint32_t x : ns_sets[k]) w.u30(x);
    }
    count(multinames.size());
    for (size_t k = 1; k < multinames.size(); k++) {
        const AbcMultiname& m = multinames[k];
        w.u8(m.kind);
        switch (m.kind) {
            case ABC_QNAME: case ABC_QNAME_A: w.u30(m.ns); w.u30(m.name); break;
            case ABC_RTQNAME: case ABC_RTQNAME_A: w.u30(m.name); break;
            case ABC_RTQNAME_L: case ABC_RTQNAME_LA: break;
            case ABC_MULTINAME: case ABC_MULTINAME_A: w.u30(m.name); w.u30(m.ns_set); break;
            case ABC_MULTINAME_L: case ABC_MULTINAME_LA: w.u30(m.ns_set); break;
            default:
                w.u30(m.base);
                w.u30((uint32_t)m.params.size());
                for (uint32_t x : m.params) w.u30(x);
        }
    }
    w.u30((uint32_t)methods.size());
    for (auto& m : methods) {
        w.u30((uint32_t)m.params.size());
        w.u30(m.ret);
        for (uint32_t x : m.params) w.u30(x);
        w.u30(m.name);
        w.u8(m.flags);
        if (m.flags & ABC_HAS_OPTIONAL) {
            w.u30((uint32_t)m.options.size());
            for (auto& o : m.options) { w.u30(o.first); w.u8(o.second); }
        }
        if (m.flags & ABC_HAS_PARAM_NAMES)
            for (uint32_t x : m.param_names) w.u30(x);
    }
    w.u30((uint32_t)metadata.size());
    for (auto& md : metadata) {
        w.u30(md.name);
        w.u30((uint32_t)md.items.size());
        for (auto& it : md.items) w.u30(it.first);
        for (auto& it : md.items) w.u30(it.second);
    }
    w.u30((uint32_t)instances.size());
    for (auto& in : instances) {
        w.u30(in.name);
        w.u30(in.super_name);
        w.u8(in.flags);
        if (in.flags & ABC_CLASS_PROTECTED_NS) w.u30(in.protected_ns);
        w.u30((uint32_t)in.interfaces.size());
        for (uint32_t x : in.interfaces) w.u30(x);
        w.u30(in.iinit);
        write_traits(w, in.traits);
    }
    for (auto& c : classes) {
        w.u30(c.cinit);
        write_traits(w, c.traits);
    }
    w.u30((uint32_t)scripts.size());
    for (auto& s : scripts) {
        w.u30(s.init);
        write_traits(w, s.traits);
    }
    w.u30((uint32_t)bodies.size());
    for (auto& b : bodies) {
        w.u30(b.method);
        w.u30(b.max_stack);
        w.u30(b.locals);
        w.u30(b.init_scope);
        w.u30(b.max_scope);
        w.u30((uint32_t)b.code.size());
        out.insert(out.end(), b.code.begin(), b.code.end());
        w.u30((uint32_t)b.exceptions.size());
        for (auto& e : b.exceptions) { w.u30(e.from); w.u30(e.to); w.u30(e.target); w.u30(e.type); w.u30(e.var); }
        write_traits(w, b.traits);
    }
    return out;
}

// Every index points into its pool or table. Code is not decoded here (abc_code.cpp does that); exception ranges
// are checked against the code length.
bool Abc::check(std::string& error) const {
    auto bad = [&](const std::string& what, uint64_t v) { error = what + " " + std::to_string(v) + " out of range"; return false; };
    auto str = [&](uint32_t i) { return i < strings.size(); };
    auto ns = [&](uint32_t i) { return i < namespaces.size(); };
    auto mn = [&](uint32_t i) { return i < multinames.size(); };
    for (size_t k = 1; k < namespaces.size(); k++) if (!str(namespaces[k].name)) return bad("namespace name", namespaces[k].name);
    for (size_t k = 1; k < ns_sets.size(); k++)
        for (uint32_t x : ns_sets[k]) if (!ns(x) || !x) return bad("ns_set entry", x);
    for (size_t k = 1; k < multinames.size(); k++) {
        const AbcMultiname& m = multinames[k];
        if (!str(m.name)) return bad("multiname name", m.name);
        if (!ns(m.ns)) return bad("multiname namespace", m.ns);
        if (m.ns_set >= ns_sets.size()) return bad("multiname ns_set", m.ns_set);
        if (m.kind == ABC_TYPENAME) {
            if (!mn(m.base) || m.base >= k) return bad("type name base", m.base);
            for (uint32_t x : m.params) if (x >= k) return bad("type parameter", x);   // or a name would hold itself
        }
    }
    auto traits = [&](const std::vector<AbcTrait>& ts) {
        for (auto& t : ts) {
            if (!mn(t.name) || !t.name) return bad("trait name", t.name);
            if (t.kind == ABC_SLOT || t.kind == ABC_CONST) {
                if (!mn(t.type_name)) return bad("slot type", t.type_name);
            } else if (t.kind == ABC_CLASS) {
                if (t.index >= classes.size()) return bad("class index", t.index);
            } else if (t.index >= methods.size()) {
                return bad("method index", t.index);
            }
            for (uint32_t m : t.metadata) if (m >= metadata.size()) return bad("metadata index", m);
        }
        return true;
    };
    for (auto& m : methods) {
        if (!mn(m.ret)) return bad("return type", m.ret);
        for (uint32_t x : m.params) if (!mn(x)) return bad("parameter type", x);
        if (!str(m.name)) return bad("method name", m.name);
        if (m.options.size() > m.params.size()) return bad("optional parameters", m.options.size());
        for (uint32_t x : m.param_names) if (!str(x)) return bad("parameter name", x);
    }
    for (auto& md : metadata) {
        if (!str(md.name)) return bad("metadata name", md.name);
        for (auto& it : md.items) if (!str(it.first) || !str(it.second)) return bad("metadata item", it.first);
    }
    for (auto& in : instances) {
        if (!mn(in.name) || !in.name) return bad("class name", in.name);
        if (!mn(in.super_name)) return bad("super class", in.super_name);
        if (in.flags & ABC_CLASS_PROTECTED_NS && !ns(in.protected_ns)) return bad("protected namespace", in.protected_ns);
        for (uint32_t x : in.interfaces) if (!mn(x)) return bad("interface", x);
        if (in.iinit >= methods.size()) return bad("constructor", in.iinit);
        if (!traits(in.traits)) return false;
    }
    for (auto& c : classes) {
        if (c.cinit >= methods.size()) return bad("static initializer", c.cinit);
        if (!traits(c.traits)) return false;
    }
    for (auto& s : scripts) {
        if (s.init >= methods.size()) return bad("script initializer", s.init);
        if (!traits(s.traits)) return false;
    }
    for (auto& b : bodies) {
        if (b.method >= methods.size()) return bad("body method", b.method);
        for (auto& e : b.exceptions) {
            if (e.from > e.to || e.to > b.code.size() || e.target >= b.code.size()) return bad("exception range", e.from);
            if (!mn(e.type) || !mn(e.var)) return bad("exception type", e.type);
        }
        if (!traits(b.traits)) return false;
    }
    return true;
}

// ----- pool additions -----

uint32_t Abc::string(const std::string& s) {
    for (size_t k = 1; k < strings.size(); k++) if (strings[k] == s) return (uint32_t)k;
    strings.push_back(s);
    return (uint32_t)strings.size() - 1;
}

uint32_t Abc::ns(uint8_t kind, const std::string& name) {
    uint32_t s = string(name);
    if (kind != ABC_PRIVATE_NS)   // private namespaces are told apart by their index: never shared
        for (size_t k = 1; k < namespaces.size(); k++)
            if (namespaces[k].kind == kind && namespaces[k].name == s) return (uint32_t)k;
    namespaces.push_back({kind, s});
    return (uint32_t)namespaces.size() - 1;
}

uint32_t Abc::ns_set(const std::vector<uint32_t>& set) {
    for (size_t k = 1; k < ns_sets.size(); k++) if (ns_sets[k] == set) return (uint32_t)k;
    ns_sets.push_back(set);
    return (uint32_t)ns_sets.size() - 1;
}

uint32_t Abc::multiname(const AbcMultiname& m) {
    for (size_t k = 1; k < multinames.size(); k++) {
        const AbcMultiname& x = multinames[k];
        if (x.kind == m.kind && x.name == m.name && x.ns == m.ns && x.ns_set == m.ns_set && x.base == m.base &&
            x.params == m.params)
            return (uint32_t)k;
    }
    multinames.push_back(m);
    return (uint32_t)multinames.size() - 1;
}

uint32_t Abc::qname(uint32_t ns_index, const std::string& name) {
    AbcMultiname m;
    m.kind = ABC_QNAME;
    m.ns = ns_index;
    m.name = string(name);
    return multiname(m);
}

// ----- names -----

std::string Abc::name_of(uint32_t mn_index) const {
    if (!mn_index || mn_index >= multinames.size()) return "*";
    const AbcMultiname& m = multinames[mn_index];
    if (m.kind == ABC_TYPENAME) return name_of(m.base);
    switch (m.kind) {
        case ABC_QNAME: case ABC_QNAME_A: case ABC_RTQNAME: case ABC_RTQNAME_A: case ABC_MULTINAME:
        case ABC_MULTINAME_A:
            return strings[m.name];
        default:
            return "?";
    }
}

std::string Abc::full_name_of(uint32_t mn_index) const {
    if (mn_index && mn_index < multinames.size() && is_qname(multinames[mn_index].kind)) {
        const AbcMultiname& m = multinames[mn_index];
        const std::string& pkg = strings[namespaces[m.ns].name];
        return pkg.empty() ? strings[m.name] : pkg + "." + strings[m.name];
    }
    return name_of(mn_index);
}

uint8_t Abc::ns_kind_of(uint32_t mn_index) const {
    if (!mn_index || mn_index >= multinames.size() || !is_qname(multinames[mn_index].kind)) return 0;
    return namespaces[multinames[mn_index].ns].kind;
}

int Abc::find_class(const std::string& full_name) const {
    for (size_t k = 0; k < instances.size(); k++)
        if (full_name_of(instances[k].name) == full_name) return (int)k;
    return -1;
}

std::string Abc::super_of(int cls) const {
    uint32_t super = instances[cls].super_name;
    return super ? full_name_of(super) : "";
}

uint32_t Abc::method_scope(int cls) {
    uint32_t scope = 0;
    auto look = [&](uint32_t method) {
        if (AbcBody* b = body_of(method)) scope = std::max(scope, b->init_scope);
    };
    for (auto& t : instances[cls].traits)
        if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER) look(t.index);
    look(instances[cls].iinit);
    return scope;
}

ClassAt class_in(std::vector<Abc>& abcs, const std::string& full_name) {
    for (auto& a : abcs) {
        int k = a.find_class(full_name);
        if (k >= 0) return {&a, k};
    }
    return {};
}

AbcTrait* Abc::find_trait(std::vector<AbcTrait>& traits, const std::string& name, int kind) {
    for (auto& t : traits)
        if ((kind < 0 || t.kind == kind) && name_of(t.name) == name) return &t;
    return nullptr;
}

AbcBody* Abc::body_of(uint32_t method) {
    for (auto& b : bodies) if (b.method == method) return &b;
    return nullptr;
}

std::vector<uint32_t> Abc::class_namespaces(int cls) const {
    std::vector<uint32_t> out;
    auto add = [&](uint32_t n) {
        for (uint32_t x : out) if (x == n) return;
        out.push_back(n);
    };
    const AbcInstance& in = instances[cls];
    for (auto* ts : {&in.traits, &classes[cls].traits})
        for (auto& t : *ts)
            if (t.name < multinames.size() && is_qname(multinames[t.name].kind)) add(multinames[t.name].ns);
    if (in.flags & ABC_CLASS_PROTECTED_NS) add(in.protected_ns);
    return out;
}

}  // namespace uixl
