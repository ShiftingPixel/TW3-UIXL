// AVM2 instructions: decoding (operands by kind, AVM2 overview chapter 5), rewriting method bodies for the hooks, and
// a hash of a class that does not depend on where in its file's constant pools things are, so copies of a class in
// different files compare (`where`).
#include "uixl.hpp"

#include <cstring>
#include <functional>
#include <map>

namespace uixl {

namespace {

// operand kinds
enum Op : uint8_t {
    O_NONE, O_U8, O_U30, O_S24, O_MN, O_STR, O_INT, O_UINT, O_DBL, O_NS, O_METHOD, O_CLASS, O_EXC, O_SWITCH,
    O_DEBUG,
};

struct OpInfo { const char* name; Op a, b; };

OpInfo table[256];

void fill_table();

// fills the table once; thread-safe (a function-local static is initialised once, also when the build runs in threads)
void init_table() {
    static const bool done = (fill_table(), true);
    (void)done;
}

void fill_table() {
    for (auto& t : table) t = {nullptr, O_NONE, O_NONE};
    auto op = [](int code, const char* name, Op a = O_NONE, Op b = O_NONE) { table[code] = {name, a, b}; };
    op(0x01, "bkpt"); op(0x02, "nop"); op(0x03, "throw"); op(0x04, "getsuper", O_MN); op(0x05, "setsuper", O_MN);
    op(0x06, "dxns", O_STR); op(0x07, "dxnslate"); op(0x08, "kill", O_U30); op(0x09, "label");
    const char* branches[] = {"ifnlt", "ifnle", "ifngt", "ifnge", "jump", "iftrue", "iffalse", "ifeq", "ifne", "iflt",
                              "ifle", "ifgt", "ifge", "ifstricteq", "ifstrictne"};
    for (int k = 0; k < 15; k++) op(0x0C + k, branches[k], O_S24);
    op(0x1B, "lookupswitch", O_SWITCH);
    op(0x1C, "pushwith"); op(0x1D, "popscope"); op(0x1E, "nextname"); op(0x1F, "hasnext"); op(0x20, "pushnull");
    op(0x21, "pushundefined"); op(0x23, "nextvalue"); op(0x24, "pushbyte", O_U8); op(0x25, "pushshort", O_U30);
    op(0x26, "pushtrue"); op(0x27, "pushfalse"); op(0x28, "pushnan"); op(0x29, "pop"); op(0x2A, "dup");
    op(0x2B, "swap"); op(0x2C, "pushstring", O_STR); op(0x2D, "pushint", O_INT); op(0x2E, "pushuint", O_UINT);
    op(0x2F, "pushdouble", O_DBL); op(0x30, "pushscope"); op(0x31, "pushnamespace", O_NS);
    op(0x32, "hasnext2", O_U30, O_U30);
    const char* mem[] = {"li8", "li16", "li32", "lf32", "lf64", "si8", "si16", "si32", "sf32", "sf64"};
    for (int k = 0; k < 10; k++) op(0x35 + k, mem[k]);
    op(0x40, "newfunction", O_METHOD); op(0x41, "call", O_U30); op(0x42, "construct", O_U30);
    op(0x43, "callmethod", O_U30, O_U30); op(0x44, "callstatic", O_METHOD, O_U30);
    op(0x45, "callsuper", O_MN, O_U30); op(0x46, "callproperty", O_MN, O_U30); op(0x47, "returnvoid");
    op(0x48, "returnvalue"); op(0x49, "constructsuper", O_U30); op(0x4A, "constructprop", O_MN, O_U30);
    op(0x4C, "callproplex", O_MN, O_U30); op(0x4E, "callsupervoid", O_MN, O_U30);
    op(0x4F, "callpropvoid", O_MN, O_U30); op(0x50, "sxi1"); op(0x51, "sxi8"); op(0x52, "sxi16");
    op(0x53, "applytype", O_U30); op(0x55, "newobject", O_U30); op(0x56, "newarray", O_U30);
    op(0x57, "newactivation"); op(0x58, "newclass", O_CLASS); op(0x59, "getdescendants", O_MN);
    op(0x5A, "newcatch", O_EXC); op(0x5D, "findpropstrict", O_MN); op(0x5E, "findproperty", O_MN);
    op(0x5F, "finddef", O_MN); op(0x60, "getlex", O_MN); op(0x61, "setproperty", O_MN);
    op(0x62, "getlocal", O_U30); op(0x63, "setlocal", O_U30); op(0x64, "getglobalscope");
    op(0x65, "getscopeobject", O_U8); op(0x66, "getproperty", O_MN); op(0x67, "getouterscope", O_U30);
    op(0x68, "initproperty", O_MN); op(0x6A, "deleteproperty", O_MN); op(0x6C, "getslot", O_U30);
    op(0x6D, "setslot", O_U30); op(0x6E, "getglobalslot", O_U30); op(0x6F, "setglobalslot", O_U30);
    const char* conv[] = {"convert_s", "esc_xelem", "esc_xattr", "convert_i", "convert_u", "convert_d", "convert_b",
                          "convert_o", "checkfilter"};
    for (int k = 0; k < 9; k++) op(0x70 + k, conv[k]);
    op(0x80, "coerce", O_MN); op(0x81, "coerce_b"); op(0x82, "coerce_a"); op(0x83, "coerce_i");
    op(0x84, "coerce_d"); op(0x85, "coerce_s"); op(0x86, "astype", O_MN); op(0x87, "astypelate");
    op(0x88, "coerce_u"); op(0x89, "coerce_o");
    op(0x90, "negate"); op(0x91, "increment"); op(0x92, "inclocal", O_U30); op(0x93, "decrement");
    op(0x94, "declocal", O_U30); op(0x95, "typeof"); op(0x96, "not"); op(0x97, "bitnot");
    const char* arith[] = {"add", "subtract", "multiply", "divide", "modulo", "lshift", "rshift", "urshift",
                           "bitand", "bitor", "bitxor", "equals", "strictequals", "lessthan", "lessequals",
                           "greaterthan", "greaterequals", "instanceof", "istype", "istypelate", "in"};
    for (int k = 0; k < 21; k++) op(0xA0 + k, arith[k]);
    table[0xB2].a = O_MN;
    op(0xC0, "increment_i"); op(0xC1, "decrement_i"); op(0xC2, "inclocal_i", O_U30);
    op(0xC3, "declocal_i", O_U30); op(0xC4, "negate_i"); op(0xC5, "add_i"); op(0xC6, "subtract_i");
    op(0xC7, "multiply_i");
    for (int k = 0; k < 4; k++) {
        static const char* gl[] = {"getlocal0", "getlocal1", "getlocal2", "getlocal3"};
        static const char* sl[] = {"setlocal0", "setlocal1", "setlocal2", "setlocal3"};
        op(0xD0 + k, gl[k]);
        op(0xD4 + k, sl[k]);
    }
    op(0xEF, "debug", O_DEBUG); op(0xF0, "debugline", O_U30); op(0xF1, "debugfile", O_STR);
    op(0xF2, "bkptline", O_U30); op(0xF3, "timestamp");
}

struct In {
    const Bytes& c;
    size_t i = 0;
    bool ok = true;
    uint8_t u8() { if (i >= c.size()) { ok = false; return 0; } return c[i++]; }
    uint32_t u30() {
        uint32_t v = 0;
        for (int k = 0; k < 5; k++) {
            uint8_t b = u8();
            v |= (uint32_t)(b & 0x7F) << (7 * k);
            if (!(b & 0x80)) break;
        }
        return v;
    }
    int32_t s24() {
        uint32_t v = u8();
        v |= (uint32_t)u8() << 8;
        v |= (uint32_t)u8() << 16;
        return (int32_t)(v << 8) >> 8;
    }
};

bool operand(In& in, Op kind, std::vector<int64_t>& out) {
    switch (kind) {
        case O_NONE: break;
        case O_U8: out.push_back(in.u8()); break;
        case O_S24: out.push_back(in.s24()); break;
        case O_SWITCH: {
            out.push_back(in.s24());
            uint32_t n = in.u30();
            if (n > in.c.size()) return false;
            out.push_back(n);
            for (uint32_t k = 0; k <= n && in.ok; k++) out.push_back(in.s24());
            break;
        }
        case O_DEBUG:
            out.push_back(in.u8());
            out.push_back(in.u30());
            out.push_back(in.u8());
            out.push_back(in.u30());
            break;
        default: out.push_back(in.u30());
    }
    return in.ok;
}

}  // namespace

const char* abc_op_name(uint8_t op) {
    init_table();
    return table[op].name;
}

bool abc_decode(const Bytes& code, std::vector<AbcInstr>& out, std::string& error) {
    init_table();
    out.clear();
    In in{code};
    while (in.i < code.size()) {
        AbcInstr x;
        x.offset = (uint32_t)in.i;
        x.op = in.u8();
        const OpInfo& info = table[x.op];
        if (!info.name) { error = "unknown opcode " + std::to_string(x.op) + " at " + std::to_string(x.offset); return false; }
        if (!operand(in, info.a, x.args) || !operand(in, info.b, x.args)) {
            error = std::string(info.name) + " cut off at " + std::to_string(x.offset);
            return false;
        }
        x.size = (uint32_t)(in.i - x.offset);
        out.push_back(std::move(x));
    }
    return true;
}

// ----- class hash -----

namespace {

// A text that stands for a name: package/namespace kind and name, never a pool index. Private namespaces print as
// "private" (each file has its own), which is what makes copies in different files comparable.
std::string ns_text(const Abc& a, uint32_t n) {
    if (!n || n >= a.namespaces.size()) return "*";
    const AbcNamespace& s = a.namespaces[n];
    if (s.kind == ABC_PRIVATE_NS) return "private";
    return std::to_string(s.kind) + ":" + a.strings[s.name];
}

std::string mn_text(const Abc& a, uint32_t m) {
    if (!m || m >= a.multinames.size()) return "*";
    const AbcMultiname& x = a.multinames[m];
    std::string out = std::to_string(x.kind) + "/";
    switch (x.kind) {
        case ABC_QNAME: case ABC_QNAME_A: return out + ns_text(a, x.ns) + "::" + a.strings[x.name];
        case ABC_RTQNAME: case ABC_RTQNAME_A: return out + a.strings[x.name];
        case ABC_MULTINAME: case ABC_MULTINAME_A: case ABC_MULTINAME_L: case ABC_MULTINAME_LA: {
            if (x.kind == ABC_MULTINAME || x.kind == ABC_MULTINAME_A) out += a.strings[x.name];
            out += "[";
            if (x.ns_set < a.ns_sets.size())
                for (uint32_t n : a.ns_sets[x.ns_set]) out += ns_text(a, n) + ",";
            return out + "]";
        }
        case ABC_TYPENAME: {
            out += mn_text(a, x.base) + "<";
            for (uint32_t p : x.params) out += mn_text(a, p) + ",";
            return out + ">";
        }
        default: return out;
    }
}

void method_text(const Abc& a, uint32_t m, std::string& out, int depth);

// a constant (slot default, optional parameter) by its value, not its pool index
std::string value_text(const Abc& a, uint8_t kind, uint32_t v) {
    switch (kind) {
        case 0x03: return v < a.ints.size() ? "i" + std::to_string(a.ints[v]) : "?";
        case 0x04: return v < a.uints.size() ? "u" + std::to_string(a.uints[v]) : "?";
        case 0x06: return v < a.doubles.size() ? "d" + fmt_double(a.doubles[v]) : "?";
        case 0x01: return v < a.strings.size() ? "s\"" + a.strings[v] + "\"" : "?";
        case 0x08: case 0x16: case 0x17: case 0x18: case 0x19: case 0x1A: case 0x05: return "n" + ns_text(a, v);
        default: return "k" + std::to_string(kind);   // true, false, null, undefined: the kind says it all
    }
}

void code_text(const Abc& a, const AbcBody& b, std::string& out, int depth) {
    std::vector<AbcInstr> ins;
    std::string error;
    out += "{" + std::to_string(b.max_stack) + "," + std::to_string(b.locals) + "," +
           std::to_string(b.max_scope - b.init_scope) + ";";
    if (!abc_decode(b.code, ins, error)) {   // not decodable: the raw bytes stand for it
        out.append(b.code.begin(), b.code.end());
        return;
    }
    init_table();
    // debug instructions (line numbers, register names) differ between builds of the same code: left out. Branch
    // targets and exception ranges become instruction numbers, so leaving them out shifts nothing.
    auto is_debug = [](uint8_t op) { return op == 0xEF || op == 0xF0 || op == 0xF1; };
    std::map<int64_t, int> number;   // byte offset -> number of the first non-debug instruction at or after it
    int count = 0;
    for (auto& x : ins) {
        number[x.offset] = count;
        if (!is_debug(x.op)) count++;
    }
    number[(int64_t)b.code.size()] = count;
    auto target = [&](int64_t off) -> std::string {
        auto it = number.lower_bound(off);
        return it == number.end() ? "?" : "@" + std::to_string(it->second);
    };
    for (auto& x : ins) {
        if (is_debug(x.op)) continue;
        out += table[x.op].name;
        Op kinds[2] = {table[x.op].a, table[x.op].b};
        int64_t next = x.offset + x.size;
        for (size_t k = 0; k < x.args.size(); k++) {
            Op kind = k < 2 ? kinds[k] : O_NONE;
            uint32_t v = (uint32_t)x.args[k];
            out += " ";
            if (kind == O_S24) { out += target(next + x.args[k]); continue; }
            if (x.op == 0x1B) {   // lookupswitch: offsets from the instruction's start; arg 1 is the case count
                out += k == 1 ? std::to_string(x.args[k]) : target(x.offset + x.args[k]);
                continue;
            }
            switch (kind) {
                case O_MN: out += mn_text(a, v); break;
                case O_STR: out += v < a.strings.size() ? "\"" + a.strings[v] + "\"" : "?"; break;
                case O_INT: out += v < a.ints.size() ? std::to_string(a.ints[v]) : "?"; break;
                case O_UINT: out += v < a.uints.size() ? std::to_string(a.uints[v]) : "?"; break;
                case O_DBL: out += v < a.doubles.size() ? fmt_double(a.doubles[v]) : "?"; break;
                case O_NS: out += ns_text(a, v); break;
                case O_CLASS: out += v < a.instances.size() ? mn_text(a, a.instances[v].name) : "?"; break;
                case O_METHOD:
                    if (depth < 8) method_text(a, v, out, depth + 1);
                    break;
                default: out += std::to_string(x.args[k]);
            }
        }
        out += ";\n";
    }
    for (auto& e : b.exceptions)
        out += "x" + target(e.from) + "," + target(e.to) + "," + target(e.target) + "," + mn_text(a, e.type) + "," +
               mn_text(a, e.var) + ";";
    out += "}";
}

void method_text(const Abc& a, uint32_t m, std::string& out, int depth) {
    if (m >= a.methods.size()) { out += "?"; return; }
    const AbcMethod& md = a.methods[m];
    out += "(";
    for (uint32_t p : md.params) out += mn_text(a, p) + ",";
    out += "):" + mn_text(a, md.ret) + "/" + std::to_string(md.flags & ~ABC_HAS_PARAM_NAMES);
    for (auto& o : md.options) out += "=" + value_text(a, o.second, o.first);
    for (auto& b : a.bodies)
        if (b.method == m) { code_text(a, b, out, depth); break; }
}

void traits_text(const Abc& a, const std::vector<AbcTrait>& ts, std::string& out) {
    for (auto& t : ts) {
        out += "[" + mn_text(a, t.name) + " " + std::to_string(t.kind) + "/" + std::to_string(t.attrs & ~ABC_ATTR_METADATA);
        if (t.kind == ABC_SLOT || t.kind == ABC_CONST)
            out += " " + mn_text(a, t.type_name) + (t.vindex ? "=" + value_text(a, t.vkind, t.vindex) : "");
        else if (t.kind != ABC_CLASS)
            method_text(a, t.index, out, 0);
        out += "]";
    }
}

}  // namespace

uint64_t abc_class_hash(const Abc& a, int cls) { return fnv1a64(abc_class_text(a, cls)); }

uint64_t abc_method_hash(const Abc& a, uint32_t method) {
    std::string out;
    method_text(a, method, out, 0);
    return fnv1a64(out);
}

std::string abc_method_text(const Abc& a, uint32_t method) {
    std::string s;
    method_text(a, method, s, 0);
    return s;
}

std::string abc_class_text(const Abc& a, int cls) {
    const AbcInstance& in = a.instances[cls];
    std::string s = mn_text(a, in.name) + "<" + mn_text(a, in.super_name) + "/" + std::to_string(in.flags);
    for (uint32_t i : in.interfaces) s += "," + mn_text(a, i);
    s += "|init";
    method_text(a, in.iinit, s, 0);
    traits_text(a, in.traits, s);
    s += "|static";
    method_text(a, a.classes[cls].cinit, s, 0);
    traits_text(a, a.classes[cls].traits, s);
    return s;
}

// ----- inserting code -----

// snippet before each instruction with opcode `at` (a constructor's returnvoid). Instructions keep their
// size, so only branch offsets (s24, relative to the next instruction; lookupswitch: to its own start) and the
// exception table move. A branch to such an instruction lands at the snippet, so the snippet runs on every path.
bool abc_insert_before(AbcBody& body, uint8_t at, const Bytes& snippet, std::string& error) {
    std::vector<AbcInstr> ins;
    if (!abc_decode(body.code, ins, error)) return false;
    std::map<size_t, Bytes> edits;
    for (size_t i = 0; i < ins.size(); i++)
        if (ins[i].op == at) {
            Bytes b = snippet;
            b.insert(b.end(), body.code.begin() + ins[i].offset, body.code.begin() + ins[i].offset + ins[i].size);
            edits[i] = std::move(b);
        }
    return abc_rewrite(body, edits, error);
}

// instructions (by number) replaced by other code (a call, a constant or a field access inside a method). A
// branch to a replaced instruction lands at the start of its replacement; branches themselves are never replaced.
bool abc_rewrite(AbcBody& body, const std::map<size_t, Bytes>& edits, std::string& error) {
    std::vector<AbcInstr> ins;
    if (!abc_decode(body.code, ins, error)) return false;
    std::map<uint32_t, uint32_t> moved;   // old offset of an instruction (and the end) -> new offset
    Bytes out;
    std::vector<std::pair<size_t, const AbcInstr*>> placed;   // new offset, instruction
    for (size_t i = 0; i < ins.size(); i++) {
        const AbcInstr& x = ins[i];
        moved[x.offset] = (uint32_t)out.size();
        auto e = edits.find(i);
        if (e != edits.end()) {
            if ((x.op >= 0x0C && x.op <= 0x1B)) { error = "a branch cannot be replaced"; return false; }
            out.insert(out.end(), e->second.begin(), e->second.end());
            continue;
        }
        placed.push_back({out.size(), &x});
        out.insert(out.end(), body.code.begin() + x.offset, body.code.begin() + x.offset + x.size);
    }
    moved[(uint32_t)body.code.size()] = (uint32_t)out.size();
    auto target = [&](int64_t old, uint32_t& neu) {
        auto it = moved.find((uint32_t)old);
        if (old < 0 || it == moved.end()) { error = "a branch to " + std::to_string(old) + " is not an instruction"; return false; }
        neu = it->second;
        return true;
    };
    auto put24 = [&](size_t p, int64_t v) {
        out[p] = (uint8_t)(v & 0xFF);
        out[p + 1] = (uint8_t)((v >> 8) & 0xFF);
        out[p + 2] = (uint8_t)((v >> 16) & 0xFF);
    };
    // ASC leaves dead branches after a return whose target is no instruction (even past the end); the player never
    // reaches nor checks them (433 of 246632 method bodies in the game). They keep their offset.
    auto branch = [&](int64_t old, int64_t from_new, size_t at) {
        auto it = moved.find((uint32_t)old);
        if (old >= 0 && it != moved.end()) put24(at, (int64_t)it->second - from_new);
    };
    for (auto& [np, x] : placed) {
        if (x->op >= 0x0C && x->op <= 0x1A) {   // branches
            branch(x->offset + x->size + x->args[0], (int64_t)(np + x->size), np + 1);
        } else if (x->op == 0x1B) {             // lookupswitch: default, count, count + 1 cases
            branch(x->offset + x->args[0], (int64_t)np, np + 1);
            size_t p = np + 4;
            while (out[p] & 0x80) p++;          // the count (u30)
            p++;
            for (size_t k = 2; k < x->args.size(); k++, p += 3) branch(x->offset + x->args[k], (int64_t)np, p);
        }
    }
    for (auto& e : body.exceptions) {
        uint32_t f, t, g;
        if (!target(e.from, f) || !target(e.to, t) || !target(e.target, g)) return false;
        e.from = f;
        e.to = t;
        e.target = g;
    }
    body.code = std::move(out);
    return true;
}

// ----- leaving out what is not used -----

// The ABC without everything its scripts cannot reach: classes no script defines, methods nobody refers to, and the
// constants only those use. Classes, methods and scripts keep their order; the constants are numbered by their first
// use, so the result depends only on the code that stays, not on what was compiled along with it.
bool abc_prune(const Abc& a, Abc& o, std::string& error) {
    // what the scripts reach: their classes, the methods of those, closures (newfunction), classes made in code
    std::vector<char> method(a.methods.size(), 0), cls(a.instances.size(), 0);
    std::vector<uint32_t> todo;
    auto add = [&](uint32_t m) {
        if (m < method.size() && !method[m]) { method[m] = 1; todo.push_back(m); }
    };
    std::function<void(const std::vector<AbcTrait>&)> reach_traits;
    auto reach_class = [&](uint32_t c) {
        if (c >= cls.size() || cls[c]) return;
        cls[c] = 1;
        add(a.instances[c].iinit);
        add(a.classes[c].cinit);
        reach_traits(a.instances[c].traits);
        reach_traits(a.classes[c].traits);
    };
    reach_traits = [&](const std::vector<AbcTrait>& ts) {
        for (auto& t : ts) {
            if (t.kind == ABC_CLASS) reach_class(t.index);
            else if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER || t.kind == ABC_FUNCTION) add(t.index);
        }
    };
    std::vector<const AbcBody*> body(a.methods.size(), nullptr);
    for (auto& b : a.bodies)
        if (b.method < body.size()) body[b.method] = &b;
    for (auto& s : a.scripts) {
        add(s.init);
        reach_traits(s.traits);
    }
    init_table();
    while (!todo.empty()) {
        const AbcBody* b = body[todo.back()];
        todo.pop_back();
        if (!b) continue;
        reach_traits(b->traits);
        std::vector<AbcInstr> ins;
        if (!abc_decode(b->code, ins, error)) return false;
        for (auto& x : ins) {
            if (table[x.op].a == O_METHOD) add((uint32_t)x.args[0]);
            else if (table[x.op].a == O_CLASS) reach_class((uint32_t)x.args[0]);
        }
    }

