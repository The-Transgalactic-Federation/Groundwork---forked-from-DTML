# Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
"""Run the built DLL inside our own host, never in the game or a live Steam profile."""
import hashlib, os, shutil, struct, subprocess, sys, tempfile, tomllib, zipfile
from pathlib import Path

loader = Path(__file__).resolve().parents[1]
build = loader / "build/v4"
import lists
import own_profile

WAITS = "mods wait for this game version"
OFF_LINE = "off, the list for this build of the game has no"
# The first bytes of the made-up readers in host.cpp.
READER = bytes.fromhex("41574156415541545557565348 81ec28040000")
READER2 = bytes.fromhex("415655575653 4883c480 488d7c2470")
if not __debug__:
    raise SystemExit("Assertions are required")
def put(p, text):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text, encoding="utf-8")
def hashfile(path):
    return hashlib.sha256(path.read_bytes()).digest()

def row(img, name, rva, kind="func"):
    return lists.row(img, name, kind, rva, rva)

def reader_rows(img):
    """The rows of host.exe's reader, as a new game version's list would have them."""
    at = img.code.find(READER)
    assert at >= 0 and img.code.find(READER, at + 1) < 0
    return [row(img, "file.read", img.code_rva + at)]

def twice_rows(img):
    """The rows of the reader a game has twice (host.exe: g_reader_a, g_reader_b)."""
    a = img.code.find(READER2)
    b = img.code.find(READER2, a + 1)
    assert a >= 0 and b > a and img.code.find(READER2, b + 1) < 0
    return [row(img, "file.read_a", img.code_rva + a), row(img, "file.read_b", img.code_rva + b)]

def write_list(root, img, rows, tail=True):
    listed = root / "groundwork/places" / (img.mark + ".txt")
    listed.parent.mkdir(parents=True, exist_ok=True)
    text = [f"places 1 {img.mark} 000000000000 1", *rows, *([f"end {len(rows)}"] if tail else []), ""]
    listed.write_bytes("\n".join(text).encode())
    return listed

def needs(root, mods, run):
    """A site edit that needs another mod or places (needs_mod, needs_places) is applied only when they are there;
    without them its else_find/else_replace is applied, so that a save with the material still loads."""
    img = lists.Program(root / "host.exe")
    names = ["example.one", "example.two"]
    def give(on, off=(), tail=True):
        rows = [lists.row(img, n, "field", 8 * i, img.code_rva + 64) for i, n in enumerate(on)]
        rows += [n + " off test" for n in off]
        write_list(root, img, reader_rows(img) + rows, tail)
    put(mods/"zz_base/override/mats.toml", '[alias]\nmud = "dirt"\n')
    (mods/"zz_base/override/mats.toml").write_bytes(b'[alias]\nmud = "dirt"\n')  # the game's files end lines with LF
    put(mods/"zz_base/override/plain.toml", 'a = 1\n')
    put(mods/"zz_wood/mod.toml", 'name = "Wood"\n')
    def manifest(needs):
        put(mods/"zz_mats/mod.toml", 'name = "Materials"\n[[site_edit]]\nfile = "mats.toml"\n' + needs +
            "append = '''\n[[material]]\nname = \"wood_chips\"'''\n"
            "else_find = '''\n[alias]\n'''\nelse_replace = '''\n[alias]\nwood_chips = \"topsoil\"\n'''\n"
            '[[site_edit]]\nfile = "plain.toml"\nneeds_places = ["example.one"]\nappend = "b = 2"\n')
    of_mod = 'needs_mod = "zz_wood"\n'
    of_places = 'needs_places = ["example.one", "example.two"]\n'
    def state(waits=False):
        log = run(waits)
        mats = tomllib.loads((mods/".cache/mats.toml").read_text(encoding="utf-8"))
        plain = "kit: plain.toml edited" in log
        full = [m["name"] for m in mats.get("material", [])] == ["wood_chips"] and "wood_chips" not in mats["alias"]
        safe = mats["alias"].get("wood_chips") == "topsoil" and "material" not in mats
        assert full != safe, (mats, log[-1500:])
        return full, plain, log
    manifest(of_places)
    full, plain, log = state()
    assert not full and not plain and "needs" in log, log[-1500:]
    give(names)
    full, plain, log = state()
    assert full and plain, log[-1500:]
    for on, off, tail in ((names[:1], names[1:], True), (names[:1], (), True), (names, (), False)):
        give(on, off, tail)
        if not tail:
            (root / "check-sdk").rename(root / "check-quiet")   # the loader steps back: there is no SDK to check
        full, plain, log = state(waits=not tail)   # a damaged list: nothing of the loader runs
        if not tail:
            (root / "check-quiet").rename(root / "check-sdk")
        assert not full, (on, off, tail, log[-1500:])
    give(names)
    # Wood is wanted for its DLL, which this unknown build does not get (tests/needs.cpp has a build that does).
    dll, parked = mods/"zz_wood/zz_wood.dll", mods/"zz_wood/dll.off"
    manifest(of_mod + of_places)
    assert not state()[0]                        # only Wood's folder: its DLL is quarantined or taken out
    put(dll, "test dummy, never load")
    assert not state()[0]
    dll.rename(parked)
    assert not state()[0]
    manifest(of_mod)                             # a mod of files is its folder
    assert state()[0]
    parked.rename(dll)
    assert not state()[0]
    (mods/"zz_wood").rename(mods/"_zz_wood")
    full, plain, log = state()
    assert not full and plain, log[-1500:]
    print("PASS an edit that needs a mod or places takes its other form without them")

