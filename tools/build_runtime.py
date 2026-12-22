r"""Builds UIXL's runtime (package uixl, runtime\src) into runtime\uixl.abc and plugin\src\runtime_abc.cpp.

The .abc and the .cpp are in git, so the plugin builds without Java and FFDec. Both carry the hash of the sources
they were made from; the test `runtime` checks that it matches the sources (sources_hash()).

runtime\api.txt lists every public class and member with the runtime version that brought it. uixl-cli compile works
out from it which version a mod needs. The build adds what is new with the current VERSION; what mods may already use
never goes away, so a missing entry is an error.

    python tools/build_runtime.py            build (needs FFDec, see tools/paths.py)
    python tools/build_runtime.py --check    only check that runtime\uixl.abc and runtime_abc.cpp match the sources
"""
import hashlib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
from tools import abcfile, as3build, paths  # noqa: E402

SRC = os.path.join(ROOT, "runtime", "src")
ABC = os.path.join(ROOT, "runtime", "uixl.abc")
HASH = os.path.join(ROOT, "runtime", "uixl.abc.sha256")
API = os.path.join(ROOT, "runtime", "api.txt")
CPP = os.path.join(ROOT, "plugin", "src", "runtime_abc.cpp")


def sources_hash() -> str:
    """sha256 over the sources: relative path and text (line ends made the same, so git's conversion changes nothing)"""
    h = hashlib.sha256()
    for name in as3build.class_names(SRC):
        rel = name.replace(".", "/") + ".as"
        with open(os.path.join(SRC, *rel.split("/")), "rb") as f:
            text = f.read().replace(b"\r\n", b"\n")
        h.update(rel.encode() + b"\0" + text + b"\0")
    return h.hexdigest()


def runtime_version() -> str:
    with open(os.path.join(SRC, "uixl", "Hooks.as"), encoding="utf-8") as f:
        return re.search(r'VERSION:String = "([^"]+)"', f.read()).group(1)


def public_names(data: bytes) -> list[str]:
    """the public classes of an ABC and their public members: "uixl.Frame", "uixl.Frame.after\""""
    a = abcfile.parse(data)
    out = set()
    for inst, cls in zip(a.instances, a.classes):
        if a.namespaces[a.multinames[inst.name].ns][0] != abcfile.PACKAGE_NS:
            continue   # internal: for the runtime itself
        name = a.mn_full(inst.name)
        out.add(name)
        for t in inst.traits + cls.traits:
            if a.namespaces[a.multinames[t.name].ns][0] == abcfile.PACKAGE_NS:
                out.add(f"{name}.{a.mn_name(t.name)}")
    return sorted(out)


def read_api() -> dict[str, int]:
    with open(API, encoding="utf-8") as f:
        return {name: int(version) for name, version in (line.split() for line in f if line.strip())}


def api_problems(data: bytes, api: dict[str, int]) -> list[str]:
    have, now = set(public_names(data)), int(runtime_version())
    out = [f"runtime/api.txt: {n} is gone from the runtime, but mods may use it" for n in sorted(set(api) - have)]
    out += [f"runtime/api.txt: {n} is missing: python tools/build_runtime.py" for n in sorted(have - set(api))]
    out += [f"runtime/api.txt: {n} needs runtime {v}, but this is {now}" for n, v in sorted(api.items()) if v > now]
    return out


def _c_escape(data: bytes) -> str:
    out = []
    for b in data:
        c = chr(b)
        if c in '"\\':
            out.append("\\" + c)
        elif 32 <= b < 127 and c != "?":
            out.append(c)
        else:
            out.append(f"\\{b:03o}")
    return "".join(out)


def cpp_text(data: bytes, source_hash: str) -> str:
    lines = [
        "// Made by tools/build_runtime.py from runtime/src (do not edit): UIXL's runtime, package uixl, as ABC.",
        "#include \"uixl.hpp\"",
        "",
        "namespace uixl {",
        "",
        f"const char* const RUNTIME_VERSION = \"{runtime_version()}\";",
        f"const char* const RUNTIME_SOURCES_SHA256 = \"{source_hash}\";",
        f"static const uint8_t RUNTIME[{len(data)}] = {{",
    ]
    for i in range(0, len(data), 24):
        lines.append("    " + ", ".join(str(b) for b in data[i:i + 24]) + ",")
    lines += ["};", "", "Bytes runtime_abc() { return Bytes(RUNTIME, RUNTIME + sizeof RUNTIME); }", ""]
    lines.append("const std::map<std::string, int>& runtime_api() {")
    lines.append("    static const std::map<std::string, int> api = {")
    lines += [f'        {{"{n}", {v}}},' for n, v in sorted(read_api().items())]
    lines += ["    };", "    return api;", "}", ""]
    # the sources too: uixl-cli compile gives them to FFDec, so a mod can use uixl.Access, uixl.State, ...
    lines.append("std::vector<std::pair<std::string, std::string>> runtime_sources() {")
    lines.append("    return {")
    for name in as3build.class_names(SRC):
        rel = name.replace(".", "/") + ".as"
        with open(os.path.join(SRC, *rel.split("/")), "rb") as f:
            text = f.read().replace(b"\r\n", b"\n")
        lines.append(f'        {{"{rel}",')
        for part in text.splitlines(keepends=True):
            lines.append('         "' + _c_escape(part) + '"')
        lines[-1] += "},"
    lines += ["    };", "}", "", "}  // namespace uixl", ""]
    return "\n".join(lines)


def check() -> list[str]:
    """problems: the stored .abc, its hash file and the .cpp must belong to the current sources"""
    problems = []
    want = sources_hash()
    if not os.path.isfile(ABC) or not os.path.isfile(HASH):
        return ["runtime/uixl.abc is missing: python tools/build_runtime.py"]
    with open(HASH, encoding="utf-8") as f:
        stored = f.read().strip()
    if stored != want:
        problems.append("runtime/src changed since runtime/uixl.abc was built: python tools/build_runtime.py")
    with open(ABC, "rb") as f:
        data = f.read()
    problems += api_problems(data, read_api())
    if not os.path.isfile(CPP):
        problems.append("plugin/src/runtime_abc.cpp is missing")
    else:
        with open(CPP, encoding="utf-8") as f:
            if f.read() != cpp_text(data, stored):
                problems.append("plugin/src/runtime_abc.cpp does not match runtime/uixl.abc")
    return problems


def main() -> int:
    if "--check" in sys.argv:
        problems = check()
        print("\n".join(problems) or "runtime up to date")
        return 1 if problems else 0
    try:
        data = as3build.compile_folder(SRC, paths.FFDEC)
    except RuntimeError as e:
        print(e)
        return 1
    api = read_api()
    new = [n for n in public_names(data) if n not in api]
    api.update({n: int(runtime_version()) for n in new})
    problems = api_problems(data, api)
    if problems:
        print("\n".join(problems))
        return 1
    with open(API, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(f"{n} {v}\n" for n, v in sorted(api.items()))
    for n in new:
        print(f"new in runtime {api[n]}: {n}")
    h = sources_hash()
    with open(ABC, "wb") as f:
        f.write(data)
    with open(HASH, "w", encoding="utf-8", newline="\n") as f:
        f.write(h + "\n")
    with open(CPP, "w", encoding="utf-8", newline="\n") as f:
        f.write(cpp_text(data, h))
    print(f"runtime {runtime_version()}: {len(data)} bytes, sources {h[:12]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
