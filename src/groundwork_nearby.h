// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Game side of "nearby". Keep this optional read independent of the panel and grade readers.
#pragma once
#include "groundwork.h"
#include "groundwork_wheels.h"
#include "ml_api.h"
#include "numbers.h"
#include <windows.h>
#include <climits>

namespace gw::nearby {
struct View {
    std::uintptr_t site;
    std::uint32_t slots;
    GwThing driving;
};
// Shared tracking from groundwork_game.cpp. None of these are public SDK handles to memory.
View Current();
GwThing AtSlot(std::uint32_t slot);
std::uintptr_t Machine(GwThing t);
inline wheels::Layout layout{};
inline bool faulted = false;

inline const char* Missing() {
    std::uint32_t places{}, count{}, end{}, read{}, packed{}, xyz{};
    if (!numbers::Get("machine.wheel_place_read", read)) return "machine.wheel_place_read";
    if (!numbers::Get("machine.wheel_places.xyz_read", packed) || packed != read) return "machine.wheel_places.xyz_read";
    if (!numbers::Get("machine.wheel_places.xyz", xyz) || xyz != offsetof(wheels::Pose, xyz)) return "machine.wheel_places.xyz";
    if (!numbers::Get("machine.wheel_places", places)) return "machine.wheel_places";
    numbers::Get("machine.wheel_places.count", count);
    numbers::Get("machine.wheel_places.end", end);
    layout = wheels::Resolve(places, count, end);
    if (layout.form == wheels::Form::unknown) return "machine.wheel_places.count or machine.wheel_places.end";
    return nullptr;
}

template <typename F> GwAnswer Ask(F read) {
    if (faulted) return GW_UNKNOWN;
    __try {
        const View view = Current();
        return view.site ? read(view) : GW_UNKNOWN;
    } __except (Ours(GetExceptionCode())) { faulted = true; }
    Say("Groundwork: nearby machines unavailable after an unexpected read");
    return GW_UNKNOWN;
}
inline GwAnswer Now(GwNearbyNow* out) {
    if (!out) return GW_UNKNOWN;
    *out = {};
    return Ask([=](View v) -> GwAnswer {
        if (!v.driving.number) return GW_NO;
        const auto* api = ModLoaderApi(1);
        double p[3]{};
        if (!api || !api->PlayerPos || !api->MachineName || !api->PlayerPos(v.site, p) ||
            !std::isfinite(p[0]) || !std::isfinite(p[2])) return GW_UNKNOWN;
        *out = {v.driving, {p[0], p[2]}, v.slots};
        return GW_YES;
    });
}
inline GwAnswer Other(GwThing driving, std::uint32_t slot, GwThing* out) {
    if (!out) return GW_UNKNOWN;
    *out = {};
    return Ask([=](View v) -> GwAnswer {
        if (!driving.number || v.driving.number != driving.number || v.driving.life != driving.life) return GW_UNKNOWN;
        if (slot >= v.slots || slot + 1 == driving.number) return GW_NO;
        const GwThing other = AtSlot(slot);
        if (!other.number || Machine(other) == Machine(driving)) return GW_NO;
        *out = other;
        return GW_YES;
    });
}
inline GwAnswer Wheel(GwThing machine, std::uint32_t index, GwWheelPosition* out) {
    if (!out) return GW_UNKNOWN;
    *out = {};
    return Ask([=](View) { return wheels::Read(Machine(machine), layout, index, *out); });
}
inline GwAnswer Name(GwThing machine, char* text, std::uint32_t room) {
    if (!text || !room) return GW_UNKNOWN;
    *text = 0;
    return Ask([=](View) -> GwAnswer {
        const auto m = Machine(machine);
        const auto* api = ModLoaderApi(1);
        if (!m || !api || !api->MachineName || room > INT_MAX) return GW_UNKNOWN;
        const int n = api->MachineName(m, text, static_cast<int>(room));
        if (n > 0 && static_cast<std::uint32_t>(n) < room) return GW_YES;
        *text = 0;
        return GW_NO; // one unnamed machine does not invalidate the other observations
    });
}
inline constexpr GwNearby kArea{Now, Other, Wheel, Name};
}
