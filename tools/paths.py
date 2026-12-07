"""Paths the tests and tools need. Nothing here belongs to one machine.

Needed by everything:
  GAME        the game folder; found through Steam or GOG, else set it
Optional:
  FFDEC       ffdec-cli.exe of JPEXS FFDec: builds the runtime (tools/build_runtime.py)
  RUFFLE      ruffle.exe (Ruffle desktop): plays the runtime's logic test (tests/test_runtime_logic.py)
  MO2         a Mod Organizer 2 instance, for tests/game_t5/build_t5.py only (it copies mods into it)
  REDKIT      the REDkit folder (wcc_lite)

Set a path in local_paths.json in the project root (not in git), or as UIXL_<NAME>, e.g.

  {"GAME": "D:/SteamLibrary/steamapps/common/The Witcher 3"}

A value may be a list (one file for several machines): the first path that exists counts.
"""
import json
import os
import re
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def find_game() -> str:
    """The game folder from the registry: Steam (its libraries) or GOG. "" when not found."""
    try:
        import winreg
    except ImportError:
        return ""
    found = []
    for key in (r"SOFTWARE\WOW6432Node\Valve\Steam", r"SOFTWARE\Valve\Steam"):
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key) as k:
                steam = winreg.QueryValueEx(k, "InstallPath")[0]
        except OSError:
            continue
        libs = [steam]
        try:
            with open(os.path.join(steam, "steamapps", "libraryfolders.vdf"), encoding="utf-8") as f:
                libs += [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', f.read())]
        except OSError:
            pass
        found += [os.path.join(lib, "steamapps", "common", "The Witcher 3") for lib in libs]
    for gog_id in ("1495134320", "1207664663"):   # Game of the Year Edition, base game
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\GOG.com\Games\\" + gog_id) as k:
                found.append(winreg.QueryValueEx(k, "path")[0])
        except OSError:
            pass
    for p in found:
        if os.path.isfile(os.path.join(p, "bin", "x64_dx12", "witcher3.exe")) or os.path.isdir(os.path.join(p, "content")):
            return p
    return ""


P = {
    "GAME": "",
    "TW3SE_SDK": os.path.join(ROOT, "third_party", "TW3SE-SDK"),   # not in git (third-party code)
    "WORK": os.path.join(tempfile.gettempdir(), "uixl-tests"),     # the tests' work folder
    "FFDEC": "",   # ffdec-cli.exe (JPEXS); only to build the runtime and for the FFDec checks
    "RUFFLE": "",  # ruffle.exe; only for the runtime logic test
    "MO2": "",     # Mod Organizer 2 instance; tests/game_t5 only
    "REDKIT": "",  # REDkit folder
}
_local = os.path.join(ROOT, "local_paths.json")
if os.path.isfile(_local):
    with open(_local, encoding="utf-8") as _f:
        P.update(json.load(_f))
for _k in P:
    if isinstance(P[_k], list):
        P[_k] = next((_p for _p in P[_k] if os.path.exists(_p)), P[_k][0] if P[_k] else "")
    P[_k] = os.environ.get("UIXL_" + _k, P[_k])

GAME = P["GAME"] or find_game()
TW3SE_SDK = P["TW3SE_SDK"]
WORK = P["WORK"]
CLI = os.path.join(ROOT, "plugin", "out", "uixl-cli.exe")
DLL = os.path.join(ROOT, "plugin", "out", "UIXL.dll")
FFDEC = P["FFDEC"]
RUFFLE = P["RUFFLE"]
MO2 = P["MO2"]
REDKIT = P["REDKIT"]


if __name__ == "__main__":
    # py tools\paths.py: prints what was found; without local_paths.json, writes one with the found game and the
    # other paths empty, to fill in
    for _k in ("GAME", "FFDEC", "RUFFLE", "MO2", "REDKIT", "WORK"):
        _v = GAME if _k == "GAME" else P[_k]
        print(f"{_k:7} {_v or '(not set)'}{'' if not _v or os.path.exists(_v) else '  (does not exist)'}")
    if not os.path.isfile(_local):
        with open(_local, "w", encoding="utf-8") as _f:
            json.dump({"GAME": GAME, "FFDEC": "", "RUFFLE": ""}, _f, indent=2)
            _f.write("\n")
        print(f"\nwrote {_local}: set FFDEC (and RUFFLE for the logic tests) there")
