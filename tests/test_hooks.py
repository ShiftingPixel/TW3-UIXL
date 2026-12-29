"""Hooks of every kind put into the game's hud.redswf by uixl-cli patch, with the two mods of tests/mods.

What a hook does is played in test_runtime_logic.py, and the errors in a mod's YAML are in tests/cases. This is about
the game's own file: the written file reads back, has the runtime and the mods' code in load order, and FFDec
decompiles the hooked classes to what is expected.
"""
import os
import re
import shutil
import subprocess

import hookmods as G
import test_redswf
from cli import cli, missing, paths, read

HUD = "red.game.witcher3.hud."
AFTER_A = f"{G.A}:mods.hooka.HookA.afterHudConfig"
HOOKS = [   # in load order: A's hooks first
    f"{HUD}Hud.configUI=after:{AFTER_A}",
    f"{HUD}HudModuleManager.FindModuleByName=wrap:{G.A}:mods.hooka.HookA.wrapFind",
    f"{HUD}Hud.uixlTestPing=add:{AFTER_A}",
    f"{HUD}modules.HudModuleBase.=access:{G.A}:",
    f"{HUD}Hud.get hudName=wrap:{AFTER_A}",
    f"{HUD}Hud.constructor=after:{AFTER_A}",
    f"{HUD}Hud.override onCoreInit=after:{AFTER_A}",             # inherited, protected
    f"{HUD}Hud.override toString=wrap:{AFTER_A}",                # inherited, public
    f"{HUD}Hud.configUI call dispatchEvent=before:{AFTER_A}",
    f"{HUD}Hud.configUI const 'OnConfigUI'=set:{G.A}:'OnConfigUI2'",
    f"{HUD}Hud.configUI read CALL=filter:{AFTER_A}",
    f"{HUD}Hud.configUI write enableHoldEmulation=filter:{AFTER_A}",
    f"{HUD}Hud.configUI=before:{G.B}:mods.hookb.HookB.beforeHudConfig",
    f"{HUD}Hud.configUI=after:{G.B}:mods.hookb.HookB.afterHudConfig",
    f"{HUD}HudModuleManager.FindModuleByName=wrap:{G.B}:mods.hookb.HookB.wrapFind",
]
CHAIN = (f'"{HUD}Hud.configUI;a|modHookA|mods.hooka.HookA.afterHudConfig;b|modHookB|mods.hookb.HookB.beforeHudConfig;'
         'a|modHookB|mods.hookb.HookB.afterHudConfig"')
DECOMPILED = {
    "Hud": ["override protected function configUI() : void", f"Hooks.before({CHAIN}", f"Hooks.after({CHAIN}",
            f'Hooks.after("{HUD}Hud.constructor;', "public function uixlTestPing(... rest) : *",
            "override public function toString() : String", "private function uixl$orig$red_game_witcher3_hud_Hud$toString() : String",
            "override protected function onCoreInit() : void", "public function get hudName() : String",
            "private function uixl$orig$red_game_witcher3_hud_Hud$get$hudName() : String", '"OnConfigUI2"', f'Hooks.site("{HUD}Hud.configUI call dispatchEvent;',
            f'Hooks.filter("{HUD}Hud.configUI read CALL;', f'enableHoldEmulation = Hooks.filter("{HUD}Hud.configUI write'],
    "HudModuleManager": ["public function FindModuleByName(param1:String) : HudModuleManagerEntry",
                         "|mods.hooka.HookA.wrapFind;w|modHookB|mods.hookb.HookB.wrapFind"],
    "modules.HudModuleBase": ["public function uixl$get$red_game_witcher3_hud_modules_HudModuleBase(param1:*) : *"],
}


def run() -> tuple[list[str], str]:
    p = G.check()
    work = os.path.join(paths.WORK, "hooks")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    base, out = test_redswf.extract_sample(), os.path.join(work, "hud.redswf")
    mods = [a for m in (G.A, G.B) for a in ("--mod", m, G.abc(m))]
    r = cli("patch", base, out, *mods, *(a for h in HOOKS for a in ("--hook", h)))
    if r.returncode or not os.path.isfile(out):
        return p + missing("patch", r), ""
    swf = os.path.join(work, "hud.swf")
    p += missing("the written file does not read back", cli("tags", out)) + missing("unpack", cli("unpack", out, swf))
    with open(swf, "rb") as f:
        blocks = re.findall(rb"\x01\0\0\0(uixl|modHook[AB])\0\x10\0\x2e\0", f.read())   # DoABC: flags, name, ABC version
    if blocks != [b"uixl", b"modHookA", b"modHookB"]:
        p.append(f"the file has the code of {blocks}, expected the runtime and then the mods in load order")
    p += missing("patching a patched file", cli("patch", out, os.path.join(work, "bad.redswf"), *mods, "--hook", HOOKS[0]), "runtime already", code=1)
    if not paths.FFDEC or not os.path.isfile(paths.FFDEC):
        return p, f"{len(HOOKS)} hooks; not decompiled: FFDec not found"
    r = subprocess.run([paths.FFDEC, "-selectclass", ",".join(HUD + c for c in DECOMPILED), "-export", "script", work, swf],
                       capture_output=True, text=True, errors="replace")
    p += ["FFDec: " + l for l in (r.stdout + r.stderr).splitlines() if re.search("error|exception", l, re.I)][:3]
    for cls, wanted in DECOMPILED.items():
        text = read(os.path.join(work, "scripts", *(HUD + cls).split(".")) + ".as")
        p += [f"{cls} decompiled has no {w}" for w in wanted if w not in text]
    return p, f"{len(HOOKS)} hooks in hud.redswf, decompiled by FFDec"