def suite(root):
    mods = root / "mods"
    mods.mkdir()
    profile = root / "app/Dirt Town/123"
    native = profile / "mods"
    native.mkdir(parents=True)
    (profile / "sites").mkdir()
    ini = root / "mod_configs/mod_loader.ini"
    for f in ["host.exe","version.dll"]:
        shutil.copyfile(build/f, root/f)
    img = lists.Program(root / "host.exe")
    write_list(root, img, reader_rows(img))
    def run(waits=False):
        process = subprocess.run([root/"host.exe", root], cwd=root, env=own_profile.variables(root),
                                 capture_output=True, timeout=20)
        log = (mods/"modloader.log").read_text(encoding="utf-8",errors="replace")
        assert process.returncode == 0, (process.returncode, log[-1000:])
        assert "startup stopped" not in log and (WAITS in log) == waits, log[-1400:]
        assert ("format 2 (1 mods folder)" in log) != waits, log[-1400:]
        assert hashfile(root/"version.dll")==hashfile(build/"version.dll")
        return log
    log = run()
    first = log.splitlines()[0]                         # whose loader this is, and what it stands on
    assert first == "Groundwork 0.3.0, based on veilednet's Dirt Town Mod Loader 4.1.8 | DT-MOD-LOADER-VERSION=4.1.8;", first
    assert log.count("veilednet") == 1, log[:600]
    assert "spawner on" in log and "extended Luau off" in log and "developer tools off" in log, log
    assert "Unsupported build abc123def456" in log and not (mods/"modloader_notices.txt").exists(), log
    assert "spawner = true" in ini.read_text() and "extended luau = false" in ini.read_text()
    print("PASS clean install has F10 on, quiet on an unknown game")
    put(ini, ini.read_text().replace("spawner = true", "spawner = false"))
    log = run()
    assert "Gameplay integration inactive" in log and "spawner off" in log and "extended Luau off" in log
    assert "abc123def456" in log, log
    assert "spawner = false" in ini.read_text() and "strict game versions" not in ini.read_text()
    print("PASS clean startup, exports, forwarding and no runtime services")
    # 4.0.0 to 4.1.0 wrote F10 off by default. Turned on once; a choice made later stays.
    old = ("# Dirt Town Mod Loader 4\n# Optional tools. Leave these off for ordinary mods.\n\n# Enable the optional machine menu. "
           "Restart after changing this.\nspawner = false\n\n# Key for the spawner when enabled.\nspawner menu = F8\n")
    for eol in ("\n", "\r\n"):
        ini.write_bytes(old.replace("\n", eol).encode())
        log = run()
        assert "spawner on" in log and "F10 turned on" in log, log
        text = ini.read_bytes().decode()
        assert "spawner = true" + eol in text and "spawner menu = F8" + eol in text and "Enable the optional" not in text, text
        ini.write_bytes(text.replace("spawner = true", "spawner = false").encode())
        log = run()
        assert "spawner off" in log and "F10 turned on" not in log and "spawner = false" in ini.read_text(), log
    ini.write_bytes(old.replace("spawner = false", "spawner = true").encode())
    assert "F10 turned on" not in run()
    put(ini, "spawner = false\nspawner menu = F10\n")
    assert "spawner off" in run()
    print("PASS F10 turned on once where an older loader wrote it off")
    put(ini,"# custom\nspawner menu = F7\nstrict game versions = false\nhot reload = true\n")
    put(mods/"outer/a/mod.toml",'name="Nested duplicate"')
    put(mods/"a/mod.toml",'name = "Dependent"\nrequires = ["z"]\n[[site_edit]]\nfile="props.toml"\nfind="old"\nreplace="new"\n')
    put(mods/"z/override/props.toml",'value="old"\n')
    put(mods/"z/mod.toml",'name="Base"\n[[setting]]\nname="speed"\ndefault=3\n')
    put(mods/"z/loader/version.dll","DT-MOD-LOADER-VERSION=99.0.0;")
    put(mods/"broken/mod.toml",'needs=["absent"]\n')
    put(mods/"broken/override/no.toml","bad")
    put(mods/"off/mod.toml",'enabled=false\n')
    put(mods/"cycle/mod.toml",'requires=["cycle"]\n')
    put(mods/"nope/mod.toml",'requires=["missing"]\n')
    put(mods/"_parked/mod.toml","")
    put(mods/"path/mod.toml",'[[site_edit]]\nfile="../bad.toml"\nappend="bad"\n')
    put(mods/"other/mod.toml",'game = [\n "123456789abc",\n]\n')
    put(mods/"other/override/wrong.toml","bad")
    put(mods/"other/other.dll","test dummy, never load")
    put(mods/"modloader_notices.txt","game:abc123def456|other (made for 123456789abc)\nformat2|legacy\n")
    log = run()
    assert 'ready z' in log, log
    assert "skip duplicate nested folder" in log and log.count("ready a") == 1
    assert log.index("ready z")<log.index("ready a")
    assert "missing required file" in log and "skip cycle" in log and "skip nope" in log
    assert "skip other" in log and "ready _parked" not in log and "0 native plugins" in log
    assert not (mods/"bad.toml").exists() and "relative game path" in log
    assert 'speed = 3' in (root/"mod_configs/z.ini").read_text()
    assert 'spawner menu = F7' in ini.read_text() and "spawner on" in log and "spawner = true" in ini.read_text()
    put(ini, ini.read_text().replace("spawner = true", "spawner = false"))
    assert tomllib.loads((mods/".cache/props.toml").read_text())["value"]=="new"
    assert not (mods/".data/loader_trial.txt").exists()
    assert "file reader hooked at dirttown.exe+0x%x" % (img.code_rva + img.code.find(READER)) in log, log
    print("PASS dependencies, version gates, settings migration, safe edits, no self-update")
    source = mods/"maps/sites/example"
    target = profile/"sites/example"
    put(target/"manual.toml", "user")
    put(source/"manual.toml", "do not replace")
    put(source/"example.toml", "original")
    put(source/"extra.txt", "managed")
    put(mods/"a/override/check.txt","winner")
    put(mods/"z/check.txt","base")
    (mods/"z/override/props.toml").rename(mods/"z/props.toml")
    (mods/"z/override").rmdir()
    log = run()
    assert "check.txt also comes from z (a wins)" in log
    assert (target/"manual.toml").read_text()=="user"
    put(target/"example.toml","my edited site")
    put(source/"example.toml","updated")
    run()
    assert (target/"example.toml").read_text()=="my edited site"
    (mods/"maps").rename(mods/"_maps")
    run()
    assert (target/"manual.toml").exists() and (target/"example.toml").exists() and not (target/"extra.txt").exists()
    print("PASS mixed override layouts and site ownership")
    put(mods/"plugin/mod.toml",'needs=["dummy.dll"]')
    put(mods/"plugin/dummy.dll","not executable")
    size = (root/"host.exe").stat().st_size
    with (mods/"modloader_notices.txt").open("a") as f: f.write(f"build:{size}:abc123def456|plugin\n")
    log = run()
    assert f"notice shown before (build:{size}:abc123def456|plugin)" in log, log
    assert "Native plugins skipped" in log and "code mod FAILED" not in log
    (mods/"plugin").rename(mods/"_plugin")
    print("PASS unknown game rejects native plugin before loading")
    put(mods/"old/official/old/mod.toml","format = 1")
    put(mods/"old/wrong.dll","test dummy, never load")
    put(mods/"old/official/current/mod.toml","format = 2")
    put(mods/"old/official/current/model.mesh","first")
    put(mods/"manual/official/manual/mod.toml","format = 2")
    put(native/"manual/mod.toml","manual")
    dest = native / "current"
    src = mods / "old/official/current"
    log = run()
    assert (dest/"model.mesh").read_text()=="first" and not (native/"old").exists()
    assert "already installed manually" in log and (native/"manual/mod.toml").read_text()=="manual"
    assert "0 native plugins" in log
    marker=dest/".modloader"
    before=marker.read_bytes()
    assert "is current" in run()
    put(src/"model.mesh","second")
    put(src/"workshop.toml","refused in a package")
    put(mods/"modloader_notices.txt","broken|old (official install failed, see modloader.log)\ngame:abc123def456|other (made for 123456789abc)\n")
    assert "failed to install" in run()
    assert marker.read_bytes()==before and (dest/"model.mesh").read_text()=="first"
    (src/"workshop.toml").unlink()
    put(src/"extras/notes.txt","the game reads no subfolders")
    put(mods/"direct/mod.toml","format = 2")
    put(mods/"both/mod.toml","format = 2")
    put(native/"both/mod.toml","format = 2")
    put(mods/"modloader_notices.txt","misplaced|direct\ngame:abc123def456|other (made for 123456789abc)\nformat2|old\n")
    log = run()
    assert "subfolder extras" in log and not (dest/"extras").exists()
    assert "notice shown before (misplaced|direct)" in log and "both belongs" in log and "it is there too" in log
    shutil.rmtree(mods/"direct")
    shutil.rmtree(mods/"both")
    shutil.rmtree(native/"both")
    assert (dest/"model.mesh").read_text()=="second" and marker.read_bytes()!=before
    (dest/"model.mesh").write_text("broken")
    run()
    assert (dest/"model.mesh").read_text()=="second"
    dest.rename(root/"held")
    run()
    assert (dest/"model.mesh").read_text()=="second"
    (mods/"old").rename(mods/"_old")
    run()
    assert not dest.exists() and (native/"manual/mod.toml").exists()
    print("PASS official install, manual ownership, rollback, repair, recovery and parking")
    put(mods/"published/official/published/mod.toml","format = 2")
    run()
    pub = native/"published"
    put(pub/"workshop.toml", "local publication")
    put(mods/"published/official/published/mod.toml","format = 2\nversion = 2")
    run()
    assert (pub/"mod.toml").read_text()=="format = 2"
    (mods/"published").rename(mods/"_published")
    run()
    assert (pub/"workshop.toml").read_text()=="local publication"
    print("PASS preserve Workshop metadata on upgrade and removal")
    put(root/"check-sdk","")
    put(ini,"modder mode = true\ntest mod = other\nspawner = true\nextended luau = true\n")
    # Only exercise feature selection. The fixture has no gameplay code.
    (mods/"other/other.dll").unlink()
    log = run()
    assert "developer: testing other" in log and "Unsupported build" in log
    assert "spawner on, extended Luau on" in log and "API found and checked" not in log
    print("PASS developer opt-in, SDK v5, unsupported build fallback")
    needs(root, mods, run)

