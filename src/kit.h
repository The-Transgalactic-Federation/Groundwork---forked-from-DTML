// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// Loader manifest files, optional data edits and supported game events.
#pragma once
#include <filesystem>
#include <map>
#include <vector>
#include <string>

namespace kit {
using LogFn = void (*)(const char* fmt, ...);

struct Manifest {
    std::vector<std::string> games, dependencies;
    std::string minLoader;
};
std::string Inspect(const std::filesystem::path& dir, Manifest& manifest);

// Resolve both override layouts in dependency order, then compose edits. A [[site_edit]] may say what it needs, needs_mod
// (a mod's folder) and needs_places (names of places): without them its else_find/else_replace is applied instead, or
// nothing when it has none, so that a save never names what no part of a mod can bring. `holds` says whether a place is
// there; `plugins` whether this build of the game gets the mods' DLLs (a needed mod with a DLL is not there without).
void LoadMods(const std::filesystem::path& game, std::map<std::string, std::string>& over, LogFn log,
              bool (*holds)(const char*) = nullptr, bool plugins = false);
// Whether PatchGame will know this build of the game, so that the mods' DLLs are loaded.
bool RunsPlugins();

struct SpawnerReplacement { std::string display, mod; };
// A staging machine override can supply a label for its existing F10 row.
const SpawnerReplacement* FindSpawnerReplacement(const char* id);
// [[spawner_trailer]] in a mod.toml: a trailer row for the F10 Trailers tab, and optionally the
// combination row that is hidden from Machines while that trailer is in the catalog.
struct SpawnerTrailer { std::string trailer, combination; };
const std::vector<SpawnerTrailer>& SpawnerTrailers();

// Start requested runtime services only on a recognized build.
const std::vector<std::string>& EventMods();
// The name a mod folder gives in its mod.toml, else the folder's own.
std::string ModName(const std::filesystem::path& dir);
// plugins: names of the mods with native code, for the message on an unknown build.
bool PatchGame(LogFn log, const std::vector<std::string>& plugins);
// Only the main menu line, for a start with no runtime services.
void MenuNote(LogFn log);
}
