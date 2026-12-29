// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Groundwork's side that touches the game: "me", "ground", "panel" and the event "panel.rows". Every place comes by name out of the
// list for this build (numbers.h). When a call of the game changes its form, it gets a new name in the list and a line in kRowForms
// here; the plugs, and the mods with them, stay as they are.
#include "groundwork.h"
#include "ml_api.h"
#include "numbers.h"
#include "groundwork_nearby.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace gw {
namespace in { std::uintptr_t g_site = 0; bool g_faulted = false; }
using in::g_site, in::g_faulted;
namespace {
template <class T> T At(std::uintptr_t base, std::uint32_t offset) { return *(const T*)(base + offset); }
using PanelFn = void (*)(std::uintptr_t caps);
using RowFn = void (*)(std::uintptr_t rows, const char* id, const char* label, std::uint8_t lit, const char* value, std::uint64_t press,
                       const std::uint64_t* keys);

// The forms of the game's row function that this Groundwork knows, the newest first. press: what a click on the row does, and here the
// value that says "nothing". panel.row: the game reads its low 16 bits, 0 is none. panel.row2 (since 27700264): it reads all eight
// bytes, and only a negative upper half is none; a 0 there would make the row a key. A list can have the function under the old name
// all the same (the older programs' lists have it under both), so the 0 is only given to a function that ReadsTwoBytes.
struct RowForm { const char* place; std::uint64_t noPress; };
constexpr RowForm kRowForms[] = {
    { "panel.row2", 0xFFFFFFFF00000000 },
    { "panel.row", 0 },
};

struct Game {
    // the machine that is driven
    std::uint32_t control, seat, machines, count, gens, seatGen;
    // the ground against the sticks
    std::uint32_t grade, tolerance, columns, rows, cell, originX, originZ, toolPoint, gradeHold, holdOffset;
    float (*groundAt)(std::uintptr_t site, float x, float z);
    std::uintptr_t (*holdMachine)(std::uintptr_t site);   // the machine we drive when it has a grade hold, else 0
    int (*machineArea)(std::uintptr_t site, std::uintptr_t machine);
    bool (*machineHeight)(std::uintptr_t site, std::uintptr_t machine, std::uint32_t area, float x, float z, float* out);
    bool (*stickHeight)(std::uintptr_t site, std::uint32_t area, float x, float z, float* out, void*, void*);
    std::uint64_t (*nearest)(std::uintptr_t grade, float x, float z, float reach);   // low half: the area, -1 none within reach
    const char* (*translate)(const char* english);
    // the panel
    std::uint32_t body, measureCall, drawCall, panelRows, panelMachine, panelSite;
    RowFn row;
    std::uint64_t noPress;
} g{};
bool g_machinesIn = false;                                // g has the places of the machine list

// Does the game's row function take two bytes of its sixth argument, `press`? Its own code says it: eight pushes and `sub rsp, frame`,
// then the one load of that argument, near the start in every program so far (+45 or +6C; 27700264: mov r13, [rsp+108] at +3D).
bool ReadsTwoBytes(RowFn row) {
    static constexpr std::uint8_t start[] = { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x55, 0x57, 0x56, 0x53, 0x48, 0x81, 0xEC };
    const auto* const code = (const std::uint8_t*)row;
    if (memcmp(code, start, sizeof start)) return false;
    std::uint32_t frame;
    memcpy(&frame, code + sizeof start, sizeof frame);
    const std::uint32_t press = frame + 8 * 8 + 8 + 0x28;   // above the frame: the pushes, the way back, five arguments
    for (std::size_t i = sizeof start + sizeof frame; i < 0x80; i++) {
        const std::uint8_t* const c = code + i;             // [rsp+press] as the operand: mod 10, rm 100, the byte 24, four bytes
        std::uint32_t at;
        memcpy(&at, c + 3, sizeof at);
        if ((c[1] & 0xC7) != 0x84 || c[2] != 0x24 || at != press) continue;
        return c[-1] == 0x0F && c[0] == 0xB7;               // movzx r32, word
    }
    return false;
}

struct Want { const char* name; std::uint32_t* to; };
template <class F> bool Function(const char* name, F& f) {
    std::uint32_t at = 0;
    if (!numbers::Get(name, at)) return false;
    f = (F)((std::uintptr_t)ModLoaderApi(1)->game + at);
    return true;
}
const char* Missing(std::initializer_list<Want> wants) {
    for (const Want& w : wants) if (!numbers::Get(w.name, *w.to)) return w.name;
    return nullptr;
}
const char* MissingMachine() {
    const char* const m = Missing({ { "site.control", &g.control }, { "site.seat", &g.seat }, { "site.machines", &g.machines },
                                    { "site.machines.count", &g.count }, { "site.gens", &g.gens }, { "site.seat_gen", &g.seatGen } });
    g_machinesIn = !m;
    return m;
}
const char* MissingGround() {
    if (const char* m = MissingMachine()) return m;
    if (const char* m = Missing({ { "site.grade", &g.grade }, { "site.tolerance", &g.tolerance }, { "site.columns", &g.columns }, { "site.rows", &g.rows },
                                  { "site.cell", &g.cell }, { "site.origin_x", &g.originX }, { "site.origin_z", &g.originZ },
                                  { "machine.v_tool_point", &g.toolPoint }, { "machine.grade_hold", &g.gradeHold },
                                  { "machine.hold_offset", &g.holdOffset } })) return m;
    if (!Function("ground.at", g.groundAt)) return "ground.at";
    if (!Function("grade.machine_hold", g.holdMachine)) return "grade.machine_hold";
    if (!Function("grade.machine_area", g.machineArea)) return "grade.machine_area";
    if (!Function("grade.machine_height", g.machineHeight)) return "grade.machine_height";
    if (!Function("grade.stick_height", g.stickHeight)) return "grade.stick_height";
    if (!Function("grade.nearest", g.nearest)) return "grade.nearest";
    return Function("ui.translate", g.translate) ? nullptr : "ui.translate";
}
const char* MissingPanel() {
    std::uint32_t other;                                  // panel.other_read: the code that asks, as Showing does, whether other content stands there
    if (const char* m = MissingMachine()) return m;
    if (const char* m = Missing({ { "panel.body", &g.body }, { "panel.measure_call", &g.measureCall }, { "panel.draw_call", &g.drawCall },
                                  { "panel.other_read", &other }, { "panel.rows", &g.panelRows }, { "panel.machine", &g.panelMachine },
                                  { "panel.site", &g.panelSite } })) return m;
    if (!Function("ui.translate", g.translate)) return "ui.translate";
    for (const RowForm& form : kRowForms) {
        if (!Function(form.place, g.row)) continue;
        if (!form.noPress && !ReadsTwoBytes(g.row)) return "panel.row2";   // the newer form's name is what the list, or we, would need
        g.noPress = form.noPress;
        return nullptr;
    }
    return std::end(kRowForms)[-1].place;
}

// ---- things: a machine's number is its place in the site's list plus one. life goes up when that place is seen empty or with another
// machine. The game may give a new machine, or a whole new site, the address of an old one; so the list is looked at all the time
// (Watch), and after a time without a look every life goes up: nobody saw what happened meanwhile. A site takes longer to load than that.
constexpr std::uint32_t kMachines = 4096;
constexpr ULONGLONG kUnseen = 250;                        // ms
struct Seen { std::uintptr_t machine; std::uint32_t life; std::int32_t generation; };
bool g_nearbyIn = false;
Seen g_seen[kMachines];
std::uint32_t g_places = 0;                               // so many places had a look the last time
std::uintptr_t g_watched = 0;                             // the site of the last look, and when it was
ULONGLONG g_watchedAt = 0;

std::uintptr_t MachineAt(std::uintptr_t site, std::uint64_t i) {
    const std::uintptr_t list = At<std::uintptr_t>(site, g.machines);
    return list && i < kMachines && i < At<std::uint64_t>(site, g.count) ? At<std::uintptr_t>(list, (std::uint32_t)i * 8) : 0;
}
// A nearby reader can retain handles across events. A replacement can reuse both the address
// and the slot between two observations. Only users of this area require the extra generation read.
std::int32_t ObservedGeneration(std::uintptr_t site, std::uint32_t i) {
    if (!g_nearbyIn) return 0;
    const auto gens = At<std::uintptr_t>(site, g.gens);
    return gens ? At<std::int32_t>(gens, i * sizeof(std::int32_t)) : 0;
}
GwThing ThingAt(std::uintptr_t site, std::uint32_t i) {
    const std::uintptr_t machine = MachineAt(site, i);
    if (!machine) return {};
    Seen& s = g_seen[i];
    const auto generation = ObservedGeneration(site, i);
    if (s.machine != machine || s.generation != generation) s = { machine, s.life + 1, generation };
    return { i + 1, s.life };
}
void LookAtMachines(std::uintptr_t site) {
    const ULONGLONG now = GetTickCount64();
    const bool held = site && site == g_watched && now - g_watchedAt <= kUnseen;
    g_watched = site; g_watchedAt = now;
    const std::uintptr_t list = site ? At<std::uintptr_t>(site, g.machines) : 0;
    const std::uint64_t count = list ? At<std::uint64_t>(site, g.count) : 0;
    const std::uint32_t n = count < kMachines ? (std::uint32_t)count : kMachines;
    for (std::uint32_t i = 0; i < n || i < g_places; i++) {
        const std::uintptr_t machine = i < n ? At<std::uintptr_t>(list, i * 8) : 0;
        const auto generation = machine ? ObservedGeneration(site, i) : 0;
        if (!held || g_seen[i].machine != machine || g_seen[i].generation != generation)
            g_seen[i] = { machine, g_seen[i].life + 1, generation };
    }
    g_places = n;
}
GwThing ThingOf(std::uintptr_t site, std::uintptr_t machine) {
    const std::uint64_t n = At<std::uint64_t>(site, g.count);
    for (std::uint32_t i = 0; machine && i < n && i < kMachines; i++) if (MachineAt(site, i) == machine) return ThingAt(site, i);
    return {};
}
std::uintptr_t MachineOf(GwThing t) {
    if (!t.number || t.number > kMachines) return 0;
    const GwThing now = ThingAt(g_site, t.number - 1);
    return now.number && now.life == t.life ? g_seen[t.number - 1].machine : 0;
}
// The place in the list of the machine this player drives; -1: on foot.
std::int32_t Seat(std::uintptr_t site) {
    const std::int32_t seat = At<std::int32_t>(site, g.seat);
    if (At<std::int32_t>(site, g.control) != 2 || seat < 0 || !MachineAt(site, (std::uint64_t)seat)) return -1;
    const std::uintptr_t gens = At<std::uintptr_t>(site, g.gens);
    return gens && At<std::int32_t>(gens, (std::uint32_t)seat * 4) == At<std::int32_t>(site, g.seatGen) ? seat : -1;
}
std::uintptr_t Driven(std::uintptr_t site) { const std::int32_t s = Seat(site); return s < 0 ? 0 : MachineAt(site, (std::uint64_t)s); }

// One guard round everything in here that reads the game for a mod's question: a fault is no answer, and nobody asks again.
template <class F> GwAnswer Asked(F f) {
    if (!g_site || g_faulted) return GW_UNKNOWN;
    __try { return f(); } __except (Ours(GetExceptionCode())) {}
    in::Faulted();
    return GW_UNKNOWN;
}

// ---- me
GwAnswer Driving(GwMeNow* out) {
    if (!out) return GW_UNKNOWN;
    *out = {};
    return Asked([=]() -> GwAnswer {
        const std::int32_t seat = Seat(g_site);
        if (seat < 0) return GW_NO;
        double at[3]{};
        if (!ml::MachinePos(MachineAt(g_site, (std::uint64_t)seat), at)) return GW_UNKNOWN;
        *out = { ThingAt(g_site, (std::uint32_t)seat), { at[0], at[2] } };
        return GW_YES;
    });
}
constexpr GwMe kMe = { &Driving };

// ---- ground
// Outside of the ground's cells the game answers one fixed height for everywhere, which is no ground.
bool OnTheGround(std::uintptr_t site, float x, float z) {
    const float size = At<float>(site, g.cell);
    if (!(size > 0) || !std::isfinite(x) || !std::isfinite(z)) return false;
    const double cx = std::floor(x / size) - At<std::int32_t>(site, g.originX), cz = std::floor(z / size) - At<std::int32_t>(site, g.originZ);
    return cx >= 0 && cz >= 0 && cx < At<std::int32_t>(site, g.columns) && cz < At<std::int32_t>(site, g.rows);
}
GwAnswer Target(GwThing thing, float reach, const GwPoint* at, GwTarget* out) {
    const std::uintptr_t site = g_site, machine = MachineOf(thing), sticks = At<std::uintptr_t>(site, g.grade);
    if (!machine || machine != Driven(site)) return GW_UNKNOWN;
    if (!sticks) return GW_NO;
    const bool hold = g.holdMachine(site) == machine;     // the machine's own height: it honours a held one
    GwPoint p{};
    std::int32_t area = 0;
    const auto nearest = [&](const GwPoint& q) { return (std::int32_t)g.nearest(sticks, (float)q.x, (float)q.z, reach); };
    bool needsStick = true;
    if (hold) {
        alignas(32) double tool[8]{};                     // the game stores it as one block of 32 bytes
        area = g.machineArea(site, machine);
        if (area < 0 || !At<bool (*)(std::uintptr_t, double*)>(At<std::uintptr_t>(machine, 0), g.toolPoint)(machine, tool)) return GW_NO;
        p = { tool[0], tool[2] };
        needsStick = !At<std::uint8_t>(machine, g.gradeHold);   // a height held without sticks counts too
    } else {
        double middle[3]{};
        if (!ml::MachinePos(machine, middle)) return GW_UNKNOWN;
        p = { middle[0], middle[2] };
        area = nearest(p);
    }
    if (area < 0 || area > 7) return GW_NO;               // the game has eight areas of sticks
    if (at) p = *at;
    const float x = (float)p.x, z = (float)p.z;
    float target = 0;
    if (!OnTheGround(site, x, z) || (needsStick && nearest(p) < 0)) return GW_NO;
    if (!(hold ? g.machineHeight(site, machine, (std::uint32_t)area, x, z, &target)
               : g.stickHeight(site, (std::uint32_t)area, x, z, &target, nullptr, nullptr))) return GW_NO;
    if (hold) target += At<float>(machine, g.holdOffset);
    const float over = g.groundAt(site, x, z) - target;
    if (!std::isfinite(over)) return GW_NO;
    *out = { p, over, std::fabs(over) <= At<float>(site, g.tolerance) ? GW_ON_GRADE : over > 0 ? GW_CUT : GW_FILL };
    return GW_YES;
}
GwAnswer TargetFor(GwThing machine, float reach, const GwPoint* at, GwTarget* out) {
    if (!out) return GW_UNKNOWN;
    *out = {};
    const GwPoint there = at ? *at : GwPoint{};
    return Asked([=] { return Target(machine, reach, at ? &there : nullptr, out); });
}
// words: the game's, "{0}" is where the number goes.
GwAnswer Written(const char* words, const GwTarget& t, char* text, std::size_t room) {
    const char* const gap = words && t.what != GW_ON_GRADE ? strstr(words, "{0}") : nullptr;
    if (!words || (t.what != GW_ON_GRADE && !gap)) return GW_UNKNOWN;
    const int n = gap ? snprintf(text, room, "%.*s%.2f%s", (int)(gap - words), words, std::fabs(t.over), gap + 3) : snprintf(text, room, "%s", words);
    return n >= 0 && (std::size_t)n < room ? GW_YES : GW_NO;
}
GwAnswer Words(const GwTarget* t, char* text, std::uint32_t room) {
    if (!text || !room) return GW_UNKNOWN;
    text[0] = 0;
    if (!t || t->what < GW_ON_GRADE || t->what > GW_FILL) return GW_UNKNOWN;
    const GwTarget target = *t;
    char said[1024];
    static const char* const english[] = { "on grade", "cut {0} m", "fill {0} m" };
    const GwAnswer a = Asked([&] { return Written(g.translate(english[target.what]), target, said, sizeof said); });
    if (a != GW_YES) return a;
    const std::size_t length = strlen(said);
    if (length >= room) return GW_NO;
    memcpy(text, said, length + 1);
    return GW_YES;
}
constexpr GwGround kGround = { &TargetFor, &Words };

// ---- panel: the game's body runs twice in a picture, to measure and to draw. The mods are asked before measuring; what is drawn has the
// size that was measured.
constexpr ULONGLONG kFresh = 100;                         // ms the rows stay: ten times a second
struct Row { char id[24], label[96], value[96]; };
Row g_rows[24];                                           // the number stands in RowOf's line for the log too
static_assert(std::size(g_rows) == 24);
int g_rowCount = 0;
ULONGLONG g_askedAt = 0;
struct Shown { std::uintptr_t site, machine, driven; };
Shown g_shown{};                                          // whose rows these are
GwPanelRows g_now{};
bool g_asking = false, g_panelIn = false, g_panelOff = false;
PanelFn g_measure = nullptr, g_draw = nullptr;

GwAnswer RowOf(const GwPanelRows* r, const char* label, const char* value, const char* extra) {
    if (r != &g_now || !g_asking || !label || !value) return GW_UNKNOWN;
    const in::Text<256> english(label);
    const in::Text<sizeof Row::value> number(value);
    const in::Text<sizeof Row::label> behind(extra ? extra : "");
    return Asked([&]() -> GwAnswer {
        if (g_rowCount == (int)std::size(g_rows)) {
            TellOnce(0, "the machine panel has room for 24 rows of mods and is full: this mod gets no more");
            return GW_NO;
        }
        if (!english.whole || !number.whole || !behind.whole) return GW_NO;
        Row& w = g_rows[g_rowCount];
        const char* const said = g.translate(english.t);
        const bool more = behind.length != 0;
        const int a = snprintf(w.label, sizeof w.label, "%s%s%s", said ? said : english.t, more ? " " : "", behind.t);
        if (a < 0 || a >= (int)sizeof w.label) return GW_NO;
        memcpy(w.value, number.t, number.length + 1);
        snprintf(w.id, sizeof w.id, "##gw_row%d", g_rowCount);
        g_rowCount++;
        return GW_YES;
    });
}
constexpr GwPanel kPanel = { &RowOf };

// Whose panel it is; false: other content stands there, or no machine.
bool Showing(std::uintptr_t caps, Shown& s) {
    if (At<std::uint8_t>(At<std::uintptr_t>(caps, 0), 0)) return false;
    s.site = At<std::uintptr_t>(caps, g.panelSite);
    const std::uintptr_t machine = At<std::uintptr_t>(caps, g.panelMachine);
    s.machine = machine ? At<std::uintptr_t>(machine, 0) : 0;
    if (!s.site || !s.machine) return false;
    s.driven = Driven(s.site);
    return true;
}
bool Look(std::uintptr_t caps, bool measure, bool& ask, bool& draw) {
    __try {
        Shown s{};
        if (!Showing(caps, s)) return true;
        const bool same = !memcmp(&s, &g_shown, sizeof s);
        const ULONGLONG now = GetTickCount64();
        if (measure && (!same || now - g_askedAt >= kFresh)) {
            LookAtMachines(s.site);
            g_askedAt = now; g_shown = s; g_rowCount = 0;
            g_now.machine = ThingOf(s.site, s.machine);
            ask = g_now.machine.number != 0;
            draw = true;
        } else draw = same;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Draw(std::uintptr_t caps) {
    static const std::uint64_t noKeys[3]{};
    __try {
        const std::uintptr_t rows = At<std::uintptr_t>(caps, g.panelRows);
        for (int i = 0; i < g_rowCount; i++) g.row(rows, g_rows[i].id, g_rows[i].label, 0, g_rows[i].value, g.noPress, noKeys);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <PanelFn* Next, bool Measure> void OnPanel(std::uintptr_t caps) {
    (*Next)(caps);                                        // the game's rows, once, and those of the mods before us; a fault in there is passed on
    if (g_panelOff || !Open()) return;
    bool ask = false, draw = false, fine = Look(caps, Measure, ask, draw);
    if (ask && Listened(kPanelRows)) {
        g_site = g_shown.site; g_asking = true;
        Fire(kPanelRows, &g_now, [] { return g_rowCount; }, [](int n) { g_rowCount = n; });
        g_site = 0; g_asking = false;
    }
    if (g_faulted) g_rowCount = 0;
    if (fine && draw && g_rowCount) fine = Draw(caps);
    if (!fine) {
        g_panelOff = true;
        Say("Groundwork: the machine panel is not as expected: no more rows of mods, the panel stays as it is");
    }
}
// Both calls or none: the drawing first, for alone it shows nothing.
const char* OpenPanel(void* owner) {
    if (ml::HookedBy(owner, g.measureCall) || ml::HookedBy(owner, g.drawCall)) return "it hooks the machine panel itself already";
    if (g_panelIn) return nullptr;
    if (!ml::CallGoes(g.drawCall, g.body) || !ml::CallGoes(g.measureCall, g.body)) return "the calls of panel.body are not what the list says";
    if (!ml::HookCall("Groundwork", g.drawCall, g.body, (void*)&OnPanel<&g_draw, false>, (void**)&g_draw) ||
        !ml::HookCall("Groundwork", g.measureCall, g.body, (void*)&OnPanel<&g_measure, true>, (void**)&g_measure)) return "a call of panel.body was not hooked";
    g_panelIn = true;
    return nullptr;
}
} // namespace

// Only an active event can borrow this view. The watcher owns the site and all machine lifetimes.
nearby::View nearby::Current() {
    if (!g_site || g_site != g_watched || g_faulted || !g_machinesIn || !g_nearbyIn ||
        GetTickCount64() - g_watchedAt > kUnseen || !At<std::uintptr_t>(g_site, g.gens)) return {};
    const auto n = At<std::uint64_t>(g_site, g.count);
    if (n > kMachines || n != g_places || !At<std::uintptr_t>(g_site, g.machines)) return {};
    const auto seat = Seat(g_site);
    return {g_site, g_places, seat < 0 ? GwThing{} : ThingAt(g_site, static_cast<std::uint32_t>(seat))};
}
GwThing nearby::AtSlot(std::uint32_t slot) { return ThingAt(g_site, slot); }
std::uintptr_t nearby::Machine(GwThing t) { return MachineOf(t); }

void Watch(std::uintptr_t site) {
    if (!g_machinesIn || g_faulted || !Open()) return;
    __try { LookAtMachines(site); return; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    in::Faulted();
}

namespace in {
void Faulted() {
    g_faulted = true;
    Say("Groundwork: the site is not as expected: its questions are off, the game stays as it is");
    Unanswered();
}
const char* MissingMachine() { return gw::MissingMachine(); }
GwThing ThingOf(std::uintptr_t site, std::uintptr_t machine) { return gw::ThingOf(site, machine); }
std::uintptr_t MachineOf(GwThing t) { return gw::MachineOf(t); }
GwThing NextMachine(GwThing after) {
    const std::uint64_t n = At<std::uint64_t>(g_site, g.count);
    for (std::uint64_t i = after.number; i < n && i < kMachines; i++) if (MachineAt(g_site, i)) return ThingAt(g_site, (std::uint32_t)i);
    return {};
}
}

const void* Area(const char* name, int version, const char** missing) {
    *missing = nullptr;
    if (version == 1 && !strcmp(name, "nearby")) {
        *missing = MissingMachine();
        if (!*missing) *missing = nearby::Missing();
        if (!*missing) g_nearbyIn = true;
        return *missing ? nullptr : &nearby::kArea;
    }
    const void* const area = version != 1 ? nullptr : !strcmp(name, "me") ? (const void*)&kMe : !strcmp(name, "ground") ? (const void*)&kGround
                             : !strcmp(name, "panel") ? (const void*)&kPanel : nullptr;
    if (!area) return version == 1 ? in::ToolArea(name, missing) : nullptr;
    *missing = area == &kMe ? MissingMachine() : area == &kGround ? MissingGround() : MissingPanel();
    if (!*missing && area != &kPanel && ml::PosSlot() < 0) *missing = "machine.pos_slot_at";
    return *missing ? nullptr : area;
}
int EventOf(const char* name) {
    static const char* const names[kEvents] = { "panel.rows", "step", "world.new", "machine.tool_step", "world.size", "tool.fits" };
    for (int i = 0; i < kEvents; i++) if (!strcmp(name, names[i])) return i;
    return -1;
}
const char* HookEvent(int event, void* owner) {
    static char why[128];
    if (event == kWorldSize) return OpenWorldSize(owner);
    if (event != kPanelRows) return HookToolEvent(event);
    if (const char* m = MissingPanel()) { snprintf(why, sizeof why, "the list for this build of the game has no %s", m); return why; }
    return OpenPanel(owner);
}
bool EventHooks(int event, std::uint32_t site) {
    if (event == kWorldSize) return WorldSizeHooks(site);
    return event == kPanelRows ? g_panelIn && (site == g.measureCall || site == g.drawCall) : ToolEventHooks(event, site);
}
}
