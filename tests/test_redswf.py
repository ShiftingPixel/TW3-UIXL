"""UIXL's formats against every UI file of the game: container, SWF, tags and ABC read and written again byte for byte,
code inserted before every return, and the compressed SWF read by Python's zlib."""
import glob
import os
import re
import struct
import threading
import zlib

import hookmods
from cli import cli, missing, paths

SAMPLE = r"gameplay\gui_new\swf\hud\hud.redswf"


def run() -> tuple[list[str], str]:
    r = cli("roundtrip-redswf", "--game", paths.GAME)
    p = [l for l in r.stdout.splitlines() if l.startswith("FAIL")] or missing("roundtrip-redswf", r)
    # ABC as FFDec writes it, and code before every return of the game: branches and exception ranges still hold
    p += missing("roundtrip-abc", cli("roundtrip-abc", os.path.join(paths.ROOT, "runtime", "uixl.abc"), hookmods.abc(hookmods.A)))
    p += missing("insert-check", cli("insert-check", "--mods", "none"), " 0 bad")
    files = re.search(r"signatures \w+:(\d+)", r.stdout)
    return p + pack(extract_sample()), f"{files.group(1) if files else '?'} UI files"


def _swf_of(redswf: bytes) -> bytes:
    """the SWF of a .redswf: the first CFX/GFX/CWS/FWS with a plausible header (good enough for a test)"""
    for sig in (b"CFX", b"GFX", b"CWS", b"FWS"):
        i = redswf.find(sig)
        if i >= 0:
            (size,) = struct.unpack_from("<I", redswf, i - 4)
            return redswf[i:i + size]
    raise ValueError("no SWF")


def pack(game_file: str) -> list[str]:
    """unpack, then pack into the same file: the compressed SWF has the same body as the uncompressed one"""
    work = os.path.join(paths.WORK, "redswf")
    fws, out = os.path.join(work, "a.swf"), os.path.join(work, "b.redswf")
    p = missing("unpack", cli("unpack", game_file, fws)) or missing("pack", cli("pack", game_file, fws, out))
    if p:
        return p
    with open(fws, "rb") as f:
        plain = f.read()
    with open(out, "rb") as f:
        swf = _swf_of(f.read())
    if swf[:3] != b"CFX" or zlib.decompress(swf[8:]) != plain[8:] or swf[4:8] != plain[4:8]:
        return ["the packed SWF does not decompress to the unpacked one"]
    return []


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
