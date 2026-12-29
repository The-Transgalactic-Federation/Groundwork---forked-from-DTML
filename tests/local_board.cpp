// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
#include "../src/kit_bring.cpp"
#include "old_builds.h"
#include <cassert>
#include <cstdarg>
#include <map>
#include <set>

namespace cfg {bool ModderMode(){return false;}}
namespace ml {int PosSlot(){return kbr::Staging4(kbr::B) ? 31 : 30;}}
namespace gw {int Ours(unsigned long){return EXCEPTION_EXECUTE_HANDLER;}} // no mod is being called here
namespace net {
int Simulator(uintptr_t,uint64_t){return 0;}
bool SimulatedHere(uintptr_t,uint64_t){return true;}
uint32_t SpawnBesideRva(){return 1;}
bool online=false;
bool Online(uintptr_t){return online;}
bool IsHost(uintptr_t){return true;}
}
using namespace kbr;
// Stands in for the list of the game's build and for the game's number. `has` are the list's rows; with `every`, a name
// that is not in `has` and not in `gone` is there too, with a harmless number.
namespace {
std::map<std::string,std::uint32_t> has;
std::set<std::string> gone, offRows;   // `gone`: the list has no such name; `offRows`: it says off
bool every = false;
std::string number, gameId;
}
namespace mods {const std::string& GameNumber(){return number;} const std::string& GameId(){return gameId;}}
extern "C" int DtPlace1(const char* name, std::uint32_t kind, std::uint32_t* value) noexcept {
    if (kind || gone.count(name)) return -1;
    if (offRows.count(name)) return 0;
    if (auto it = has.find(name); it != has.end()) { *value = it->second; return 1; }
    if (!every) return -1;
    *value = 0x100;
    return 1;
}
namespace {
struct Row { const char *key,*display,*lower; uint64_t type; };
Row rows[]={{"truck",nullptr,nullptr,0x100},{"keemm4_379_tractor",nullptr,nullptr,0x100},
            {"mod_lowboy",nullptr,nullptr,0x100},{"mod_flatbed",nullptr,nullptr,0x102}};
std::set<std::string> board;
uintptr_t lookup(uintptr_t s,const char* key,uint64_t n){
    return board.count(std::string(key,n))?s+64:s+8;
}
void insert(uintptr_t,const GStr* key){
    assert(board.insert(std::string(key->p,key->n)).second);
}
void* catalog(void* out){
    auto& span=*static_cast<uintptr_t(*)[2]>(out);
    span[0]=uintptr_t(rows);span[1]=4;return out;
}
}
void OnFootOff(){FootMode=[](uintptr_t){return false;};}
// Native plugins can ask for PlayerPos even when the spawner, Luau and developer tools are off. The figure's own position
// is read where the list says, on every build (0x10E0, 0x1120, 0x1140 in the lists of today).
void PositionWithoutSpawner(){
    alignas(8) static uint8_t figure[0x1400];
    double standing[3]={100,30,200};
    double xyz[3]{};
    B=&g_list; g_list=Build{};
    has.clear(); every=false;
    assert(!kit::bring::InitPosition()); // a list without the row: no position
    for (std::uint32_t at : {0x10E0u, 0x1120u, 0x1140u, 0x1238u}) {
        memset(figure,0,sizeof figure);
        memcpy(figure+at,standing,sizeof standing);
        has={{"figure.pos",at}};
        g_list=Build{};
        assert(kit::bring::InitPosition());
        assert(kit::bring::FigureCentre(uintptr_t(figure),xyz));
        assert(!memcmp(xyz,standing,sizeof xyz));
    }
    has.clear();
    g_list=Build{};
    puts("PASS on-foot SDK position without the spawner, read where the list says");
}

// Every number of this build that the spawner reads out of the list, moved away from where any build has it.
const std::map<std::string,std::uint32_t> kMoved={
    {"site.machines",0x100},{"site.walkers",0x200},{"site.control",0x300},{"site.seat",0x304},{"site.seat_gen",0x308},
    {"site.first_walker",0x400},{"site.tick",0x408},{"site.reach",0x40C},{"site.state",0x440},{"site.machine_owners",0x460},
    {"site.order_busy",0x480},{"site.owned",0x500},{"site.hosted",0x580},{"player.heading",0x600},
    {"figure.pos",0x1230},{"walkers.cur",0x18},{"walkers.finish",0x40},
    {"build_order.kind",0x10},{"build_order.name",0x50},{"build_order.x",0x78},{"build_order.z",0x7C},{"build_order.origin",0x90},
    {"order_request.tool",0x28},{"order_request.flags",0x60},{"order_request.machine",0x6C},
    {"catalog.row_size",0x30},{"catalog.shown",0x10},{"catalog.kind",0x28},{"catalog.sold",0x2A},{"machine.name",0x28}};
