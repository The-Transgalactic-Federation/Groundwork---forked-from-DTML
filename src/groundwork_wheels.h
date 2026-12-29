// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The machine's wheel positions. The contact flags and the physics wheels have their own lists.
#pragma once
#include "../sdk/groundwork.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gw::wheels {
enum class Form { unknown, counted, ended };
struct Layout {
    std::uint32_t places{};
    Form form{};
};
struct List {
    std::uintptr_t first;
    std::uint64_t bound;
};

// machine.wheel_places.xyz_read: the game steps 24 floats per record and loads four doubles at the
// end (e.g. 10B050C..10B051C and 10B0D6E). Only XYZ have known meanings. Require the displacement
// of the packed load to agree with this layout before indexing anything.
struct Pose {
    std::array<std::byte, 0x40> before;
    GwWheelPosition xyz;
    std::array<std::byte, sizeof(double)> last;
};
static_assert(sizeof(Pose) == offsetof(Pose, xyz) + 4 * sizeof(double));
constexpr std::uint64_t kMostWheels = 256; // more is taken for damage

// The named bound has to describe this particular list. Never infer its form from its value.
constexpr Layout Resolve(std::uint32_t places, std::uint32_t count, std::uint32_t end) {
    if (!places || !!count == !!end || (count ? count : end) != places + offsetof(List, bound)) return {};
    return {places, count ? Form::counted : Form::ended};
}

// Inside the game-side read guard. Only copy the requested position, after validating the whole extent.
inline GwAnswer Read(std::uintptr_t machine, Layout layout, std::uint32_t index, GwWheelPosition& out) {
    out = {};
    if (!machine || layout.form == Form::unknown || machine > UINTPTR_MAX - layout.places - sizeof(List))
        return GW_UNKNOWN;
    List list{};
    std::memcpy(&list, reinterpret_cast<const void*>(machine + layout.places), sizeof list);
    auto n = list.bound;
    if (layout.form == Form::ended) {
        if (n < list.first || (n - list.first) % sizeof(Pose)) return GW_UNKNOWN;
        n = (n - list.first) / sizeof(Pose);
    }
    if (!n) return GW_NO;
    if (!list.first || list.first % alignof(Pose) || n > kMostWheels || list.first > UINTPTR_MAX - n * sizeof(Pose))
        return GW_UNKNOWN;
    if (index >= n) return GW_NO;
    GwWheelPosition xyz{};
    const auto at = list.first + index * sizeof(Pose) + offsetof(Pose, xyz);
    std::memcpy(&xyz, reinterpret_cast<const void*>(at), sizeof xyz);
    if (!std::isfinite(xyz.x) || !std::isfinite(xyz.y) || !std::isfinite(xyz.z)) return GW_UNKNOWN;
    out = xyz;
    return GW_YES;
}
}
