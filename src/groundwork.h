// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Groundwork: the plugs of sdk/groundwork.h. groundwork.cpp keeps the mods (what they need, their parts, settings, order and
// faults) and knows nothing of the game; groundwork_game.cpp is the side that touches it and the only one that changes with it.
#pragma once
#include "../sdk/groundwork.h"
#include <cstdint>
#include <filesystem>

namespace gw {
using LogFn = void (*)(const char* fmt, ...);
void Init(LogFn log);
// A mod's DLL was loaded: its gw_start is called, when it has one.
void StartMod(void* module, const char* mod);
// The same by the DLL's own path: a mod goes by the name of the folder its DLL lies in. The loader calls this one.
void StartMod(void* module, const std::filesystem::path& dll);
// All mods are loaded: from here on nobody joins, and the events run. A call into a mod takes no memory and no lock;
// only the look at its settings, once a second, may.
void Close();
// whether this DLL joined and has an event that Groundwork hooks at this call of the game (HookCall refuses it a second time)
bool Uses(void* module, std::uint32_t site);
// The loader's own look at the site, each step of the game and each picture (0: no site): so a machine that was kept is known to be
// still the same one, also when another one has its place and its address by now.
void Watch(std::uintptr_t site);

// ---- between the two files
enum Event { kPanelRows, kStep, kWorldNew, kToolStep, kWorldSize, kToolFits, kEvents };
constexpr int kFirstQuestion = kToolFits;                 // events before it, questions from it on
const char* OpenWorldSize(void* owner);                   // HookEvent for kWorldSize, and EventHooks (groundwork_world.cpp)
bool WorldSizeHooks(std::uint32_t site);
bool WorldSize(int nx, int nz, float cell, bool grow, bool loading, int& x, int& z, float& metres);
// the struct of an area; nullptr, and *missing: the name of what this build of the game lacks ("" when there is no such area)
const void* Area(const char* name, int version, const char** missing);
bool Starting(const char* mod);
// what the game must be changed for before the area works; nullptr: nothing, or it is in
const char* OpenArea(const void* area);
// Looks at the game's code for an area, or an event when area is nullptr, and writes nothing. nullptr: it is as expected
const char* Unfit(const void* area, int event);
GwValue ValueOf(const char* name, const char** missing);  // 0, and *missing as Area says it
GwFn CallOf(const char* name, const char** missing);
int EventOf(const char* name);                            // -1: no such event or question
// hooks what the event needs (once). nullptr: it is in; else what is missing. `owner`: the DLL that asks
const char* HookEvent(int event, void* owner);
// A mod has joined or not: what was changed in the game's code for it stays, or comes out again.
void Settle(bool joined);
bool EventHooks(int event, std::uint32_t site);
bool Listened(int event);                                 // somebody still wants it
// before(), then the function, for each mod in order; after a fault undo(mark) with what mark() gave before that call
// A question put as an event gives a fresh copy to each listener. Only a completed call has an answer.
struct Replies {
    void* context;
    void* (*prepare)(void*);
    void (*collect)(void*);
};
void Fire(int event, const void* arg, int (*mark)(), void (*undo)(int), const Replies* replies = nullptr);
bool Ask(int question, const void* arg);                  // one of them says yes
int Caller();                                             // the part of the mod that is being called; 0: none
bool Goes(int caller);                                    // it is not off
bool ToolEventHooks(int event, std::uint32_t site);        // the same for EventHooks
const char* HookToolEvent(int event);                     // HookEvent for all but the panel (groundwork_tools.cpp)
void Step(std::uintptr_t site);                           // the loader: a step of the site is done
// Between groundwork_game.cpp and groundwork_tools.cpp, both on the game's side.
namespace in {
extern std::uintptr_t g_site;                             // the site of the event that runs; 0 outside of events
extern bool g_faulted;                                    // our own reading of the game faulted: every plug says "unknown" from then on
void Faulted();                                           // sets it, and says so, also which mods get no more answers
// What a mod points to is read and written outside of our guards, before and after them: a bad pointer is the mod's own fault, and it
// alone goes off. Inside of a guard the same fault would end the answers for every mod.
template <std::size_t N> struct Text {
    char t[N];
    std::size_t length = 0;
    bool whole;                                           // it had room
    explicit Text(const char* from) {
        while (length < N - 1 && from[length]) { t[length] = from[length]; length++; }
        whole = !from[length];
        t[length] = 0;
    }
};
const char* MissingMachine();                             // the machine list; nullptr: all there
GwThing ThingOf(std::uintptr_t site, std::uintptr_t machine);
std::uintptr_t MachineOf(GwThing t);                      // 0: gone, or no machine
GwThing NextMachine(GwThing after);                       // {0, 0}: that was the last
const void* ToolArea(const char* name, const char** missing);   // groundwork_tools.cpp: what groundwork_game.cpp does not have itself
}
bool Open();                                              // Close() was called
void Say(const char* fmt, ...);
// For our guards: whether a fault inside of them is ours. A stack that ran out while a mod is being called is that mod's: it goes on to
// the guard round the mod, which ends the mod and mends the stack.
int Ours(unsigned long code);
void Unanswered();                                        // a line for each mod that asks for something of the game: it gets no more answers
void TellOnce(std::uint32_t what, const char* text);      // a line about the mod that is being called, once for each `what` (0 to 31)
}
