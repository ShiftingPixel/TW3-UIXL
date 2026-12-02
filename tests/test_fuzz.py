"""Broken and wrong inputs (plan phase 19): uixl-cli on damaged .redswf, SWF, ABC, YAML and bundle files.

Each input is a valid file, cut short or with bytes changed (a fixed seed, so a failure repeats). Expected: no
crash (an exit code 0, 1 or 2, not a Windows exception code), no hang (a time limit), and a message when it fails.
"""
import glob
import os
import random
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)
from tools import paths  # noqa: E402
import test_redswf  # noqa: E402

LIMIT = 60          # seconds per call: more is a hang
PER_INPUT = int(os.environ.get("UIXL_FUZZ", "24"))   # damaged copies of each input (more: UIXL_FUZZ=<n>)


def damaged(data: bytes, rnd: random.Random, n: int) -> list[tuple[str, bytes]]:
    """cut at several places, single bytes changed, a run of bytes changed, a length field made huge"""
    out = []
    for cut in (0, 1, 7, 16, 64, len(data) // 3, len(data) // 2, len(data) - 1):
        if 0 <= cut < len(data):
            out.append((f"cut at {cut}", data[:cut]))
    for at in (4, 8, 12):   # where SWF and CR2W keep lengths: a stated size of 2 GB
        if len(data) > at + 4:
            out.append((f"2 GB stated at {at}", data[:at] + b"\xff\xff\xff\x7f" + data[at + 4:]))
    while len(out) < n:
        b = bytearray(data)
        kind = rnd.randrange(3)
        if kind == 0:
            for _ in range(rnd.randint(1, 8)):
                b[rnd.randrange(len(b))] = rnd.randrange(256)
            what = "bytes changed"
        elif kind == 1:
            at = rnd.randrange(len(b))
            for i in range(at, min(len(b), at + rnd.randint(4, 64))):
                b[i] = rnd.randrange(256)
            what = f"a run changed at {at}"
        else:
            at = rnd.randrange(max(1, len(b) - 4))
            b[at:at + 4] = rnd.choice([b"\xff\xff\xff\xff", b"\xff\xff\xff\x7f", b"\x00\x00\x00\x80"])
            what = f"a huge number at {at}"
        out.append((what, bytes(b)))
    return out


def call(args: list[str]) -> str:
    """'' if it behaved, else what went wrong"""
    try:
        r = subprocess.run(args, capture_output=True, timeout=LIMIT)
    except subprocess.TimeoutExpired:
        return f"no end after {LIMIT}s"
    code = r.returncode & 0xFFFFFFFF
    if code not in (0, 1, 2):
        return f"crashed (exit code 0x{code:08X})"
    if code and not (r.stdout + r.stderr).strip():
        return f"failed (exit code {code}) without a message"
    return ""


def run() -> tuple[list[str], str]:
    if not paths.GAME:
        return [], "skipped: the game was not found"
    work = os.path.join(paths.WORK, "fuzz")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    rnd = random.Random(19)
    cli = paths.CLI
    jobs: list[tuple[str, list[str]]] = []   # (what, command)

    def save(name: str, data: bytes) -> str:
        p = os.path.join(work, name)
        with open(p, "wb") as f:
            f.write(data)
        return p

    # the inputs: the game's hud.redswf, its SWF, the runtime's ABC, a mod's .swf, the tests' YAML, a mod's bundle
    hud = open(test_redswf.extract_sample(), "rb").read()
    swf_path = os.path.join(work, "hud.swf")
    subprocess.run([cli, "unpack", test_redswf.extract_sample(), swf_path], capture_output=True)
    swf = open(swf_path, "rb").read()
    abc_path = os.path.join(work, "runtime.abc")
    subprocess.run([cli, "runtime", abc_path], capture_output=True)
    abc = open(abc_path, "rb").read()
    mod_swfs = glob.glob(os.path.join(paths.WORK, "game_t4", "**", "t4.swf"), recursive=True)
    if not mod_swfs:
        subprocess.run([sys.executable, os.path.join(HERE, "game_t4", "build_t4.py")], capture_output=True)
        mod_swfs = glob.glob(os.path.join(paths.WORK, "game_t4", "**", "t4.swf"), recursive=True)
    if not mod_swfs:
        return ["no mod .swf to patch with (tests/game_t4/build_t4.py, needs FFDec)"], ""
    mod_code = mod_swfs[0]
    hook = ["--hook", "red.game.witcher3.hud.Hud.configUI=after:m:mods.uixlt4.T4.afterHudConfig"]
    good = call([cli, "patch", test_redswf.extract_sample(), os.path.join(work, "good.out"), "--mod", "m", mod_code] + hook)
    if good or not os.path.isfile(os.path.join(work, "good.out")):
        return [f"the undamaged inputs do not patch: {good}"], ""

    for i, (what, d) in enumerate(damaged(hud, rnd, PER_INPUT)):
        p = save(f"hud{i}.redswf", d)
        jobs.append((f"hud.redswf, {what}: tags", [cli, "tags", p, "--all"]))
        jobs.append((f"hud.redswf, {what}: textures", [cli, "textures", p]))
        jobs.append((f"hud.redswf, {what}: patch", [cli, "patch", p, p + ".out", "--mod", "m", mod_code] + hook))
    for i, (what, d) in enumerate(damaged(swf, rnd, PER_INPUT)):
        p = save(f"swf{i}.swf", d)
        jobs.append((f"hud SWF, {what}: tags", [cli, "tags", p, "--all"]))
    for i, (what, d) in enumerate(damaged(abc, rnd, PER_INPUT)):
        p = save(f"abc{i}.abc", d)
        jobs.append((f"runtime ABC, {what}: roundtrip-abc", [cli, "roundtrip-abc", p]))
        jobs.append((f"runtime ABC as a mod's code, {what}: patch",
                     [cli, "patch", test_redswf.extract_sample(), p + ".out", "--mod", "m", p] + hook))
    for i, (what, d) in enumerate(damaged(open(mod_code, "rb").read(), rnd, PER_INPUT)):
        p = save(f"mod{i}.swf", d)
        jobs.append((f"a mod's .swf, {what}: patch",
                     [cli, "patch", test_redswf.extract_sample(), p + ".out", "--mod", "m", p] + hook))
    for y in sorted(glob.glob(os.path.join(HERE, "yaml", "*.yaml")) + glob.glob(os.path.join(HERE, "cases", "**", "*.yaml"), recursive=True))[:8]:
        data = open(y, "rb").read()
        for i, (what, d) in enumerate(damaged(data, rnd, PER_INPUT // 2)):
            p = save(f"y{len(jobs)}_{i}.yaml", d)
            jobs.append((f"{os.path.basename(y)}, {what}: yaml", [cli, "yaml", p]))
    # a mod's bundle and metadata.store damaged: the build at game start reads every mod's bundles
    content = os.path.join(work, "loose", *r"gameplay\gui_new\swf\hud\hud.redswf".split("\\"))
    os.makedirs(os.path.dirname(content))
    shutil.copy(test_redswf.extract_sample(), content)
    packed = os.path.join(work, "packed")
    subprocess.run([cli, "pack-content", os.path.join(work, "loose"), packed], capture_output=True, check=True)
    t4_mod = os.path.dirname(os.path.dirname(mod_code))   # game test T4's mod: hooks into hud
    for name in ("blob0.bundle", "metadata.store"):
        data = open(os.path.join(packed, name), "rb").read()
        for i, (what, d) in enumerate(damaged(data, rnd, PER_INPUT // 3)):
            mods = os.path.join(work, f"mods_{name}_{i}")
            shutil.copytree(t4_mod, os.path.join(mods, "modUIXLT4"))
            shutil.copytree(packed, os.path.join(mods, "modBroken", "content"))
            save(os.path.join(f"mods_{name}_{i}", "modBroken", "content", name), d)
            jobs.append((f"a mod's {name}, {what}: build",
                         [cli, "build", "--mods", mods, "--out", os.path.join(work, f"out_{name}_{i}"), "--force",
                          "--modio", os.path.join(work, "no-modio")]))

    with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        results = list(pool.map(lambda j: (j[0], call(j[1])), jobs))
    p = [f"{what}: {bad}" for what, bad in results if bad]
    return p, f"{len(jobs)} damaged inputs"


if __name__ == "__main__":
    probs, note = run()
    print(note)
    for x in probs:
        print("FAIL " + x)
    sys.exit(1 if probs else 0)
