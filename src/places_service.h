// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The list of places that this loader keeps for the mods' DLLs, and the export that answers for it (DtPlace1). Ours, not part of
// the loader that this one is built on. The format: places_list.h.
#pragma once
#include <cstdint>

namespace places_service {
using LogFn = void (*)(const char* fmt, ...);

// Reads <dir>\<mark of the program>.txt for the program loaded at `image`, writes one line to the log, and opens the service.
// Only the first call does anything. Whatever is wrong with the file, the program or the folder, every name is answered "off" then.
void Start(const std::uint8_t* image, const wchar_t* dir, LogFn log) noexcept;
// Whether the list has this name for this program, whatever its kind: what a mod.toml's needs_places asks.
bool Holds(const char* name) noexcept;
} // namespace places_service

// 1 and *value: here it is. 0: off. The list says so, or its row is refused (does not fit the program, another kind, twice),
// or there is no usable list for this program (then every name is off, also for DLLs that would search by themselves).
// -1: nothing known (the list is read and has no such name, or Start has not run). Any thread, no locks.
extern "C" int DtPlace1(const char* name, std::uint32_t kind, std::uint32_t* value) noexcept;
