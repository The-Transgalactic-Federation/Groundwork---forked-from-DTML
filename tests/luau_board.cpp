// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// luau_bridge.cpp against a made-up game: the numbers it takes out of a list, and what it does with them.
//   luau_board.exe <list.txt>   prints "name value" for every number it took (luau_board.py compares with the old builds)
//   luau_board.exe              the behaviour tests
#include "../src/luau_bridge.cpp"
#include <cstdlib>
#include <set>

static std::map<std::string, std::uint32_t> listed;
static std::set<std::string> offRows;                     // rows that stand in the list as "off"
extern "C" int DtPlace1(const char* name, std::uint32_t, std::uint32_t* value) noexcept {
    if (offRows.count(name)) return 0;
    const auto at = listed.find(name);
    if (at == listed.end()) return -1;
    *value = at->second;
    return 1;
}
static void Quiet(const char*, ...) {}
namespace ml {   // the made-up site's lists are {first, end} pairs; no machines
bool ListsCounted() { return false; }
std::uint64_t ListOf(std::uintptr_t at, std::size_t size, std::uintptr_t* first) {
    const auto* v = reinterpret_cast<const std::uintptr_t*>(at);
    *first = v[0];
    return (v[1] - v[0]) / size;
}
int MachineCount(std::uintptr_t) { return 0; }
std::uintptr_t Machine(std::uintptr_t, int) { return 0; }
bool MachinePos(std::uintptr_t, double*) { return false; }
}

static void Dump(const char* list) {
    FILE* f = fopen(list, "rb");
    if (!f) { printf("no list %s\n", list); exit(2); }
    char line[512], name[128], value[64];
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "%127s %63s", name, value) == 2 && strcmp(value, "off") && strcmp(name, "places") && strcmp(name, "end")) {
            char kind[64], v[64];
            if (sscanf(line, "%127s %63s %63s", name, kind, v) == 3) listed[name] = strtoul(v, nullptr, 16);
        }
    fclose(f);
    using namespace luau;
    static std::uint8_t image[16];
    g_ib = image;
    FindSession();                      // InitSession's part
    ReadNumbers();
    auto show = [](const char* n, std::uint64_t v) { printf("%s %llu\n", n, (unsigned long long)v); };
    auto at = [&](const char* n, const void* p) { show(n, p ? (std::uint64_t)((const std::uint8_t*)p - g_ib) : 0); };
    show("site.money", g_sf.money); show("site.tick", g_sf.tick); show("site.temperature", g_sf.temp); show("site.rain", g_sf.rain);
    show("site.snowfall", g_sf.snow); show("site.wetness", g_sf.wet); show("site.season", g_sf.season); show("site.falling", g_sf.precip);
    show("site.hosted", g_ss.online); show("site.seat_gen", g_ss.player); show("site.gens", g_ss.owners); show("machine.spawn_beside", g_ss.spawnBeside);
    show("machine.ask_height", g_tf.hStore); show("machine.ask_material", g_tf.idStore); show("machine.ask_material_name", g_tf.nmStore);
    show("ground.read_cell", g_getCell); show("ground.set_cell", g_setCell); show("world.ground", g_gridOff);
    show("site.columns", g_gf.columns); show("site.rows", g_gf.rows); show("site.cell", g_gf.cell);
    show("site.origin_x", g_gf.ox); show("site.origin_z", g_gf.oz); show("cell.materials", g_gf.ids); show("cell.layers", g_gf.layers);
    if (g_waterKind != WaterKind::None) {
        const bool map = g_waterKind == WaterKind::Map;
        show("ground.set_water", g_setWater); show("water.depths", g_wf.depths); show(map ? "water.map_count" : "water.changes", g_wf.changes);
        if (map) { show("water.map", g_wf.map); show("water.values", g_wf.values); show("water.find", g_waterFind); }
        else { show("water.buckets", g_wf.buckets); show("water.bucket_count", g_wf.bucketCount); }
    }
    show("site.tasks", g_jobs.tasks); show("site.task_states", g_jobs.state); show("task.size", g_jobs.stride);
    show("task.x", g_jobs.x); show("task.z", g_jobs.z);
    show("task_state.size", g_jobs.stateSize); show("task_done.size", g_jobs.doneSize);
    show("jobs.claim", g_claimFn); show("site.task_done", g_doneRecs); show("machine.remove", g_removeFn);
    at("lua.gettop", (void*)g_lua.gettop); at("lua.settop", (void*)g_lua.settop); at("lua.type", (void*)g_lua.type);
    at("lua.typename", (void*)g_lua.typename_); at("lua.pushvalue", (void*)g_lua.pushvalue); at("lua.pushnil", (void*)g_lua.pushnil);
    at("lua.pushnumber", (void*)g_lua.pushnumber); at("lua.pushinteger", (void*)g_lua.pushinteger);
    at("lua.pushboolean", (void*)g_lua.pushboolean); at("lua.pushstring", (void*)g_lua.pushstring);
    at("lua.pushlstring", (void*)g_lua.pushlstring); at("lua.pushvector", (void*)g_lua.pushvector);
    at("lua.pushcclosurek", (void*)g_lua.pushcclosurek); at("lua.createtable", (void*)g_lua.createtable);
    at("lua.getfield", (void*)g_lua.getfield); at("lua.setfield", (void*)g_lua.setfield); at("lua.rawget", (void*)g_lua.rawget);
    at("lua.rawset", (void*)g_lua.rawset); at("lua.toboolean", (void*)g_lua.toboolean);
    at("lua.checknumber", (void*)g_lua.checknumber); at("lua.checkinteger", (void*)g_lua.checkinteger);
    at("lua.checklstring", (void*)g_lua.checklstring); at("lua.checktype", (void*)g_lua.checktype);
    at("lua.checkany", (void*)g_lua.checkany); at("lua.tolstring", (void*)g_lua.tolstring); at("lua.error", (void*)g_lua.error);
    show("lua.sandbox_call", g_sandboxSite); show("lua.sandbox", g_sandboxFn);
    show("lua.callbacks", g_cbFn); show("task.width", g_jobs.width); show("task.length", g_jobs.length); show("task.yaw", g_jobs.yaw);
    show("task.name", g_jobs.name); show("task.sheet", g_jobs.sheet); show("task.material", g_jobs.material);
}

