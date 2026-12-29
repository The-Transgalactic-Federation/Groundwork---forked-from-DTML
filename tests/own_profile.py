# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

"""The folder that own_profile.h asks for: every test that starts a program with the loader's own code in it takes it from here.

    python -B loader/tests/own_profile.py PROGRAM ARGUMENTS...     starts it in a new folder, named as its first argument
"""

import _winapi
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

REFUSED = 97


def variables(root, base=None):
    """The environment for a program whose own folder is `root`: APPDATA and LOCALAPPDATA are two folders in it, made here."""
    root = Path(root).resolve()
    own = {"APPDATA": root / "app", "LOCALAPPDATA": root / "local"}
    for folder in own.values():
        folder.mkdir(exist_ok=True)
    return {**(os.environ if base is None else base), **{name: str(folder) for name, folder in own.items()}}


def content(folder):
    """Every file and folder below, with what is in it."""
    return {str(p.relative_to(folder)): hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else "" for p in sorted(folder.rglob("*"))}


def went_on(stage, command, *, prepared=False):
    """Starts a program in every wrong way, never with a real folder of the player's: [what it did where it should have refused].

    stage(folder) puts the program and what it loads there, command(folder, root) is how it is started from there."""
    bad = []
    ways = ["no such folder", "a folder round it", "no APPDATA", "no LOCALAPPDATA", "another's APPDATA", "another's LOCALAPPDATA", "both one folder", "a way round", "a link",
            "LOCALAPPDATA filled", "the program elsewhere" if prepared else "APPDATA filled"]  # fmt: skip
    for way in ways:
        with tempfile.TemporaryDirectory(prefix="own-") as tmp:
            tmp = Path(tmp).resolve()  # noqa: PLW2901
            own = tmp / "own"
            own.mkdir()
            env, root, at = variables(own), own, own
            other = {name: tmp / "player" / name for name in ("APPDATA", "LOCALAPPDATA")}
            for folder in (*other.values(), *([own / "local"] if way == "LOCALAPPDATA filled" else [own / "app"] if way == "APPDATA filled" else [])):
                mod = folder / "Dirt Town/123/mods/zz_mine"
                mod.mkdir(parents=True)
                (mod / "mod.toml").write_text('name = "Mine"\n', encoding="ascii")
            if way == "no such folder":
                root = tmp / "none"
            elif way == "a folder round it":
                root = tmp
            elif way.startswith("no "):
                del env[way[3:]]
            elif way.startswith("another's "):
                env[way[10:]] = str(other[way[10:]])
            elif way == "both one folder":
                env["LOCALAPPDATA"] = env["APPDATA"]
            elif way == "a way round":
                env["LOCALAPPDATA"] = str(own / "app") + "\\..\\local"
            elif way == "a link":
                root = tmp / "link"
                _winapi.CreateJunction(str(own), str(root))
                env.update(APPDATA=str(root / "app"), LOCALAPPDATA=str(root / "local"))
            elif way == "the program elsewhere":
                at = tmp / "elsewhere"
                at.mkdir()
            stage(at)
            before = content(tmp)
            done = subprocess.run([str(x) for x in command(at, root)], cwd=at, env=env, capture_output=True, text=True, errors="replace", timeout=120, check=False)
            if done.returncode != REFUSED or len(done.stdout.splitlines()) != 1 or not done.stdout.startswith("REFUSED: ") or str(tmp) in done.stdout:
                bad.append(f"{way}: exit {done.returncode & 0xFFFFFFFF:X} {done.stdout[:200]!r}")
            if content(tmp) != before:
                bad.append(f"{way}: files changed: {sorted(dict(content(tmp).items() ^ before.items()))[:6]}")
    return bad


def main(argv):
    if len(argv) < 2:  # noqa: PLR2004
        print(__doc__)
        return 2
    with tempfile.TemporaryDirectory(prefix="own-") as tmp:
        root = Path(tmp).resolve()
        program = Path(argv[1]).resolve()
        return subprocess.run([program, root, *argv[2:]], env=variables(root), check=False).returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv))
