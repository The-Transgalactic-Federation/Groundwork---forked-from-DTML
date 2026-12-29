// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The list of places for one build of the game, groundwork/places/<mark>.txt, and its reader. docs/GAME_VERSIONS.md explains
// the format. The file is not trusted: a row counts only with its checksum over name, value and the program's own bytes, and
// only with a number that this program can have. No heap but the file's own text; nothing in here throws.
#pragma once

#include "program_code.h"

#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace places {

enum class Kind : uint8_t { Func, Code, Data, Field }; // the order of `kind` in DtPlace1
inline constexpr const char* kKindNames[] = {"func", "code", "data", "field"};
inline constexpr size_t kKinds = sizeof kKindNames / sizeof *kKindNames;

inline constexpr size_t kMaxPlaces = 2048;
inline constexpr size_t kMaxList = size_t{256} * 1024;
inline constexpr uint32_t kMaxField = 0x1000000; // no structure of the game is larger
inline constexpr uint32_t kBefore = 8, kWindow = 32; // the bytes a row vouches for
inline constexpr uint64_t kFnv = 0xCBF29CE484222325u;

inline uint64_t fnv(uint64_t h, const uint8_t* d, size_t n) noexcept {
    for (size_t i = 0; i < n; ++i) {
        h = (h ^ d[i]) * 0x100000001B3u;
    }
    return h;
}

// ---- the program

struct Program {
    program_code::Region code;
    uint32_t imageSize = 0;
    char mark[25] = {}; // time stamp, image size and checksum of its header: the name of its list
};

inline bool programOf(const uint8_t* image, Program& p) noexcept {
    p = Program{};
    if (!program_code::CodeOf(image, p.code)) {
        return false;
    }
    uint32_t pe = 0, v[3] = {};
    memcpy(&pe, image + 0x3C, 4);
    memcpy(&v[0], image + pe + 8, 4);
    memcpy(&v[1], image + pe + 24 + 56, 4);
    memcpy(&v[2], image + pe + 24 + 64, 4);
    p.imageSize = v[1];
    for (uint32_t i = 0; i < 24; ++i) {
        p.mark[i] = "0123456789ABCDEF"[(v[i / 8] >> (28U - 4U * (i % 8U))) & 15U];
    }
    return true;
}

// Why a place of this kind cannot be at `v` in the program; null when it can.
inline const char* outOfRange(const Program& p, Kind kind, uint32_t v) noexcept {
    if ((kind == Kind::Func || kind == Kind::Code) && !program_code::Contains(p.code, v, 1)) {
        return "not in the code";
    }
    if ((kind == Kind::Field && v >= kMaxField) || (kind == Kind::Data && v >= p.imageSize)) {
        return "too large";
    }
    return nullptr;
}

// ---- the list

// One line of the file without its end; next() cuts it into words at single spaces.
struct Line {
    const char* at;
    const char* end;
    bool next(const char*& w, size_t& n) noexcept {
        if (!at || at >= end) {
            return false;
        }
        const auto* gap = static_cast<const char*>(memchr(at, ' ', static_cast<size_t>(end - at)));
        w = at;
        n = static_cast<size_t>((gap ? gap : end) - at);
        at = gap ? gap + 1 : nullptr;
        return n != 0;
    }
    bool is(const char* word) noexcept {
        const char* w = nullptr;
        size_t n = 0;
        return next(w, n) && n == strlen(word) && !memcmp(w, word, n);
    }
    bool hex(uint64_t& v, size_t most) noexcept {
        const char* w = nullptr;
        size_t n = 0;
        if (!next(w, n) || n > most) {
            return false;
        }
        v = 0;
        for (size_t i = 0; i < n; ++i) {
            const int d = program_code::HexVal(w[i]);
            if (d < 0) {
                return false;
            }
            v = (v << 4U) | static_cast<unsigned>(d);
        }
        return true;
    }
};

enum class RowState : uint8_t { Holds, Off, Damaged }; // Damaged: also a row made for other bytes than this program's

struct ListRow {
    const char* name; // `len` characters, not ended by a zero
    size_t len;
    RowState state;
    Kind kind;      // of a row that holds
    uint32_t value; // of a row that holds
};

enum class ListState : uint8_t { None, Damaged, OtherProgram, Read };

