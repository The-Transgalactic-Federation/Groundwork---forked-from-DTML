// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The loader's numbers, out of the list for this build of the game (places_service). A part of the loader asks for all it
// needs at once; one that is missing switches off that part, with one line in the log. No number of the game is compiled in.
#pragma once
#include "places_service.h"
#include "site_field.h"
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace numbers {
inline bool Get(const char* name, std::uint32_t& value) noexcept {
    for (std::uint32_t kind = 0; kind < 4; ++kind)        // a name stands in the list once, with one of the four kinds
        if (DtPlace1(name, kind, &value) == 1) return true;
    value = 0;
    return false;
}
inline bool Has(const char* name) noexcept { std::uint32_t v; return Get(name, v); }

// A field that a later game moved into an object of its own has two rows, the object's pointer in the site and the field
// in it (site_field.h); 0 when neither form is there.
inline std::uint32_t Object(const char* direct, const char* pointer, const char* field) noexcept {
    std::uint32_t at = 0, p = 0, f = 0;
    if (Get(direct, at)) return at;
    if (!Get(pointer, p) || !Get(field, f) || p % 8 || p >= 0x40000 || f >= 0x2000) return 0;
    return site_field::Via(p, f);
}

struct Need { const char* name; std::uint32_t* to; };

// Fills every `to` (0 where it is missing). False, and one line that names the first missing one, when any is missing.
inline bool Part(const char* part, std::initializer_list<Need> needs, void (*log)(const char*, ...)) noexcept {
    const char* first = nullptr;
    for (const Need& n : needs)
        if (!Get(n.name, *n.to) && !first) first = n.name;
    if (first) log("%s: off, the list for this build of the game has no %s", part, first);
    return !first;
}

// Object, for a part that can do without the field: one line that names what the list lacks.
inline std::uint32_t Object(const char* part, const char* direct, const char* pointer, const char* field,
                            void (*log)(const char*, ...)) noexcept {
    const std::uint32_t at = Object(direct, pointer, field);
    if (!at) log("%s: off, the list for this build of the game has no %s", part, Has(pointer) ? field : pointer);
    return at;
}

// The site's lists are {begin, end, cap} (a list of places then has site.machines.end) or, in later games, {begin, count,
// cap} (site.machines.count). One with neither row says nothing about the form: whoever reads such a list is off.
inline bool ListForm(const char* part, void (*log)(const char*, ...), bool* counted = nullptr) noexcept {
    const bool count = Has("site.machines.count");
    if (counted) *counted = count;
    if (count || Has("site.machines.end")) return true;
    log("%s: off, the list for this build of the game has no site.machines.count", part);
    return false;
}

// Where the main loop keeps the site, read from the `mov rdx, reg` that hands it to the call after the HUD (`call`: that
// call): 0 r15, 1 rdi, 2 r12, 3 r14; -1: none of the forms of that call.
inline int SiteReg(const std::uint8_t* call) noexcept {
    static const std::uint8_t mov[4][3] = { { 0x4C, 0x89, 0xFA }, { 0x48, 0x89, 0xFA }, { 0x4C, 0x89, 0xE2 }, { 0x4C, 0x89, 0xF2 } };
    static const std::uint8_t rcx14[3] = { 0x4C, 0x89, 0xF1 }, rcx13[3] = { 0x4C, 0x89, 0xE9 };   // mov rcx, r14 / r13
    static const std::uint8_t lea[4] = { 0x48, 0x8D, 0x8C, 0x24 };                                 // lea rcx, [rsp + x]
    static const std::uint8_t load[4] = { 0x48, 0x8B, 0x8C, 0x24 };                                // mov rcx, [rsp + x]
    for (int r = 0; r < 4; r++) {
        if (!std::memcmp(call - 6, mov[r], 3) && (!std::memcmp(call - 3, rcx14, 3) || !std::memcmp(call - 3, rcx13, 3))) return r;
        if (!std::memcmp(call - 11, mov[r], 3) && !std::memcmp(call - 8, lea, 4)) return r;
        if (!std::memcmp(call - 3, mov[r], 3) && !std::memcmp(call - 11, load, 4)) return r;
    }
    return -1;
}
} // namespace numbers
