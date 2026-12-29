# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

"""What luau_bridge.cpp takes out of each build's list, against the numbers that veilednet's loader had for that build
(old_numbers.json). Run after luau_board.exe is built (tests/run.bat does both)."""
import json, subprocess, sys
from pathlib import Path

loader = Path(__file__).resolve().parents[1]
lists = {p.read_text().split(None, 5)[4]: p for p in (loader / "groundwork/places").glob("*.txt")}   # by Steam build
exe = loader / "build/v4/luau_board.exe"
truth = json.loads((loader / "tests/old_numbers.json").read_text(encoding="utf-8"))
# the grid's fields and the cell record had no names before: ground + what ReadGrid added, and the two literals
GRID = {"site.columns": 0x9C, "site.rows": 0xA0, "site.cell": 0xAC, "site.origin_x": 0xBC, "site.origin_z": 0xC0}
bad = 0
for build, want in truth.items():
    out = subprocess.run([str(exe), str(lists[build])], capture_output=True, text=True, timeout=30, check=True)
    got = {n: int(v) for n, v in (line.split() for line in out.stdout.splitlines())}
    want = {**want, **{n: want["world.ground"] + a for n, a in GRID.items()}, "cell.materials": 0x0C, "cell.layers": 0x10}
    wrong = [f"{n} {got[n]:X} want {want[n]:X}" for n in got if got[n] != want.get(n, -1) and n in want]
    unchecked = [n for n in got if n not in want]
    print(f"{build}: {len(got) - len(wrong) - len(unchecked)} of {len(got)} numbers right" +
          (f", wrong: {wrong[:6]}" if wrong else "") + (f", no truth: {unchecked}" if unchecked else ""))
    bad += len(wrong) + len(unchecked)
if bad:
    sys.exit(f"FAIL luau_bridge takes {bad} numbers that are not the old builds' numbers")
print("PASS luau_bridge takes every number of seven builds from the list")
