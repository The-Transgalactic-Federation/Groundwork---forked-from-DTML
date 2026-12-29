// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Groundwork's keeper of mods: who joined, with which parts, settings and events (groundwork.h). Nothing of the game in here.
#include "groundwork.h"
#include "ml_api.h"
#include "mod_config.h"
#include <windows.h>
#include <malloc.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace gw {
namespace {
constexpr int kMods = 64, kNeeds = 64, kParts = 32, kListeners = 64;
constexpr ULONGLONG kSettingsEvery = 1000;               // ms between two looks at a mod's settings

struct Mod {
    char name[64];
    HMODULE module;
    GwNeed needs[kNeeds];
    std::uint32_t count, told;                            // told: one bit for each need whose setting could not be read
    char bad[kNeeds][24];                                 // the word that was told
    bool off[kParts];
    void (*tellOff)(std::int32_t, const char*);
    ULONGLONG readAt;
    std::uint32_t toldOnce;                               // TellOnce: one bit for each line
};
struct Listener { Mod* mod; int event; std::int32_t part, order; bool keep, dead; void (*fn)(const void*); };

LogFn g_log = [](const char*, ...) {};
Mod g_mods[kMods];
int g_modCount = 0;
Listener g_listeners[kListeners];
int g_listenerCount = 0;
std::atomic<bool> g_open{false};
thread_local const char* t_now = nullptr;                 // the mod that is being called
thread_local int g_caller = 0;                            // Caller(): its mod and part; a world may load on a thread of its own
HMODULE g_starting = nullptr;
const char* g_startingName = nullptr;

void Log(const char* fmt, ...) {
    char b[1024];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    g_log("%s: %s", t_now ? t_now : "Groundwork", b);
}

void Fault(DWORD code) { if (code == EXCEPTION_STACK_OVERFLOW) _resetstkoflw(); }
// one guarded call for each shape; the code of the fault, 0: none
DWORD CallStart(void (*fn)(const GwApi*), const GwApi* api) {
    __try { fn(api); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { const DWORD c = GetExceptionCode(); Fault(c); return c; }
}
DWORD CallEvent(void (*fn)(const void*), const void* arg) {
    __try { fn(arg); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { const DWORD c = GetExceptionCode(); Fault(c); return c; }
}
DWORD CallQuestion(GwAnswer (*fn)(const void*), const void* arg, GwAnswer& said) {
    __try { said = fn(arg); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { const DWORD c = GetExceptionCode(); Fault(c); return c; }
}
DWORD CallOff(void (*fn)(std::int32_t, const char*), std::int32_t part, const char* why) {
    __try { fn(part, why); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { const DWORD c = GetExceptionCode(); Fault(c); return c; }
}

struct Calling {                                         // whose call it is, for log()
    const char* before;
    explicit Calling(const char* mod) : before(t_now) { t_now = mod; }
    ~Calling() { t_now = before; }
};

// Switches a part off, once, with its line. Part 0 takes the others with it.
void End(Mod& m, std::int32_t part, const char* why) {
    if (m.off[part] || m.off[0]) return;
    m.off[part] = true;
    if (part) g_log("%s: part %d is off: %s", m.name, part, why);
    else g_log("%s: off: %s", m.name, why);
    if (m.tellOff) {
        Calling c(m.name);
        if (CallOff(m.tellOff, part, why)) m.tellOff = nullptr;
    }
}

bool YesNo(const char* t, bool& out) {
    static const char* const yes[] = { "true", "on", "1", "yes" }; static const char* const no[] = { "false", "off", "0", "no" };
    for (auto* w : yes) if (!_stricmp(t, w)) { out = true; return true; }
    for (auto* w : no) if (!_stricmp(t, w)) { out = false; return true; }
    return false;
}
bool Number(const char* t, float low, float high, float& out) {
    char* end = nullptr;
    const double v = strtod(t, &end);
    if (end == t || !std::isfinite(v)) return false;
    out = (float)(v < low ? low : v > high ? high : v);
    return true;
}
bool Into(const GwNeed& n, const char* text) {
    if (n.shape == GW_NUMBER) return Number(text, n.low, n.high, *(float*)n.out);
    return YesNo(text, *(bool*)n.out);
}
// The settings into the mod's own variables. A word that says nothing: the default, and one line for each new such word.
void Setting(Mod& m, std::uint32_t i) {
    const GwNeed& n = m.needs[i];
    if (n.shape != GW_YESNO && n.shape != GW_NUMBER) return;
    const std::string text = cfg::Get(m.name, n.name);
    if (Into(n, text.c_str())) { m.bad[i][0] = 0; return; }
    const std::string def = cfg::Default(m.name, n.name);
    Into(n, def.c_str());
    if (strncmp(m.bad[i], text.c_str(), sizeof m.bad[i] - 1)) {
        snprintf(m.bad[i], sizeof m.bad[i], "%s", text.c_str());
        g_log("%s: setting %s = \"%s\" is no %s: %s counts", m.name, n.name, text.c_str(),
              n.shape == GW_YESNO ? "yes or no" : "number", def.c_str());
    }
}
void Settings(Mod& m) { for (std::uint32_t i = 0; i < m.count; i++) Setting(m, i); }

bool Listens(const GwNeed& n) { return n.shape == GW_EVENT || n.shape == GW_QUESTION; }
// What keeps this need from being met; nullptr: nothing.
const char* Lacks(const Mod& m, const GwNeed& n, const void*& area) {
    static char why[192];
    const char* missing = nullptr;
    if (!n.name || (!Listens(n) && !n.out) || (Listens(n) && !n.fn)) return "a need without its name, its place or its function";
    if (n.shape == GW_ASK) {
        if ((area = Area(n.name, n.number, &missing))) return Unfit(area, -1);
        if (missing && *missing) snprintf(why, sizeof why, "the list for this build of the game has no %s", missing);
        else snprintf(why, sizeof why, "this Groundwork has no \"%s\" %d", n.name, n.number);
        return why;
    }
    if (n.shape == GW_YESNO || n.shape == GW_NUMBER) {
        bool b; float f;
        const std::string def = cfg::Default(m.name, n.name);
        if (n.shape == GW_YESNO ? YesNo(def.c_str(), b) : Number(def.c_str(), n.low, n.high, f)) return nullptr;
        snprintf(why, sizeof why, "its mod.toml gives the setting %s no default of that kind", n.name);
        return why;
    }
    if (n.shape == GW_VALUE || n.shape == GW_CALL) {
        static_assert(sizeof(GwFn) == sizeof area);
        if (n.shape == GW_VALUE) area = (const void*)(std::intptr_t)ValueOf(n.name, &missing);
        else area = (const void*)CallOf(n.name, &missing);
        if (area) return nullptr;
        if (missing && *missing) snprintf(why, sizeof why, "the list for this build of the game has no %s", missing);
        else snprintf(why, sizeof why, "this Groundwork has no form of %s", n.name);
        return why;
    }
    if (n.shape == GW_EVENT || n.shape == GW_QUESTION) {
        const int e = EventOf(n.name);
        if (e >= 0 && (e >= kFirstQuestion) == (n.shape == GW_QUESTION)) return Unfit(nullptr, e);   // its hooks come last, when all else is there
        snprintf(why, sizeof why, "this Groundwork has no %s \"%s\"", n.shape == GW_EVENT ? "event" : "question", n.name);
        return why;
    }
    return "a need of a shape this Groundwork does not know";
}

GwAnswer Join(const char* mod, const GwNeed* needs, std::uint32_t count, void (*off)(std::int32_t, const char*)) {
    if (!g_starting || g_open || !mod || !needs) {
        g_log("%s: a mod joins once, inside gw_start: not joined", mod ? mod : "?");
        return GW_NO;
    }
    if (_stricmp(mod, g_startingName) || count > kNeeds || g_modCount == kMods) {
        g_log("%s: off: %s", g_startingName, count > kNeeds ? "it needs too many things" : g_modCount == kMods ? "there are too many mods"
              : "it joins by another name than its folder's");
        return GW_NO;
    }
    for (int i = 0; i < g_modCount; i++)
        if (g_mods[i].module == g_starting || !_stricmp(g_mods[i].name, mod)) { g_log("%s: it joined already", mod); return GW_NO; }
    for (std::uint32_t i = 0; i < count; i++)
        if (needs[i].part < 0 || needs[i].part >= kParts) { g_log("%s: off: part %d is no part", mod, needs[i].part); return GW_NO; }
    Mod& m = g_mods[g_modCount++];
    snprintf(m.name, sizeof m.name, "%s", mod);
    m.module = g_starting; m.count = count; m.tellOff = off;
    memcpy(m.needs, needs, count * sizeof *needs);
    // First everything is looked at, the whole mod's part before the others; only then the game is touched.
    const void* area[kNeeds] = {};
    for (int zero = 1; zero >= 0; zero--)
        for (std::uint32_t i = 0; i < count; i++)
            if ((needs[i].part == 0) == (zero == 1) && !m.off[needs[i].part])
                if (const char* why = Lacks(m, needs[i], area[i])) End(m, needs[i].part, why);
    char why[192];
    for (std::uint32_t i = 0; i < count; i++) {
        const GwNeed& n = needs[i];
        if (n.shape != GW_YESNO || !(n.flags & GW_SWITCH) || m.off[0] || m.off[n.part]) continue;
        Setting(m, i);
        if (*(bool*)n.out) continue;
        snprintf(why, sizeof why, "its setting %s says so; yes needs a restart of the game", n.name);
        End(m, n.part, why);
    }
    for (int zero = 1; zero >= 0; zero--)
        for (std::uint32_t i = 0; i < count; i++) {
            const GwNeed& n = needs[i];
            if ((!Listens(n) && n.shape != GW_ASK) || (n.part == 0) != (zero == 1) || m.off[0] || m.off[n.part]) continue;
            if (const char* missing = Listens(n) ? HookEvent(EventOf(n.name), g_starting) : OpenArea(area[i])) {
                snprintf(why, sizeof why, "%s", missing);
                End(m, n.part, why);
            }
        }
    Settle(!m.off[0]);
    if (m.off[0]) return GW_NO;
    for (std::uint32_t i = 0; i < count; i++) {
        const GwNeed& n = needs[i];
        if (m.off[n.part]) continue;
        if (n.shape == GW_ASK || n.shape == GW_CALL) memcpy(n.out, &area[i], sizeof area[i]);
        if (n.shape == GW_VALUE) *(GwValue*)n.out = (GwValue)(std::intptr_t)area[i];
        if (!Listens(n)) continue;
        if (g_listenerCount == kListeners) { End(m, n.part, "there are too many listeners"); continue; }
        g_listeners[g_listenerCount++] = { &m, EventOf(n.name), n.part, n.number, (n.flags & GW_KEEP) != 0, false, (void (*)(const void*))n.fn };
        ml::KeepLoaded((const void*)n.fn);
    }
    if (m.off[0]) return GW_NO;
    ml::KeepLoaded((const void*)off);
    Settings(m);
    m.readAt = GetTickCount64();
    g_log("%s: joined Groundwork", m.name);
    return GW_YES;
}
const GwApi g_api = { 1, &Log, &Join };
} // namespace

void Init(LogFn log) { if (log) g_log = log; }
void Say(const char* fmt, ...) {
    char b[1024];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    g_log("%s", b);
}
void TellOnce(std::uint32_t what, const char* text) {
    for (int i = 0; i < g_modCount; i++) {
        Mod& m = g_mods[i];
        if (m.name != t_now || m.toldOnce >> what & 1) continue;
        m.toldOnce |= 1u << what;
        g_log("%s: %s", m.name, text);
    }
}
int Ours(unsigned long code) { return code == EXCEPTION_STACK_OVERFLOW && t_now ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER; }
void Unanswered() {
    for (int i = 0; i < g_modCount; i++) {
        const Mod& m = g_mods[i];
        bool asks = false;
        for (std::uint32_t n = 0; n < m.count; n++) asks |= !m.off[m.needs[n].part] && (m.needs[n].shape == GW_ASK || m.needs[n].shape == GW_CALL);
        if (asks && !m.off[0]) g_log("%s: Groundwork gives it no more answers about the game until the next start%s", m.name, m.name == t_now ? " (it was asking)" : "");
    }
}
bool Open() { return g_open.load(std::memory_order_acquire); }

void StartMod(void* module, const char* mod) {
    const auto start = module ? (void (*)(const GwApi*))GetProcAddress((HMODULE)module, "gw_start") : nullptr;
    if (!start || !mod) return;
    if (g_open) { g_log("%s: it joins Groundwork when the game starts: not now", mod); return; }
    g_starting = (HMODULE)module; g_startingName = mod;
    ml::KeepLoaded((const void*)start);
    DWORD code;
    { Calling c(mod); code = CallStart(start, &g_api); }
    g_starting = nullptr; g_startingName = nullptr;
    if (!code) return;
    char why[64]; snprintf(why, sizeof why, "a fault while it started (%08lX)", code);
    for (int i = 0; i < g_modCount; i++) if (g_mods[i].module == (HMODULE)module) { End(g_mods[i], 0, why); return; }
    g_log("%s: off: %s", mod, why);
}

void StartMod(void* module, const std::filesystem::path& dll) {
    const auto folder = dll.parent_path().filename().u8string();
    StartMod(module, reinterpret_cast<const char*>(folder.c_str()));
}

bool Starting(const char* mod) { return g_starting && !_stricmp(mod, g_startingName); }

void Close() {
    // By number, never by name or by the order of loading. The same number twice: as they came, and it is said.
    std::stable_sort(g_listeners, g_listeners + g_listenerCount, [](const Listener& a, const Listener& b) {
        return a.event != b.event ? a.event < b.event : a.order < b.order; });
    for (int i = 1; i < g_listenerCount; i++) {
        const Listener &a = g_listeners[i - 1], &b = g_listeners[i];
        if (a.event == b.event && a.order == b.order && a.mod != b.mod)
            g_log("Groundwork: %s and %s have the same place %d in the order", a.mod->name, b.mod->name, a.order);
    }
    g_open.store(true, std::memory_order_release);
}

bool Uses(void* module, std::uint32_t site) {
    for (int i = 0; i < g_listenerCount; i++)
        if (g_listeners[i].mod->module == (HMODULE)module && EventHooks(g_listeners[i].event, site)) return true;
    return false;
}

static bool Wanted(const Listener& l) { return !l.dead && (l.keep || (!l.mod->off[0] && !l.mod->off[l.part])); }
bool Listened(int event) {
    for (int i = 0; i < g_listenerCount; i++) if (g_listeners[i].event == event && Wanted(g_listeners[i])) return true;
    return false;
}

namespace {
struct Part {                                            // Caller() while it lives
    int before;
    explicit Part(const Listener& l) : before(g_caller) { g_caller = (int)(l.mod - g_mods + 1) * kParts + l.part; }
    ~Part() { g_caller = before; }
};
}
int Caller() { return g_caller; }
bool Goes(int caller) {
    const int mod = caller / kParts - 1;
    return mod >= 0 && mod < g_modCount && !g_mods[mod].off[0] && !g_mods[mod].off[caller % kParts];
}

bool Ask(int question, const void* arg) {
    if (!Open()) return false;
    for (int i = 0; i < g_listenerCount; i++) {
        Listener& l = g_listeners[i];
        if (l.event != question || !Wanted(l)) continue;
        GwAnswer said = GW_UNKNOWN;
        DWORD code;
        { Calling c(l.mod->name); Part p(l); code = CallQuestion((GwAnswer (*)(const void*))l.fn, arg, said); }
        if (!code && said == GW_YES) return true;
        if (!code) continue;
        char why[96];
        snprintf(why, sizeof why, "it faulted (%08lX)", code);
        End(*l.mod, l.part, why);
    }
    return false;
}

void Fire(int event, const void* arg, int (*mark)(), void (*undo)(int), const Replies* replies) {
    if (!Open()) return;
    const ULONGLONG now = GetTickCount64();
    for (int i = 0; i < g_listenerCount; i++) {
        Listener& l = g_listeners[i];
        if (l.event != event || !Wanted(l)) continue;
        if (now - l.mod->readAt >= kSettingsEvery) { l.mod->readAt = now; Settings(*l.mod); }
        const int before = mark ? mark() : 0;
        DWORD code;
        const void* const request = replies ? replies->prepare(replies->context) : arg;
        { Calling c(l.mod->name); Part p(l); code = CallEvent(l.fn, request); }
        if (!code) {
            if (replies) replies->collect(replies->context);
            continue;
        }
        if (undo) undo(before);
        char why[96];
        if (l.keep) {
            l.dead = true;                                // it alone passes through from now on
            g_log("%s: a function that goes on when its part is off faulted (%08lX): it is not called again", l.mod->name, code);
        } else {
            snprintf(why, sizeof why, "it faulted (%08lX)", code);
            End(*l.mod, l.part, why);
        }
    }
}
}
