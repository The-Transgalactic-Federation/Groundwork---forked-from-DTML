// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// The loader's side of sdk/modloader.h: the events code mods ask for, their settings, the paper HUD's cards and
// notes. kit.cpp reads each mod.toml (events = [...], [[setting]]) and puts in the hooks the events need; the hooks
// call the Dispatch functions here.
#pragma once
#include "../sdk/modloader.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ml {
using LogFn = void (*)(const char*, ...);
void StartServices();
void Init(std::uint8_t* game, LogFn log);

// a mod's mod.toml: the events it named (unknown names are logged and skipped)
void Declare(const std::string& mod, const std::vector<std::string>& events);
bool Wants(int event);                                    // some mod asked for it (put its hook in)
void SetAvailable(int event, bool on);                    // its hook is in (Subscribe answers 1 only then)
// the loader changed the game's code here (HookCall leaves these bytes alone)
void LoaderWrote(const void* at, std::size_t len);
// the loader sent the game's call at `at` to a wrapper of its own that keeps the game function's signature: HookCall
// may put mods in front of it (their "original" is the loader's wrapper, which calls the game's function)
void LoaderHooked(const void* at, const void* original, const void* wrapper);
// the loader's game changes are in (MLApi.engine)
void EngineOn();
void SetPosSlot(int slot);                               // a machine's position in its vtable (kit.cpp, per build)
int PosSlot();
// where this build keeps the site's machine list, the driven machine's number, the local player's number and the
// first figure's number (Controlled, PlayerPos). The kit build's are the default; known = false on a build the
// loader has no figures for (Controlled and PlayerPos then answer 0).
void SetSite(bool known, std::uint32_t machines, std::uint32_t seat, std::uint32_t player, std::uint32_t walkers, bool counted = false);
// a list in the site at `at`: its first item and how many (0 when it makes no sense). The game kept pointer and end
// until 6b14b4017d86, pointer and count since 8bc760ee0dcf. Not guarded: call inside __try
bool ListsCounted();
void SetNameAt(std::uint32_t at);                          // where a machine keeps its name; 0: names are off
std::uint64_t ListOf(std::uintptr_t at, std::size_t itemSize, std::uintptr_t* first);

// the site's machine list (the inspector): count, the n-th machine (0 past the end), any machine's position
int MachineCount(std::uintptr_t site);
std::uintptr_t Machine(std::uintptr_t site, int n);
bool MachinePos(std::uintptr_t machine, double xyz[3]);
std::uint32_t SiteMachinesOffset();

// the hooks
void Tick(std::uintptr_t site);
void Frame(std::uintptr_t site);
void DrawItem(std::uintptr_t obj, std::uint8_t* item);
void TrailerItem(std::uintptr_t trailer, std::uint8_t* item);
std::uint64_t TrailerMask(std::uintptr_t trailer, std::uint32_t body, std::uint64_t mask);
void PhysicsStep(std::uintptr_t phys);
void MachinePanel(std::uintptr_t captures);
void CabScreen(std::uint8_t* screen, void* a, void* b, int after);
void Camera(std::uintptr_t camera);

// the paper HUD (kit_spawner.cpp): the cards handed in lately (copies, valid until the next call), a new passing
// note (nullptr when none since the last call)
int Cards(MLCard* out, int max);
const char* TakeToast();
void Toast(const char* t);                               // a passing note from the loader itself
// hot reload: every event callback of this module is dropped and their slots freed (true), once no callback runs.
// false (and why) for a module that used HookCall: its hooks stay, so it must stay loaded.
bool DropModule(void* module, std::string* why);
// Groundwork (groundwork.h) calls into the DLL of `fn` from now on: it must stay loaded, like one that used HookCall.
void KeepLoaded(const void* fn);
// Groundwork's own hooks go through the same chain as the mods' (HookCall). CallGoes: the call or jmp at `site` goes to `to` in the game,
// or did before mods hooked it, and may be hooked; nothing is written. HookedBy: this DLL hooked the call itself.
bool CallGoes(std::uint32_t site, std::uint32_t to);
// where the call at `site` goes in the game, or went before mods hooked it; false: no call that may be hooked
bool CallTarget(std::uint32_t site, std::uint32_t& to);
bool HookCall(const char* who, std::uint32_t site, std::uint32_t to, void* fn, void** orig);
bool HookedBy(void* module, std::uint32_t site);
}

extern "C" std::uint8_t g_modMouse;                      // a mod's window has the mouse (kit_thunks.asm)
extern "C" const MLApi* ModLoaderApi(int version);
