// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// Vehicle placement shared by the optional spawner and extended Luau.
#include "mod_config.h"
#include "site_field.h"
#include "kit_bring.h"
#include "numbers.h"
#include "mod_dirs.h"
#include "ml_api.h"
#include "groundwork.h"
#include "net.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace kbr {                     // (named: the offline test builds all the files as one)
using std::uintptr_t;
void NoLog(const char*, ...) {}
kit::bring::LogFn Log = NoLog;
uint8_t* g_flag = nullptr;          // read by the two stubs in 0xCB98E0
uint8_t g_noFlag = 0;               // a build without the kit's place-picker stubs (g_flag points here then)
bool g_ok = false;
bool g_lightBuild = false;      // d688fe6ae923 and later: the station's own order and catalog

using FootFn = bool (*)(uintptr_t site, uint64_t n, uint64_t zero, void* out);
using RingFn = bool (*)(uintptr_t site, void* foot, float x, float z, float yaw, float off, float r0, float rmax, float* ox, float* oz, int check);
using PutFn = bool (*)(uintptr_t site, uint64_t n, uint64_t player, const float* xzYaw, int record);
using SpawnFn = void* (*)(void* result, uintptr_t site, void* request);
using RotFn = float* (*)(float* out, uintptr_t m);
using FreeFn = void (*)(void* p, uint64_t size);
FootFn Foot; RingFn Ring; PutFn Put; SpawnFn Spawn; RotFn Rot; FreeFn Free;

// the forward station nearest a place, and a free spot beside it (see RestationBody)
using StationFn = uintptr_t (*)(uintptr_t site, const double* pos, uintptr_t exclude);
using BesideFn = bool (*)(uintptr_t site, uintptr_t station, void* foot, float* x, float* z, float* yaw, int check);   // check: read since d92831bb5c11, older ones leave it
StationFn Station = nullptr; BesideFn Beside = nullptr;
constexpr float kPi = 3.14159265f;

template <class T> T At(uintptr_t a) { return *(const T*)a; }
struct GStr { const char* p; uint64_t n; };

// ---- where a game build keeps what this uses: the site's fields, the machine's heading, the routines (with the bytes
// each must start with). The comments in this file give the 9b728dc85f75 numbers; d688fe6ae923 (the game's own mods)
// was mapped with port_tools fnpair/offpair and checked by hand.
// The numbers of this build of the game, filled from its list (FromList below); 0: the list has no such number, and what
// needs it is off.
struct Build {
    uint32_t mach, seat, player, walkers, tick, order, avatars, control, reach, owned, state, owner, heading;
    uint32_t foot, ring, put, spawn, rot, free, station, beside, pickA, pickB, footmode, placeat, ground;
    uint32_t findmine, sendcheck, sendback, own, setfind, unlink, strdtor;
    uint32_t mineOk, notOther, rowof, gens;               // the "why" test verb
    uint32_t footList;                                    // where the footprint record keeps its list
    uint32_t gameOrder, catalog, catStockAt;              // the station's order and its catalog
    // the online flag, the game's string allocator and how the stock unlock puts an owned row in: a call of `insert`
    // (at ownSite), or, where the game does that inline, its two steps `locate` and `nodeInsert`
    uint32_t online, alloc, ownSite, insert, locate, nodeInsert;
    // several of a kind may be out, up to the game's limit, each delivery paid: the game's own routines behind that
    uint32_t refuse, count, fee, charge, make, give, sendOne;
    int max;
    bool counted;                                         // the site's lists: pointer and count (else pointer and end)
    bool several;                                         // this game has that limit, or may have it
    // inside the game's objects: a figure's own position, the deque of walkers (its first and its end)
    uint32_t figure, cur, fin;
    // where the loader writes in the request of machine.spawn and in the station's order
    uint32_t boKind, boName, boX, boZ, boOrigin, orTool, orFlags, orMachine;
    uint32_t rowSize, rowShown, rowKind, rowSold;         // a row of the station's catalog
};
constexpr uint32_t kRequest = 0x200;                      // the loader's room for a request: what it writes ends inside
constexpr uint32_t kFootRoom = 0x200;                     // and for the record that machine.footprint fills
// Staging4 inlines the unlock's insertion, and its unlock takes a length-first view of the row's name.
bool Staging4(const Build* b) { return !b->insert && b->locate && b->nodeInsert; }
const Build* SevOf(const Build* b) { return b->several ? b : nullptr; }
const Build* S3Of(const Build* b) { return b->online && b->alloc ? b : nullptr; }
Build g_list{};
const Build* B = &g_list;
uint8_t* g_ib = nullptr;
bool Is(uint32_t rva, const char* hex) {                  // the bytes at rva are hex (no rva or no hex: false)
    if (!rva || !hex || !g_ib) return false;
    for (size_t i = 0; hex[2 * i] && hex[2 * i + 1]; i++) {
        unsigned v = 0; sscanf_s(hex + 2 * i, "%2x", &v);
        if (g_ib[rva + i] != (uint8_t)v) return false;
    }
    return true;
}

// a list in the site: how many items it has
uint64_t Len(uintptr_t at, size_t size) {
    const uintptr_t b = At<uintptr_t>(at), e = At<uintptr_t>(at + 8);
    if (!b) return 0;
    if (B->counted) return e <= 4096 ? e : 0;
    return e > b ? (e - b) / size : 0;
}
uint64_t Count(uintptr_t s) { return Len(s + B->mach, 8); }
uintptr_t Mach(uintptr_t s, uint64_t n) { return n < Count(s) ? At<uintptr_t>(At<uintptr_t>(s + B->mach) + n * 8) : 0; }
uint32_t g_nameAt = 0;                                    // where a machine keeps its name (FromList)
std::string Name(uintptr_t m) {
    GStr g = At<GStr>(m + g_nameAt);
    return g.p && g.n < 256 ? std::string(g.p, (size_t)g.n) : std::string();
}
uint32_t Tick(uintptr_t s) { return At<uint32_t>(s + B->tick); }
// On foot as the game's bring sees it (0xCD1C10 refuses "step out of the seat first" otherwise): a figure in the
// avatar deque, and 0xC94740 (site) -> true, which is control mode +0x152F0 == 2 with the figure the one controlled.
// The figure stays in the deque while you sit in a machine, so the deque alone is not enough.
using FootModeFn = bool (*)(uintptr_t site);
FootModeFn FootMode = nullptr;
bool OnFoot(uintptr_t s) {
    uintptr_t d = At<uintptr_t>(s + B->avatars);
    if (!d || At<uintptr_t>(d + B->cur) == At<uintptr_t>(d + B->fin)) return false;
    return FootMode ? FootMode(s) : At<int32_t>(s + B->control) == 2;
}

// What machine.footprint fills in: four extents first, then (footprint.list) a list that the game allocates: its first,
// its end and the end of its room, one pointer after the other (std::vector).
struct Footprint {
    alignas(16) uint8_t record[kFootRoom]{};
    float Extent(int i) const { return At<float>((uintptr_t)record + i * sizeof(float)); }
    ~Footprint() {
        if (!B->footList) return;
        uint8_t* const* list = reinterpret_cast<uint8_t* const*>(record + B->footList);
        if (list[0]) Free(list[0], (uint64_t)(list[2] - list[0]));
    }
    float Radius() const {
        return std::sqrt(std::max(Extent(0) * Extent(0), Extent(1) * Extent(1)) + std::max(Extent(2) * Extent(2), Extent(3) * Extent(3)));
    }
};
bool GetFoot(uintptr_t s, uint64_t n, Footprint& f) {
    memset(&f, 0, sizeof f);
    return Mach(s, n) && Foot(s, n, 0, &f);
}

// Where a figure stands: its own position, three doubles (the game's routine for machine bodies can put a figure elsewhere).
bool FigurePos(uintptr_t figure, double* c) {
    if (!B->figure) return false;
    for (int i = 0; i < 3; ++i) c[i] = At<double>(figure + B->figure + 8 * i);
    return true;
}

// who things are brought to: the figure on foot, or the machine you sit in
struct Ref { uint64_t n = 0; uintptr_t m = 0; double x = 0, z = 0; float yaw = 0; bool seated = false; };
bool GetRef(uintptr_t s, Ref& r) {
    uint64_t cnt = Count(s);
    if (OnFoot(s)) {
        int64_t n = (int64_t)At<int32_t>(s + B->player) + At<int64_t>(s + B->walkers);
        uintptr_t m = n >= 0 && (uint64_t)n < cnt ? Mach(s, (uint64_t)n) : 0;
        if (!m) {                                         // the first figure on foot
            uintptr_t first = At<uintptr_t>(At<uintptr_t>(s + B->avatars) + B->cur);
            for (uint64_t i = 0; i < cnt && !m; i++) if (Mach(s, i) == first) { m = first; n = (int64_t)i; }
        }
        if (!m) return false;
        r.n = (uint64_t)n; r.m = m; r.seated = false; r.yaw = At<float>(m + B->heading);
    } else {
        int32_t seat = At<int32_t>(s + B->seat);
        if (seat < 0 || (uint64_t)seat >= cnt || !Mach(s, (uint64_t)seat)) return false;
        r.n = (uint64_t)seat; r.m = Mach(s, r.n); r.seated = true;
        alignas(16) float q[4];
        Rot(q, r.m);                                     // its forward (+z) in the world, as a heading (x = sin, z = cos)
        float fx = 2 * (q[0] * q[2] + q[3] * q[1]), fz = 1 - 2 * (q[0] * q[0] + q[1] * q[1]);
        r.yaw = (fx * fx + fz * fz > 1e-6f) ? std::atan2(fx, fz) : 0.0f;
    }
    alignas(32) double c[4];
    if (r.seated) (*(void* (***)(double*, uintptr_t))r.m)[ml::PosSlot()](c, r.m);   // a machine's position (vtable, ml::PosSlot)
    else if (!FigurePos(r.m, c)) return false;
    r.x = c[0]; r.z = c[2];
    return std::isfinite(r.x) && std::isfinite(r.z) && std::isfinite(r.yaw);
}

// the nearest free, flat, dry spot around ref for machine n, then the game's put-down there
bool NotMine(uintptr_t s, uint64_t n);
bool PutNear(uintptr_t s, uint64_t n, const Ref& ref, float& ox, float& oz) {
    if (NotMine(s, n)) return false;
    Footprint f;
    if (!GetFoot(s, n, f)) return false;
    float r0 = f.Radius() + 1.5f;                          // as the game's own bring
    if (ref.seated) { Footprint v; if (GetFoot(s, ref.n, v)) r0 += v.Radius(); }
    float reach = At<float>(s + B->reach);
    if (!(reach >= 5.0f && reach <= 500.0f)) reach = 40.0f;
    float rmax = std::max(reach, r0 + 20.0f);
    float off = ref.seated ? kPi / 2 : 0.0f;               // seated: beside the machine, not in its way
    if (!Ring(s, &f, (float)ref.x, (float)ref.z, ref.yaw, off, r0, rmax, &ox, &oz, 1)) return false;
    float p[3] = { ox, oz, ref.yaw };
    return Put(s, n, 0, p, 1);
}