// ---- behaviour: the four faults of the numbers table
static int fails = 0;
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); fails += !ok; }
static std::map<std::string, std::string> fields;          // the last table a script would get
static std::string pushed;
static void Tasks() {
    using namespace luau;
    static std::uint8_t site[0x200], task[0x168];
    static std::uintptr_t list[2];
    list[0] = (std::uintptr_t)task; list[1] = list[0] + sizeof task;
    memcpy(site + 0x100, list, sizeof list);
    static const char name[] = "Pit", lost[] = "lost", mat[] = "gravel";
    auto str = [](std::size_t at, const char* t) { const char* p = t; std::uint64_t n = strlen(t); memcpy(task + at, &p, 8); memcpy(task + at + 8, &n, 8); };
    str(8, name); str(0x28, name); str(0x88, lost);
    const char* m = mat; memcpy(task + 0x70, &m, 8);
    const float area[6] = { 1, 2, 3, 4, 5, 6 };          // x, z, radius, width, length, yaw
    memcpy(task + 0xC8, area, sizeof area);
    g_jobs = {};
    g_jobs.tasks = 0x100; g_jobs.stride = sizeof task; g_jobs.name = 8; g_jobs.sheet = 0x28; g_jobs.material = 0x70;
    g_jobs.x = 0xC8; g_jobs.z = 0xCC; g_jobs.width = 0xD4; g_jobs.length = 0xD8; g_jobs.yaw = 0xDC;
    g_site = (std::uintptr_t)site;
    g_lua.createtable = [](void*, int, int) {};
    g_lua.pushinteger = [](void*, int) {};
    g_lua.pushstring = [](void*, const char* v) { pushed = v; };
    g_lua.pushnumber = [](void*, double v) { pushed = std::to_string((int)v); };
    g_lua.pushboolean = [](void*, int v) { pushed = std::to_string(v); };
    g_lua.setfield = [](void*, int, const char* k) { fields[k] = pushed; };
    g_lua.rawset = [](void*, int) {};
    WorldJobs(nullptr);
    Check(fields["x"] == "1" && fields["z"] == "2" && fields["width"] == "4" && fields["length"] == "5" && fields["yaw"] == "6",
          "a task's width, length and yaw");
    Check(fields["material"] == "gravel", "a task's material is its own field, not the lost job's text");
    fields.clear(); const char* none = nullptr; memcpy(task + 0x70, &none, 8);
    WorldJobs(nullptr);
    Check(fields.count("name") && !fields.count("material"), "a task without a material");
}
static std::string lines;
static void Keep(const char* f, ...) {
    char line[512]; va_list a; va_start(a, f); vsnprintf(line, sizeof line, f, a); va_end(a);
    lines += line; lines += '\n';
}
static std::vector<std::uint8_t> claimed;             // the claim records that the claim step was handed
static int claims = 0;
static void Refused(std::uintptr_t, int, void* v) {    // a claim step that writes nothing
    std::uintptr_t w[3]; memcpy(w, v, sizeof w);       // first, end (this build's lists are not counted), room
    const auto* first = (const std::uint8_t*)w[0];
    claimed.assign(first, first + (w[1] - w[0])); claims++;
}
// how many lines hold both texts
static int LinesWith(const char* what, const char* also) {
    int n = 0;
    for (std::size_t a = 0, b; (b = lines.find('\n', a)) != std::string::npos; a = b + 1) {
        const std::string line = lines.substr(a, b - a);
        n += line.find(what) != std::string::npos && line.find(also) != std::string::npos;
    }
    return n;
}
// world.jobs as the list describes it: the form of the game's lists, and the sizes of the records that have no other guard
static void Listed() {
    using namespace luau;
    const std::map<std::string, std::uint32_t> rows = {
        { "site.tasks", 0x100 }, { "task.size", 0x168 }, { "task.name", 8 }, { "task.sheet", 0x28 }, { "task.material", 0x70 },
        { "task.x", 0xC8 }, { "task.z", 0xCC }, { "task.width", 0xD4 }, { "task.length", 0xD8 }, { "task.yaw", 0xDC },
        { "site.task_states", 0x120 }, { "site.machines.end", 0x1A8 },
        { "task_state.size", 0xA0 }, { "task_done.size", 0x14 }, { "task_state.progress", 4 }, { "task_done.done", 4 },
        { "task_done.claim_clears", 8 }, { "task_claim.size", 12 }, { "task_claim.done", 4 } };
    Log = Keep;
    listed = rows; offRows.clear(); lines.clear(); FindJobs();
    Check(g_jobs.tasks == 0x100 && lines.empty(), "world.jobs with the list form of an older game");
    listed.erase("site.machines.end"); listed["site.machines.count"] = 0x1A8; FindJobs();
    Check(g_jobs.tasks == 0x100 && lines.empty(), "world.jobs with the list form of a later game");
    listed.erase("site.machines.count"); FindJobs();
    Check(!g_jobs.tasks && std::count(lines.begin(), lines.end(), '\n') == 1 && lines.find("site.machines.count") != std::string::npos,
          "a list with neither form of the game's lists: world.jobs is off, with one line");

    // two tasks; their states and done records as long as the list says
    static std::uint8_t site[0x200], tasks[2 * 0x168], states[2 * 0xB0], done[2 * 0x20];
    static std::uintptr_t lists[3][2];
    static const char name[] = "Pit", other[] = "Dig";
    for (int i = 0; i < 2; i++) { const char* p = i ? other : name; std::uint64_t n = 3; memcpy(tasks + i * 0x168 + 8, &p, 8); memcpy(tasks + i * 0x168 + 16, &n, 8);
        memcpy(tasks + i * 0x168 + 0x28, &p, 8); memcpy(tasks + i * 0x168 + 0x30, &n, 8); }
    std::uint32_t progressAt = 4, doneAt = 4, clearsAt = 8;   // where a record keeps them
    auto run = [&](std::uint32_t stateSize, std::uint32_t doneSize, const char* off, const char* gone = nullptr) {
        memset(states, 0, sizeof states); memset(done, 0xFF, sizeof done);
        const float seven = 7, three = 3; memcpy(states + stateSize, &three, 4); memcpy(states + stateSize + progressAt, &seven, 4);
        const std::int32_t at = 5; memcpy(done + doneSize, &at, 4);
        listed = rows; offRows.clear(); lines.clear();
        listed["task_state.size"] = stateSize; listed["task_done.size"] = doneSize;
        listed["task_state.progress"] = progressAt; listed["task_done.done"] = doneAt; listed["task_done.claim_clears"] = clearsAt;
        if (gone) listed.erase(gone);
        if (off) offRows.insert(off);
        FindJobs();
        lists[0][0] = (std::uintptr_t)tasks; lists[0][1] = lists[0][0] + sizeof tasks;
        lists[1][0] = (std::uintptr_t)states; lists[1][1] = lists[1][0] + 2 * stateSize;
        lists[2][0] = (std::uintptr_t)done; lists[2][1] = lists[2][0] + 2 * doneSize;
        memcpy(site + 0x100, lists[0], 16); memcpy(site + 0x120, lists[1], 16); memcpy(site + 0x140, lists[2], 16);
        g_doneRecs = 0x140; g_site = (std::uintptr_t)site; fields.clear();
        WorldJobs(nullptr);
    };
    run(0xA0, 0x14, nullptr);
    Check(fields["progress"] == "7" && fields["done"] == "1" && lines.empty(), "job states and done records of today's sizes");
    run(0xB0, 0x18, nullptr);
    Check(fields["progress"] == "7" && fields["done"] == "1", "job states and done records of the sizes the list gives");
    run(0xA0, 0x14, "task_state.size");
    Check(fields.count("name") && fields["progress"] == "0" && fields["done"] == "1" && lines.find("task_state.size") != std::string::npos,
          "a state size the list calls off: no progress, one line");
    run(0xA0, 0x14, "task_done.size");
    Check(fields.count("name") && fields["progress"] == "7" && fields["done"] == "0" && lines.find("task_done.size") != std::string::npos,
          "a done record size the list calls off: the records are not read, one line");
    run(0xA0, 0x14, nullptr, "task_state.size");
    Check(fields.count("name") && fields["progress"] == "0" && std::count(lines.begin(), lines.end(), '\n') == 1 && lines.find("task_state.size") != std::string::npos,
          "a list with no state size: no progress, one line, no size of its own");
    run(0xA0, 0x14, nullptr, "task_done.size");
    Check(fields.count("name") && fields["done"] == "0" && std::count(lines.begin(), lines.end(), '\n') == 1 && lines.find("task_done.size") != std::string::npos,
          "a list with no done record size: the records are not read, one line");

    run(0xA0, 0x14, nullptr, "task_state.progress");      // the state record holds 3 where a progress of 0 would be read
    Check(fields.count("name") && fields["progress"] == "0", "a list without task_state.progress: no progress is read");

    // a later game keeps them elsewhere inside the records: progress is read and a done record written where the list says
    progressAt = 8; doneAt = 6; clearsAt = 0x10;
    run(0xB0, 0x20, nullptr);
    Check(fields["progress"] == "7", "a task's progress is read where the list says");
    const std::int32_t tick = 1234;
    memcpy(site + 0x160, &tick, 4); g_sf.tick = 0x160;
    auto* const before = g_ib;                                // the claim step is called at game+g_claimFn
    g_ib = (std::uint8_t*)&Refused - 0x1000; g_claimFn = 0x1000;
    memset(done, 0xFF, sizeof done);                          // every task still open
    const bool completed = CompleteNow(g_site, "Pit") == 1;
    std::uint8_t want[2 * 0x20];
    memset(want, 0xFF, sizeof want); memcpy(want, &tick, 4); want[doneAt] = 1; memset(want + clearsAt, 0, 8);
    Check(completed && memcmp(done, want, sizeof done) == 0, "a done record is written where the list says, and nothing else");
    // a row of the done record that is not there: nothing of a record is written, the tick of an open task stays -1
    for (const char* row : { "task_done.size", "task_done.done", "task_done.claim_clears" }) {
        run(0xA0, 0x14, nullptr, row);
        memset(done, 0xFF, sizeof done);
        CompleteNow(g_site, "Pit");
        std::uint8_t open[sizeof done]; memset(open, 0xFF, sizeof open);
        Check(memcmp(done, open, sizeof done) == 0, (std::string("a list without ") + row + ": no done record is written").c_str());
    }
    // the claim record that the game's claim step gets: as long, and with its done byte, as the list says
    for (const std::uint32_t at : { 4u, 6u }) {
        const std::uint32_t size = at == 4 ? 12 : 0x18;
        listed = rows; offRows.clear(); listed["task_claim.size"] = size; listed["task_claim.done"] = at; FindJobs();
        claimed.clear(); claims = 0;
        std::vector<std::uint8_t> expect(size, 0);
        const std::uint32_t second = 1; memcpy(expect.data(), &second, 4); expect[at] = 1;
        Check(CompleteNow(g_site, "Dig") == 1 && claims == 1 && claimed == expect,
              at == 4 ? "the claim record of today's form" : "a claim record is made as the list says");
    }
    for (const char* row : { "task_claim.size", "task_claim.done" }) {
        listed = rows; listed.erase(row); offRows.clear(); lines.clear(); claims = 0; FindJobs();
        Check(CompleteNow(g_site, "Pit") == -1 && claims == 0 && LinesWith(row, "") == 1,
              (std::string("a list without ") + row + ": nothing is claimed, one line").c_str());
    }
    // a done byte that is not inside the record, or over the task's number, or a record longer than our room for it
    for (const auto& bad : { std::pair<std::uint32_t, std::uint32_t>{ 12, 12 }, { 12, 2 }, { 80, 4 } }) {
        listed = rows; offRows.clear(); lines.clear(); claims = 0;
        listed["task_claim.size"] = bad.first; listed["task_claim.done"] = bad.second; FindJobs();
        Check(CompleteNow(g_site, "Pit") == -1 && claims == 0, "a claim record that cannot be: nothing is claimed");
    }
    // what the script is told: false without the claim rows, though the game's claim step is there
    g_lua.checklstring = [](void*, int, std::size_t*) -> const char* { return "Pit"; };
    const auto asked = [&](const char* gone) {
        listed = rows; offRows.clear(); if (gone) listed.erase(gone); FindJobs();
        g_spawns.clear(); pushed.clear();
        WorldCompleteJob(nullptr);
        const bool queued = !g_spawns.empty();
        g_spawns.clear();
        return pushed + (queued ? " queued" : "");
    };
    Check(asked(nullptr) == "1 queued", "world.complete_job says true when the list has the claim record");
    for (const char* row : { "task_claim.size", "task_claim.done" })
        Check(asked(row) == "0", (std::string("a list without ") + row + ": world.complete_job says false").c_str());
    g_claimFn = 0; g_sf.tick = 0; g_ib = before;
    Log = Quiet; offRows.clear(); listed.clear(); g_doneRecs = 0;
}
// a row that a part can live without still says so: one "off" line that names it
static void Missing() {
    using namespace luau;
    const std::map<std::string, std::uint32_t> rows = {
        { "site.tasks", 0x100 }, { "task.size", 0x168 }, { "task.name", 8 }, { "task.sheet", 0x28 }, { "task.material", 0x70 },
        { "task.x", 0xC8 }, { "task.z", 0xCC }, { "task.width", 0xD4 }, { "task.length", 0xD8 }, { "task.yaw", 0xDC },
        { "task_state.size", 0xA0 }, { "task_done.size", 0x14 }, { "site.machines.count", 0x1A8 }, { "site.progress", 0xAE8 },
        { "task_state.progress", 4 }, { "task_done.done", 4 }, { "task_done.claim_clears", 8 },
        { "task_claim.size", 12 }, { "task_claim.done", 4 },
        { "progress.figures", 0x1E0 }, { "progress.done_ticks", 0x128 }, { "site.hosted", 0x40 }, { "site.seat_gen", 0x44 },
        { "site.gens", 0x48 }, { "machine.spawn_beside", 0x500 }, { "lua.callbacks", 0x400 } };
    const char* const names[] = { "progress.figures", "progress.done_ticks", "site.gens", "lua.callbacks", "machine.spawn_beside",
        "task_state.progress", "task_done.done", "task_done.claim_clears", "task_claim.size", "task_claim.done" };
    Log = Keep;
    listed = rows; offRows.clear(); lines.clear(); FindSession(); ReadNumbers();
    for (const char* name : names)
        Check(LinesWith(name, "") == 0, (std::string("a list with ") + name + ": no line about it").c_str());
    for (const char* name : names) {
        listed = rows; listed.erase(name); lines.clear(); FindSession(); ReadNumbers();
        Check(LinesWith(name, ": off, ") == 1 && LinesWith(name, "") == 1, (std::string("a list without ") + name + ": one off line").c_str());
    }
    Log = Quiet; listed.clear(); g_doneRecs = 0;
}
// the game's "running" first calls a function that already hands back the script's interface
static void Context() {
    using namespace luau;
    static std::uint8_t image[0x1000];
    g_ib = image; g_textLo = 0x100; g_textHi = 0x800; g_rdLo = 0x800; g_rdHi = 0x1000;
    strcpy((char*)image + 0x800, "lever"); strcpy((char*)image + 0x810, "pressed"); strcpy((char*)image + 0x820, "running");
    const std::uint64_t b = (std::uint64_t)image;
    const std::uint64_t reg[] = { b + 0x800, b + 0x100, b + 0x810, b + 0x100, b + 0x820, b + 0x200, 0, 0 };
    memcpy(image + 0x900, reg, sizeof reg);
    static const std::uint8_t running[] = { 0xE8, 0xFB, 0x00, 0x00, 0x00, 0xFF, 0x50, 0x10 };   // call +0x300; call [rax+0x10]
    memcpy(image + 0x200, running, sizeof running);
    listed = { { "lua.callbacks", 0x400 } };
    ReadNumbers();
    FindInfo();
    Check(g_cbFn == 0x400 && g_info[0].slot == 0x10, "the script's context comes from lua.callbacks");
}
// a cell's height is its bottom plus its four layers
static std::uint8_t cell[32];
static std::uint8_t* GetCell(std::uintptr_t, std::uint32_t) { return cell; }
static void SetCell(std::uintptr_t, std::uint32_t, const void* c) { memcpy(cell, c, 32); }
static void Ground() {
    using namespace luau;
    static std::uint8_t site[0x100];
    const std::uint32_t four = 4; const float one = 1; 
    memcpy(site, &four, 4); memcpy(site + 4, &four, 4); memcpy(site + 8, &one, 4);
    g_ib = (std::uint8_t*)GetModuleHandleW(nullptr);
    g_getCell = (std::uint32_t)((std::uint8_t*)&GetCell - g_ib);
    g_setCell = (std::uint32_t)((std::uint8_t*)&SetCell - g_ib);
    g_gridOff = 0x40; g_gf = { 0, 4, 8, 12, 16, 0x0C, 0x10 };
    g_site = (std::uintptr_t)site;
    const float start[5] = { 10, 1, 1, 0, 0 };             // bottom 10, two layers: the ground stands at 12
    auto reset = [&] { memcpy(cell, &start[0], 4); memcpy(cell + 0x10, &start[1], 16); };
    auto height = [] { float th[4]; memcpy(th, cell + 0x10, 16); return th[0] + th[1] + th[2] + th[3]; };
    reset(); const double a = EditNow(1.5, 1.5, 0.4, 11, Shape::Flatten, -1);
    Check(std::fabs(a + 1) < 1e-4 && std::fabs(height() - 1) < 1e-4, "flatten to a ground height takes the bottom into account");
    reset(); const double d = EditNow(1.5, 1.5, 0.4, 100, Shape::Dig, -1);
    Check(std::fabs(d + 2) < 1e-4 && height() == 0, "dig stops at the cell's bottom");
}

