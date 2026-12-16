"""Tools for mod authors: uixl-cli compile, new, check, schema.

compile: the same ABC as tools/as3build.py for tests/mods/modHookA (FFDec with the runtime as extern), a compile
error and the package uixl are errors. new + compile + check: a skeleton for wrap, after and add compiles and passes
the checks against the game; a typo in its YAML fails them. schema: the YAMLs of tests/mods, of the report case
and of the skeleton pass it; a typo in the file, the class or a top-level key is caught.
"""
import json
import os
import shutil
import subprocess
import sys

import jsonschema

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
from tools import abcfile, as3build, paths  # noqa: E402

H = "red.game.witcher3.hud."


def cli(*args, cwd=None) -> subprocess.CompletedProcess:
    return subprocess.run([paths.CLI, *args], capture_output=True, text=True, errors="replace", cwd=cwd)


def plain(v):
    """uixl-cli yaml writes a tagged value as {"!tag": value}; VS Code sees the value"""
    if isinstance(v, dict):
        if len(v) == 1 and next(iter(v)).startswith("!"):
            return plain(next(iter(v.values())))
        return {k: plain(x) for k, x in v.items()}
    if isinstance(v, list):
        return [plain(x) for x in v]
    return v


def yaml_docs(path: str) -> list:
    r = cli("yaml", path)
    return [plain(d) for d in json.loads(r.stdout)] if r.returncode == 0 else []


