// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// groundwork.cpp, the keeper of the mods, against a made-up game side and made-up mods: who joins, what is missing, settings, order and
// faults. No game, no list.
#include <windows.h>
static FARPROC StartOf(HMODULE module, const char* name);
#define GetProcAddress StartOf                            // the made-up mods are no DLLs: a table says where their gw_start is
#include "../src/groundwork.cpp"
#undef GetProcAddress

#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>

static int g_failed = 0;
#define CHECK(c) ((c) ? (void)0 : (void)(printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), ++g_failed))

static long g_taken = 0;                                  // memory asked for
void* operator new(std::size_t n) { ++g_taken; if (void* p = malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { free(p); }
void operator delete(void* p, std::size_t) noexcept { free(p); }

// ---- the made-up loader and game
static std::map<HMODULE, FARPROC> g_starts;
static FARPROC StartOf(HMODULE module, const char* name) {
    const auto at = g_starts.find(module);
    return strcmp(name, "gw_start") || at == g_starts.end() ? nullptr : at->second;
}
static std::map<std::string, std::string> g_values, g_defaults;   // "mod.setting"
namespace cfg {
std::string Get(const char* file, const char* name) {
    const std::string key = std::string(file) + "." + name;
    const auto at = g_values.find(key);
    return at != g_values.end() && !at->second.empty() ? at->second : Default(file, name);
}
std::string Default(const char* file, const char* name) {
    const auto at = g_defaults.find(std::string(file) + "." + name);
    return at == g_defaults.end() ? "" : at->second;
}
}
static std::set<const void*> g_kept;
namespace ml { void KeepLoaded(const void* fn) { if (fn) g_kept.insert(fn); } }

enum { kTick, kLoad, kLost, kMade, kMay = gw::kFirstQuestion };                      // the made-up events; kLost: its hook does not go in
static std::vector<int> g_hooked;
namespace gw {
static const int g_area = 7;
const void* Area(const char* name, int version, const char** missing) {
    *missing = nullptr;
    if (version != 1) return nullptr;
    if (!strcmp(name, "lost")) { *missing = "some.place"; return nullptr; }
    return strcmp(name, "there") ? nullptr : &g_area;
}
int EventOf(const char* name) {
    if (!strcmp(name, "may")) return kMay;
    static const char* const names[kMade] = { "tick", "load", "lost" };
    for (int i = 0; i < kMade; i++) if (!strcmp(name, names[i])) return i;
    return -1;
}
const char* HookEvent(int event, void*) { if (event == kLost) return "a call is not what the list says"; g_hooked.push_back(event); return nullptr; }
bool EventHooks(int event, std::uint32_t site) { return event == kTick && site == 0x100; }
static int g_opened = 0;
static std::string g_settled;                             // a letter for each mod that joined (j) or did not (n)
static const char* g_unfit = nullptr;
const char* OpenArea(const void*) { g_opened++; return nullptr; }
const char* Unfit(const void*, int) { return g_unfit; }
void Settle(bool joined) { g_settled += joined ? 'j' : 'n'; }
GwValue ValueOf(const char* name, const char** missing) {
    *missing = !strcmp(name, "lost") ? "some.value" : nullptr;
    return strcmp(name, "depth") ? 0 : 7;
}
static void Shovel() {}
GwFn CallOf(const char* name, const char** missing) {
    *missing = !strcmp(name, "lost") ? "some.call" : nullptr;
    return strcmp(name, "dig") ? nullptr : &Shovel;
}
}

static std::string g_text;
static void KeepLog(const char* fmt, ...) {
    char b[1024];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    g_text += b; g_text += "\n";
}
static int Lines() { return (int)std::count(g_text.begin(), g_text.end(), '\n'); }
static bool Told(const char* what) { return g_text.find(what) != std::string::npos; }

// ---- the made-up mods
static std::string g_ran;                                 // who was called, in order
static char g_fault = 0;                                  // this one faults
static void Run(char who) { g_ran += who; if (who == g_fault) *(volatile int*)8 = 1; }
template <char Who> void On(const void*) { Run(Who); }
template <char Who> GwNeed Event(const char* name, int order, int part = 0, int flags = 0) {
    return { part, GW_EVENT, (std::uint16_t)flags, name, order, 0, 0, nullptr, (GwFn)&On<Who> };
}
static std::vector<std::pair<int, std::string>> g_offs;
static void Off(std::int32_t part, const char* why) { g_offs.push_back({ part, why }); }

struct Plan { const char* name; std::vector<GwNeed> needs; GwAnswer said; const GwApi* api; bool faults, twice; };
static Plan g_plan;
static void Start(const GwApi* api) {
    g_plan.api = api;
    api->log("hello %d", 5);
    g_plan.said = api->join(g_plan.name, g_plan.needs.data(), (std::uint32_t)g_plan.needs.size(), &Off);
    if (g_plan.twice) CHECK(api->join(g_plan.name, g_plan.needs.data(), (std::uint32_t)g_plan.needs.size(), &Off) == GW_NO);
    if (g_plan.faults) *(volatile int*)8 = 1;
}
static int g_nextModule = 1;
static HMODULE Load(const char* folder, const char* name, std::vector<GwNeed> needs, bool faults = false, bool twice = false) {
    const HMODULE module = (HMODULE)(std::uintptr_t)(0x10000 * g_nextModule++);
    g_starts[module] = (FARPROC)&Start;
    g_plan = { name, std::move(needs), -1, nullptr, faults, twice };
    gw::StartMod(module, folder);
    return module;
}
static void Fresh() {                                     // as the loader starts
    using namespace gw;
    memset((void*)g_mods, 0, sizeof g_mods);
    g_modCount = g_listenerCount = 0;
    g_open = false;
    g_values.clear(); g_defaults.clear(); g_starts.clear(); g_kept.clear(); g_hooked.clear(); g_offs.clear();
    g_text.clear(); g_ran.clear(); g_fault = 0;
    g_opened = 0; g_settled.clear(); g_unfit = nullptr;
}
static std::string Fires(int event) { g_ran.clear(); gw::Fire(event, nullptr, nullptr, nullptr); return g_ran; }

static void StartupSwitch() {
    bool enabled = true;
    const GwNeed start = { 0, GW_YESNO, GW_SWITCH, "large", 0, 0, 0, &enabled, nullptr };
    for (const char* off : { "false", "0", "OFF", "no" }) {
        Fresh();
        enabled = true;
        g_defaults["maps.large"] = "true";
        g_values["maps.large"] = off;
        Load("maps", "maps", { Event<'a'>("tick", 1), start });
        gw::Close();
        CHECK(g_plan.said == GW_NO && g_hooked.empty() && Fires(kTick).empty());
        CHECK(!enabled && Told("large") && g_offs.size() == 1);
    }

    Fresh();
    g_defaults["maps.large"] = "true";
    Load("maps", "maps", { start, Event<'a'>("tick", 1) });
    gw::Close();
    CHECK(enabled && g_plan.said == GW_YES && Fires(kTick) == "a");

    // This listener uses the setting only for registration, like the Worlds size handler.
    g_values["maps.large"] = "off";
    gw::g_mods[0].readAt -= gw::kSettingsEvery;
    CHECK(Fires(kTick) == "a" && !enabled && g_offs.empty());
    CHECK(gw::Listened(kTick) && g_hooked == std::vector<int>{ kTick });
}

static void Joining() {
    Fresh();
    const int* area = nullptr;
    const HMODULE m = Load("one", "one", { { 0, GW_ASK, 0, "there", 1, 0, 0, &area, nullptr }, Event<'a'>("tick", 1) });
    CHECK(g_plan.said == GW_YES && area && *area == 7 && g_text == "one: hello 5\none: joined Groundwork\n");
    CHECK(g_kept.count((const void*)&On<'a'>) && g_kept.count((const void*)&Start) && g_kept.count((const void*)&Off));
    CHECK(gw::Uses(m, 0x100) && !gw::Uses(m, 0x200) && !gw::Uses((void*)5, 0x100));
    CHECK(Fires(kTick).empty());                          // not before all are loaded
    gw::Close();
    CHECK(Fires(kTick) == "a" && Fires(kLoad).empty() && gw::Listened(kTick) && !gw::Listened(kLoad));

    // too late: not even its gw_start is called; and a kept api joins nobody
    g_text.clear();
    const GwApi* const kept = g_plan.api;
    Load("late", "late", { Event<'l'>("tick", 1) });
    CHECK(g_plan.said == -1 && g_plan.api == nullptr && Told("late: it joins Groundwork when the game starts: not now") && Lines() == 1);
    const GwNeed again[] = { Event<'l'>("tick", 1) };
    CHECK(kept->join("late", again, 1, nullptr) == GW_NO && Fires(kTick) == "a");

    // by the DLL's path, as the loader starts it: the folder's name counts, not the file's
    Fresh();
    const HMODULE byPath = (HMODULE)(std::uintptr_t)(0x10000 * g_nextModule++);
    g_starts[byPath] = (FARPROC)&Start;
    g_plan = { "zz_one", { Event<'a'>("tick", 1) }, -1, nullptr, false, false };
    gw::StartMod(byPath, std::filesystem::path(L"C:/game/mods/zz_one/another.dll"));
    CHECK(g_plan.said == GW_YES && Told("zz_one: joined Groundwork"));

    // a mod without gw_start: nothing at all
    g_text.clear();
    gw::StartMod((void*)0x770000, "old");
    gw::StartMod(nullptr, "none");
    CHECK(g_text.empty());
}

static void Refused() {
    Fresh();
    Load("folder", "other", { Event<'a'>("tick", 1) });
    CHECK(g_plan.said == GW_NO && Told("folder: off: it joins by another name than its folder's"));
    Load("two", "two", { Event<'b'>("tick", 1) }, false, true);
    CHECK(g_plan.said == GW_YES && Told("two: it joined already"));
    Load("part", "part", { Event<'c'>("tick", 1, 32) });
    CHECK(g_plan.said == GW_NO && Told("part: off: part 32 is no part"));
    Load("many", "many", std::vector<GwNeed>(65, Event<'d'>("tick", 1)));
    CHECK(g_plan.said == GW_NO && Told("many: off: it needs too many things"));
    Load("nofn", "nofn", { { 0, GW_EVENT, 0, "tick", 1, 0, 0, nullptr, nullptr } });
    CHECK(g_plan.said == GW_NO && Told("nofn: off: a need without its name, its place or its function"));
    Load("shape", "shape", { { 0, 9, 0, "tick", 1, 0, 0, &g_failed, nullptr } });
    CHECK(g_plan.said == GW_NO && Told("shape: off: a need of a shape this Groundwork does not know"));
    Load("starts", "starts", { Event<'e'>("tick", 1) }, true);
    CHECK(Told("starts: off: a fault while it started (C0000005)"));
    gw::Close();
    CHECK(Fires(kTick) == "b");                           // the one that joined; the one that faulted while starting is off
}

static void Missing() {
    Fresh();
    const int* area = nullptr;
    // part 0 lacks a place: the whole mod, one line, nothing hooked, nothing filled
    Load("m", "m", { { 0, GW_ASK, 0, "lost", 1, 0, 0, &area, nullptr }, { 0, GW_ASK, 0, "there", 1, 0, 0, &area, nullptr }, Event<'a'>("tick", 1),
                     Event<'b'>("tick", 1, 1), { 2, GW_ASK, 0, "nowhere", 1, 0, 0, &area, nullptr } });
    CHECK(g_plan.said == GW_NO && !area && g_hooked.empty());
    CHECK(g_text == "m: hello 5\nm: off: the list for this build of the game has no some.place\n");
    CHECK(g_offs.size() == 1 && g_offs[0].first == 0 && g_offs[0].second == "the list for this build of the game has no some.place");
    // a part lacks something: it alone
    g_text.clear(); g_offs.clear();
    const int *one = nullptr, *two = nullptr;
    Load("p", "p", { { 1, GW_ASK, 0, "lost", 1, 0, 0, &one, nullptr }, Event<'c'>("tick", 1, 1), { 2, GW_ASK, 0, "there", 2, 0, 0, &two, nullptr },
                     Event<'d'>("tick", 1, 2), Event<'e'>("lost", 1, 3), Event<'f'>("tick", 1, 3), Event<'g'>("tock", 1, 4), Event<'h'>("tick", 1) });
    CHECK(g_plan.said == GW_YES && !one && !two && g_offs.size() == 4);
    CHECK(Told("p: part 1 is off: the list for this build of the game has no some.place") && Told("p: part 2 is off: this Groundwork has no \"there\" 2"));
    CHECK(Told("p: part 3 is off: a call is not what the list says") && Told("p: part 4 is off: this Groundwork has no event \"tock\"") && Lines() == 6);
    gw::Close();
    CHECK(Fires(kTick) == "h");
}

static void Words() {
    Fresh();
    bool b = false; float f = 0;
    const GwNeed yes{ 0, GW_YESNO, 0, "s", 0, 0, 0, &b, nullptr }, num{ 0, GW_NUMBER, 0, "n", 0, 10, 1000, &f, nullptr };
    g_defaults = { { "w.s", "true" }, { "w.n", "150" } };
    Load("w", "w", { yes, num, Event<'a'>("tick", 1) });
    CHECK(g_plan.said == GW_YES && b && f == 150);
    gw::Close();
    const auto now = [] { gw::g_mods[0].readAt = 0; Fires(kTick); };
    g_text.clear();
    for (auto* t : { "true", "ON", "1", "Yes" }) { b = false; g_values["w.s"] = t; now(); CHECK(b); }
    for (auto* t : { "false", "Off", "0", "NO" }) { b = true; g_values["w.s"] = t; now(); CHECK(!b); }
    CHECK(g_text.empty());
    b = false; g_values["w.s"] = "maybe"; now(); now(); now();
    CHECK(b && g_text == "w: setting s = \"maybe\" is no yes or no: true counts\n");   // said once
    g_values["w.s"] = "no"; now(); CHECK(!b);
    g_values["w.s"] = "maybe"; now(); CHECK(b && Lines() == 2);
    g_values["w.s"] = "a long word that is no answer, for sure"; now(); now(); CHECK(b && Lines() == 3);
    g_text.clear(); g_values["w.s"] = "";
    const std::pair<const char*, float> numbers[] = { { "80", 80.f }, { "1", 10.f }, { "1e9", 1000.f }, { "-4", 10.f }, { "12.5", 12.5f } };
    for (auto& [t, v] : numbers) { g_values["w.n"] = t; now(); CHECK(f == v); }
    CHECK(g_text.empty());
    for (auto* t : { "far", "nan", "inf" }) { f = 0; g_values["w.n"] = t; now(); CHECK(f == 150); }
    CHECK(Lines() == 3 && Told("w: setting n = \"far\" is no number: 150 counts"));
    // a setting without a default of its kind is a missing need
    g_text.clear();
    gw::g_open = false;
    g_defaults["v.s"] = "perhaps";
    b = false;
    Load("v", "v", { yes });
    CHECK(g_plan.said == GW_NO && !b && Told("v: off: its mod.toml gives the setting s no default of that kind"));
}

static void Order() {
    // the same three mods, loaded in every order: always by number
    const char* const names[] = { "a", "b", "c" };
    int turn[] = { 0, 1, 2 };
    do {
        Fresh();
        for (int i : turn)
            Load(names[i], names[i], { i == 0 ? Event<'a'>("tick", 500) : i == 1 ? Event<'b'>("tick", 100) : Event<'c'>("tick", 300),
                                       i == 0 ? Event<'x'>("load", 1) : i == 1 ? Event<'y'>("load", 3) : Event<'z'>("load", 2) });
        gw::Close();
        CHECK(Fires(kTick) == "bca" && Fires(kLoad) == "xzy" && Lines() == 6);
    } while (std::next_permutation(turn, turn + 3));
    Fresh();                                              // the same number twice: as they came, and it is said
    Load("b", "b", { Event<'b'>("tick", 5), Event<'B'>("tick", 5) });
    Load("a", "a", { Event<'a'>("tick", 5) });
    gw::Close();
    CHECK(Fires(kTick) == "bBa" && Told("Groundwork: b and a have the same place 5 in the order") && Lines() == 5);
}

static int g_done = 0;
static void Faults() {
    Fresh();
    Load("first", "first", { Event<'a'>("tick", 1, 1), Event<'b'>("load", 1, 1), Event<'c'>("tick", 3, 2), Event<'k'>("load", 5, 1, GW_KEEP) });
    Load("second", "second", { Event<'d'>("tick", 2), Event<'e'>("load", 2), Event<'q'>("load", 9, 0, GW_KEEP) });
    gw::Close();
    CHECK(Fires(kTick) == "adc" && Fires(kLoad) == "bekq");
    g_text.clear();
    // a part faults: it alone ends, its kept function goes on, what it did in that call is taken back, the others are called
    g_fault = 'a'; g_done = 40; g_ran.clear();
    gw::Fire(kTick, nullptr, [] { return g_done++; }, [](int before) { g_done = before; });
    CHECK(g_ran == "adc" && g_done == 42);                // 40 -> 41, back to 40, then two more
    CHECK(g_text == "first: part 1 is off: it faulted (C0000005)\n" && g_offs.size() == 1 && g_offs[0].first == 1);
    g_fault = 0;
    CHECK(Fires(kTick) == "dc" && Fires(kLoad) == "ekq");
    // part 0 faults: the whole mod, but what is kept
    g_fault = 'd'; Fires(kTick); g_fault = 0;
    CHECK(Told("second: off: it faulted (C0000005)") && Fires(kTick) == "c" && Fires(kLoad) == "kq");
    // a kept function faults itself: only that one passes through
    g_text.clear(); g_fault = 'k';
    CHECK(Fires(kLoad) == "kq");
    g_fault = 0;
    CHECK(Fires(kLoad) == "q" && Fires(kTick) == "c" && Lines() == 1 && Told("first: a function that goes on when its part is off faulted (C0000005)"));
    CHECK(gw::Listened(kLoad) && gw::Listened(kTick));
    g_fault = 'c'; Fires(kTick);
    CHECK(!gw::Listened(kTick));                          // nobody is left
    // off() itself faults
    Fresh();
    Load("o", "o", { Event<'a'>("tick", 1, 1), Event<'b'>("tick", 2, 2), Event<'c'>("tick", 3) });
    gw::g_mods[0].tellOff = [](std::int32_t, const char*) { *(volatile int*)8 = 1; };
    gw::Close();
    g_fault = 'a';
    CHECK(Fires(kTick) == "abc" && Fires(kTick) == "bc");
}

// values, functions of the game and areas: filled when all is there, and only then the game is touched
static void Named() {
    Fresh();
    GwValue depth = 0, second = 0, third = 0;
    GwFn dig = nullptr, other = nullptr;
    const int *area = nullptr, *never = nullptr;
    const auto value = [](int part, const char* name, GwValue* out) { return GwNeed{ part, GW_VALUE, 0, name, 0, 0, 0, out, nullptr }; };
    const auto call = [](int part, const char* name, GwFn* out) { return GwNeed{ part, GW_CALL, 0, name, 0, 0, 0, out, nullptr }; };
    Load("v", "v", { value(0, "depth", &depth), call(0, "dig", &dig), { 0, GW_ASK, 0, "there", 1, 0, 0, &area, nullptr },
                     value(1, "lost", &second), Event<'a'>("tick", 1, 1), call(2, "lost", &other), value(3, "width", &third), call(4, "fly", &other),
                     value(5, "depth", nullptr) });
    CHECK(g_plan.said == GW_YES && depth == 7 && dig == &gw::Shovel && area && *area == 7 && !second && !third && !other);
    CHECK(Told("v: part 1 is off: the list for this build of the game has no some.value") &&
          Told("v: part 2 is off: the list for this build of the game has no some.call") && Told("v: part 3 is off: this Groundwork has no form of width") &&
          Told("v: part 4 is off: this Groundwork has no form of fly") && Told("v: part 5 is off: a need without its name, its place or its function") && Lines() == 7);
    CHECK(gw::g_opened == 1 && g_hooked.empty() && gw::g_settled == "j");
    // the whole mod lacks one: nothing is opened, hooked or filled, and what was put in for it comes out
    Fresh();
    depth = 0; dig = nullptr;
    Load("w", "w", { value(0, "depth", &depth), call(0, "dig", &dig), { 0, GW_ASK, 0, "there", 1, 0, 0, &area, nullptr }, call(0, "lost", &other), Event<'a'>("tick", 1) });
    CHECK(g_plan.said == GW_NO && !depth && !dig && !other && !gw::g_opened && g_hooked.empty() && gw::g_settled == "n" && Lines() == 2);
    // the game's code has another form, for an area or for an event: the same, before anything is opened
    for (const bool event : { false, true }) {
        Fresh();
        gw::g_unfit = "the code there is another";
        Load("u", "u", { event ? Event<'a'>("tick", 1) : GwNeed{ 0, GW_ASK, 0, "there", 1, 0, 0, &never, nullptr } });
        CHECK(g_plan.said == GW_NO && !never && !gw::g_opened && g_hooked.empty() && gw::g_settled == "n");
        CHECK(g_text == "u: hello 5\nu: off: the code there is another\n");
    }
    // a hook that does not go in after the area is open already: Settle(false) takes back
    Fresh();
    Load("h", "h", { { 0, GW_ASK, 0, "there", 1, 0, 0, &never, nullptr }, value(0, "depth", &depth), Event<'a'>("lost", 1) });
    CHECK(g_plan.said == GW_NO && !never && !depth && gw::g_opened == 1 && gw::g_settled == "n" && Told("h: off: a call is not what the list says"));
}

static GwAnswer g_says[128];                              // what each made-up mod answers
template <char Who> GwAnswer Answer(const void* arg) { CHECK(arg == &g_says); Run(Who); return g_says[(int)Who]; }
template <char Who> GwNeed Question(const char* name, int order, int part = 0) {
    return { part, GW_QUESTION, 0, name, order, 0, 0, nullptr, (GwFn)&Answer<Who> };
}
static std::string Asks(bool yes) {
    g_ran.clear();
    CHECK(gw::Ask(kMay, &g_says) == yes);
    return g_ran;
}
static void Questions() {
    Fresh();
    for (GwAnswer& a : g_says) a = GW_UNKNOWN;
    Load("a", "a", { Question<'a'>("may", 300, 1), Event<'x'>("tick", 1) });
    Load("b", "b", { Question<'b'>("may", 100) });
    Load("c", "c", { Question<'c'>("may", 200) });
    // an event is no question, and a question no event
    Load("d", "d", { Question<'d'>("tick", 1) });
    CHECK(g_plan.said == GW_NO && Told("d: off: this Groundwork has no question \"tick\""));
    Load("e", "e", { Event<'e'>("may", 1) });
    CHECK(g_plan.said == GW_NO && Told("e: off: this Groundwork has no event \"may\""));
    CHECK(Asks(false).empty());                           // not before all are loaded: the game's own answer
    gw::Close();
    CHECK(Asks(false) == "bca" && gw::Listened(kMay));    // by number; no opinion of anybody: the game's own answer
    g_says['c'] = GW_YES;
    CHECK(Asks(true) == "bc");                            // the first yes; nobody is asked after it
    for (const GwAnswer other : std::vector<GwAnswer>{ GW_NO, GW_UNKNOWN, 7, -1 }) { g_says['b'] = other; CHECK(Asks(true) == "bc"); }   // only yes counts
    g_says['b'] = GW_YES;
    CHECK(Asks(true) == "b");
    // a fault is no yes, the others are asked, and the part of the mod that faulted is off
    g_text.clear(); g_fault = 'b';
    CHECK(Asks(true) == "bc" && g_text == "b: off: it faulted (C0000005)\n");
    g_fault = 0;
    CHECK(Asks(true) == "c");
    g_says['c'] = GW_UNKNOWN; g_says['a'] = GW_YES;
    g_fault = 'a'; g_text.clear();
    CHECK(Asks(false) == "ca" && g_text == "a: part 1 is off: it faulted (C0000005)\n" && Fires(kTick) == "x");
    g_fault = 0;
    CHECK(Asks(false) == "c");
}

static int g_whose[2];                                    // Caller() seen from two parts
static void Callers() {
    Fresh();
    const auto see = [](int part, int order, void (*fn)(const void*)) { return GwNeed{ part, GW_EVENT, 0, "tick", order, 0, 0, nullptr, (GwFn)fn }; };
    Load("one", "one", { see(1, 1, [](const void*) { g_whose[0] = gw::Caller(); }), see(2, 2, [](const void*) { g_whose[1] = gw::Caller(); *(volatile int*)8 = 1; }) });
    gw::Close();
    CHECK(!gw::Caller() && !gw::Goes(0));
    Fires(kTick);
    CHECK(g_whose[0] && g_whose[1] && g_whose[0] != g_whose[1] && !gw::Caller());
    CHECK(gw::Goes(g_whose[0]) && !gw::Goes(g_whose[1])); // the second faulted: what it made goes
}

// Groundwork's own reading faulted: each mod that asks for something of the game is named, no other
static void Nobody() {
    Fresh();
    const int* area = nullptr;
    const auto ask = [&](int part, const char* name) { return GwNeed{ part, GW_ASK, 0, name, 1, 0, 0, &area, nullptr }; };
    void (*const tell)(const void*) = [](const void*) { gw::Unanswered(); };
    Load("asks", "asks", { ask(0, "there"), GwNeed{ 0, GW_EVENT, 0, "tick", 1, 0, 0, nullptr, (GwFn)tell } });
    Load("too", "too", { ask(1, "there"), Event<'a'>("load", 1) });
    Load("none", "none", { Event<'b'>("load", 2) });       // asks for nothing
    Load("off", "off", { ask(0, "lost") });                // off already
    Load("half", "half", { ask(1, "lost"), Event<'c'>("load", 3) }); // the part that asks is off
    gw::Close();
    g_text.clear();
    Fires(kTick);
    const std::string line = ": Groundwork gives it no more answers about the game until the next start";
    CHECK(g_text == "asks" + line + " (it was asking)\ntoo" + line + "\n");
}

// GW_SWITCH: no at the start, and its part is not started and nothing is touched for it
static void Switches() {
    static bool on, more;
    const auto need = [](int part, const char* name, bool* out, int flags) { return GwNeed{ part, GW_YESNO, (std::uint16_t)flags, name, 0, 0, 0, out, nullptr }; };
    const int* area = nullptr;
    const std::vector<GwNeed> needs = { need(0, "on", &on, GW_SWITCH), { 0, GW_ASK, 0, "there", 1, 0, 0, &area, nullptr }, Event<'a'>("tick", 1),
                                        need(1, "more", &more, GW_SWITCH), Event<'b'>("load", 1, 1) };
    Fresh();
    g_defaults = { { "s.on", "true" }, { "s.more", "false" } };
    Load("s", "s", needs);
    CHECK(g_plan.said == GW_YES && on && !more && area && g_hooked == std::vector<int>{ kTick } && gw::g_settled == "j");
    CHECK(Told("s: part 1 is off: its setting more says so; yes needs a restart of the game") && Lines() == 3);
    gw::Close();
    CHECK(Fires(kTick) == "a" && Fires(kLoad).empty());
    g_text.clear();                                       // later it is a setting like the others: the mod is still called and sees it
    g_values["s.on"] = "no"; gw::g_mods[0].readAt = 0;
    CHECK(Fires(kTick) == "a" && !on && g_text.empty());
    g_values["s.on"] = "yes"; gw::g_mods[0].readAt = 0;
    CHECK(Fires(kTick) == "a" && on);
    Fresh();
    g_defaults = { { "s.on", "true" }, { "s.more", "true" } };
    g_values = { { "s.on", "off" } };
    area = nullptr;
    Load("s", "s", needs);
    CHECK(g_plan.said == GW_NO && !area && g_hooked.empty() && !gw::g_opened && gw::g_settled == "n");
    CHECK(g_text == "s: hello 5\ns: off: its setting on says so; yes needs a restart of the game\n");
    // a word that says nothing: the default, and one line
    Fresh();
    g_defaults = { { "s.on", "true" }, { "s.more", "true" } };
    g_values = { { "s.on", "maybe" } };
    Load("s", "s", needs);
    CHECK(g_plan.said == GW_YES && on && more && g_hooked.size() == 2 && Lines() == 3);
}

static void NoMemory() {
    Fresh();
    g_defaults = { { "n.s", "true" } };
    static bool b;
    Load("n", "n", { Event<'a'>("tick", 1), { 0, GW_YESNO, 0, "s", 0, 0, 0, &b, nullptr } });
    gw::Close();
    gw::g_mods[0].readAt = GetTickCount64() + 1000000;    // no look at the settings
    g_ran.reserve(5000);
    const long before = g_taken;
    for (int i = 0; i < 2000; i++) gw::Fire(kTick, nullptr, nullptr, nullptr);
    CHECK(g_taken == before && g_ran.size() == 2000);
}

int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    gw::Init(&KeepLog);
    StartupSwitch();
    Joining();
    Refused();
    Missing();
    Words();
    Order();
    Faults();
    Named();
    Questions();
    Callers();
    Nobody();
    Switches();
    NoMemory();
    printf(g_failed ? "groundwork board: %d FAILED\n" : "PASS groundwork board: joining, parts, settings, order, faults, values and calls by name, questions, switches, no memory\n", g_failed);
    return g_failed ? 1 : 0;
}
