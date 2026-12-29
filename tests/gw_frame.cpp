// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The loader's picture hook (kit_spawner.cpp) looks at the site for Groundwork in each picture, also when nothing is drawn: else a machine
// that was kept over a standstill of the game would be forgotten. Built with the loader's own objects; only gw::Watch is this file's.
#include "../src/groundwork.h"
namespace gw { void WatchSeen(std::uintptr_t site); }
#define Watch WatchSeen
#include "../src/kit_spawner.cpp"
#undef Watch
#include "own_profile.h"

static std::vector<std::uintptr_t> g_seen;
void gw::WatchSeen(std::uintptr_t site) { g_seen.push_back(site); }

// A made-up program with one call, `site` -> `fn`, that the loader sent to a wrapper of its own (the camera event): two mods hook the
// same call, one in front of the other, and the call still runs both, the wrapper and the function. Other changes of the loader stay its own.
static std::string g_order;
static std::uint8_t* g_program;
static int (*g_origA)(int), (*g_origB)(int);
static int Function(int n) { g_order += 'f'; return n + 1; }
static int Wrapper(int n) { g_order += 'e'; return ((int (*)(int))(g_program + 0x1100))(n); }
static int ModA(int n) { g_order += 'a'; return g_origA(n) * 2; }
static int ModB(int n) { g_order += 'b'; return g_origB(n) * 3; }
static void Quiet(const char*, ...) {}
static bool SharedHook() {
    auto p = g_program = (std::uint8_t*)VirtualAlloc(nullptr, 0x3000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!p) return false;
    auto dos = (IMAGE_DOS_HEADER*)p; dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 0x80;
    auto nt = (IMAGE_NT_HEADERS*)(p + 0x80); nt->Signature = IMAGE_NT_SIGNATURE; nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader; nt->OptionalHeader.SizeOfImage = 0x3000;
    auto code = IMAGE_FIRST_SECTION(nt); code->VirtualAddress = 0x1000; code->Misc.VirtualSize = 0x1000; code->Characteristics = IMAGE_SCN_MEM_EXECUTE;
    auto jump = [&](std::uint32_t at, void* to) { p[at] = 0xFF; p[at + 1] = 0x25; memset(p + at + 2, 0, 4); memcpy(p + at + 6, &to, 8); };
    auto call = [&](std::uint32_t at, std::uint32_t to) { const std::int32_t rel = (std::int32_t)(to - (at + 5)); p[at] = 0xE8; memcpy(p + at + 1, &rel, 4); };
    jump(0x1100, (void*)&Function); jump(0x1200, (void*)&Wrapper);
    const std::uint32_t site = 0x1004;                     // sub rsp, 28h; call; add rsp, 28h; ret
    memcpy(p + 0x1000, "\x48\x83\xEC\x28", 4); call(site, 0x1200); memcpy(p + site + 5, "\x48\x83\xC4\x28\xC3", 5);
    call(0x1300, 0x1100);
    ml::Init(p, Quiet);
    ml::LoaderWrote(p + site, 5); ml::LoaderHooked(p + site, p + 0x1100, p + 0x1200);
    ml::LoaderWrote(p + 0x1300, 5);
    void* none = nullptr;
    const bool wrong = ml::HookCall("A", site, 0x1110, (void*)&ModA, (void**)&g_origA);
    const bool a = ml::HookCall("A", site, 0x1100, (void*)&ModA, (void**)&g_origA);
    const bool b = ml::HookCall("B", site, 0x1100, (void*)&ModB, (void**)&g_origB);
    const bool other = ml::HookCall("A", 0x1300, 0x1100, (void*)&ModA, &none);
    if (wrong || !a || !b || other) return false;
    const int got = ((int (*)(int))(p + 0x1000))(5);
    return got == 36 && g_order == "baef";
}

int main(int argc, char** argv) {
    own_profile::Require(argc == 2 ? argv[1] : "");        // the whole loader is linked to this
    static std::uint8_t image[64]{};                      // a game without an ImGui context: nothing can be drawn
    kit::spawner::g_ib = image;
    kit::spawner::g_on = true;
    KitSpawnerFrame(0x1230);
    KitSpawnerFrame(0);                                   // no site: the machines of the last one are gone
    const bool good = g_seen == std::vector<std::uintptr_t>{ 0x1230, 0 };
    printf(good ? "PASS groundwork frame: each picture looks at the site\n" : "FAIL groundwork frame: %d looks\n", (int)g_seen.size());
    const bool shared = SharedHook();
    printf(shared ? "PASS a mod hooks the call of the loader's own event\n" : "FAIL a mod hooks the call of the loader's own event: %s\n", g_order.c_str());
    return !(good && shared);
}
