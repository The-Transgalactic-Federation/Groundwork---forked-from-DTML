// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// Optional gameplay integration, selected after manifest discovery.
#include "kit.h"
#include "numbers.h"
#include "mod_dirs.h"
#include "kit_bring.h"
#include "ml_api.h"
#include "mod_config.h"
#include "kit_spawner.h"
#include "kit_notice.h"
#include "kit_light.h"
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;

extern "C" void KitItemSpyThunk();
extern "C" uint64_t g_kitItemOrig;
extern "C" uint64_t g_kitHudNext, g_kitLateNext, g_kitMouseNext;

namespace kit {
namespace {

LogFn Log = nullptr;


}  // namespace

// ================================================================== writing into the game's code (the light hooks)
namespace {
uint8_t* g_ib;
bool Call5Is(uint32_t at, uint64_t target) {
    const uint8_t* p = g_ib + at;
    return p[0] == 0xE8 && (int64_t)(at + 5) + *(const int32_t*)(p + 1) == (int64_t)target;
}
bool BytesAre(uint32_t at, const char* hex) {
    size_t n = strlen(hex) / 2;
    for (size_t i = 0; i < n; i++) {
        unsigned v; sscanf_s(hex + 2 * i, "%2x", &v);
        if (g_ib[at + i] != v) return false;
    }
    return true;
}
int32_t Rel(const uint8_t* from_next, const uint8_t* to) { return (int32_t)(to - from_next); }
bool Near(const uint8_t* a, const uint8_t* b) { int64_t d = a - b; return d > -0x7FF00000LL && d < 0x7FF00000LL; }

struct Writer {                                          // writes into the game's code, one region at a time
    int n = 0;
    void Put(uint32_t at, const void* src, size_t len) {
        DWORD old;
        VirtualProtect(g_ib + at, len, PAGE_EXECUTE_READWRITE, &old);
        memcpy(g_ib + at, src, len);
        VirtualProtect(g_ib + at, len, old, &old);
        ml::LoaderWrote(g_ib + at, len);
        FlushInstructionCache(GetCurrentProcess(), g_ib + at, len);
        n++;
    }
    void Call(uint32_t at, const uint8_t* to) { uint8_t b[5] = { 0xE8 }; *(int32_t*)(b + 1) = Rel(g_ib + at + 5, to); Put(at, b, 5); }
    void Jmp(uint32_t at, const uint8_t* to, int nops) { uint8_t b[16] = { 0xE9 }; *(int32_t*)(b + 1) = Rel(g_ib + at + 5, to); memset(b + 5, 0x90, nops); Put(at, b, 5 + nops); }
    void Disp(uint32_t dispAt, uint32_t nextAt, const uint8_t* to) { int32_t d = Rel(g_ib + nextAt, to); Put(dispAt, &d, 4); }
};
}  // namespace

// Explain why requested gameplay events are unavailable.
static void BranchNotice(uint64_t size, const std::vector<std::string>& plugins) {
    std::vector<std::string> mods;
    for (auto* names : { &EventMods(), &plugins })          // a plugin needs no events to be off here
        for (auto& c : *names)
            if (std::find(mods.begin(), mods.end(), c) == mods.end()) mods.push_back(c);
    if (mods.empty()) return;                             // only files and site edits: those work on any build
    std::string list, id = mods::GameId(), num = mods::GameNumber();
    for (size_t i = 0; i < mods.size(); i++) list += (i ? ", " : "") + mods[i];
    std::string game = (num.empty() ? std::string() : num + " ") + (id.empty() ? std::string("unknown build") : id);
    std::string t = "Dirt Town updated (now " + game + "). This mod loader (" + ModLoaderVersion() +
        ") does not know this game build yet, so until a loader update these mods are off:\n\n" + list +
        "\n\nOfficial machines and compatible file mods can still load. Runtime tools are off.";
    mods::Notice("build:" + std::to_string(size) + ":" + id + "|" + list, t);
    Log("kit: told the player these mods are off on game %s until a loader update: %s", id.empty() ? "(unknown)" : id.c_str(), list.c_str());
}

// ---- the light hooks: a game build with its own mods (format 1, %APPDATA%\Dirt Town\<id>\mods) has every machine a
// mod can add, so the kit's machine changes are not needed there. What code mods still get from the loader: tick,
// frame (their windows, the slips, the cards), draw_item, cab_screen, camera, and the loader's line on the main menu.
struct LightBuild {
    uint32_t springs, springCalls[2];                     // the site's springs, called twice a tick: tick
    uint32_t drawItem;                                    // the draw-item routine (its 0x71-byte body runs on the stub page)
    uint32_t hudSite, hudFn, lateSite, lateFn;            // the main loop's HUD call and the call after it
    uint32_t mouseSite;                                   // cmp <flag>, [rsp + x]: the mouse for the UI
    uint32_t mouseSlot;                                   // the wanted mouse state's place on the main loop's stack (0: it is in bl)
    uint32_t cabCall, cabDraw, camCall, camFn, cabChk1, cabChk2;
    uint32_t footCall, footLea, addText;                  // the main menu's foot line (AddText) and its lea of the text
};

// The game's ImGui, which the loader's windows, slips and menu line draw in. Asked once, so one line at most.
static bool Windows(kit::spawner::LightImGui& out) {
    static kit::spawner::LightImGui got{};
    static const bool ok = numbers::Part("the loader's windows and menu line",
        { { "imgui.context", &got.gimgui }, { "imgui.alloc_fn", &got.alloc_fn }, { "imgui.free_fn", &got.free_fn },
          { "imgui.alloc_user", &got.alloc_user }, { "imgui.next_window_size", &got.set_next_size },
          { "imgui.create_context_call", &got.create_ctx } }, Log);
    out = got;
    return ok;
}


extern "C" uint64_t g_kitLightSprings;
extern "C" void KitHudThunkR15();
extern "C" void KitHudLateThunkR15();
extern "C" void KitHudThunkRdi();
extern "C" void KitHudLateThunkRdi();
extern "C" void KitHudThunkR12();
extern "C" void KitHudLateThunkR12();
extern "C" void KitHudThunkR14();
extern "C" void KitHudLateThunkR14();
extern "C" void KitMouseThunkBl();
extern "C" uint64_t g_kitMouseSlot;
extern "C" void KitMouseThunkSlot();
extern "C" void KitLightSprings();
extern "C" void KitLightTick(uintptr_t site) { ml::Tick(site); }

static bool PatchLight() {
    LightBuild L{};
    g_ib = (uint8_t*)GetModuleHandleW(nullptr);
    uint8_t* stubs = nullptr;                             // 14-byte jumps to this DLL, within 2 GB of the game's code
    for (uintptr_t a = ((uintptr_t)g_ib + 0x4000000) & ~(uintptr_t)0xFFFF; a < (uintptr_t)g_ib + 0x60000000; a += 0x10000)
        if ((stubs = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))) break;
    if (!stubs || !Near(stubs, g_ib) || !Near(stubs + 0x1000, g_ib + 0x1000)) { Log("kit: no memory near the game: no events"); return false; }
    memset(stubs, 0xCC, 0x1000);
    auto absJmp = [](uint8_t* at, const void* to) { at[0] = 0xFF; at[1] = 0x25; memset(at + 2, 0, 4); uint64_t a = (uint64_t)to; memcpy(at + 6, &a, 8); };
    Writer w;
    std::string got;
    // tick
    if ((ml::Wants(ML_TICK) || cfg::Features().luau) && numbers::Part("tick",
            { { "site.springs", &L.springs }, { "site.springs_call_1", &L.springCalls[0] }, { "site.springs_call_2", &L.springCalls[1] } }, Log)) {
        if (Call5Is(L.springCalls[0], L.springs) && Call5Is(L.springCalls[1], L.springs)) {
            g_kitLightSprings = (uint64_t)(g_ib + L.springs);
            absJmp(stubs + 0x20, (void*)&KitLightSprings);
            for (auto at : L.springCalls) w.Call(at, stubs + 0x20);
            ml::SetAvailable(ML_TICK, true);
            got += " tick";
        } else Log("kit: the game's springs are not what was expected: no tick");
    }
    // draw_item: the routine's entry goes by KitItemSpyThunk, its body runs from the stub page
    if (ml::Wants(ML_DRAW_ITEM) && numbers::Part("draw_item", { { "draw.item", &L.drawItem } }, Log)) {
        if (BytesAre(L.drawItem, "4183f801744a4183f802741cc7828000000000000000c5f857c0c5fa118284000000c3") && BytesAre(L.drawItem + 0x70, "c3")) {
            memcpy(stubs + 0x320, g_ib + L.drawItem, 0x71);
            g_kitItemOrig = (uint64_t)(stubs + 0x320);
            absJmp(stubs + 0x300, (void*)&KitItemSpyThunk);
            w.Jmp(L.drawItem, stubs + 0x300, 0);
            ml::SetAvailable(ML_DRAW_ITEM, true);
            got += " draw_item";
        } else Log("kit: the draw-item routine is not what was expected: no draw_item");
    }
    // frame: the HUD call (debug overlay on) and the call after it (always); the mouse for code mods' windows
    const auto& opt = cfg::Features();
    // A tick-only plugin may submit cards and toasts, even without F10.
    const bool needsUI = ml::Wants(ML_TICK) || opt.spawner || opt.developer || opt.luau || ml::Wants(ML_FRAME) ||
                         ml::Wants(ML_CAMERA) || ml::Wants(ML_CAB_SCREEN);
    if (!needsUI) return w.n > 0;
    kit::spawner::LightImGui ui;
    bool imgui = Windows(ui) && kit::spawner::InitLight(g_ib, ui, Log);
    if (imgui && (opt.spawner || opt.luau || opt.developer)) {
        bool delivery = kit::bring::InitLight(g_ib, mods::GameId().c_str(), Log);
        kit::spawner::LightSheet(opt.spawner && delivery);
    }
    const bool hud = imgui && numbers::Part("frame (code mods' windows, the loader's slips)",
        { { "hud.draw_call", &L.hudSite }, { "hud.draw", &L.hudFn }, { "hud.late_call", &L.lateSite }, { "hud.late", &L.lateFn },
          { "input.mouse_test", &L.mouseSite } }, Log);
    numbers::Get("input.mouse_slot", L.mouseSlot);         // only where the game keeps that state on its stack
    const int siteReg = hud && Call5Is(L.hudSite, L.hudFn) && Call5Is(L.lateSite, L.lateFn) ? numbers::SiteReg(g_ib + L.lateSite) : -1;
    const int mouseLen = L.mouseSlot ? 15 : 7;
    const bool mouse = hud && (L.mouseSlot ? BytesAre(L.mouseSite, "0fb68424") && *(const uint32_t*)(g_ib + L.mouseSite + 4) == L.mouseSlot &&
                                                 BytesAre(L.mouseSite + 8, "3a8424")
                                           : BytesAre(L.mouseSite, "3a9c24"));
    if (siteReg >= 0 && mouse) {
        g_kitHudNext = (uint64_t)(g_ib + L.hudFn);
        absJmp(stubs + 0x40, siteReg == 3 ? (void*)&KitHudThunkR14 : siteReg == 2 ? (void*)&KitHudThunkR12 : siteReg == 1 ? (void*)&KitHudThunkRdi : (void*)&KitHudThunkR15);
        w.Call(L.hudSite, stubs + 0x40);
        g_kitLateNext = (uint64_t)(g_ib + L.lateFn);
        absJmp(stubs + 0x60, siteReg == 3 ? (void*)&KitHudLateThunkR14 : siteReg == 2 ? (void*)&KitHudLateThunkR12 : siteReg == 1 ? (void*)&KitHudLateThunkRdi : (void*)&KitHudLateThunkR15);
        w.Call(L.lateSite, stubs + 0x60);
        // the mouse: the replaced compare runs again on the stub page, then back
        uint8_t* back = stubs + 0x80;
        memcpy(back, g_ib + L.mouseSite, mouseLen);
        absJmp(back + mouseLen, g_ib + L.mouseSite + mouseLen);
        g_kitMouseNext = (uint64_t)back;
        g_kitMouseSlot = L.mouseSlot;
        absJmp(stubs + 0xA0, L.mouseSlot ? (void*)&KitMouseThunkSlot : (void*)&KitMouseThunkBl);
        w.Jmp(L.mouseSite, stubs + 0xA0, mouseLen - 5);
        ml::SetAvailable(ML_FRAME, true);
        got += " frame";
        if (kit::spawner::LightSheetOn()) got += " spawner";
        if ((ml::Wants(ML_CAB_SCREEN) || ml::Wants(ML_CAMERA)) && numbers::Part("cab_screen and camera",
                { { "cab.draw_call", &L.cabCall }, { "cab.draw", &L.cabDraw }, { "camera.update_call", &L.camCall },
                  { "camera.update", &L.camFn }, { "cab.draw_check", &L.cabChk1 }, { "camera.update_check", &L.cabChk2 } }, Log)) {
            if (Call5Is(L.cabCall, L.cabDraw) && Call5Is(L.camCall, L.camFn) && BytesAre(L.cabChk1, "48894310") && BytesAre(L.cabChk2, "48894308")) {
                kit::light::SetCab(g_ib + L.cabDraw, g_ib + L.camFn);
                absJmp(stubs + 0xC0, (void*)&KitCabScreenCall);
                absJmp(stubs + 0xE0, (void*)&KitCabCamCall);
                w.Call(L.cabCall, stubs + 0xC0);
                w.Call(L.camCall, stubs + 0xE0);
                ml::LoaderHooked(g_ib + L.cabCall, g_ib + L.cabDraw, stubs + 0xC0);   // code mods may hook these two as well
                ml::LoaderHooked(g_ib + L.camCall, g_ib + L.camFn, stubs + 0xE0);
                ml::SetAvailable(ML_CAB_SCREEN, true);
                ml::SetAvailable(ML_CAMERA, true);
                got += " cab_screen camera";
            } else Log("kit: the game's cab screen code is not what was expected: no cab_screen / camera events");
        }
    } else if (hud) Log("kit: the game's HUD calls are not what was expected: no frame (code mods' windows, the loader's slips)");
    Log("kit: game %s has its own mods: light hooks in (%s), %d code changes; machines come from the game's mods folder",
        mods::GameId().c_str(), got.empty() ? "none" : got.c_str() + 1, w.n);
    return w.n > 0;
}


