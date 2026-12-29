// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// groundwork.h: what a mod for Dirt Town sees of the game when it is built on Groundwork (our part of the mod loader, version.dll).
// There is no address, offset, size of a thing of the game or game version in here, and a mod needs none: it names what it wants,
// Groundwork knows where and in which form this version of the game has it. What this version lacks switches off the part of the
// mod that asked for it, with one line in mods\modloader.log.
//
//     GW_EXPORT void gw_start(const GwApi* gw)      Groundwork calls it once, when the game starts and before anything is played
//     requires = ["groundwork"]                     in its mod.toml: a loader without Groundwork then skips the mod and says so
//
// This file never changes what is in it. A new shape of a plug gets a new number beside the old one.
// Everything runs on the game's main thread, after gw_start. Plain C, C++ too.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#define GW_EXPORT extern "C" __declspec(dllexport)
#else
#define GW_EXPORT __declspec(dllexport)
#endif

// ---- answers and things
typedef int32_t GwAnswer;
enum {
    GW_NO = 0,
    GW_YES = 1,
    GW_UNKNOWN = 2 // Groundwork cannot say: asked outside an event, about a thing that is gone, or a part of the game is off
};

// A thing of the game: a machine, a tool on one, an item of the catalogue, a stand-in. Two are the same thing when both numbers are;
// {0, 0} is none. One that was kept answers GW_UNKNOWN once Groundwork has seen its machine's place empty or with another machine, or
// could not watch the site for a while: ask for it again. Groundwork looks in each step and each picture. What it does not see is
// another machine that comes to the same place and the same spot in memory between two looks; so a mod that changes something asks
// for its machine anew in each event, or lets go of all it kept at "world.new".
typedef struct GwThing {
    uint32_t number, life;
} GwThing;

typedef struct GwPoint {
    double x, z; // metres on the map
} GwPoint;

// ---- what a mod needs: one line each, given to join()
typedef void (*GwFn)(void);
enum { // shape
    GW_ASK = 1,    // an area by name and version: out = a pointer to its struct below
    GW_YESNO = 2,  // a setting of mod.toml, yes or no: out = a bool. true on 1 yes / false off 0 no; else its default, and a log line
    GW_NUMBER = 3, // a setting of mod.toml, a number: out = a float, held between low and high; no number: its default, and a log line
    GW_EVENT = 4,  // fn is called when it happens; number = its place in the order, small first
    GW_VALUE = 5,  // a value of a thing or of the game, by name: out = a GwValue, for the area "values"
    GW_CALL = 6,   // a function of the game, by name: out = a pointer to a function of the form given below
    GW_QUESTION = 7 // fn answers a question of the game: GwAnswer fn(const its struct*). YES counts; anything else: no opinion, the
                   // game's own answer stands. number = the order; after a YES nobody else is asked
};
enum { // flags
    GW_KEEP = 1,  // an event: still called after its part or the mod is off. When it faults itself, it alone stops
    GW_SWITCH = 2 // a yes or no: when it is no at the start, its part is not started and the game is not touched for it. Later it is
                  // a setting like the others
};
typedef struct GwNeed {
    int32_t part;     // what is missing switches off this part; part 0 is the whole mod
    uint16_t shape, flags;
    const char* name;
    int32_t number;   // GW_ASK: the version; GW_EVENT: the order
    float low, high;  // GW_NUMBER
    void* out;        // filled before join() returns; settings are kept up to date before each call into the mod
    GwFn fn;
} GwNeed;

typedef struct GwApi {
    int32_t version; // of Groundwork: 1
    void (*log)(const char* fmt, ...);
    // Once, inside gw_start. YES: the mod is in, with every part that has all it needs. off(part, why), if given, is called for a part
    // that is off, now or later; Groundwork has written the line in the log already.
    GwAnswer (*join)(const char* mod, const GwNeed* needs, uint32_t count, void (*off)(int32_t part, const char* why));
} GwApi;
#define GW_COUNT(list) ((uint32_t)(sizeof(list) / sizeof *(list)))

// ---- "me", version 1: what I drive
typedef struct GwMeNow {
    GwThing machine;
    GwPoint at; // its middle
} GwMeNow;
typedef struct GwMe {
    GwAnswer (*driving)(GwMeNow* out); // NO: on foot
} GwMe;

// ---- "ground", version 1: the ground against the grade sticks
enum { GW_ON_GRADE = 0, GW_CUT = 1, GW_FILL = 2 };
typedef struct GwTarget {
    GwPoint at;    // where it was measured
    float over;    // metres the ground lies over the target there; below it: less than 0
    int32_t what;  // GW_ON_GRADE within the game's own tolerance, else GW_CUT or GW_FILL
} GwTarget;
typedef struct GwGround {
    // The target the machine I drive works to: by its own height while it has a grade hold, else by the nearest stick. A stick must be
    // within reach metres, unless a height is held without one. at NULL: under the blade or bucket of a machine with a grade hold,
    // else under its middle; a point: the same target there. NO: there is none. UNKNOWN: also for a machine that I do not drive.
    GwAnswer (*target_for)(GwThing machine, float reach, const GwPoint* at, GwTarget* out);
    // The game's own words for it, in the player's language: "cut 0.12 m". NO: they do not fit into room bytes; text is empty then.
    GwAnswer (*words)(const GwTarget* target, char* text, uint32_t room);
} GwGround;

