// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What is in a file, without reading it again at every start. The install of the official machines (official.cpp) compares
// the SHA-256 of every such file with the one in the game's own mods folder, which takes seconds when there are many large ones. Here the hash of the last start is taken for a file that is the very same one: same volume and file
// number, size, time of writing and time of change. The time of change is the one that counts: Windows sets it at every
// write, rename and new date, and no copying program can put it back.
// Everything is read when that is in doubt: the list is damaged or from another version of the loader, a file changed
// moments before it was read, it has a second name, the disk keeps no time of change, and once a week in any case.
#pragma once
#include "mod_dirs.h"

namespace known {
struct Settings {
    std::filesystem::path list; // where the list of the last start lies
    std::string version;        // of the loader; another one throws the list away
    bool keep = true;           // false: no list, every file is read at every start
    int threads = 1;            // more than one never inside DllMain: a new thread waits there for DllMain's end
};
// Looks at every file directly in these folders, side by side, and has its hash ready.
void Ahead(const Settings& s, const std::vector<std::filesystem::path>& folders, mods::LogFn log);
// The hash that Ahead has ready, given out once; else mods::Sha256File.
std::string Sha256(const std::filesystem::path& file);
}
