// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The loader's patching of code (src/groundwork_patch.h): code is changed while another thread runs it. Its own few bytes of code, nothing of the game.
#include "quiet.h"
#include "../src/groundwork_patch.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <vector>
#include <thread>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        ++g_checks;                                                                                                    \
        if (!(x)) {                                                                                                    \
            ++g_failed;                                                                                                \
            std::printf("  FAILED %s:%d  %s\n", __FILE__, __LINE__, #x);                                               \
        }                                                                                                              \
    } while (0)

namespace {

uint8_t* g_page = nullptr;
using Fn = uint64_t (*)();
Fn As(uint8_t* at) { return reinterpret_cast<Fn>(at); }

constexpr size_t kLen = 7;
// where the replaced instruction starts in its cache line: inside 8 bytes, inside 16, over two times 16, over two lines
constexpr size_t kPlaces[] = {0, 6, 12, 61};

const uint8_t kWas[kLen] = {0x48, 0xC7, 0xC0, 0x01, 0x00, 0x00, 0x00}; // mov rax, 1

// A fresh function "mov rax, 1; ret" at this place, and the call that replaces the mov, to `stub`.
struct Func {
    uint8_t* at;
    uint8_t now[kLen] = {0xE8, 0, 0, 0, 0, 0x66, 0x90}; // call stub; a two-byte no-op
    Func(int slot, size_t place, const uint8_t* stub) : at(g_page + 128 * slot + place) {
        memcpy(at, kWas, kLen);
        at[kLen] = 0xC3;
        const auto rel = static_cast<int32_t>(stub - (at + 5));
        memcpy(now + 1, &rel, sizeof rel);
        FlushInstructionCache(GetCurrentProcess(), at, kLen + 1);
    }
    bool is(const uint8_t* bytes) const { return memcmp(at, bytes, kLen) == 0; }
};

uint8_t* Two() { // mov eax, 2; ret
    uint8_t* s = g_page + 2048;
    const uint8_t code[] = {0xB8, 0x02, 0x00, 0x00, 0x00, 0xC3};
    memcpy(s, code, sizeof code);
    return s;
}

volatile uint8_t *g_entered = nullptr, *g_go = nullptr;

// says it is there, waits for g_go, then gives 2
uint8_t* Waits() {
    uint8_t* s = g_page + 2112;
    uint8_t code[] = {0xC6, 0x05, 0, 0, 0, 0, 0x01, // mov byte [entered], 1
                      0x80, 0x3D, 0, 0, 0, 0, 0x00, // cmp byte [go], 0
                      0x74, 0xF7,                   // je the cmp
                      0xB8, 0x02, 0x00, 0x00, 0x00, 0xC3};
    const auto to = [&](size_t field, size_t end, volatile uint8_t* what) {
        const auto rel = static_cast<int32_t>(const_cast<uint8_t*>(what) - (s + end));
        memcpy(code + field, &rel, sizeof rel);
    };
    to(2, 7, g_entered);
    to(9, 14, g_go);
    memcpy(s, code, sizeof code);
    *g_entered = *g_go = 0;
    FlushInstructionCache(GetCurrentProcess(), s, sizeof code);
    return s;
}

void WrongBytes() { // another mod was there first
    int slot = 0;
    for (const size_t place : kPlaces) {
        for (const bool inside : {false, true}) {
            Func f(slot, place, Two());
            f.at[kLen - 1] = 0x90;
            CHECK(!gw::Swap(f.at, kWas, f.now, kLen, inside));
            CHECK(f.at[0] == 0x48 && f.at[kLen - 1] == 0x90);
        }
        ++slot;
    }
}

void PutAndTakeBack() {
    int slot = 0;
    for (const size_t place : kPlaces) {
        Func f(slot++, place, Two());
        CHECK(As(f.at)() == 1);
        CHECK(gw::Swap(f.at, kWas, f.now, kLen, false));
        CHECK(f.is(f.now) && As(f.at)() == 2);
        CHECK(gw::Swap(f.at, f.now, kWas, kLen, true));
        CHECK(f.is(kWas) && As(f.at)() == 1);
    }
}

// Another thread runs the function in a loop while `change` puts the other bytes in and takes them out again.
// -> how often both went through in at most a second.
template <class F> int UnderLoad(const Func& f, uint64_t other, F change) {
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> runs{0}, bad{0};
    std::thread runner([&] {
        const Fn fn = As(f.at);
        while (!stop) {
            const uint64_t r = fn();
            bad += r != 1 && r != other;
            ++runs;
        }
    });
    while (!runs) {
    }
    int changes = 0;
    bool fine = true;
    const ULONGLONG end = GetTickCount64() + 1000;
    while (fine && changes < 100000 && GetTickCount64() < end) {
        fine = change();
        ++changes;
    }
    stop = true;
    runner.join();
    CHECK(fine && bad == 0 && runs > 100);
    CHECK(f.is(kWas) && As(f.at)() == 1);
    return changes;
}

void ACallUnderARunningThread() { // as our patches: the call goes in, and comes out while the thread may be in it
    int slot = 0;
    for (const size_t place : kPlaces) {
        const Func f(slot++, place, Two());
        const int changes = UnderLoad(f, 2, [&] {
            return gw::Swap(f.at, kWas, f.now, kLen, false) && gw::Swap(f.at, f.now, kWas, kLen, true);
        });
        CHECK(changes >= 3); // a held write takes some tens of milliseconds on a full PC
    }
}

void LockedWritesUnderARunningThread() { // one instruction for another, many times
    const uint8_t three[kLen] = {0x48, 0xC7, 0xC0, 0x03, 0x00, 0x00, 0x00}; // mov rax, 3
    int slot = 0;
    for (const size_t place : {kPlaces[0], kPlaces[1]}) { // 8 and 16 bytes
        const Func f(slot++, place, Two());
        const int changes = UnderLoad(f, 3, [&] {
            return gw::Swap(f.at, kWas, three, kLen, false) && gw::Swap(f.at, three, kWas, kLen, false);
        });
        CHECK(changes > 1000);
    }
}

void ComesBack() { // a thread is in our call while it is taken out again: it returns into the middle of the range
    Func f(0, 6, Waits());
    CHECK(gw::Swap(f.at, kWas, f.now, kLen, false));
    std::atomic<uint64_t> got{0};
    std::thread runner([&] { got = As(f.at)(); });
    while (!*g_entered) {
        Sleep(0);
    }
    // it stays: nothing is written
    CHECK(!gw::Swap(f.at, f.now, kWas, kLen, true));
    CHECK(f.is(f.now));
    // it leaves a moment later: the write waits for that
    std::thread release([] {
        Sleep(30);
        *g_go = 1;
    });
    CHECK(gw::Swap(f.at, f.now, kWas, kLen, true));
    CHECK(f.is(kWas));
    release.join();
    runner.join();
    CHECK(got == 2);
}

void StandsBetween() { // a thread stands between two of the instructions that are replaced
    uint8_t* at = g_page + 128;
    const uint8_t was[kLen] = {0x90, 0xEB, 0xFE, 0x90, 0x90, 0x90, 0x90}; // nop; jmp to itself; nops
    const uint8_t now[kLen] = {0x0F, 0x1F, 0x80, 0x00, 0x00, 0x00, 0x00}; // one long no-op
    memcpy(at, was, kLen);
    at[kLen] = 0xC3;
    FlushInstructionCache(GetCurrentProcess(), at, kLen + 1);
    std::thread runner([&] { reinterpret_cast<void (*)()>(at)(); });
    bool there = false; // on a full PC it takes a while until the thread stands on the jump
    for (const ULONGLONG end = GetTickCount64() + 20000; !there && GetTickCount64() < end;) {
        Sleep(1);
        const HANDLE h = static_cast<HANDLE>(runner.native_handle());
        CONTEXT c{};
        c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(h) != static_cast<DWORD>(-1)) {
            there = GetThreadContext(h, &c) && c.Rip == reinterpret_cast<uintptr_t>(at + 1);
            ResumeThread(h);
        }
    }
    CHECK(there);
    CHECK(!gw::Swap(at, was, now, kLen, true));
    CHECK(memcmp(at, was, kLen) == 0);
    InterlockedExchange16(reinterpret_cast<volatile SHORT*>(at + 1), static_cast<SHORT>(0x9090)); // let it go on
    FlushInstructionCache(GetCurrentProcess(), at, kLen);
    runner.join();
}

} // namespace

int main() {
    quiet::Crashes();
    setvbuf(stdout, nullptr, _IONBF, 0);
    g_page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_page) {
        return 2;
    }
    g_entered = g_page + 3072;
    g_go = g_page + 3073;
    const struct {
        const char* name;
        void (*run)();
    } tests[] = {{"other bytes", WrongBytes},
                 {"put and take back", PutAndTakeBack},
                 {"a call under a running thread", ACallUnderARunningThread},
                 {"locked writes under a running thread", LockedWritesUnderARunningThread},
                 {"a thread comes back", ComesBack},
                 {"a thread stands between", StandsBetween}};
    for (const auto& t : tests) {
        const int before = g_failed;
        std::printf("- %s\n", t.name);
        t.run();
        if (g_failed != before) {
            std::printf("FAIL %s\n", t.name);
        }
    }
    std::printf("gw_patch: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
