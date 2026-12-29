// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A [[site_edit]] that needs a mod and places, on a build of the game that gets the mods' DLLs. integration.py runs the built
// loader, whose own host is a build nobody knows, so it cannot see this side. Run by tests\run.bat.
#include "../src/kit.h"
#include "../src/ml_api.h"
#include "../src/mod_config.h"
#include "../src/mod_dirs.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

static std::vector<fs::path> g_dirs;
static std::string g_log;
static bool g_places = true;
static int g_fail = 0;

const std::vector<fs::path>& mods::Dirs() { return g_dirs; }
bool mods::GameHasMods() { return true; }
void ml::Declare(const std::string&, const std::vector<std::string>&) {}
void cfg::Declare(const char*, const char*, const std::vector<cfg::Setting>&) {}

static void Log(const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_log += b;
    g_log += '\n';
}
static bool Holds(const char*) { return g_places; }

static void Put(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// What the game then reads: the edited mats.toml, or the base when nothing edited it.
static std::string Run(const fs::path& game, bool plugins) {
    g_log.clear();
    for (const auto& d : g_dirs) {
        kit::Manifest m;
        if (fs::exists(d / "mod.toml")) kit::Inspect(d, m);
    }
    std::map<std::string, std::string> over;
    kit::LoadMods(game, over, &Log, &Holds, plugins);
    std::ifstream in(fs::path(over["mats.toml"]), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            ++g_fail;                                                             \
            printf("FAIL needs.cpp:%d: %s\n%s\n", __LINE__, #c, g_log.c_str()); \
        }                                                                         \
    } while (0)

int main() {
    const fs::path game = fs::current_path() / "build/v4/needs-game"; // run.bat starts it in loader
    const fs::path base = game / "mods/zz_base", wood = game / "mods/zz_wood", mats = game / "mods/zz_mats";
    fs::remove_all(game); // what an earlier run left would answer for this one
    g_dirs = {base, wood, mats};
    Put(base / "override/mats.toml", "[alias]\nmud = \"dirt\"\n");
    Put(wood / "mod.toml", "name = \"Wood\"\n");
    const std::string edit =
        "name = \"Materials\"\n[[site_edit]]\nfile = \"mats.toml\"\nneeds_mod = \"zz_wood\"\n%PLACES%"
        "append = '''\n[[material]]\nname = \"wood_chips\"'''\n"
        "else_find = '''\n[alias]\n'''\nelse_replace = '''\n[alias]\nwood_chips = \"topsoil\"\n'''\n";
    const auto manifest = [&](const std::string& places) {
        std::string t = edit;
        t.replace(t.find("%PLACES%"), strlen("%PLACES%"), places);
        Put(mats / "mod.toml", t);
    };
    const auto full = [](const std::string& s) { return s.find("name = \"wood_chips\"") != std::string::npos; };
    const auto safe = [](const std::string& s) { return s.find("wood_chips = \"topsoil\"") != std::string::npos; };

    manifest("needs_places = [\"example.one\"]\n");
    std::string got = Run(game, true); // Wood's folder is there, its DLL is gone (quarantined, taken out)
    CHECK(!full(got) && safe(got));
    Put(wood / "version.dll", "the loader never loads a mod's version.dll");
    got = Run(game, true);
    CHECK(!full(got) && safe(got));
    fs::create_directories(wood / "old.dll"); // a folder is no DLL
    got = Run(game, true);
    CHECK(!full(got) && safe(got));
    Put(wood / "zz_wood.dll", "test dummy, never loaded");
    got = Run(game, true);
    CHECK(full(got) && !safe(got));
    got = Run(game, false); // this build of the game gets no DLLs
    CHECK(!full(got) && safe(got));
    g_places = false;
    got = Run(game, true);
    CHECK(!full(got) && safe(got));
    g_places = true;

    manifest(""); // needs_mod alone: a mod of files is its folder
    fs::rename(wood / "zz_wood.dll", wood / "dll.off");
    got = Run(game, true);
    CHECK(full(got));
    got = Run(game, false);
    CHECK(full(got));

    printf("needs: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
