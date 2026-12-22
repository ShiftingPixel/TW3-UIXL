"""uixl-cli for the tests, and the mods they make."""
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from tools import paths  # noqa: E402


def cli(*args: str, cwd: str | None = None) -> subprocess.CompletedProcess:
    return subprocess.run([paths.CLI, *args], capture_output=True, encoding="utf-8", errors="replace", cwd=cwd)


def write(path: str, text: str) -> str:
    """the file with this text, and its folder"""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    return path


def read(path: str) -> str:
    """the file's text, "" when it is not there"""
    if not os.path.isfile(path):
        return ""
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def missing(what: str, r: subprocess.CompletedProcess, *texts: str, code: int = 0) -> list[str]:
    """problems: another exit code, or a text the output lacks"""
    out = r.stdout + r.stderr
    lacks = [t for t in texts if t not in out]
    if r.returncode == code and not lacks:
        return []
    return [f"{what}: exit code {r.returncode} (expected {code}), lacks {lacks}\n{out[-1500:].strip()}"]


def pack_ui(source: str, content: str, work: str) -> None:
    """a mod's content folder with source as its hud.redswf"""
    hud = os.path.join(work, "gameplay", "gui_new", "swf", "hud")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(hud)
    shutil.copy(source, os.path.join(hud, "hud.redswf"))
    r = cli("pack-content", work, content)
    if r.returncode:
        raise RuntimeError(f"pack-content: {r.stdout}{r.stderr}")
