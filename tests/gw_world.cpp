// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The actual Groundwork with test mods and five synthetic calls. Each named case gets a fresh process.
#include <windows.h>
static FARPROC StartOf(HMODULE module, const char* name);
#define GetProcAddress StartOf
#include "../src/groundwork.cpp"
#undef GetProcAddress
#include "../src/groundwork_game.cpp"
#include "../src/groundwork_world.cpp"

#include "quiet.h"
#include <array>
#include <bit>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_failures = 0;
#define CHECK(expr)                                                                 \
    do {                                                                            \
        if (!(expr) && ++g_failures <= 30)                                           \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr);               \
    } while (false)

using Rule = void* (*)(void*, const int*, float);
enum Where { Grow, Menu, Drive, Play, Load, Sites };
constexpr uint32_t kRule = 0x1000;
constexpr std::array<uint32_t, Sites> kSites{0x1100, 0x2200, 0x3300, 0x4400, 0x5500};
constexpr std::array<const char*, Sites> kNames{
    "world.rule_call.grow", "world.rule_call.menu", "world.rule_call.drive", "world.rule_call.play", "world.rule_call.load"};
constexpr const char* kRuleName = "world.size_rule";
constexpr int kStock = 4096;
constexpr float kCell = 0.25f;

struct GameString { // the legacy function writes the game's std::string through its first argument
    char* p;
    size_t n;
    char local[16];
};
char g_text[128];
struct RuleCall {
    size_t site;
    void* out;
    uintptr_t rect;
    std::array<int, 4> corners;
    float cell;
};
RuleCall g_stock{};
int g_stockCalls = 0;

template <size_t Site> void* StockRule(void* out, const int* rect, float cell) {
    ++g_stockCalls;
    g_stock = {Site, out, reinterpret_cast<uintptr_t>(rect), {}, cell};
    auto& result = *static_cast<GameString*>(out);
    result.local[0] = '\0';
    result.p = result.local;
    result.n = 0;
    if (rect) {
        std::memcpy(g_stock.corners.data(), rect, sizeof g_stock.corners);
        if (rect[2] > kStock || rect[3] > kStock) {
            std::snprintf(g_text, sizeof g_text, "%.0f by %.0f m is over %.0f by %.0f m",
                          static_cast<float>(rect[2]) * cell, static_cast<float>(rect[3]) * cell,
                          kStock * cell, kStock * cell);
            result.p = g_text;
            result.n = std::strlen(g_text);
        }
    }
    return out;
}

constexpr std::array<Rule, Sites> kStockRules{
    &StockRule<Grow>, &StockRule<Menu>, &StockRule<Drive>, &StockRule<Play>, &StockRule<Load>};
std::array<Rule, Sites> g_entry = kStockRules;
std::array<uint32_t, Sites> g_targets{kRule, kRule, kRule, kRule, kRule};
std::vector<uint32_t> g_attempts;
size_t g_refuseAttempt = 0;
uint32_t g_owned = 0;
void* g_owner = nullptr;
const char* g_missing = nullptr;
bool g_samePlace = false;
bool g_switch = true;
std::vector<std::string> g_lines;

