// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A mod's stack can end while the loader looks for the player (MLApi.PlayerPos, "nearby"): kit::bring::Where passes that fault on when
// gw::Ours says that it is the mod's, and keeps every other one. The site is made up, and the fault is raised by the machine's own function.
#pragma warning(push, 3)                                  // as build.bat compiles it
#include "../src/kit_bring.cpp"
#pragma warning(pop)

#include "quiet.h"

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (false)
bool g_called = true;                                     // a mod is being called
DWORD g_raise = 0;                                        // what the machine's function ends with; 0: it answers
void* Middle(double* out, std::uintptr_t) {
    if (g_raise) RaiseException(g_raise, 0, 0, nullptr);
    out[0] = 5, out[1] = 1, out[2] = 7;
    return out;
}
DWORD Look(std::uintptr_t site, bool& found) {            // the fault that came through; 0: none
    double x = 0, z = 0;
    std::uintptr_t driven = 0;
    __try { found = kit::bring::Where(site, x, z, driven) && x == 5 && z == 7 && driven; return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return GetExceptionCode(); }
}
}
namespace gw { int Ours(unsigned long code) { return code == EXCEPTION_STACK_OVERFLOW && g_called ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER; } }
namespace ml { int PosSlot() { return 1; } }

int main() {
    quiet::Crashes();
    std::uint64_t site[16]{}, machine[4]{}, walkers[2]{};
    void* const table[2]{nullptr, reinterpret_cast<void*>(&Middle)};
    machine[0] = reinterpret_cast<std::uint64_t>(table);
    std::uint64_t list[1]{reinterpret_cast<std::uint64_t>(machine)};
    kbr::Build& b = kbr::g_list;
    b.mach = 8, b.counted = true, b.avatars = 0x20, b.cur = 0, b.fin = 8, b.seat = 0x28;
    site[1] = reinterpret_cast<std::uint64_t>(list), site[2] = 1, site[4] = reinterpret_cast<std::uint64_t>(walkers);
    kbr::Rot = [](float* q, std::uintptr_t) { q[0] = q[1] = q[2] = 0, q[3] = 1; return q; };
    kbr::g_ok = true;
    const auto at = reinterpret_cast<std::uintptr_t>(site);
    bool found = false;
    CHECK(Look(at, found) == 0 && found);
    g_raise = EXCEPTION_ACCESS_VIOLATION;
    CHECK(Look(at, found) == 0 && !found);
    g_raise = EXCEPTION_STACK_OVERFLOW;
    CHECK(Look(at, found) == EXCEPTION_STACK_OVERFLOW);
    g_called = false;                                     // the loader's own call: nobody else would catch it
    CHECK(Look(at, found) == 0 && !found);
    std::printf("where the player is, and a stack that ends in there: %d failures\n", failures);
    return failures != 0;
}
