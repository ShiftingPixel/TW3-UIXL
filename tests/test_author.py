"""The tools for mod authors: uixl-cli compile (what it takes over, the runtime version a mod needs, its errors), new and
check, schema."""
import json
import os
import re
import shutil
from concurrent.futures import ThreadPoolExecutor

import jsonschema

from cli import cli, missing, paths, read, write
from tools import abcfile, as3build

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(paths.WORK, "author")
H = "red.game.witcher3.hud."
BAD = "package mods.bad { public class Bad { public static function f():void { if ( } } }\n"
UNKNOWN = """package mods.a { public class A { public static function f(self:Object):void {
Tpyo.x(); trace(getTimer()); var g:Function = function():void { inClosure(); }; g(); } } }
"""
KNOWN = """package mods.a {
import flash.display.Sprite;
import flash.utils.getTimer;
import other.Thing;
import uixl.State;
public class A extends Sprite {
    private static var count:int = 1;
    internal var own:int = 2;
    public static function f(self:Object, ...rest):void {
        var local:int = 1;
        var g:Function = function(n:int):void { local += n + count; hidden(); trace(local, NaN, arguments.length); };
        try { g(getTimer()); } catch (e:Error) { trace(e.message, isNaN(1), parseInt("1"), undefined); }
        with (self) { member = 1; g = function():void { member = 2; }; }
        g = function again(n:int):void { if (n > 0) again(n - 1); };
        for each (var each1:Object in rest) { State.of(each1).x = Math.PI; }
        trace(new Helper().v, Thing.x);
    }
    private static function hidden():void { }
    public function show():void { own = 3; addChild(new Sprite()); stage.focus = null; var c:Class = A; trace(c, numChildren, name, constructor, hasOwnProperty("x")); }
} }
class Helper { public var v:int = 1; }
"""
NEEDS = [   # a mod's code, more options, the runtime version the mod needs
    ("Plain", "State.of(self).x = 1;", (), 1),
    ("Member", "Frame.after(null, 5, null);", (), 3),
    ("Argument", "Place.follow(null, [], Place.BELOW);", (), 3),   # the member is older, an array is new
    ("Given", "State.of(self).x = 1;", ("--runtime", "3"), 3),
]
REFUSED = [   # name, file, text, more options, what the error says
    ("syntax", "mods/bad/Bad.as", BAD, (), ["compile errors", os.path.join("syntax", "mods", "bad", "Bad.as")]),
    ("silent", "mods/bad/Bad.as", BAD, ("--ffdec", os.path.join(WORK, "silent.bat")), ["FFDec gave no reason"]),
    ("own", "uixl/Hooks.as", "package uixl { public class Hooks { } }\n", (), ["package uixl"]),
    ("case", "mods/wrongcase/Wrong.as", "package mods.wrongCase\n{\n\tpublic class Wrong\n\t{\n\t}\n}\n", (), ["declares mods.wrongCase.Wrong"]),
    ("unknown", "mods/a/A.as", UNKNOWN, (), ["mods.a.A.f: Tpyo is not defined", "mods.a.A.f: getTimer is not defined",
                                             "mods.a.A.f: inClosure is not defined"]),
    ("import", "mods/a/A.as", "package mods.a { public class A { public static function f():void { new B(); } } }\n", (),
     ["mods.a.A.f: B is not defined (import mods.b.B is missing)"]),
    ("base", "mods/a/A.as", "package mods.a { import other.Base; public class A extends Base { } }\n", (), ["base class other.Base"]),
    ("newer", "mods/a/A.as", "package mods.a { public class A { } }\n", ("--runtime", "99"), ["--runtime"]),
]


def compile_src(src: str, out: str, *more: str):
    return cli("compile", src, out, *(() if "--ffdec" in more else ("--ffdec", paths.FFDEC)), *more)


def abc_of(swf: str) -> abcfile.Abc:
    with open(swf, "rb") as f:
        return abcfile.parse(as3build.extract_abc(f.read()))


def run() -> tuple[list[str], str]:
    shutil.rmtree(WORK, ignore_errors=True)
    write(os.path.join(WORK, "silent.bat"), '@copy /y "%~2" "%~3" >nul\n')   # an FFDec that hands back the stub and says nothing
    jobs = [only_its_own, internal_class, known_names, new_and_check, new_places, schema]
    jobs += [lambda n=n: needs(*n) for n in NEEDS] + [lambda r=r: refused(*r) for r in REFUSED]
    with ThreadPoolExecutor(max_workers=6) as pool:   # each has its own folder; FFDec takes most of the time
        return [x for p in pool.map(lambda job: job(), jobs) for x in p], "compile, runtime version, errors, new, check, schema"