    const uint32_t NONE = ~0u;
    auto number = [&](const std::vector<char>& keep) {
        std::vector<uint32_t> to(keep.size(), NONE);
        uint32_t n = 0;
        for (size_t i = 0; i < keep.size(); i++) if (keep[i]) to[i] = n++;
        return to;
    };
    const std::vector<uint32_t> method_to = number(method), class_to = number(cls);

    // the pools: an entry gets its place when it is first asked for; 0 is "none" or "any" in each
    o = Abc();
    o.minor = a.minor;
    o.major = a.major;
    o.ints = {0};
    o.uints = {0};
    o.doubles = {0};
    o.strings = {""};
    o.namespaces = {{0, 0}};
    o.ns_sets = {{}};
    o.multinames = {{}};
    auto pool = [&](size_t size) { std::vector<uint32_t> v(size, NONE); if (size) v[0] = 0; return v; };
    std::vector<uint32_t> ints = pool(a.ints.size()), uints = pool(a.uints.size()), doubles = pool(a.doubles.size()),
                          strings = pool(a.strings.size()), spaces = pool(a.namespaces.size()),
                          sets = pool(a.ns_sets.size()), names = pool(a.multinames.size());
    std::vector<uint32_t> metas(a.metadata.size(), NONE);   // no entry 0 with a meaning of its own
    auto simple = [&](std::vector<uint32_t>& to, const auto& from, auto& out, uint32_t i) {
        if (to[i] == NONE) { to[i] = (uint32_t)out.size(); out.push_back(from[i]); }
        return to[i];
    };
    auto str = [&](uint32_t i) { return simple(strings, a.strings, o.strings, i); };
    auto ns = [&](uint32_t i) {
        if (spaces[i] == NONE) {
            AbcNamespace n{a.namespaces[i].kind, str(a.namespaces[i].name)};
            spaces[i] = (uint32_t)o.namespaces.size();
            o.namespaces.push_back(n);
        }
        return spaces[i];
    };
    auto set = [&](uint32_t i) {
        if (sets[i] == NONE) {
            std::vector<uint32_t> s;
            for (uint32_t n : a.ns_sets[i]) s.push_back(ns(n));
            sets[i] = (uint32_t)o.ns_sets.size();
            o.ns_sets.push_back(s);
        }
        return sets[i];
    };
    std::function<uint32_t(uint32_t)> mn = [&](uint32_t i) -> uint32_t {
        if (names[i] == NONE) {
            AbcMultiname m = a.multinames[i];
            m.name = str(m.name);
            m.ns = ns(m.ns);
            m.ns_set = set(m.ns_set);
            m.base = mn(m.base);
            for (auto& p : m.params) p = mn(p);
            names[i] = (uint32_t)o.multinames.size();
            o.multinames.push_back(m);
        }
        return names[i];
    };
    auto value = [&](uint8_t kind, uint32_t v) -> uint32_t {   // a default value, by its constant kind
        switch (kind) {
            case 0x01: return str(v);
            case 0x03: return simple(ints, a.ints, o.ints, v);
            case 0x04: return simple(uints, a.uints, o.uints, v);
            case 0x06: return simple(doubles, a.doubles, o.doubles, v);
            case 0x05: case 0x08: case 0x16: case 0x17: case 0x18: case 0x19: case 0x1A: return ns(v);
            default: return v;   // true, false, null, undefined: the kind says it all
        }
    };
    auto traits = [&](std::vector<AbcTrait> ts) {
        for (auto& t : ts) {
            t.name = mn(t.name);
            if (t.kind == ABC_CLASS) t.index = class_to[t.index];
            else if (t.kind == ABC_METHOD || t.kind == ABC_GETTER || t.kind == ABC_SETTER || t.kind == ABC_FUNCTION)
                t.index = method_to[t.index];
            else {
                t.type_name = mn(t.type_name);
                if (t.vindex) t.vindex = value(t.vkind, t.vindex);
            }
            for (auto& m : t.metadata) {
                if (metas[m] == NONE) {
                    AbcMetadata d = a.metadata[m];
                    d.name = str(d.name);
                    for (auto& kv : d.items) kv = {str(kv.first), str(kv.second)};
                    metas[m] = (uint32_t)o.metadata.size();
                    o.metadata.push_back(d);
                }
                m = metas[m];
            }
        }
        return ts;
    };