// in a session each machine is simulated by one game (its driver's, the host's when nobody drives it) and its state
// streams from there: a put-down on another game is undone by the next state, so only that game moves it
bool NotMine(uintptr_t s, uint64_t n) {
    if (net::SimulatedHere(s, n)) return false;
    static uint32_t toldAt = 0;
    if (Tick(s) - toldAt > 60 * 10) {
        toldAt = Tick(s);
        Log("kit: %s not moved: player %d's game simulates it in this session, only that game moves it",
            Name(Mach(s, n)).c_str(), net::Simulator(s, n));
    }
    return true;
}
// a guest's game does not write what the host's game owns (who owns which machine, the board's list): the host's
// game sets it and tells every player
bool GuestSkips(uintptr_t s, const char* what) {
    if (net::IsHost(s)) return false;
    static uint32_t toldAt = 0;
    if (Tick(s) - toldAt > 60 * 10) { toldAt = Tick(s); Log("kit: %s left to the host's game (this game is a guest)", what); }
    return true;
}
// the game's spawn beside the player (the shop's, 0xC35310 on 6567): (site, const string& row, string* why or null,
// bool) -> -1 refused, -2 asked of the host (a guest), else spawned and told to every player (the host). The game
// puts it beside you and makes it yours. In a session the kit's own spawn (the raw factory) would add a machine on
// this game alone, so the spawner uses this one there.
struct NStr { const char* p; uint64_t n; char buf[16]; };   // the game's std::string (libstdc++)
using NativeBesideFn = int (*)(uintptr_t site, const NStr* row, void* why, uint32_t flag);
int NativeBeside(uintptr_t s, const char* row, char* out, size_t n) {
    const uint32_t rva = net::SpawnBesideRva();
    if (!rva || !g_ib) { snprintf(out, n, "this game build has no spawn for sessions"); return -1; }
    NStr r{}; r.n = strlen(row);
    if (r.n < sizeof r.buf) { memcpy(r.buf, row, r.n + 1); r.p = r.buf; } else r.p = row;
    int k = ((NativeBesideFn)(g_ib + rva))(s, &r, nullptr, 0);
    Log("kit: %s spawned beside you by the game's own spawn: %d", row, k);
    if (k == -2) { snprintf(out, n, "asked the host for it"); return 1; }
    if (k < 0) { snprintf(out, n, "the game would not spawn it (step out of the seat, or the game's log says why)"); return -1; }
    snprintf(out, n, "brought beside you");
    return 1;
}

// a delivery made while seated: the machine comes to the station, then here
SRWLOCK g_lock = SRWLOCK_INIT;
struct Pending { bool on = false; bool seated = true; std::string row; uint64_t seat = 0; uint32_t until = 0; std::vector<uintptr_t> before; };
Pending g_pend;
uint32_t g_flagUntil = 0;

bool Known(const std::vector<uintptr_t>& v, uintptr_t m) { return std::find(v.begin(), v.end(), m) != v.end(); }
bool IsRow(const std::string& nm, const std::string& row) {   // row, or row_<number> (a second one of it)
    if (nm.compare(0, row.size(), row) != 0) return false;
    if (nm.size() == row.size()) return true;
    if (nm[row.size()] != '_' || nm.size() == row.size() + 1) return false;
    for (size_t i = row.size() + 1; i < nm.size(); i++) if (nm[i] < '0' || nm[i] > '9') return false;
    return true;
}

void TickBody(uintptr_t s) {
    bool underWay = At<uint8_t>(site_field::Where(s, B->order)) != 0;
    if (*g_flag && (!underWay || (int32_t)(Tick(s) - g_flagUntil) > 0)) *g_flag = 0;
    AcquireSRWLockExclusive(&g_lock);
    Pending p = g_pend;
    ReleaseSRWLockExclusive(&g_lock);
    if (!p.on) return;
    uint64_t found = UINT64_MAX;
    for (uint64_t i = 0, c = Count(s); i < c; i++) {
        uintptr_t m = Mach(s, i);
        if (!m || Known(p.before, m)) continue;
        std::string nm = Name(m);
        if (nm.compare(0, 10, "delivered_") == 0) nm.erase(0, 10);   // the game's station names some deliveries so
        if (IsRow(nm, p.row)) { found = i; break; }
    }
    bool done = true;
    if (found != UINT64_MAX) {
        Ref ref; float ox = 0, oz = 0;
        bool ok = GetRef(s, ref) && ref.seated == p.seated && PutNear(s, found, ref, ox, oz);
        if (ok) Log("kit: %s put down %s at (%.1f, %.1f)", Name(Mach(s, found)).c_str(), p.seated ? ("beside " + Name(ref.m)).c_str() : "next to you", ox, oz);
        else Log("kit: %s stays at the station: no free spot %s", Name(Mach(s, found)).c_str(),
                 p.seated ? "beside your machine (or you got out)" : "next to you (or you got in a machine)");
    } else if (!underWay || (int32_t)(Tick(s) - p.until) > 0) {
        Log("kit: %s did not come (the order was refused or ended); nothing to put beside your machine", p.row.c_str());
    } else done = false;
    if (done) { AcquireSRWLockExclusive(&g_lock); g_pend.on = false; ReleaseSRWLockExclusive(&g_lock); }
}

uint32_t BeforeOrderBody(uintptr_t s, const char* row, uint32_t flags) {
    if ((flags >> 16) & 0xFF) return flags;                // "Spawn at station": the game's way
    const bool foot = OnFoot(s);
    if (foot && g_flag != &g_noFlag) {                     // the game's bring, without the station and delivery area
        *g_flag = 1; g_flagUntil = Tick(s) + 60 * 30;
        return flags;
    }
    // seated, or on foot on a build without the kit's bring flag (staging): to the station, then next to you
    Ref ref;
    if (!GetRef(s, ref)) return flags;                     // the game says why
    Pending p;
    p.on = true; p.seated = !foot; p.row = row; p.seat = ref.n; p.until = Tick(s) + 60 * 30;
    for (uint64_t i = 0, c = Count(s); i < c; i++) if (uintptr_t m = Mach(s, i)) p.before.push_back(m);
    AcquireSRWLockExclusive(&g_lock); g_pend = std::move(p); ReleaseSRWLockExclusive(&g_lock);
    if (foot) Log("kit: %s ordered on foot: it comes to the station, then next to you", row);
    else Log("kit: %s ordered from the seat of %s: it comes to the station, then beside you", row, Name(ref.m).c_str());
    return foot ? flags : flags | 0x10000u;               // seated: to the station (the game brings only to one on foot)
}

void SpawnRaw(void* res, uintptr_t s, void* req) { Spawn(res, s, req); }

// a trailer of a mod from the F6 menu: its stock class (cls) named <row>_<tick>, put down next to you or beside
// your machine. The trailer factory hook picks the mod's spec by that name.

// ---- a command file for setting up scenes (tests, screenshots): <game>\mods\kit_cmd.txt, read on the game thread
// about twice a second while in a site, then renamed to kit_cmd.done. One command a line:
//   dump                              every machine: number, name, position
//   put <name> <x> <z> <heading>      the game's put-down (ground height, attachments follow)
//   place <name> <x> <y> <z> <yaw>    the game's PlaceMachineAt 0xEB5C90 (exact height; yaw as that function takes it, deg)
//   spawn <kind> <name> <x> <z>       a machine of a stock kind named <name> (a trailer named lowboy_N gets the mod's spec)
//                                     A mod trailer goes by its stock class: "spawn bale_trailer lowboy_1". A trailer
//                                     row's own name as the kind goes as its stock class too (KitSpawnFix, kit.cpp).
//   ground <x> <z>                    the ground height there
//   peek <name> <hex offset> [n]      n bytes (up to 64) of the machine object, for tests
//   antitip [on|off|log|set db0 db1 kp amax fade0 fade1|loadk <k>|heavyk <k>|kick <name> <rad/s>]   the roll help
//                                     (kit_stable.cpp; loadk: how much the load counts, heavyk: the bed's load mass)
//   antitip fill <name> <material> <m3> [floor top]   the game's bed fill (a trailer's floor and top: its spec's)
//   antitip where <name>              position, lean, pitch and m3 aboard
using PlaceAtFn = void (*)(uintptr_t site, uint64_t n, const double* pos, float yaw, void* opt);
using GroundFn = float (*)(uintptr_t site, float x, float z);
PlaceAtFn PlaceAt; GroundFn Ground;
bool g_cmdOk = false;
uint32_t g_cmdNext = 0;
std::string g_cmdPath;

