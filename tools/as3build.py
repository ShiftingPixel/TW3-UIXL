"""Compiles a folder of AS3 classes into an ABC file with FFDec (JPEXS, used as an external program).

FFDec's -importScript only replaces classes a SWF already has, so a stub SWF with an empty class for each .as file is
made first and the sources are compiled over it; then the ABC is taken out of FFDec's output. FFDec reports compile
errors but still writes a file with the stub left in place: a class whose constructor is still the stub's is an error.

The way is taken from dev-tools/build-as3.py of Smooth UI Remastered (MIT, https://github.com/exscape/SmoothUIRemastered).

The sources can import Flash's own classes and each other, not the game's (FFDec does not know them): code reaches
the game through untyped access (Object, *) and getDefinitionByName.

    python tools/as3build.py <source folder> <out.abc> [--ffdec <ffdec-cli.exe>] [--extern <folder>]

A mod is compiled with --extern runtime/src: it may use uixl.State, uixl.Log and so on, which UIXL adds at run time.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from tools import abcfile, paths  # noqa: E402

EMPTY_METHOD = bytes([0xD0, 0x30, 0x47])   # getlocal0, pushscope, returnvoid


def class_names(source: str) -> list[str]:
    out = []
    for root, _, files in os.walk(source):
        for f in files:
            if f.endswith(".as"):
                rel = os.path.relpath(os.path.join(root, f), source)[:-3]
                out.append(rel.replace(os.sep, "."))
    return sorted(out)


def _u30(v: int) -> bytes:
    return abcfile.u30(v)


def _string(text: str) -> bytes:
    data = text.encode()
    return _u30(len(data)) + data


def stub_abc(names: list[str]) -> bytes:
    """An ABC with an empty class (extending Object) for each qualified name"""
    split = [name.rpartition(".")[::2] for name in names]
    strings = list(dict.fromkeys(["", "Object", *(p for p, _ in split), *(n for _, n in split)]))
    si = {t: i + 1 for i, t in enumerate(strings)}
    namespaces = list(dict.fromkeys(["", *(p for p, _ in split)]))
    ni = {p: i + 1 for i, p in enumerate(namespaces)}
    multinames = [("", "Object"), *split]
    count = len(names)
    methods = 3 * count   # per class: instance init (i), class init (count + i), script init (2 * count + i)
    abc = struct.pack("<HH", 16, 46)
    abc += _u30(0) * 3
    abc += _u30(len(strings) + 1) + b"".join(map(_string, strings))
    abc += _u30(len(namespaces) + 1) + b"".join(bytes([abcfile.PACKAGE_NS]) + _u30(si[p]) for p in namespaces)
    abc += _u30(0)
    abc += _u30(len(multinames) + 1) + b"".join(bytes([abcfile.QNAME]) + _u30(ni[p]) + _u30(si[n]) for p, n in multinames)
    abc += _u30(methods) + (_u30(0) * 3 + b"\0") * methods
    abc += _u30(0)
    abc += _u30(count)
    abc += b"".join(_u30(i + 2) + _u30(1) + b"\0" + _u30(0) + _u30(i) + _u30(0) for i in range(count))
    abc += b"".join(_u30(count + i) + _u30(0) for i in range(count))
    abc += _u30(count) + b"".join(_u30(2 * count + i) + _u30(1) + _u30(i + 2) + bytes([abcfile.CLASS]) + _u30(0) + _u30(i)
                                  for i in range(count))
    abc += _u30(methods) + b"".join(_u30(m) + _u30(1) + _u30(1) + _u30(0) + _u30(1) + _u30(len(EMPTY_METHOD)) + EMPTY_METHOD
                                    + _u30(0) + _u30(0) for m in range(methods))
    return abc


def _tag(code: int, payload: bytes) -> bytes:
    if len(payload) < 0x3F:
        return struct.pack("<H", code << 6 | len(payload)) + payload
    return struct.pack("<HI", code << 6 | 0x3F, len(payload)) + payload


def stub_swf(names: list[str]) -> bytes:
    body = bytes([0x08, 0x00]) + struct.pack("<HH", 30 << 8, 1)
    body += _tag(69, struct.pack("<I", 0x08))   # FileAttributes: AS3
    body += _tag(82, struct.pack("<I", 1) + b"\0" + stub_abc(names))
    body += _tag(1, b"") + _tag(0, b"")
    return b"FWS" + bytes([15]) + struct.pack("<I", 8 + len(body)) + body


def swf_with_abcs(abcs: list[tuple[str, bytes]], main: str | None = None) -> bytes:
    """An uncompressed AS3 SWF with these DoABC blocks (name, abc) in order; main: the document class, if any"""
    body = bytes([0x00]) + struct.pack("<HH", 30 << 8, 1)   # empty frame rectangle, 30 fps, 1 frame
    body += _tag(69, struct.pack("<I", 0x08))                # FileAttributes: AS3
    for name, abc in abcs:
        body += _tag(82, struct.pack("<I", 1) + name.encode() + b"\0" + abc)
    if main:
        body += _tag(76, struct.pack("<HH", 1, 0) + main.encode() + b"\0")   # SymbolClass: 0 -> main
    body += _tag(1, b"") + _tag(0, b"")
    return b"FWS" + bytes([15]) + struct.pack("<I", 8 + len(body)) + body


def extract_abc(swf: bytes) -> bytes:
    body = zlib.decompress(swf[8:]) if swf[:1] in (b"C",) else swf[8:]
    p = (5 + 4 * (body[0] >> 3) + 7) // 8 + 4
    found = []
    while p + 2 <= len(body):
        h = struct.unpack_from("<H", body, p)[0]
        p += 2
        code, n = h >> 6, h & 0x3F
        if n == 0x3F:
            n = struct.unpack_from("<I", body, p)[0]
            p += 4
        if code == 82:
            end = body.index(b"\0", p + 4) + 1
            found.append(body[end:p + n])
        elif code == 72:
            found.append(body[p:p + n])
        p += n
        if code == 0:
            break
    if len(found) != 1:
        raise RuntimeError(f"expected one DoABC tag in FFDec's output, found {len(found)}")
    return found[0]


def empty_unreached(abc) -> int:
    """After the extern scripts are left out, their classes' code is still there though nothing can run it (the
    classes are defined elsewhere at run time). Every method the kept scripts cannot reach (script init, the classes
    they define, closures made by newfunction) gets the shortest body, returnvoid; the trait lists of classes they do
    not define are emptied. Indices stay. The same as empty_unreached in plugin/src/author.cpp. Returns how many
    bodies were emptied."""
    reach = [False] * len(abc.methods)
    done = [False] * len(abc.instances)
    todo = []

    def add(m):
        if 0 <= m < len(reach) and not reach[m]:
            reach[m] = True
            todo.append(m)

    def traits(ts):
        for t in ts:
            if t.kind in (abcfile.METHOD, abcfile.GETTER, abcfile.SETTER, abcfile.FUNCTION):
                add(t.index)
            elif t.kind == abcfile.CLASS and t.index < len(done) and not done[t.index]:
                done[t.index] = True
                add(abc.instances[t.index].iinit)
                add(abc.classes[t.index].cinit)
                traits(abc.instances[t.index].traits)
                traits(abc.classes[t.index].traits)

    for sc in abc.scripts:
        add(sc.init)
        traits(sc.traits)
    body = {b.method: b for b in abc.bodies}
    while todo:
        b = body.get(todo.pop())
        if b is None:
            continue
        for op, args in abcfile.decode(b.code):
            if op == 0x40 and args:      # newfunction
                add(args[0])
            elif op == 0x58 and args:    # newclass
                traits([abcfile.Trait(name=0, kind=abcfile.CLASS, index=args[0])])
    for k in range(len(abc.instances)):
        if not done[k]:
            abc.instances[k].traits = []
            abc.classes[k].traits = []
    emptied = 0
    for b in abc.bodies:
        if b.method < len(reach) and not reach[b.method]:
            b.code = bytes([0x47])       # returnvoid
            b.exceptions = []
            b.traits = []
            b.max_stack = 0
            b.max_scope = b.init_scope
            emptied += 1
    return emptied


def sources_hash(*folders: str | None) -> str:
    """sha256 of every .as file below the folders (path and content): the key of the compile cache"""
    import hashlib
    h = hashlib.sha256()
    for folder in folders:
        if not folder:
            continue
        for d, _, files in sorted(os.walk(folder)):
            for n in sorted(files):
                if n.endswith(".as"):
                    p = os.path.join(d, n)
                    h.update(os.path.relpath(p, folder).encode() + b"\0")
                    with open(p, "rb") as f:
                        h.update(f.read())
    return h.hexdigest()


CACHE = os.path.join(os.environ.get("LOCALAPPDATA", tempfile.gettempdir()), "uixl_compile_cache")


def compile_folder(source: str, ffdec: str, extern: str | None = None) -> bytes:
    """compile_uncached, but the result is kept by the hash of the sources: FFDec (Java) runs only when they changed"""
    key = os.path.join(CACHE, sources_hash(source) + "_" + sources_hash(extern) + ".abc")
    if os.path.isfile(key):
        with open(key, "rb") as f:
            return f.read()
    data = compile_uncached(source, ffdec, extern)
    os.makedirs(CACHE, exist_ok=True)
    with open(key, "wb") as f:
        f.write(data)
    return data


def compile_uncached(source: str, ffdec: str, extern: str | None = None) -> bytes:
    """extern: a folder of classes the code may use but that are defined elsewhere at run time (UIXL's runtime for a
    mod): compiled along, then their definitions (the script that defines each) are left out of the result"""
    own = class_names(source)
    ext = class_names(extern) if extern else []
    clash = set(own) & set(ext)
    if clash:
        raise RuntimeError(f"classes in both folders: {sorted(clash)}")
    names = sorted(own + ext)
    if not names:
        raise RuntimeError(f"no .as files in {source}")
    if not ffdec or not os.path.isfile(ffdec):
        raise RuntimeError("FFDec not found: set FFDEC in local_paths.json or UIXL_FFDEC, or pass --ffdec")
    with tempfile.TemporaryDirectory() as tmp:
        stub, out, scripts = os.path.join(tmp, "stub.swf"), os.path.join(tmp, "out.swf"), os.path.join(tmp, "scripts")
        with open(stub, "wb") as f:
            f.write(stub_swf(names))
        for name in names:
            src = os.path.join(source if name in own else extern, *name.split(".")) + ".as"
            dst = os.path.join(scripts, *name.split(".")) + ".as"
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(src, "rb") as a, open(dst, "wb") as b:
                b.write(a.read())
        r = subprocess.run([ffdec, "-importScript", stub, out, scripts], stdin=subprocess.DEVNULL,
                           capture_output=True, text=True, errors="replace")
        output = (r.stdout + r.stderr).strip()
        if r.returncode != 0 or not os.path.isfile(out):
            raise RuntimeError(f"FFDec failed (exit code {r.returncode}):\n{output}")
        with open(out, "rb") as f:
            data = extract_abc(f.read())
    abc = abcfile.parse(data)
    defined = sorted(abc.mn_full(i.name) for i in abc.instances)
    stubs = [abc.mn_full(i.name) for i in abc.instances if (b := abc.body_of(i.iinit)) and b.code == EMPTY_METHOD]
    if defined != names or stubs:
        raise RuntimeError(f"compile errors (defines {defined}; still stubs: {stubs}). FFDec says:\n{output or '(nothing)'}")
    if ext:
        # leave out the scripts that define the extern classes; their class entries stay (indices do not move) but
        # are never defined here, so at run time the names resolve to the real ones (UIXL's runtime block)
        def classes_of(script):
            return [abc.mn_full(abc.instances[t.index].name) for t in script.traits if t.kind == abcfile.CLASS]
        for sc in abc.scripts:
            names_here = classes_of(sc)
            if any(n in ext for n in names_here) and any(n in own for n in names_here):
                raise RuntimeError("a script defines own and extern classes together")
        abc.scripts = [sc for sc in abc.scripts if not any(n in ext for n in classes_of(sc))]
        empty_unreached(abc)
        data = abcfile.serialize(abc)
    return data


def main() -> int:
    args = sys.argv[1:]
    ffdec = paths.FFDEC
    if "--ffdec" in args:
        k = args.index("--ffdec")
        ffdec = args[k + 1]
        del args[k:k + 2]
    extern = None
    if "--extern" in args:
        k = args.index("--extern")
        extern = args[k + 1]
        del args[k:k + 2]
    if len(args) != 2:
        print(__doc__)
        return 2
    try:
        data = compile_folder(args[0], ffdec, extern)
    except RuntimeError as e:
        print(e)
        return 1
    with open(args[1], "wb") as f:
        f.write(data)
    print(f"wrote {args[1]} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