// `start`: the row's first character; `row`: what follows its name.
inline void checkRow(const Program& p, const char* start, Line row, ListRow& r) noexcept {
    r.state = RowState::Damaged;
    Line word = row;
    if (word.is("off")) {
        r.state = RowState::Off;
        return;
    }
    size_t kind = 0;
    for (; kind < kKinds; ++kind) {
        word = row;
        if (word.is(kKindNames[kind])) {
            break;
        }
    }
    uint64_t v = 0, at = 0, sum = 0;
    if (kind == kKinds || !word.hex(v, 8) || !word.hex(at, 8)) {
        return;
    }
    const char* const text = word.at;
    if (!text || !word.hex(sum, 16) || word.at || at < kBefore ||
        !program_code::Contains(p.code, static_cast<uint32_t>(at) - kBefore, kWindow)) {
        return;
    }
    uint64_t h = fnv(kFnv, reinterpret_cast<const uint8_t*>(start), static_cast<size_t>(text - start));
    h = fnv(h, p.code.data + (static_cast<uint32_t>(at) - kBefore - p.code.rva), kWindow);
    r.kind = static_cast<Kind>(kind);
    r.value = static_cast<uint32_t>(v);
    if (h == sum && !outOfRange(p, r.kind, r.value)) {
        r.state = RowState::Holds;
    }
}

// f(row) for every row with a name, only when the answer is Read. First the frame: a file that is cut off or has lines too
// many or too few is not read at all, since the "off" rows that it lost would not be missed. The names may repeat.
template <class F> ListState eachRow(const Program& p, const char* list, size_t size, F f) noexcept {
    if (!list || !size) {
        return ListState::None;
    }
    // A zero ends a name for strncmp and not for its length: no file of ours has one.
    if (size > kMaxList || list[size - 1] != '\n' || memchr(list, 0, size)) {
        return ListState::Damaged;
    }
    const char* const end = list + size;
    size_t lines = 0;
    const char* last = list;
    for (const char* s = list; s < end; ++lines) {
        last = s;
        s = static_cast<const char*>(memchr(s, '\n', static_cast<size_t>(end - s))) + 1;
    }
    Line tail{last, end - 1}, head{list, static_cast<const char*>(memchr(list, '\n', size))};
    const char* w = nullptr;
    size_t n = 0, rows = 0;
    if (lines < 2 || !head.is("places") || !head.is("1") || !tail.is("end") || !tail.next(w, n) || n > 6) {
        return ListState::Damaged;
    }
    for (size_t i = 0; i < n; ++i) {
        if (w[i] < '0' || w[i] > '9') {
            return ListState::Damaged;
        }
        rows = rows * 10 + static_cast<size_t>(w[i] - '0');
    }
    if (rows != lines - 2) {
        return ListState::Damaged;
    }
    if (!head.is(p.mark)) {
        return ListState::OtherProgram;
    }
    for (const char* s = head.end + 1; s < last;) {
        const auto* stop = static_cast<const char*>(memchr(s, '\n', static_cast<size_t>(end - s)));
        Line row{s, stop};
        if (row.next(w, n)) {
            ListRow r{w, n, RowState::Damaged, Kind::Field, 0};
            checkRow(p, s, row, r);
            f(r);
        }
        s = stop + 1;
    }
    return ListState::Read;
}


// The file <dir>\<mark>.txt; null when it is not there, empty or larger than a list can be. free() is HeapFree.
inline char* readListFile(const wchar_t* dir, const char* mark, size_t& size) noexcept {
    size = 0;
    wchar_t path[1024];
    size_t n = 0;
    const auto add = [&](wchar_t c) {
        if (n < 1023) {
            path[n++] = c;
        }
    };
    for (const wchar_t* c = dir; *c; ++c) {
        add(*c);
    }
    add(L'\\');
    for (const char* c = mark; *c; ++c) {
        add(static_cast<wchar_t>(*c));
    }
    for (const char* c = ".txt"; *c; ++c) {
        add(static_cast<wchar_t>(*c));
    }
    path[n] = 0;
    if (n >= 1023) {
        return nullptr;
    }
    const HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        return nullptr;
    }
    char* text = nullptr;
    LARGE_INTEGER have;
    if (GetFileType(f) == FILE_TYPE_DISK && GetFileSizeEx(f, &have) && have.QuadPart > 0 &&
        have.QuadPart <= static_cast<LONGLONG>(kMaxList)) {
        const auto want = static_cast<DWORD>(have.QuadPart);
        text = static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, want));
        DWORD got = 0;
        if (text && ReadFile(f, text, want, &got, nullptr) && got == want) {
            size = want;
        } else if (text) {
            HeapFree(GetProcessHeap(), 0, text);
            text = nullptr;
        }
    }
    CloseHandle(f);
    return text;
}

} // namespace places
