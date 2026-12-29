// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The five size checks use the same rule and the same translated refusal.
// The map policy belongs to each mod. The loader only combines their answers.
#include "groundwork.h"
#include "ml_api.h"
#include "numbers.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace gw {
namespace world {

constexpr int kStock = 4096; // side in cells used by the stock size message
enum Site { Grow, Menu, Drive, Play, Load, Count };
constexpr const char* sites[] = { "world.rule_call.grow", "world.rule_call.menu", "world.rule_call.drive",
                                  "world.rule_call.play", "world.rule_call.load" };
static_assert(std::size(sites) == Count);

using Rule = void* (*)(void*, const int*, float);
struct Group {
    std::uint32_t calls[Count]{};
    Rule original[Count]{};
    bool complete = false;
    bool stopped = false;
};
Group group;

// A listener must never see another mod's answer or changes to the question.
// Fire collects only when the listener returned normally.
struct Vote {
    GwWorldSize question, reply{};
    GwAnswer answer = GW_UNKNOWN;
    int least = INT_MAX;

    static void* Prepare(void* context) {
        auto& self = *static_cast<Vote*>(context);
        self.reply = self.question;
        return &self.reply;
    }
    static void Collect(void* context) {
        auto& self = *static_cast<Vote*>(context);
        if (self.reply.allow == GW_NO) {
            const int limit = self.reply.limit;
            // Maps through kStock are never offered to mods. A low budget cannot lower that floor.
            const bool usable = limit > kStock && (self.question.nx > limit || self.question.nz > limit);
            self.least = std::min(self.least, usable ? limit : kStock);
            self.answer = GW_NO;
        } else if (self.reply.allow == GW_YES && self.answer == GW_UNKNOWN) {
            self.answer = GW_YES;
        }
    }
};

// The rule prints dimensions times cell and the stock side times cell.
// Preserve the dimensions in metres as the refusal limit changes. Do not round a
// rejected rectangle down to a size the rule would accept.
static int ScaleSide(int side, int limit) {
    const auto scaled = (static_cast<std::int64_t>(side) * kStock + limit / 2) / limit;
    return static_cast<int>(std::clamp<std::int64_t>(scaled, side > limit ? kStock + 1 : 0, INT_MAX));
}

} // namespace world

// The size and cell the game's rule should see. False keeps every original argument.
bool WorldSize(int nx, int nz, float cell, bool grow, bool loading, int& x, int& z, float& metres) {
    using namespace world;
    if (!Open() || !group.complete || nx <= 0 || nz <= 0 || (nx <= kStock && nz <= kStock) ||
        !std::isfinite(cell) || cell <= 0 || !Listened(kWorldSize)) return false;
    Vote votes{ { nx, nz, cell, grow, loading, GW_UNKNOWN, 0 } };
    const Replies replies{ &votes, &Vote::Prepare, &Vote::Collect };
    Fire(kWorldSize, nullptr, nullptr, nullptr, &replies);
    if (votes.answer == GW_UNKNOWN || (votes.answer == GW_NO && votes.least == kStock)) return false;
    if (votes.answer == GW_YES) {
        x = z = 32; // one block, so the game writes its own empty string
        metres = cell;
    } else {
        x = ScaleSide(nx, votes.least);
        z = ScaleSide(nz, votes.least);
        metres = cell * static_cast<float>(votes.least) / static_cast<float>(kStock);
        if (!std::isfinite(metres) || metres <= 0) return false;
    }
    return true;
}

namespace world {
template <Site S> void* SizeRule(void* out, const int* rect, float cell) {
    const Rule original = group.original[S];
    int changed[] = { rect[0], rect[1], rect[2], rect[3] };
    float metres = cell;
    if (WorldSize(rect[2], rect[3], cell, S == Grow, S == Load, changed[2], changed[3], metres))
        return original(out, changed, metres);
    return original(out, rect, cell);
}
constexpr Rule checks[] = { &SizeRule<Grow>, &SizeRule<Menu>, &SizeRule<Drive>, &SizeRule<Play>, &SizeRule<Load> };
static_assert(std::size(checks) == Count);

static const char* MissingPlace(const char* name) {
    static char why[160];
    std::snprintf(why, sizeof why, "the list for this build of the game has no %s", name);
    return why;
}
} // namespace world

const char* OpenWorldSize(void* owner) {
    using namespace world;
    if (group.stopped) return "a call of world.size_rule could not be registered";
    std::uint32_t target = 0;
    if (!numbers::Get("world.size_rule", target)) return MissingPlace("world.size_rule");
    for (int i = 0; i < Count; ++i) {
        if (!numbers::Get(sites[i], group.calls[i])) return MissingPlace(sites[i]);
        if (ml::HookedBy(owner, group.calls[i])) return "it already owns a world size check";
        for (int j = 0; j < i; ++j)
            if (group.calls[i] == group.calls[j]) return "two world size checks have the same place";
    }
    if (group.complete) return nullptr;
    for (auto call : group.calls)
        if (!ml::CallGoes(call, target)) return "a call of world.size_rule is not what the list says";
    // A provider can refuse a registration even after preflight. Existing calls
    // then forward their untouched arguments forever. Never register one twice.
    for (int i = 0; i < Count; ++i) {
        if (!ml::HookCall("Groundwork", group.calls[i], target, (void*)checks[i], (void**)&group.original[i]) ||
            !group.original[i]) {
            group.stopped = true;
            return "a call of world.size_rule could not be registered";
        }
    }
    group.complete = true;
    return nullptr;
}

bool WorldSizeHooks(std::uint32_t site) {
    if (world::group.complete)
        for (auto call : world::group.calls) if (call == site) return true;
    return false;
}
} // namespace gw