void KeepLog(const char* fmt, ...) {
    char line[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    g_lines.emplace_back(line);
}

constexpr std::array<const char*, 3> kMods{"world_a", "world_b", "world_c"};
std::array<char, kMods.size()> g_modules{};
struct Listener {
    GwAnswer answer = GW_UNKNOWN;
    int limit = 0;
    bool fault = false;
    bool switchedOn = false;
    GwAnswer joined = GW_UNKNOWN;
    int offs = 0;
    GwWorldSize seen{};
    int32_t order = 0;
};
std::array<Listener, kMods.size()> g_listeners{};
std::array<size_t, kMods.size()> g_order{};
size_t g_announced = 0;

template <size_t Mod> void Listen(GwWorldSize* request) {
    auto& listener = g_listeners[Mod];
    if (g_announced < g_order.size()) g_order[g_announced] = Mod;
    ++g_announced;
    listener.seen = *request;
    // Deliberately change every field. The next mod must see the original inputs and an empty vote.
    *request = {-1, -2, -3.0f, !request->editor_grow, !request->loading, listener.answer, listener.limit};
    if (listener.fault) RaiseException(0xE04D0001, 0, 0, nullptr);
}

template <size_t Mod> void Off(int32_t part, const char* why) {
    CHECK(part == 0 && why && *why);
    ++g_listeners[Mod].offs;
}

template <size_t Mod> void Start(const GwApi* api) {
    CHECK(api && api->version == 1);
    if (!api) return;
    auto& listener = g_listeners[Mod];
    const GwNeed needs[] = {
        {0, GW_EVENT, 0, "world.size", listener.order, 0, 0, nullptr, reinterpret_cast<GwFn>(&Listen<Mod>)},
        {0, GW_YESNO, GW_SWITCH, "large_sites", 0, 0, 0, &listener.switchedOn, nullptr},
    };
    listener.joined = api->join(kMods[Mod], needs, GW_COUNT(needs), &Off<Mod>);
}

GwAnswer JoinMod(size_t mod, int32_t order = 10) {
    g_listeners[mod].order = order;
    gw::StartMod(&g_modules[mod], kMods[mod]);
    return g_listeners[mod].joined;
}

void Answer(size_t mod, GwAnswer answer, int limit = 0) {
    g_listeners[mod].answer = answer;
    g_listeners[mod].limit = limit;
}

std::string_view Ask(Where where, const int* rect, float cell = kCell) {
    GameString output{};
    g_announced = 0;
    g_stockCalls = 0;
    const uintptr_t before = reinterpret_cast<uintptr_t>(&output);
    const void* const returned = g_entry[where](&output, rect, cell);
    CHECK(returned == &output);
    CHECK(g_stockCalls == 1);
    CHECK(g_stock.site == static_cast<size_t>(where));
    CHECK(reinterpret_cast<uintptr_t>(g_stock.out) == before);
    CHECK(output.p != nullptr);
    if (!output.p || !output.n) return {};
    return {output.p, output.n}; // nonempty text is stored in g_text by StockRule
}

void CheckStock(const int* rect, float cell = kCell) {
    CHECK(g_stock.rect == reinterpret_cast<uintptr_t>(rect));
    CHECK(std::bit_cast<uint32_t>(g_stock.cell) == std::bit_cast<uint32_t>(cell));
    if (rect) CHECK(std::memcmp(g_stock.corners.data(), rect, sizeof g_stock.corners) == 0);
}

void CheckInputs(Where site, const int* rect, float cell, std::initializer_list<size_t> expectedOrder) {
    CHECK(g_announced == expectedOrder.size());
    size_t i = 0;
    for (const size_t mod : expectedOrder) {
        CHECK(g_order[i++] == mod);
        const auto& input = g_listeners[mod].seen;
        CHECK(input.nx == rect[2] && input.nz == rect[3] && input.cell == cell);
        CHECK(input.editor_grow == (site == Grow) && input.loading == (site == Load));
        CHECK(input.allow == GW_UNKNOWN && input.limit == 0);
    }
}

void CheckAllStock() {
    const int rect[] = {-512, -1024, 8192, 8160};
    for (size_t site = 0; site < Sites; ++site) {
        CHECK(Ask(static_cast<Where>(site), rect) == "2048 by 2040 m is over 1024 by 1024 m");
        CHECK(g_announced == 0);
        CheckStock(rect);
    }
}

void CheckRegistered() {
    CHECK(g_attempts.size() == Sites);
    for (size_t site = 0; site < Sites; ++site) {
        CHECK(g_entry[site] != kStockRules[site]);
        CHECK(gw::Uses(&g_modules[0], kSites[site]));
    }
}

void Dispatch(bool reversed) {
    CHECK(JoinMod(0, reversed ? 10 : 30) == GW_YES);
    CHECK(JoinMod(1, 20) == GW_YES);
    CHECK(JoinMod(2, reversed ? 30 : 10) == GW_YES);
    gw::Close();
    CheckRegistered();
    const auto order = reversed ? std::initializer_list<size_t>{0, 1, 2} : std::initializer_list<size_t>{2, 1, 0};
    const int xLarge[] = {-512, -1024, 8192, 8160};
    const int zLarge[] = {7, 9, 2048, 5032};
    const int stock[] = {-1, 1, 4096, 4096};
    const int zero[] = {1, 2, 0, 8192};
    const int negative[] = {1, 2, 8192, -1};
    const float badCells[]{-0.25f, 0.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()};
    for (size_t i = 0; i < Sites; ++i) {
        const auto site = static_cast<Where>(i);
        Answer(0, GW_NO, 8032);
        Answer(1, GW_NO, 6304);
        Answer(2, GW_YES);
        CHECK(Ask(site, xLarge) == "2048 by 2040 m is over 1576 by 1576 m");
        CHECK(g_stock.corners[0] == xLarge[0] && g_stock.corners[1] == xLarge[1]);
        CheckInputs(site, xLarge, kCell, order);
        for (const int* rect : {stock, zero, negative}) {
            Ask(site, rect);
            CHECK(g_announced == 0);
            CheckStock(rect);
        }
        for (const float cell : badCells) {
            Ask(site, xLarge, cell);
            CHECK(g_announced == 0);
            CheckStock(xLarge, cell);
        }
        Answer(0, GW_YES);
        Answer(1, GW_UNKNOWN, 4096);
        Answer(2, GW_YES);
        CHECK(Ask(site, zLarge, 0.5f).empty());
        CHECK(g_stock.corners[0] == zLarge[0] && g_stock.corners[1] == zLarge[1]);
        CHECK(g_stock.corners[2] > 0 && g_stock.corners[3] > 0);
        CHECK(g_stock.cell == 0.5f);
        CheckInputs(site, zLarge, 0.5f, order);
        Answer(0, GW_UNKNOWN, 8128);
        Answer(1, GW_UNKNOWN);
        Answer(2, GW_UNKNOWN, -1);
        CHECK(Ask(site, xLarge) == "2048 by 2040 m is over 1024 by 1024 m");
        CheckStock(xLarge);
        CheckInputs(site, xLarge, kCell, order);
        Answer(0, GW_NO, 0);
        CHECK(Ask(site, xLarge) == "2048 by 2040 m is over 1024 by 1024 m");
        CheckStock(xLarge);
        Answer(0, GW_NO, 2048); // Low memory cannot shrink the game's own limit.
        CHECK(Ask(site, xLarge) == "2048 by 2040 m is over 1024 by 1024 m");
        CheckStock(xLarge);
        Answer(1, GW_YES);
        Answer(2, GW_NO, 6304);
        Answer(0, GW_NO, -1);
        CHECK(Ask(site, xLarge) == "2048 by 2040 m is over 1024 by 1024 m");
        CheckStock(xLarge);
        Answer(0, GW_NO, 8192); // this limit would admit the rejected rectangle
        CHECK(Ask(site, xLarge) == "2048 by 2040 m is over 1024 by 1024 m");
        CheckStock(xLarge);
        CheckInputs(site, xLarge, kCell, order);
    }

    Answer(0, GW_YES);
    Answer(1, GW_UNKNOWN);
    Answer(2, GW_UNKNOWN);
    CHECK(Ask(Menu, xLarge).empty());
    CheckInputs(Menu, xLarge, kCell, order);
    for (bool enabled : {false, true}) {
        g_switch = enabled;
        for (size_t mod = 0; mod < kMods.size(); ++mod) gw::g_mods[mod].readAt -= gw::kSettingsEvery;
        CHECK(Ask(Menu, xLarge).empty());
        CheckInputs(Menu, xLarge, kCell, order);
        for (const auto& listener : g_listeners) {
            CHECK(listener.switchedOn == enabled);
            CHECK(listener.offs == 0);
        }
    }
    CheckRegistered();
}

void WholeBlocks() {
    CHECK(JoinMod(0) == GW_YES);
    gw::Close();
    CheckRegistered();
    int bad = 0;
    uint32_t checked = 0;
    // As in the old stand-in, every refused whole-block map in this grid retains its actual metres.
    for (int limit = 4096; limit <= 8160; limit += 224) {
        Answer(0, GW_NO, limit);
        for (int nx = 32; nx <= 9600; nx += 96)
            for (int nz = 32; nz <= 9600; nz += 32) {
                if (nx <= limit && nz <= limit) continue;
                const int rect[]{-512, -1024, nx, nz};
                char want[128];
                std::snprintf(want, sizeof want, "%d by %d m is over %d by %d m", nx / 4, nz / 4, limit / 4, limit / 4);
                ++checked;
                bad += Ask(Drive, rect) != want;
            }
    }
    CHECK(checked > 0 && bad == 0);
    std::printf("whole-block refusal texts: %u checked, %d different\n", checked, bad);
    Answer(0, GW_NO, 8160);
    const int square[]{-1, 1, 8192, 8192};
    const int partial[]{-1, 1, 8161, 32};
    const int huge[]{-1, 1, (std::numeric_limits<int>::max)(), 32};
    CHECK(Ask(Menu, square) == "2048 by 2048 m is over 2040 by 2040 m");
    CHECK(!Ask(Menu, partial).empty());
    CHECK(!Ask(Menu, huge).empty());
    Answer(0, GW_NO, 10000);
    const int roundDown[]{-1, 1, 10001, 32};
    CHECK(!Ask(Menu, roundDown).empty());
}

void Fault() {
    CHECK(JoinMod(0, 10) == GW_YES);
    CHECK(JoinMod(1, 20) == GW_YES);
    gw::Close();
    CheckRegistered();
    g_listeners[0].fault = true;
    Answer(0, GW_NO, 6400);
    const int rect[] = {-512, -1024, 8192, 8160};
    CHECK(Ask(Grow, rect) == "2048 by 2040 m is over 1024 by 1024 m");
    CheckStock(rect);
    CheckInputs(Grow, rect, kCell, {0, 1});
    CHECK(g_listeners[0].offs == 1);
    for (size_t i = 0; i < Sites; ++i) {
        const auto site = static_cast<Where>(i);
        CHECK(Ask(site, rect) == "2048 by 2040 m is over 1024 by 1024 m");
        CheckStock(rect);
        CheckInputs(site, rect, kCell, {1});
    }
    Answer(1, GW_YES);
    CHECK(Ask(Load, rect).empty());
    CheckInputs(Load, rect, kCell, {1});
    CHECK(g_listeners[0].offs == 1);
}

void CheckRefused(size_t mod) {
    CHECK(g_listeners[mod].joined == GW_NO);
    CHECK(g_listeners[mod].offs == 1);
    CHECK(!g_lines.empty());
    if (!g_lines.empty()) CHECK(g_lines.back().starts_with(std::string(kMods[mod]) + ": off: "));
    for (const auto site : kSites) CHECK(!gw::Uses(&g_modules[mod], site));
}

void Preflight(std::string_view scenario) {
    if (scenario == "missing-rule") g_missing = kRuleName;
    else if (scenario == "missing-call") g_missing = kNames[Load];
    else if (scenario == "wrong-call") g_targets[Load] = kRule + 1;
    else if (scenario == "same-place") g_samePlace = true;
    else if (scenario == "duplicate") {
        g_owner = &g_modules[0];
        g_owned = kSites[Load];
    } else {
        CHECK(scenario == "off");
        g_switch = false;
    }
    JoinMod(0);
    CheckRefused(0);
    CHECK(g_attempts.empty() && g_lines.size() == 1);
    if (g_missing && !g_lines.empty()) CHECK(g_lines[0].find(g_missing) != std::string::npos);
    if (g_samePlace && !g_lines.empty())
        CHECK(g_lines[0].find("two world size checks have the same place") != std::string::npos);
    if (!g_switch && !g_lines.empty()) {
        CHECK(g_lines[0] == "world_a: off: its setting large_sites says so; yes needs a restart of the game");
        CHECK(!g_listeners[0].switchedOn);
        g_switch = true; // enabling after refusal still requires a new start
    }
    gw::Close();
    CHECK(g_entry == kStockRules);
    CheckAllStock();
}

void DuplicateLater() {
    CHECK(JoinMod(0, 10) == GW_YES);
    g_owner = &g_modules[1];
    g_owned = kSites[Drive];
    JoinMod(1, 20);
    CheckRefused(1);
    gw::Close();
    CheckRegistered();
    Answer(0, GW_YES);
    Answer(1, GW_NO, 4096);
    const int rect[]{-1, 1, 8192, 8160};
    CHECK(Ask(Drive, rect).empty());
    CheckInputs(Drive, rect, kCell, {0});
}

void Partial() {
    g_refuseAttempt = 3;
    JoinMod(0);
    CheckRefused(0);
    const auto attempted = g_attempts;
    CHECK(attempted.size() >= g_refuseAttempt);
    CHECK(g_entry != kStockRules);
    g_refuseAttempt = 0;
    JoinMod(1);
    CheckRefused(1);
    CHECK(g_lines.size() == 2);
    CHECK(g_attempts == attempted);
    gw::Close();
    CheckAllStock();
}

} // namespace

