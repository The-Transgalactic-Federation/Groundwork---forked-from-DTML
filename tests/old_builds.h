// The numbers are from veilednet's Dirt Town Mod Loader. MIT, see LICENSE.
// The numbers that the loader had compiled in for the game builds up to d92831bb5c11, as data for local_board.cpp. The
// loader takes them from the list for the game's build now; these stand in for such a list in this test.
#pragma once

namespace kbr {

// the numbers that have been the same in every build
inline Build Same(Build b) {
    b.figure = 0x1140; b.cur = 0x10; b.fin = 0x30;
    b.boKind = 0x08; b.boName = 0x38; b.boX = 0x28; b.boZ = 0x2C; b.boOrigin = 0x70;
    b.orTool = 0x20; b.orFlags = 0x40; b.orMachine = 0x48;
    b.rowSize = 0x20; b.rowShown = 0x08; b.rowKind = 0x18; b.rowSold = 0x19;
    return b;
}

const Build kD688 = Same({ // d688fe6ae923
    .mach = 0x15290, .seat = 0x1567C, .player = 0x15734, .walkers = 0x151C0, .tick = 0x16EBC, .order = 0x11770, .avatars = 0x12498,
    .control = 0x15680, .reach = 0x1373C, .owned = 0x11788, .state = 0x159D0, .owner = 0x159E8, .heading = 0xEF0, .foot = 0xC0C880,
    .ring = 0xC0E0D0, .put = 0xC1E930, .spawn = 0xF72420, .rot = 0x19D4380, .free = 0x1B16DE0,
    .station = 0xC0E340, .beside = 0xC0E860, .pickA = 0xC1CC02, .pickB = 0xC1CC37, .footmode = 0xBD9200, .placeat = 0xE2F130,
    .ground = 0xBDC6B0, .findmine = 0xC158B0, .sendcheck = 0xF64520, .sendback = 0xF838F0, .own = 0xC11CB0, .setfind = 0x11F0C40,
    .unlink = 0x1B08AF0, .strdtor = 0x1ACEA50, .mineOk = 0xC138C0, .notOther = 0xC09220, .rowof = 0xC108F0, .gameOrder = 0xC73B10,
    .catalog = 0x448060, .catStockAt = 0x44815C });
const Build k6567 = Same({ // 6567e33bb70c
    .mach = 0x158A0, .seat = 0x15C8C, .player = 0x15D54, .walkers = 0x157D0, .tick = 0x174FC, .order = 0x117D0, .avatars = 0x12888,
    .control = 0x15C90, .reach = 0x13A30, .owned = 0x117E8, .state = 0x15FF0, .owner = 0x16008, .heading = 0xEF0, .foot = 0xC29140,
    .ring = 0xC2A990, .put = 0xC3C690, .spawn = 0xF92DF0, .rot = 0x1A00C00, .free = 0x1B444E0,
    .station = 0xC2AC00, .beside = 0xC2B120, .pickA = 0xC39972, .pickB = 0xC399A7, .footmode = 0xBF4E80, .placeat = 0xE85FB0,
    .ground = 0xBF87D0, .findmine = 0xC32170, .sendcheck = 0xF8E400, .sendback = 0xFA4330, .own = 0xC2E570, .setfind = 0x12150B0,
    .unlink = 0x1B363B0, .strdtor = 0x1AFC710, .mineOk = 0xC30180, .notOther = 0xC25B00, .rowof = 0xC2D1B0, .gameOrder = 0xC91300,
    .catalog = 0x459CE0, .catStockAt = 0x459DDC });
const Build k48a7 = Same({ // 48a77946f76f
    .mach = 0x15750, .seat = 0x15B3C, .player = 0x15BF4, .walkers = 0x15680, .tick = 0x17384, .order = 0x115B0, .avatars = 0x12630,
    .control = 0x15B40, .reach = 0x138E0, .owned = 0x115C8, .state = 0x15E90, .owner = 0x15EA8, .heading = 0x10F0, .foot = 0xC4BD40,
    .ring = 0xC4D590, .put = 0xC5E170, .spawn = 0xFB1180, .rot = 0x1A0EFE0, .free = 0x1B55120,
    .station = 0xC4D800, .beside = 0xC4DD20, .pickA = 0xC5C432, .pickB = 0xC5C467, .footmode = 0xC17D40, .placeat = 0xEA3810,
    .ground = 0xC1B690, .findmine = 0xC54D70, .sendcheck = 0xFAC3A0, .sendback = 0xFC1F70, .own = 0xC51170, .setfind = 0x122A170,
    .unlink = 0x1B46EF0, .strdtor = 0x1B0CC70, .mineOk = 0xC52D80, .notOther = 0xC489A0, .rowof = 0xC4FDB0, .gameOrder = 0xCB2DC0,
    .catalog = 0x48BB10, .catStockAt = 0x48BC0C });
const Build k5c25 = Same({ // 5c25db8fe242
    .mach = 0x15770, .seat = 0x15B5C, .player = 0x15C14, .walkers = 0x156A0, .tick = 0x173A4, .order = 0x115D0, .avatars = 0x12650,
    .control = 0x15B60, .reach = 0x13900, .owned = 0x115E8, .state = 0x15EB0, .owner = 0x15EC8, .heading = 0x10F0, .foot = 0xC86040,
    .ring = 0xC87890, .put = 0xC99690, .spawn = 0xFEB980, .rot = 0x1A4E620, .free = 0x1B95CE0,
    .station = 0xC87B00, .beside = 0xC88020, .pickA = 0xC96972, .pickB = 0xC969A7, .footmode = 0xC51E00, .placeat = 0xEDE190,
    .ground = 0xC55750, .findmine = 0xC8F0B0, .sendcheck = 0xFE6BA0, .sendback = 0xFFC6F0, .own = 0xC8B470, .setfind = 0x126C530,
    .unlink = 0x1B86D70, .strdtor = 0x1B4CA70, .mineOk = 0xC8D080, .notOther = 0xC82B60, .rowof = 0xC8A0B0, .gameOrder = 0xCED7D0,
    .catalog = 0x4C2D50, .catStockAt = 0x4C2E4C });
const Build k4b79 = Same({ // 4b79ec0bbdee
    .mach = 0x15790, .seat = 0x15B7C, .player = 0x15C34, .walkers = 0x156C0, .tick = 0x173C4, .order = 0x115F0, .avatars = 0x12670,
    .control = 0x15B80, .reach = 0x13920, .owned = 0x11608, .state = 0x15ED0, .owner = 0x15EE8, .heading = 0x1110, .foot = 0xC91900,
    .ring = 0xC93150, .put = 0xCA4F50, .spawn = 0xFF8D00, .rot = 0x1A5F160, .free = 0x1BA5AE0,
    .station = 0xC933C0, .beside = 0xC938E0, .pickA = 0xCA2232, .pickB = 0xCA2267, .footmode = 0xC5E0A0, .placeat = 0xEEB450,
    .ground = 0xC619F0, .findmine = 0xC9A970, .sendcheck = 0xFF3F20, .sendback = 0x1009A70, .own = 0xC96D30, .setfind = 0x127AE30,
    .unlink = 0x1B98730, .strdtor = 0x1B5E430, .mineOk = 0xC98940, .notOther = 0xC8E440, .rowof = 0xC95970, .gameOrder = 0xCF90D0,
    .catalog = 0x4D1850, .catStockAt = 0x4D194C });
const Build k3c34 = Same({ // 3c3449b46d64
    .mach = 0x15110, .seat = 0x154EC, .player = 0x155B4, .walkers = 0x15040, .tick = 0x16D44, .order = 0x10F70, .avatars = 0x11FF0,
    .control = 0x154F0, .reach = 0x132A0, .owned = 0x10F88, .state = 0x15850, .owner = 0x15868, .heading = 0x1110, .foot = 0xCED6C0,
    .ring = 0xCEEF10, .put = 0xD00050, .spawn = 0x1055A40, .rot = 0x1AC7760, .free = 0x1C0DBE0,
    .station = 0xCEF180, .beside = 0xCEF6A0, .pickA = 0xCFD332, .pickB = 0xCFD367, .footmode = 0xCB9FA0, .placeat = 0xF473B0,
    .ground = 0xCBD8F0, .findmine = 0xCF6770, .sendcheck = 0x1050C60, .sendback = 0x1066A70, .own = 0xCF2B30, .setfind = 0x12E1D30,
    .unlink = 0x1C00330, .strdtor = 0x1BC6FB0, .mineOk = 0xCF4740, .notOther = 0xCEA580, .rowof = 0xCF1770, .gameOrder = 0xD54FD0,
    .catalog = 0x50BD60, .catStockAt = 0x50BEE1 });
const Build k25c7 = Same({ // 25c710534b58
    .mach = 0x15110, .seat = 0x154EC, .player = 0x155B4, .walkers = 0x15040, .tick = 0x16D44, .order = 0x10F70, .avatars = 0x11FF0,
    .control = 0x154F0, .reach = 0x132A0, .owned = 0x10F88, .state = 0x15850, .owner = 0x15868, .heading = 0x1110, .foot = 0xCED700,
    .ring = 0xCEEF50, .put = 0xD00090, .spawn = 0x1055A80, .rot = 0x1AC8320, .free = 0x1C0E7A0,
    .station = 0xCEF1C0, .beside = 0xCEF6E0, .pickA = 0xCFD372, .pickB = 0xCFD3A7, .footmode = 0xCB9FE0, .placeat = 0xF473F0,
    .ground = 0xCBD930, .findmine = 0xCF67B0, .sendcheck = 0x1050CA0, .sendback = 0x1066AB0, .own = 0xCF2B70, .setfind = 0x12E28B0,
    .unlink = 0x1C00EF0, .strdtor = 0x1BC7B70, .mineOk = 0xCF4780, .notOther = 0xCEA5C0, .rowof = 0xCF17B0, .gameOrder = 0xD55010,
    .catalog = 0x50BD60, .catStockAt = 0x50BEE1 });
const Build k2d4d = Same({ // 2d4db417ddf2
    .mach = 0x15240, .seat = 0x1563C, .player = 0x156F4, .walkers = 0x15170, .tick = 0x16F84, .order = 0x11038, .avatars = 0x12120,
    .control = 0x15640, .reach = 0x133D0, .owned = 0x11050, .state = 0x15990, .owner = 0x159A8, .heading = 0x1130, .foot = 0xD57E20,
    .ring = 0xD59670, .put = 0xD68F70, .spawn = 0x10DBC60, .rot = 0x1B76E60, .free = 0x1CC2AA0,
    .station = 0xD598E0, .beside = 0xD59E00, .pickA = 0xD67265, .pickB = 0xD6729A, .footmode = 0xD23700, .placeat = 0xFBF660,
    .ground = 0xD27050, .findmine = 0xD626E0, .sendcheck = 0x10C7B60, .sendback = 0x10ED7E0, .own = 0xD5E710, .setfind = 0x13709A0,
    .unlink = 0x1CB36F0, .strdtor = 0x1C7A830, .mineOk = 0xD60DE0, .notOther = 0xD53C40, .rowof = 0xD5BFF0, .gameOrder = 0xD7D1E0,
    .catalog = 0x543AB0, .catStockAt = 0x543C2D, .online = 0x15E98, .alloc = 0x1CC2B00, .ownSite = 0xD5E81A, .insert = 0xD1B410 });
const Build kA6b0 = Same({ // a6b08be93651
    .mach = 0x153F0, .seat = 0x157EC, .player = 0x158B4, .walkers = 0x15320, .tick = 0x17144, .order = 0x11158, .avatars = 0x12290,
    .control = 0x157F0, .reach = 0x13580, .owned = 0x11170, .state = 0x15B50, .owner = 0x15B68, .heading = 0x1130, .foot = 0xD676A0,
    .ring = 0xD68EF0, .put = 0xD785F0, .spawn = 0x10F0660, .rot = 0x1B99EA0, .free = 0x1CE59A0,
    .station = 0xD69160, .beside = 0xD696A0, .pickA = 0xD768F5, .pickB = 0xD7692A, .footmode = 0xD332C0, .placeat = 0xFD33E0,
    .ground = 0xD36C10, .findmine = 0xD71D60, .sendcheck = 0x10DC580, .sendback = 0x1102420, .own = 0xD6DF90, .setfind = 0x138A480,
    .unlink = 0x1CD65B0, .strdtor = 0x1C9D6F0, .mineOk = 0xD70460, .notOther = 0xD63980, .rowof = 0xD6B870, .gameOrder = 0xD8CA20,
    .catalog = 0x5509F0, .catStockAt = 0x550B72, .online = 0x16058, .alloc = 0x1CE5A00, .ownSite = 0xD6E09A, .insert = 0xD2AF50 });
const Build kB6b1 = Same({ // 6b14b4017d86
    .mach = 0x154A0, .seat = 0x1589C, .player = 0x15954, .walkers = 0x153D0, .tick = 0x171E4, .order = 0x11198, .avatars = 0x122F0,
    .control = 0x158A0, .reach = 0x13620, .owned = 0x111B0, .state = 0x15BF0, .owner = 0x15C08, .heading = 0x1170, .foot = 0xD730A0,
    .ring = 0xD748F0, .put = 0xD841F0, .spawn = 0x1102C60, .rot = 0x1BB0AE0, .free = 0x1CFCDE0,
    .station = 0xD74B60, .beside = 0xD750A0, .pickA = 0xD824F5, .pickB = 0xD8252A, .footmode = 0xD3EF40, .placeat = 0xFE4920,
    .ground = 0xD42890, .findmine = 0xD7C620, .sendcheck = 0x10EE500, .sendback = 0x1114AA0, .own = 0xD79990, .setfind = 0x13A00C0,
    .unlink = 0x1CED6B0, .strdtor = 0x1CB47F0, .mineOk = 0xD7C060, .notOther = 0xD6E180, .rowof = 0xD77270, .gameOrder = 0xD9CEE0,
    .catalog = 0x55AE70, .catStockAt = 0x55AFF2, .online = 0x160F8, .alloc = 0x1CFCE40, .ownSite = 0xD79A9A, .insert = 0xD36A50 });
const Build k8bc7 = Same({ // 8bc760ee0dcf
    .mach = 0x15760, .seat = 0x15B5C, .player = 0x15C14, .walkers = 0x15690, .tick = 0x174BC, .order = 0x11458, .avatars = 0x125B0,
    .control = 0x15B60, .reach = 0x138E0, .owned = 0x11470, .state = 0x15EB0, .owner = 0x15EC8, .heading = 0x1190, .foot = 0xD4E440,
    .ring = 0xD4FBF0, .put = 0xD5E420, .spawn = 0x10AF850, .rot = 0x1BE02F0, .free = 0x1CFA990,
    .station = 0xD4FE60, .beside = 0xD503B0, .pickA = 0xD5C8FF, .pickB = 0xD5C934, .footmode = 0xD14640, .placeat = 0xFA56B0,
    .ground = 0xD19D00, .findmine = 0xD57500, .sendcheck = 0x109D710, .sendback = 0x10BF8E0, .own = 0xD54D70, .setfind = 0xD01150,
    .unlink = 0x1CECF50, .strdtor = 0x1CB3910, .mineOk = 0xD56C80, .notOther = 0xD4A650, .rowof = 0xD521B0, .gameOrder = 0xD7A820,
    .catalog = 0x5837E0, .catStockAt = 0x583975, .online = 0x163B8, .alloc = 0x1CFA9F0, .ownSite = 0xD54E7A, .insert = 0xD06990,
    .refuse = 0xD52AD0, .count = 0xD52640, .fee = 0xD5A900, .charge = 0xD5A9A0, .make = 0x10B36F0, .give = 0x109EEE0,
    .sendOne = 0x10BF3A0, .max = 20, .counted = true, .several = true });
const Build kC0b4 = Same({ // c0b48cb517ec
    .mach = 0x135B0, .seat = 0x139AC, .player = 0x13A74, .walkers = 0x134E0, .tick = 0x14E44, .order = 0xFB98, .avatars = 0x10D10,
    .control = 0x139B0, .reach = 0x11740, .owned = 0xFBB0, .state = 0x13D10, .owner = 0x13D28, .heading = 0x1190, .foot = 0xCE3250,
    .ring = 0xCE49F0, .put = 0xCFA780, .spawn = 0x1036410, .rot = 0x1B53DD0, .free = 0x1C73DB0,
    .station = 0xCE4C60, .beside = 0xCE51B0, .pickA = 0xCF8C32, .pickB = 0xCF8C67, .footmode = 0xCA5580, .placeat = 0xF283B0,
    .ground = 0xCAAEF0, .findmine = 0xCEFCC0, .sendcheck = 0x1024E70, .sendback = 0x1046940, .own = 0xCEBFF0, .setfind = 0xC91D60,
    .unlink = 0x1C63590, .strdtor = 0x1C2AE50, .mineOk = 0xCEF920, .notOther = 0xCDED90, .rowof = 0xCE7010, .gameOrder = 0xD0E770,
    .catalog = 0x58B7B0, .catStockAt = 0x58B945, .online = 0x14170, .alloc = 0x1C73E10, .locate = 0xC92390, .nodeInsert = 0x1C63AE0,
    .refuse = 0xCE76D0, .count = 0xCE7230, .fee = 0xCF6EE0, .charge = 0xCF6FA0, .make = 0x103A700, .give = 0x1026240,
    .sendOne = 0x1046550, .max = 20, .counted = true, .several = true });
const Build k778e = Same({ // 778e4f870e24
    .mach = 0x11870, .seat = 0x11A84, .player = 0x11B34, .walkers = 0x117A0, .tick = 0x12C04,
    .order = site_field::Via(0xE050, 0x50), .avatars = 0xEFD0, .control = 0x11A88, .reach = 0xFA04,
    .owned = site_field::Via(0xE058, 0), .state = 0x11DD0, .owner = 0x11DE8, .heading = 0x1190, .foot = 0xCCBA70, .ring = 0xCCD210,
    .put = 0xCD8020, .spawn = 0x103BBB0, .rot = 0x1B77690, .free = 0x1C97470, .station = 0xCCD480,
    .beside = 0xCCD9D0, .pickA = 0xCD64D2, .pickB = 0xCD6507, .footmode = 0xCA1DD0, .placeat = 0xEF3DF0, .ground = 0xCA5D30,
    .findmine = 0xCD1E00, .sendcheck = 0xDD6A80, .sendback = 0xDDAEC0, .own = 0xD603B0, .setfind = 0xF937D0, .unlink = 0x1C86F10,
    .strdtor = 0x1C4E810, .mineOk = 0xCD1AB0, .notOther = 0xCC9230, .rowof = 0xCCE5F0, .gameOrder = 0xF92AF0, .catalog = 0x591CF0,
    .catStockAt = 0x591E85, .online = 0x121E0, .alloc = 0x1C974D0, .locate = 0xD5FD80, .nodeInsert = 0x1C87460, .refuse = 0xDD7090,
    .count = 0xCCF740, .fee = 0xD677C0, .charge = 0xD67880, .make = 0x103FEC0, .give = 0x102AEF0, .sendOne = 0xDDA640, .max = 20,
    .counted = true, .several = true });
const Build kB9b1 = Same({ // b9b1e6c63227
    .mach = 0x117F0, .seat = 0x11A04, .player = 0x11AB4, .walkers = 0x11720, .tick = 0x1299C,
    .order = site_field::Via(0xDFD0, 0x50), .avatars = 0xEF50, .control = 0x11A08, .reach = 0xF984,
    .owned = site_field::Via(0xDFD8, 0x0), .state = 0x11D50, .owner = 0x11D68, .heading = 0x1190, .foot = 0xCD4010,
    .ring = 0xCD57B0, .put = 0xCE05C0, .spawn = 0x1038DF0, .rot = 0x1B60ED0, .free = 0x1C80310,
    .station = 0xCD5A20, .beside = 0xCD5F70, .pickA = 0xCDEA72, .pickB = 0xCDEAA7, .footmode = 0xCAA5B0, .placeat = 0xEE83D0,
    .ground = 0xCAE540, .findmine = 0xCDA3A0, .sendcheck = 0xDDC440, .sendback = 0xDE0880, .own = 0xD66130, .setfind = 0xF90090,
    .unlink = 0x1C700D0, .strdtor = 0x1C386F0, .mineOk = 0xCDA050, .notOther = 0xCD17D0, .rowof = 0xCD6B90, .gameOrder = 0xF8F3B0,
    .catalog = 0x59D8B0, .catStockAt = 0x59DA45, .online = 0x12160, .alloc = 0x1C80370, .locate = 0xD65B00, .nodeInsert = 0x1C70620,
    .refuse = 0xDDCA50, .count = 0xCD7CE0, .fee = 0xD6D540, .charge = 0xD6D600, .make = 0x103D380, .give = 0x10277F0,
    .sendOne = 0xDE0000, .max = 20, .counted = true, .several = true });
const Build kD928 = Same({ // d92831bb5c11
    .mach = 0x11820, .seat = 0x11A4C, .player = 0x11B14, .walkers = 0x11750, .tick = 0x129E4,
    .order = site_field::Via(0xE010, 0x50), .avatars = 0xEF80, .control = 0x11A50, .reach = 0xF9B4,
    .owned = site_field::Via(0xE018, 0x0), .state = 0x11DB0, .owner = 0x11DC8, .heading = 0x1190, .foot = 0xC65D40,
    .ring = 0xC674D0, .put = 0xC73B60, .spawn = 0xF84AA0, .rot = 0x1A31D90, .free = 0x1B24C80,
    .station = 0xC676B0, .beside = 0xC67BE0, .pickA = 0xC70B4F, .pickB = 0xC70B8C, .footmode = 0xC33D50, .placeat = 0xE4B690,
    .ground = 0xC39920, .findmine = 0xC6C5E0, .sendcheck = 0xD61640, .sendback = 0xD658A0, .own = 0xCF1CB0, .setfind = 0xEEB2A0,
    .unlink = 0x1B1B4E0, .strdtor = 0x1AF13B0, .mineOk = 0xC6BD90, .notOther = 0xC633E0, .rowof = 0xC68850, .gameOrder = 0xEEA330,
    .catalog = 0x5B0B30, .catStockAt = 0x5B0C16, .online = 0x121C0, .alloc = 0x1B24CE0, .locate = 0xCF1700, .nodeInsert = 0x1B1BA30,
    .refuse = 0xD61C20, .count = 0xC69A20, .fee = 0xCF8C70, .charge = 0xCF8D30, .make = 0xF88C60, .give = 0xF71EF0,
    .sendOne = 0xD65050, .max = 20, .counted = true, .several = true });

const Build* const kLightBuilds[] = { &kD688, &k6567, &k48a7, &k5c25, &k4b79, &k3c34, &k25c7, &k2d4d, &kA6b0, &kB6b1, &k8bc7, &kC0b4, &k778e, &kB9b1, &kD928 };
} // namespace kbr