def step_back(root):
    """The list and the file reader in it are all the loader cannot do without. Without them the game starts as if there
    were no loader; with them a program the loader has never seen runs, without a new loader."""
    mods, profile = root / "mods", root / "app/Dirt Town/123"
    (profile / "mods").mkdir(parents=True)
    (profile / "sites").mkdir()
    for f in ["host.exe", "version.dll"]:
        shutil.copyfile(build / f, root / f)
    # Everything here makes the loader write or load something when it runs.
    put(mods / "z/override/props.toml", 'value="old"\n')
    put(mods / "maps/sites/example/example.toml", "original")
    put(mods / "packed/official/packed/mod.toml", "format = 2")
    put(mods / "plugin/mod.toml", 'needs=["dummy.dll"]')
    put(mods / "plugin/dummy.dll", "test dummy, never load")
    put(root / "check-quiet", "")   # host.exe: no SDK to be had

    def run():
        process = subprocess.run([root / "host.exe", root], cwd=root, env=own_profile.variables(root),
                                 capture_output=True, timeout=20)
        log = (mods / "modloader.log").read_text(encoding="utf-8", errors="replace")
        assert process.returncode == 0 and "startup stopped" not in log, (process.returncode, log[-1500:])
        assert hashfile(root / "version.dll") == hashfile(build / "version.dll")
        return log

    def tree():
        """Every file and folder, but the log and the lists, which the test writes itself."""
        return {p.relative_to(root).as_posix(): hashfile(p) if p.is_file() else None for p in root.rglob("*")
                if p != mods / "modloader.log" and "groundwork" not in p.relative_to(root).parts}

    img = lists.Program(root / "host.exe")
    good, twice = reader_rows(img), twice_rows(img)
    at = img.code_rva + img.code.find(READER)
    listed = root / "groundwork/places" / (img.mark + ".txt")
    other = ["example.one off test"]
    wrong = good[0][:-1] + ("0" if good[0][-1] != "0" else "1")
    before = tree()

    def waits(case):
        log = run()
        assert log.count(WAITS) == 1, (case, log[-1500:])
        assert "file reader hooked" not in log and "ready " not in log and "Plan:" not in log, (case, log[-1500:])
        changed = {k for k in before.keys() | tree().keys() if before.get(k) != tree().get(k)}
        assert not changed, (case, sorted(changed))

    waits("no list")
    for case, rows in (("empty list", []), ("the reader's row taken out", other),
                       ("the reader's row is off", ["file.read off test", *other]), ("a wrong sum", [wrong]),
                       ("no reader at the listed address", [row(img, "file.read", at + 1)]),
                       ("outside the code", [f"file.read func {img.image_size:X} {at:X} 0000000000000000"]),
                       ("one of two readers", twice[:1]), ("the other of two readers", twice[1:]),
                       ("one address twice", [twice[0], twice[0].replace("file.read_a", "file.read_b")])):
        write_list(root, img, rows)
        waits(case)
    listed.write_bytes(b"")
    waits("a list of no bytes")
    write_list(root, img, good, tail=False)
    waits("a list without its end")
    listed.write_bytes(write_list(root, img, good).read_bytes().replace(img.mark.encode(), b"0" * 24))
    waits("the list of another program")
    print("PASS without a list or the file reader in it the game starts as if there were no loader")

    def runs(case, hooks):
        log = run()
        assert WAITS not in log and "ready z" in log, (case, log[-1500:])
        got = sorted(ln.rsplit("+", 1)[1] for ln in log.splitlines() if "file reader hooked" in ln)
        assert got == sorted("0x" + h.split(" ")[2].lower() for h in hooks), (case, got, log[-1500:])
        return log

    (root / "check-quiet").unlink()
    write_list(root, img, good)
    runs("one reader", good)
    assert (profile / "mods/packed/mod.toml").is_file() and (profile / "sites/example/example.toml").is_file()
    assert (root / "mod_configs/mod_loader.ini").is_file()
    write_list(root, img, ["file.read off test", *twice])
    runs("the reader twice", twice)
    # A new version of the game: another program, which the same version.dll has never seen.
    data = bytearray((root / "host.exe").read_bytes())
    check = struct.unpack_from("<I", data, 0x3C)[0] + 24 + 64
    struct.pack_into("<I", data, check, struct.unpack_from("<I", data, check)[0] + 1)
    (root / "host.exe").write_bytes(data)
    new = lists.Program(root / "host.exe")
    assert new.mark != img.mark
    put(root / "check-quiet", "")
    log = run()
    assert WAITS in log and "file reader hooked" not in log, log[-1500:]
    (root / "check-quiet").unlink()
    write_list(root, new, reader_rows(new))
    runs("a new version with its list", reader_rows(new))
    print("PASS a version the loader has never seen runs with its list alone, no new loader")

    # A row of a part taken out: that part is off, with one line, and everything else runs.
    ini = root / "mod_configs/mod_loader.ini"
    put(ini, ini.read_text().replace("spawner = true", "spawner = false"))
    (mods / "plugin").rename(mods / "_plugin")   # with a code mod the loader takes the other way, past the menu's line
    img = new
    good = reader_rows(img)
    names = ["menu.foot_call", "menu.foot_lea", "imgui.add_text"]
    part = [row(img, n, at + 16 * i, "field") for i, n in enumerate(names)]
    def menu_lines():
        log = runs("menu rows", good)
        return [ln for ln in log.splitlines() if "the loader's line on the main menu: off" in ln], log
    write_list(root, img, good + part)
    assert not menu_lines()[0]
    for case, rows in (("taken out", part[:2]),
                       ("a wrong sum", part[:2] + [part[2][:-1] + ("0" if part[2][-1] != "0" else "1")])):
        write_list(root, img, good + rows)
        lines, log = menu_lines()
        assert len(lines) == 1 and lines[0].endswith(OFF_LINE + " imgui.add_text") and log.count(OFF_LINE) == 1, (case, log[-1500:])
    print("PASS a row taken out or with a wrong sum switches off its part alone, with one line")

    # The mods' machine list: its form is one of two rows. With neither, nothing may read the machines.
    def field(n, value):
        return lists.row(img, n, "field", value, img.code_rva + 64)
    listing = good + [field(n, 8 * i) for i, n in enumerate(
        ("site.springs", "site.machines", "site.seat", "site.seat_gen", "site.first_walker", "machine.pos_slot_at"))]
    off = "the machine list for code mods: off, the list for this build of the game has no "
    put(ini, ini.read_text().replace("spawner = false", "spawner = true"))   # else no gameplay part is started at all
    for form in ("site.machines.count", "site.machines.end", None):
        write_list(root, img, listing + ([field(form, 64)] if form else []))
        log = runs("the machine list", good)
        lines = [ln for ln in log.splitlines() if "the machine list for code mods" in ln]
        assert (len(lines) == 0) if form else (len(lines) == 1 and lines[0].endswith(off + "site.machines.count")), (form, lines, log[-1500:])
    print("PASS the mods' machine list is off with one line when the list has neither form of it")

