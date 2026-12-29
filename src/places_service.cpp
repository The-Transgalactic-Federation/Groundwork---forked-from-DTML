// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <windows.h>

#include "places_service.h"

#include "places_list.h"
#include "program_code.h"

#include <algorithm>
#include <atomic>
#include <cstring>

namespace places_service {
namespace {

struct Entry {
    char name[64]; // ended by a zero; the longest name today has 30 characters
    places::RowState state;
    places::Kind kind;
    std::uint32_t value;
};

// Written by Start alone, before g_count says that there is anything; never changed afterwards. No destructor: a mod may still ask
// while the process ends.
Entry g_entries[places::kMaxPlaces];
std::atomic<std::size_t> g_count{0};
std::atomic<bool> g_started{false};
std::atomic<bool> g_closed{false}; // there is no usable list for this program: every place is off

bool Before(const Entry& a, const Entry& b) noexcept { return std::strcmp(a.name, b.name) < 0; }

struct Counts {
    std::size_t rows = 0, holds = 0, off = 0;
    bool tooMany = false;
};

places::ListState Read(const places::Program& p, const char* text, std::size_t size, Counts& c) noexcept {
    const places::ListState state = places::eachRow(p, text, size, [&c](const places::ListRow& r) noexcept {
        if (c.rows == places::kMaxPlaces) {
            c.tooMany = true;
            return;
        }
        Entry& e = g_entries[c.rows++];
        const std::size_t len = (std::min)(r.len, sizeof e.name - 1);
        std::memcpy(e.name, r.name, len);
        e.name[len] = 0;
        e.state = len == r.len ? r.state : places::RowState::Damaged;
        e.kind = r.kind;
        e.value = r.value;
    });
    if (state != places::ListState::Read) {
        return state;
    }
    if (c.tooMany) {
        return places::ListState::Damaged;
    }
    std::sort(g_entries, g_entries + c.rows, Before);
    for (std::size_t i = 1; i < c.rows; ++i) { // a name that stands there twice: neither row counts
        if (!std::strcmp(g_entries[i - 1].name, g_entries[i].name)) {
            g_entries[i - 1].state = g_entries[i].state = places::RowState::Damaged;
        }
    }
    for (std::size_t i = 0; i < c.rows; ++i) {
        c.holds += g_entries[i].state == places::RowState::Holds;
        c.off += g_entries[i].state == places::RowState::Off;
    }
    return state;
}

// The row of this name in the list that was read; nullptr: none, or no list.
const Entry* Find(const char* name) noexcept {
    const std::size_t count = g_count.load(std::memory_order_acquire);
    if (!name || !count || g_closed.load(std::memory_order_acquire) || strnlen(name, sizeof(Entry::name)) == sizeof(Entry::name)) {
        return nullptr;
    }
    const Entry* const end = g_entries + count;
    const Entry* const e =
        std::lower_bound(static_cast<const Entry*>(g_entries), end, name,
                         [](const Entry& a, const char* n) noexcept { return std::strcmp(a.name, n) < 0; });
    return e != end && std::strcmp(e->name, name) == 0 ? e : nullptr;
}

} // namespace

void Start(const std::uint8_t* image, const wchar_t* dir, LogFn log) noexcept {
    if (!image || !dir || !log || g_started.exchange(true)) {
        return;
    }
    constexpr const char* kOff = "every part of a mod that needs a place in the game is off";
    places::Program p;
    if (!places::programOf(image, p)) {
        g_closed.store(true, std::memory_order_release);
        log("Places: the program's header cannot be read, so %s.", kOff);
        return;
    }
    std::size_t size = 0;
    char* const text = places::readListFile(dir, p.mark, size);
    if (!text) {
        g_closed.store(true, std::memory_order_release);
        log("Places: no list for this build of the game (%s), so %s.", p.mark, kOff);
        return;
    }
    // The program's code out of its file: another DLL's jump may stand in the running code already.
    program_code::Region code;
    if (program_code::FileCodeOf(image, code)) {
        p.code = code;
    }
    Counts c;
    const places::ListState state = Read(p, text, size, c);
    HeapFree(GetProcessHeap(), 0, text);
    if (const std::uint8_t* const view = p.code.data - p.code.rva; view != image) {
        UnmapViewOfFile(view);
    }
    if (state != places::ListState::Read) {
        g_closed.store(true, std::memory_order_release);
    }
    if (state == places::ListState::OtherProgram) {
        log("Places: the list %s.txt is for another build of the game, so %s.", p.mark, kOff);
    } else if (state != places::ListState::Read) {
        log("Places: the list %s.txt is damaged, so %s.", p.mark, kOff);
    } else {
        log("Places: list %s.txt, %zu places for mods, %zu not in this build, %zu rows that do not fit and are refused.", p.mark, c.holds, c.off,
            c.rows - c.holds - c.off);
        g_count.store(c.rows, std::memory_order_release);
    }
}

bool Holds(const char* name) noexcept {
    const Entry* const e = Find(name);
    return e && e->state == places::RowState::Holds;
}

} // namespace places_service

extern "C" int DtPlace1(const char* name, std::uint32_t kind, std::uint32_t* value) noexcept {
    using namespace places_service;
    const std::size_t count = g_count.load(std::memory_order_acquire);
    if (!name || !value || strnlen(name, sizeof(Entry::name)) == sizeof(Entry::name)) {
        return -1;
    }
    if (g_closed.load(std::memory_order_acquire)) {
        return 0;
    }
    const Entry* const e = count ? Find(name) : nullptr;
    if (!e) {
        return -1;
    }
    if (e->state != places::RowState::Holds || static_cast<std::uint32_t>(e->kind) != kind) {
        return 0; // "off", or refused: off as well
    }
    *value = e->value;
    return 1;
}
