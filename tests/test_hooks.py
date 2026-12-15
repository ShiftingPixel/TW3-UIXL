"""Hooks into a UI file: uixl-cli patch on the game's hud.redswf with the two mods of tests/mods.

Checks the written file: it reads back, the trampolines are as hooks.cpp describes (old name with the old attributes
and signature, the original renamed into a private namespace without override, the chain in load order), the blocks
come in the order game, runtime, mods; the error cases; FFDec decompiles the result (when FFDec is there).
"""
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)
from tools import abcfile as A, paths  # noqa: E402
import hookmods as G  # noqa: E402
import test_redswf  # noqa: E402

HUD = "red.game.witcher3.hud."
HOOKS = [   # in load order: A's hooks first
    (HUD + "Hud.configUI", "after", G.A, "mods.hooka.HookA.afterHudConfig"),
    (HUD + "HudModuleManager.FindModuleByName", "wrap", G.A, "mods.hooka.HookA.wrapFind"),
    (HUD + "modules.HudModuleBase.configUI", "after", G.A, "mods.hooka.HookA.afterModuleConfig"),
    (HUD + "Hud.configUI", "before", G.B, "mods.hookb.HookB.beforeHudConfig"),
    (HUD + "Hud.configUI", "after", G.B, "mods.hookb.HookB.afterHudConfig"),
    (HUD + "Hud.configUI", "after", G.B, "mods.hookb.HookB.doesNotExist"),
    (HUD + "HudModuleManager.FindModuleByName", "wrap", G.B, "mods.hookb.HookB.wrapFind"),
    (HUD + "HudModuleManager.FindModuleByFilename", "wrap", G.B, "mods.hookb.HookB.wrapFindFile"),
]


def doabc_blocks(redswf: bytes) -> list[tuple[str, bytes]]:
    """(name, abc) of each DoABC tag, from the file uixl-cli wrote"""
    work = os.path.join(paths.WORK, "hooks")
    src, swf = os.path.join(work, "x.redswf"), os.path.join(work, "x.swf")
    with open(src, "wb") as f:
        f.write(redswf)
    subprocess.run([paths.CLI, "unpack", src, swf], capture_output=True, check=True)
    with open(swf, "rb") as f:
        data = f.read()
    body = data[8:]
    p = (5 + 4 * (body[0] >> 3) + 7) // 8 + 4
    out = []
    while p + 2 <= len(body):
        h = struct.unpack_from("<H", body, p)[0]
        p += 2
        code, n = h >> 6, h & 0x3F
        if n == 0x3F:
            n = struct.unpack_from("<I", body, p)[0]
            p += 4
        if code == 82:
            end = body.index(b"\0", p + 4)
            out.append((body[p + 4:end].decode(), body[end + 1:p + n]))
        p += n
        if code == 0:
            break
    return out


def patch(base: str, out: str, hooks, mods) -> subprocess.CompletedProcess:
    args = [paths.CLI, "patch", base, out]
    for m in mods:
        args += ["--mod", m, G.abc(m)]
    for target, kind, mod, fn in hooks:
        args += ["--hook", f"{target}={kind}:{mod}:{fn}"]
    return subprocess.run(args, capture_output=True, text=True)


def trait(a: A.Abc, cls: str, name: str) -> A.Trait | None:
    inst = a.instances[a.class_index(cls)]
    return next((t for t in inst.traits if t.kind == A.METHOD and a.mn_name(t.name) == name), None)