def joins(root):
    """The real way in: the loader loads a code mod's DLL and calls its gw_start, and the mod goes by its folder's name."""
    (root / "app/Dirt Town/123/mods").mkdir(parents=True)
    for f in ["host.exe", "version.dll"]:
        shutil.copyfile(build / f, root / f)
    put(root / "mods/zz_joins/mod.toml", 'name = "Joins"\nneeds = ["joins.dll"]\nrequires = ["groundwork"]')
    shutil.copyfile(build / "joins.dll", root / "mods/zz_joins/joins.dll")
    img = lists.Program(root / "host.exe")
    # site.springs: the loader starts code mods only where it knows the site
    write_list(root, img, [*reader_rows(img), row(img, "site.springs", img.code_rva + 64, "field")])
    for _ in range(10):  # the host ends after 0.13 s, on a busy PC before the loader's thread has loaded the DLL
        process = subprocess.run([root / "host.exe", root], cwd=root, env=own_profile.variables(root),
                                 capture_output=True, timeout=20)
        log = (root / "mods/modloader.log").read_text(encoding="utf-8", errors="replace")
        if process.returncode or "code mod loaded: " in log and "Groundwork" in log:
            break
    assert process.returncode == 0 and "code mod loaded: " in log, (process.returncode, log[-2500:])
    assert log.count("zz_joins: joined Groundwork") == 1 and "zz_joins: off" not in log, log[-2500:]
    print("PASS the built loader starts a mod of Groundwork, by its folder's name")

for test in (step_back, joins, suite):
    with tempfile.TemporaryDirectory(dir=build,prefix="test-") as tmp:
        test(Path(tmp).resolve())
