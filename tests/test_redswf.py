"""The .redswf container (plan phase 3).

roundtrip  uixl-cli roundtrip-redswf over every .redswf of the game: the container, the SWF, its tags
pack       unpack, then pack into the same file: Python's zlib must read the compressed SWF uixl-cli writes, and give
           the same body as the uncompressed one
"""
import os
import struct
import subprocess
import sys
import threading
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from tools import paths  # noqa: E402

SAMPLE = r"gameplay\gui_new\swf\hud\hud.redswf"


def run(*args) -> subprocess.CompletedProcess:
    return subprocess.run([paths.CLI, *args], capture_output=True, text=True)


def roundtrip() -> tuple[list[str], list[str]]:
    """(problems, the summary lines: files, CR2W versions and signatures, tags)"""
    if not paths.GAME:
        return ["the game was not found (tools/paths.py)"], []
    r = run("roundtrip-redswf", "--game", paths.GAME)
    lines = r.stdout.strip().splitlines()
    problems = [l for l in lines if l.startswith("FAIL")] or ([] if r.returncode == 0 else lines or [r.stderr])
    return problems, [l for l in lines if not l.startswith("FAIL")]


def _swf_of(redswf: bytes) -> bytes:
    """the SWF of a .redswf: the first CFX/GFX/CWS/FWS with a plausible header (good enough for a test)"""
    for sig in (b"CFX", b"GFX", b"CWS", b"FWS"):
        i = redswf.find(sig)
        if i >= 0:
            (size,) = struct.unpack_from("<I", redswf, i - 4)
            return redswf[i:i + size]
    raise ValueError("no SWF")


def pack(game_file: str) -> tuple[list[str], str]:
    work = os.path.join(paths.WORK, "redswf")
    os.makedirs(work, exist_ok=True)
    fws, out = os.path.join(work, "a.swf"), os.path.join(work, "b.redswf")
    problems = []
    r = run("unpack", game_file, fws)
    if r.returncode:
        return [r.stderr.strip()], ""
    r = run("pack", game_file, fws, out)
    if r.returncode:
        return [r.stderr.strip()], ""
    with open(fws, "rb") as f:
        plain = f.read()
    with open(out, "rb") as f:
        swf = _swf_of(f.read())
    with open(game_file, "rb") as f:
        game = _swf_of(f.read())
    body = zlib.decompress(swf[8:])
    if swf[:3] != b"CFX" or body != plain[8:] or swf[4:8] != plain[4:8]:
        problems.append("the packed SWF does not decompress to the unpacked one")
    note = f"CFX {len(swf)} bytes, game {len(game)}, zlib -9 {len(zlib.compress(plain[8:], 9)) + 8}"
    return problems, note


_sample_lock = threading.Lock()
_sample_path = ""


def extract_sample() -> str:
    """SAMPLE from the game's bundles into the work folder; reads the bundle table itself, independent of the CLI.
    Once per process: the test groups run side by side and must not rewrite the file another one reads"""
    global _sample_path
    with _sample_lock:
        if not _sample_path:
            _sample_path = _extract_sample()
        return _sample_path


def _extract_sample() -> str:
    import glob
    for bp in glob.glob(os.path.join(paths.GAME, "content", "**", "*.bundle"), recursive=True):
        with open(bp, "rb") as f:
            head = f.read(0x20)
            if head[:8] != b"POTATO70":
                continue
            ts = struct.unpack_from("<I", head, 0x10)[0]
            table = f.read(ts)
            for i in range(0, ts - 0x12F, 0x130):
                e = table[i:i + 0x130]
                name = e[:0x100].split(b"\0", 1)[0].decode("latin1")
                if name.lower() != SAMPLE:
                    continue
                off = struct.unpack_from("<Q", e, 0x110)[0]
                size, zsize, comp = struct.unpack_from("<II", e, 0x118) + (struct.unpack_from("<I", e, 0x124)[0],)
                f.seek(off)
                raw = f.read(zsize)
                if comp == 1:
                    raw = zlib.decompress(raw)
                elif comp != 0:
                    import lz4.block
                    raw = lz4.block.decompress(raw, uncompressed_size=size)
                p = os.path.join(paths.WORK, "redswf", "hud.redswf")
                os.makedirs(os.path.dirname(p), exist_ok=True)
                with open(p, "wb") as out:
                    out.write(raw)
                return p
    raise FileNotFoundError(SAMPLE)


def loose_abc() -> tuple[list[str], str]:
    """ABC files compiled by FFDec: Smooth UI's (third_party) and the runtime's, where they are there"""
    import glob
    files = glob.glob(os.path.join(HERE, "..", "third_party", "SmoothUIRemastered", "smoothui", "patcher", "fixes", "*.abc"))
    files += glob.glob(os.path.join(HERE, "..", "runtime", "*.abc"))
    files += glob.glob(os.path.join(HERE, "..", "proto", "*.abc"))
    if not files:
        return [], "skipped: no ABC files (third_party, runtime, proto)"
    r = run("roundtrip-abc", *files)
    lines = r.stdout.strip().splitlines()
    return [l for l in lines if l.startswith("FAIL")], f"{len(files)} files"