def run() -> list[str]:
    if not paths.GAME:
        return ["the game was not found"]
    p: list[str] = G.check()
    work = os.path.join(paths.WORK, "hooks")
    os.makedirs(work, exist_ok=True)
    base = test_redswf.extract_sample()
    out = os.path.join(work, "hud.redswf")
    r = patch(base, out, HOOKS, [G.A, G.B])
    if not os.path.isfile(out) or "8 hooks, 2 mods" not in r.stdout:
        return [f"patch failed: {r.stdout}{r.stderr}"]
    with open(out, "rb") as f:
        written = f.read()
    blocks = doabc_blocks(written)
    names = [n for n, _ in blocks]
    if names != ["", "uixl", G.A, G.B]:
        p.append(f"DoABC blocks {names}, expected game, uixl, {G.A}, {G.B}")
    game = A.parse(blocks[0][1])
    with open(os.path.join(ROOT, "runtime", "uixl.abc"), "rb") as f:
        if blocks[1][1] != f.read():
            p.append("the runtime block is not runtime/uixl.abc")

    # Hud.configUI: override, protected, ():void; the original renamed, private, no override, same body
    H = "red.game.witcher3.hud."
    t = trait(game, H + "Hud", "configUI")
    o = trait(game, H + "Hud", "uixl$orig$configUI")
    if not t or not o:
        p.append("Hud.configUI or uixl$orig$configUI missing")
    else:
        if not t.attrs & A.ATTR_OVERRIDE or game.namespaces[game.multinames[t.name].ns][0] != A.PROTECTED_NS:
            p.append("the trampoline lost override or its protected namespace")
        if o.attrs & A.ATTR_OVERRIDE or game.namespaces[game.multinames[o.name].ns][0] != A.PRIVATE_NS or o.slot_id:
            p.append("the renamed original is not private, without override and disp_id 0")
        code = game.body_of(t.index).code
        chain = HOOKS[0][0] + ";a|modHookA|mods.hooka.HookA.afterHudConfig;b|modHookB|" \
                "mods.hookb.HookB.beforeHudConfig;a|modHookB|mods.hookb.HookB.afterHudConfig;" \
                "a|modHookB|mods.hookb.HookB.doesNotExist"
        if chain not in game.strings:
            p.append("the chain of Hud.configUI is not as expected (load order)")
        if not code.endswith(bytes([0x47])):
            p.append("a void trampoline must end with returnvoid")
        # only before and after: the trampoline calls the original itself, between Hooks.before and Hooks.after
        if "before" not in game.strings or "after" not in game.strings:
            p.append("the direct trampoline does not call Hooks.before and Hooks.after")
    # FindModuleByName: (String):HudModuleManagerEntry, coerce to the return type
    t = trait(game, H + "HudModuleManager", "FindModuleByName")
    if t:
        m = game.methods[t.index]
        code = game.body_of(t.index).code
        if game.mn_name(m.ret) != "HudModuleManagerEntry" or len(m.params) != 1:
            p.append("FindModuleByName lost its signature")
        if code[-1] != 0x48 or bytes([0x80]) + A.u30(m.ret) != code[-1 - len(A.u30(m.ret)) - 1:-1]:
            p.append("a typed trampoline must end with coerce <type>, returnvalue")
    # the hooked file reads back in full (container, tags, every ABC)
    r = subprocess.run([paths.CLI, "tags", out], capture_output=True, text=True)
    if r.returncode:
        p.append(f"the written file does not read back: {r.stderr}")

    # error cases: each is an error for its hook; the others still go in
    cases = [
        ("missing class", [(H + "Nope.configUI", "after", G.A, "mods.hooka.HookA.afterHudConfig")], "class red.game.witcher3.hud.Nope not found"),
        ("missing method", [(H + "Hud.nope", "after", G.A, "mods.hooka.HookA.afterHudConfig")], "has no method nope"),
        ("getter", [(H + "Hud.hudName", "after", G.A, "mods.hooka.HookA.afterHudConfig")], "is not a method"),
    ]
    for what, hooks, text in cases:
        r = patch(base, os.path.join(work, "bad.redswf"), hooks + [HOOKS[0]], [G.A])
        if text not in r.stdout or r.returncode != 1:
            p.append(f"{what}: expected error {text!r}, got {r.stdout.strip()}")
    r = patch(base, os.path.join(work, "bad.redswf"),
              [(H + "Hud.configUI", "replace", G.A, "x.Y.a"), (H + "Hud.configUI", "replace", G.B, "x.Y.b")], [G.A, G.B])
    if "conflict" not in r.stdout:
        p.append(f"two replace: expected a conflict note, got {r.stdout.strip()}")
    r = patch(out, os.path.join(work, "bad.redswf"), [HOOKS[0]], [G.A])
    if "runtime already" not in r.stdout:
        p.append(f"patching a patched file: expected an error, got {r.stdout.strip()}")
    r = patch(base, os.path.join(work, "bad.redswf"), [HOOKS[0]], [G.A, G.A])
    if "defined by modHookA too" not in r.stdout:
        p.append(f"the same class from two mods: expected an error, got {r.stdout.strip()}")

    # !add and uixl.Access: a new public method with ...rest; accessors on the hooked class and its bases
    added = os.path.join(work, "added.redswf")
    r = patch(base, added, [(H + "Hud.uixlTestPing", "add", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "modules.HudModuleBase.", "access", G.A, ""),
                            # other members of game classes: a getter, constructors (code inserted before each return)
                            (H + "Hud.get hudName", "wrap", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "Hud.constructor", "after", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "HudModuleManager.constructor", "after", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "modules.HudModuleBase.constructor", "after", G.A, "mods.hooka.HookA.afterHudConfig"),
                            # !override of inherited methods (protected from CoreComponent, public from
                            # CoreHud), places inside Hud.configUI: a call, a constant, a read, a write
                            (H + "Hud.override onCoreInit", "after", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "Hud.override toString", "wrap", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "Hud.configUI call dispatchEvent", "before", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "Hud.configUI const 'OnConfigUI'", "set", G.A, "'OnConfigUI2'"),
                            (H + "Hud.configUI read CALL", "filter", G.A, "mods.hooka.HookA.afterHudConfig"),
                            (H + "Hud.configUI write enableHoldEmulation", "filter", G.A, "mods.hooka.HookA.afterHudConfig")],
              [G.A])
    if r.returncode:
        p.append(f"patch with !add and access: {r.stdout}{r.stderr}")
    else:
        with open(added, "rb") as f:
            g2 = A.parse(doabc_blocks(f.read())[0][1])
        t = trait(g2, H + "Hud", "uixlTestPing")
        if not t or not g2.methods[t.index].flags & A.NEED_REST or g2.methods[t.index].params:
            p.append("!add: Hud.uixlTestPing missing or not (...rest)")
        inst = g2.instances[g2.class_index(H + "Hud")]
        if not any(x.kind == A.GETTER and g2.mn_name(x.name) == "hudName" for x in inst.traits) or \
                not any(x.kind == A.METHOD and g2.mn_name(x.name) == "uixl$orig$get$hudName" for x in inst.traits):
            p.append("get hudName: no getter trampoline or no renamed original")
        for name in ("onCoreInit", "toString"):
            t = trait(g2, H + "Hud", name)
            if not t or not t.attrs & 2 or not trait(g2, H + "Hud", "uixl$orig$" + name):
                p.append(f"override {name}: no override trampoline on Hud or no forwarding original")
        conf = g2.body_of(trait(g2, H + "Hud", "configUI").index).code
        if "OnConfigUI2" not in g2.strings or b"\x2c" not in conf:
            p.append("Hud.configUI: the constant OnConfigUI2 is not in it")
        for cls in ("Hud", "HudModuleManager", "modules.HudModuleBase"):
            code = g2.body_of(g2.instances[g2.class_index(H + cls)].iinit).code
            if b"\x4f" not in code or not code.endswith(b"\x47"):
                p.append(f"constructor of {cls}: no call before its returnvoid")
        for cls in (H + "Hud", "red.core.CoreHud", H + "modules.HudModuleBase", "red.core.CoreHudModule"):
            key = cls.replace(".", "_")
            if not trait(g2, cls, "uixl$get$" + key) or not trait(g2, cls, "uixl$set$" + key):
                p.append(f"uixl.Access: no accessors on {cls}")
        r = patch(base, os.path.join(work, "bad.redswf"),
                  [(H + "Hud.configUI", "add", G.A, "mods.hooka.HookA.afterHudConfig")], [G.A])
        if "already" not in r.stdout:
            p.append(f"!add on an existing method: expected an error, got {r.stdout.strip()}")
        if paths.FFDEC and os.path.isfile(paths.FFDEC):
            swf, src = os.path.join(work, "added.swf"), os.path.join(work, "src_added")
            subprocess.run([paths.CLI, "unpack", added, swf], capture_output=True)
            r = subprocess.run([paths.FFDEC, "-selectclass", H + "Hud," + H + "HudModuleManager," + H + "modules.HudModuleBase", "-export",
                                "script", src, swf], capture_output=True, text=True)
            bad = [l for l in (r.stdout + r.stderr).splitlines() if "error" in l.lower() or "exception" in l.lower()]
            if bad:
                p.append("FFDec on !add/access: " + "; ".join(bad[:3]))

    # code before every return of every method of the game: branch targets and exception ranges still hold
    r = subprocess.run([paths.CLI, "insert-check", "--mods", "none"], capture_output=True, text=True)
    if r.returncode or " 0 bad" not in r.stdout:
        p.append("insert-check: " + r.stdout[-1500:])

    # FFDec decompiles the result
    if paths.FFDEC and os.path.isfile(paths.FFDEC):
        swf, src = os.path.join(work, "x.swf"), os.path.join(work, "src")
        subprocess.run([paths.CLI, "unpack", out, swf], capture_output=True)
        r = subprocess.run([paths.FFDEC, "-selectclass", H + "Hud," + H + "HudModuleManager", "-export", "script", src, swf],
                           capture_output=True, text=True)
        bad = [l for l in (r.stdout + r.stderr).splitlines() if "error" in l.lower() or "exception" in l.lower()]
        if bad:
            p.append("FFDec: " + "; ".join(bad[:3]))
        hud = os.path.join(src, "scripts", "red", "game", "witcher3", "hud", "Hud.as")
        if not os.path.isfile(hud) or "Hooks.before(" not in open(hud, encoding="utf-8").read():
            p.append("FFDec: Hud.as has no Hooks.before")
    return p