static FARPROC StartOf(HMODULE module, const char* name) {
    constexpr std::array starts{&Start<0>, &Start<1>, &Start<2>};
    if (std::strcmp(name, "gw_start") != 0) return nullptr;
    for (size_t mod = 0; mod < starts.size(); ++mod)
        if (module == reinterpret_cast<HMODULE>(&g_modules[mod])) return reinterpret_cast<FARPROC>(starts[mod]);
    return nullptr;
}

extern "C" int DtPlace1(const char* name, uint32_t kind, uint32_t* value) noexcept {
    if (kind || (g_missing && std::strcmp(name, g_missing) == 0)) return 0;
    if (std::strcmp(name, kRuleName) == 0) {
        *value = kRule;
        return 1;
    }
    for (size_t site = 0; site < Sites; ++site)
        if (std::strcmp(name, kNames[site]) == 0) {
            *value = kSites[g_samePlace && site == Load ? Grow : site];
            return 1;
        }
    return 0;
}

extern "C" const MLApi* ModLoaderApi(int) {
    static const MLApi api{};
    return &api;
}

namespace ml {
bool CallGoes(uint32_t site, uint32_t target) {
    for (size_t i = 0; i < Sites; ++i)
        if (site == kSites[i]) return g_targets[i] == target;
    return false;
}
bool HookCall(const char*, uint32_t site, uint32_t target, void* fn, void** orig) {
    g_attempts.push_back(site);
    if (g_attempts.size() == g_refuseAttempt || !CallGoes(site, target)) return false;
    for (size_t i = 0; i < Sites; ++i)
        if (site == kSites[i]) {
            *orig = reinterpret_cast<void*>(g_entry[i]);
            g_entry[i] = reinterpret_cast<Rule>(fn);
            return true;
        }
    return false;
}
bool HookedBy(void* module, uint32_t site) { return module == g_owner && site == g_owned; }
bool MachinePos(uintptr_t, double[3]) { return false; }
int PosSlot() { return -1; }
void KeepLoaded(const void*) {}
} // namespace ml