    for (size_t c = 0; c < a.instances.size(); c++) {
        if (!cls[c]) continue;
        AbcInstance in = a.instances[c];
        in.name = mn(in.name);
        in.super_name = mn(in.super_name);
        in.protected_ns = ns(in.protected_ns);
        for (auto& i : in.interfaces) i = mn(i);
        in.iinit = method_to[in.iinit];
        in.traits = traits(in.traits);
        o.instances.push_back(std::move(in));
        o.classes.push_back({method_to[a.classes[c].cinit], traits(a.classes[c].traits)});
    }
    for (auto& s : a.scripts) o.scripts.push_back({method_to[s.init], traits(s.traits)});
    for (size_t i = 0; i < a.methods.size(); i++) {
        if (!method[i]) continue;
        AbcMethod m = a.methods[i];
        m.name = str(m.name);
        m.ret = mn(m.ret);
        for (auto& p : m.params) p = mn(p);
        for (auto& v : m.options) v.first = value(v.second, v.first);
        for (auto& p : m.param_names) p = str(p);
        o.methods.push_back(std::move(m));
    }
    for (auto& from : a.bodies) {
        if (from.method >= method.size() || !method[from.method]) continue;
        AbcBody b = from;
        b.method = method_to[b.method];
        b.traits = traits(b.traits);
        for (auto& e : b.exceptions) {
            e.type = mn(e.type);
            e.var = mn(e.var);
        }
        std::vector<AbcInstr> ins;
        if (!abc_decode(b.code, ins, error)) return false;
        std::map<size_t, Bytes> edits;
        for (size_t i = 0; i < ins.size(); i++) {
            const AbcInstr& x = ins[i];
            const OpInfo& info = table[x.op];
            Bytes code{x.op};
            auto u30 = [&](uint32_t v) {
                for (; v > 0x7F; v >>= 7) code.push_back((uint8_t)(v & 0x7F) | 0x80);
                code.push_back((uint8_t)v);
            };
            uint32_t v = x.args.empty() ? 0 : (uint32_t)x.args[0];
            switch (info.a) {
                case O_MN: v = mn(v); break;
                case O_STR: v = str(v); break;
                case O_INT: v = simple(ints, a.ints, o.ints, v); break;
                case O_UINT: v = simple(uints, a.uints, o.uints, v); break;
                case O_DBL: v = simple(doubles, a.doubles, o.doubles, v); break;
                case O_NS: v = ns(v); break;
                case O_METHOD: v = method_to[v]; break;
                case O_CLASS: v = class_to[v]; break;
                case O_DEBUG:
                    code.push_back((uint8_t)x.args[0]);
                    u30(str((uint32_t)x.args[1]));
                    code.push_back((uint8_t)x.args[2]);
                    u30((uint32_t)x.args[3]);
                    edits[i] = code;
                    continue;
                default: continue;   // no index in it
            }
            u30(v);
            if (info.b == O_U30) u30((uint32_t)x.args[1]);
            edits[i] = code;
        }
        if (!abc_rewrite(b, edits, error)) return false;
        o.bodies.push_back(std::move(b));
    }
    return o.check(error);
}

}  // namespace uixl