uint64_t ByName(uintptr_t s, const char* nm) {
    for (uint64_t i = 0, c = Count(s); i < c; i++) if (uintptr_t m = Mach(s, i); m && Name(m) == nm) return i;
    return UINT64_MAX;
}
bool SafeName(uintptr_t m, char* out, size_t n) {
    __try { GStr g = At<GStr>(m + g_nameAt); if (!g.p || g.n >= n) return false; memcpy(out, g.p, (size_t)g.n); out[g.n] = 0; return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// any machine's position: its vtable slot 22 (0xB0; 23 on 5c25, 24 on 4b79, 28 on 3c34, ml::PosSlot), as the trainer reads it (a figure's own position is figure.pos)
using PosFn = void* (*)(double* out, uintptr_t m);
bool SafeCentre(uintptr_t m, double* c) {
    if (ml::PosSlot() < 0) return false;
    __try { (*(PosFn**)m)[ml::PosSlot()](c, m); return std::isfinite(c[0]) && std::isfinite(c[2]); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void OwnersLog(uintptr_t s, uint64_t i, const char* row);
// the game's per-machine checks of 0xCCDF30: 0xCC20F0 (site, i) a machine; 0xCC9E10 (site, i) -> its row (string*);
// 0xCCD4C0 (site, player, i) must be true; 0xCC2960 (site, player, i) must be false
// 27601761 returns the terminated ID itself (including the attachment variant at +0x78).
// The machine's instance name and earlier builds' station rows are still game strings.
using RowOfFn = const void* (*)(uintptr_t site, uint64_t machine);
GStr RowName(const void* value) {
    if (!value) return {};
    if (!Staging4(B)) return *static_cast<const GStr*>(value);
    const char* id = static_cast<const char*>(value);
    const size_t len = strnlen_s(id, 256);
    return len < 256 ? GStr{id, len} : GStr{};
}
void WhyOne(uintptr_t s, uint64_t i, int player, char* row, int* a, int* b, int* d) {
    using P3 = bool (*)(uintptr_t, int, uint64_t);
    uint8_t* ib = g_ib;
    if (B->rowof) __try {
        const GStr g = RowName(((RowOfFn)(ib + B->rowof))(s, i));
        if (g.p && g.n < 63) { memcpy(row, g.p, g.n); row[g.n] = 0; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (B->mineOk) __try { *b = ((P3)(ib + B->mineOk))(s, player, i); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (B->notOther) __try { *d = ((P3)(ib + B->notOther))(s, player, i); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void RunCmd(uintptr_t s, const char* line) {
    char op[16] = "", a[64] = "", b[64] = "";
    float x = 0, y = 0, z = 0, w = 0;
    if (sscanf_s(line, "%15s", op, (unsigned)sizeof op) != 1 || op[0] == '#') return;
    if (!strcmp(op, "owners")) { OwnersLog(s, UINT64_MAX, nullptr); return; }
    if (!strcmp(op, "why")) {                            // the game's checks in its "which is yours" (0xCCDF30), per machine
        const int player = At<int>(s + B->player);
        int* seat = B->gens ? At<int*>(s + B->gens) : nullptr;
        for (uint64_t i = 0, c = Count(s); i < c; i++) {
            uintptr_t m = Mach(s, i); if (!m) continue;
            int a = -1, b = -1, d = -1; char r[64] = "?";
            WhyOne(s, i, player, r, &a, &b, &d);
            Log("cmd: why %3llu %-22s row '%s' machine %d ccd4c0 %d cc2960 %d seat %d", (unsigned long long)i, Name(m).c_str(),
                r, a, b, d, seat ? seat[i] : -9);
        }
        return;
    }
    if (!strcmp(op, "dump")) {
        Log("cmd: dump, tick %u, seat %d, %llu machines", Tick(s), At<int32_t>(s + B->seat), (unsigned long long)Count(s));
        for (uint64_t i = 0, c = Count(s); i < c; i++) {
            uintptr_t m = Mach(s, i); if (!m) continue;
            std::string nm; char nb[64] = "?";
            if (SafeName(m, nb, sizeof nb)) nm = nb;
            alignas(32) double ctr[4] = {};
            bool okc = SafeCentre(m, ctr);
            Log("cmd:   %3llu %-24s %s(%.2f, %.2f, %.2f)", (unsigned long long)i, nb, okc ? "" : "?", ctr[0], ctr[1], ctr[2]);
        }
    } else if (!strcmp(op, "put") && sscanf_s(line, "%*s %63s %f %f %f", a, (unsigned)sizeof a, &x, &z, &w) == 4) {
        uint64_t n = ByName(s, a);
        if (n == UINT64_MAX) { Log("cmd: put: no machine %s", a); return; }
        float p[3] = { x, z, w * kPi / 180.0f };
        bool ok = Put(s, n, 0, p, 1);
        Log("cmd: put %s at (%.2f, %.2f) heading %.1f: %s", a, x, z, w, ok ? "done" : "refused");
    } else if (!strcmp(op, "place") && sscanf_s(line, "%*s %63s %f %f %f %f", a, (unsigned)sizeof a, &x, &y, &z, &w) == 5) {
        uint64_t n = ByName(s, a);
        if (n == UINT64_MAX) { Log("cmd: place: no machine %s", a); return; }
        alignas(32) double pos[4] = { x, y, z, z };
        PlaceAt(s, n, pos, w * kPi / 180.0f, nullptr);
        Log("cmd: placed %s at (%.2f, %.2f, %.2f) yaw %.1f", a, x, y, z, w);
    } else if (!strcmp(op, "spawn") && sscanf_s(line, "%*s %63s %63s %f %f", a, (unsigned)sizeof a, b, (unsigned)sizeof b, &x, &z) == 4) {
        size_t al = strlen(a), bl = strlen(b);
        if (al > 15 || bl > 15) { Log("cmd: spawn: names up to 15 letters"); return; }
        alignas(16) uint8_t req[kRequest] = {};
        alignas(16) uint8_t res[0x200] = {};
        auto text = [&](uint32_t at, const char* src, size_t count) {   // a short string of the game: all in itself
            *(uint8_t**)(req + at) = req + at + 16; *(uint64_t*)(req + at + 8) = count; memcpy(req + at + 16, src, count + 1);
        };
        text(B->boKind, a, al);
        *(float*)(req + B->boX) = x; *(float*)(req + B->boZ) = z;
        text(B->boName, b, bl);
        req[B->boOrigin] = 2;
        SpawnRaw(res, s, req);
        Log("cmd: spawn %s named %s at (%.2f, %.2f): %s", a, b, x, z, ByName(s, b) != UINT64_MAX ? "there" : "refused");
    } else if (!strcmp(op, "peek") && sscanf_s(line, "%*s %63s %63s", a, (unsigned)sizeof a, b, (unsigned)sizeof b) == 2) {
        uint64_t n = ByName(s, a);
        if (n == UINT64_MAX) { Log("cmd: peek: no machine %s", a); return; }
        unsigned off = 0, len = 16;
        if (sscanf_s(b, "%x", &off) != 1) return;
        sscanf_s(line, "%*s %*s %*s %u", &len);
        if (len > 64) len = 64;
        uintptr_t m = Mach(s, n);
        char hex[64 * 3 + 1] = ""; float f = 0;
        for (unsigned i = 0; i < len; i++) snprintf(hex + i * 3, 4, "%02x ", At<uint8_t>(m + off + i));
        memcpy(&f, (const void*)(m + off), 4);
        Log("cmd: peek %s (%p) +0x%X: %s(float %.3f)", a, (void*)m, off, hex, f);
    } else if (!strcmp(op, "ground") && sscanf_s(line, "%*s %f %f", &x, &z) == 2) {
        Log("cmd: ground at (%.2f, %.2f) is %.3f", x, z, Ground(s, x, z));
    } else Log("cmd: not understood: %s", line);
}
void RunCmdSafe(uintptr_t s, const char* l) {
    __try { RunCmd(s, l); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("cmd: failed: %s", l); }
}
void CmdTick(uintptr_t s) {
    if (!cfg::ModderMode() || !g_cmdOk) return;
    if ((int32_t)(g_cmdNext - Tick(s)) > 30) g_cmdNext = Tick(s);    // a new site: its tick count starts again
    if ((int32_t)(Tick(s) - g_cmdNext) < 0) return;
    g_cmdNext = Tick(s) + 30;
    FILE* f = nullptr;
    if (fopen_s(&f, g_cmdPath.c_str(), "rb") || !f) return;
    std::vector<std::string> lines; char buf[256];
    while (fgets(buf, sizeof buf, f)) { buf[strcspn(buf, "\r\n")] = 0; if (buf[0]) lines.push_back(buf); }
    fclose(f);
    std::string done = g_cmdPath.substr(0, g_cmdPath.size() - 3) + "done";
    DeleteFileA(done.c_str()); MoveFileA(g_cmdPath.c_str(), done.c_str());
    for (auto& l : lines) RunCmdSafe(s, l.c_str());
}

// ---- why an order brought nothing, for the spawner (it says so instead of "on its way")
// The spawn's room check 0x101A8F0 (site, const string& kind) -> "this site has no room for another bucket" (bed,
// hopper) or null: a site holds 16 buckets and beds (loaders, excavators, trucks, tippers, trailers, hoppers).
using RoomFn = const char* (*)(uintptr_t site, const GStr* kind);
RoomFn Room = nullptr;
const char* RoomSafe(uintptr_t s, const char* cls) {
    if (!Room || !cls || !*cls) return nullptr;
    GStr g{ cls, strlen(cls) };
    __try { return Room(s, &g); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
// one of yours of this row out on the site: delivered_row first (a bought attachment), then row or row_N
uint64_t FindOwned(uintptr_t s, const char* row) {
    std::string r = row, d = std::string("delivered_") + row;
    uint64_t c = Count(s), hit = UINT64_MAX;
    for (uint64_t i = 0; i < c; i++) {
        uintptr_t m = Mach(s, i); if (!m) continue;
        std::string nm = Name(m);
        if (S3Of(B)) {
            auto ow=At<uint8_t*>(s+B->owner);
            if (!ow || Len(s+B->owner, 1) <= i ||
                (ow[i] && ow[i]!=At<int>(s+B->player)+1)) continue;
        }
        if (nm == d) return i;
        if (hit == UINT64_MAX && IsRow(nm, r)) hit = i;
    }
    return hit;
}
// a pointer to target among obj's first 0x2000 bytes
bool HasPtr(uintptr_t obj, uintptr_t target) {
    __try { for (size_t o = 0; o < 0x2000; o += 8) if (At<uintptr_t>(obj + o) == target) return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
// an attachment on a machine (a bucket on a loader, a box on a hook truck): the two point at each other
bool OnAMachine(uintptr_t s, uintptr_t m) {
    for (uint64_t i = 0, c = Count(s); i < c; i++) {
        uintptr_t x = Mach(s, i);
        if (x && x != m && HasPtr(x, m) && HasPtr(m, x)) return true;
    }
    return false;
}
// An order that brought nothing. kind 0 a machine, 1 an attachment (the game keeps one of each of yours: when yours
// is out on the site, bring that one to you), 2 a trailer or loose box (any number).
// d688fe6ae923: rows the station lists that the game itself never spawns ("this machine cannot be spawned" in its log)
bool GameNeverSpawns(const char* row) {
    static const char* const k[] = { "bandvagn", "trailer", "bucket", "plow", "forks", "jib" };
    if (!g_lightBuild || !row) return false;
    for (const char* r : k) if (!strcmp(row, r)) return true;
    return false;
}
void NothingBody(uintptr_t s, const char* row, const char* cls, int kind, char* out, size_t n) {
    if (GameNeverSpawns(row)) { snprintf(out, n, "the game cannot spawn this one on this build (only buy or find it)"); return; }
    if (RoomSafe(s, cls)) { snprintf(out, n, "no room, the site has its 16 buckets and beds"); return; }
    // seated: the game sends nothing to you in a machine ("step out of the seat first", only in its log)
    if (!OnFoot(s) && (kind == 2 || FindOwned(s, row) == UINT64_MAX)) { Ref r; if (GetRef(s, r) && r.seated) { snprintf(out, n, "get out of the machine first (the game only brings it to you on foot)"); return; } }
    if (kind == 2) return;
    uint64_t i = FindOwned(s, row);
    if (i == UINT64_MAX && OnFoot(s) && ByName(s, row) != UINT64_MAX) {
        // the game hands over the site's own one of the row instead of sending another ("found: ... quietly")
        snprintf(out, n, "the site's own one is here already: the game sends no second one");
        return;
    }
    if (i == UINT64_MAX) {
        // seated, the order goes through the forward station; a site without one needs you on foot
        alignas(32) double at[4] = {};
        Ref r;
        if (!OnFoot(s) && Station && GetRef(s, r)) { at[0] = r.x; at[2] = r.z; if (!Station(s, at, 0)) snprintf(out, n, "get out of the machine first (this site has no forward station)"); }
        return;
    }
    uintptr_t m = Mach(s, i);
    Ref ref;
    if (!GetRef(s, ref)) { snprintf(out, n, "yours is on the site already"); return; }
    alignas(32) double ctr[4] = {};
    double dist = SafeCentre(m, ctr) ? std::hypot(ctr[0] - ref.x, ctr[2] - ref.z) : -1;
    char away[32] = "";
    if (dist >= 0) snprintf(away, sizeof away, ", %.0f m away", dist);
    if (ref.seated && ref.n == i) { snprintf(out, n, "you are in it"); return; }
    if (kind == 1 && OnAMachine(s, m)) { snprintf(out, n, "yours is on a machine already%s", away); return; }
    float ox = 0, oz = 0;
    if (PutNear(s, i, ref, ox, oz)) {
        snprintf(out, n, "yours was on the site: brought to you");
        Log("kit: %s was on the site already (%.0f m away): put down %s at (%.1f, %.1f)", Name(m).c_str(), dist,
            ref.seated ? "beside your machine" : "next to you", ox, oz);
    } else snprintf(out, n, "yours is on the site%s (no free spot near you)", away);
}
// "At the station" when yours of the row is already out on the site: the game keeps one of each of yours and sends no
// second, so yours is put down beside the forward station the way the game delivers there: 0xCC78A0 (site, const
// double pos[4], exclude) -> the forward station nearest pos (any distance; null: the site has none), 0xCC7DC0 (site,
// station, footprint, float* x, float* z, float* yaw) -> a free spot beside it (as the bring's place picker 0xCD8260
// calls them), then the game's put-down (what it carries goes with it). 1 moved, 0 none of yours out there (or no
// room: the spawner says why as usual), -1 it stays (out: why). Not one you sit in, nor an attachment on a machine.
int RestationBody(uintptr_t s, const char* row, const char* cls, int kind, char* out, size_t n) {
    Ref ref;
    const bool haveRef = GetRef(s, ref);
    if (Station && haveRef) {                             // no station: the game's order sent nothing for that
        alignas(32) double at[4] = { ref.x, 0, ref.z, 0 };
        if (!Station(s, at, 0)) { snprintf(out, n, "this site has no forward station (use Bring to me)"); return -1; }
    }
    if (kind == 2 || RoomSafe(s, cls)) return 0;
    uint64_t i = FindOwned(s, row);
    if (i == UINT64_MAX) return 0;
    uintptr_t m = Mach(s, i);
    if (haveRef && ref.seated && ref.n == i) { snprintf(out, n, "you are in it"); return -1; }
    if (kind == 1 && OnAMachine(s, m)) { snprintf(out, n, "yours is on a machine already"); return -1; }
    if (!Station || !Beside) { snprintf(out, n, "yours is on the site already"); return -1; }
    alignas(32) double pos[4] = {};                       // the station nearest you (else nearest the machine)
    if (haveRef) { pos[0] = ref.x; pos[2] = ref.z; }
    else if (!SafeCentre(m, pos)) { snprintf(out, n, "yours is on the site already"); return -1; }
    uintptr_t st = Station(s, pos, 0);
    if (!st) { snprintf(out, n, "this site has no forward station"); return -1; }
    Footprint f;
    float x = 0, z = 0, yaw = 0;
    if (!GetFoot(s, i, f) || !Beside(s, st, &f, &x, &z, &yaw, 1)) { snprintf(out, n, "yours is on the site (no free spot at the station)"); return -1; }
    float p[3] = { x, z, yaw };
    if (NotMine(s, i)) { snprintf(out, n, "someone else's game moves it now (who drives it, or the host)"); return -1; }
    if (!Put(s, i, 0, p, 1)) { snprintf(out, n, "yours is on the site (the game would not move it)"); return -1; }
    Log("kit: %s was out on the site: put down at the forward station (%.1f, %.1f)", Name(m).c_str(), x, z);
    return 1;
}
// ---- the game's send-back (the forward station board's "Send back"): 0x1040270 (site, const string& row, string* why)
// -> the machine's number, -1 not sent, -2 asked of the host. Its lookup of the row (0xCCDF30) knows the mods' rows
// (kit CAT_CMP). Asked first, so the spawner can say why: which of yours (0xCCDF30 (site, player, row) -> machine or -1)
// and the game's refusal (0x10294F0 (site, player, machine) -> "it is not yours on the site", ... or null).
using FindMineFn = int (*)(uintptr_t site, int player, const GStr* row);
using SendCheckFn = const char* (*)(uintptr_t site, int player, int machine);
using SendBackFn = int (*)(uintptr_t site, const GStr* row, void* why);
FindMineFn FindMine = nullptr; SendCheckFn SendCheck = nullptr; SendBackFn SendBackGame = nullptr;
bool IsOwned(uintptr_t s, const char* row);
bool Claim(uintptr_t s, uint64_t i);
void OwnersLog(uintptr_t s, uint64_t i, const char* row);
bool SendBackBody(uintptr_t s, const char* row, char* out, size_t n) {
    GStr g{ row, strlen(row) };
    int player = At<int>(s + B->player);
    int i = FindMine(s, player, &g);
    if (i < 0 && IsOwned(s, row)) {                      // yours, spawned without the game's owner bytes: claim it
        uint64_t k = FindOwned(s, row);
        if (k != UINT64_MAX) { Claim(s, k); i = FindMine(s, player, &g); }
        if (i < 0) OwnersLog(s, k, row);
    }
    if (i < 0) { snprintf(out, n, "none of yours is on the site"); return false; }
    Ref ref;
    if (GetRef(s, ref) && ref.seated && ref.n == (uint64_t)i) { snprintf(out, n, "get out of it first"); return false; }
    if (const char* why = SendCheck(s, player, i)) { snprintf(out, n, "not sent back: %s", why); return false; }
    std::string nm = Name(Mach(s, (uint64_t)i));
    int r = SendBackGame(s, &g, nullptr);
    if (r == -2) { snprintf(out, n, "asked the host to send it back"); return true; }
    if (r < 0) { snprintf(out, n, "the game would not send it back"); return false; }
    snprintf(out, n, "sent back to your depot");
    Log("kit: %s (%s) sent back", nm.c_str(), row);
    return true;
}

// ---- another one of a row, as many as you like ("Bring to me" again when yours is already beside you). The game keeps
// one of each of yours, so the next is spawned the way the kit spawns its trailers: the row's class named <row>_<N> (the
// first free N; use the request's supported name length), the mods' files picked by that name as for one loaded from a
// save, then put down next to you (or beside your machine) and made yours. 1 spawned (made = its name), 0 not asked for
// (none of yours out, or yours is not near you: bring that one first), -1 not spawned (out: why).
constexpr double kNearYou = 30.0;
int SpawnBeside(uintptr_t s, const char* row, const char* cls, const Ref& ref, bool rowName, char* made, size_t mn, char* out, size_t n, bool claim = true);
int AnotherBody(uintptr_t s, const char* row, const char* cls, char* made, size_t mn, char* out, size_t n) {
    uint64_t i = FindOwned(s, row);
    if (i == UINT64_MAX) return 0;
    Ref ref;
    if (!GetRef(s, ref)) return 0;
    alignas(32) double c[4] = {};
    const bool inIt = ref.seated && ref.n == i;
    if (!inIt && (!SafeCentre(Mach(s, i), c) || std::hypot(c[0] - ref.x, c[2] - ref.z) > kNearYou)) return 0;
    return SpawnBeside(s, row, cls, ref, false, made, mn, out, n);
}
// a new one of the row spawned the way the kit spawns its trailers (the row's class, the mods' files picked by its
// name as for one loaded from a save), put down next to you or beside your machine and made yours. Named the row itself
// when rowName and that is free, else <row>_<N> (the first free N; subject to the build's limit). 1 (made = its name),
// -1 (out: why)
int SpawnBeside(uintptr_t s, const char* row, const char* cls, const Ref& ref, bool rowName, char* made, size_t mn, char* out, size_t n, bool claim) {
    if (net::Online(s)) { *made = 0; return NativeBeside(s, row, out, n); }
    size_t clen = cls ? strlen(cls) : 0;
    // The short storage in a game string is 15 bytes. Longer Workshop IDs
    // need the game's allocator because the factory can move the string.
    const size_t maxID = S3Of(B) && B->strdtor ? 63 : 15;
    if (!clen || clen > maxID) { snprintf(out, n, "step out to order this machine"); return -1; }
    if (RoomSafe(s, cls)) { snprintf(out, n, "no room, the site has its 16 buckets and beds"); return -1; }
    char name[64] = "";
    if (rowName && strlen(row) <= maxID && ByName(s, row) == UINT64_MAX) snprintf(name, sizeof name, "%s", row);
    for (int k = 2; k < 100 && !*name; k++) {
        char t[64];
        int len = snprintf(t, sizeof t, "%s_%d", row, k);
        if (len < 0 || size_t(len) > maxID) break;
        if (ByName(s, t) == UINT64_MAX) memcpy(name, t, (size_t)len + 1);
    }
    if (!*name) { snprintf(out, n, "no free name for another copy"); return -1; }
    const size_t len = strlen(name);
    float side = 6.0f;
    if (ref.seated) { Footprint v; if (GetFoot(s, ref.n, v)) side += v.Radius(); }
    float rx = std::cos(ref.yaw), rz = -std::sin(ref.yaw);
    alignas(16) uint8_t req[kRequest] = {};
    alignas(16) uint8_t res[0x200] = {};
    auto assign = [&](size_t off, const char* src, size_t count) {
        uint8_t* str = req + off;
        void* data = str + 16;
        if (count > 15) {
            using Alloc = void* (*)(size_t);
            data = reinterpret_cast<Alloc>(g_ib + S3Of(B)->alloc)(count+1);
            memcpy(str+16, &count, sizeof count);
        }
        memcpy(data, src, count+1);
        memcpy(str, &data, sizeof data);
        memcpy(str+8, &count, sizeof count);
    };
    assign(B->boKind, cls, clen);
    assign(B->boName, name, len);
    *(float*)(req + B->boX) = (float)ref.x + rx * side;
    *(float*)(req + B->boZ) = (float)ref.z + rz * side;
    req[B->boOrigin] = 2;
    Spawn(res, s, req);                                  // the limit as mod_loader.ini has it
    if (maxID > 15) {
        using Destroy = void (*)(uintptr_t);
        auto release = reinterpret_cast<Destroy>(g_ib+B->strdtor);
        release(uintptr_t(req+B->boName));
        release(uintptr_t(req+B->boKind));
    }
    uint64_t k = ByName(s, name);
    if (k == UINT64_MAX) { snprintf(out, n, "the game would not spawn it (the game's log says why)"); Log("kit: %s (a %s) not spawned: the game refused it", name, cls); return -1; }
    float ox = 0, oz = 0;
    if (PutNear(s, k, ref, ox, oz)) Log("kit: %s spawned as %s, put down %s at (%.1f, %.1f)", row, name, ref.seated ? "beside your machine" : "next to you", ox, oz);
    else Log("kit: %s spawned as %s, stays where it appeared (no free spot near you)", row, name);
    if (claim) Claim(s, k);
    snprintf(made, mn, "%s", name);
    return 1;
}
// "Bring to me" while you sit in a machine. The game refuses its own order then ("step out of the seat first", the one
// to the station too), so the kit brings it: yours of the row out on the site is put down beside your machine, else a
// new one is spawned there and made yours, as the game's order would. 1 done (out: what happened, made: a new one's
// name), 0 you are on foot (the game's order), -1 not done (out: why)
int SeatedBody(uintptr_t s, const char* row, const char* cls, int kind, char* made, size_t mn, char* out, size_t n) {
    if (OnFoot(s)) return 0;
    Ref ref;
    if (!GetRef(s, ref) || !ref.seated) return 0;
    // a trailer: any number of them, so always a new one (the game's order would send a new one too)
    uint64_t i = kind == 2 ? UINT64_MAX : FindOwned(s, row);
    if (i != UINT64_MAX) {
        uintptr_t m = Mach(s, i);
        if (ref.n == i) { snprintf(out, n, "you are in it"); return -1; }
        if (kind == 1 && OnAMachine(s, m)) { snprintf(out, n, "yours is on a machine already"); return -1; }
        float ox = 0, oz = 0;
        if (net::Online(s) && !net::SimulatedHere(s, i)) { snprintf(out, n, "yours is out on the site (in a session the host's game moves it: send it back first)"); return -1; }
        if (!PutNear(s, i, ref, ox, oz)) { snprintf(out, n, "yours is on the site (no free spot beside your machine)"); return -1; }
        Log("kit: %s was on the site: put down beside %s at (%.1f, %.1f)", Name(m).c_str(), Name(ref.m).c_str(), ox, oz);
        snprintf(out, n, "yours was on the site \xC2\xB7 beside you now");
        return 1;
    }
    const int r = SpawnBeside(s, row, cls, ref, true, made, mn, out, n);
    if (r > 0) snprintf(out, n, "brought beside you");
    return r;
}
// ---- yours: the site's owned set, a std::set<std::string> of catalog rows at site+0x11348 (header +0x11350, count
// +0x11370): what the forward station's board lists under YOURS (bring out, send back) and the site's save keeps.
// 0xCCB230 (site, const string& row, bool announce, int player) makes a row yours (a catalog row the game ships; quiet
// with announce 0, player -1); 0x12E3EA0 (set, ptr, len) finds a row (-> the header when not there). The game takes a
// row out of the set as at 0x12FECC3: 0x1B35EF0 (node, header) unlinks the node, 0x1AF9CD0 destroys its name (+0x20),
// 0x1B43BE0 frees the node (0x40 bytes), the count goes down.
using OwnFn = void (*)(uintptr_t site, const void* row, bool announce, int player);
using SetFindFn = uintptr_t (*)(uintptr_t set, const char* p, uint64_t n);
using UnlinkFn = uintptr_t (*)(uintptr_t node, uintptr_t header);
using StrDtorFn = void (*)(uintptr_t str);
OwnFn OwnGame = nullptr; SetFindFn SetFind = nullptr; UnlinkFn Unlink = nullptr; StrDtorFn StrDtor = nullptr;
uintptr_t OwnedSet(uintptr_t s) { return site_field::Where(s, B->owned); }
bool IsOwned(uintptr_t s, const char* row) {
    const uintptr_t set = OwnedSet(s);
    return set && SetFind(set, row, strlen(row)) != set + 8;
}
// a catalog row's two kind bytes as one: 0x100 machine, 0x101 attachment, 0x102 trailer
uint16_t RowType(const uint8_t* r) { return uint16_t(r[B->rowKind] | r[B->rowSold] << 8); }
// Staging3 tracks workshop items on the site, but its stock unlock routine
// skips them. Only add verified local player machines to this site's board.
// Do not edit the global logbook or infer ownership from a name alone.
const char* LocalModRow(uintptr_t s, const std::string& name) {
    if (!S3Of(B) || net::Online(s) || At<uint8_t>(s + S3Of(B)->online) || name.empty()) return nullptr;
    const uint8_t* rows = nullptr; uint32_t stock = 0;
    const uint32_t count = kit::bring::Catalog(&rows, &stock);
    if (!rows || !stock || count <= stock) return nullptr;
    std::string item = name.compare(0, 10, "delivered_") == 0 ? name.substr(10) : name;
    const char* candidate = nullptr;
    for (uint32_t i = stock; i < count; ++i) {
        const auto r = rows + B->rowSize * i;
        const auto kind = RowType(r);
        if (kind != 0x100 && kind != 0x102) continue;
        const char* id = *(const char* const*)r;
        if (!id || !*id) continue;
        if (item == id) return id;
        if (IsRow(item, id)) candidate = id;
    }
    return candidate;
}
using InsertRow = void (*)(uintptr_t, const GStr*);
InsertRow InsertLocal = nullptr;

// On staging4 the unlock inlines the node copy. Use the game's unique-position lookup and
// tree insertion, and its allocator for both the node and any long name. Unown frees both.
void InsertLocal4(uintptr_t set, const GStr* key) {
    if (!B->locate || !B->nodeInsert || !B->alloc) return;
    struct Position { uintptr_t existing, parent; } pos{};
    using Locate = Position* (*)(Position*, uintptr_t, const char*, uint64_t);
    using Insert = void (*)(bool, uintptr_t, uintptr_t, uintptr_t);
    using Alloc = void* (*)(size_t);
    const auto alloc = reinterpret_cast<Alloc>(g_ib + S3Of(B)->alloc);
    reinterpret_cast<Locate>(g_ib + B->locate)(&pos, set, key->p, key->n);
    if (!pos.parent || pos.existing) return;
    const uintptr_t head = set + 8;
    bool left = pos.parent == head;
    if (!left) {
        const auto parent = At<GStr>(pos.parent + 0x20);
        const int cmp = memcmp(key->p, parent.p, std::min(key->n, parent.n));
        left = cmp < 0 || (!cmp && key->n < parent.n);
    }
    static_assert(sizeof(NStr) == 0x20);
    const auto node = reinterpret_cast<uintptr_t>(alloc(0x40));
    auto& name = *reinterpret_cast<NStr*>(node + 0x20);
    name.n = key->n;
    char* text = name.buf;
    if (name.n >= sizeof name.buf) {
        text = static_cast<char*>(alloc(name.n + 1));
        memcpy(name.buf, &name.n, sizeof name.n);
    }
    memcpy(text, key->p, name.n + 1);
    name.p = text;
    reinterpret_cast<Insert>(g_ib + B->nodeInsert)(left, node, pos.parent, head);
    ++*reinterpret_cast<uint64_t*>(set + 0x28);
}
bool RegisterLocal(uintptr_t s, const char* row) {
    if (!S3Of(B) || !SetFind || !FindMine || !row || net::Online(s)) return false;
    if (IsOwned(s, row)) return true;
    const int player = At<int>(s+B->player);
    if (player != 0 || !InsertLocal) return false;
    GStr g{row, strlen(row)};
    const int i = FindMine(s, player, &g);
    if (i < 0 || uint64_t(i) >= Count(s) || !Mach(s, i)) return false;
    auto st = At<uint8_t*>(s+B->state), ow = At<uint8_t*>(s+B->owner);
    if (!st || !ow || Len(s+B->state,1) <= uint64_t(i) || Len(s+B->owner,1) <= uint64_t(i) ||
        st[i]!=2 || ow[i]!=player+1) return false;
    const char* found = LocalModRow(s, Name(Mach(s, i)));
    if (!found || strcmp(found,row)) return false;
    // Insert only after checking the delivered machine against the local catalog.
    InsertLocal(OwnedSet(s), &g);
    const bool ok = IsOwned(s,row);
    Log("kit: local station registration %s, machine %d, owner %d: %s",row,i,player+1,ok?"verified":"failed");
    return ok;
}
bool OwnBody(uintptr_t s, const char* row) {
    if (IsOwned(s, row)) return true;
    if (GuestSkips(s, "making a row yours")) return false;
    GStr g{ row, strlen(row) };
    // The staging4 unlock takes a string_view (length first). Orders and delivery still take strings.
    if (Staging4(B)) {
        struct View { uint64_t n; const char* p; } view{g.n, g.p};
        OwnGame(s, &view, false, -1);
    } else OwnGame(s, &g, false, -1);
    bool ok = IsOwned(s, row);
    if (!ok && LocalModRow(s,row)) {
        // The on-foot station order can precede the spawn. Claim retries it.
        if (RegisterLocal(s,row)) return true;
        Log("kit: %s awaiting a confirmed local owner before station registration",row);
        return false;
    }
    Log(ok ? "kit: %s is yours now (the forward station's board lists it)" : "kit: %s could not be made yours (the game does not ship it)", row);
    return ok;
}
bool Unown(uintptr_t s, const char* row) {
    if (GuestSkips(s, "taking a row off the board")) return false;
    const uintptr_t set = OwnedSet(s);
    if (!set) return false;
    const uintptr_t head = set + 8, node = SetFind(set, row, strlen(row));
    if (node == head || !node) return false;
    uintptr_t z = Unlink(node, head);
    StrDtor(z + 0x20);
    Free((void*)z, 0x40);
    *(uint64_t*)(set + 0x28) -= 1;
    return true;
}
// A machine the game counts as yours on the site: per machine index, state [site+0x15650][i] == 2 and owner
// [site+0x15668][i] == player + 1 (0xCCA5D0, which finds yours of a row past the stock 40; the spawn 0x102DDD0 sets
// the state from its order, 0x1029EF0 the owner). The kit's spawns of mods' rows come without them, so the game's
// send-back (and the board) did not see them as yours: Claim sets both (in bounds of the two byte vectors).
bool Claim(uintptr_t s, uint64_t i) {
    if (GuestSkips(s, "claiming a machine")) return false;
    const int player = At<int>(s + B->player);
    uint8_t *st = At<uint8_t*>(s + B->state), *ste = st + Len(s + B->state, 1);
    uint8_t *ow = At<uint8_t*>(s + B->owner), *owe = ow + Len(s + B->owner, 1);
    if (!st || !ow || ste < st || owe < ow || i >= (uint64_t)(ste - st) || i >= (uint64_t)(owe - ow) || player < 0 || player > 250) {
        Log("kit: machine %llu (%s) not claimed: state bytes %lld, owner bytes %lld, player %d", (unsigned long long)i,
            Name(Mach(s, i)).c_str(), st ? (long long)(ste - st) : -1, ow ? (long long)(owe - ow) : -1, player);
        return false;
    }
    if (!Mach(s,i) || (ow[i] && ow[i] != uint8_t(player+1))) return false;
    if (S3Of(B) && st[i]!=2 && LocalModRow(s,Name(Mach(s,i)))) return false;
    if (st[i] != 2 || ow[i] != (uint8_t)(player + 1)) {
        Log("kit: %s made yours on the site (state %u -> 2, owner %u -> %d)", Name(Mach(s, i)).c_str(), st[i], ow[i], player + 1);
        st[i] = 2; ow[i] = (uint8_t)(player + 1);
    }
    // what the game hung on it at spawn (a hook truck's body, <name>_tipper, seated in its hook) is yours with it: the
    // save keeps a machine with no owner only while it rides on one ("its player gone: set it down first")
    uintptr_t m = Mach(s, i);
    const std::string nm = Name(m);
    if (const char* row = LocalModRow(s, nm)) RegisterLocal(s,row);
    for (uint64_t j = 0, c = Count(s); m && !nm.empty() && j < c; j++) {
        uintptr_t x = Mach(s, j);
        if (!x || j == i || j >= (uint64_t)(ste - st) || j >= (uint64_t)(owe - ow)) continue;
        if (ow[j] && (ow[j] != uint8_t(player+1) || st[j] == 2)) continue;
        const std::string o = Name(x);
        if (o.size() <= nm.size() + 1 || o.compare(0, nm.size(), nm) != 0 || o[nm.size()] != '_') continue;
        if (o[nm.size() + 1] >= '0' && o[nm.size() + 1] <= '9') continue;         // dozer_2: a machine of its own
        if (!HasPtr(x, m) || !HasPtr(m, x)) continue;                          // dozer_large: not on it
        Log("kit: %s (on %s) made yours with it", o.c_str(), nm.c_str());
        st[j] = 2; ow[j] = (uint8_t)(player + 1);
    }
    return true;
}
// every 10 s: what rides on a machine of yours (a hook truck's body) is yours too, also in saves from before this
uint32_t g_sweepAt = 0;
void SweepBody(uintptr_t s) {
    const uint32_t t = Tick(s);
    if ((uint32_t)(t - g_sweepAt) < 600) return;          // (a site loaded at an earlier tick sweeps at once)
    g_sweepAt = t;
    if (!net::IsHost(s)) return;                          // the host's game keeps who owns what
    const int player = At<int>(s + B->player);
    uint8_t *st = At<uint8_t*>(s + B->state), *ste = st + Len(s + B->state, 1);
    uint8_t *ow = At<uint8_t*>(s + B->owner), *owe = ow + Len(s + B->owner, 1);
    if (!st || !ow || ste < st || owe < ow || player < 0 || player > 250) return;
    const uint64_t c = std::min<uint64_t>(Count(s), (uint64_t)std::min(ste - st, owe - ow));
    for (uint64_t i = 0; i < c; i++) if (st[i] == 2 && ow[i] == (uint8_t)(player + 1) && Mach(s, i)) Claim(s, i);
}
// what the game's ownership bytes say, for a send-back that found none of yours (and the "owners" test verb)
void OwnersLog(uintptr_t s, uint64_t k, const char* row) {
    const int player = At<int>(s + B->player);
    uint8_t *st = At<uint8_t*>(s + B->state), *ste = st + Len(s + B->state, 1);
    uint8_t *ow = At<uint8_t*>(s + B->owner), *owe = ow + Len(s + B->owner, 1);
    long long ns = st ? (long long)(ste - st) : -1, no = ow ? (long long)(owe - ow) : -1;
    Log("kit: owners for %s: player %d, %llu machines, state bytes %lld, owner bytes %lld, machine %lld", row ? row : "-",
        player, (unsigned long long)Count(s), ns, no, k == UINT64_MAX ? -1LL : (long long)k);
    for (uint64_t i = 0, c = Count(s); i < c; i++) {
        uintptr_t m = Mach(s, i); if (!m) continue;
        Log("kit:   %3llu %-24s state %d owner %d", (unsigned long long)i, Name(m).c_str(),
            (long long)i < ns ? st[i] : -1, (long long)i < no ? ow[i] : -1);
    }
}
// the spawner's Remove: yours of this row on the site goes back (the game's send-back), then the row is no longer
// yours (off the board; the site's next save keeps it so). One spawned before it was yours is made yours first, so
// the game sends it back.
// a machine Remove sent off the site: the game takes yours away at once, but the site's own (the ones a site starts
// with) it puts back at once as a new machine of the same name (d688: "remove: compactor, the site's own, away", and
// the board still lists it on the site). So it is looked for by name, not by pointer: there right after the send-back,
// or back within a few seconds, means it stays (a passing note says so)
struct RemoveCheck { bool on = false; std::string name, row; uint32_t until = 0; };
RemoveCheck g_rm;
bool OnSite(uintptr_t s, const std::string& name) { return !name.empty() && ByName(s, name.c_str()) != UINT64_MAX; }
bool RemoveBody(uintptr_t s, const char* row, char* out, size_t n) {
    GStr g{ row, strlen(row) };
    const int player = At<int>(s + B->player);
    const bool was = IsOwned(s, row);
    bool tmp = false, still = false;
    int i = FindMine(s, player, &g);
    if (i < 0) {                                         // one spawned before the spawner made them yours
        uint64_t k = FindOwned(s, row);
        if (k != UINT64_MAX) {
            if (!was) tmp = OwnBody(s, row);
            Claim(s, k);
            i = FindMine(s, player, &g);
        }
    }
    auto undo = [&] { if (tmp) Unown(s, row); };
    if (i >= 0) {
        Ref ref;
        if (GetRef(s, ref) && ref.seated && ref.n == (uint64_t)i) { undo(); snprintf(out, n, "get out of it first"); return false; }
        if (const char* why = SendCheck(s, player, i)) { undo(); snprintf(out, n, "not removed: %s", why); return false; }
        uintptr_t mp = Mach(s, (uint64_t)i);
        std::string nm = Name(mp);
        int r = SendBackGame(s, &g, nullptr);
        if (r == -2) { snprintf(out, n, "asked the host to send it back (only the host can remove machines)"); return false; }
        if (r < 0) { undo(); snprintf(out, n, "the game would not take it off the site"); return false; }
        Log("kit: %s (%s) sent back to be removed", nm.c_str(), row);
        still = OnSite(s, nm);
        if (still) Log("kit: %s stayed on the site after Remove: the game keeps the site's own machines (only no longer yours)", nm.c_str());
        else { g_rm.on = true; g_rm.name = nm; g_rm.row = row; g_rm.until = Tick(s) + 60 * 3; }   // back in a moment?
    }
    bool gone = Unown(s, row);
    if (i < 0 && !gone) { snprintf(out, n, "none on the site and not yours"); return false; }
    snprintf(out, n, i < 0 ? "no longer yours (off the board)" :
                     still ? "no longer yours, but it stays: the game keeps the machines a site starts with" :
                             "removed: off the site and no longer yours");
    Log("kit: %s is no longer yours (removed with the spawner)", row);
    return true;
}
// ---- several of a kind (kSeveral)
using RefuseFn = const char* (*)(uintptr_t site, int player, const GStr* row);
using VehiclesFn = int (*)(uintptr_t site);
using FeeFn = double (*)(uintptr_t site, const GStr* row);
using ChargeFn = void (*)(uintptr_t site, double fee, const GStr* row);
using MakeFn = int (*)(uintptr_t site, const GStr* row);
using GiveFn = void (*)(uintptr_t site, uint64_t machine, int player);
using SendOneFn = int (*)(uintptr_t site, int machine, void* why);
RefuseFn Refuse = nullptr; VehiclesFn Vehicles = nullptr; FeeFn Fee = nullptr; ChargeFn Charge = nullptr;
MakeFn Make = nullptr; GiveFn Give = nullptr; SendOneFn SendOne = nullptr; RowOfFn RowOf = nullptr;
int g_maxVehicles = 0;
bool SeveralOk() { return g_maxVehicles > 0; }
void InitSeveral(const Build& b) {
    g_maxVehicles = 0;
    if (!SevOf(&b)) return;
    if (!b.refuse || !b.count || !b.fee || !b.charge || !b.make || !b.give || !b.sendOne || !b.rowof || !b.max || !StrDtor || !SendCheck)
        return;                                           // the list's line or the send-back's says which
    Refuse = (RefuseFn)(g_ib + b.refuse); Vehicles = (VehiclesFn)(g_ib + b.count); Fee = (FeeFn)(g_ib + b.fee);
    Charge = (ChargeFn)(g_ib + b.charge); Make = (MakeFn)(g_ib + b.make); Give = (GiveFn)(g_ib + b.give);
    SendOne = (SendOneFn)(g_ib + b.sendOne); RowOf = (RowOfFn)(g_ib + b.rowof);
    g_maxVehicles = b.max;
}
// a string the game writes its reason in; its long text is the game's own allocation
struct Reason {
    NStr s{};
    Reason() { s.p = s.buf; }
    ~Reason() { if (s.p != s.buf && StrDtor) StrDtor((uintptr_t)&s); }
    Reason(const Reason&) = delete; Reason& operator=(const Reason&) = delete;
    void Get(char* out, size_t n, const char* other) const {
        if (s.p && s.n && s.n < 400) snprintf(out, n, "%.*s", (int)s.n, s.p); else snprintf(out, n, "%s", other);
    }
};
bool IsMineNow(uintptr_t s, uint64_t i) {                 // the owner byte: 0 the site's, else the player + 1
    const auto ow = At<const uint8_t*>(s + B->owner);
    return ow && i < Len(s + B->owner, 1) && ow[i] == uint8_t(At<int>(s + B->player) + 1);
}
bool MatchesRow(uintptr_t s, uint64_t i, const char* row) {
    const GStr r = RowName(RowOf(s, i));
    return r.p && r.n == strlen(row) && !memcmp(r.p, row, r.n);
}
// put down beside the forward station nearest you
bool PutAtStation(uintptr_t s, uint64_t i, const Ref& ref) {
    if (!Station || !Beside || NotMine(s, i)) return false;
    alignas(32) double pos[4] = { ref.x, 0, ref.z, 0 };
    const uintptr_t st = Station(s, pos, 0);
    if (!st) return false;
    Footprint f{}; float x = 0, z = 0, yaw = 0;
    if (!GetFoot(s, i, f) || !Beside(s, st, &f, &x, &z, &yaw, 1)) return false;
    float p[3] = { x, z, yaw };
    return Put(s, i, 0, p, 1);
}
// One more of a row, by the game's rules: 1 it is here (or asked of the host), -1 out says why not.
int DeliverBody(uintptr_t s, const char* row, bool station, char* out, size_t n) {
    const NStr r = [&] { NStr t{}; t.p = row; t.n = strlen(row); return t; }();
    const GStr g{ row, strlen(row) };
    Ref ref;
    if (!GetRef(s, ref)) { snprintf(out, n, "nobody to bring it to"); return -1; }
    if (station && Station) {
        alignas(32) double at[4] = { ref.x, 0, ref.z, 0 };
        if (!Station(s, at, 0)) { snprintf(out, n, "this site has no forward station (use Bring to me)"); return -1; }
    }
    const int player = At<int>(s + B->player);
    const double fee = Fee(s, &g);
    int k = -1;
    const char* fallback = nullptr;
    bool atStation = false;
    if (!ref.seated) {
        const uint32_t rva = net::SpawnBesideRva();
        if (!rva) { snprintf(out, n, "the game's delivery was not found on this build"); return -1; }
        // The game tries the forward station first even for "Bring to me" on foot (public 27535554 and staging4).
        // Its other flag is dirtbike-only. Keep the game's paid order, then move only its new local slot.
        const bool nearPlayer = !station && !net::Online(s);
        std::vector<uint8_t> occupied;
        if (nearPlayer) {
            occupied.resize(Count(s));
            for (size_t i = 0; i < occupied.size(); ++i) occupied[i] = Mach(s, i) != 0;
        }
        Reason why;
        k = ((NativeBesideFn)(g_ib + rva))(s, &r, &why.s, 0);
        if (k == -2) { snprintf(out, n, "asked the host for it"); return 1; }
        if (k < 0) { why.Get(out, n, "the game would not deliver it"); return -1; }
        if (nearPlayer) {
            float x = 0, z = 0;
            alignas(32) double at[4] = {};             // the getter writes four
            const bool close = Mach(s, k) && SafeCentre(Mach(s, k), at) && std::hypot(at[0] - ref.x, at[2] - ref.z) <= kNearYou;
            if (close) { x = float(at[0]); z = float(at[2]); }
            else if ((size_t(k) < occupied.size() && occupied[k]) || !Mach(s, k) || !IsMineNow(s, k) || !MatchesRow(s, k, row))
                fallback = "new machine unconfirmed, left at delivery spot";
            else if (!PutNear(s, k, ref, x, z))
                fallback = "no clear spot nearby, left at delivery spot";
            Log("kit: bring %s slot %d near (%.1f, %.1f): %s (%.1f, %.1f)", row, k, ref.x, ref.z,
                fallback ? fallback : close ? "already there" : "put down", x, z);
        } else if (!station) {                            // online the game's own spot stays: say where it is
            alignas(32) double at[4] = {};             // the getter writes four
            if (Mach(s, k) && SafeCentre(Mach(s, k), at) && std::hypot(at[0] - ref.x, at[2] - ref.z) > kNearYou)
                fallback = "delivered at the station";
        }
    } else {
        // from a seat the game only says "step out of the seat first": its own steps, put down beside your machine
        if (net::Online(s)) { snprintf(out, n, "get out of the machine first"); return -1; }
        if (const char* no = Refuse(s, player, &g)) { snprintf(out, n, "%s", no); return -1; }
        k = Make(s, &g);
        if (k < 0 || !Mach(s, k)) { snprintf(out, n, "this machine cannot be spawned"); return -1; }
        float ox = 0, oz = 0;
        // Remember which placement succeeded, including a fallback in either direction.
        if (station) atStation = PutAtStation(s, k, ref);
        const bool nearby = !atStation && PutNear(s, k, ref, ox, oz);
        if (!station && !nearby) atStation = PutAtStation(s, k, ref);
        Give(s, (uint64_t)k, player);
        if (!atStation && !nearby) {                                      // no ground for it: off the site again, nothing charged
            SendOne(s, k, nullptr);
            snprintf(out, n, "no flat, clear ground for it beside your machine");
            return -1;
        }
        Charge(s, fee, &g);
    }
    if (station && !ref.seated) atStation = Mach(s, k) && PutAtStation(s, k, ref);
    char cost[32] = "";
    if (fee > 0) snprintf(cost, sizeof cost, " \xC2\xB7 $%.0f", fee);
    const char* placed = atStation
        ? (station ? "waiting at the station" : "no clear spot nearby, delivered at the station")
        : (station ? "no room at the station, beside you" : "delivered beside you");
    snprintf(out, n, "%s%s", fallback ? fallback : placed, cost);
    Log("kit: %s delivered as machine %d (%s)%s, $%.2f, %d of %d vehicles", row, k, Mach(s, k) ? Name(Mach(s, k)).c_str() : "-",
        atStation ? " to the station" : "", fee, Vehicles(s), g_maxVehicles);
    return 1;
}
// yours of the row nearest you that the game would send back; -1 none (out: why)
int NearestOf(uintptr_t s, const char* row, char* out, size_t n) {
    Ref ref; const bool here = GetRef(s, ref);
    const int player = At<int>(s + B->player);
    int best = -1; double bestAt = 1e30; const char* no = nullptr; bool inIt = false;
    for (uint64_t i = 0, c = Count(s); i < c; i++) {
        const uintptr_t m = Mach(s, i);
        if (!m) continue;
        if (!IsMineNow(s, i) || !MatchesRow(s, i, row)) continue;
        if (here && ref.seated && ref.n == i) { inIt = true; continue; }
        if (const char* w = SendCheck(s, player, (int)i)) { no = w; continue; }
        alignas(32) double c4[4] = {};
        const double d = here && SafeCentre(m, c4) ? std::hypot(c4[0] - ref.x, c4[2] - ref.z) : 1e29;
        if (best < 0 || d < bestAt) { best = (int)i; bestAt = d; }
    }
    if (best < 0) snprintf(out, n, "%s", no ? no : inIt ? "get out of it first" : "none of yours is on the site");
    return best;
}
bool SendNearest(uintptr_t s, const char* row, char* out, size_t n) {
    const int i = NearestOf(s, row, out, n);
    if (i < 0) return false;
    const std::string nm = Name(Mach(s, i));
    Reason why;
    const int r = SendOne(s, i, &why.s);
    if (r == -2) { snprintf(out, n, "asked the host to send it back"); return true; }
    if (r < 0) { why.Get(out, n, "the game would not send it back"); return false; }
    snprintf(out, n, "the nearest one is sent back");
    Log("kit: %s (%s), machine %d, sent back", nm.c_str(), row, i);
    return true;
}
// Remove: the nearest one goes back; the row leaves the board with your last one
bool RemoveNearest(uintptr_t s, const char* row, char* out, size_t n) {
    char why[128] = "", other[128];
    const bool sent = SendNearest(s, row, why, sizeof why);
    if (sent && !net::IsHost(s)) { snprintf(out, n, "%s", why); return true; }
    if (NearestOf(s, row, other, sizeof other) >= 0 || (!sent && strcmp(why, "none of yours is on the site"))) {
        snprintf(out, n, "%s", why); return sent;
    }
    const bool gone = SetFind && IsOwned(s, row) && Unown(s, row);
    if (!sent && !gone) { snprintf(out, n, "none on the site and not yours"); return false; }
    snprintf(out, n, sent ? "removed: off the site and no longer yours" : "no longer yours (off the board)");
    return true;
}
bool LimitBody(uintptr_t s, int* count, int* max, double* fee) {
    *count = Vehicles(s); *max = g_maxVehicles; *fee = 0;
    const uint8_t* rows = nullptr; uint32_t stock = 0;
    const uint32_t c = kit::bring::Catalog(&rows, &stock);
    for (uint32_t k = 0; rows && k < c && k < stock; k++) {   // a dirt bike is free: the first row that costs something
        const char* id = *(const char* const*)(rows + k * B->rowSize);
        if (!id || RowType(rows + k * B->rowSize) != 0x100) continue;
        const GStr g{ id, strlen(id) };
        if ((*fee = Fee(s, &g)) > 0) break;
    }
    return true;
}
// the display name of a catalog row ("compactor" -> "Single drum roller")
std::string DisplayOf(const std::string& row) {
    const uint8_t* rows = nullptr; uint32_t stock = 0;
    uint32_t c = kit::bring::Catalog(&rows, &stock);
    for (uint32_t k = 0; rows && k < c; k++) {
        const char* nm = *(const char* const*)(rows + k * B->rowSize);
        const char* d = *(const char* const*)(rows + k * B->rowSize + B->rowShown);
        if (nm && d && row == nm) return d;
    }
    return row;
}
void RemoveCheckBody(uintptr_t s) {
    if (!g_rm.on) return;
    if (!OnSite(s, g_rm.name)) {
        if ((int32_t)(Tick(s) - g_rm.until) > 0) { Log("kit: %s is off the site", g_rm.name.c_str()); g_rm.on = false; }
        return;
    }
    g_rm.on = false;                                      // back on the site: the game put the site's own back
    std::string d = DisplayOf(g_rm.row);
    char t[160];
    snprintf(t, sizeof t, "%s stays: the game keeps the machines a site starts with (it is no longer yours)", d.c_str());
    ml::Toast(t);
    Log("kit: %s stayed on the site after Remove: the game keeps the site's own machines (only no longer yours)", g_rm.row.c_str());
}
}  // namespace kbr

bool kit::bring::Several() { return kbr::g_ok && kbr::SeveralOk(); }
int kit::bring::Deliver(std::uintptr_t site, const char* row, bool station, char* out, std::size_t n) {
    snprintf(out, n, "the delivery failed");
    if (!Several() || !site || !row) return -1;
    __try { return kbr::DeliverBody(site, row, station, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) { kbr::Log("kit: the delivery of %s failed", row); return -1; }
}
bool kit::bring::Limit(std::uintptr_t site, int* count, int* max, double* fee) {
    if (!Several() || !site) return false;
    __try { return kbr::LimitBody(site, count, max, fee); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool kit::bring::SendBack(std::uintptr_t site, const char* row, char* out, std::size_t n) {
    snprintf(out, n, "send back is not available in this game build");
    if (!kbr::g_ok || !site || !row || !kbr::SendBackGame) return false;
    __try { return kbr::SeveralOk() ? kbr::SendNearest(site, row, out, n) : kbr::SendBackBody(site, row, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(out, n, "send back failed"); return false; }
}

int kit::bring::Restation(std::uintptr_t site, const char* row, const char* cls, int kind, char* out, std::size_t n) {
    if (!kbr::g_ok || !site || !row || !kbr::SendBackGame) return 0;
    __try { return kbr::RestationBody(site, row, cls, kind, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
int kit::bring::Another(std::uintptr_t site, const char* row, const char* cls, char* made, std::size_t mn, char* out, std::size_t n) {
    if (!kbr::g_ok || !site || !row) return 0;
    __try { return kbr::AnotherBody(site, row, cls, made, mn, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(out, n, "spawning another one failed"); return -1; }
}
int kit::bring::Seated(std::uintptr_t site, const char* row, const char* cls, int kind, char* made, std::size_t mn, char* out, std::size_t n) {
    if (!kbr::g_ok || !site || !row) return 0;
    __try { return kbr::SeatedBody(site, row, cls, kind, made, mn, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(out, n, "bringing it failed"); return -1; }
}
bool kit::bring::Own(std::uintptr_t site, const char* row) {
    if (!kbr::g_ok || !site || !row || !kbr::OwnGame) return false;
    __try { return kbr::OwnBody(site, row); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void kit::bring::Claim(std::uintptr_t site, std::uint64_t from, std::uint64_t to) {
    if (!kbr::g_ok || !site) return;
    __try { for (std::uint64_t i = from; i < to; i++) kbr::Claim(site, i); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
bool kit::bring::ClaimRow(std::uintptr_t site, const char* row) {
    if (!kbr::g_ok || !site || !row) return false;
    __try { std::uint64_t k = kbr::FindOwned(site, row); return k != UINT64_MAX && kbr::Claim(site, k); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool kit::bring::Disown(std::uintptr_t site, const char* row) {
    if (!kbr::g_ok || !site || !row || !kbr::SetFind) return false;
    __try { return kbr::Unown(site, row); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool kit::bring::Owned(std::uintptr_t site, const char* row) {
    if (!kbr::g_ok || !site || !row || !kbr::SetFind) return false;
    __try { return kbr::IsOwned(site, row); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool kit::bring::Remove(std::uintptr_t site, const char* row, char* out, std::size_t n) {
    snprintf(out, n, "remove is not available in this game build");
    if (!kbr::g_ok || !site || !row || !kbr::SendBackGame || !kbr::OwnGame) return false;
    __try { return kbr::SeveralOk() ? kbr::RemoveNearest(site, row, out, n) : kbr::RemoveBody(site, row, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(out, n, "remove failed"); return false; }
}
std::uint64_t kit::bring::Machines(std::uintptr_t site) {
    if (!kbr::g_ok || !site) return UINT64_MAX;
    __try { return kbr::Count(site); } __except (EXCEPTION_EXECUTE_HANDLER) { return UINT64_MAX; }
}
namespace kbr {
bool NamesBody(uintptr_t s, char* out, size_t n) {
    size_t at = 0; out[0] = 0;
    for (uint64_t i = 0, c = Count(s); i < c; i++) {
        uintptr_t m = Mach(s, i); char nb[64];
        if (!m || !SafeName(m, nb, sizeof nb)) continue;
        int w = snprintf(out + at, n - at, "%s\n", nb);
        if (w < 0 || (size_t)w >= n - at) return false;
        at += (size_t)w;
    }
    return true;
}
}
bool kit::bring::Names(std::uintptr_t site, char* out, std::size_t n) {
    if (!kbr::g_ok || !site || !out || n < 2) return false;
    __try { return kbr::NamesBody(site, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool kit::bring::OnFoot(std::uintptr_t site) {
    if (!kbr::g_ok || !site) return false;
    __try { return kbr::OnFoot(site); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void kit::bring::Nothing(std::uintptr_t site, const char* row, const char* cls, int kind, char* out, std::size_t n) {
    snprintf(out, n, "the game did not send it (its note at the top says why)");
    if (!kbr::g_ok || !site || !row) return;
    __try { kbr::NothingBody(site, row, cls, kind, out, n); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

extern "C" uint32_t KitBeforeOrder(std::uintptr_t site, const char* row, uint32_t flags) {
    if (!kbr::g_ok || !site || !row) return flags;
    __try { return kbr::BeforeOrderBody(site, row, flags); } __except (EXCEPTION_EXECUTE_HANDLER) { return flags; }
}


namespace kbr {
// the station's order (the kit's F6 menu calls it the same way): (site, request) with the row's name at +0x00 (pointer,
// length), a second string at +0x20 (empty), +0x40 1 = bring, +0x42 1 = to the station; on its way here and now
using GameOrderFn = void (*)(uintptr_t site, void* req);
using CatalogFn = void* (*)(void* out);                  // -> { rows, count }: the station's catalog (stock rows, then the mods')
GameOrderFn GameOrder = nullptr; CatalogFn CatalogGame = nullptr;
uint32_t g_catStock = 0;
bool InitWith(uint8_t* ib, uint8_t* flag, kit::bring::LogFn log, const Build& b) {
    Log = log ? log : NoLog;
    g_ib = ib; B = &b;
    g_flag = flag ? flag : &g_noFlag;
    Foot = (FootFn)(ib + b.foot); Ring = (RingFn)(ib + b.ring); Put = (PutFn)(ib + b.put);
    Spawn = (SpawnFn)(ib + b.spawn); Rot = (RotFn)(ib + b.rot);
    Free = (FreeFn)(ib + b.free);
    if (b.findmine && b.sendback && b.sendcheck) {
        FindMine = (FindMineFn)(ib + b.findmine); SendCheck = (SendCheckFn)(ib + b.sendcheck);
        SendBackGame = (SendBackFn)(ib + b.sendback);
    }
    if (b.own && b.setfind && b.unlink && b.strdtor) {   // the set at site+owned, its count at +0x28
        OwnGame = (OwnFn)(ib + b.own); SetFind = (SetFindFn)(ib + b.setfind);
        Unlink = (UnlinkFn)(ib + b.unlink); StrDtor = (StrDtorFn)(ib + b.strdtor);
    }
    InsertLocal = nullptr;
    if (const Build* s3 = S3Of(&b))
        if (SetFind && FindMine && s3->ownSite && s3->insert)
            InsertLocal = reinterpret_cast<InsertRow>(ib + s3->insert);
    if (Staging4(&b) && b.alloc && SetFind && FindMine) InsertLocal = InsertLocal4;
    InitSeveral(b);
    // the routines must be what this was written against
    bool ok = b.foot && b.ring && b.put && b.spawn &&
              b.figure && b.rot && b.free;
    g_ok = ok;
    FootMode = b.footmode ? (FootModeFn)(ib + b.footmode) : nullptr;
    if (ok && b.station && b.beside && Is(b.pickA, "e8") && Is(b.pickB, "e8")) {
        Station = (StationFn)(ib + b.station); Beside = (BesideFn)(ib + b.beside);
    } else if (ok && b.station && b.beside && b.pickA && b.pickB)
        Log("kit: the game's forward-station place picker is not what was expected: \"At the station\" leaves yours where it is");
    PlaceAt = (PlaceAtFn)(ib + b.placeat); Ground = (GroundFn)(ib + b.ground);
    g_cmdOk = ok && b.placeat && b.ground;
    GameOrder = b.gameOrder ? (GameOrderFn)(ib + b.gameOrder) : nullptr;
    // the catalog: built once by the game (its stock rows, then one per mod item); the stock rows' size is the
    // mov r8d, <bytes> at catStockAt
    if (b.catalog && b.catStockAt) {
        CatalogGame = (CatalogFn)(ib + b.catalog);
        g_catStock = *(const uint32_t*)(ib + b.catStockAt + 2) / b.rowSize;
    }
    {
        char exe[MAX_PATH] = ""; GetModuleFileNameA(nullptr, exe, MAX_PATH);
        std::string d = exe; d = d.substr(0, d.find_last_of("\\/") + 1);
        g_cmdPath = d + "mods\\kit_cmd.txt";
    }
    return ok;
}

// What the loader reads or writes by these rows ends inside `room` bytes; else one line, and the part is off.
struct Field { const char* name; uint32_t at, size; };
bool Fits(const char* part, std::initializer_list<Field> fields, uint32_t room, kit::bring::LogFn log) {
    for (const Field& f : fields)
        if (f.size > room || f.at > room - f.size) {
            log("%s: off, %s in the list for this build of the game does not fit", part, f.name);
            return false;
        }
    return true;
}

// Every number out of the list; one line for each part of the spawner that a missing one switches off.
void FromList(kit::bring::LogFn log) {
    Build& b = g_list;
    b = Build{};
    // A list says "not there" both for a game without the limit and for one whose routines were not found: only a game
    // known to be older than the limit may go without them. Never free copies past the game's limit. The number in the
    // game's own text is the same on every version ("0.2.0"), so the two older games are known by their id.
    const std::string& id = mods::GameId();
    b.several = id != "a6b08be93651" && id != "6b14b4017d86";   // 27427751, 27489676
    b.order = numbers::Object("site.order_busy", "site.order", "order.busy");
    b.owned = numbers::Object("site.owned", "site.company", "company.owned");
    bool core = numbers::Part("the spawner",
        { { "site.machines", &b.mach }, { "site.seat", &b.seat }, { "site.seat_gen", &b.player }, { "site.first_walker", &b.walkers },
          { "site.tick", &b.tick }, { "site.walkers", &b.avatars }, { "site.control", &b.control }, { "site.reach", &b.reach },
          { "site.state", &b.state }, { "site.machine_owners", &b.owner }, { "player.heading", &b.heading },
          { "machine.footprint", &b.foot }, { "place.ring", &b.ring }, { "machine.put_down", &b.put }, { "machine.spawn", &b.spawn },
          { "figure.pos", &b.figure }, { "walkers.cur", &b.cur }, { "walkers.finish", &b.fin }, { "build_order.kind", &b.boKind },
          { "build_order.name", &b.boName }, { "build_order.x", &b.boX }, { "build_order.z", &b.boZ },
          { "build_order.origin", &b.boOrigin }, { "machine.rotation", &b.rot }, { "mem.free", &b.free },
          { "footprint.list", &b.footList } }, log) &&
        Fits("the spawner", { { "footprint.list", b.footList, uint32_t{ 3 * sizeof(void*) } } }, kFootRoom, log) &&
        Fits("the spawner", { { "build_order.kind", b.boKind, 32 }, { "build_order.name", b.boName, 32 }, { "build_order.x", b.boX, 4 },
                              { "build_order.z", b.boZ, 4 }, { "build_order.origin", b.boOrigin, 1 } }, kRequest, log);
    core = core && numbers::ListForm("the spawner", log, &b.counted) && numbers::Part("the spawner", { { "machine.name", &g_nameAt } }, log);
    if (core && (!b.order || !b.owned || !numbers::Has("machine.pos_slot_at")))
        log("the spawner: off, the list for this build of the game has no %s",
            !b.order ? "site.order_busy" : !b.owned ? "site.owned" : "machine.pos_slot_at");
    if (!core || !b.order || !b.owned || !numbers::Has("machine.pos_slot_at")) { // the on-foot position stays
        const bool several = b.several;
        b = Build{};
        b.several = several;
        numbers::Get("figure.pos", b.figure);
        return;
    }
    numbers::Part("the spawner's send-back",
        { { "machine.find_mine", &b.findmine }, { "machine.send_back", &b.sendback }, { "machine.no_send_back_asked", &b.sendcheck } }, log);
    if (!numbers::Get("unlock.own_row", b.own) && !numbers::Get("unlock.own_view", b.own))
        log("the spawner's owned list (make yours, remove): off, the list for this build of the game has no unlock.own_row");
    else
        numbers::Part("the spawner's owned list (make yours, remove)",
            { { "set.find", &b.setfind }, { "set.unlink", &b.unlink }, { "string.destroy", &b.strdtor } }, log);
    // The unlock puts an owned row in by a call, or does it inline (then its two steps).
    numbers::Get("unlock.insert_call", b.ownSite);
    numbers::Get("unlock.insert", b.insert);
    numbers::Get("unlock.locate", b.locate);
    numbers::Get("unlock.node_insert", b.nodeInsert);
    if (numbers::Part("the spawner's rows on your own forward station", { { "site.hosted", &b.online }, { "mem.new", &b.alloc } }, log) &&
        !(b.ownSite && b.insert) && !(b.locate && b.nodeInsert))
        log("the spawner's rows on your own forward station: off, the list for this build of the game has no unlock.insert");
    if (b.several) {
        std::uint32_t last = 0;
        if (numbers::Part("the spawner's paid deliveries",
                { { "deliver.refusal", &b.refuse }, { "vehicles.count", &b.count }, { "fee.delivery", &b.fee },
                  { "deliver.charge", &b.charge }, { "machine.build", &b.make }, { "machine.set_owner", &b.give },
                  { "machine.send_back_one", &b.sendOne }, { "deliver.last", &last }, { "machine.name_of", &b.rowof } }, log))
            b.max = static_cast<int>(last) + 1;
    } else numbers::Get("machine.name_of", b.rowof);
    numbers::Part("the spawner's \"At the station\"",
        { { "station.nearest", &b.station }, { "station.beside", &b.beside }, { "place.pick_a", &b.pickA }, { "place.pick_b", &b.pickB } }, log);
    numbers::Part("the spawner's on-foot test", { { "player.on_foot", &b.footmode } }, log);
    numbers::Part("moving machines from a script", { { "place.at", &b.placeat }, { "place.ground", &b.ground } }, log);
    if (!(numbers::Part("the spawner's order", { { "order.take", &b.gameOrder }, { "order_request.tool", &b.orTool },
              { "order_request.flags", &b.orFlags }, { "order_request.machine", &b.orMachine } }, log) &&
          Fits("the spawner's order", { { "order_request.tool", b.orTool, 32 }, { "order_request.flags", b.orFlags, 4 },
                                        { "order_request.machine", b.orMachine, 4 } }, kRequest, log)))
        b.gameOrder = 0;
    // a row begins with its id (a pointer to its characters)
    if (!(numbers::Part("the spawner's catalog", { { "catalog.rows", &b.catalog }, { "catalog.stock_at", &b.catStockAt },
              { "catalog.row_size", &b.rowSize }, { "catalog.shown", &b.rowShown }, { "catalog.kind", &b.rowKind },
              { "catalog.sold", &b.rowSold } }, log) &&
          Fits("the spawner's catalog", { { "catalog.row_size", b.rowSize, 0 } }, kRequest, log) &&   // no larger one is believed
          Fits("the spawner's catalog", { { "catalog.row_size", 0, 8 }, { "catalog.shown", b.rowShown, 8 },
                                          { "catalog.kind", b.rowKind, 1 }, { "catalog.sold", b.rowSold, 1 } }, b.rowSize, log)))
        b.catalog = 0;
    numbers::Get("site.gens", b.gens);                    // the "why" test verb alone
    numbers::Part("the spawner's \"why\" test verb", { { "machine.mine_ok", &b.mineOk }, { "machine.not_other", &b.notOther } }, log);
}
}  // namespace kbr

// PlayerPos is part of the SDK even when the player leaves F10 off.
bool kit::bring::InitPosition() {
    std::uint32_t figure = 0;
    if (!numbers::Get("figure.pos", figure)) return false;
    kbr::B = &kbr::g_list;                    // FigurePos needs it even if the spawner never calls InitLight
    kbr::g_list.figure = figure;
    return true;
}
bool kit::bring::InitLight(std::uint8_t* ib, const char* id, LogFn log) {
    kbr::FromList(log);
    const kbr::Build* bd = &kbr::g_list;
    if (!bd->spawn) return false;
    bool ok = kbr::InitWith(ib, nullptr, log, *bd);
    kbr::g_lightBuild = ok;
    kbr::Log("kit: the spawner's bring, send back and remove on game %s: %s (order %s, catalog %s with %u stock rows, send back %s, owned list %s)",
             id, ok ? "on" : "OFF", kbr::GameOrder ? "yes" : "no", kbr::CatalogGame ? "yes" : "no", kbr::g_catStock,
             kbr::SendBackGame ? "yes" : "no", kbr::OwnGame ? "yes" : "no");
    if (kbr::SevOf(bd)) {
        kbr::Log("kit: several of a kind, the game's limit and delivery prices: %s", kbr::SeveralOk() ? "yes" : "NO, the spawner stays off");
        ok = ok && kbr::SeveralOk();                      // never fall back to free copies past the game's limit
    }
    return ok && kbr::GameOrder && kbr::CatalogGame;
}
bool kit::bring::Order(std::uintptr_t site, const char* row, std::uint32_t flags) {
    if (!kbr::GameOrder || !site || !row) return false;
    __try {
        flags = KitBeforeOrder(site, row, flags);         // seated / on foot: as the kit's F6 menu did
        alignas(16) std::uint8_t req[kbr::kRequest] = {};
        *(const char**)(req + 0x00) = row; *(std::uint64_t*)(req + 0x08) = strlen(row);
        *(std::uint8_t**)(req + kbr::B->orTool) = req + kbr::B->orTool + 16;   // the empty second string
        *(std::uint32_t*)(req + kbr::B->orFlags) = flags;
        // The game can also be asked for one certain machine of yours, on every build. Zero means machine 0; a
        // catalog order leaves this selection unset.
        *reinterpret_cast<int32_t*>(req + kbr::B->orMachine) = -1;
        kbr::GameOrder(site, req);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { kbr::Log("kit: the order of %s failed", row); return false; }
}
kit::bring::RowShape kit::bring::Shape() { return { kbr::B->rowSize, kbr::B->rowShown, kbr::B->rowKind, kbr::B->rowSold }; }
std::uint32_t kit::bring::Catalog(const std::uint8_t** rows, std::uint32_t* stock) {
    *rows = nullptr; *stock = 0;
    if (!kbr::CatalogGame) return 0;
    __try {
        struct { const std::uint8_t* p; std::uint64_t n; } span = {};
        kbr::CatalogGame(&span);
        if (!span.p || span.n > 4096) return 0;
        *rows = span.p; *stock = kbr::g_catStock;
        return (std::uint32_t)span.n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
bool kit::bring::FigureCentre(std::uintptr_t figure, double xyz[3]) {
    if (!figure) return false;
    alignas(32) double c[4] = {};
    __try { if (!kbr::FigurePos(figure, c)) return false; } __except (gw::Ours(GetExceptionCode())) { return false; }
    if (!std::isfinite(c[0]) || !std::isfinite(c[1]) || !std::isfinite(c[2])) return false;
    xyz[0] = c[0]; xyz[1] = c[1]; xyz[2] = c[2];
    return true;
}
bool kit::bring::Where(std::uintptr_t site, double& x, double& z, std::uintptr_t& driven) {
    if (!kbr::g_ok || !site) return false;
    __try {
        kbr::Ref r;
        if (!kbr::GetRef(site, r)) return false;
        x = r.x; z = r.z; driven = r.seated ? r.m : 0;
        return true;
    } __except (gw::Ours(GetExceptionCode())) { return false; }
}
void kit::bring::Tick(std::uintptr_t site) {
    if (!kbr::g_ok || !site) return;
    __try { kbr::TickBody(site); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    __try { kbr::CmdTick(site); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    __try { kbr::SweepBody(site); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    __try { kbr::RemoveCheckBody(site); } __except (EXCEPTION_EXECUTE_HANDLER) { kbr::g_rm.on = false; }
}

// a script's world.move: the machine named `name` put down at (x, z) facing yaw (degrees), through the game's own
// put-down (ground height; what it carries comes along). 1 moved, 0 no such machine, -1 the game would not.
static int MoveToBody(std::uintptr_t site, const char* name, float x, float z, float yawDeg) {
    const std::uint64_t i = kbr::ByName(site, name);       // skips the empty slot a removed machine leaves
    if (i == UINT64_MAX) return 0;
    if (kbr::NotMine(site, i)) return -1;
    float p[3] = { x, z, yawDeg * 0.017453292f };
    bool ok = kbr::Put(site, i, 0, p, 1);
    kbr::Log("kit: %s %s by a script to (%.1f, %.1f)%s", name, ok ? "moved" : "not moved", x, z, ok ? "" : ": the game would not");
    return ok ? 1 : -1;
}
int kit::bring::MoveTo(std::uintptr_t site, const char* name, float x, float z, float yawDeg) {
    if (!kbr::g_ok || !site || !kbr::Put) return -1;
    __try { return MoveToBody(site, name, x, z, yawDeg); }
    __except (EXCEPTION_EXECUTE_HANDLER) { kbr::Log("kit: world.move(\"%s\"): failed", name); return -1; }
}

extern "C" void KitBringFrame(std::uintptr_t site) {
    kit::bring::Tick(site);
}
