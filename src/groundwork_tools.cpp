// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Groundwork's side that touches the game, second file: machines and their controls, the tool on the S70 coupler, who decides, values
// and functions by name, the stand-in excavator with its 9 list loads, and the question "tool.fits" at its 5 points.
//
// A stand-in is a private zeroed block of ours; it owns nothing. The game sees it only while one of its hammer functions runs
// (Begin ... End), and each Begin first drops every block that no longer fits. Fixed pool, no memory taken.
#include "groundwork.h"
#include "groundwork_patch.h"
#include "ml_api.h"
#include "numbers.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace gw { struct List { const std::uintptr_t* items; std::uint64_t count; }; }   // as the game's
extern "C" {                                              // groundwork_stubs.asm
extern const void* const gwListStubs[16][16];             // [register that takes the list][register that holds the site], or null
extern const void* const gwInListStubs[16];               // [register that holds the site], or null
void gwPinStub(); void gwTakeStub(); void gwNearStub(); void gwWhyStub(); void gwKindStub();
const gw::List* gwView = nullptr;                         // the list a running hammer function shall see; 0: the game's own
std::uint32_t gwExcavators = 0, gwHammer = 0;
gw::List gwOne = {};                                      // the list of one stand-in
}

namespace gw {
namespace {
using in::g_site, in::g_faulted;
template <class T> T At(std::uintptr_t base, std::uint32_t offset) { T v; memcpy(&v, (const void*)(base + offset), sizeof v); return v; }
template <class T> void Put(std::uintptr_t base, std::uint32_t offset, T v) { memcpy((void*)(base + offset), &v, sizeof v); }
constexpr std::uint32_t kPointer = sizeof(std::uintptr_t);   // the game's lists: a pointer to the first, their number behind it
std::uintptr_t Image() { return (std::uintptr_t)ModLoaderApi(1)->game; }

struct Fields {
    std::uint32_t physics, replay, excavators, noToggle;
    std::uint32_t machineDef, coupler, values, remote, couplerMachine;
    std::uint32_t hasCoupler, controls, controlSize, controlValue, itemDef;
    std::uint32_t toolSlot, toolDef, hammer;
    std::uint32_t excPinned;
    std::uint32_t find, blow, settings, translate;        // functions
} f{};
struct Want { const char* name; std::uint32_t* to; };
template <std::size_t N> const char* Missing(const Want (&wants)[N]) {
    for (const Want& w : wants) if (!numbers::Get(w.name, *w.to)) return w.name;
    return nullptr;
}
const char* MissingWho() {
    static const Want w[] = { { "site.replay", &f.replay }, { "machine.remote", &f.remote }, { "mods.machine_find", &f.find } };
    if (const char* m = in::MissingMachine()) return m;
    return Missing(w);
}
const char* MissingControls() {
    static const Want w[] = { { "machine.def", &f.machineDef }, { "machine.values", &f.values }, { "def.has_coupler", &f.hasCoupler },
                              { "def.control_rows", &f.controls }, { "def.control_size", &f.controlSize }, { "def.control_value", &f.controlValue } };
    if (const char* m = MissingWho()) return m;
    return Missing(w);
}
const char* MissingTool() {
    static const Want w[] = { { "machine.coupler", &f.coupler }, { "tool.slot", &f.toolSlot }, { "tool.def", &f.toolDef }, { "def.hammer", &f.hammer } };
    if (const char* m = MissingControls()) return m;
    return Missing(w);
}

void Clear();                                             // no stand-in is left
// One guard round everything in here that reads the game.
template <class F> bool Guarded(F what) {
    if (g_faulted) return false;
    __try { what(); return true; } __except (Ours(GetExceptionCode())) {}
    in::Faulted();
    Clear();
    return false;
}
template <class F> GwAnswer Asked(F what) { GwAnswer a = GW_UNKNOWN; return Guarded([&] { a = what(); }) ? a : GW_UNKNOWN; }

// ---- here
bool Decides(std::uintptr_t site) {
    int player = 0;
    return !At<std::uint8_t>(site, f.replay) && (!ModLoaderApi(1)->Session(&player) || player == 0);
}
bool MayChange(std::uintptr_t site, std::uintptr_t machine) { return Decides(site) && !At<std::uint8_t>(machine, f.remote); }
std::uintptr_t ModMachine(std::uintptr_t site, std::uintptr_t machine) {   // compares pointers only; 0: gone, or no modded machine
    const auto find = (std::uintptr_t (*)(std::uintptr_t, std::uintptr_t))(Image() + f.find);
    return machine && find(site, machine) == machine ? machine : 0;
}
std::uintptr_t Modded(GwThing t) { return g_site ? ModMachine(g_site, in::MachineOf(t)) : 0; }
constexpr GwHere kHere = {
    []() -> GwAnswer { return Asked([]() -> GwAnswer { return !g_site ? GW_UNKNOWN : Decides(g_site) ? GW_YES : GW_NO; }); },
    [](GwThing t) -> GwAnswer {
        return Asked([=]() -> GwAnswer {
            const std::uintptr_t machine = Modded(t);
            return !machine ? GW_UNKNOWN : MayChange(g_site, machine) ? GW_YES : GW_NO;
        });
    } };

// ---- things other than machines: the kind stands above the number, where a machine has nothing
enum : std::uint32_t { kNumber = 0xFFFFFF, kStandIn = 1u << 24, kTool = 2u << 24, kOn = 3u << 24 };
std::uintptr_t g_onDef = 0;                               // the definition a question is about, while it runs
std::uint32_t g_onLife = 0;
struct OnCoupler { std::uintptr_t pinned; std::uint32_t machineLife, life; };
OnCoupler g_tools[4097];                                  // by the machine's number

// What a coupler points to is not the tool but an interface inside it; one of its methods answers the tool. A tool of another mod: 0.
std::uintptr_t ToolBehind(std::uintptr_t pinned) {
    return pinned ? At<std::uintptr_t (*)(std::uintptr_t)>(At<std::uintptr_t>(pinned, 0), f.toolSlot)(pinned) : 0;
}
std::uintptr_t PinnedOn(std::uintptr_t machine) {         // of a modded machine
    const std::uintptr_t def = At<std::uintptr_t>(machine, f.machineDef);
    return def && At<std::uint8_t>(def, f.hasCoupler) ? At<std::uintptr_t>(machine, f.coupler) : 0;
}
GwThing ToolThing(GwThing machine, std::uintptr_t pinned) {
    if (!machine.number || machine.number >= std::size(g_tools) || !ToolBehind(pinned)) return {};
    OnCoupler& c = g_tools[machine.number];
    if (c.pinned != pinned || c.machineLife != machine.life) c = { pinned, machine.life, c.life + 1 };
    return { kTool | machine.number, c.life };
}
std::uintptr_t ToolOf(GwThing t) {
    const std::uint32_t i = t.number & kNumber;
    if ((t.number & ~kNumber) != kTool || i >= std::size(g_tools) || g_tools[i].life != t.life) return 0;
    const std::uintptr_t machine = Modded({ i, g_tools[i].machineLife });
    return machine && PinnedOn(machine) == g_tools[i].pinned ? ToolBehind(g_tools[i].pinned) : 0;
}
std::uintptr_t DefinitionOf(GwThing t) {
    if (t.number == kOn) return t.life == g_onLife ? g_onDef : 0;
    const std::uintptr_t machine = Modded(t);
    return machine ? At<std::uintptr_t>(machine, f.machineDef) : 0;
}

// ---- machines
constexpr GwMachines kMachines = {
    [](GwThing* t) -> GwAnswer {
        if (!t) return GW_UNKNOWN;
        GwThing next = *t;
        const GwAnswer a = Asked([&]() -> GwAnswer { if (!g_site) return GW_UNKNOWN; next = in::NextMachine(next); return next.number ? GW_YES : GW_NO; });
        if (a != GW_UNKNOWN) *t = next;
        return a;
    },
    [](GwThing on, const char* name, float* value) -> GwAnswer {
        if (value) *value = 0;
        if (!name) return GW_UNKNOWN;
        const in::Text<256> wanted(name);
        return Asked([&]() -> GwAnswer {
            const std::uintptr_t def = DefinitionOf(on);
            if (!def) return GW_UNKNOWN;
            const std::uintptr_t rows = At<std::uintptr_t>(def, f.controls);
            const std::uint64_t n = rows ? At<std::uint64_t>(def, f.controls + kPointer) : 0;
            for (std::uint64_t i = 0; i < n; i++) {
                const std::uintptr_t row = rows + i * f.controlSize, text = At<std::uintptr_t>(row, 0);   // it begins with its name
                const std::uint64_t length = At<std::uint64_t>(row, kPointer);
                if (!text || !wanted.whole || length != wanted.length || memcmp((const void*)text, wanted.t, length)) continue;
                const std::int32_t number = At<std::int32_t>(row, f.controlValue);
                if (number < 0) return GW_UNKNOWN;
                if (!value) return GW_YES;
                const std::uintptr_t machine = Modded(on), values = machine ? At<std::uintptr_t>(machine, f.values) : 0;
                if (!values || (std::uint64_t)number >= At<std::uint64_t>(machine, f.values + kPointer)) return GW_UNKNOWN;
                *value = At<float>(values, (std::uint32_t)number * sizeof(float));
                return GW_YES;
            }
            return GW_NO;
        });
    },
    [](GwThing t, GwThing* tool) -> GwAnswer {
        if (!tool) return GW_UNKNOWN;
        *tool = {};
        return Asked([=]() -> GwAnswer {
            if (!g_site || !in::MachineOf(t)) return GW_UNKNOWN;
            const std::uintptr_t machine = Modded(t);
            if (machine) *tool = ToolThing(t, PinnedOn(machine));
            return tool->number ? GW_YES : GW_NO;
        });
    } };

// ---- the stand-ins
constexpr std::size_t kBlocks = 32;                       // machines that can hammer at the same time
constexpr std::size_t kRoom = 0x2000;                     // for one excavator; MissingStandIn looks that each field lies in it
constexpr std::size_t kMostExcavators = 992;              // more on the site: the game's own list, no stand-in is shown
alignas(64) std::uint8_t g_room[kBlocks][kRoom];
struct Block { std::uintptr_t machine, table, pinned; int owner; std::uint32_t life; } g_blocks[kBlocks];
std::size_t g_used = 0;
std::uintptr_t g_stepSite = 0;                            // the site whose step runs, by the first hammer function in it
std::uintptr_t g_items[kMostExcavators + kBlocks];
List g_list{ g_items, 0 };
std::uintptr_t g_one[1];

std::uintptr_t RoomOf(const Block& b) { return (std::uintptr_t)g_room[&b - g_blocks]; }
void Drop(Block& b) { if (b.machine) { b.machine = 0; b.life++; g_used--; gwView = nullptr; } }
void Clear() { for (Block& b : g_blocks) Drop(b); gwView = nullptr; }
Block* Find(std::uintptr_t machine) {
    if (g_used && machine) for (Block& b : g_blocks) if (b.machine == machine) return &b;
    return nullptr;
}
bool Fits(const Block& b) {                               // the site first: only then the machine's memory is there to read
    return Goes(b.owner) && ModMachine(g_stepSite, b.machine) && At<std::uintptr_t>(b.machine, 0) == b.table &&
           MayChange(g_stepSite, b.machine) && PinnedOn(b.machine) == b.pinned;
}
GwThing ThingOf(const Block& b) { return { kStandIn | (std::uint32_t)(&b - g_blocks), b.life }; }
Block* BlockOf(GwThing t) {
    const std::uint32_t i = t.number & kNumber;
    return (t.number & ~kNumber) == kStandIn && i < kBlocks && g_blocks[i].machine && g_blocks[i].life == t.life ? &g_blocks[i] : nullptr;
}
Block* Fitting(std::uintptr_t machine) {
    Block* const b = Find(machine);
    if (!b || Fits(*b)) return b;
    Drop(*b);
    return nullptr;
}
constexpr GwStandIn kStandIns = {
    [](GwThing t, GwThing* out, bool* fresh) -> GwAnswer {
        if (!out || !fresh) return GW_UNKNOWN;
        *out = {}; *fresh = false;
        return Asked([=]() -> GwAnswer {
            const std::uintptr_t machine = Modded(t), pinned = machine ? PinnedOn(machine) : 0;
            if (!pinned || g_site != g_stepSite || !MayChange(g_site, machine) || !Goes(Caller())) return GW_UNKNOWN;
            Block* b = Fitting(machine);
            if (b && b->owner != Caller()) return GW_NO;
            for (std::size_t i = 0; !b && i < kBlocks; i++) {
                if (g_blocks[i].machine) continue;
                b = &g_blocks[i];
                memset(g_room[i], 0, kRoom);
                *b = { machine, At<std::uintptr_t>(machine, 0), pinned, Caller(), b->life + 1 };
                g_used++;
                Put(RoomOf(*b), f.excPinned, pinned);
                *fresh = true;
            }
            if (!b) return GW_NO;
            *out = ThingOf(*b);
            return GW_YES;
        });
    },
    [](GwThing t, GwThing* out) -> GwAnswer {
        if (!out) return GW_UNKNOWN;
        *out = {};
        return Asked([=]() -> GwAnswer {
            if (!g_used) return GW_NO;
            const Block* const b = Fitting(Modded(t));
            if (!b || b->owner != Caller()) return GW_NO;
            *out = ThingOf(*b);
            return GW_YES;
        });
    },
    [](GwThing t) { Block* const b = BlockOf(t); if (b && b->owner == Caller()) Drop(*b); } };

// Drops what no longer fits and builds the list that the hammer function shall see; it does not change until End.
void Begin(std::uintptr_t site) {
    gwView = nullptr;
    if (!g_used) return;
    if (g_faulted) { Clear(); return; }
    if (site != g_stepSite) return;
    std::size_t last = 0;
    for (std::size_t i = 0; i < kBlocks; i++) {
        if (g_blocks[i].machine && !Fits(g_blocks[i])) Drop(g_blocks[i]);
        if (g_blocks[i].machine) last = i + 1;
    }
    const std::uintptr_t own = At<std::uintptr_t>(site, f.excavators);
    const std::uint64_t count = own ? At<std::uint64_t>(own, kPointer) : 0;
    if (!last || !own || count > kMostExcavators) return;
    if (count) memcpy(g_items, (const void*)At<std::uintptr_t>(own, 0), count * sizeof g_items[0]);
    // Each keeps its place behind the excavators, 0 stands for a free one: the game keeps its sounds by place.
    for (std::size_t i = 0; i < last; i++) g_items[count + i] = g_blocks[i].machine ? RoomOf(g_blocks[i]) : 0;
    g_list.count = count + last;
    gwView = &g_list;
}

using SiteFn = void (*)(std::uintptr_t site);
using SoundFn = void (*)(std::uintptr_t audio, std::uintptr_t site, std::uintptr_t c, float d, std::uintptr_t e);
using StepFn = void (*)(std::uintptr_t machine, std::uintptr_t physics, float dt);
constexpr std::size_t kResets = 8;                        // so many calls of world.reset have room
SiteFn g_forces, g_breaking, g_dust, g_resets[kResets];
SoundFn g_sound;
StepFn g_step;

void OnForces(std::uintptr_t site) {                      // the first hammer function in each step of the game
    if (site != g_stepSite) { Clear(); g_stepSite = site; }
    Guarded([=] { Begin(site); });
    g_forces(site);
    gwView = nullptr;
}
template <SiteFn* Next> void OnHammer(std::uintptr_t site) {
    Guarded([=] { Begin(site); });
    (*Next)(site);
    gwView = nullptr;
}
void OnSound(std::uintptr_t audio, std::uintptr_t site, std::uintptr_t c, float d, std::uintptr_t e) {
    Guarded([=] { Begin(site); });
    g_sound(audio, site, c, d, e);
    gwView = nullptr;
}
struct AtSite {                                           // the site of the event that runs
    std::uintptr_t before;
    explicit AtSite(std::uintptr_t site) : before(g_site) { g_site = site; }
    ~AtSite() { g_site = before; }
};
bool ToolStep(std::uintptr_t machine, std::uintptr_t physics, float dt, GwToolStep& s) {
    if (!machine || !g_stepSite || physics - f.physics != g_stepSite) return false;
    const std::uintptr_t pinned = At<std::uintptr_t>(machine, f.coupler);
    if (!pinned) {                                        // nearly always
        if (Block* b = Find(machine)) Drop(*b);
        return false;
    }
    s.machine = in::ThingOf(g_stepSite, machine);
    s.tool = ToolThing(s.machine, pinned);
    s.seconds = dt;
    return s.machine.number != 0;
}
void OnStep(std::uintptr_t machine, std::uintptr_t physics, float dt) {
    g_step(machine, physics, dt);
    if (!Listened(kToolStep)) return;
    GwToolStep s{};
    bool tell = false;
    if (!Guarded([&] { tell = ToolStep(machine, physics, dt, s); }) || !tell) return;
    const AtSite at(g_stepSite);
    Fire(kToolStep, &s, nullptr, nullptr);
}
template <std::size_t I> void OnReset(std::uintptr_t site) {
    Clear();
    Watch(0);                                             // a machine that was kept is unknown in the new world, also at the old address
    Fire(kWorldNew, nullptr, nullptr, nullptr);
    g_resets[I](site);
}

// ---- values and functions by name
enum Whose { kOfMachine, kOfTool, kOfToolDef, kOfStandIn, kOfSite, kOfSettings, kOfGame };
enum Type { kByte, kInt, kFloat, kAny8, kIs2 };           // kAny8: yes when one of 8 bytes is set; kIs2: yes when the byte is 2
struct ValueForm { const char* name; Whose whose; Type type; bool set; };
constexpr ValueForm kValues[] = {
    { "machine.engine", kOfMachine, kIs2, false },        // it runs
    { "machine.engine2", kOfMachine, kByte, false },      // no: the game takes back what a press has switched on
    { "def.hammer", kOfToolDef, kByte, false },           // the tool is a breaker
    { "def.blow_rate", kOfToolDef, kFloat, false },       // blows in a second
    { "tool.blows_seen", kOfTool, kInt, false },
    { "exc.lever", kOfStandIn, kByte, true },
    { "exc.hammering", kOfStandIn, kByte, true },
    { "exc.hold", kOfStandIn, kFloat, true },
    { "exc.toggle_set", kOfStandIn, kByte, true },
    { "exc.toggled", kOfStandIn, kByte, true },
    { "exc.held", kOfStandIn, kByte, true },
    { "exc.blows", kOfStandIn, kInt, true },
    { "exc.contact", kOfStandIn, kAny8, false },
    { "exc.refused", kOfStandIn, kByte, false },
    { "site.no_toggle", kOfSite, kAny8, false },
    { "settings.hammer_toggle", kOfSettings, kByte, false },
    { "breaker.lever_start", kOfGame, kFloat, false },
    { "breaker.lever_hold", kOfGame, kFloat, false },
    { "breaker.lever_back", kOfGame, kFloat, false },
    { "breaker.slowest", kOfGame, kFloat, false },
};
std::uint32_t g_at[std::size(kValues)];

std::uintptr_t OwnerOf(Whose whose, GwThing t) {
    switch (whose) {
    case kOfMachine: return Modded(t);
    case kOfTool: return ToolOf(t);
    case kOfToolDef: { const std::uintptr_t tool = ToolOf(t); return tool ? At<std::uintptr_t>(tool, f.toolDef) : 0; }
    case kOfStandIn: { const Block* const b = BlockOf(t); return b && b->owner == Caller() ? RoomOf(*b) : 0; }
    case kOfSite: return g_site;
    case kOfSettings: return ((std::uintptr_t (*)())(Image() + f.settings))();
    default: return Image();
    }
}
constexpr GwValues kValuesArea = {
    [](GwThing t, GwValue v, double* out) -> GwAnswer {
        if (!out) return GW_UNKNOWN;
        *out = 0;
        if (v < 1 || v > (GwValue)std::size(kValues)) return GW_UNKNOWN;
        return Asked([=]() -> GwAnswer {
            const ValueForm& form = kValues[v - 1];
            const std::uintptr_t owner = OwnerOf(form.whose, t);
            const std::uint32_t at = g_at[v - 1];
            if (!owner) return GW_UNKNOWN;
            *out = form.type == kByte ? At<std::uint8_t>(owner, at) != 0 : form.type == kIs2 ? At<std::uint8_t>(owner, at) == 2
                   : form.type == kInt ? At<std::int32_t>(owner, at) : form.type == kFloat ? At<float>(owner, at)
                   : At<std::uint64_t>(owner, at) != 0;
            return GW_YES;
        });
    },
    [](GwThing t, GwValue v, double to) -> GwAnswer {
        if (v < 1 || v > (GwValue)std::size(kValues)) return GW_UNKNOWN;
        return Asked([=]() -> GwAnswer {
            const ValueForm& form = kValues[v - 1];
            if (!form.set) return GW_NO;
            const std::uintptr_t owner = OwnerOf(form.whose, t);
            const std::uint32_t at = g_at[v - 1];
            if (!owner) return GW_UNKNOWN;
            if (form.type == kFloat) Put(owner, at, (float)to);
            else if (form.type == kInt) Put(owner, at, (std::int32_t)to);
            else Put(owner, at, (std::uint8_t)(to != 0));
            return GW_YES;
        });
    } };
GwAnswer Blow(GwThing t, float seconds) {
    return Asked([=]() -> GwAnswer {
        const Block* const b = BlockOf(t);
        if (!b || b->owner != Caller()) return GW_UNKNOWN;
        ((void (*)(std::uintptr_t, float))(Image() + f.blow))(RoomOf(*b), seconds);
        return GW_YES;
    });
}

// ---- screen
constexpr GwScreen kScreen = {
    [](const char* title, const char* state) {
        if (!title) return;
        const in::Text<48> heading(title);                // as long as the loader's card has room for
        const in::Text<112> line(state ? state : "");
        MLCard c{}; c.title = heading.t; c.state = line.t;
        ModLoaderApi(1)->Card(&c);
    },
    [](const char* text) { if (text) ModLoaderApi(1)->Toast(text); },
    [](const char* english, char* text, std::uint32_t room) -> GwAnswer {
        if (!english || !text || !room) return GW_UNKNOWN;
        text[0] = 0;
        const in::Text<1024> word(english);
        char said[1024];
        std::size_t length = 0;
        const GwAnswer a = Asked([&]() -> GwAnswer {
            const char* const his = ((const char* (*)(const char*))(Image() + f.translate))(word.t);
            const in::Text<sizeof said> copy(his ? his : word.t);
            memcpy(said, copy.t, (length = copy.length) + 1);
            return word.whole && copy.whole && length < room ? GW_YES : GW_NO;
        });
        if (a == GW_YES) memcpy(text, said, length + 1);
        return a;
    } };

// ---- changes in the game's code: `len` bytes become a call of a stub and a no-op
struct Patch { const char* place; std::uint32_t at; std::uint8_t len, was[8], ours[8]; const void* stub; bool inside; };
struct Patches { Patch all[9]; std::size_t count; std::uint8_t* page; bool in, fresh; };
Patches g_loads{}, g_points{};
constexpr std::size_t kThunk = 16;

// The game's load of the list of excavators, mov r64, [r64+list]: the compiler takes other registers from build to build, so they are
// read out of the instruction, and there is a stub for each pair.
bool ListLoad(Patch& p, bool search, std::size_t i) {
    const std::uint8_t* at = (const std::uint8_t*)Image() + p.at;
    const std::uint8_t rex = at[0], modrm = at[2];
    if ((rex & 0xFA) != 0x48 || at[1] != 0x8B || modrm >> 6 != 2) return false;   // REX.W without an index register; a 32-bit offset
    const std::uint8_t to = std::uint8_t((modrm >> 3 & 7) | (rex & 4) << 1), from = std::uint8_t((modrm & 7) | (rex & 1) << 3);
    const bool sib = (modrm & 7) == 4;                    // rsp and r12 need a byte more
    if (sib && at[3] != 0x24) return false;
    const std::size_t field = 3 + sib;
    p.len = std::uint8_t(field + sizeof f.excavators);
    p.stub = search ? (to == 0 ? gwInListStubs[from] : nullptr) : gwListStubs[to][from];
    memcpy(p.was, at, p.len);
    return p.stub && !memcmp(at + field, &f.excavators, sizeof f.excavators);
}
const char* Other(const char* place) {
    static char why[128];
    snprintf(why, sizeof why, "this Groundwork does not know the form of the code at %s", place);
    return why;
}
const char* LookAtLoads() {
    static const char* const names[] = { "breaker.in_list", "breaker.list_forces", "breaker.list_dust_1", "breaker.list_dust_2", "breaker.list_dust_3",
                                         "breaker.list_sound_1", "breaker.list_sound_2", "breaker.list_sound_3", "breaker.list_blow" };
    if (g_loads.in) return nullptr;
    for (std::size_t i = 0; i < std::size(names); i++) {
        Patch& p = g_loads.all[i] = { names[i] };
        if (!numbers::Get(names[i], p.at) || !ListLoad(p, i == 0, i)) return Other(names[i]);
    }
    g_loads.count = std::size(names);
    return nullptr;
}
// The five points. from: so far before each stands the instruction that puts the coupler, or at breaker.gate_kind the item, into the
// register that the stub reads: other bytes there, and the point has another form.
struct Point { const char* place; std::uint8_t len, code[8], hammerAt; void (*stub)(); std::uint32_t from; std::uint8_t sets[3]; };
constexpr Point kPoints[] = {
    { "breaker.gate_kind", 7, { 0x0F, 0xB6, 0x78, 0x08, 0x83, 0xF7, 0x01 }, 0, &gwKindStub, 0x249, { 0x49, 0x89, 0xC4 } },   // movzx edi, [rax+8]; xor edi, 1. r12 = rax
    { "breaker.gate_pin", 7, { 0x0F, 0xB6, 0x82 }, 3, &gwPinStub, 0xA1, { 0x49, 0x89, 0xCA } },         // movzx eax, [rdx+hammer]. r10 = rcx
    { "breaker.gate_take", 7, { 0x80, 0xB8 }, 2, &gwTakeStub, 0xF1, { 0x49, 0x89, 0xCD } },             // cmp [rax+hammer], 0. r13 = rcx
    { "breaker.gate_near", 7, { 0x80, 0xB8 }, 2, &gwNearStub, 0xD7, { 0x48, 0x89, 0xCE } },             // the same. rsi = rcx
    { "breaker.gate_why", 7, { 0x80, 0xBA }, 2, &gwWhyStub, 0x2B, { 0x49, 0x89, 0xC8 } },               // cmp [rdx+hammer], 0. r8 = rcx
};
const char* LookAtPoints() {
    if (g_points.in) return nullptr;
    for (std::size_t i = 0; i < std::size(kPoints); i++) {
        const Point& k = kPoints[i];
        Patch& p = g_points.all[i] = { k.place };
        if (!numbers::Get(k.place, p.at)) return Other(k.place);
        p.len = k.len; p.stub = (const void*)k.stub; p.inside = k.hammerAt == 0;   // two instructions: a thread may stand between them
        memcpy(p.was, k.code, sizeof p.was);
        if (k.hammerAt) memcpy(p.was + k.hammerAt, &f.hammer, sizeof f.hammer);
        const std::uint8_t* const at = (const std::uint8_t*)Image() + p.at;
        if (memcmp(at, p.was, p.len) || memcmp(at - k.from, k.sets, sizeof k.sets)) return Other(k.place);
    }
    g_points.count = std::size(kPoints);
    return nullptr;
}

// One page behind the game's image that every 5-byte call of it can reach, or null.
std::uint8_t* NearPage() {
    const std::uintptr_t base = Image();
    const auto* dos = (const IMAGE_DOS_HEADER*)base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const std::uintptr_t step = si.dwAllocationGranularity, end = base + 0x7FF00000;   // calls reach 2 GB
    for (std::uintptr_t at = base + nt->OptionalHeader.SizeOfImage; at < end;) {
        at = (at + step - 1) / step * step;
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery((void*)at, &m, sizeof m)) return nullptr;
        if (m.State == MEM_FREE) {
            if (void* p = VirtualAlloc((void*)at, si.dwPageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) return (std::uint8_t*)p;
            at += step;
        } else at = (std::uintptr_t)m.BaseAddress + m.RegionSize;
    }
    return nullptr;
}
// The first n of them out again; a thread may be in our stub, on its way back into the call. One that cannot be taken out stays and only
// passes on, and the page with it.
void TakeOut(Patches& s, std::size_t n) {
    bool left = false;
    while (n--) if (!Swap((std::uint8_t*)Image() + s.all[n].at, s.all[n].ours, s.all[n].was, s.all[n].len, true)) left = true;
    s.in = s.fresh = false;
    if (left) Say("Groundwork: a change in the game's code could not be taken out again: it stays and only passes on");
    else VirtualFree(s.page, 0, MEM_RELEASE);
    s.page = nullptr;
}
// All or none, while the game's threads run.
const char* PutIn(Patches& s) {
    if (s.in) return nullptr;
    if (!(s.page = NearPage())) return "there is no room near the game's code";
    for (std::size_t i = 0; i < s.count; i++) {           // jmp [rip+0]; the stub's address
        const std::uint8_t jump[6] = { 0xFF, 0x25 };
        memcpy(s.page + i * kThunk, jump, sizeof jump);
        memcpy(s.page + i * kThunk + sizeof jump, &s.all[i].stub, sizeof s.all[i].stub);
    }
    DWORD old;
    if (!VirtualProtect(s.page, s.count * kThunk, PAGE_EXECUTE_READ, &old)) { TakeOut(s, 0); return "Windows refused the page for our code"; }
    FlushInstructionCache(GetCurrentProcess(), s.page, s.count * kThunk);
    for (std::size_t i = 0; i < s.count; i++) {
        Patch& p = s.all[i];
        std::uint8_t* const at = (std::uint8_t*)Image() + p.at;
        const std::uint8_t two[] = { 0x66, 0x90 }, three[] = { 0x0F, 0x1F, 0x00 };
        const auto rel = (std::int32_t)(s.page + i * kThunk - (at + 5));
        p.ours[0] = 0xE8;
        memcpy(p.ours + 1, &rel, sizeof rel);
        memcpy(p.ours + 5, p.len == 8 ? three : two, p.len - 5u);
        if (Swap(at, p.was, p.ours, p.len, p.inside)) continue;
        TakeOut(s, i);
        return "the game's code could not be changed";
    }
    s.in = s.fresh = true;
    return nullptr;
}

// ---- the calls
struct Call { const char* place; void* fn; void** next; std::uint32_t at, to; bool in; };
Call g_calls[] = {
    { "breaker.forces_call", (void*)&OnForces, (void**)&g_forces }, { "breaker.breaking_call", (void*)&OnHammer<&g_breaking>, (void**)&g_breaking },
    { "breaker.dust_call", (void*)&OnHammer<&g_dust>, (void**)&g_dust }, { "breaker.sound_call", (void*)&OnSound, (void**)&g_sound },
    { "breaker.tick_call", (void*)&OnStep, (void**)&g_step } };
void* const kOnReset[kResets] = { (void*)&OnReset<0>, (void*)&OnReset<1>, (void*)&OnReset<2>, (void*)&OnReset<3>,
                                  (void*)&OnReset<4>, (void*)&OnReset<5>, (void*)&OnReset<6>, (void*)&OnReset<7> };
Call g_resetCalls[kResets];
std::size_t g_resetCount = 0;

// Every call of world.reset in the game's code: a world must not change behind our back.
const char* LookAtResets() {
    if (g_resetCount) return nullptr;
    std::uint32_t reset;
    if (!numbers::Get("world.reset", reset)) return Other("world.reset");
    const std::uintptr_t base = Image();
    const auto* nt = (const IMAGE_NT_HEADERS64*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* const s = IMAGE_FIRST_SECTION(nt);
    std::size_t n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (!(s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const std::uint32_t from = s[i].VirtualAddress, end = from + s[i].Misc.VirtualSize;
        for (std::uint32_t at = from; at + 5 <= end; at++) {
            const std::uint8_t* const code = (const std::uint8_t*)base + at;
            std::int32_t rel;
            if (code[0] != 0xE8 && code[0] != 0xE9) continue;
            memcpy(&rel, code + 1, sizeof rel);
            if (at + 5 + (std::uint32_t)rel != reset) continue;
            if (n == kResets) return "world.reset has more calls than there is room for";
            g_resetCalls[n] = { "world.reset", kOnReset[n], (void**)&g_resets[n], at, reset };
            n++;
        }
    }
    if (!n) return Other("world.reset");
    g_resetCount = n;
    return nullptr;
}
const char* LookAtHammer() {
    for (Call& c : g_calls) if (!numbers::Get(c.place, c.at) || !ml::CallTarget(c.at, c.to)) return Other(c.place);
    return LookAtResets();
}
const char* Hook(Call& c) {
    if (c.in) return nullptr;
    if (!ml::HookCall("Groundwork", c.at, c.to, c.fn, c.next)) return "a call of the game was not hooked";
    c.in = true;
    return nullptr;
}
const char* HookResets() {
    if (const char* w = LookAtResets()) return w;
    for (std::size_t i = 0; i < g_resetCount; i++) if (const char* w = Hook(g_resetCalls[i])) return w;
    return nullptr;
}
const char* HookHammer() {
    if (const char* w = LookAtHammer()) return w;
    if (const char* w = HookResets()) return w;
    for (Call& c : g_calls) if (const char* w = Hook(c)) return w;
    return nullptr;
}
const char* MissingStandIn() {
    static const Want w[] = { { "site.physics", &f.physics }, { "site.excavators", &f.excavators }, { "exc.pinned", &f.excPinned } };
    if (const char* m = MissingTool()) return m;
    if (const char* m = Missing(w)) return m;
    std::uint32_t at;
    for (const char* name : { "exc.remote", "exc.pinned", "exc.lever", "exc.hammering", "exc.hold", "exc.toggle_set", "exc.toggled", "exc.held",
                              "exc.blows", "exc.contact", "exc.refused" })
        if (!numbers::Get(name, at) || at > kRoom - sizeof(std::uint64_t)) return name;
    gwExcavators = f.excavators; gwHammer = f.hammer;
    return nullptr;
}
const char* MissingQuestion() {
    static const Want w[] = { { "coupler.machine", &f.couplerMachine }, { "item.def", &f.itemDef } };
    if (const char* m = MissingTool()) return m;
    if (const char* m = Missing(w)) return m;
    gwHammer = f.hammer;
    return nullptr;
}

// The game would say no: does a mod say yes?
bool Fits(std::uintptr_t def, const char* tool) {
    if (!def || !tool || !At<std::uint8_t>(def, f.hasCoupler)) return false;
    const GwToolFits q{ tool, { kOn, ++g_onLife } };
    g_onDef = def;
    const bool yes = Ask(kToolFits, &q);
    g_onDef = 0;
    return yes;
}
} // namespace

// ---- from the stubs
extern "C" int gwPin(std::uintptr_t coupler) {            // the pinned tool is a breaker; is it the coupler of a modded machine?
    bool yes = false;
    Guarded([&] {
        const std::uintptr_t machine = coupler ? At<std::uintptr_t>(coupler, f.couplerMachine) : 0;
        yes = machine && coupler == machine + f.coupler && Fits(At<std::uintptr_t>(machine, f.machineDef), "breaker");
    });
    return yes;
}
extern "C" int gwKind(std::uintptr_t row, std::uintptr_t item) {   // row: begins with the name of the kind
    bool yes = false;
    Guarded([&] { yes = row && item && Fits(At<std::uintptr_t>(item, f.itemDef), At<const char*>(row, 0)); });
    return yes;
}
// The breaking function looks for `machine` among the excavators: its stand-in, alone in gwOne, or 0 for the game's list.
extern "C" std::uintptr_t gwInList(std::uintptr_t machine) {
    std::uintptr_t is = 0;
    Guarded([&] { const Block* const b = gwView ? Find(machine) : nullptr; is = b && PinnedOn(machine) == b->pinned ? RoomOf(*b) : 0; });
    g_one[0] = is;
    gwOne = { g_one, 1 };
    return is;
}

void Step(std::uintptr_t site) {
    if (!site || !Listened(kStep)) return;
    const AtSite at(site);
    Fire(kStep, nullptr, nullptr, nullptr);
}

const void* in::ToolArea(const char* name, const char** missing) {
    if (!strcmp(name, "here")) { *missing = MissingWho(); return *missing ? nullptr : &kHere; }
    if (!strcmp(name, "machines")) { *missing = MissingTool(); return *missing ? nullptr : &kMachines; }
    if (!strcmp(name, "values")) return &kValuesArea;     // each value is looked for by itself
    if (!strcmp(name, "stand_in.excavator")) { *missing = MissingStandIn(); return *missing ? nullptr : &kStandIns; }
    if (!strcmp(name, "screen")) { *missing = numbers::Get("ui.translate", f.translate) ? nullptr : "ui.translate"; return *missing ? nullptr : &kScreen; }
    return nullptr;
}
GwValue ValueOf(const char* name, const char** missing) {
    *missing = nullptr;
    for (std::size_t i = 0; i < std::size(kValues); i++) {
        if (strcmp(name, kValues[i].name)) continue;
        *missing = !numbers::Get(name, g_at[i]) ? name : kValues[i].whose == kOfStandIn ? MissingStandIn()
                   : kValues[i].whose == kOfSettings ? (numbers::Get("game.settings", f.settings) ? nullptr : "game.settings") : MissingTool();
        return *missing ? 0 : (GwValue)i + 1;
    }
    return 0;
}
GwFn CallOf(const char* name, const char** missing) {
    *missing = nullptr;
    if (strcmp(name, "breaker.blow")) return nullptr;
    if (!(*missing = numbers::Get(name, f.blow) ? MissingStandIn() : name)) return (GwFn)&Blow;
    return nullptr;
}
const char* Unfit(const void* area, int event) {
    if (area == &kStandIns) { const char* const w = LookAtLoads(); return w ? w : LookAtHammer(); }
    if (area) return nullptr;
    static char why[128];
    const char* missing = nullptr;
    if (event == kToolStep) missing = MissingStandIn();
    if (event == kToolFits) missing = MissingQuestion();
    if (missing) { snprintf(why, sizeof why, "the list for this build of the game has no %s", missing); return why; }
    return event == kToolStep ? LookAtHammer() : event == kToolFits ? LookAtPoints() : event == kWorldNew ? LookAtResets() : nullptr;
}
const char* OpenArea(const void* area) {
    if (area != &kStandIns) return nullptr;
    if (const char* w = PutIn(g_loads)) return w;
    return HookHammer();
}
const char* HookToolEvent(int event) {
    if (const char* w = Unfit(nullptr, event)) return w;
    return event == kToolStep ? HookHammer() : event == kToolFits ? PutIn(g_points) : event == kWorldNew ? HookResets() : nullptr;
}
bool ToolEventHooks(int event, std::uint32_t site) {
    if (event == kToolStep) for (const Call& c : g_calls) if (c.in && c.at == site) return true;
    if (event == kToolStep || event == kWorldNew) for (const Call& c : g_resetCalls) if (c.in && c.at == site) return true;
    return false;
}
void Settle(bool joined) {
    for (Patches* s : { &g_loads, &g_points }) {
        if (s->fresh && !joined) TakeOut(*s, s->count);
        s->fresh = false;
    }
}
}
