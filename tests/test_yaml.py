"""The C++ YAML reader (uixl-cli yaml) against PyYAML (tests/yamlref.py) for every YAML file of the tests and examples, and
input that must fail cleanly."""
import glob
import json
import os

from cli import cli, paths, write
from yamlref import load_all, plain

HERE = os.path.dirname(os.path.abspath(__file__))
BOMB = "a0: &a0 [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]\n" + "".join(
    f"a{i}: &a{i} [" + ", ".join([f"*a{i - 1}"] * 6) + "]\n" for i in range(1, 8))
RAW = [   # name, text, what the output has
    ("a huge integer stays text", "a: 999999999999999999999999999999\n", '"999999999999999999999999999999"'),
    ("a wrong hex escape", 'a: "\\xZZ"\n', "invalid hex escape"),
    ("a backslash at the end", 'a: "\\', "unclosed quote"),
    ("deep nesting", "a: " + "[" * 80 + "1" + "]" * 80 + "\n", "nesting too deep"),
    ("an alias bomb", BOMB, "alias expansion limit exceeded"),
]


def files() -> list[str]:
    return sorted(f for pat in ("yaml/**/*.yaml", "cases/**/*.yaml", "../examples/**/*.yaml")
                  for f in glob.glob(os.path.join(HERE, pat), recursive=True))


def run() -> tuple[list[str], str]:
    p = []
    for path in files():
        with open(path, encoding="utf-8-sig") as f:
            try:
                want = plain(load_all(f))
            except Exception:   # a broken file: the C++ reader has to refuse it as well
                want = "ERROR"
        out = read_yaml(path)
        got = "ERROR" if out.startswith("ERROR") else json.loads(out)
        if got != want:
            p.append(f"{os.path.relpath(path, HERE)}:\n  py : {json.dumps(want, ensure_ascii=False)}\n  cpp: {got}")
    for name, text, want in RAW:
        out = read_yaml(write(os.path.join(paths.WORK, "yaml", "raw.yaml"), text))
        if want not in out or out.startswith("ERROR") == want.startswith('"'):
            p.append(f"{name}: expected {want!r}, got {out[:200]!r}")
    return p, f"{len(files())} files like PyYAML, {len(RAW)} edge cases"


def read_yaml(path: str) -> str:
    return cli("yaml", path).stdout