def only_its_own() -> list[str]:
    """a mod's .swf defines its own classes only, and names nothing of the runtime that its code does not use"""
    src, swf = os.path.join(HERE, "mods", "modHookA", "src"), os.path.join(WORK, "hooka.swf")
    p = missing("compile modHookA", compile_src(src, swf))
    if p:
        return p
    a, own = abc_of(swf), as3build.class_names(src)
    defined = [a.mn_full(i.name) for i in a.instances]
    text = "".join(read(os.path.join(src, *n.split(".")) + ".as") for n in own)
    extra = [n for n in {a.mn_full(i) for i in range(1, len(a.multinames))} if n.startswith("uixl.") and n.rpartition(".")[2] not in text]
    return [] if defined == own and not extra else [f"compile modHookA: defines {defined}, names {extra}"]


def internal_class() -> list[str]:
    """an internal class is looked up where it is defined, also by a class that FFDec compiles before it (by name)"""
    src, swf = os.path.join(WORK, "internal"), os.path.join(WORK, "internal.swf")
    write(os.path.join(src, "mods", "inner", "Tool.as"),
          "package mods.inner { internal class Tool { public static function twice(n:int):int { return 2 * n; } } }\n")
    write(os.path.join(src, "mods", "inner", "Main.as"),
          "package mods.inner { public class Main { public static function f(self:Object):int { return Tool.twice(2); } } }\n")
    p = missing("compile an internal class", compile_src(src, swf))
    if p:
        return p
    a = abc_of(swf)
    kinds = {a.namespaces[m.ns][0] for i, m in enumerate(a.multinames) if i and m.ns and a.mn_full(i) == "mods.inner.Tool"}
    return [] if kinds == {abcfile.PACKAGE_INTERNAL_NS} else [f"an internal class: its name is in the namespaces {kinds}"]


def known_names() -> list[str]:
    """every way to use a name that is defined compiles; a class of another package is a warning"""
    write(os.path.join(WORK, "known", "mods", "a", "A.as"), KNOWN)
    r = compile_src(os.path.join(WORK, "known"), os.path.join(WORK, "known.swf"))
    p = missing("compile known names", r, "warning: mods.a.A.f: other.Thing is not in the source folder")
    return p + ([] if r.stdout.count("warning:") == 1 else ["compile known names: more than one warning: " + r.stdout])


def needs(name: str, body: str, more: tuple, version: int) -> list[str]:
    folder = os.path.join(WORK, "needs" + name, "Mods", "mod" + name)
    swf = os.path.join(folder, "uixl", "x.swf")
    write(os.path.join(folder, "src", "mods", "x", name + ".as"),
          f"package mods.x {{\nimport uixl.Frame;\nimport uixl.Place;\nimport uixl.State;\npublic class {name} {{\n"
          f"public static function afterConfigUI(self:Object):void {{ {body} }}\n}} }}\n")
    write(os.path.join(folder, "uixl", "x.yaml"),
          f"$code: x.swf\nswf:\n  hud:\n    class:\n      {H}Hud:\n        configUI: !after mods.x.{name}.afterConfigUI\n")
    p = missing(f"compile {name}", compile_src(os.path.join(folder, "src"), swf, *more), f"needs runtime {version})") or \
        missing(f"check {name}", cli("check", folder))
    if p or name != "Member":
        return p
    with open(swf, "rb") as f:   # the same mod for a runtime there is not yet
        data = f.read()
    with open(swf, "wb") as f:
        f.write(data.replace(b"Runtime3", b"Runtime9"))
    p = missing("check of a mod for runtime 9", cli("check", folder), "needs a newer UIXL (runtime 9", code=1)
    out = os.path.join(WORK, "notice")
    cli("build", "--mods", os.path.dirname(folder), "--out", out, "--force")
    notice = "UIXL is too old for modMember. Please update UIXL."
    return p + ([] if notice in read(os.path.join(out, "content", "scripts", "local", "uixl.ws")) else [f"uixl.ws does not say {notice!r}"])


def refused(name: str, file: str, text: str, more: tuple, wanted: list[str]) -> list[str]:
    write(os.path.join(WORK, name, *file.split("/")), text)
    if name == "import":
        write(os.path.join(WORK, name, "mods", "b", "B.as"), "package mods.b { public class B { } }\n")
    return missing(f"compile, {name}", compile_src(os.path.join(WORK, name), os.path.join(WORK, name + ".swf"), *more), *wanted, code=1)