static std::string said;
void Say(const char* f,...){
    char line[512];va_list a;va_start(a,f);vsnprintf(line,sizeof line,f,a);va_end(a);
    said+=line;said+='\n';
}
const Build& FromMovedList(){
    has=kMoved; every=true; said.clear();
    number="0.2.0";gameId="d92831bb5c11";   // what the game says of itself: the same text on every version, its id
    FromList(Say);
    B=&g_list;
    return g_list;
}
void NumbersFromList(){
    alignas(32) static uint8_t site_[0x1000],figure[0x2000],walkerDeque[0x80],request[0x200],catalogRows[4*0x30];
    const uintptr_t site=uintptr_t(site_);
    gone.clear(); FromMovedList();
    assert(said.empty());

    // on foot: the walkers' deque and the figure's own position
    uintptr_t slot=uintptr_t(figure);
    const uint64_t machines[3]={uintptr_t(&slot),1,1};
    memcpy(site_+0x100,machines,sizeof machines);
    uintptr_t deque=uintptr_t(walkerDeque),first=uintptr_t(figure),last=first+8;
    memcpy(site_+0x200,&deque,8);memcpy(walkerDeque+0x18,&first,8);memcpy(walkerDeque+0x40,&last,8);
    int32_t two=2,minus=-1;memcpy(site_+0x300,&two,4);memcpy(site_+0x304,&minus,4);memcpy(site_+0x308,&minus,4);
    double standing[3]={100,30,200};memcpy(figure+0x1230,standing,sizeof standing);
    GStr name{"walker",6};memcpy(figure+0x28,&name,sizeof name);
    FootMode=nullptr;g_ok=true;
    double x=0,z=0;uintptr_t driven=1;
    assert(kit::bring::Where(site,x,z,driven) && x==100 && z==200 && !driven);
    g_ok=false;

    // the station's order: the second string, the flags and "no certain machine", also where there is no online game
    for (bool hosted : {true,false}) {
        gone.clear(); if (!hosted) gone={"site.hosted"};
        FromMovedList();
        static int orders;orders=0;
        GameOrder=[](uintptr_t,void* r){
            memcpy(request,r,0x100);++orders;
            const uint8_t* q=static_cast<const uint8_t*>(r);
            assert(*(const uint8_t* const*)(q+0x28)==q+0x28+16);
        };
        memset(request,0xAA,sizeof request);
        assert(kit::bring::Order(site,"truck",0x10001) && orders==1);
        assert(*(uint64_t*)(request+0x30)==0 && *(uint32_t*)(request+0x60)==0x10001 && *(int32_t*)(request+0x6C)==-1);
        assert(*(uint64_t*)(request+8)==5 && !memcmp(*(const char**)request,"truck",5));
    }
    gone.clear(); FromMovedList();

    // a new one of a row: class, name, place and origin of the request
    static uintptr_t seenAt;static uint8_t seen[0x200];
    Spawn=[](void* result,uintptr_t,void* r)->void*{seenAt=uintptr_t(r);memcpy(seen,r,sizeof seen);return result;};
    Ref ref;ref.x=10;ref.z=20;ref.yaw=0;
    // the game's string release (the list's string.destroy, 0x100 here) gets the two strings it was handed
    static uintptr_t released[2];static int releases;releases=0;
    void (*release)(uintptr_t)=[](uintptr_t at){released[releases++&1]=at;};
    g_ib=reinterpret_cast<uint8_t*>(uintptr_t(release)-0x100);
    char made[64]="",out[128]="";
    assert(SpawnBeside(site,"truck","truck",ref,true,made,sizeof made,out,sizeof out,false)==-1);
    assert(*(uintptr_t*)(seen+0x10)==seenAt+0x10+16 && *(uint64_t*)(seen+0x18)==5 && !memcmp(seen+0x20,"truck",6));
    assert(*(uintptr_t*)(seen+0x50)==seenAt+0x50+16 && *(uint64_t*)(seen+0x58)==5 && !memcmp(seen+0x60,"truck",6));
    assert(releases==2 && released[0]==seenAt+0x50 && released[1]==seenAt+0x10);
    assert(*(float*)(seen+0x78)==16 && *(float*)(seen+0x7C)==20 && seen[0x90]==2);

    // the station's catalog: rows of the list's size, the shown name and the two kind bytes where the list says
    auto row=[&](int i,const char* key,const char* shown,uint8_t kind,uint8_t sold){
        uint8_t* r=catalogRows+i*0x30;
        memcpy(r,&key,8);memcpy(r+0x10,&shown,8);r[0x28]=kind;r[0x2A]=sold;
    };
    row(0,"bike","Dirt bike",0,1);row(1,"truck","Dump truck",0,1);row(2,"mod_flatbed","Flatbed",2,1);row(3,"mod_box","Box",1,0);
    CatalogGame=[](void* o)->void*{
        auto& span=*static_cast<uintptr_t(*)[2]>(o);span[0]=uintptr_t(catalogRows);span[1]=4;return o;
    };
    g_catStock=2;
    assert(DisplayOf("truck")=="Dump truck" && DisplayOf("mod_flatbed")=="Flatbed");
    Fee=[](uintptr_t,const GStr* id){return id->n==5 ? 200. : 0.;};
    Vehicles=[](uintptr_t){return 1;};
    int count=0,max=0;double fee=0;
    assert(LimitBody(site,&count,&max,&fee) && fee==200);
    assert(!strcmp(LocalModRow(site,"delivered_mod_flatbed"),"mod_flatbed") && !LocalModRow(site,"mod_box"));
    const auto shape=kit::bring::Shape();
    assert(shape.size==0x30 && shape.shown==0x10 && shape.kind==0x28 && shape.sold==0x2A);
    // the stock rows' size is in the game's code, in bytes: how many rows that is follows from the row's size
    static uint8_t image[0x4000];
    {uint32_t bytes=3*0x30;memcpy(image+0x200+2,&bytes,4);}
    {Build b=g_list;b.catalog=0x180;b.catStockAt=0x200;InitWith(image,nullptr,Say,b);assert(g_catStock==3);}
    CatalogGame=nullptr;GameOrder=nullptr;Spawn=nullptr;g_ib=nullptr;g_ok=false;B=&g_list;
    puts("PASS the spawner's figure, walkers, build order, station order and catalog numbers come from the list");

    // one row taken out, or one that no request has room for: that part off, one line that names it
    auto lines=[]{return std::count(said.begin(),said.end(),'\n');};
    auto without=[&](const char* name){
        gone={name}; const Build& b=FromMovedList();
        assert(lines()==1 && said.find(name)!=std::string::npos);
        return b;
    };
    for (const char* n : {"figure.pos","walkers.cur","walkers.finish","build_order.kind","build_order.name","build_order.x",
                          "build_order.z","build_order.origin"})
        assert(!without(n).spawn);
    for (const char* n : {"order_request.tool","order_request.flags","order_request.machine"}) {
        const Build& b=without(n);assert(b.spawn && !b.gameOrder && b.catalog);
    }
    for (const char* n : {"catalog.row_size","catalog.shown","catalog.kind","catalog.sold"}) {
        const Build& b=without(n);assert(b.spawn && b.gameOrder && !b.catalog);
    }
    gone.clear();
    auto with=[&](const char* name,std::uint32_t value){
        has=kMoved;has[name]=value;every=true;said.clear();FromList(Say);B=&g_list;
        assert(lines()==1 && said.find(name)!=std::string::npos);
        return g_list;
    };
    assert(!with("build_order.name",0x1F1).spawn && !with("build_order.x",0x1FD).spawn && !with("build_order.origin",0x200).spawn);
    assert(!with("order_request.tool",0x1F0).gameOrder && !with("order_request.machine",0x1FD).gameOrder);
    assert(!with("catalog.row_size",0).catalog && !with("catalog.sold",0x30).catalog && !with("catalog.shown",0x29).catalog);
    has.clear();every=false;number.clear();g_list=Build{};B=&g_list;
    puts("PASS a row taken out or out of bounds switches off its part with one line");
}
// The game's own text is "0.2.0" on every version we keep, so whether it limits vehicles follows from its id: only the two
// games older than the limit go without the limit and the delivery prices; a version nobody has seen has them.
void SeveralOnEveryVersion(){
    gone.clear();
    for (const char* id : {"8bc760ee0dcf","c0b48cb517ec","778e4f870e24","b9b1e6c63227","d92831bb5c11","abc123def456",""}) {
        FromMovedList();gameId=id;FromList(Say);
        assert(g_list.several && g_list.max==0x101 && g_list.charge==0x100 && g_list.fee==0x100);
    }
    for (const char* id : {"a6b08be93651","6b14b4017d86"}) {
        FromMovedList();gameId=id;FromList(Say);
        assert(!g_list.several && !g_list.max && g_list.rowof==0x100);
    }
    // never free copies past the game's limit: without one of its rows the spawner stays off
    static uint8_t image[0x4000];
    auto light=[&](const char* id,std::set<std::string> without){
        has=kMoved;every=true;gone=without;number="0.2.0";gameId=id;said.clear();
        return kit::bring::InitLight(image,id,Say);
    };
    assert(light("d92831bb5c11",{}) && kit::bring::Several());
    for (const char* n : {"deliver.charge","deliver.last","deliver.refusal","fee.delivery","machine.build",
                          "machine.set_owner","machine.send_back_one","vehicles.count"}) {
        assert(!light("d92831bb5c11",{n}) && !kit::bring::Several());
        assert(said.find(n)!=std::string::npos && said.find("NO, the spawner stays off")!=std::string::npos);
    }
    assert(light("6b14b4017d86",{"fee.delivery"}) && !kit::bring::Several());
    puts("PASS the limit and the delivery prices on every version that has them, never free copies");
}
// Where a machine keeps its name: the list's row, and no place of its own: a list without the row, or with one that says
// off, switches the spawner off with one line.
void MachineName(){
    alignas(8) static uint8_t machine[0x60];
    GStr first{"Truck",5},moved{"Loader",6};
    memcpy(machine+8,&first,sizeof first);memcpy(machine+0x30,&moved,sizeof moved);
    char out[32]="";
    gone={"machine.name"};FromMovedList();
    assert(!g_list.spawn && std::count(said.begin(),said.end(),'\n')==1 && said.find("machine.name")!=std::string::npos);
    gone.clear();has=kMoved;has["machine.name"]=0x30;every=true;said.clear();FromList(Say);
    assert(g_list.spawn && said.empty() && Name(uintptr_t(machine))=="Loader" && SafeName(uintptr_t(machine),out,sizeof out) && !strcmp(out,"Loader"));
    offRows={"machine.name"};FromMovedList();
    assert(!g_list.spawn && std::count(said.begin(),said.end(),'\n')==1 && said.find("machine.name")!=std::string::npos);
    offRows.clear();
}
// The site's lists are {begin, end} (site.machines.end) or, later, {begin, count} (site.machines.count). A list with
// neither row says nothing about the form: nothing may read the machines then.
void ListForm(){
    auto read=[&](std::set<std::string> without){
        gone=without;FromMovedList();return g_list;
    };
    Build b=read({"site.machines.end"});assert(b.spawn && b.counted && said.empty());
    b=read({"site.machines.count"});assert(b.spawn && !b.counted && said.empty());
    b=read({"site.machines.count","site.machines.end"});
    assert(!b.spawn && std::count(said.begin(),said.end(),'\n')==1 && said.find("site.machines.count")!=std::string::npos);
    gone.clear();has.clear();every=false;number.clear();g_list=Build{};B=&g_list;g_ok=false;
    puts("PASS a list with neither form of the machine list switches the spawner off with one line");
}
// world.move on a site where a machine was removed: its slot stays in the list, empty.
void MoveAfterRemove(){
    alignas(32) static uint8_t scene[0x20000],first[0x2000],second[0x2000];
    const uintptr_t site=uintptr_t(scene);
    auto name=[](uint8_t* m,const char* key){GStr g{key,strlen(key)};memcpy(m+8,&g,sizeof g);};
    name(first,"truck");name(second,"delivered_crane");
    static int moves;
    moves=0;g_ok=true;
    Put=[](uintptr_t,uint64_t i,uint64_t,const float* p,int){
        assert(i==2 && p[0]==10 && p[1]==20);++moves;return true;
    };
    g_nameAt=8;                                            // where those programs' machines keep it
    for (auto build : {&k2d4d, &k8bc7, &kC0b4, &k778e, &kB9b1, &kD928}) {
        B=build;
        uintptr_t slots[3]={uintptr_t(first),0,uintptr_t(second)};
        const uint64_t list[3]={uintptr_t(slots),B->counted?3:uintptr_t(slots+3),B->counted?3:uintptr_t(slots+3)};
        memcpy(scene+B->mach,list,sizeof list);
        moves=0;
        assert(kit::bring::MoveTo(site,"delivered_crane",10,20,0)==1 && moves==1);
        assert(kit::bring::MoveTo(site,"gone",10,20,0)==0 && moves==1);
        memset(scene,0,sizeof scene);
    }
    g_ok=false;Put=nullptr;
    puts("PASS a script moves a machine after another one was removed");
}
// The three ways the game's main loop calls what comes after the HUD, out of the builds' code, and one that is none.
void SiteRegister(){
    const uint8_t beside[]={0,0,0,0,0, 0x4c,0x89,0xfa, 0x4c,0x89,0xf1};                 // r15, then rcx from r14
    const uint8_t lea[]={0x48,0x89,0xfa, 0x48,0x8d,0x8c,0x24,0x90,0x32,0,0};            // rdi, then lea rcx
    const uint8_t load[]={0x48,0x8b,0x8c,0x24,0xb0,0,0,0, 0x4c,0x89,0xf2};              // rcx loaded, then r14
    const uint8_t none[11]={};
    assert(numbers::SiteReg(beside+11)==0 && numbers::SiteReg(lea+11)==1);
    assert(numbers::SiteReg(load+11)==3);
    assert(numbers::SiteReg(none+11)==-1);
    puts("PASS where the main loop keeps the site, read from its call");
}
// The list inside the record that machine.footprint fills is freed where footprint.list says, and the "why" test verb
// reads the seats' numbers where site.gens says.
void FootprintListAndWhy(){
    alignas(32) static uint8_t site_[0x1000],one[0x100],two[0x100];
    static uint8_t owned[0x30];                                  // what the game allocated for the list
    static std::vector<std::pair<void*,uint64_t>> freed;
    const uintptr_t site=uintptr_t(site_);
    gone.clear();has=kMoved;has["footprint.list"]=0x48;has["site.gens"]=0x700;every=true;said.clear();
    number="0.2.0";gameId="d92831bb5c11";
    FromList(Say);B=&g_list;
    g_list.rowof=g_list.mineOk=g_list.notOther=0;                // the game's own checks are not stood in for
    static uintptr_t slots[2];slots[0]=uintptr_t(one);slots[1]=uintptr_t(two);
    const uint64_t machines[3]={uintptr_t(slots),2,2};
    memcpy(site_+0x100,machines,sizeof machines);
    static uint8_t* list[3];list[0]=owned;list[1]=owned+0x10;list[2]=owned+sizeof owned;
    Foot=[](uintptr_t,uint64_t,uint64_t,void* record){memcpy(static_cast<uint8_t*>(record)+0x48,list,sizeof list);return true;};
    Free=[](void* p,uint64_t n){freed.push_back({p,n});};
    {Footprint f;assert(GetFoot(site,0,f) && freed.empty());}
    assert(freed.size()==1 && freed[0].first==owned && freed[0].second==sizeof owned);
    list[0]=list[1]=list[2]=nullptr;freed.clear();
    {Footprint f;assert(GetFoot(site,1,f));}
    assert(freed.empty());                                       // an empty list has nothing to free

    static int seats[2]={7,9};
    int* at=seats;memcpy(site_+0x700,&at,sizeof at);
    const GStr a{"Truck",5},b{"Loader",6};
    memcpy(one+0x28,&a,sizeof a);memcpy(two+0x28,&b,sizeof b);
    Log=Say;said.clear();
    RunCmd(site,"why");
    assert(said.find("Truck")<said.find("seat 7") && said.find("seat 7")<said.find("Loader") &&
           said.find("Loader")<said.find("seat 9"));
    gone.clear();has.clear();every=false;number.clear();g_list=Build{};B=&g_list;
    puts("PASS the footprint's list freed where the list says, the why verb's seats read where site.gens says");
}
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);                 // a crash must not swallow the lines before it
    SiteRegister();
    PositionWithoutSpawner();
    MoveAfterRemove();
    alignas(32) static uint8_t scene[0x20000],machine[0x2000];
    uintptr_t site=uintptr_t(scene),m=uintptr_t(machine);
    uint8_t state[1]={2},owner[1]={1};
    B=&k2d4d;SetFind=lookup;CatalogGame=catalog;g_catStock=1;
    FindMine=[](uintptr_t,int,const GStr*){return 0;};
    InsertLocal=insert;
    auto init=[&](unsigned off,auto ptr){
        memcpy(scene+off,&ptr,8);ptr++;memcpy(scene+off+8,&ptr,8);
    };
    init(B->mach,&m);init(B->state,state);init(B->owner,owner);
    auto name=[&](const char* key){GStr g{key,strlen(key)};memcpy(machine+8,&g,sizeof(g));};
    name("delivered_keemm4_379_tractor_2");
    assert(Claim(site,0));assert(Claim(site,0));
    assert(board.count("keemm4_379_tractor"));
    name("mod_lowboy");owner[0]=2;
    assert(!Claim(site,0) && owner[0]==2 && FindOwned(site,"mod_lowboy")==UINT64_MAX);
    state[0]=0;owner[0]=0;assert(!Claim(site,0) && !owner[0]);
    state[0]=2;scene[0x15e98]=1;assert(!RegisterLocal(site,"mod_lowboy"));
    scene[0x15e98]=0;assert(Claim(site,0) && owner[0]==1 && board.count("mod_lowboy"));
    name("mod_flatbed_old");assert(!RegisterLocal(site,"mod_flatbed"));
    name("mod_flatbed");assert(!RegisterLocal(site,"unlisted"));
    assert(Claim(site,0) && board.count("mod_flatbed"));
    name("truck");assert(!RegisterLocal(site,"truck"));
    assert(board.size()==3);
    puts("PASS staging3 local station ownership, duplicate, foreign, world, online and unknown rows");

    // Both builds use counted lists, but only staging4 passes a length-first view to unlock.
    for (auto build : {&k8bc7, &kC0b4, &k778e, &kB9b1, &kD928}) {
        B=build;
        board.clear();
        OwnGame=[](uintptr_t, const void* args, bool announce, int player) {
            assert(!announce && player==-1);
            uintptr_t words[2];memcpy(words,args,sizeof words);
            int len=Staging4(B) ? 0 : 1;
            assert(words[len]==5 && !memcmp((const void*)words[1-len],"truck",5));
            board.insert("truck");
        };
        // 27634278 keeps the owned rows in an object the site points to: without it nothing is owned or taken
        static uint64_t account[32];
        const bool via=site_field::Where(1<<20,0)==1<<20 && (B->owned & site_field::kVia);
        assert(via==(B==&k778e || B==&kB9b1 || B==&kD928));
        if (via) {
            memset(scene+site_field::Pointer(B->owned),0,8);
            assert(!OwnedSet(site) && !IsOwned(site,"truck") && !Unown(site,"truck"));
        }
        auto accountOn=[&]{if(via){auto p=uintptr_t(account);memcpy(scene+site_field::Pointer(B->owned),&p,8);
            assert(OwnedSet(site)==p);}};
        accountOn();
        assert(OwnBody(site,"truck") && board.count("truck"));
        assert(SevOf(B) && SevOf(B)->max==20);
        static uint8_t two[2][0x2000];
        memset(scene,0,sizeof scene);board.clear();accountOn();
        uintptr_t both[2]={uintptr_t(two[0]),uintptr_t(two[1])};
        uint8_t st2[2]={2,2},ow2[2]={2,1};
        auto counted=[&](unsigned off,const void* ptr,uint64_t n){memcpy(scene+off,&ptr,8);memcpy(scene+off+8,&n,8);memcpy(scene+off+16,&n,8);};
        counted(B->mach,both,2);counted(B->state,st2,2);counted(B->owner,ow2,2);
        static const GStr lowboy{"mod_lowboy",10};
        for(auto& t:two){GStr g{"delivered_mod_lowboy",20};memcpy(t+8,&g,sizeof g);}
        assert(Count(site)==2 && Mach(site,1)==both[1] && !Mach(site,2));
        assert(!IsMineNow(site,0) && IsMineNow(site,1) && !IsMineNow(site,2));
        int32_t seat=-1;memcpy(scene+B->seat,&seat,4);
        OnFootOff();
        RowOf=[](uintptr_t,uint64_t)->const void*{
            return Staging4(B) ? (const void*)lowboy.p : (const void*)&lowboy;
        };
        static int refused;
        refused=-1;
        SendCheck=[](uintptr_t,int,int i)->const char*{return i==refused?"it carries a load":nullptr;};
        char why[128]="";
        assert(NearestOf(site,"mod_lowboy",why,sizeof why)==1);            // the other player's is left alone
        ow2[0]=1;refused=0;assert(NearestOf(site,"mod_lowboy",why,sizeof why)==1);
        ow2[1]=0;assert(NearestOf(site,"mod_lowboy",why,sizeof why)==-1 && !strcmp(why,"it carries a load"));
        assert(NearestOf(site,"mod_flatbed",why,sizeof why)==-1 && !strcmp(why,"none of yours is on the site"));
        // The first Remove keeps the row. The last one also takes it off the board.
        board.insert("mod_lowboy");
        ow2[1]=1;refused=-1;
        Unlink=[](uintptr_t node,uintptr_t){assert(board.erase("mod_lowboy")==1);return node;};
        StrDtor=[](uintptr_t){};
        Free=[](void*,uint64_t){};
        *(uint64_t*)(OwnedSet(site)+0x28)=1;
        SendOne=[](uintptr_t s,int i,void*) {
            assert(i==0 || i==1);
            At<uintptr_t*>(s+B->mach)[i]=0;
            return i;
        };
        assert(RemoveNearest(site,"mod_lowboy",why,sizeof why) && !both[0] && both[1]);
        assert(board.count("mod_lowboy"));
        assert(RemoveNearest(site,"mod_lowboy",why,sizeof why) && !both[1]);
        assert(!board.count("mod_lowboy") && !*(uint64_t*)(OwnedSet(site)+0x28));
        uint64_t wild=1u<<20;memcpy(scene+B->mach+8,&wild,8);assert(!Count(site));
    }
    puts("PASS public and staging4 unlock, counted lists, several of a kind, foreign and refused machines");
    // The native order first puts the new machine at the station. Only the new, owned
    // slot may be moved, even if an older excavator of the same class is already on site.
    for (auto build : {&k8bc7, &kC0b4, &k778e, &kB9b1, &kD928}) {
    memset(scene,0,sizeof scene);
    B=build;
    static uintptr_t slots[3],figures[8];
    static uint8_t owners[3];
    owners[0]=0;owners[1]=owners[2]=1;
    static uint8_t excavator[0x2000],fresh[0x2000];
    slots[0]=m;slots[1]=uintptr_t(excavator);slots[2]=0;
    figures[2]=m;
    auto list=[&](unsigned off,void* data){
        uint64_t triple[]={uintptr_t(data),3,3};
        memcpy(scene+off,triple,sizeof triple);
    };
    list(B->mach,slots);list(B->owner,owners);list(B->avatars,figures);
    FootMode=[](uintptr_t){return true;};
    // the figure's own position counts
    {double at[3]={100,30,200};memcpy(machine+B->figure,at,sizeof at);}
    static const char* id;
    id="excavator";
    static GStr idString;
    RowOf=[](uintptr_t,uint64_t)->const void*{
        idString={id,strlen(id)};
        return Staging4(B) ? (const void*)id : (const void*)&idString;
    };
    static int orders,moves;
    static bool clear;
    orders=moves=0;clear=true;
    // where the game put it: at the station, 500 m off
    static double stands[4];
    stands[0]=600;stands[1]=30;stands[2]=200;
    static uintptr_t table[40];
    table[ml::PosSlot()]=uintptr_t(+[](double* p,uintptr_t){memcpy(p,stands,sizeof stands);return p;});
    {uintptr_t t=uintptr_t(table);memcpy(fresh,&t,8);}
    NativeBesideFn order=[](uintptr_t,const NStr* r,void*,uint32_t flag){
        assert(!flag && !strcmp(r->p,"excavator"));
        ++orders;slots[2]=uintptr_t(fresh);return 2;
    };
    g_ib=reinterpret_cast<uint8_t*>(uintptr_t(order)-net::SpawnBesideRva());
    Fee=[](uintptr_t,const GStr*){return 200.;};
    Vehicles=[](uintptr_t){return 2;};
    Foot=[](uintptr_t,uint64_t i,uint64_t,void*){assert(i==2);return true;};
    Ring=[](uintptr_t,void*,float x,float z,float,float,float,float,float* ox,float* oz,int){
        assert(x==100 && z==200);*ox=x+5;*oz=z;return clear;
    };
    Put=[](uintptr_t,uint64_t i,uint64_t,const float* p,int){
        assert(i==2 && p[0]==105 && p[1]==200);++moves;return true;
    };
    char note[128]{};
    auto bring=[&](){assert(DeliverBody(site,"excavator",false,note,sizeof note)==1);};
    bring();
    assert(orders==1 && moves==1 && strstr(note,"beside you"));
    bring(); // Native result points at an already occupied slot.
    assert(moves==1 && strstr(note,"unconfirmed"));
    slots[2]=0;id="excavator_bucket";bring();
    assert(moves==1 && strstr(note,"unconfirmed"));
    slots[2]=0;id="excavator";owners[2]=2;bring();
    assert(moves==1 && strstr(note,"unconfirmed"));
    slots[2]=0;owners[2]=1;clear=false;bring();
    assert(orders==5 && moves==1 && strstr(note,"no clear spot"));
    clear=true;slots[2]=0;stands[0]=108;bring();                  // the game already put it beside you
    assert(moves==1 && strstr(note,"beside you"));
    slots[2]=0;stands[0]=600;net::online=true;bring();            // online its own spot stays, and is named
    assert(moves==1 && strstr(note,"at the station"));
    slots[2]=0;stands[0]=108;bring();
    assert(moves==1 && strstr(note,"beside you"));
    net::online=false;

    // From a seat the loader tries the other destination when the first has no space.
    FootMode=[](uintptr_t){return false;};
    int32_t seat=1;memcpy(scene+B->seat,&seat,4);
    {uintptr_t t=uintptr_t(table);memcpy(excavator,&t,8);}
    stands[0]=100;
    Rot=[](float* q,uintptr_t){q[0]=q[1]=q[2]=0;q[3]=1;return q;};
    Refuse=[](uintptr_t,int,const GStr*)->const char*{return nullptr;};
    Make=[](uintptr_t,const GStr*){assert(!slots[2]);slots[2]=uintptr_t(fresh);return 2;};
    Give=[](uintptr_t,uint64_t i,int){assert(i==2);};
    static bool stationExists,stationClear;
    static int charges,returned,placed;
    Charge=[](uintptr_t,double fee,const GStr*){assert(fee==200);++charges;};
    SendOne=[](uintptr_t,int i,void*){assert(i==2);++returned;slots[i]=0;return i;};
    Station=[](uintptr_t,const double*,uintptr_t)->uintptr_t{return stationExists?1:0;};
    Beside=[](uintptr_t,uintptr_t st,void*,float* x,float* z,float* yaw,int ring){
        assert(st==1 && ring==1);*x=600;*z=200;*yaw=0;return stationClear;
    };
    Foot=[](uintptr_t,uint64_t i,uint64_t,void*){assert(i==1 || i==2);return true;};
    Free=[](void*,uint64_t){assert(false && "the fixture owns no footprint buffers");};
    Put=[](uintptr_t,uint64_t i,uint64_t,const float* p,int){
        assert(i==2 && !placed);placed=int(p[0]);return true;
    };
    auto seated=[&](bool station,bool nearby,bool room,int expectedX,const char* message){
        slots[2]=0;charges=returned=placed=0;clear=nearby;stationClear=room;
        int result=DeliverBody(site,"excavator",station,note,sizeof note);
        const bool delivered=expectedX!=0;
        assert(result==(delivered?1:-1) && placed==expectedX);
        assert(strstr(note,message));
        assert(charges==int(delivered) && bool(slots[2])==delivered);
        // A direct station request is refused before creating a machine if no station exists.
        const bool refused=station && !stationExists;
        assert(returned==int(!delivered && !refused));
    };
    stationExists=true;
    seated(false,true,true,105,"delivered beside you");
    seated(true,true,true,600,"waiting at the station");
    seated(true,true,false,105,"no room at the station, beside you");
    seated(false,false,true,600,"delivered at the station");
    seated(false,false,false,0,"no flat, clear ground");
    stationExists=false;
    seated(false,false,false,0,"no flat, clear ground");
    seated(true,true,false,0,"no forward station");
    }
    puts("PASS seated delivery, both fallbacks, missing station, cleanup and fees");
    puts("PASS public and staging4 paid delivery near you, already there, online, fresh slot, exact class, local owner and blocked ground");
    NumbersFromList();
    SeveralOnEveryVersion();
    MachineName();
    ListForm();
    FootprintListAndWhy();
    return 0;
}
namespace ml { void Toast(const char*){} }
