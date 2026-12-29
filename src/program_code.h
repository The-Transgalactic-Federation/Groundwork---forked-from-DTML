// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The game's code: where it lies in the loaded program, and the same bytes as the program's file has them.
//
// Why the file: several mods may hook one call of the game, so another DLL's jump may stand in the running code already.
// The file still has the game's own bytes. This is only for checking the list of places; whoever writes into the code
// looks at the code in memory first. It costs one mapping of the file, whose pages Windows shares with the running program.
#pragma once
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace program_code {

inline int HexVal(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

// A readable stretch of the image: data[0] is at `rva`.
struct Region {
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint32_t rva = 0;
};

// The executable sections of a PE image mapped at `image` (first to last, as one stretch). false when the
// headers are not a PE32+ image's.
inline bool CodeOf(const uint8_t* image, Region& r) {
    if (!image || image[0] != 'M' || image[1] != 'Z') {
        return false;
    }
    uint32_t pe;
    memcpy(&pe, image + 0x3C, 4);
    if (memcmp(image + pe, "PE\0\0", 4) != 0) {
        return false;
    }
    uint16_t nsec, optsz;
    memcpy(&nsec, image + pe + 6, 2);
    memcpy(&optsz, image + pe + 20, 2);
    const uint8_t* sec = image + pe + 24 + optsz;
    uint32_t lo = UINT32_MAX, hi = 0;
    for (uint16_t i = 0; i < nsec; i++, sec += 40) {
        uint32_t vsize, va, ch;
        memcpy(&vsize, sec + 8, 4);
        memcpy(&va, sec + 12, 4);
        memcpy(&ch, sec + 36, 4);
        if (!(ch & 0x20000000u)) { // IMAGE_SCN_MEM_EXECUTE
            continue;
        }
        lo = va < lo ? va : lo;
        hi = va + vsize > hi ? va + vsize : hi;
    }
    if (lo >= hi) {
        return false;
    }
    r.data = image + lo;
    r.size = hi - lo;
    r.rva = lo;
    return true;
}

inline bool Contains(const Region& r, uint32_t rva, size_t n) {
    return rva >= r.rva && rva - r.rva <= r.size && n <= r.size - (rva - r.rva);
}

// The code of the program or DLL loaded at `image`, out of its file. The view stays mapped (one per call: call it once
// during setup). When the file cannot be mapped or is another one, `r` is the code in memory, as CodeOf gives it.
inline bool FileCodeOf(const uint8_t* image, Region& r) {
    Region live;
    if (!CodeOf(image, live)) {
        return false;
    }
    r = live;
    wchar_t path[2048];
    const DWORD n = GetModuleFileNameW(reinterpret_cast<HMODULE>(const_cast<uint8_t*>(image)), path, 2048);
    if (!n || n >= 2048) {
        return true;
    }
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return true;
    }
    const HANDLE map = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    CloseHandle(file);
    if (!map) {
        return true;
    }
    const auto* view = static_cast<const uint8_t*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0));
    CloseHandle(map);
    Region own;
    if (view && CodeOf(view, own) && own.rva == live.rva && own.size == live.size) {
        r = own;
    } else if (view) {
        UnmapViewOfFile(view);
    }
    return true;
}

} // namespace program_code