def new_and_check() -> list[str]:
    """a skeleton with a wrap, an after and an add compiles and passes the check; a typo in its YAML does not"""
    mod = os.path.join(WORK, "new", "modDemo")
    yaml, p = os.path.join(mod, "uixl", "demo.yaml"), []
    for args in ((H + "HudModuleManager", "FindModuleByName", "--kind", "wrap"), (H + "Hud", "configUI"), (H + "Hud", "demoPing", "--kind", "add")):
        p += missing("new " + " ".join(args), cli("new", "hud", *args, "--out", mod))
    source = read(os.path.join(mod, "src", "mods", "demo", "Demo.as"))
    p += [f"new: Demo.as has no {w}" for w in ("wrapFindModuleByName(self:Object, original:Function, arg1:String):Object", "return original(arg1);",
                                              "afterConfigUI(self:Object):void", "demoPing(self:Object, ... args):*") if w not in source]
    hooks = read(yaml) + (f"      {H}Hud:\r\n        configUI: !after mods.demo.Demo.afterConfigUI\r\n"   # as new printed them
                          "        demoPing: !add mods.demo.Demo.demoPing\r\n")
    write(yaml, hooks)
    p += missing("new twice", cli("new", "hud", H + "Hud", "configUI", "--out", mod), "already", code=1)
    p += missing("compile the skeleton", cli("compile", "src", os.path.join("uixl", "demo.swf"), "--ffdec", paths.FFDEC, cwd=mod))
    p += missing("check the skeleton", cli("check", mod), "modDemo: OK", "ERRORS: 0")
    if os.path.exists(os.path.join(os.path.dirname(mod), "mod00000_UIXL")):
        p.append("check wrote mod00000_UIXL")
    write(yaml, hooks + "        confgUI: !after mods.demo.Demo.afterConfigUI\r\n")
    return p + missing("check with a typo", cli("check", mod), "did you mean configUI", code=1)


def new_places() -> list[str]:
    """new on places inside a method; kinds that do not fit the place are refused"""
    mod, p = os.path.join(WORK, "places", "modInner"), []
    for key, kind, want in (("showAnimation read SHOW_ANIM_OFFSET", "filter", "filterSHOW_ANIM_OFFSET(self:Object, target:Object, value:*):*"),
                            ("showAnimation const 30", "set", "showAnimation const 30: !set 30"),
                            ("showAnimation", "filter", "filter is for a place inside a method"),
                            ("showAnimation read X", "after", "'read' takes filter")):
        r = cli("new", "panel_inventory", "red.core.CoreMenu", key, "--kind", kind, "--out", mod)
        if want not in r.stdout + read(os.path.join(mod, "src", "mods", "inner", "Inner.as")) + read(os.path.join(mod, "uixl", "inner.yaml")):
            p.append(f"new {key!r} --kind {kind}: expected {want!r}; {r.stdout}{r.stderr}")
    return p


def untagged(v):
    """uixl-cli yaml writes a tagged value as {"!tag": value}; VS Code sees the value"""
    if isinstance(v, dict):
        if len(v) == 1 and next(iter(v)).startswith("!"):
            return untagged(next(iter(v.values())))
        return {k: untagged(x) for k, x in v.items()}
    return [untagged(x) for x in v] if isinstance(v, list) else v


def schema() -> list[str]:
    """the schema for VS Code takes the YAML of the examples and test mods, and catches a typo in every part"""
    path = os.path.join(WORK, "vscode", ".vscode", "uixl.schema.json")
    p = missing("schema --vscode", cli("schema", "--vscode", os.path.join(WORK, "vscode")))
    settings = os.path.join(os.path.dirname(path), "settings.json")
    if p or not os.path.isfile(path) or not re.search(r"!wrap scalar[\s\S]*\*\*/uixl/\*\.yaml|\*\*/uixl/\*\.yaml[\s\S]*!wrap scalar", read(settings)):
        return p + [f"schema --vscode: settings.json: {read(settings)[:500]}"]
    write(settings, "{}\n")
    p += missing("schema --vscode with a settings.json", cli("schema", "--vscode", os.path.join(WORK, "vscode")), "not changed")
    if read(settings) != "{}\n":
        p.append("schema --vscode changed the player's settings.json")
    v = jsonschema.Draft7Validator(json.loads(read(path)))
    good = [os.path.join(d, f) for top in ("mods", os.path.join("cases", "report"), os.path.join("..", "examples"))
            for d, _, files in os.walk(os.path.join(HERE, top)) for f in files if f.endswith(".yaml")]
    for file in good:
        for doc in json.loads(cli("yaml", file).stdout):
            p += [f"schema: {os.path.relpath(file, HERE)}: {e.message}" for e in v.iter_errors(untagged(doc))]

    def hooks(file="hud", cls=H + "Hud", **top):
        return {"$code": "x.swf", "swf": {file: {"class": {cls: {"configUI": "a.B.c"}}}}, **top}

    def texture(name):
        return {"swf": {"panel_meditation_clock": {"texture": {name: "a.png"}}}}
    for what, doc, valid in (("a texture name without the {...} of the game's export", texture("panel-meditation-clock_ifd.dds"), True),
                             ("a typo in a texture", texture("panel-meditation-clock_xx.dds"), False),
                             ("a typo in the file", hooks(file="hdu"), False),
                             ("a typo in the class", hooks(cls=H + "Hudd"), False),
                             ("a typo in a key", hooks(**{"$cod": "x.swf"}), False),
                             ("a typo in access", {"$code": "x.swf", "swf": {"hud": {"access": [H + "Nope"]}}}, False),
                             ("a typo in $if", hooks(**{"$if": {"mood": "modA"}}), False),
                             ("a mapping for any in $if", hooks(**{"$if": [{"mod": "modA"}, {"any": {"mod": "modB"}}]}), False)):
        if v.is_valid(doc) != valid:
            p.append(f"schema: {what} is {'refused' if valid else 'not caught'}")
    return p