// The fake game's size rules have nothing of the tools (groundwork_tools.cpp).
namespace gw {
const void* in::ToolArea(const char*, const char**) { return nullptr; }
GwValue ValueOf(const char*, const char**) { return 0; }
GwFn CallOf(const char*, const char**) { return nullptr; }
const char* Unfit(const void*, int event) { return event == kWorldSize ? nullptr : "not a world size event"; }
const char* OpenArea(const void*) { return "no areas in the world size fixture"; }
const char* HookToolEvent(int) { return "no tool events in the world size fixture"; }
bool ToolEventHooks(int, std::uint32_t) { return false; }
void Settle(bool) {}
} // namespace gw

namespace cfg {
std::string Get(const char*, const char* name) { return std::strcmp(name, "large_sites") == 0 ? (g_switch ? "true" : "false") : ""; }
std::string Default(const char*, const char* name) { return std::strcmp(name, "large_sites") == 0 ? "true" : ""; }
} // namespace cfg

int main(int argc, char** argv) {
    quiet::Crashes();
    const std::string_view scenario = argc > 1 ? argv[1] : "dispatch";
    gw::Init(&KeepLog);
    if (scenario == "dispatch" || scenario == "reversed") Dispatch(scenario == "reversed");
    else if (scenario == "whole-blocks") WholeBlocks();
    else if (scenario == "fault") Fault();
    else if (scenario == "duplicate-later") DuplicateLater();
    else if (scenario == "partial") Partial();
    else if (scenario == "missing-rule" || scenario == "missing-call" || scenario == "wrong-call" ||
             scenario == "same-place" || scenario == "duplicate" || scenario == "off") Preflight(scenario);
    else {
        std::fprintf(stderr, "unknown world case: %s\n", argv[1]);
        return 2;
    }
    std::printf("world.size %.*s: %s (%d failures)\n", static_cast<int>(scenario.size()), scenario.data(),
                g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
