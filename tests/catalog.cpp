// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// Exercise the real F10 catalog reader with a game-independent station.
#include "../src/kit_catalog.h"
#include <cstdio>
#include <cassert>

struct Entry {
    const char *name, *display, *lower;
    uint64_t type;
};
static_assert(sizeof(Entry) == 0x20);
static Entry first[] = {{"dozer","Dozer",nullptr,0x100},{"truck","Truck",nullptr,0x100}};
static Entry second[] = {{"dozer","Dozer",nullptr,0x100},{"loader","Loader",nullptr,0x100}};
static Entry* rows = first;
static kit::bring::RowShape shape = {0x20, 8, 0x18, 0x19};
kit::bring::RowShape kit::bring::Shape() { return shape; }

uint32_t kit::bring::Catalog(const uint8_t** data, uint32_t* stock) {
    *stock = 1;
    *data = reinterpret_cast<const uint8_t*>(rows);
    return rows ? 2 : 0;
}
const kit::SpawnerReplacement* kit::FindSpawnerReplacement(const char*) { return nullptr; }

int main() {
    kit::spawner::StationCatalog catalog;
    const auto& items = catalog.items;
    auto log = [](const char*, ...) {};
    catalog.Refresh(1, log);
    assert(items.size() == 2 && items[1].cls == "truck" && items[0].mod.empty());
    rows = second;
    catalog.Refresh(1, log);
    assert(items[1].cls == "loader" && !items[1].mod.empty());
    char name[] = "bucket";
    rows[1] = {name, "Bucket", nullptr, 0x101};
    catalog.Refresh(1, log);
    assert(items[1].cls == "bucket");
    strcpy_s(name, "forks");
    catalog.Refresh(1, log, true);
    assert(items[1].cls == "forks");
    strcpy_s(name, "plow");
    catalog.Refresh(2, log);
    assert(items[1].cls == "plow");
    rows = nullptr;
    catalog.Refresh(2, log);
    assert(items.empty());
    // a later game's rows: bigger, the shown name and the two kind bytes elsewhere
    alignas(8) static uint8_t moved[2][0x30];
    auto put = [&](int i, const char* key, const char* shown, uint8_t kind, uint8_t sold) {
        memcpy(moved[i], &key, 8);
        memcpy(moved[i] + 0x10, &shown, 8);
        moved[i][0x28] = kind;
        moved[i][0x2A] = sold;
    };
    put(0, "dozer", "Dozer", 0, 1);
    put(1, "lowboy", "Lowboy", 2, 1);
    shape = {0x30, 0x10, 0x28, 0x2A};
    rows = reinterpret_cast<Entry*>(moved);
    catalog.Refresh(3, log);
    assert(items.size() == 2 && !strcmp(items[1].name, "lowboy") && !strcmp(items[1].display, "Lowboy") && items[1].type == 0x102);
    puts("PASS F10 same-size catalog reload, in-place update, site switch and empty catalog");
}
