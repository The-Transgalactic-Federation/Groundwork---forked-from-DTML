// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Synthetic machine, no game. The word after the pointer can describe two different layouts.
#include "quiet.h"
#include "../src/groundwork_wheels.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (false)

struct Machine {
    uintptr_t unrelated, places, bound;
};
struct Pose {
    std::array<unsigned char, 0x40> prefix;
    double x, y, z, unused;
};
static_assert(sizeof(Pose) == 0x60);
static_assert(sizeof(gw::wheels::Pose) == sizeof(Pose));
static_assert(offsetof(gw::wheels::Pose, xyz) == offsetof(Pose, x));

void Test(bool counted) {
    using namespace gw::wheels;
    Pose poses[] = {{{}, 2, 4, 6, 8}, {{}, 3, 5, 7, 9}};
    const auto base = reinterpret_cast<uintptr_t>(poses);
    Machine machine{0, base, counted ? 2 : base + sizeof poses};
    const auto address = reinterpret_cast<uintptr_t>(&machine);
    constexpr auto places = offsetof(Machine, places), bound = offsetof(Machine, bound);
    const Layout layout = Resolve(places, counted ? bound : 0, counted ? 0 : bound);
    GwWheelPosition p{};
    CHECK(Read(address, layout, 0, p) == GW_YES && p.x == 2 && p.y == 4 && p.z == 6);
    CHECK(Read(address, layout, 1, p) == GW_YES && p.x == 3 && p.y == 5 && p.z == 7);
    poses[1].y = 81;
    CHECK(p.y == 5); // a copy
    CHECK(Read(address, layout, 2, p) == GW_NO && p.x == 0 && p.y == 0 && p.z == 0);
    CHECK(Read(address, layout, UINT32_MAX, p) == GW_NO);
    CHECK(Read(0, layout, 0, p) == GW_UNKNOWN);
    for (auto unknown : {Resolve(0, bound, 0), Resolve(places, 0, 0), Resolve(places, bound, bound),
                         Resolve(places, bound + 1, 0), Resolve(places, 0, bound - 1)})
        CHECK(Read(address, unknown, 0, p) == GW_UNKNOWN);
    poses[0].x = std::numeric_limits<double>::quiet_NaN();
    CHECK(Read(address, layout, 0, p) == GW_UNKNOWN && p.x == 0);
    poses[0].x = 2;
    machine.bound = counted ? 0 : base;
    CHECK(Read(address, layout, 0, p) == GW_NO);
    machine.bound = counted ? base + sizeof poses : base + sizeof poses - 1;
    CHECK(Read(address, layout, 0, p) == GW_UNKNOWN);
    machine.bound = counted ? UINT64_MAX : base - sizeof(Pose);
    CHECK(Read(address, layout, 0, p) == GW_UNKNOWN);
    machine.bound = counted ? 257 : base + 257 * sizeof(Pose);
    CHECK(Read(address, layout, 0, p) == GW_UNKNOWN);
    machine.places = 0;
    machine.bound = counted ? 1 : sizeof(Pose);
    CHECK(Read(address, layout, 0, p) == GW_UNKNOWN);
    machine.bound = 0;
    CHECK(Read(address, layout, 0, p) == GW_NO);
    machine.places = UINTPTR_MAX - 7;
    machine.bound = counted ? 1 : 0;
    CHECK(Read(address, layout, 0, p) == GW_UNKNOWN);
}
}

int main() {
    quiet::Crashes();
    Test(true);
    Test(false);
    std::printf("Groundwork wheel positions: count and end, XYZ, bounds, damaged and missing lists: %d failures\n", failures);
    return failures != 0;
}