// ---- "panel", version 1, and the event "panel.rows": void fn(const GwPanelRows*)
// While a machine's panel is open, ten times a second and at once when another machine is shown. The rows stay until the next time.
typedef struct GwPanelRows {
    GwThing machine; // the one the panel shows, which need not be the one I drive
} GwPanelRows;
typedef struct GwPanel {
    // A row under the game's own, which nothing can press. label in English, the game translates what it knows; extra is put behind it as
    // it is (NULL or "": nothing). Only with the rows of this event. NO: there is no room for more rows, or a text is too long.
    GwAnswer (*row)(const GwPanelRows* rows, const char* label, const char* value, const char* extra);
} GwPanel;

// ---- "step" and "world.new", events without a struct (NULL). step: after each step of the game's site. world.new: the site is
// emptied, another world goes in; every stand-in is gone.

// ---- "here", version 1: who decides in this game
typedef struct GwHere {
    GwAnswer (*decides)(void);               // I play alone or am the host, and no recorded clip plays
    GwAnswer (*may_change)(GwThing machine); // decides(), and no other player steers it
} GwHere;

// ---- "machines", version 1
typedef struct GwMachines {
    // Walks the machines of the site: {0, 0} gives the first. NO: that was the last.
    GwAnswer (*next)(GwThing* machine);
    // A control by its name in the machine's file, of a machine or an item of the catalogue. NO: it has none of that name. value may
    // be NULL; else it gets where the control stands now, and an item or a machine that does not run in this site gives UNKNOWN.
    GwAnswer (*control)(GwThing on, const char* name, float* value);
    // The game's own tool on the S70 coupler of a modded machine. NO: none, or one of another mod.
    GwAnswer (*tool_of)(GwThing machine, GwThing* tool);
} GwMachines;

// ---- "machine.tool_step", an event: void fn(const GwToolStep*). In each step, after the game's own step of the coupler, for each modded
// machine with something on its S70 coupler
typedef struct GwToolStep {
    GwThing machine;
    GwThing tool;  // {0, 0}: a tool of another mod
    float seconds; // of the step
} GwToolStep;

// ---- "tool.fits", a question: GwAnswer fn(const GwToolFits*). The game would say no: may this tool go on that machine?
typedef struct GwToolFits {
    const char* tool; // "breaker", "rock_claw": the game's own name for the kind
    GwThing on;       // a modded machine or an item of the catalogue; good only as long as this question lasts
} GwToolFits;

// ---- "values", version 1: by name (GW_VALUE). A yes or no is 1 or 0. Which there are: Groundwork's table of forms.
typedef int32_t GwValue;
typedef struct GwValues {
    // thing: the one that has the value; {0, 0} for a value of the site, the settings or the game itself.
    GwAnswer (*get)(GwThing thing, GwValue value, double* out);
    // Only a stand-in's. NO: it is not one that can be set.
    GwAnswer (*set)(GwThing thing, GwValue value, double to);
} GwValues;

// ---- "stand_in.excavator", version 1: an empty excavator of the game that stands for a modded machine, with the machine's tool on it.
// The game's own functions for the hammer (its force, its breaking, dust, sound) see it among the site's excavators. It keeps what is set
// in it from step to step, and is gone when the tool is off the machine, the machine is gone or no longer mine to change, in a new
// world, and when the part that made it is off.
typedef struct GwStandIn {
    // The one of this machine; made when there is none, then *fresh is true. NO: none is free, or another mod has it.
    GwAnswer (*stand_for)(GwThing machine, GwThing* stand_in, bool* fresh);
    GwAnswer (*of)(GwThing machine, GwThing* stand_in); // the one there is. NO: none
    void (*let_go)(GwThing stand_in);
} GwStandIn;

// ---- functions by name (GW_CALL)
// "breaker.blow": one step of a hammer: when the next blow falls.
typedef GwAnswer (*GwBlow)(GwThing stand_in, float seconds);

// ---- "screen", version 1
typedef struct GwScreen {
    void (*card)(const char* title, const char* state); // for this step
    void (*note)(const char* text);                     // a short message, once
    // The game's word in the player's language for an English one, which it is itself when the game has none. NO: no room.
    GwAnswer (*word)(const char* english, char* text, uint32_t room);
} GwScreen;

// ---- "world.size", version 1, an event: void fn(GwWorldSize*). Only positive rectangles larger than the
// game's limit are offered. Each listener gets its own request and a fresh UNKNOWN.
// Any NO wins. For the standard refusal text, give the largest square side in cells
// that fits. The lowest refusal limit wins, with the game's own limit as the floor.
// Zero requests that floor. No answers leaves the game's rule alone.
typedef struct GwWorldSize {
    int32_t nx, nz;
    float cell;                     // metres per cell
    bool editor_grow, loading;      // changing the rectangle, or loading after admission
    GwAnswer allow;
    int32_t limit;
} GwWorldSize;

// ---- "nearby", version 1
typedef struct GwWheelPosition {
    double x, y, z; // metres, copied from one wheel
} GwWheelPosition;
typedef struct GwNearbyNow {
    GwThing driving;
    GwPoint player; // player's position, which may differ from the middle of the machine
    uint32_t slots;
} GwNearbyNow;
typedef struct GwNearby {
    // Inside a site event. NO on foot. UNKNOWN before the first observation or after the site is gone.
    GwAnswer (*now)(GwNearbyNow* out);
    // A zero-based place below slots. NO for an empty place or the driven machine.
    // UNKNOWN if driving no longer matches the seat.
    GwAnswer (*other)(GwThing driving, uint32_t slot, GwThing* out);
    GwAnswer (*wheel)(GwThing machine, uint32_t index, GwWheelPosition* out); // NO beyond the list
    GwAnswer (*name)(GwThing machine, char* text, uint32_t room); // NO if absent or too long
} GwNearby;

#ifdef __cplusplus
}
#endif
