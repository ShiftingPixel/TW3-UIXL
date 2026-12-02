"""Full ABC (AVM2 bytecode file) reader and writer in Python (from the phase 2 prototype), for the tools.

Everything is kept, so serialize(parse(x)) == x for files with canonical u30 encodings; the test
roundtrip.py checks that against every ABC block of the game. Unlike Smooth UI's splice writer this one
can add methods, bodies, traits and pool entries anywhere.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass, field

# multiname kinds
QNAME, QNAME_A, RTQNAME, RTQNAME_A, RTQNAME_L, RTQNAME_LA = 0x07, 0x0D, 0x0F, 0x10, 0x11, 0x12
MULTINAME, MULTINAME_A, MULTINAME_L, MULTINAME_LA, TYPENAME = 0x09, 0x0E, 0x1B, 0x1C, 0x1D
# namespace kinds
NS, PACKAGE_NS, PACKAGE_INTERNAL_NS, PROTECTED_NS, EXPLICIT_NS, STATIC_PROTECTED_NS, PRIVATE_NS = \
    0x08, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x05
# trait kinds
SLOT, METHOD, GETTER, SETTER, CLASS, FUNCTION, CONST = 0, 1, 2, 3, 4, 5, 6
ATTR_FINAL, ATTR_OVERRIDE, ATTR_METADATA = 1, 2, 4
# method flags
NEED_ARGUMENTS, NEED_ACTIVATION, NEED_REST, HAS_OPTIONAL, SET_DXNS, HAS_PARAM_NAMES = 1, 2, 4, 8, 0x40, 0x80
# instance flags
CLASS_SEALED, CLASS_FINAL, CLASS_INTERFACE, CLASS_PROTECTED_NS = 1, 2, 4, 8


class Reader:
    def __init__(self, data: bytes):
        self.d, self.p = data, 0

    def u8(self):
        v = self.d[self.p]; self.p += 1; return v

    def u16(self):
        v = struct.unpack_from("<H", self.d, self.p)[0]; self.p += 2; return v

    def u30(self):
        v, shift = 0, 0
        for _ in range(5):
            b = self.d[self.p]; self.p += 1
            v |= (b & 0x7F) << shift
            if not b & 0x80:
                break
            shift += 7
        return v & 0xFFFFFFFF

    def s32(self):
        v = self.u30()
        return v - (1 << 32) if v & 0x80000000 else v

    def d64(self):
        v = struct.unpack_from("<d", self.d, self.p)[0]; self.p += 8; return v

    def raw(self, n):
        v = self.d[self.p:self.p + n]; self.p += n; return bytes(v)


def u30(v: int) -> bytes:
    v &= 0xFFFFFFFF
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


@dataclass
class Multiname:
    kind: int
    name: int = 0
    ns: int = 0
    ns_set: int = 0
    base: int = 0
    params: tuple = ()


@dataclass
class Method:
    params: list[int]
    ret: int
    name: int
    flags: int
    options: list[tuple[int, int]] = field(default_factory=list)
    param_names: list[int] = field(default_factory=list)


@dataclass
class Trait:
    name: int
    kind: int
    attrs: int = 0
    slot_id: int = 0      # slot/const/class/function; disp_id for methods
    type_name: int = 0    # slot/const
    vindex: int = 0
    vkind: int = 0
    index: int = 0        # method / class / function index
    metadata: list[int] = field(default_factory=list)


@dataclass
class Instance:
    name: int
    super_name: int
    flags: int
    protected_ns: int
    interfaces: list[int]
    iinit: int
    traits: list[Trait]


@dataclass
class Klass:
    cinit: int
    traits: list[Trait]


@dataclass
class Script:
    init: int
    traits: list[Trait]


@dataclass
class Body:
    method: int
    max_stack: int
    locals: int
    init_scope: int
    max_scope: int
    code: bytes
    exceptions: list[list[int]]
    traits: list[Trait]


@dataclass
class Abc:
    minor: int
    major: int
    ints: list[int]
    uints: list[int]
    doubles: list[float]
    strings: list[str]
    namespaces: list[tuple[int, int]]
    ns_sets: list[list[int]]
    multinames: list[Multiname | None]
    methods: list[Method]
    metadata: list[tuple[int, list[tuple[int, int]]]]
    instances: list[Instance]
    classes: list[Klass]
    scripts: list[Script]
    bodies: list[Body]

    # -- pool helpers: index of an equal entry, else a new one -----------------------------------
    def string(self, s: str) -> int:
        try:
            return self.strings.index(s, 1)
        except ValueError:
            self.strings.append(s); return len(self.strings) - 1

    def namespace(self, kind: int, name: str) -> int:
        e = (kind, self.string(name))
        try:
            return self.namespaces.index(e, 1)
        except ValueError:
            self.namespaces.append(e); return len(self.namespaces) - 1

    def ns_set(self, nss: list[int]) -> int:
        try:
            return self.ns_sets.index(list(nss), 1)
        except ValueError:
            self.ns_sets.append(list(nss)); return len(self.ns_sets) - 1

    def multiname(self, m: Multiname) -> int:
        for i in range(1, len(self.multinames)):
            if self.multinames[i] == m:
                return i
        self.multinames.append(m); return len(self.multinames) - 1

    def qname(self, ns: int, name: str) -> int:
        return self.multiname(Multiname(QNAME, name=self.string(name), ns=ns))

    def pkg_qname(self, package: str, name: str) -> int:
        return self.qname(self.namespace(PACKAGE_NS, package), name)

    # -- names ------------------------------------------------------------------------------------
    def mn_name(self, i: int) -> str:
        m = self.multinames[i]
        if m is None:
            return "*"
        if m.kind == TYPENAME:
            return self.mn_name(m.base)
        return self.strings[m.name] if m.kind in (QNAME, QNAME_A, RTQNAME, RTQNAME_A, MULTINAME, MULTINAME_A) else "?"

    def mn_full(self, i: int) -> str:
        m = self.multinames[i]
        if m is not None and m.kind in (QNAME, QNAME_A):
            pkg = self.strings[self.namespaces[m.ns][1]]
            return f"{pkg}.{self.strings[m.name]}" if pkg else self.strings[m.name]
        return self.mn_name(i)

    def class_index(self, full_name: str) -> int:
        for k, inst in enumerate(self.instances):
            if self.mn_full(inst.name) == full_name:
                return k
        raise KeyError(full_name)

    def body_of(self, method: int) -> Body | None:
        for b in self.bodies:
            if b.method == method:
                return b
        return None


def _traits(r: Reader) -> list[Trait]:
    out = []
    for _ in range(r.u30()):
        t = Trait(r.u30(), 0)
        kb = r.u8()
        t.kind, t.attrs = kb & 0xF, kb >> 4
        if t.kind in (SLOT, CONST):
            t.slot_id, t.type_name, t.vindex = r.u30(), r.u30(), r.u30()
            if t.vindex:
                t.vkind = r.u8()
        elif t.kind in (CLASS, FUNCTION, METHOD, GETTER, SETTER):
            t.slot_id, t.index = r.u30(), r.u30()
        else:
            raise ValueError(f"bad trait kind {t.kind}")
        if t.attrs & ATTR_METADATA:
            t.metadata = [r.u30() for _ in range(r.u30())]
        out.append(t)
    return out


def parse(data: bytes) -> Abc:
    r = Reader(data)
    minor, major = r.u16(), r.u16()

    def pool(fn):
        n = r.u30()
        return [fn() for _ in range(max(n - 1, 0))]

    ints = [0] + pool(r.s32)
    uints = [0] + pool(r.u30)
    doubles = [float("nan")] + pool(r.d64)
    strings = [""] + pool(lambda: r.raw(r.u30()).decode("utf8", "surrogateescape"))
    namespaces = [(0, 0)] + pool(lambda: (r.u8(), r.u30()))
    ns_sets = [[]] + pool(lambda: [r.u30() for _ in range(r.u30())])

    def mn():
        k = r.u8()
        if k in (QNAME, QNAME_A):
            ns = r.u30(); return Multiname(k, name=r.u30(), ns=ns)
        if k in (RTQNAME, RTQNAME_A):
            return Multiname(k, name=r.u30())
        if k in (RTQNAME_L, RTQNAME_LA):
            return Multiname(k)
        if k in (MULTINAME, MULTINAME_A):
            n = r.u30(); return Multiname(k, name=n, ns_set=r.u30())
        if k in (MULTINAME_L, MULTINAME_LA):
            return Multiname(k, ns_set=r.u30())
        if k == TYPENAME:
            b = r.u30(); return Multiname(k, base=b, params=tuple(r.u30() for _ in range(r.u30())))
        raise ValueError(f"bad multiname kind {k:#x}")
    multinames = [None] + pool(mn)

    methods = []
    for _ in range(r.u30()):
        pc = r.u30(); ret = r.u30()
        params = [r.u30() for _ in range(pc)]
        m = Method(params, ret, r.u30(), r.u8())
        if m.flags & HAS_OPTIONAL:
            m.options = [(r.u30(), r.u8()) for _ in range(r.u30())]
        if m.flags & HAS_PARAM_NAMES:
            m.param_names = [r.u30() for _ in range(pc)]
        methods.append(m)
    metadata = []
    for _ in range(r.u30()):
        name = r.u30()
        n = r.u30()
        keys = [r.u30() for _ in range(n)]
        vals = [r.u30() for _ in range(n)]
        metadata.append((name, list(zip(keys, vals))))
    count = r.u30()
    instances = []
    for _ in range(count):
        name, sup, flags = r.u30(), r.u30(), r.u8()
        pns = r.u30() if flags & CLASS_PROTECTED_NS else 0
        ifs = [r.u30() for _ in range(r.u30())]
        instances.append(Instance(name, sup, flags, pns, ifs, r.u30(), _traits(r)))
    classes = [Klass(r.u30(), _traits(r)) for _ in range(count)]
    scripts = [Script(r.u30(), _traits(r)) for _ in range(r.u30())]
    bodies = []
    for _ in range(r.u30()):
        b = Body(r.u30(), r.u30(), r.u30(), r.u30(), r.u30(), b"", [], [])
        b.code = r.raw(r.u30())
        b.exceptions = [[r.u30() for _ in range(5)] for _ in range(r.u30())]
        b.traits = _traits(r)
        bodies.append(b)
    if r.p != len(data):
        raise ValueError("ABC not fully read")
    return Abc(minor, major, ints, uints, doubles, strings, namespaces, ns_sets, multinames, methods, metadata,
               instances, classes, scripts, bodies)


def _wtraits(out: bytearray, traits: list[Trait]):
    out += u30(len(traits))
    for t in traits:
        out += u30(t.name)
        attrs = t.attrs | (ATTR_METADATA if t.metadata else 0)
        out.append((t.kind & 0xF) | (attrs << 4))
        if t.kind in (SLOT, CONST):
            out += u30(t.slot_id) + u30(t.type_name) + u30(t.vindex)
            if t.vindex:
                out.append(t.vkind)
        else:
            out += u30(t.slot_id) + u30(t.index)
        if attrs & ATTR_METADATA:
            out += u30(len(t.metadata)) + b"".join(u30(x) for x in t.metadata)


def serialize(a: Abc) -> bytes:
    o = bytearray(struct.pack("<HH", a.minor, a.major))

    def pool(items, enc):
        o.extend(u30(len(items) if len(items) > 1 else 0))
        for x in items[1:]:
            o.extend(enc(x))

    pool(a.ints, lambda v: u30(v & 0xFFFFFFFF))
    pool(a.uints, u30)
    pool(a.doubles, lambda v: struct.pack("<d", v))
    pool(a.strings, lambda s: (lambda b: u30(len(b)) + b)(s.encode("utf8", "surrogateescape")))
    pool(a.namespaces, lambda n: bytes([n[0]]) + u30(n[1]))
    pool(a.ns_sets, lambda s: u30(len(s)) + b"".join(u30(x) for x in s))

    def emn(m: Multiname):
        b = bytes([m.kind])
        if m.kind in (QNAME, QNAME_A):
            return b + u30(m.ns) + u30(m.name)
        if m.kind in (RTQNAME, RTQNAME_A):
            return b + u30(m.name)
        if m.kind in (RTQNAME_L, RTQNAME_LA):
            return b
        if m.kind in (MULTINAME, MULTINAME_A):
            return b + u30(m.name) + u30(m.ns_set)
        if m.kind in (MULTINAME_L, MULTINAME_LA):
            return b + u30(m.ns_set)
        return b + u30(m.base) + u30(len(m.params)) + b"".join(u30(x) for x in m.params)
    pool(a.multinames, emn)

    o += u30(len(a.methods))
    for m in a.methods:
        o += u30(len(m.params)) + u30(m.ret) + b"".join(u30(x) for x in m.params) + u30(m.name)
        o.append(m.flags)
        if m.flags & HAS_OPTIONAL:
            o += u30(len(m.options)) + b"".join(u30(v) + bytes([k]) for v, k in m.options)
        if m.flags & HAS_PARAM_NAMES:
            o += b"".join(u30(x) for x in m.param_names)
    o += u30(len(a.metadata))
    for name, items in a.metadata:
        o += u30(name) + u30(len(items)) + b"".join(u30(k) for k, _ in items) + b"".join(u30(v) for _, v in items)
    o += u30(len(a.instances))
    for i in a.instances:
        o += u30(i.name) + u30(i.super_name)
        o.append(i.flags)
        if i.flags & CLASS_PROTECTED_NS:
            o += u30(i.protected_ns)
        o += u30(len(i.interfaces)) + b"".join(u30(x) for x in i.interfaces) + u30(i.iinit)
        _wtraits(o, i.traits)
    for c in a.classes:
        o += u30(c.cinit)
        _wtraits(o, c.traits)
    o += u30(len(a.scripts))
    for s in a.scripts:
        o += u30(s.init)
        _wtraits(o, s.traits)
    o += u30(len(a.bodies))
    for b in a.bodies:
        o += u30(b.method) + u30(b.max_stack) + u30(b.locals) + u30(b.init_scope) + u30(b.max_scope)
        o += u30(len(b.code)) + b.code
        o += u30(len(b.exceptions)) + b"".join(u30(x) for e in b.exceptions for x in e)
        _wtraits(o, b.traits)
    return bytes(o)


# ---------------------------------------------------------------------------------------------- code ----
# operand kinds per opcode, as plugin/src/abc_code.cpp (AVM2 overview chapter 5): u8, u30, s24, switch, debug
_U8, _U30, _S24, _SWITCH, _DEBUG = 1, 2, 3, 4, 5
_OPS: dict[int, tuple] = {op: () for op in (
    [0x01, 0x02, 0x03, 0x07, 0x09, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x23, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x30]
    + list(range(0x35, 0x3F)) + [0x47, 0x48, 0x50, 0x51, 0x52, 0x57, 0x64] + list(range(0x70, 0x79))
    + [0x81, 0x82, 0x83, 0x84, 0x85, 0x87, 0x88, 0x89, 0x90, 0x91, 0x93, 0x95, 0x96, 0x97]
    + list(range(0xA0, 0xB5)) + [0xC0, 0xC1, 0xC4, 0xC5, 0xC6, 0xC7] + list(range(0xD0, 0xD8)) + [0xF3])}
_OPS.update({op: (_U30,) for op in (
    [0x04, 0x05, 0x06, 0x08, 0x25, 0x2C, 0x2D, 0x2E, 0x2F, 0x31, 0x40, 0x41, 0x42, 0x49, 0x53, 0x55, 0x56,
     0x58, 0x59, 0x5A, 0x5D, 0x5E, 0x5F, 0x60, 0x61, 0x62, 0x63, 0x66, 0x67, 0x68, 0x6A, 0x6C, 0x6D, 0x6E, 0x6F,
     0x80, 0x86, 0x92, 0x94, 0xB2, 0xC2, 0xC3, 0xF0, 0xF1, 0xF2])})
_OPS.update({op: (_U30, _U30) for op in (0x32, 0x43, 0x44, 0x45, 0x46, 0x4A, 0x4C, 0x4E, 0x4F)})
_OPS.update({op: (_S24,) for op in range(0x0C, 0x1B)})
_OPS.update({0x24: (_U8,), 0x65: (_U8,), 0x1B: (_SWITCH,), 0xEF: (_DEBUG,)})


def decode(code: bytes) -> list[tuple[int, list[int]]]:
    """(opcode, operands) of every instruction; ValueError on an unknown opcode or a cut-off operand"""
    r = Reader(code)
    out = []
    while r.p < len(code):
        op = r.u8()
        kinds = _OPS.get(op)
        if kinds is None:
            raise ValueError(f"unknown opcode 0x{op:02X} at {r.p - 1}")
        args: list[int] = []
        for k in kinds:
            if k == _U8:
                args.append(r.u8())
            elif k == _U30:
                args.append(r.u30())
            elif k == _S24:
                args.append(int.from_bytes(r.raw(3), "little", signed=True))
            elif k == _SWITCH:
                args.append(int.from_bytes(r.raw(3), "little", signed=True))
                n = r.u30()
                args.append(n)
                args += [int.from_bytes(r.raw(3), "little", signed=True) for _ in range(n + 1)]
            else:
                args += [r.u8(), r.u30(), r.u8(), r.u30()]
        if r.p > len(code):
            raise ValueError("an operand runs past the end of the code")
        out.append((op, args))
    return out
