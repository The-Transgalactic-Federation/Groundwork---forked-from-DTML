// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "groundwork_patch.h"

#include <windows.h>
#include <tlhelp32.h>

#include <intrin.h>
#include <string.h>
#include <vector>

// The two ways are the loader's (DirtTownModLoader src/ml_api.cpp, WriteRel; MIT, (c) 2026 veilednet).

namespace gw {

namespace {

constexpr int kTries = 100; // with a millisecond between them: how long a held write waits for a thread to leave

// The other threads of this process, held while this lives. No allocation and no free between holding and letting go:
// one of them may own the heap.
struct Others {
    std::vector<DWORD> ids;
    std::vector<HANDLE> held;
    bool ok = false;

    Others() {
        const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) {
            return;
        }
        const DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
        THREADENTRY32 t{};
        t.dwSize = sizeof t;
        for (BOOL more = Thread32First(snap, &t); more; more = Thread32Next(snap, &t)) {
            if (t.th32OwnerProcessID == pid && t.th32ThreadID != me) {
                ids.push_back(t.th32ThreadID);
            }
        }
        CloseHandle(snap);
        held.reserve(ids.size());
        for (const DWORD id : ids) {
            if (const HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, id)) {
                if (SuspendThread(h) != static_cast<DWORD>(-1)) {
                    held.push_back(h);
                } else {
                    CloseHandle(h); // it is ending
                }
            }
        }
        ok = true;
    }
    Others(const Others&) = delete;
    Others& operator=(const Others&) = delete;
    ~Others() {
        for (const HANDLE h : held) {
            ResumeThread(h);
            CloseHandle(h);
        }
    }

    // Does one of them stand after `from` and before `to`, or will it come back there? Unknown counts as yes. The stack
    // is searched for such an address as a value: a chance hit only makes us wait.
    bool Between(uintptr_t from, uintptr_t to) const {
        const auto in = [=](uintptr_t v) { return v > from && v < to; };
        for (const HANDLE h : held) {
            CONTEXT c{};
            c.ContextFlags = CONTEXT_CONTROL;
            MEMORY_BASIC_INFORMATION m;
            if (!GetThreadContext(h, &c) || in(c.Rip) || !VirtualQuery(reinterpret_cast<void*>(c.Rsp), &m, sizeof m)) {
                return true;
            }
            const uintptr_t end = reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize;
            for (uintptr_t p = c.Rsp; p + sizeof p <= end; p += sizeof p) {
                if (in(*reinterpret_cast<const uintptr_t*>(p))) {
                    return true;
                }
            }
        }
        return false;
    }
};

bool HeldWrite(uint8_t* at, const uint8_t* was, const uint8_t* now, size_t n) {
    const auto from = reinterpret_cast<uintptr_t>(at);
    for (int i = 0; i < kTries; i++) {
        {
            const Others others;
            if (!others.ok || memcmp(at, was, n) != 0) {
                return false;
            }
            if (!others.Between(from, from + n)) {
                memcpy(at, now, n);
                return true;
            }
        }
        Sleep(1);
    }
    return false;
}

// One locked write of the aligned 8 bytes that hold them all; the rest of the block stays as it is.
bool Locked8(uint8_t* at, const uint8_t* was, const uint8_t* now, size_t n) {
    const size_t off = reinterpret_cast<uintptr_t>(at) % 8;
    auto* block = reinterpret_cast<volatile LONG64*>(at - off);
    for (;;) {
        const LONG64 old = *block;
        if (memcmp(reinterpret_cast<const uint8_t*>(&old) + off, was, n) != 0) {
            return false;
        }
        LONG64 next = old;
        memcpy(reinterpret_cast<uint8_t*>(&next) + off, now, n);
        if (InterlockedCompareExchange64(block, next, old) == old) {
            return true;
        }
    }
}

// The same with 16 bytes.
bool Locked16(uint8_t* at, const uint8_t* was, const uint8_t* now, size_t n) {
    const size_t off = reinterpret_cast<uintptr_t>(at) % 16;
    auto* block = reinterpret_cast<volatile LONG64*>(at - off);
    alignas(16) LONG64 old[2] = {block[0], block[1]};
    for (;;) {
        if (memcmp(reinterpret_cast<const uint8_t*>(old) + off, was, n) != 0) {
            return false;
        }
        alignas(16) LONG64 next[2] = {old[0], old[1]};
        memcpy(reinterpret_cast<uint8_t*>(next) + off, now, n);
        if (_InterlockedCompareExchange128(block, next[1], next[0], old)) { // else `old` is what stands there now
            return true;
        }
    }
}

} // namespace

bool Swap(uint8_t* at, const uint8_t* was, const uint8_t* now, size_t n, bool inside) {
    DWORD old;
    if (n == 0 || n > 16 || !VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) {
        return false;
    }
    const auto a = reinterpret_cast<uintptr_t>(at);
    const bool done = !inside && a % 8 + n <= 8     ? Locked8(at, was, now, n)
                      : !inside && a % 16 + n <= 16 ? Locked16(at, was, now, n)
                                                    : HeldWrite(at, was, now, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return done;
}

} // namespace gw
