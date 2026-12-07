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

A value may be a list (one file for several machines): the first path that exists counts (tools/local_paths.py).
"""
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import local_paths  # noqa: E402

find_game = local_paths.find_game
P = local_paths.load(ROOT, "UIXL", {
    "GAME": "",
    "TW3SE_SDK": os.path.join(ROOT, "third_party", "TW3SE-SDK"),   # not in git (third-party code)
    "WORK": os.path.join(tempfile.gettempdir(), "uixl-tests"),     # the tests' work folder
    "FFDEC": "",   # ffdec-cli.exe (JPEXS); only to build the runtime and for the FFDec checks
    "RUFFLE": "",  # ruffle.exe; only for the runtime logic test
    "MO2": "",     # Mod Organizer 2 instance; tests/game_t5 only
    "REDKIT": "",  # REDkit folder
})

GAME = P["GAME"]
TW3SE_SDK = P["TW3SE_SDK"]
WORK = P["WORK"]
CLI = os.path.join(ROOT, "plugin", "out", "uixl-cli.exe")
DLL = os.path.join(ROOT, "plugin", "out", "UIXL.dll")
FFDEC = P["FFDEC"]
RUFFLE = P["RUFFLE"]
MO2 = P["MO2"]
REDKIT = P["REDKIT"]


if __name__ == "__main__":
    local_paths.show(ROOT, P, ["GAME", "TW3SE_SDK", "WORK", "FFDEC", "RUFFLE", "MO2", "REDKIT"],
                     {"GAME": "", "FFDEC": "", "RUFFLE": ""},
                     "\nset FFDEC (and RUFFLE for the logic tests) there")
