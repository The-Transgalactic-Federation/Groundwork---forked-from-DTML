# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

"""The lists of places in groundwork/places (docs/GAME_VERSIONS.md): what the other tests need to write such a list for a
made-up program, and a check of the real ones.

    python -B tests/lists.py     every list is whole, and has exactly the names that the source in src/ asks for
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LISTS = ROOT / "groundwork/places"
BEFORE, WINDOW = 8, 32  # a row vouches for the program's bytes from 8 before its address on, 32 of them


class Program:
    """An .exe on disk: its mark (the name of its list) and its code as Windows would load it."""

    def __init__(self, path):
        d = Path(path).read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        assert d[:2] == b"MZ" and d[pe : pe + 4] == b"PE\0\0", "not a program"
        stamp = struct.unpack_from("<I", d, pe + 8)[0]
        self.image_size, _, check = struct.unpack_from("<III", d, pe + 24 + 56)
        self.mark = f"{stamp:08X}{self.image_size:08X}{check:08X}"
        count, optional = struct.unpack_from("<H12xH", d, pe + 6)
        parts = [struct.unpack_from("<IIII12xI", d, pe + 24 + optional + 40 * i + 8) for i in range(count)]
        parts = [p for p in parts if p[4] & 0x20000000]  # the ones that can run
        self.code_rva = min(p[1] for p in parts)
        code = bytearray(max(p[1] + p[0] for p in parts) - self.code_rva)
        for size, rva, on_disk, at, _ in parts:
            n, to = min(size, on_disk), rva - self.code_rva
            code[to : to + n] = d[at : at + n]
        self.code = bytes(code)


def checksum(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def row(program, name, kind, value, at):
    """`name kind value at checksum`: the place `name` is `value`, and the code at `at` shows it."""
    head = f"{name} {kind} {value:X} {at:X} "
    o = at - BEFORE - program.code_rva
    return head + f"{checksum(head.encode() + program.code[o : o + WINDOW]):016X}"


def asked_for():
    """The names that the source can ask for: every text in it that looks like one, and the names LUA(x) makes."""
    source = "\n".join(p.read_text(encoding="utf-8") for p in sorted((ROOT / "src").iterdir()))
    names = set(re.findall(r'"([a-z_0-9]+(?:\.[a-z_0-9]+)+)"', source))
    return names | {"lua." + n for n in re.findall(r"\bLUA\((\w+)\)", source)}


def check():
    asked, bad, listed = asked_for(), [], None
    files = sorted(LISTS.glob("*.txt"))
    for f in files:
        data = f.read_bytes()
        lines = data.decode("ascii").split("\n")
        if b"\r" in data or lines[-1] or not re.fullmatch(rf"places 1 {f.stem} [0-9a-f]{{12}} \d+", lines[0]):
            bad.append(f"{f.name}: not a list for {f.stem}")
            continue
        rows = lines[1:-2]
        if lines[-2] != f"end {len(rows)}":
            bad.append(f"{f.name}: cut off")
        bad += [f"{f.name}: {r}" for r in rows if not re.fullmatch(r"\S+ (off|(func|code|data|field) [0-9A-F]+ [0-9A-F]+ [0-9A-F]{16})", r)]
        names = [r.split(" ")[0] for r in rows]
        if len(set(names)) != len(names):
            bad.append(f"{f.name}: a name stands there twice")
        bad += [f"{f.name}: {n} is listed, and nothing in src asks for it" for n in sorted(set(names) - asked)]
        if listed is not None and set(names) != listed:
            bad.append(f"{f.name}: other names than the lists before it: {sorted(set(names) ^ listed)[:5]}")
        listed = set(names)
    if not files:
        bad.append("no lists")
    if bad:
        sys.exit("FAIL " + "\n".join(bad))
    print(f"PASS {len(files)} lists of {len(listed)} places each, whole and without a name that nothing asks for")


if __name__ == "__main__":
    check()