// The main menu's line and the start slip: the one change made when nothing else is on, so a player sees that the
// loader runs and whether F10 is on.
static void PatchMenuNote() {
    g_ib = (uint8_t*)GetModuleHandleW(nullptr);
    LightBuild L{};
    kit::spawner::LightImGui ui;
    if (!numbers::Part("the loader's line on the main menu",
            { { "menu.foot_call", &L.footCall }, { "menu.foot_lea", &L.footLea }, { "imgui.add_text", &L.addText } }, Log) ||
        !Windows(ui)) return;
    if (!Call5Is(L.footCall, L.addText) || !BytesAre(L.footLea, "488d0d") || !kit::spawner::InitLight(g_ib, ui, Log)) {
        Log("kit: the main menu is not what was expected: no loader line on it");
        return;
    }
    uint8_t* page = nullptr;
    for (uintptr_t a = ((uintptr_t)g_ib + 0x4000000) & ~(uintptr_t)0xFFFF; a < (uintptr_t)g_ib + 0x60000000; a += 0x10000)
        if ((page = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))) break;
    if (!page || !Near(page, g_ib) || !Near(page + 0x1000, g_ib + 0x1000)) { Log("kit: no memory near the game: no loader line"); return; }
    kit::notice::SetBuild(ui.gimgui, L.addText);
    if (!kit::notice::Init(g_ib, Log)) return;
    memset(page, 0xCC, 0x1000);
    page[0] = 0xFF; page[1] = 0x25; memset(page + 2, 0, 4);
    const uint64_t to = (uint64_t)(void*)&KitFooterText;
    memcpy(page + 6, &to, 8);
    Writer w;
    w.Call(L.footCall, page);
}

