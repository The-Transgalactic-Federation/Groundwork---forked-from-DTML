// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// The game's Luau, opened up for modders (loader 2.3.0).
//
// The game runs official-format mods' scripts in Luau states it sandboxes: each state gets the standard libraries,
// the `machine` table, then luaL_sandbox() freezes _G. The loader hooks that luaL_sandbox call, so just before the
// freeze it adds its own libraries (`loader`, and whatever code mods registered with MLApi.LuauFunction).
//
// Nothing of the game is compiled in here and nothing is searched for: every address and field comes out of the list for
// this build of the game (numbers.h). Only the readings of world.info are read by name out of the game's own function table.
#include "luau_bridge.h"
#include "numbers.h"
#include "site_field.h"
#include <atomic>
#include "net.h"
#include "ml_api.h"
#include "../sdk/modloader.h"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <mutex>
#include <iterator>
#include <algorithm>
#include <map>
#include <vector>

namespace luau {
namespace {
using LogFn = void (*)(const char*, ...);
LogFn Log = [](const char*, ...) {};
std::uint8_t* g_ib = nullptr;
std::uint32_t g_textLo = 0, g_textHi = 0, g_rdLo = 0, g_rdHi = 0;
MLLuau g_lua{};
bool g_ready = false;
const MLApi* g_api = nullptr;
std::uintptr_t g_site = 0;

struct Fn { std::string mod, lib, name; int (*fn)(void*); };
std::vector<Fn> g_fns;
std::mutex g_fnLock;                                       // g_fns: code mods add (and hot reload takes) on other threads

// ---- finding things in the image
void Sections() {
    auto dos = (IMAGE_DOS_HEADER*)g_ib;
    auto nt = (IMAGE_NT_HEADERS64*)(g_ib + dos->e_lfanew);
    auto s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        std::uint32_t lo = s->VirtualAddress, hi = lo + s->Misc.VirtualSize;
        if (!memcmp(s->Name, ".text", 5)) { g_textLo = lo; g_textHi = hi; }
        if (!memcmp(s->Name, ".rdata", 6)) { g_rdLo = lo; g_rdHi = hi; }
    }
}
bool InText(std::uint64_t rva) { return rva >= g_textLo && rva < g_textHi; }
bool InRdata(std::uint64_t rva) { return rva >= g_rdLo && rva < g_rdHi; }
std::uint64_t Base() { return (std::uint64_t)g_ib; }

// a C string in .rdata at this absolute address, or nullptr
const char* Str(std::uint64_t va) {
    if (va < Base() || !InRdata(va - Base())) return nullptr;
    return (const char*)va;
}

// the function that starts at rva (per .pdata), with its end; false when rva is no function's start
bool FuncAt(std::uint32_t rva, std::uint32_t* end) {
    DWORD64 base = 0;
    auto rf = RtlLookupFunctionEntry(Base() + rva, &base, nullptr);
    if (!rf || rf->BeginAddress != rva) return false;
    if (end) *end = rf->EndAddress;
    return true;
}


// a luaL_Reg table whose first two names are a and b; then a function in it by name
const std::uint64_t* g_regs[8];
const std::uint64_t* FindReg(const char* a, const char* b) {
    for (std::uint32_t o = g_rdLo; o + 32 <= g_rdHi; o += 8) {
        auto p = (const std::uint64_t*)(g_ib + o);
        const char* s0 = Str(p[0]);
        if (!s0 || strcmp(s0, a)) continue;
        const char* s1 = Str(p[2]);
        if (!s1 || strcmp(s1, b)) continue;
        if (!InText(p[1] - Base()) || !InText(p[3] - Base())) continue;
        return p;
    }
    return nullptr;
}
std::uint32_t RegFn(const std::uint64_t* reg, const char* name) {
    if (!reg) return 0;
    for (int i = 0; i < 64 && reg[2 * i]; i++) {
        const char* s = Str(reg[2 * i]);
        if (!s) break;
        if (!strcmp(s, name)) return (std::uint32_t)(reg[2 * i + 1] - Base());
    }
    return 0;
}




// ---- the site's weather and clock: where they are on this build (the game's own "weather: tick ..." log line
// reads them all off the site, just before it calls its log)
struct SiteFields { bool ok = false; std::uint32_t money = 0, precip = 0, tick = 0, temp = 0, rain = 0, snow = 0, wet = 0, season = 0; } g_sf;
void LogSiteFields() {
    using site_field::Text;
    Log("luau: world: money at site+%s%s", Text(g_sf.money).s, g_sf.money ? "" : " (not found: world.money is off)");
    Log("luau: world: falling flag +%s%s", Text(g_sf.precip).s, g_sf.precip ? "" : " (not found: set_weather cannot start snow or rain)");
    Log("luau: world: site tick +%s, temperature +%s, rain +%s, snowfall +%s, wetness +%s, season +%s%s", Text(g_sf.tick).s,
        Text(g_sf.temp).s, Text(g_sf.rain).s, Text(g_sf.snow).s, Text(g_sf.wet).s, Text(g_sf.season).s,
        g_sf.ok ? "" : ": NOT all found, world.weather is off");
}
// ---- the game's numbers: all out of the list for this build of the game (numbers.h), none compiled in and none searched for
void FindSiteFields() {
    g_sf = {};
    g_sf.money = numbers::Object("site.credits", "site.company", "company.credits");
    numbers::Get("site.tick", g_sf.tick);
    numbers::Get("site.temperature", g_sf.temp);
    g_sf.rain = numbers::Object("site.rain", "site.weather", "weather.rain");
    g_sf.snow = numbers::Object("site.snowfall", "site.snow_state", "snow.fall");
    g_sf.wet = numbers::Object("site.wetness", "site.weather", "weather.wetness");
    g_sf.season = numbers::Object("site.season", "site.weather", "weather.season");
    g_sf.precip = numbers::Object("site.falling", "site.weather", "weather.falling");
    g_sf.ok = g_sf.temp && g_sf.rain && g_sf.snow && g_sf.wet && g_sf.season && g_sf.tick;
    LogSiteFields();
}


// ---- sessions (multiplayer): whether this game is in one and which player it is (0 is the host); the simulator list is a
// vector<int32> by machine number; the spawn beside the player is the shop's (site, row, why, flag).
bool ReadSite(std::uint32_t off, void* out, std::size_t n);
struct SessionFields { std::uint32_t online = 0, player = 0, owners = 0, spawnBeside = 0; } g_ss;
void FindSession() {
    g_ss = {};
    numbers::Get("site.hosted", g_ss.online);
    numbers::Get("site.seat_gen", g_ss.player);
    numbers::Part("which machines this player simulates", { { "site.gens", &g_ss.owners } }, Log);
    numbers::Part("bringing a machine beside you", { { "machine.spawn_beside", &g_ss.spawnBeside } }, Log);
    if (!g_ss.online || !g_ss.player) g_ss = {};
    Log("luau: sessions: in-session flag site+0x%X, this game's player site+0x%X, simulators site+0x%X, spawn beside "
        "game+0x%X%s", g_ss.online, g_ss.player, g_ss.owners, g_ss.spawnBeside,
        g_ss.online ? "" : " (NOT found: scripts see single player, and nothing is held back on a guest)");
}
// in a multiplayer session (host or guest)
bool Online() { std::uint8_t b = 0; return g_ss.online && ReadSite(g_ss.online, &b, 1) && b; }
// this game's player number in the session (0 the host, and 0 in single player)
int PlayerNo() { std::int32_t p = 0; if (!Online() || !ReadSite(g_ss.player, &p, 4)) return 0; return p; }
// whose game changes the world: single player, or the host's in a session
bool IsHost() { return !Online() || PlayerNo() == 0; }
// a world-changing call on a guest's game is not made: the host's game owns the site, and a change made on one guest's
// game alone would leave the players' worlds apart. Told once a call in the log.
bool GuestRefused(const char* fn) {
    if (IsHost()) return false;
    static std::vector<std::string> told;
    for (auto& t : told) if (t == fn) return true;
    told.push_back(fn);
    Log("luau: %s on a guest's game: not done, only the host's game changes the world in a session (loader.is_host())", fn);
    return true;
}

// ---- `terrain`: the ground under any point. Every machine carries the game's own ground queries as std::function
// members (what the game's body:height() and body:ground() use): a height at (x, z), a material id at a point, and
// the id's name. The loader finds their offsets in those two script functions, by their bytes.
struct TerrainFns { bool ok = false; std::uint32_t hCheck = 0, hStore = 0, hCall = 0, idCheck = 0, idStore = 0, idCall = 0,
                    nmCheck = 0, nmStore = 0, nmCall = 0; } g_tf;
// The store of each std::function in a machine; std::function's own layout puts its manager 0x10 and its invoker 0x18 after it.
void FindTerrain() {
    g_tf = {};
    if (!numbers::Part("terrain (ground questions)", { { "machine.ask_height", &g_tf.hStore }, { "machine.ask_material", &g_tf.idStore },
                                                      { "machine.ask_material_name", &g_tf.nmStore } }, Log)) return;
    g_tf.hCheck = g_tf.hStore + 0x10; g_tf.hCall = g_tf.hStore + 0x18;
    g_tf.idCheck = g_tf.idStore + 0x10; g_tf.idCall = g_tf.idStore + 0x18;
    g_tf.nmCheck = g_tf.nmStore + 0x10; g_tf.nmCall = g_tf.nmStore + 0x18;
    g_tf.ok = true;
}
bool IsFnStart(std::uintptr_t p) {
    if (p < Base()) return false;
    std::uint64_t r = p - Base();
    return InText(r) && FuncAt((std::uint32_t)r, nullptr);
}
// a machine of this site that carries the ground queries (any will do: they ask the same ground)
std::uintptr_t GroundCarrier() {
    if (!g_tf.ok || !g_site) return 0;
    int n = ml::MachineCount(g_site);
    for (int i = 0; i < n; i++) {
        std::uintptr_t m = ml::Machine(g_site, i);
        if (!m) continue;
        __try {
            std::uintptr_t c = *(std::uintptr_t*)(m + g_tf.hCall), c2 = *(std::uintptr_t*)(m + g_tf.idCall), c3 = *(std::uintptr_t*)(m + g_tf.nmCall);
            if (*(std::uintptr_t*)(m + g_tf.hCheck) && IsFnStart(c) && IsFnStart(c2) && IsFnStart(c3)) {
                static std::uintptr_t said = 0;
                if (said != m) { said = m; Log("luau: terrain: asking machine %d at %p (site %p), height invoker game+0x%llX, storage %p %p",
                    i, (void*)m, (void*)g_site, (unsigned long long)(c - Base()), *(void**)(m + g_tf.hStore), *(void**)(m + g_tf.hStore + 8)); }
                return m;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return 0;
}
bool GroundHeight(double x, double z, double* out) {
    std::uintptr_t m = GroundCarrier();
    if (!m) return false;
    float fx = (float)x, fz = (float)z;
    using Fn = float (*)(void*, float*, float*);
    __try { *out = (*(Fn*)(m + g_tf.hCall))((void*)(m + g_tf.hStore), &fx, &fz); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return std::isfinite(*out);
}
// the material at a point: its id (-1: none) and name (copied, at most n-1 bytes)
bool GroundMaterial(double x, double y, double z, int* id, char* name, int n) {
    std::uintptr_t m = GroundCarrier();
    if (!m) return false;
    alignas(32) double pos[4] = { x, y, z, 0 };
    alignas(16) std::uint8_t out[64] = {};
    struct GStr { char* p; std::uint64_t len; char buf[16]; };
    alignas(16) GStr s{};
    name[0] = 0;
    __try {
        using IdFn = void (*)(void*, void*, double*);
        (*(IdFn*)(m + g_tf.idCall))(out, (void*)(m + g_tf.idStore), pos);
        memcpy(id, out, 4);
        if (*id == -1 || !*(std::uintptr_t*)(m + g_tf.nmCheck)) return true;
        int key = *id;
        using NmFn = void (*)(GStr*, void*, int*);
        (*(NmFn*)(m + g_tf.nmCall))(&s, (void*)(m + g_tf.nmStore), &key);
        if (s.p && s.len < 256) snprintf(name, (size_t)n, "%.*s", (int)s.len, s.p);   // a long name's heap copy is left (rare, small)
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}

template <class T> T As(std::uint32_t rva) { return rva ? (T)(g_ib + rva) : nullptr; }

// ---- the loader's library, `loader`
MLLuau& L_ = g_lua;
int LibLog(void* L) {
    int n = L_.gettop(L);
    std::string line;
    for (int i = 1; i <= n; i++) {
        std::size_t len = 0;
        const char* s = L_.tolstring(L, i, &len);
        if (i > 1) line += ' ';
        line.append(s ? s : "", len);
        L_.settop(L, -2);                                  // tolstring pushed a copy
    }
    Log("luau: %s", line.c_str());
    return 0;
}
int LibToast(void* L) {
    const char* s = L_.checklstring(L, 1, nullptr);
    if (g_api) g_api->Toast(s);
    return 0;
}
int LibPlayerPos(void* L) {
    double p[3];
    if (!g_api || !g_site || !g_api->PlayerPos(g_site, p)) { L_.pushnil(L); return 1; }
    L_.pushvector(L, (float)p[0], (float)p[1], (float)p[2]);
    return 1;
}
// loader.session() -> { online = in a multiplayer session, host = this game is the host (or single player),
// player = this game's player number, 0 for the host }; loader.is_host() -> whose game changes the world
int LibSession(void* L) {
    L_.createtable(L, 0, 3);
    L_.pushboolean(L, Online()); L_.setfield(L, -2, "online");
    L_.pushboolean(L, IsHost()); L_.setfield(L, -2, "host");
    L_.pushinteger(L, PlayerNo()); L_.setfield(L, -2, "player");
    return 1;
}
int LibIsHost(void* L) { L_.pushboolean(L, IsHost()); return 1; }
// loader.simulator(name) -> the player whose game simulates that machine (its driver, the host when nobody drives
// it; 0 in single player), nil when there is no such machine. loader.simulated_here(name) -> that player is this game:
// only there does the machine's step() run and only there may a script move it or write its joints
int SimulatorOf(const char* want) {
    int n = g_api && g_site ? ml::MachineCount(g_site) : 0;
    char name[128];
    for (int i = 0; i < n; i++) {
        std::uintptr_t m = ml::Machine(g_site, i);
        if (m && g_api->MachineName(m, name, sizeof name) && !strcmp(name, want)) return net::Simulator(g_site, (std::uint64_t)i);
    }
    return -2;
}
int LibSimulator(void* L) {
    int who = SimulatorOf(L_.checklstring(L, 1, nullptr));
    if (who < -1) L_.pushnil(L); else L_.pushinteger(L, who);
    return 1;
}
int LibSimulatedHere(void* L) {
    int who = SimulatorOf(L_.checklstring(L, 1, nullptr));
    L_.pushboolean(L, who >= 0 && who == PlayerNo());
    return 1;
}
int LibControlled(void* L) {
    char name[128];
    std::uintptr_t m = g_api && g_site ? g_api->Controlled(g_site) : 0;
    if (!m || !g_api->MachineName(m, name, sizeof name)) { L_.pushnil(L); return 1; }
    L_.pushstring(L, name);
    return 1;
}


// ---- `world`: the site, read only
bool ReadSite(std::uint32_t off, void* out, std::size_t n) {
    if (!g_site || !off) return false;
    __try { memcpy(out, (const void*)site_field::Where(g_site, off), n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
int WorldTick(void* L) {
    std::int32_t t = 0;
    if (!g_sf.ok || !ReadSite(g_sf.tick, &t, 4)) { L_.pushnil(L); return 1; }
    L_.pushinteger(L, t);
    return 1;
}
int WorldWeather(void* L) {
    float temp = 0, rain = 0, snow = 0, wet = 0; std::uint8_t season = 0;
    if (!g_sf.ok || !ReadSite(g_sf.temp, &temp, 4) || !ReadSite(g_sf.rain, &rain, 4) || !ReadSite(g_sf.snow, &snow, 4) ||
        !ReadSite(g_sf.wet, &wet, 4) || !ReadSite(g_sf.season, &season, 1)) { L_.pushnil(L); return 1; }
    static const char* names[] = { "summer", "fall", "winter", "spring" };
    L_.createtable(L, 0, 5);
    L_.pushstring(L, season < 4 ? names[season] : "summer"); L_.setfield(L, -2, "season");
    L_.pushnumber(L, temp); L_.setfield(L, -2, "temperature");
    L_.pushnumber(L, rain); L_.setfield(L, -2, "rain");
    L_.pushnumber(L, snow); L_.setfield(L, -2, "snowfall");
    L_.pushnumber(L, wet); L_.setfield(L, -2, "wetness");
    return 1;
}

// ---- stage 3: changing the world. world.set_weather holds values on the site each tick (the game's weather model
// would put its own back); loader.spawn queues an order the spawner runs in its next frame (not inside a script step)
struct WeatherHold { bool on = false, has[5] = {}; float v[4] = {}; std::uint8_t season = 0; } g_wh;
void ApplyWeather() {
    if (!g_wh.on || !g_site || !g_sf.ok) return;
    std::uint32_t off[4] = { g_sf.temp, g_sf.rain, g_sf.snow, g_sf.wet };
    __try {
        for (int i = 0; i < 4; i++) if (g_wh.has[i]) *(float*)site_field::Where(g_site, off[i]) = g_wh.v[i];
        if (g_wh.has[4]) *(std::uint8_t*)site_field::Where(g_site, g_sf.season) = g_wh.season;
        if (g_sf.precip && (g_wh.has[1] || g_wh.has[2]))
            *(std::uint8_t*)site_field::Where(g_site, g_sf.precip) = (g_wh.has[1] && g_wh.v[1] > 0) || (g_wh.has[2] && g_wh.v[2] > 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_wh.on = false; }
}
// world.set_weather{ temperature, rain, snowfall, wetness, season } holds those (the rest stays the game's);
// world.set_weather(nil) gives the weather back to the game
int WorldSetWeather(void* L) {
    if (GuestRefused("world.set_weather")) return 0;
    if (L_.type(L, 1) != 6) { g_wh = {}; Log("luau: world.set_weather: back to the game's weather"); return 0; }
    static const char* keys[4] = { "temperature", "rain", "snowfall", "wetness" };
    static const float lo[4] = { -60, 0, 0, 0 }, hi[4] = { 60, 500, 10, 1 };
    WeatherHold w; w.on = true;
    for (int i = 0; i < 4; i++) {
        L_.getfield(L, 1, keys[i]);
        if (L_.type(L, -1) != 0) {
            double v = L_.checknumber(L, -1);
            w.has[i] = true; w.v[i] = (float)(v < lo[i] ? lo[i] : v > hi[i] ? hi[i] : v);
        }
        L_.settop(L, -2);
    }
    L_.getfield(L, 1, "season");
    if (L_.type(L, -1) != 0) {
        const char* s = L_.checklstring(L, -1, nullptr);
        static const char* names[] = { "summer", "fall", "winter", "spring" };
        for (int i = 0; i < 4; i++) if (!strcmp(s, names[i])) { w.has[4] = true; w.season = (std::uint8_t)i; }
        if (!w.has[4]) L_.error(L, "world.set_weather: season is summer, fall, winter or spring");
    }
    L_.settop(L, -2);
    g_wh = w;
    ApplyWeather();
    return 0;
}
struct SpawnReq { std::string item; bool station; int move = 0; float x = 0, z = 0, yaw = 0; };
std::vector<SpawnReq> g_spawns;
CRITICAL_SECTION g_spawnCs; bool g_spawnCsInit = false;
std::uintptr_t FindByName(const char* want);
// world.move in a session: only the game that simulates a machine moves it (its state streams to the others; a move
// on another game is undone by the next state). Told once a machine in the log.
bool MovableHere(const char* want) {
    if (!net::Online(g_site)) return true;
    int n = g_api ? ml::MachineCount(g_site) : 0;
    char name[128];
    for (int i = 0; i < n; i++) {
        std::uintptr_t m = ml::Machine(g_site, i);
        if (!m || !g_api->MachineName(m, name, sizeof name) || strcmp(name, want)) continue;
        if (net::SimulatedHere(g_site, (std::uint64_t)i)) return true;
        static std::vector<std::string> told;
        bool seen = false; for (auto& t : told) if (t == want) seen = true;
        if (!seen) { told.push_back(want); Log("luau: world.move(%s): player %d's game simulates it, so only that game moves it", want, net::Simulator(g_site, (std::uint64_t)i)); }
        return false;
    }
    return true;                                         // no such machine: world.move says so itself
}

// world.money() -> this player's game's balance; world.add_money(amount) adds (negative takes), returns the new one
int WorldMoney(void* L) {
    double v = 0;
    if (!g_sf.money || !ReadSite(g_sf.money, &v, 8) || !std::isfinite(v)) { L_.pushnil(L); return 1; }
    L_.pushnumber(L, v); return 1;
}
int WorldAddMoney(void* L) {
    double add = L_.checknumber(L, 1), v = 0;
    if (GuestRefused("world.add_money")) { L_.pushnil(L); return 1; }
    if (!std::isfinite(add) || !g_sf.money || !ReadSite(g_sf.money, &v, 8)) { L_.pushnil(L); return 1; }
    v += add;
    __try { *(double*)site_field::Where(g_site, g_sf.money) = v; } __except (EXCEPTION_EXECUTE_HANDLER) { L_.pushnil(L); return 1; }
    Log("luau: world.add_money(%.2f): balance %.2f", add, v);
    L_.pushnumber(L, v); return 1;
}
// world.move(name, x, z [, yaw degrees]): a machine put down there in the next frame, the game's own put-down
int WorldMove(void* L) {
    const char* name = L_.checklstring(L, 1, nullptr);
    if (!MovableHere(name)) { L_.pushboolean(L, 0); return 1; }
    SpawnReq r{ name, false, 1, (float)L_.checknumber(L, 2), (float)L_.checknumber(L, 3), L_.type(L, 4) == 3 ? (float)L_.checknumber(L, 4) : 0.0f };
    if (!g_spawnCsInit) { InitializeCriticalSection(&g_spawnCs); g_spawnCsInit = true; }
    EnterCriticalSection(&g_spawnCs);
    bool ok = g_spawns.size() < 8 && FindByName(name);
    if (ok) g_spawns.push_back(r);
    LeaveCriticalSection(&g_spawnCs);
    L_.pushboolean(L, ok);
    return 1;
}
extern std::uint32_t g_claimFn, g_doneRecs;
bool CanClaim();   // the list gives the claim step and its record
int JobIndex(const char* want);
int WorldCompleteJob(void* L) {
    const char* name = L_.checklstring(L, 1, nullptr);
    if (GuestRefused("world.complete_job")) { L_.pushboolean(L, 0); return 1; }
    if (!g_spawnCsInit) { InitializeCriticalSection(&g_spawnCs); g_spawnCsInit = true; }
    EnterCriticalSection(&g_spawnCs);
    bool ok = CanClaim() && g_spawns.size() < 8 && JobIndex(name) >= 0;
    if (ok) { SpawnReq r{ name, false, 3 }; g_spawns.push_back(r); }
    LeaveCriticalSection(&g_spawnCs);
    L_.pushboolean(L, ok);
    return 1;
}
// world.remove(name): the machine (and what it carries) taken off the site in the next frame, the game's own removal
std::uint32_t g_removeFn = 0;
int WorldRemove(void* L) {
    const char* name = L_.checklstring(L, 1, nullptr);
    if (GuestRefused("world.remove")) { L_.pushboolean(L, 0); return 1; }
    if (!g_spawnCsInit) { InitializeCriticalSection(&g_spawnCs); g_spawnCsInit = true; }
    EnterCriticalSection(&g_spawnCs);
    bool ok = g_removeFn && g_spawns.size() < 8 && FindByName(name);
    if (ok) { SpawnReq r{ name, false, 2 }; g_spawns.push_back(r); }
    LeaveCriticalSection(&g_spawnCs);
    L_.pushboolean(L, ok);
    return 1;
}
// loader.spawn(item [, "station"]): the shop item (its row name, "dozer" or a mod's item id) is ordered in the next
// frame, beside the player ("station": at the forward station). True when queued; the log says what came.
int LoaderSpawn(void* L) {
    const char* item = L_.checklstring(L, 1, nullptr);
    bool station = false;
    if (L_.type(L, 2) == 5) station = !strcmp(L_.checklstring(L, 2, nullptr), "station");
    if (!g_spawnCsInit) { InitializeCriticalSection(&g_spawnCs); g_spawnCsInit = true; }
    EnterCriticalSection(&g_spawnCs);
    bool ok = g_spawns.size() < 8;
    if (ok) g_spawns.push_back({ item, station });
    LeaveCriticalSection(&g_spawnCs);
    L_.pushboolean(L, ok);
    return 1;
}
// one machine: { name = "dozer", position = vector } (position missing when the game gives none)
bool PushMachine(void* L, std::uintptr_t m) {
    char name[128];
    if (!g_api->MachineName(m, name, sizeof name)) return false;
    double p[3];
    bool pos = ml::MachinePos(m, p);
    L_.createtable(L, 0, 2);
    L_.pushstring(L, name); L_.setfield(L, -2, "name");
    if (pos) { L_.pushvector(L, (float)p[0], (float)p[1], (float)p[2]); L_.setfield(L, -2, "position"); }
    return true;
}
int WorldMachines(void* L) {
    int n = g_api && g_site ? ml::MachineCount(g_site) : 0;
    L_.createtable(L, n, 0);
    int k = 0;
    for (int i = 0; i < n; i++) {
        std::uintptr_t m = ml::Machine(g_site, i);
        if (!m) continue;
        L_.pushinteger(L, ++k);
        if (!PushMachine(L, m)) { L_.settop(L, -2); --k; continue; }
        L_.rawset(L, -3);
    }
    return 1;
}

// The mission's tasks (name and sheet std::string, area x, z, radius, width, length, yaw in degrees), their states (the
// done byte first, a float how far; stateSize bytes each) and done records (the tick a task was done at first, then what
// the claim step writes; doneSize bytes each). And the claim record that the claim step is handed (claimSize bytes: the
// task's number first, the done byte at claimDone, the rest 0).
struct JobFields { std::uint32_t tasks = 0, state = 0, stride = 0, name = 0, sheet = 0, material = 0, x = 0, z = 0,
                   width = 0, length = 0, yaw = 0, stateSize = 0, progress = 0, doneSize = 0, done = 0, clears = 0,
                   claimSize = 0, claimDone = 0; } g_jobs;
constexpr std::uint32_t kClaimRoom = 64;     // our room for one claim record
extern std::uint32_t g_doneRecs;
void FindJobs() {
    g_jobs = {};
    if (!numbers::Part("world.jobs", { { "site.tasks", &g_jobs.tasks }, { "task.size", &g_jobs.stride }, { "task.name", &g_jobs.name },
            { "task.sheet", &g_jobs.sheet }, { "task.material", &g_jobs.material }, { "task.x", &g_jobs.x }, { "task.z", &g_jobs.z },
            { "task.width", &g_jobs.width }, { "task.length", &g_jobs.length },
            { "task.yaw", &g_jobs.yaw } }, Log) || !numbers::ListForm("world.jobs", Log)) { g_jobs = {}; return; }
    g_jobs.state = numbers::Object("world.jobs' progress", "site.task_states", "site.progress", "progress.figures", Log);
    if (!numbers::Part("world.jobs' progress", { { "task_state.size", &g_jobs.stateSize },
            { "task_state.progress", &g_jobs.progress } }, Log)) g_jobs.stateSize = 0;
    if (!numbers::Part("world.jobs' done records", { { "task_done.size", &g_jobs.doneSize }, { "task_done.done", &g_jobs.done },
            { "task_done.claim_clears", &g_jobs.clears } }, Log)) g_jobs.doneSize = 0;
    if (!numbers::Part("world.complete_job", { { "task_claim.size", &g_jobs.claimSize }, { "task_claim.done", &g_jobs.claimDone } }, Log))
        g_jobs.claimSize = 0;
    // past the task's number, inside the record, and the record inside our room
    else if (g_jobs.claimDone < sizeof(std::uint32_t) || g_jobs.claimDone >= g_jobs.claimSize || g_jobs.claimSize > kClaimRoom) {
        Log("world.complete_job: off, the list for this build of the game has a claim record that cannot be (task_claim)");
        g_jobs.claimSize = 0;
    }
}
bool CanClaim() { return g_claimFn && g_jobs.claimSize; }
void GameStr(std::uintptr_t a, char* out, size_t cap) {    // a std::string in the game (GCC layout: data, size, buffer)
    std::uint64_t n = *(std::uint64_t*)(a + 8);
    const char* p = *(const char**)a;
    if (n >= cap) n = cap - 1;
    memcpy(out, p, (size_t)n); out[n] = 0;
}
struct TaskRead { char name[128], sheet[256], mat[32]; float a[6]; bool done; float prog; };
bool ReadTask(std::uintptr_t t, std::uintptr_t st, TaskRead* r) {
    memset(r, 0, sizeof *r);
    __try {
        const std::uint32_t area[5] = { g_jobs.x, g_jobs.z, g_jobs.width, g_jobs.length, g_jobs.yaw };
        for (int i = 0; i < 5; i++) memcpy(&r->a[i], (void*)(t + area[i]), 4);
        GameStr(t + g_jobs.name, r->name, sizeof r->name); GameStr(t + g_jobs.sheet, r->sheet, sizeof r->sheet); 
        // the material is a text of its own, ended by a zero (a plain pointer, or a std::string's first field); may be null
        if (const char* mat = *(const char* const*)(t + g_jobs.material)) strncpy_s(r->mat, sizeof r->mat, mat, _TRUNCATE);
        if (st) { r->done = *(std::uint8_t*)st != 0; r->prog = *(float*)(st + g_jobs.progress); }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// world.complete_job(name): the task marked done through the game's own claim step (the host's "done by player's
// crew", found from its log line): (site, player, vector of { u32 task, u8 done, float amount })
std::uint32_t g_claimFn = 0, g_doneRecs = 0;
// one of the site's lists: its first item and how many
std::uint64_t SiteList(std::uint32_t off, std::size_t itemSize, std::uintptr_t* first) {
    *first = 0;
    if (!off || !g_site) return 0;
    __try { const std::uintptr_t at = site_field::Where(g_site, off); return at ? ml::ListOf(at, itemSize, first) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
int JobIndex(const char* want) {
    std::uintptr_t tb = 0;
    static TaskRead r;
    for (int i = 0, n = (int)SiteList(g_jobs.tasks, g_jobs.stride, &tb); i < n && i < 256; i++)
        if (ReadTask(tb + (std::uintptr_t)i * g_jobs.stride, 0, &r) && !strcmp(r.name, want)) return i;
    return -1;
}
int WorldJobs(void* L) {
    std::uintptr_t tb = 0, sb = 0;
    int n = (int)SiteList(g_jobs.tasks, g_jobs.stride, &tb);
    const int ns = g_jobs.stateSize ? (int)SiteList(g_jobs.state, g_jobs.stateSize, &sb) : 0;
    if (n > 256) n = 256;
    L_.createtable(L, n, 0);
    static TaskRead r;
    for (int i = 0; i < n; i++) {
        if (!ReadTask(tb + (std::uintptr_t)i * g_jobs.stride, i < ns ? sb + (std::uintptr_t)i * g_jobs.stateSize : 0, &r)) break;
        const char* name = r.name; const char* sheet = r.sheet; const char* mat = r.mat; float* a = r.a; bool done = r.done; float prog = r.prog;
        if (g_doneRecs && g_jobs.doneSize) {           // the game's done record: the tick it was done, -1 while open
            std::uintptr_t rb = 0; std::int32_t at = -1;
            if (SiteList(g_doneRecs, g_jobs.doneSize, &rb) > (std::uint64_t)i) {
                __try { at = *(std::int32_t*)(rb + (std::uintptr_t)i * g_jobs.doneSize); } __except (EXCEPTION_EXECUTE_HANDLER) {}
                done = at >= 0;
            }
        }
        L_.pushinteger(L, i + 1);
        L_.createtable(L, 0, 10);
        L_.pushstring(L, name); L_.setfield(L, -2, "name");
        L_.pushstring(L, sheet); L_.setfield(L, -2, "sheet");
        if (*mat) { L_.pushstring(L, mat); L_.setfield(L, -2, "material"); }
        L_.pushnumber(L, a[0]); L_.setfield(L, -2, "x");
        L_.pushnumber(L, a[1]); L_.setfield(L, -2, "z");
        L_.pushnumber(L, a[2]); L_.setfield(L, -2, "width");
        L_.pushnumber(L, a[3]); L_.setfield(L, -2, "length");
        L_.pushnumber(L, a[4]); L_.setfield(L, -2, "yaw");
        L_.pushboolean(L, done); L_.setfield(L, -2, "done");
        L_.pushnumber(L, prog); L_.setfield(L, -2, "progress");
        L_.rawset(L, -3);
    }
    return 1;
}
std::uintptr_t FindByName(const char* want) {
    int n = g_api && g_site ? ml::MachineCount(g_site) : 0;
    char name[128];
    for (int i = 0; i < n; i++) {
        std::uintptr_t m = ml::Machine(g_site, i);
        if (m && g_api->MachineName(m, name, sizeof name) && !strcmp(name, want)) return m;
    }
    return 0;
}
int WorldFind(void* L) {
    const char* want = L_.checklstring(L, 1, nullptr);
    std::uintptr_t m = FindByName(want);
    if (!m || !PushMachine(L, m)) L_.pushnil(L);
    return 1;
}

// ---- world.info(name): another machine's readings. The game's machine.* script functions each call one slot of a
// small interface object whose +8 is the script's machine. A copy of the calling script's interface with another
// machine at +8 asks the same of that machine. The slots are read from the game's machine library by name.
struct InfoField { const char* name; bool isBool; std::uint32_t slot; };
InfoField g_info[] = { { "running", true }, { "occupied", true }, { "stalled", true }, { "towing", true },
                       { "rpm", false }, { "speed", false }, { "forward_speed", false }, { "throttle", false },
                       { "load", false }, { "wet", false } };
std::uint32_t g_cbFn = 0;   // lua_callbacks: returns where the script's context pointer is kept
void FindInfo() {
    auto reg = FindReg("lever", "pressed");
    int found = 0;
    for (auto& f : g_info) {
        std::uint32_t fn = RegFn(reg, f.name);
        if (!fn) continue;
        for (std::uint32_t i = fn; i < fn + 0x40; i++) {
            std::uint8_t mr = g_ib[i + 1];   // call [reg + disp]: FF /2, no SIB
            if (g_ib[i] == 0xFF && (mr & 0xF8) == 0x50 && mr != 0x54) { f.slot = g_ib[i + 2]; break; }
            if (g_ib[i] == 0xFF && (mr & 0xF8) == 0x90 && mr != 0x94) { memcpy(&f.slot, g_ib + i + 2, 4); break; }
        }
        if (f.slot && f.slot < 0x400 && !(f.slot & 7)) found++; else f.slot = 0;
    }
    Log("luau: world.info: %d of %d readings found (context +0x%X)", found, (int)(sizeof g_info / sizeof g_info[0]), g_cbFn);
}
int WorldInfo(void* L) {
    const char* want = L_.checklstring(L, 1, nullptr);
    std::uintptr_t m = FindByName(want);
    if (!m || !g_cbFn) { L_.pushnil(L); return 1; }
    alignas(16) std::uint8_t fake[0x40];
    std::uintptr_t* vt = nullptr;
    __try {
        auto cb = (void** (*)(void*))(Base() + g_cbFn);
        void** ud = cb(L);
        std::uintptr_t iface = ud && *ud ? *(std::uintptr_t*)*ud : 0;
        if (!iface) { L_.pushnil(L); return 1; }
        memcpy(fake, (void*)iface, sizeof fake);
        // only machines of the calling script's machine class (machines made in the game's machine format):
        // built-in classes keep their readings elsewhere and would give junk
        std::uintptr_t own = *(std::uintptr_t*)(fake + 8);
        if (!own || *(std::uintptr_t*)own != *(std::uintptr_t*)m) { L_.pushnil(L); return 1; }
        *(std::uintptr_t*)(fake + 8) = m;
        vt = *(std::uintptr_t**)fake;
    } __except (EXCEPTION_EXECUTE_HANDLER) { L_.pushnil(L); return 1; }
    L_.createtable(L, 0, 12);
    L_.pushstring(L, want); L_.setfield(L, -2, "name");
    for (auto& f : g_info) {
        if (!f.slot) continue;
        bool ok = true; double v = 0; bool b = false;
        __try {
            std::uintptr_t fn = vt[f.slot / 8];
            if (f.isBool) b = ((bool (*)(void*))fn)(fake); else v = ((double (*)(void*))fn)(fake);
        } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
        if (!ok || (!f.isBool && !std::isfinite(v))) continue;
        if (f.isBool) L_.pushboolean(L, b); else L_.pushnumber(L, v);
        L_.setfield(L, -2, f.name);
    }
    return 1;
}

// loader.key_held(mod, setting) / loader.key_pressed(mod, setting): a key of the mod's mod.toml [[setting]] list
// (mod_configs\<mod>.ini), the same keys code mods read. pressed: went down since this mod last asked.
int LoaderKeyHeld(void* L) {
    const char* mod = L_.checklstring(L, 1, nullptr); const char* name = L_.checklstring(L, 2, nullptr);
    L_.pushboolean(L, g_api && g_api->KeyHeld(mod, name));
    return 1;
}
int LoaderKeyPressed(void* L) {
    const char* mod = L_.checklstring(L, 1, nullptr); const char* name = L_.checklstring(L, 2, nullptr);
    L_.pushboolean(L, g_api && g_api->KeyPressed(mod, name));
    return 1;
}
// loader.show(id, text [, seconds]): a line of text on screen (left side, the loader's paper look), kept for
// `seconds` (1 by default: a script that shows something every tick keeps it up); loader.show(id, nil) takes it off
struct ShowLine { std::string id, text; ULONGLONG until; };
std::vector<ShowLine> g_shows;
SRWLOCK g_showLock = SRWLOCK_INIT;

// loader.marker(id, x, y, z, text [, seconds]): a label pinned to a point in the world (drawn where the game's
// camera sees it, with the distance); loader.marker(id, nil) takes it off
struct MarkerPt { std::string id, text; double x, y, z; ULONGLONG until; };
std::vector<MarkerPt> g_marks;
int LoaderMarker(void* L) {
    const char* id = L_.checklstring(L, 1, nullptr);
    bool off = L_.type(L, 2) == 0;
    MarkerPt m{ id, "", 0, 0, 0, 0 };
    if (!off) {
        m.x = L_.checknumber(L, 2); m.y = L_.checknumber(L, 3); m.z = L_.checknumber(L, 4);
        m.text = L_.type(L, 5) == 0 ? "" : std::string(L_.tolstring(L, 5, nullptr)).substr(0, 90);
        double secs = L_.type(L, 6) == 3 ? L_.checknumber(L, 6) : 1.0;
        if (secs < 0.05) secs = 0.05; if (secs > 600) secs = 600;
        m.until = GetTickCount64() + (ULONGLONG)(secs * 1000);
    }
    AcquireSRWLockExclusive(&g_showLock);
    auto it = g_marks.begin();
    while (it != g_marks.end() && it->id != id) ++it;
    if (off) { if (it != g_marks.end()) g_marks.erase(it); }
    else if (it != g_marks.end()) *it = m;
    else if (g_marks.size() < 32) g_marks.push_back(m);
    ReleaseSRWLockExclusive(&g_showLock);
    return 0;
}
// the game's camera: a block near the site with the eye (3 doubles, z again at +0x18, a step behind), the forward direction
// (3 floats at +0x20), near plane and vertical field of view (floats at -0x68, -0x64). Found by those rules, kept
// while they still hold.
std::intptr_t g_camOff = 0;
bool CamOk(std::uintptr_t c) {
    double* e = (double*)c; float* f = (float*)(c + 0x20);
    float nearp = *(float*)(c - 0x68), fov = *(float*)(c - 0x64);
    if (!std::isfinite(e[0]) || !std::isfinite(e[1]) || !std::isfinite(e[2]) || !std::isfinite(e[3]) || fabs(e[3] - e[2]) > 2) return false;
    if (fabs(e[0]) > 1e5 || fabs(e[2]) > 1e5 || fabs(e[1]) > 1e4 || fabs(e[0]) + fabs(e[2]) < 1) return false;
    float l = f[0] * f[0] + f[1] * f[1] + f[2] * f[2];
    return l > 0.98f && l < 1.02f && nearp > 0.01f && nearp < 5 && fov > 10 && fov < 150;
}
bool CamFind(std::uintptr_t site) {
    __try { if (g_camOff && CamOk(site + g_camOff)) return true; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_camOff = 0;
    static ULONGLONG last = 0; ULONGLONG now = GetTickCount64();
    if (now - last < 2000) return false;                     // a search at most every 2 s
    last = now;
    for (std::intptr_t o = -0x40000; o < 0x40000; o += 8) {
        std::uintptr_t c = site + o;
        MEMORY_BASIC_INFORMATION mi;
        if ((o & 0xFFF) == 0 && (!VirtualQuery((void*)(c - 0x100), &mi, sizeof mi) || mi.State != MEM_COMMIT)) { o += 0xFF8; continue; }
        __try { if (CamOk(c)) { g_camOff = o; Log("luau: camera at site%+lld", (long long)o); return true; } }
        __except (EXCEPTION_EXECUTE_HANDLER) { o = (o | 0xFFF) - 7; }
    }
    return false;
}
int LoaderShow(void* L) {
    const char* id = L_.checklstring(L, 1, nullptr);
    const char* text = L_.type(L, 2) == 0 ? nullptr : L_.tolstring(L, 2, nullptr);
    double secs = L_.type(L, 3) == 3 ? L_.checknumber(L, 3) : 1.0;
    if (secs < 0.05) secs = 0.05; if (secs > 600) secs = 600;
    AcquireSRWLockExclusive(&g_showLock);
    auto it = g_shows.begin();
    while (it != g_shows.end() && it->id != id) ++it;
    if (!text) { if (it != g_shows.end()) g_shows.erase(it); }
    else {
        ULONGLONG until = GetTickCount64() + (ULONGLONG)(secs * 1000);
        if (it != g_shows.end()) { it->text = text; it->until = until; }
        else if (g_shows.size() < 16) g_shows.push_back({ id, std::string(text).substr(0, 200), until });
    }
    ReleaseSRWLockExclusive(&g_showLock);
    return 0;
}
// world.nearest(position [, part of a name]) -> the nearest machine's table and its distance, or nil
int WorldNearest(void* L) {
    L_.checkany(L, 1);
    // a vector comes in as 3 floats; read it through vector.magnitude-free way: ask Luau for x, y, z fields
    L_.getfield(L, 1, "x"); double x = L_.checknumber(L, -1);
    L_.getfield(L, 1, "y"); double y = L_.checknumber(L, -1);
    L_.getfield(L, 1, "z"); double z = L_.checknumber(L, -1);
    L_.settop(L, L_.gettop(L) - 3);
    const char* part = L_.gettop(L) >= 2 && L_.type(L, 2) == 5 ? L_.checklstring(L, 2, nullptr) : nullptr;
    int n = g_api && g_site ? ml::MachineCount(g_site) : 0;
    std::uintptr_t best = 0; double bestD = 1e300;
    char name[128];
    for (int i = 0; i < n; i++) {
        std::uintptr_t m = ml::Machine(g_site, i);
        double p[3];
        if (!m || !ml::MachinePos(m, p)) continue;
        if (part && (!g_api->MachineName(m, name, sizeof name) || !strstr(name, part))) continue;
        double d = (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y) + (p[2] - z) * (p[2] - z);
        if (d < bestD) { bestD = d; best = m; }
    }
    if (!best || !PushMachine(L, best)) { L_.pushnil(L); return 1; }
    L_.pushnumber(L, std::sqrt(bestD));
    return 2;
}


// ---- terrain edits: the ground is a grid of 32-byte cells: the bottom's height (float) at +0, then 4 layers, material ids as
// bytes and thicknesses as floats; the height is the bottom plus the layers. GetCell gives a cell's current record (an
// edit's, else the base array's), SetCell queues a new record the way the game's own edits do (it marks the tile for the
// mesh, physics and the other players). The grid and its fields are places in the site.
std::uint32_t g_getCell = 0, g_setCell = 0, g_gridOff = 0;
struct GridFields { std::uint32_t columns = 0, rows = 0, cell = 0, ox = 0, oz = 0, ids = 0, layers = 0; } g_gf;
void FindTerrainEdit() {
    g_gf = {};
    const bool all = numbers::Part("terrain.dig/fill/flatten",
        { { "ground.read_cell", &g_getCell }, { "ground.set_cell", &g_setCell }, { "world.ground", &g_gridOff },
          { "site.columns", &g_gf.columns }, { "site.rows", &g_gf.rows }, { "site.cell", &g_gf.cell },
          { "site.origin_x", &g_gf.ox }, { "site.origin_z", &g_gf.oz }, { "cell.materials", &g_gf.ids }, { "cell.layers", &g_gf.layers } }, Log);
    // four ids and four thicknesses inside the record
    if (!all || g_gf.ids > 32 - 4 || g_gf.layers > 32 - 16) { g_getCell = g_setCell = g_gridOff = 0; g_gf = {}; }
}
bool Grid(std::uintptr_t* grid) {
    if (!g_getCell || !g_setCell || !g_site) return false;
    *grid = g_site + g_gridOff;
    return true;
}
struct GridInfo { std::uint32_t w, h; float cell; std::int32_t ox, oz; };
bool ReadGrid(std::uintptr_t site, GridInfo* gi) {
    __try {
        gi->w = *(std::uint32_t*)(site + g_gf.columns); gi->h = *(std::uint32_t*)(site + g_gf.rows);
        gi->cell = *(float*)(site + g_gf.cell);
        gi->ox = *(std::int32_t*)(site + g_gf.ox); gi->oz = *(std::int32_t*)(site + g_gf.oz);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return gi->w && gi->h && gi->w <= 16384 && gi->h <= 16384 && gi->cell > 0.01f && gi->cell < 100.0f;
}
// ---- water: a depth in metres per ground cell, in a float array the grid points to (indexed like the terrain cells).
// The game's own writer SetWater(grid, cell, depth) queues a change, and drops writes once 0x20000 changes are queued;
// the loader stops at half of that, to leave room for the game's own. The queue has one of two forms, and the list for the
// build has the rows of one of them:
// - Hash (until Steam 27678834): a node hash, with its buckets, how many they are and the number of changes (64-bit)
// - Map (since Steam 27700264): an open-addressing map (keys at +0, count (32-bit) at +8, slots at +0x10, capacity at
//   +0x18) with the values (floats) in a vector of their own. The game's own lookup Find(map, cell) gives the index into
//   the values, or -1; it only reads
// Without those rows terrain.water is nil and terrain.add_water / remove_water do nothing. The same on two old builds that have
// the rows: veilednet's loader leaves water off there, and so does ours.
enum class WaterKind { None, Hash, Map };
struct WaterFields { std::uint32_t depths = 0, changes = 0, buckets = 0, bucketCount = 0, map = 0, values = 0; } g_wf;
WaterKind g_waterKind = WaterKind::None;
std::uint32_t g_setWater = 0, g_waterFind = 0;
const std::uint32_t kWaterBudget = 0x20000;
const double kWaterMax = 100.0;                            // metres: the most one call adds, and the most a cell is given
void FindWater() {
    g_wf = {}; g_waterKind = WaterKind::None; g_setWater = g_waterFind = 0;
    if (!g_setCell) return;                                // the ground's own line in the log says what is missing
    const std::string_view id = g_api && g_api->version >= 3 && g_api->game_id ? g_api->game_id : "";
    if (id == "a6b08be93651" || id == "6b14b4017d86") {    // 27427751, 27489676
        Log("terrain.water: off on this build of the game, as in veilednet's loader");
        return;
    }
    const bool map = numbers::Has("water.map");
    const bool all = map
        ? numbers::Part("terrain.water", { { "ground.set_water", &g_setWater }, { "water.depths", &g_wf.depths }, { "water.map", &g_wf.map },
              { "water.map_count", &g_wf.changes }, { "water.values", &g_wf.values }, { "water.find", &g_waterFind } }, Log)
        : numbers::Part("terrain.water", { { "ground.set_water", &g_setWater }, { "water.depths", &g_wf.depths },
              { "water.changes", &g_wf.changes }, { "water.buckets", &g_wf.buckets }, { "water.bucket_count", &g_wf.bucketCount } }, Log);
    if (all) g_waterKind = map ? WaterKind::Map : WaterKind::Hash;
    else { g_wf = {}; g_setWater = g_waterFind = 0; }
}
bool WaterArray(std::uintptr_t g, float** a) {
    if (!g_wf.depths) return false;
    __try { *a = *(float**)(g + g_wf.depths); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return *a != nullptr;
}
// how many changes the game has queued, or false when it cannot be read
bool WaterQueued(std::uintptr_t g, std::uint64_t* n) {
    __try {
        if (g_waterKind == WaterKind::Hash) { *n = *(std::uint64_t*)(g + g_wf.changes); return true; }
        if (g_waterKind == WaterKind::Map) { *n = *(std::uint32_t*)(g + g_wf.changes); return true; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
// the change the writer has queued for a cell that the depth array does not show yet. Hash: bucket = cell % count, each
// bucket holding the node before its first. Map: the game's own Find
struct WaterNode { WaterNode* next; std::uint32_t cell; float depth; };
bool WaterPending(std::uintptr_t g, std::uint32_t cell, float* depth) {
    __try {
        if (g_waterKind == WaterKind::Map) {
            if (!*(std::uint32_t*)(g + g_wf.changes)) return false;
            using FindFn = std::uint32_t (*)(std::uintptr_t, std::uint32_t);
            std::uint32_t i = ((FindFn)(Base() + g_waterFind))(g + g_wf.map, cell);
            if (i == 0xFFFFFFFFu) return false;
            float* v = *(float**)(g + g_wf.values);
            if (!v) return false;
            *depth = v[i];
            return true;
        }
        if (g_waterKind != WaterKind::Hash) return false;
        std::uint64_t nb = *(std::uint64_t*)(g + g_wf.bucketCount);
        WaterNode** buckets = *(WaterNode***)(g + g_wf.buckets);
        if (!nb || !buckets || !*(std::uint64_t*)(g + g_wf.changes)) return false;
        const std::uint64_t b = cell % nb;
        if (!buckets[b]) return false;
        int guard = 0;
        for (const WaterNode* n = buckets[b]->next; n && guard++ < 0x40000; n = n->next) {
            if (n->cell % nb != b) return false;           // that node is in another bucket
            if (n->cell == cell) { *depth = n->depth; return true; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
// water edits are off in a multiplayer session: tried on d92831bb5c11, a change the host's script queued was gone two
// seconds later on the host's own game and never reached the other player, so a session handles water some other
// way. Also off when this build's session flag was not found, since a session could not be told apart
bool WaterSessionOff() { return !g_ss.online || Online(); }
bool WaterSessionRefused(const char* fn) {
    if (!WaterSessionOff()) return false;
    static std::vector<std::string> told;
    for (auto& t : told) if (t == fn) return true;
    told.push_back(fn);
    Log("luau: %s: not done, water edits only work in single player for now%s", fn,
        g_ss.online ? "" : " (this game's session flag was not found)");
    return true;
}
// the grid cell under one coordinate, counted from the grid's first; false when it is more than `margin` cells outside
// the grid. Compared as a double: a point far away has a cell number that no int holds
bool CellAlong(double at, float size, std::int32_t origin, std::uint32_t count, int margin, int* cell) {
    const double c = std::floor(at / size) - origin;
    if (!(c >= -margin && c < (double)count + margin)) return false;
    *cell = (int)c;
    return true;
}
// the water over one cell, in metres, with a change the game has queued but not applied yet; false when
// unsupported or the point is off the grid
bool WaterAt(double x, double z, double* depth) {
    std::uintptr_t g; GridInfo gi; float* a;
    if (!std::isfinite(x) || !std::isfinite(z)) return false;
    if (!g_setWater || !Grid(&g) || !ReadGrid(g_site, &gi) || !WaterArray(g, &a)) return false;
    int ix, iz;
    if (!CellAlong(x, gi.cell, gi.ox, gi.w, 0, &ix) || !CellAlong(z, gi.cell, gi.oz, gi.h, 0, &iz)) return false;
    std::uint32_t idx = (std::uint32_t)iz * gi.w + (std::uint32_t)ix;
    float pending;
    if (WaterPending(g, idx, &pending)) { *depth = pending; return std::isfinite(pending); }
    __try { *depth = a[idx]; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return std::isfinite(*depth);
}
// add (or take) `amount` metres of water over every cell within `radius`; returns the cubic metres changed
// (negative: taken). Each cell starts from what the game has queued for it, if anything, so two calls on the same
// cell add up. A pond refills taken cells, so a repeated call is needed
double WaterNow(double x, double z, double radius, double amount, bool add) {
    std::uintptr_t g; GridInfo gi; float* a;
    if (!g_setWater || WaterSessionOff() || !Grid(&g) || !ReadGrid(g_site, &gi) || !WaterArray(g, &a)) return 0;
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(radius) || !(radius > 0)) return 0;
    if (!(amount > 0) || !std::isfinite(amount)) return 0;
    if (radius > 12) radius = 12;
    if (amount > kWaterMax) amount = kWaterMax;
    using SetFn = void (*)(std::uintptr_t, std::uint32_t, float);
    auto set = (SetFn)(Base() + g_setWater);
    int r = (int)std::ceil(radius / gi.cell);
    int cx, cz;                                        // may lie up to r cells beside the grid: the brush still reaches in
    if (!CellAlong(x, gi.cell, gi.ox, gi.w, r, &cx) || !CellAlong(z, gi.cell, gi.oz, gi.h, r, &cz)) return 0;
    double area = (double)gi.cell * gi.cell, total = 0;
    static bool told = false;
    for (int dz = -r; dz <= r; dz++) for (int dx = -r; dx <= r; dx++) {
        int ix = cx + dx, iz = cz + dz;
        if (ix < 0 || iz < 0 || ix >= (int)gi.w || iz >= (int)gi.h) continue;
        double px = (ix + gi.ox + 0.5) * gi.cell - x, pz = (iz + gi.oz + 0.5) * gi.cell - z;
        if (px * px + pz * pz > radius * radius) continue;
        std::uint32_t idx = (std::uint32_t)iz * gi.w + (std::uint32_t)ix;
        __try {
            std::uint64_t queued = 0;
            if (!WaterQueued(g, &queued) || queued + 1 >= kWaterBudget / 2) {   // half of the game's list: the rest is left to its own changes
                if (!told) { told = true; Log("luau: terrain water: half of the game's edit budget is used, the rest of the edit was not made"); }
                return total;
            }
            float now = a[idx], pending;
            if (WaterPending(g, idx, &pending)) now = pending;
            if (!std::isfinite(now) || now < 0) now = 0;
            if (add && now >= kWaterMax) continue;               // already at the limit: leave it, do not cut it down
            double want = add ? (std::min)(now + amount, kWaterMax) : (std::max)(0.0, now - amount);
            const float send = (float)want;                  // what the writer is given, and so what is counted
            if (send == now) continue;
            set(g, idx, send);
            total += ((double)send - now) * area;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return total; }
    }
    return total;
}
// change every cell within `radius` of (x, z): fn(height now, cell centre distance) -> new height; the top layer
// takes the difference (a dig eats down through the layers). Returns the cubic metres added (negative: removed)
enum class Shape { Dig, Fill, Flatten, WaterAdd, WaterRemove };
struct HeldEdit { double x, z, r, a; Shape shape; int mat; };
std::vector<HeldEdit> g_held;
// water edits made while the site loads are held apart from the ground ones, so a script that calls remove_water every
// tick cannot push out somebody's dig: 64 at most, and a call like the one just before (same place, same kind) keeps
// the larger amount (a script that calls every tick while the site loads would otherwise add up to a flood)
struct HeldWater { double x, z, r, a; bool add; };
std::vector<HeldWater> g_heldWater;
void HoldWater(double x, double z, double radius, double amount, bool add) {
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(radius) || !(radius > 0) || !(amount > 0) || !std::isfinite(amount)) return;
    if (amount > kWaterMax) amount = kWaterMax;
    if (!g_heldWater.empty()) {
        HeldWater& h = g_heldWater.back();
        if (h.x == x && h.z == z && h.r == radius && h.add == add) { h.a = (std::max)(h.a, amount); return; }
    }
    static bool told = false;
    if (g_heldWater.size() >= 64) { if (!told) { told = true; Log("luau: terrain water: 64 water edits are held while the site loads, the others are dropped"); } return; }
    g_heldWater.push_back({ x, z, radius, amount, add });
}
ULONGLONG g_siteAt = 0;                                    // when this site started (its load overwrites early edits)
double EditNow(double x, double z, double radius, double amount, Shape shape, int material);
double EditGround(double x, double z, double radius, double amount, Shape shape, int material) {
    if (shape == Shape::WaterAdd || shape == Shape::WaterRemove) {
        if (!g_setWater) return 0;                            // no water writer on this game: nothing to hold either
        if (GetTickCount64() - g_siteAt < 3000) { HoldWater(x, z, radius, amount, shape == Shape::WaterAdd); return 0; }
        return EditNow(x, z, radius, amount, shape, material);
    }
    if (GetTickCount64() - g_siteAt < 3000) {             // still loading: held, applied 3 s in (SetSite)
        if (g_held.size() < 256) g_held.push_back({ x, z, radius, amount, shape, material });
        return 0;
    }
    return EditNow(x, z, radius, amount, shape, material);
}
void ApplyHeldEdits() {
    if ((g_held.empty() && g_heldWater.empty()) || GetTickCount64() - g_siteAt < 3000) return;
    auto todo = std::move(g_held); g_held.clear();
    auto water = std::move(g_heldWater); g_heldWater.clear();
    for (auto& e : todo) EditNow(e.x, e.z, e.r, e.a, e.shape, e.mat);
    for (auto& e : water) WaterNow(e.x, e.z, e.r, e.a, e.add);
    Log("luau: terrain: %zu edit(s) made while the site loaded, applied now", todo.size() + water.size());
}
double EditNow(double x, double z, double radius, double amount, Shape shape, int material) {
    if (shape == Shape::WaterAdd || shape == Shape::WaterRemove) return WaterNow(x, z, radius, amount, shape == Shape::WaterAdd);
    std::uintptr_t g; GridInfo gi;
    if (!Grid(&g) || !ReadGrid(g_site, &gi)) return 0;
    if (radius > 12) radius = 12;
    using GetFn = std::uint8_t* (*)(std::uintptr_t, std::uint32_t);
    using SetFn = void (*)(std::uintptr_t, std::uint32_t, const void*);
    auto get = (GetFn)(Base() + g_getCell); auto set = (SetFn)(Base() + g_setCell);
    int r = (int)std::ceil(radius / gi.cell);
    int cx = (int)std::floor(x / gi.cell) - gi.ox, cz = (int)std::floor(z / gi.cell) - gi.oz;
    double area = (double)gi.cell * gi.cell, total = 0;
    for (int dz = -r; dz <= r; dz++) for (int dx = -r; dx <= r; dx++) {
        int ix = cx + dx, iz = cz + dz;
        if (ix < 0 || iz < 0 || ix >= (int)gi.w || iz >= (int)gi.h) continue;
        double px = (ix + gi.ox + 0.5) * gi.cell - x, pz = (iz + gi.oz + 0.5) * gi.cell - z, dist = std::sqrt(px * px + pz * pz);
        if (dist > radius) continue;
        double edge = radius > gi.cell ? (std::min)(1.0, (radius - dist) / (std::max)(gi.cell * 2.0, radius * 0.35)) : 1.0;
        std::uint32_t idx = (std::uint32_t)iz * gi.w + (std::uint32_t)ix;
        std::uint8_t c[32];
        __try { std::uint8_t* p = get(g, idx); if (!p) continue; memcpy(c, p, 32); } __except (EXCEPTION_EXECUTE_HANDLER) { return total; }
        float* th = (float*)(c + g_gf.layers);
        float bottom; memcpy(&bottom, c, 4);
        double now = (double)bottom + th[0] + th[1] + th[2] + th[3], want = now;
        if (shape == Shape::Dig) want = now - amount * edge;
        else if (shape == Shape::Fill) want = now + amount * edge;
        else want = now + (amount - now) * edge;
        if (want < bottom) want = bottom;                   // no layer can go below none
        double diff = want - now;
        if (std::fabs(diff) < 1e-4) continue;
        if (diff > 0) {                                   // onto the top layer (or a new one of `material`)
            int top = 3; while (top > 0 && th[top] <= 0) top--;
            if (material >= 0 && material < 256 && c[g_gf.ids + top] != material && th[top] > 0 && top < 3) { top++; c[g_gf.ids + top] = (std::uint8_t)material; }
            else if (material >= 0 && material < 256 && th[top] <= 0) c[g_gf.ids + top] = (std::uint8_t)material;
            th[top] += (float)diff;
        } else {                                          // off the top, down through the layers
            double left = -diff;
            for (int l = 3; l >= 0 && left > 0; l--) { double take = (std::min<double>)(th[l], left); th[l] -= (float)take; left -= take; }
        }
        __try { set(g, idx, c); } __except (EXCEPTION_EXECUTE_HANDLER) { return total; }
        total += diff * area;
    }
    return total;
}
// terrain.dig(x, z, radius, depth) / terrain.fill(x, z, radius, height [, material id]) /
// terrain.flatten(x, z, radius, ground height): cubic metres moved (dig: removed, as a positive number)
int TerrainDig(void* L) {
    if (GuestRefused("terrain.dig")) { L_.pushnumber(L, 0); return 1; }
    double v = EditGround(L_.checknumber(L, 1), L_.checknumber(L, 2), L_.checknumber(L, 3), L_.checknumber(L, 4), Shape::Dig, -1);
    L_.pushnumber(L, -v); return 1;
}
int TerrainFill(void* L) {
    if (GuestRefused("terrain.fill")) { L_.pushnumber(L, 0); return 1; }
    int mat = L_.type(L, 5) == 3 ? (int)L_.checknumber(L, 5) : -1;
    L_.pushnumber(L, EditGround(L_.checknumber(L, 1), L_.checknumber(L, 2), L_.checknumber(L, 3), L_.checknumber(L, 4), Shape::Fill, mat));
    return 1;
}
int TerrainFlatten(void* L) {
    if (GuestRefused("terrain.flatten")) { L_.pushnumber(L, 0); return 1; }
    L_.pushnumber(L, EditGround(L_.checknumber(L, 1), L_.checknumber(L, 2), L_.checknumber(L, 3), L_.checknumber(L, 4), Shape::Flatten, -1));
    return 1;
}
// terrain.water(x, z) -> metres of water over the ground there (0 when dry), or nil when this game build is not
// supported or the point is off the site's grid. A change made a moment ago shows right away (the pending list is read)
int TerrainWater(void* L) {
    double x = L_.checknumber(L, 1), z = L_.checknumber(L, 2), d = 0;
    if (!WaterAt(x, z, &d)) { L_.pushnil(L); return 1; }
    L_.pushnumber(L, d);
    return 1;
}
// terrain.add_water(x, z, radius, depth) / terrain.remove_water(x, z, radius, depth): puts `depth` metres on every
// cell within `radius` (12 at most) or takes up to that much off. Returns the cubic metres changed (a positive
// number for both); 0 when unsupported. Water flows: a taken-from cell is refilled by its neighbours within a few
// steps, so remove_water in a pond has to be repeated and only part of what it counts stays away
int TerrainAddWater(void* L) {
    if (WaterSessionRefused("terrain.add_water") || GuestRefused("terrain.add_water")) { L_.pushnumber(L, 0); return 1; }
    L_.pushnumber(L, EditGround(L_.checknumber(L, 1), L_.checknumber(L, 2), L_.checknumber(L, 3), L_.checknumber(L, 4), Shape::WaterAdd, -1));
    return 1;
}
int TerrainRemoveWater(void* L) {
    if (WaterSessionRefused("terrain.remove_water") || GuestRefused("terrain.remove_water")) { L_.pushnumber(L, 0); return 1; }
    L_.pushnumber(L, -EditGround(L_.checknumber(L, 1), L_.checknumber(L, 2), L_.checknumber(L, 3), L_.checknumber(L, 4), Shape::WaterRemove, -1));
    return 1;
}
// terrain.height(x, z) -> metres, or nil
int TerrainHeight(void* L) {
    double x = L_.checknumber(L, 1), z = L_.checknumber(L, 2), h = 0;
    if (!GroundHeight(x, z, &h)) { L_.pushnil(L); return 1; }
    L_.pushnumber(L, h);
    return 1;
}
// terrain.material(x, y, z) -> name, id (nil when the point is in no material)
int TerrainMaterial(void* L) {
    double x = L_.checknumber(L, 1), y = L_.checknumber(L, 2), z = L_.checknumber(L, 3);
    int id = -1; char name[64];
    if (!GroundMaterial(x, y, z, &id, name, sizeof name) || id == -1) { L_.pushnil(L); return 1; }
    L_.pushstring(L, name);
    L_.pushinteger(L, id);
    return 2;
}

// ---- loader.stats(): how fast the game runs, timed by the loader itself (the game's own timer report is not read).
// The loader notes the clock at each simulation tick (SetSite) and each frame (NoteFrame); the last 60 of each give
// the rate and the longest gap. Same on every build that has the tick and frame hooks.
struct Pace {
    static const int N = 60;
    double t[N]; unsigned n = 0;
    // a gap of over a second (paused, loading) starts the window again, so the rate is not dragged down afterwards
    void Note(double ms) { if (n && ms - t[(n - 1) % N] > 1000) n = 0; t[n % N] = ms; n++; }
    // avg interval, longest interval, rate per second; false until two samples or when the last one is over a second old
    bool Read(double now, double* avg, double* worst, double* rate) const {
        unsigned c = n < (unsigned)N ? n : (unsigned)N;
        if (c < 2) return false;
        double first = t[(n - c) % N], last = t[(n - 1) % N];
        if (now - last > 1000) { *avg = *worst = *rate = 0; return true; }
        *worst = 0;
        for (unsigned i = n - c + 1; i < n; i++) { double d = t[i % N] - t[(i - 1) % N]; if (d > *worst) *worst = d; }
        *avg = (last - first) / (c - 1); *rate = *avg > 0 ? 1000.0 / *avg : 0;
        return true;
    }
};
Pace g_tickPace, g_framePace;
SRWLOCK g_paceLock = SRWLOCK_INIT;
double NowMs() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q; }();
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}
// loader.stats() -> { fps, frame_ms, frame_ms_max, tick_rate, tick_ms, tick_ms_max }: frames and simulation ticks
// over the last 60 of each (the game runs 60 ticks a second; less means the simulation is behind). All six fields
// are always there, so a script can compare them without a nil check: 0 where there is no reading yet (before two
// samples, right after a pause or a hitch over a second, and while nothing has come for a second)
int LoaderStats(void* L) {
    double now = NowMs(), fa = 0, fw = 0, fr = 0, ta = 0, tw = 0, tr = 0;
    AcquireSRWLockShared(&g_paceLock);
    Pace tp = g_tickPace, fp = g_framePace;
    ReleaseSRWLockShared(&g_paceLock);
    fp.Read(now, &fa, &fw, &fr);                          // leaves the zeros when there is no reading
    tp.Read(now, &ta, &tw, &tr);
    L_.createtable(L, 0, 6);
    L_.pushnumber(L, fr); L_.setfield(L, -2, "fps");
    L_.pushnumber(L, fa); L_.setfield(L, -2, "frame_ms");
    L_.pushnumber(L, fw); L_.setfield(L, -2, "frame_ms_max");
    L_.pushnumber(L, tr); L_.setfield(L, -2, "tick_rate");
    L_.pushnumber(L, ta); L_.setfield(L, -2, "tick_ms");
    L_.pushnumber(L, tw); L_.setfield(L, -2, "tick_ms_max");
    return 1;
}
// ---- 2.4.0: loader.gauge, the store table, world.events

// loader.gauge(id, label, value, min, max [, seconds]): a bar on screen (right side, the paper look), kept for
// `seconds` (1 by default, so a script that sets it every tick keeps it up); loader.gauge(id, nil) takes it off
struct GaugeLine { std::string id, label; double v, lo, hi; ULONGLONG until; };
std::vector<GaugeLine> g_gauges;
int LoaderGauge(void* L) {
    const char* id = L_.checklstring(L, 1, nullptr);
    bool off = L_.type(L, 2) == 0;
    GaugeLine g{ id, "", 0, 0, 1, 0 };
    if (!off) {
        g.label = std::string(L_.tolstring(L, 2, nullptr)).substr(0, 60);
        g.v = L_.checknumber(L, 3);
        g.lo = L_.type(L, 4) == 3 ? L_.checknumber(L, 4) : 0;
        g.hi = L_.type(L, 5) == 3 ? L_.checknumber(L, 5) : 1;
        double secs = L_.type(L, 6) == 3 ? L_.checknumber(L, 6) : 1.0;
        if (secs < 0.05) secs = 0.05; if (secs > 600) secs = 600;
        g.until = GetTickCount64() + (ULONGLONG)(secs * 1000);
    }
    AcquireSRWLockExclusive(&g_showLock);
    auto it = g_gauges.begin();
    while (it != g_gauges.end() && it->id != id) ++it;
    if (off) { if (it != g_gauges.end()) g_gauges.erase(it); }
    else if (it != g_gauges.end()) *it = g;
    else if (g_gauges.size() < 12) g_gauges.push_back(g);
    ReleaseSRWLockExclusive(&g_showLock);
    return 0;
}

// store.get(mod, key) / store.set(mod, key, value) / store.keys(mod) / store.clear(mod): values a mod keeps
// between game starts (text, numbers, true/false), in mods\.data\<mod>.txt, one "key=type:value" a line.
// Written at most once a second, and when the game leaves a site.
struct StoreVal { char t; std::string s; double n; };
struct StoreMod { std::map<std::string, StoreVal> v; bool loaded = false, dirty = false; };
std::map<std::string, StoreMod> g_store;
std::mutex g_storeLock;
ULONGLONG g_storeAt = 0;
std::wstring StorePath(const std::string& mod) {
    wchar_t w[MAX_PATH]; GetModuleFileNameW(nullptr, w, MAX_PATH);
    std::wstring p(w); p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"mods\\.data";
    CreateDirectoryW(p.c_str(), nullptr);
    return p + L"\\" + std::wstring(mod.begin(), mod.end()) + L".txt";
}
bool StoreName(const char* m) {
    if (!m || !*m || strlen(m) > 64) return false;
    for (const char* c = m; *c; c++) if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-') return false;
    return true;
}
StoreMod& StoreGet(const std::string& mod) {
    StoreMod& s = g_store[mod];
    if (s.loaded) return s;
    s.loaded = true;
    FILE* f = _wfopen(StorePath(mod).c_str(), L"rb");
    if (!f) return s;
    char line[4200];
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line); while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        char* eq = strchr(line, '='); if (!eq || eq[1] == 0 || eq[2] != ':') continue;
        *eq = 0; StoreVal v{ eq[1], "", 0 };
        const char* val = eq + 3;
        if (v.t == 'n') v.n = atof(val); else if (v.t == 'b') v.n = val[0] == '1'; else if (v.t == 's') {
            for (const char* c = val; *c; c++) {             // \n and \\ kept escaped in the file
                if (*c == '\\' && c[1] == 'n') { v.s += '\n'; c++; } else if (*c == '\\' && c[1] == '\\') { v.s += '\\'; c++; } else v.s += *c;
            }
        } else continue;
        s.v[line] = v;
    }
    fclose(f);
    return s;
}
void StoreFlush(bool now) {
    std::lock_guard<std::mutex> lk(g_storeLock);
    ULONGLONG t = GetTickCount64();
    if (!now && t - g_storeAt < 1000) return;
    g_storeAt = t;
    for (auto& [mod, s] : g_store) {
        if (!s.dirty) continue;
        std::wstring p = StorePath(mod), tmp = p + L".tmp";
        FILE* f = _wfopen(tmp.c_str(), L"wb");
        if (!f) { Log("store: %s: could not write %ls", mod.c_str(), p.c_str()); continue; }
        for (auto& [k, v] : s.v) {
            if (v.t == 'n') fprintf(f, "%s=n:%.17g\n", k.c_str(), v.n);
            else if (v.t == 'b') fprintf(f, "%s=b:%d\n", k.c_str(), v.n != 0);
            else {
                std::string e; for (char c : v.s) { if (c == '\n') e += "\\n"; else if (c == '\\') e += "\\\\"; else if (c != '\r') e += c; }
                fprintf(f, "%s=s:%s\n", k.c_str(), e.c_str());
            }
        }
        bool ok = !ferror(f);
        if (!fclose(f) && ok && MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) s.dirty = false;
        else Log("store: save failed for %s, will retry", mod.c_str());
    }
}
struct StoreAtExit { ~StoreAtExit() { __try { StoreFlush(true); } __except (EXCEPTION_EXECUTE_HANDLER) {} } } g_storeAtExit;
const char* StoreMod_(void* L) {
    const char* m = L_.checklstring(L, 1, nullptr);
    if (!StoreName(m)) L_.error(L, "store: the mod name is letters, digits, _ and - (64 at most)");
    return m;
}
int StoreGetL(void* L) {
    const char* m = StoreMod_(L); const char* k = L_.checklstring(L, 2, nullptr);
    std::lock_guard<std::mutex> lk(g_storeLock);
    auto& s = StoreGet(m); auto it = s.v.find(k);
    if (it == s.v.end()) { L_.pushnil(L); return 1; }
    if (it->second.t == 'n') L_.pushnumber(L, it->second.n);
    else if (it->second.t == 'b') L_.pushboolean(L, it->second.n != 0);
    else L_.pushlstring(L, it->second.s.data(), it->second.s.size());
    return 1;
}
int StoreSetL(void* L) {
    const char* m = StoreMod_(L); size_t kl = 0; const char* k = L_.checklstring(L, 2, &kl);
    if (!kl || kl > 128 || strpbrk(k, "=\r\n")) L_.error(L, "store.set: a key is 1 to 128 characters without = or line breaks");
    int t = L_.type(L, 3);
    StoreVal v{ 0, "", 0 };
    if (t == 3) { v.t = 'n'; v.n = L_.checknumber(L, 3); }
    else if (t == 1) { v.t = 'b'; v.n = L_.toboolean(L, 3); }
    else if (t == 5) { size_t n = 0; const char* s = L_.checklstring(L, 3, &n); if (n > 4000) L_.error(L, "store.set: text is 4000 characters at most"); v.t = 's'; v.s.assign(s, n); }
    else if (t != 0) L_.error(L, "store.set: a value is text, a number, true/false or nil");
    std::lock_guard<std::mutex> lk(g_storeLock);
    auto& s = StoreGet(m);
    if (!v.t) s.v.erase(k);
    else { if (s.v.size() >= 1000 && !s.v.count(k)) L_.error(L, "store.set: 1000 keys a mod at most"); s.v[k] = v; }
    s.dirty = true;
    return 0;
}
int StoreKeysL(void* L) {
    const char* m = StoreMod_(L);
    std::lock_guard<std::mutex> lk(g_storeLock);
    auto& s = StoreGet(m);
    L_.createtable(L, (int)s.v.size(), 0);
    int i = 0;
    for (auto& kv : s.v) { L_.pushinteger(L, ++i); L_.pushstring(L, kv.first.c_str()); L_.rawset(L, -3); }
    return 1;
}
int StoreClearL(void* L) {
    const char* m = StoreMod_(L);
    std::lock_guard<std::mutex> lk(g_storeLock);
    auto& s = StoreGet(m); s.v.clear(); s.dirty = true;
    return 0;
}

// world.events([since]) -> list, cursor: what happened on the site since `since` (a cursor an earlier call gave;
// nothing: only the cursor, to start from now). Each event: { n = number, kind = "added" | "removed" |
// "boarded" | "left" | "site", name = machine name (site: "entered" / "left") , tick = site tick }.
// The loader looks once a tick; the last 256 events are kept.
struct Ev { std::int64_t n; const char* kind; std::string name; std::int32_t tick; };
std::vector<Ev> g_events;
std::int64_t g_evN = 0;
SRWLOCK g_evLock = SRWLOCK_INIT;
std::vector<std::string> g_evMachines;
std::string g_evInside;
// Only retain history once a consumer has asked for an event cursor.
std::atomic<bool> g_watchEvents{false};
void EvAdd(const char* kind, const std::string& name, std::int32_t tick) {
    AcquireSRWLockExclusive(&g_evLock);
    g_events.push_back({ ++g_evN, kind, name, tick });
    if (g_events.size() > 256) g_events.erase(g_events.begin(), g_events.begin() + (g_events.size() - 256));
    ReleaseSRWLockExclusive(&g_evLock);
}
void EvPoll(std::uintptr_t site, bool newSite) {
    std::int32_t tick = 0; ReadSite(g_sf.tick, &tick, 4);
    if (newSite) {
        g_evMachines.clear(); g_evInside.clear();
        static bool inSite = false;                          // the site object can change once while loading
        if (inSite != (site != 0)) EvAdd("site", site ? "entered" : "left", tick);
        inSite = site != 0;
        if (!site) return;
    }
    if (!site || !g_api) return;
    std::vector<std::string> now;
    char nm[128];
    for (int i = 0, n = ml::MachineCount(site); i < n; i++) {
        std::uintptr_t m = ml::Machine(site, i);
        if (m && g_api->MachineName(m, nm, sizeof nm)) now.push_back(nm);
    }
    std::sort(now.begin(), now.end());
    if (!newSite) {
        std::vector<std::string> a, r;
        std::set_difference(now.begin(), now.end(), g_evMachines.begin(), g_evMachines.end(), std::back_inserter(a));
        std::set_difference(g_evMachines.begin(), g_evMachines.end(), now.begin(), now.end(), std::back_inserter(r));
        for (auto& x : a) EvAdd("added", x, tick);
        for (auto& x : r) EvAdd("removed", x, tick);
    }
    g_evMachines.swap(now);
    std::uintptr_t c = g_api->Controlled(site);
    std::string in = c && g_api->MachineName(c, nm, sizeof nm) ? nm : "";
    if (!strncmp(in.c_str(), "walker", 6)) in.clear();      // on foot: the player's own walker is not a machine
    if (in != g_evInside) {
        if (!g_evInside.empty()) EvAdd("left", g_evInside, tick);
        if (!in.empty()) EvAdd("boarded", in, tick);
        g_evInside = in;
    }
}
int WorldEvents(void* L) {
    g_watchEvents.store(true, std::memory_order_relaxed);
    bool from = L_.type(L, 1) == 3;
    std::int64_t since = from ? (std::int64_t)L_.checknumber(L, 1) : 0;
    AcquireSRWLockShared(&g_evLock);
    std::int64_t cur = g_evN;
    std::vector<Ev> out;
    if (from) for (auto& e : g_events) if (e.n > since) out.push_back(e);
    ReleaseSRWLockShared(&g_evLock);
    L_.createtable(L, (int)out.size(), 0);
    int i = 0;
    for (auto& e : out) {
        L_.pushinteger(L, ++i);
        L_.createtable(L, 0, 4);
        L_.pushnumber(L, (double)e.n); L_.setfield(L, -2, "n");
        L_.pushstring(L, e.kind); L_.setfield(L, -2, "kind");
        L_.pushstring(L, e.name.c_str()); L_.setfield(L, -2, "name");
        L_.pushinteger(L, e.tick); L_.setfield(L, -2, "tick");
        L_.rawset(L, -3);
    }
    L_.pushnumber(L, (double)cur);
    return 2;
}

void SetFn(void* L, const char* lib, const char* name, int (*fn)(void*)) {
    L_.pushcclosurek(L, fn, name, 0, nullptr);
    L_.setfield(L, -2, name);
    (void)lib;
}

// what the game's own scripts already have: a code mod may not replace these
bool Reserved(const char* lib) {
    static const char* k[] = { "machine", "math", "string", "table", "coroutine", "utf8", "bit32", "buffer",
                               "vector", "os", "debug", "_G", "print", "require", nullptr };
    for (int i = 0; k[i]; i++) if (!strcmp(lib, k[i])) return true;
    return false;
}

// put the libraries into a script's state; _G is still writable here
void Install(void* L) {
    std::vector<Fn> fns;
    { std::lock_guard<std::mutex> lk(g_fnLock); fns = g_fns; }
    int top = L_.gettop(L);
    L_.createtable(L, 0, 16);
    L_.pushstring(L, g_api ? g_api->loader_version : ""); L_.setfield(L, -2, "version");
    L_.pushstring(L, g_api && g_api->version >= 3 ? g_api->game_id : ""); L_.setfield(L, -2, "game_id");
    L_.pushstring(L, g_api && g_api->version >= 3 ? g_api->game_version : ""); L_.setfield(L, -2, "game_version");
    SetFn(L, "loader", "log", &LibLog);
    SetFn(L, "loader", "toast", &LibToast);
    SetFn(L, "loader", "player_pos", &LibPlayerPos);
    SetFn(L, "loader", "controlled", &LibControlled);
    SetFn(L, "loader", "spawn", &LoaderSpawn);
    SetFn(L, "loader", "key_held", &LoaderKeyHeld);
    SetFn(L, "loader", "key_pressed", &LoaderKeyPressed);
    SetFn(L, "loader", "show", &LoaderShow);
    SetFn(L, "loader", "marker", &LoaderMarker);
    SetFn(L, "loader", "session", &LibSession);
    SetFn(L, "loader", "is_host", &LibIsHost);
    SetFn(L, "loader", "simulator", &LibSimulator);
    SetFn(L, "loader", "simulated_here", &LibSimulatedHere);
    SetFn(L, "loader", "gauge", &LoaderGauge);
    SetFn(L, "loader", "stats", &LoaderStats);
    for (auto& f : fns) if (f.lib == "loader") SetFn(L, "loader", f.name.c_str(), f.fn);
    L_.setfield(L, ML_LUA_GLOBALSINDEX, "loader");
    L_.createtable(L, 0, 8);
    SetFn(L, "world", "tick", &WorldTick);
    SetFn(L, "world", "weather", &WorldWeather);
    SetFn(L, "world", "machines", &WorldMachines);
    SetFn(L, "world", "find", &WorldFind);
    SetFn(L, "world", "nearest", &WorldNearest);
    for (auto& f : fns) if (f.lib == "world") SetFn(L, "world", f.name.c_str(), f.fn);
    SetFn(L, "world", "info", &WorldInfo);
    SetFn(L, "world", "set_weather", &WorldSetWeather);
    SetFn(L, "world", "move", &WorldMove);
    SetFn(L, "world", "money", &WorldMoney);
    SetFn(L, "world", "add_money", &WorldAddMoney);
    SetFn(L, "world", "remove", &WorldRemove);
    SetFn(L, "world", "jobs", &WorldJobs);
    SetFn(L, "world", "complete_job", &WorldCompleteJob);
    SetFn(L, "world", "events", &WorldEvents);
    L_.setfield(L, ML_LUA_GLOBALSINDEX, "world");
    L_.createtable(L, 0, 4);
    SetFn(L, "terrain", "height", &TerrainHeight);
    SetFn(L, "terrain", "material", &TerrainMaterial);
    SetFn(L, "terrain", "dig", &TerrainDig);
    SetFn(L, "terrain", "fill", &TerrainFill);
    SetFn(L, "terrain", "flatten", &TerrainFlatten);
    SetFn(L, "terrain", "water", &TerrainWater);
    SetFn(L, "terrain", "add_water", &TerrainAddWater);
    SetFn(L, "terrain", "remove_water", &TerrainRemoveWater);
    for (auto& f : fns) if (f.lib == "terrain") SetFn(L, "terrain", f.name.c_str(), f.fn);
    L_.setfield(L, ML_LUA_GLOBALSINDEX, "terrain");
    L_.createtable(L, 0, 4);
    SetFn(L, "store", "get", &StoreGetL);
    SetFn(L, "store", "set", &StoreSetL);
    SetFn(L, "store", "keys", &StoreKeysL);
    SetFn(L, "store", "clear", &StoreClearL);
    L_.setfield(L, ML_LUA_GLOBALSINDEX, "store");
    // code mods' own tables
    std::vector<std::string> done;
    for (auto& f : fns) {
        if (f.lib == "loader" || f.lib == "world" || f.lib == "terrain" || f.lib == "store") continue;
        bool seen = false;
        for (auto& d : done) if (d == f.lib) seen = true;
        if (seen) continue;
        done.push_back(f.lib);
        L_.createtable(L, 0, 8);
        for (auto& g : fns) if (g.lib == f.lib) SetFn(L, g.lib.c_str(), g.name.c_str(), g.fn);
        L_.setfield(L, ML_LUA_GLOBALSINDEX, f.lib.c_str());
    }
    L_.settop(L, top);
}

using SandboxFn = void (*)(void*);
SandboxFn g_sandbox = nullptr;
long g_states = 0;
void OnSandbox(void* L) {
    __try {
        Install(L);
        if (!g_states++) Log("luau: the loader's libraries are in the game's scripts (loader + %d from code mods)", (int)g_fns.size());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("luau: fault 0x%08X while adding the loader's libraries to a script", GetExceptionCode());
    }
    g_sandbox(L);
}

// ---- MLApi.LuauFunction
int ApiLuauFunction(const char* mod, const char* lib, const char* name, int (*fn)(void*)) {
    if (!g_ready) return 0;
    const char* m = mod ? mod : "?";
    if (!lib || !*lib || !name || !*name || !fn) { Log("%s: LuauFunction: no lib, name or function", m); return 0; }
    if (Reserved(lib) || !strcmp(lib, "store")) { Log("%s: LuauFunction %s.%s: %s is the game's own", m, lib, name, lib); return 0; }
    if (!strcmp(lib, "loader")) {
        static const char* own[] = { "log", "toast", "player_pos", "controlled", "version", "game_id", "game_version",
                                     "spawn", "key_held", "key_pressed", "show", "marker", "session", "is_host", "simulator", "simulated_here", "gauge", "stats", nullptr };
        for (int i = 0; own[i]; i++) if (!strcmp(name, own[i])) { Log("%s: LuauFunction loader.%s: the loader's own", m, name); return 0; }
    }
    if (!strcmp(lib, "world")) {
        static const char* own[] = { "tick", "weather", "machines", "find", "nearest", "info", "set_weather", "move", "money", "add_money", "remove", "jobs", "complete_job", "events", nullptr };
        for (int i = 0; own[i]; i++) if (!strcmp(name, own[i])) { Log("%s: LuauFunction world.%s: the loader's own", m, name); return 0; }
    }
    std::lock_guard<std::mutex> lk(g_fnLock);
    for (auto& f : g_fns) if (f.lib == lib && f.name == name) {
        Log("%s: LuauFunction %s.%s: %s added it already", m, lib, name, f.mod.c_str()); return 0;
    }
    g_fns.push_back({ m, lib, name, fn });
    Log("%s: Luau function %s.%s added", m, lib, name);
    return 1;
}
}  // namespace

const MLLuau* Api() { return g_ready ? &g_lua : nullptr; }
int LuauFunction(const char* mod, const char* lib, const char* name, int (*fn)(void*)) { return ApiLuauFunction(mod, lib, name, fn); }
int Forget(void* module) {
    std::lock_guard<std::mutex> lk(g_fnLock);
    int n = 0;
    for (size_t i = 0; i < g_fns.size();) {
        HMODULE o = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)g_fns[i].fn, &o);
        if (o == (HMODULE)module) { g_fns.erase(g_fns.begin() + i); n++; } else i++;
    }
    return n;
}
int Session(int* player) { int p = PlayerNo(); if (player) *player = p; return Online() ? 1 : 0; }
}  // namespace luau

namespace net {
using luau::g_ss;
static bool At(std::uintptr_t a, void* out, std::size_t n) {
    if (!a) return false;
    __try { memcpy(out, (const void*)a, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Found() { return g_ss.online != 0; }
bool Online(std::uintptr_t s) { std::uint8_t b = 0; return s && g_ss.online && At(s + g_ss.online, &b, 1) && b; }
int Player(std::uintptr_t s) { std::int32_t p = 0; return Online(s) && At(s + g_ss.player, &p, 4) ? p : 0; }
bool IsHost(std::uintptr_t s) { return !Online(s) || Player(s) == 0; }
int Simulator(std::uintptr_t s, std::uint64_t i) {
    if (!Online(s)) return 0;
    std::uintptr_t first = 0; std::uint64_t n = 0; std::int32_t who = -1;
    if (!g_ss.owners) return -1;
    __try { n = ml::ListOf(s + g_ss.owners, 4, &first); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return i < n && At(first + i * 4, &who, 4) ? who : -1;
}
bool SimulatedHere(std::uintptr_t s, std::uint64_t i) { return !Online(s) || Simulator(s, i) == Player(s); }
int SimulatorOfMachine(std::uintptr_t s, std::uintptr_t m) {
    for (int i = 0, n = s && m ? ml::MachineCount(s) : 0; i < n; i++)
        if (ml::Machine(s, i) == m) return Simulator(s, (std::uint64_t)i);
    return -2;
}
std::uint32_t SpawnBesideRva() { return g_ss.spawnBeside; }
}  // namespace net

namespace luau {
void SetSite(std::uintptr_t site) {
    bool changed = site != g_site;
    if (!g_ready) { g_site = site; return; }
    if (changed) { g_wh = {}; g_held.clear(); g_heldWater.clear(); g_siteAt = GetTickCount64(); }
    g_site = site;
    if (site) {   // the pace of the simulation (loader.stats)
        double ms = NowMs();
        AcquireSRWLockExclusive(&g_paceLock);
        if (changed) g_tickPace.n = 0;
        g_tickPace.Note(ms);
        ReleaseSRWLockExclusive(&g_paceLock);
    }
    if (g_watchEvents.load(std::memory_order_relaxed)) {
        __try { EvPoll(site, changed); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    StoreFlush(changed); ApplyWeather(); if (site) ApplyHeldEdits();
}
void NoteFrame() {
    double ms = NowMs();
    AcquireSRWLockExclusive(&g_paceLock);
    g_framePace.Note(ms);
    ReleaseSRWLockExclusive(&g_paceLock);
}
int Shows(char (*out)[208], int max) {
    ULONGLONG now = GetTickCount64(); int n = 0;
    AcquireSRWLockExclusive(&g_showLock);
    for (auto it = g_shows.begin(); it != g_shows.end();) {
        if (it->until <= now) { it = g_shows.erase(it); continue; }
        if (n < max) snprintf(out[n++], 208, "%s", it->text.c_str());
        ++it;
    }
    ReleaseSRWLockExclusive(&g_showLock);
    return n;
}
int Gauges(GaugeOut* out, int max) {
    ULONGLONG now = GetTickCount64(); int n = 0;
    AcquireSRWLockExclusive(&g_showLock);
    for (auto it = g_gauges.begin(); it != g_gauges.end();) {
        if (it->until <= now) { it = g_gauges.erase(it); continue; }
        if (n < max) {
            double span = it->hi - it->lo, f = span != 0 ? (it->v - it->lo) / span : 0;
            out[n].frac = (float)(f < 0 ? 0 : f > 1 ? 1 : f);
            snprintf(out[n].label, sizeof out[n].label, "%s", it->label.c_str());
            snprintf(out[n].value, sizeof out[n].value, fabs(it->v) < 1e7 && it->v == floor(it->v) ? "%.0f" : "%.6g", it->v);
            n++;
        }
        ++it;
    }
    ReleaseSRWLockExclusive(&g_showLock);
    return n;
}
void Flush() { StoreFlush(true); }
int Markers(MarkerOut* out, int max, float w, float h) {
    ULONGLONG now = GetTickCount64(); int n = 0;
    AcquireSRWLockExclusive(&g_showLock);
    for (auto it = g_marks.begin(); it != g_marks.end();) { if (it->until <= now) it = g_marks.erase(it); else ++it; }
    bool any = !g_marks.empty();
    ReleaseSRWLockExclusive(&g_showLock);
    if (!any || !g_site || !CamFind(g_site)) return 0;
    double e[3]; float f[3], fov;
    __try { std::uintptr_t c = g_site + g_camOff; memcpy(e, (void*)c, 24); memcpy(f, (void*)(c + 0x20), 12); fov = *(float*)(c - 0x64); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    // right = forward x up, up = right x forward
    double rx = -f[2], rz = f[0], rl = sqrt(rx * rx + rz * rz); if (rl < 1e-6) return 0; rx /= rl; rz /= rl;
    double ux = -f[1] * rz, uy = f[2] * rx - f[0] * rz, uz = f[1] * rx;
    double t = tan(fov * 0.5 * 3.14159265358979 / 180.0), aspect = w / (h > 1 ? h : 1);
    AcquireSRWLockExclusive(&g_showLock);
    for (auto& m : g_marks) {
        if (n >= max) break;
        double dx = m.x - e[0], dy = m.y - e[1], dz = m.z - e[2];
        double z = dx * f[0] + dy * f[1] + dz * f[2];
        if (z < 0.3) continue;
        double sx = (dx * rx + dz * rz) / z / t / aspect, sy = (dx * ux + dy * uy + dz * uz) / z / t;
        if (fabs(sx) > 1.2 || fabs(sy) > 1.2) continue;
        out[n].x = (float)((sx + 1) * 0.5 * w); out[n].y = (float)((1 - sy) * 0.5 * h);
        out[n].dist = (float)sqrt(dx * dx + dy * dy + dz * dz);
        snprintf(out[n].text, sizeof out[n].text, "%s", m.text.c_str());
        n++;
    }
    ReleaseSRWLockExclusive(&g_showLock);
    return n;
}
int CompleteNow(std::uintptr_t site, const char* name) {
    int i = JobIndex(name);
    if (!g_claimFn || !g_jobs.claimSize || !site || i < 0) return -1;
    alignas(8) std::uint8_t c[kClaimRoom] = {};           // the amount in it stays 0
    const std::uint32_t task = (std::uint32_t)i;
    memcpy(c, &task, sizeof task); c[g_jobs.claimDone] = 1;
    // the game's list of claims: first, end, room for (8bc760ee0dcf: first, how many, room for)
    const std::uintptr_t end = ml::ListsCounted() ? 1 : (std::uintptr_t)(c + g_jobs.claimSize);
    struct { std::uint8_t* b; std::uintptr_t e, cap; } v = { c, end, end };
    __try { ((void (*)(std::uintptr_t, int, void*))(Base() + g_claimFn))(site, 0, &v); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("luau: world.complete_job(\"%s\"): failed", name); return -1; }
    // a kind the game measures from the ground refuses a claim: its done record (tick, done) written as the claim
    // step writes it, when still empty
    std::uintptr_t rb = 0; std::int32_t tick = 0;
    if (g_jobs.doneSize && SiteList(g_doneRecs, g_jobs.doneSize, &rb) > (std::uint64_t)i && ReadSite(g_sf.tick, &tick, 4)) {
        __try {
            std::uintptr_t r = rb + (std::uintptr_t)i * g_jobs.doneSize;
            if (*(std::int32_t*)r < 0) { *(std::int32_t*)r = tick; *(std::uint8_t*)(r + g_jobs.done) = 1; *(std::uint64_t*)(r + g_jobs.clears) = 0; }
            Log("luau: world.complete_job(\"%s\"): task %d done at tick %d", name, i, *(std::int32_t*)r);
        } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    }
    return 1;
}
int RemoveNow(std::uintptr_t site, const char* name) {
    if (!g_removeFn || !site) return -1;
    int n = ml::MachineCount(site);
    for (int i = 0; i < n; i++) {
        std::uintptr_t m = ml::Machine(site, i);
        char nm[64];
        if (!m || !g_api->MachineName(m, nm, sizeof nm) || strcmp(nm, name)) continue;
        __try { ((void (*)(std::uintptr_t, std::uint64_t))(Base() + g_removeFn))(site, (std::uint64_t)i); }
        __except (EXCEPTION_EXECUTE_HANDLER) { Log("luau: world.remove(\"%s\"): failed", name); return -1; }
        bool gone = FindByName(name) == 0;
        Log("luau: world.remove(\"%s\"): %s", name, gone ? "removed" : "the game kept it");
        return gone ? 1 : 0;
    }
    return 0;
}
bool TakeSpawn(char* item, int n, bool* station, float* move) {
    if (!g_spawnCsInit) return false;
    EnterCriticalSection(&g_spawnCs);
    bool any = !g_spawns.empty();
    if (any) {
        auto& f = g_spawns.front();
        snprintf(item, (size_t)n, "%s", f.item.c_str()); *station = f.station;
        move[0] = (float)f.move; move[1] = f.x; move[2] = f.z; move[3] = f.yaw;
        g_spawns.erase(g_spawns.begin());
    }
    LeaveCriticalSection(&g_spawnCs);
    return any;
}

void InitSession(std::uint8_t* game, void (*log)(const char*, ...), const MLApi* api) {
    if (log) Log = log;
    g_ib = game; g_api = api;
    Sections();
    FindSession();
}

// Luau's C functions out of the list; false, and one line, when one is missing.
bool FindApi() {
    g_lua = {};
    struct One { const char* name; void* to; };
#define LUA(n) { "lua." #n, &g_lua.n }
    const One all[] = { LUA(gettop), LUA(settop), LUA(type), { "lua.typename", &g_lua.typename_ }, LUA(pushvalue), LUA(pushnil),
        LUA(pushnumber), LUA(pushinteger), LUA(pushboolean), LUA(pushstring), LUA(pushlstring), LUA(pushvector), LUA(pushcclosurek),
        LUA(createtable), LUA(getfield), LUA(setfield), LUA(rawget), LUA(rawset), LUA(toboolean), LUA(checknumber), LUA(checkinteger),
        LUA(checklstring), LUA(checktype), LUA(checkany), LUA(tolstring), LUA(error) };
#undef LUA
    static_assert(sizeof all / sizeof all[0] == sizeof g_lua / sizeof(void*), "every function of MLLuau has its name");
    for (const One& f : all) {
        std::uint32_t at = 0;
        if (!numbers::Get(f.name, at) || !at) {
            Log("luau: no Luau for mods, the list for this build of the game has no %s", f.name);
            g_lua = {};
            return false;
        }
        const std::uint8_t* fn = g_ib + at;
        memcpy(f.to, &fn, sizeof fn);
    }
    return true;
}
// Every number of this file. False: the game's Luau is not in the list, so mods get none.
std::uint32_t g_sandboxSite = 0, g_sandboxFn = 0;
bool ReadNumbers() {
    FindSiteFields();
    FindTerrain();
    FindTerrainEdit();
    FindWater();
    FindJobs();
    g_claimFn = g_doneRecs = g_removeFn = g_sandboxSite = g_sandboxFn = 0;
    numbers::Get("jobs.claim", g_claimFn);
    g_doneRecs = numbers::Object("world.jobs' done records", "site.task_done", "site.progress", "progress.done_ticks", Log);
    numbers::Get("machine.remove", g_removeFn);
    g_cbFn = 0;
    numbers::Part("world.info", { { "lua.callbacks", &g_cbFn } }, Log);   // lua_callbacks(L): its first field is the script's context
    Log("luau: world.complete_job: game+0x%X, done records site+%s%s", g_claimFn, site_field::Text(g_doneRecs).s,
        !g_claimFn ? " (not found: off)" : !g_jobs.tasks ? " (off: the job list was not found)"
        : g_jobs.claimSize ? "" : " (off: the claim record)");
    Log("luau: world.jobs: tasks at site+%s, state at site+%s%s", site_field::Text(g_jobs.tasks).s, site_field::Text(g_jobs.state).s,
        g_jobs.tasks ? "" : " (not found: world.jobs is empty)");
    Log("luau: world.remove: game+0x%X%s", g_removeFn, g_removeFn ? "" : " (not found: world.remove is off)");
    return numbers::Part("Luau for mods", { { "lua.sandbox_call", &g_sandboxSite }, { "lua.sandbox", &g_sandboxFn } }, Log) && FindApi();
}

bool Init(std::uint8_t* game, void (*log)(const char*, ...), const MLApi* api) {
    if (log) Log = log;
    g_ib = game; g_api = api;
    Sections();                                            // IsFnStart and FindInfo look into the program's tables
    if (!ReadNumbers()) return false;
    g_ready = true;
    FindInfo();

    void* orig = nullptr;
    if (!api || !api->HookCall("mod_loader", g_sandboxSite, g_sandboxFn, (void*)&OnSandbox, &orig)) {
        Log("luau: the game's luaL_sandbox call could not be hooked: mods' scripts get no loader libraries");
        return true;                                       // the C API still works for code mods
    }
    g_sandbox = (SandboxFn)orig;
    return true;
}
}  // namespace luau