def run() -> tuple[list[str], str]:
    if not paths.GAME:
        return ["the game was not found"], ""
    if not paths.FFDEC or not os.path.isfile(paths.FFDEC):
        return [], "skipped: FFDec not found"
    p: list[str] = []
    work = os.path.join(paths.WORK, "author")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    ff = ["--ffdec", paths.FFDEC]

    # compile: the same ABC as the Python way
    src = os.path.join(HERE, "mods", "modHookA", "src")
    out = os.path.join(work, "hooka.swf")
    r = cli("compile", src, out, *ff)
    if r.returncode or not os.path.isfile(out):
        p.append(f"compile modHookA: {r.stdout}{r.stderr}")
    else:
        with open(out, "rb") as f:
            got = abcfile.parse(as3build.extract_abc(f.read()))
        want = abcfile.parse(as3build.compile_folder(src, paths.FFDEC, os.path.join(ROOT, "runtime", "src")))
        # the same code; FFDec orders the pools by the stub, which is written another way, so pool indices (and with
        # them operand bytes and jump distances) may differ: compare each body's instructions by their opcodes
        def ops(abc):
            return sorted(bytes(op for op, _ in abcfile.decode(b.code)) for b in abc.bodies)
        same = (sorted(map(got.mn_full, (i.name for i in got.instances))) ==
                sorted(map(want.mn_full, (i.name for i in want.instances))) and
                ops(got) == ops(want) and
                sorted(got.strings) == sorted(want.strings) and len(got.scripts) == len(want.scripts))
        if not same:
            p.append("compile: the ABC differs from tools/as3build.py's")
    bad = os.path.join(work, "bad", "mods", "bad")
    os.makedirs(bad)
    with open(os.path.join(bad, "Bad.as"), "w") as f:
        f.write("package mods.bad { public class Bad { public static function f():void { if ( } } }\n")
    r = cli("compile", os.path.join(work, "bad"), os.path.join(work, "bad.swf"), *ff)
    if r.returncode != 1 or "compile errors" not in r.stdout or os.path.join("bad", "mods", "bad", "Bad.as") not in r.stdout:
        p.append(f"compile with a syntax error: expected 'compile errors' naming Bad.as, got {r.stdout.strip()}")
    own = os.path.join(work, "own", "uixl")
    os.makedirs(own)
    with open(os.path.join(own, "Hooks.as"), "w") as f:
        f.write("package uixl { public class Hooks { } }\n")
    r = cli("compile", os.path.join(work, "own"), os.path.join(work, "own.swf"), *ff)
    if r.returncode != 1 or "package uixl" not in r.stdout:
        p.append(f"compile of a class in uixl: expected an error, got {r.stdout.strip()}")

    # new, compile, check
    mods = os.path.join(work, "Mods")
    mod = os.path.join(mods, "modDemo")
    for args in (("hud", H + "HudModuleManager", "FindModuleByName", "--kind", "wrap"),
                 ("hud", H + "Hud", "configUI"),
                 ("hud", H + "Hud", "demoPing", "--kind", "add")):
        r = cli("new", *args, "--out", mod)
        if r.returncode:
            p.append(f"new {' '.join(args)}: {r.stdout}{r.stderr}")
    yaml = os.path.join(mod, "uixl", "demo.yaml")
    source = os.path.join(mod, "src", "mods", "demo", "Demo.as")
    text = open(source, encoding="utf-8").read() if os.path.isfile(source) else ""
    for want in ("wrapFindModuleByName(self:Object, original:Function, arg1:String):Object", "return original(arg1);",
                 "afterConfigUI(self:Object):void", "demoPing(self:Object, ... args):*"):
        if want not in text:
            p.append(f"new: {want!r} not in Demo.as")
    with open(yaml, "a", encoding="utf-8") as f:   # what new printed for the second and third hook
        f.write(f"      {H}Hud:\r\n        configUI: !after mods.demo.Demo.afterConfigUI\r\n"
                "        demoPing: !add mods.demo.Demo.demoPing\r\n")
    r = cli("new", "hud", H + "Hud", "configUI", "--out", mod)
    if r.returncode != 1 or "already" not in r.stdout:
        p.append(f"new twice: expected an error, got {r.stdout.strip()}")
    r = cli("compile", "src", os.path.join("uixl", "demo.swf"), *ff, cwd=mod)
    if r.returncode:
        p.append(f"compile of the skeleton: {r.stdout}{r.stderr}")
    r = cli("check", mod)
    if r.returncode or "modDemo: OK" not in r.stdout or "ERRORS: 0" not in r.stdout:
        p.append(f"check of the skeleton: {r.stdout[-1500:]}{r.stderr}")
    if os.path.exists(os.path.join(mods, "mod00000_UIXL")):
        p.append("check wrote mod00000_UIXL")
    docs_ok = yaml_docs(yaml)
    with open(yaml, "a", encoding="utf-8") as f:
        f.write("        confgUI: !after mods.demo.Demo.afterConfigUI\r\n")
    r = cli("check", mod)
    if r.returncode != 1 or "did you mean configUI" not in r.stdout:
        p.append(f"check with a typo: expected an error, got {r.stdout[-800:]}")

    # new on places inside a method: filter and set; kinds that do not fit the place are refused
    inner = os.path.join(mods, "modInner")
    for args, want in ((("showAnimation read SHOW_ANIM_OFFSET", "--kind", "filter"), "filterSHOW_ANIM_OFFSET(self:Object, target:Object, value:*):*"),
                       (("showAnimation const 30", "--kind", "set"), "showAnimation const 30: !set 30"),
                       (("showAnimation", "--kind", "filter"), "filter is for a place inside a method"),
                       (("showAnimation read X", "--kind", "after"), "'read' takes filter")):
        r = cli("new", "panel_inventory", "red.core.CoreMenu", *args, "--out", inner)
        files = [os.path.join(inner, "src", "mods", "inner", "Inner.as"), os.path.join(inner, "uixl", "inner.yaml")]
        found = r.stdout + "".join(open(f, encoding="utf-8").read() for f in files if os.path.isfile(f))
        if want not in found:
            p.append(f"new {args[0]!r} --kind {args[2]}: expected {want!r}; {r.stdout}{r.stderr}")
    # compile: a package that does not match the path (only in case) is named, not only "compile errors"
    wrong = os.path.join(work, "wrongcase")
    os.makedirs(os.path.join(wrong, "mods", "wrongcase"), exist_ok=True)
    with open(os.path.join(wrong, "mods", "wrongcase", "Wrong.as"), "w", encoding="utf-8") as f:
        f.write("package mods.wrongCase\n{\n\tpublic class Wrong\n\t{\n\t}\n}\n")
    r = cli("compile", wrong, os.path.join(work, "wrong.swf"), *ff)
    if r.returncode == 0 or "declares mods.wrongCase.Wrong" not in r.stdout:
        p.append(f"compile with a package in the wrong case: {r.stdout}{r.stderr}")

    # unpack by name: the UI file as the game reads it, for FFDec (docs/modding/01-getting-started.md)
    # (a folder of that name in the current folder is not the file)
    os.makedirs(os.path.join(work, "hud"), exist_ok=True)
    r = subprocess.run([paths.CLI, "unpack", "hud", os.path.join(work, "hud.swf")], capture_output=True, text=True, cwd=work)
    if r.returncode or not os.path.isfile(os.path.join(work, "hud.swf")):
        p.append(f"unpack hud: {r.stdout}{r.stderr}")

    # schema
    schema_path = os.path.join(work, "uixl.schema.json")
    r = cli("schema", schema_path)
    if r.returncode:
        return p + [f"schema: {r.stdout}{r.stderr}"], ""
    with open(schema_path, encoding="utf-8") as f:
        v = jsonschema.Draft7Validator(json.load(f))
    good = [os.path.join(HERE, "mods", "modHookA", "uixl", "hooks.yaml"),
            os.path.join(HERE, "mods", "modHookB", "uixl", "hooks.yaml"),
            os.path.join(HERE, "cases", "report", "Mods", "modAlpha", "uixl", "hooks.yaml"),
            os.path.join(HERE, "cases", "report", "Mods", "modBeta", "uixl", "hooks.yaml")]
    # the example mods' YAML too: every key a mod may use (texture, $requires, $if, ...) must be valid there
    examples = os.path.join(HERE, "..", "examples")
    for m in sorted(os.listdir(examples)):
        u = os.path.join(examples, m, "uixl")
        if m.startswith("mod") and os.path.isdir(u):
            good += [os.path.join(u, f) for f in sorted(os.listdir(u)) if f.endswith((".yaml", ".yml"))]
    for path in good:
        for d in yaml_docs(path):
            for e in v.iter_errors(d):
                p.append(f"schema: {os.path.relpath(path, HERE)}: {e.message}")
    for d in docs_ok:
        for e in v.iter_errors(d):
            p.append(f"schema: the skeleton's YAML: {e.message}")

    # schema --vscode: schema and settings.json in <folder>\.vscode; an existing settings.json stays as it is
    vs = os.path.join(work, "vscode")
    shutil.rmtree(vs, ignore_errors=True)
    r = cli("schema", "--vscode", vs)
    settings = os.path.join(vs, ".vscode", "settings.json")
    if r.returncode or not os.path.isfile(os.path.join(vs, ".vscode", "uixl.schema.json")) or not os.path.isfile(settings):
        p.append(f"schema --vscode: {r.stdout}{r.stderr}")
    else:
        with open(settings, encoding="utf-8") as f:
            st = json.load(f)
        if "!wrap scalar" not in st.get("yaml.customTags", []) or not any(
                "**/uixl/*.yaml" in g for g in st.get("yaml.schemas", {}).values()):
            p.append(f"schema --vscode: settings.json: {st}")
        with open(settings, "w", encoding="utf-8") as f:
            f.write("{}\n")
        r = cli("schema", "--vscode", vs)
        with open(settings, encoding="utf-8") as f:
            kept = f.read()
        if r.returncode or kept != "{}\n" or "not changed" not in r.stdout:
            p.append(f"schema --vscode with a settings.json: {r.stdout}{r.stderr}")
    typos = {
        "file": {"$code": "x.swf", "swf": {"hdu": {"class": {H + "Hud": {"configUI": "a.B.c"}}}}},
        "class": {"$code": "x.swf", "swf": {"hud": {"class": {H + "Hudd": {"configUI": "a.B.c"}}}}},
        "key": {"$cod": "x.swf", "swf": {"hud": {"class": {H + "Hud": {"configUI": "a.B.c"}}}}},
        "access": {"$code": "x.swf", "swf": {"hud": {"access": [H + "Nope"]}}},
        "texture": {"swf": {"panel_meditation_clock": {"texture": {"panel-meditation-clock_xx.dds": "a.png"}}}},
        "$if": {"$if": {"mood": "modA"}, "swf": {}},
        "$if list": {"$if": [{"mod": "modA"}, {"any": {"mod": "modB"}}], "swf": {}},
    }
    for what, doc in typos.items():
        if not list(v.iter_errors(doc)):
            p.append(f"schema: a typo in the {what} is not caught")
    # a texture name without the {...} of the game's export (it changes with a patch) is valid
    plain = {"swf": {"panel_meditation_clock": {"texture": {"panel-meditation-clock_ifd.dds": "a.png"}}}}
    if list(v.iter_errors(plain)):
        p.append("schema: a texture name without {...} is refused")
    return p, f"compile, new, check, schema ({os.path.getsize(schema_path) // 1024} KB)"


if __name__ == "__main__":
    probs, note = run()
    print(note)
    for x in probs:
        print("FAIL " + x)
    sys.exit(1 if probs else 0)