void MenuNote(LogFn log) {
    Log = log;
    PatchMenuNote();
}

// A list with neither a tick nor a frame: nothing a code mod or the spawner could run on.
bool RunsPlugins() { return numbers::Has("site.springs") || numbers::Has("hud.draw_call"); }

bool PatchGame(LogFn log, const std::vector<std::string>& plugins) {
    Log = log;
    const std::string& id = mods::GameId();
    if (!RunsPlugins()) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::error_code ec;
        const uint64_t size = fs::file_size(exe, ec);
        Log("Unsupported build %s (%llu bytes). Runtime events, extended Luau and spawner disabled.",
            id.empty() ? "unknown" : id.c_str(), (unsigned long long)size);
        BranchNotice(size, plugins);
        return false;
    }
    uint32_t machines, seat, player, walkers, posAt;
    const bool site = numbers::Part("the machine list for code mods",
        { { "site.machines", &machines }, { "site.seat", &seat }, { "site.seat_gen", &player }, { "site.first_walker", &walkers },
          { "machine.pos_slot_at", &posAt } }, Log) &&
        numbers::ListForm("the machine list for code mods", Log);
    ml::SetPosSlot(site ? int(posAt / 8) : -1);           // -1: no machine's position is asked for
    // The form is the game's, whether or not this part has all its rows: world.jobs reads lists of the site too.
    ml::SetSite(site, machines, seat, player, walkers, numbers::Has("site.machines.count"));
    uint32_t nameAt;
    numbers::Part("machine names for code mods", { { "machine.name", &nameAt } }, Log);
    ml::SetNameAt(nameAt);                                // 0: names are off
    if (!kit::bring::InitPosition())
        Log("SDK: on-foot player position unavailable");
    ml::StartServices();
    const auto& opt = cfg::Features();
    if ((opt.spawner || opt.developer || opt.luau || !EventMods().empty()) && PatchLight())
        ml::EngineOn();
    PatchMenuNote();
    return true;
}

}  // namespace kit

// Legacy export retained for compiled plugins. Machine names are now game-owned.
extern "C" int ModLoaderMachineDisplay(const char* record, char* out, unsigned n) {
    (void)record; (void)out; (void)n;                     // loader 3: no catalog machines; the asker names it its own way
    return 0;
}