// the water over a cell, with both forms of the game's queue of changes: a made-up writer that queues as the game does
static float depths[16], values[16];
static std::uint32_t keys[16], queued = 0;                 // Map: cell keys[i] gets values[i]
struct Node { Node* next; std::uint32_t cell; float depth; };
static Node nodes[16], *buckets[1], head;                  // Hash: one bucket; it holds the node before its first
static std::uint8_t* waterGround = nullptr;
static std::uint32_t FindCell(std::uintptr_t, std::uint32_t c) { for (std::uint32_t i = 0; i < queued; i++) if (keys[i] == c) return i; return 0xFFFFFFFFu; }
static void SetWater(std::uintptr_t g, std::uint32_t c, float d) {
    if (g != (std::uintptr_t)waterGround) { Check(false, "the writer gets the ground"); return; }
    std::uint32_t i = FindCell(0, c);
    if (i == 0xFFFFFFFFu) i = queued++;
    keys[i] = c; values[i] = d;
    for (std::uint32_t k = 0; k < queued; k++) nodes[k] = { k + 1 < queued ? &nodes[k + 1] : nullptr, keys[k], values[k] };
    head.next = nodes; buckets[0] = &head;
    if (luau::g_waterKind == luau::WaterKind::Map) memcpy((void*)(g + luau::g_wf.changes), &queued, 4);
    else { const std::uint64_t n = queued; memcpy((void*)(g + luau::g_wf.changes), &n, 8); }
}
static void Water() {
    using namespace luau;
    static std::uint8_t site[0x400];
    const std::uint32_t four = 4; const float two = 2;
    waterGround = site + 0x40;
    g_ib = (std::uint8_t*)GetModuleHandleW(nullptr);
    auto rva = [](auto* f) { return (std::uint32_t)((std::uint8_t*)f - g_ib); };
    const std::map<std::string, std::uint32_t> ground = {
        { "ground.read_cell", rva(&GetCell) }, { "ground.set_cell", rva(&SetCell) }, { "world.ground", 0x40 }, { "site.columns", 0 },
        { "site.rows", 4 }, { "site.cell", 8 }, { "site.origin_x", 12 }, { "site.origin_z", 16 }, { "cell.materials", 12 }, { "cell.layers", 16 },
        { "ground.set_water", rva(&SetWater) }, { "water.depths", 0x100 } };
    for (const bool map : { false, true }) {
        const char* form = map ? "map" : "hash";
        auto say = [&](const char* what) { static char s[160]; snprintf(s, sizeof s, "water (%s): %s", form, what); return s; };
        auto start = [&](const char* gone) {
            listed = ground; offRows.clear(); lines.clear(); Log = Keep;
            if (map) for (auto& r : { std::pair{ "water.map", 0x110u }, { "water.map_count", 0x118u }, { "water.values", 0x130u }, { "water.find", rva(&FindCell) } }) listed[r.first] = r.second;
            else for (auto& r : { std::pair{ "water.changes", 0x110u }, { "water.buckets", 0x118u }, { "water.bucket_count", 0x120u } }) listed[r.first] = r.second;
            if (gone) listed.erase(gone);
            FindTerrainEdit(); FindWater();
            memset(site, 0, sizeof site); queued = 0; std::fill(std::begin(depths), std::end(depths), 0.0f); depths[5] = 1.5f;
            memcpy(site, &four, 4); memcpy(site + 4, &four, 4); memcpy(site + 8, &two, 4);
            const void* d = depths; memcpy(waterGround + 0x100, &d, 8);
            const void* v = map ? (const void*)values : (const void*)buckets; memcpy(waterGround + (map ? 0x130 : 0x118), &v, 8);
            const std::uint64_t one = 1; if (!map) memcpy(waterGround + 0x120, &one, 8);
            g_site = (std::uintptr_t)site; g_ss = {}; g_ss.online = 0x300;
        };
        double d = -1;
        start(nullptr);
        Check(lines.empty() && WaterAt(3, 3, &d) && d == 1.5 && WaterAt(1, 1, &d) && d == 0 && !WaterAt(9, 3, &d), say("the depth of a cell, and none beside the ground"));
        const double added = EditNow(3, 3, 0.5, 0.25, Shape::WaterAdd, -1);
        Check(std::fabs(added - 1) < 1e-4 && queued == 1 && keys[0] == 5 && WaterAt(3, 3, &d) && std::fabs(d - 1.75) < 1e-5, say("adding 0.25 m over 4 m2, seen before the game applies it"));
        EditNow(3, 3, 0.5, 0.25, Shape::WaterAdd, -1);
        Check(queued == 1 && WaterAt(3, 3, &d) && std::fabs(d - 2) < 1e-5, say("two calls on one cell add up"));
        const double taken = EditNow(3, 3, 0.5, 50, Shape::WaterRemove, -1);
        Check(std::fabs(taken + 8) < 1e-4 && WaterAt(3, 3, &d) && d == 0, say("taking stops at the ground"));
        site[0x300] = 1;
        Check(EditNow(3, 3, 0.5, 1, Shape::WaterAdd, -1) == 0 && queued == 1, say("nothing is changed in a session"));
        start("water.depths");
        Check(!WaterAt(3, 3, &d) && EditNow(3, 3, 0.5, 1, Shape::WaterAdd, -1) == 0 && LinesWith("terrain.water", "water.depths") == 1, say("a list without one of its rows: off, with one line"));
        for (const char* id : { "a6b08be93651", "6b14b4017d86", "8bc760ee0dcf", "" }) {
            MLApi api{}; api.version = 3; api.game_id = id; g_api = &api;
            start(nullptr);
            const bool on = *id == '8' || !*id;
            Check(WaterAt(3, 3, &d) == on && (EditNow(3, 3, 0.5, 0.25, Shape::WaterAdd, -1) > 0) == on && queued == (on ? 1u : 0u) &&
                  LinesWith("terrain.water", "as in veilednet") == (on ? 0 : 1), say("off on the two old builds where veilednet leaves it off, on elsewhere"));
            g_api = nullptr;
        }
        // a grid that does not start at cell 0: here x 4 is cell (1, 1)'s neighbour to the right of -4..4
        auto origin = [&](std::int32_t ox, std::int32_t oz) { memcpy(site + 12, &ox, 4); memcpy(site + 16, &oz, 4); };
        start(nullptr); origin(-2, 3);
        Check(WaterAt(-1, 9, &d) && d == 1.5 && !WaterAt(3, 3, &d) && std::fabs(EditNow(-1, 9, 0.5, 0.25, Shape::WaterAdd, -1) - 1) < 1e-4 &&
              queued == 1 && keys[0] == 5, say("a grid with its own origin: the depth and the write of the right cell"));
        // a brush whose centre is beside the grid still wets the cells it reaches, on both sides; one that reaches none does not
        start(nullptr);
        Check(std::fabs(EditNow(-0.5, 3, 2, 0.25, Shape::WaterAdd, -1) - 1) < 1e-4 && queued == 1 && keys[0] == 4 &&
              std::fabs(EditNow(8.5, 3, 2, 0.25, Shape::WaterAdd, -1) - 1) < 1e-4 && queued == 2 && keys[1] == 7 &&
              EditNow(-4, 3, 2, 0.25, Shape::WaterAdd, -1) == 0 && EditNow(12, 3, 2, 0.25, Shape::WaterAdd, -1) == 0 && queued == 2,
              say("a brush centred beside the grid wets what it reaches"));
        // points whose cell number does not fit an int
        start(nullptr);
        Check(!WaterAt(1e300, 3, &d) && !WaterAt(3, -1e300, &d) && !WaterAt(8589934595.0, 3, &d) &&
              EditNow(1e300, 3, 12, 1, Shape::WaterAdd, -1) == 0 && EditNow(3, -1e300, 12, 1, Shape::WaterAdd, -1) == 0 && queued == 0,
              say("a point far beyond an int: no depth and no write"));
        // a made-up origin at the int's end: converted to int first, such a point becomes INT_MIN and so lands on cell 0
        start(nullptr); origin(INT32_MIN, INT32_MIN);
        Check(!WaterAt(1e300, 1e300, &d), say("the cell is checked before it is narrowed to an int"));
        // the volume is what the writer was really given minus what was there
        auto sent = [&](float before) { return ((double)values[0] - (double)before) * 4; };
        start(nullptr);
        double v = EditNow(1, 1, 0.5, 0.000001, Shape::WaterAdd, -1);
        Check(queued == 1 && values[0] == 0.000001f && v == sent(0), say("a millionth of a metre on a dry cell is written and counted"));
        start(nullptr); depths[5] = 50;
        v = EditNow(3, 3, 0.5, 0.00002, Shape::WaterAdd, -1);
        Check(queued == 1 && values[0] > 50 && std::fabs(v - sent(50)) < 1e-12, say("the volume of the rounded depth, not of the asked one"));
        start(nullptr); depths[5] = 50;
        Check(EditNow(3, 3, 0.5, 0.000001, Shape::WaterAdd, -1) == 0 && queued == 0, say("less than the depth can hold: nothing written, nothing counted"));
        start("ground.set_cell");
        Check(!WaterAt(3, 3, &d) && LinesWith("terrain.water", "") == 0, say("a list without the ground: off, and the ground's line says it"));
    }
    Log = Quiet; g_site = 0;
}

int main(int argc, char** argv) {
    luau::Log = Quiet;
    if (argc > 1) { Dump(argv[1]); return 0; }
    Tasks();
    Listed();
    Missing();
    Context();
    Ground();
    Water();
    return fails ? 1 : 0;
}
