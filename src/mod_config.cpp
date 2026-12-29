// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// <game>\mod_configs\*.ini: settings players change in Notepad (see mod_config.h).
//
// The loader's own file is in g_files below; every other file is declared at start by the mod it is for (the
// [[setting]] list of its mod.toml, manifest.cpp), each entry
// with its default and a line of plain English. So nobody gets settings for mods they do not have. The game reads
// the files live: Key() looks at the file's time at most once a second.
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include "mod_config.h"
#include "mod_dirs.h"

namespace fs = std::filesystem;

namespace cfg {
namespace {
struct Entry { std::string name, def, help; };
struct FileDef {
    std::string file;                                     // mod_configs\<file>.ini
    std::string title;
    std::vector<Entry> entries;
};

const char* const kKeyHelp =
    "#\n"
    "# Change a key after the = sign and save the file. The game picks it up within a second, no restart needed.\n"
    "#\n"
    "# How to write a key:\n"
    "#   a letter or a number ...... L   7\n"
    "#   F keys .................... F1 to F24\n"
    "#   other keys ................ PageUp  PageDown  Home  End  Insert  Delete  Up  Down  Left  Right\n"
    "#                               Space  Tab  Enter  Backspace  Numpad0 to Numpad9  Mouse3  Mouse4  Mouse5\n"
    "#   with Ctrl, Alt or Shift ... Ctrl+F10   Alt+I   Shift+Up\n"
    "#   two keys for one job ...... Up or O\n"
    "#   no key at all ............. none\n"
    "#\n"
    "# A line the loader cannot read keeps its default (mods\\modloader.log says which).\n"
    "# Delete this file to get every default back: the loader writes it again the next time the game starts.\n";

std::vector<FileDef> g_files = {
    { "mod_loader", "Mod loader settings", {
        { "spawner", "true", "The F10 machine menu. Set false to turn it off. Restart after changing this." },
        { "spawner menu", "F10", "Key for the machine menu." },
        { "extended luau", "false", "Allow extra world and terrain APIs for trusted scripts. Ordinary machines do not need this. Restart required." },
        { "modder mode", "false", "Enable the inspector and developer tools. Restart required." },
        { "inspector key", "Ctrl+F6", "Inspector shortcut in modder mode." },
        { "hot reload", "false", "Reload compatible plugin DLLs in modder mode. Restart required." },
        { "keep between starts", "true", "Do not work out again what has not changed since the last start. false: every start reads and checks everything. Restart required." },
        { "test mod", "", "Developer only. One folder ID allowed to ignore a game version mismatch. Blank disables testing." },
    } },
};

LogFn Log = [](const char*, ...) {};
fs::path g_dir;
SRWLOCK g_lock = SRWLOCK_INIT;

std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::string Low(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
// "Lowboy  Ramps Up" -> "lowboy ramps up"
std::string NameKey(const std::string& s) {
    std::string o;
    for (char c : Trim(s)) {
        if (c == ' ' || c == '\t' || c == '_') { if (!o.empty() && o.back() != ' ') o += ' '; }
        else o += (char)tolower((unsigned char)c);
    }
    return o;
}

const FileDef* Def(const char* file) { for (auto& f : g_files) if (!_stricmp(f.file.c_str(), file)) return &f; return nullptr; }
const Entry* DefEntry(const char* file, const char* name) {
    if (const FileDef* f = Def(file)) for (auto& e : f->entries) if (NameKey(e.name) == NameKey(name)) return &e;
    return nullptr;
}

// ---- keys
struct KeyName { const char* name; unsigned short vk; const char* chip; };
const KeyName kNames[] = {
    { "pageup", VK_PRIOR, "PgUp" }, { "pgup", VK_PRIOR, "PgUp" }, { "pagedown", VK_NEXT, "PgDn" }, { "pgdn", VK_NEXT, "PgDn" },
    { "pgdown", VK_NEXT, "PgDn" }, { "home", VK_HOME, "Home" }, { "end", VK_END, "End" }, { "insert", VK_INSERT, "Ins" },
    { "ins", VK_INSERT, "Ins" }, { "delete", VK_DELETE, "Del" }, { "del", VK_DELETE, "Del" }, { "up", VK_UP, "Up" },
    { "down", VK_DOWN, "Down" }, { "left", VK_LEFT, "Left" }, { "right", VK_RIGHT, "Right" }, { "space", VK_SPACE, "Space" },
    { "spacebar", VK_SPACE, "Space" }, { "tab", VK_TAB, "Tab" }, { "enter", VK_RETURN, "Enter" }, { "return", VK_RETURN, "Enter" },
    { "backspace", VK_BACK, "Bksp" }, { "capslock", VK_CAPITAL, "Caps" }, { "pause", VK_PAUSE, "Pause" },
    { "scrolllock", VK_SCROLL, "ScrLk" }, { "mouse3", VK_MBUTTON, "Mouse3" }, { "middlemouse", VK_MBUTTON, "Mouse3" },
    { "mouse4", VK_XBUTTON1, "Mouse4" }, { "mouse5", VK_XBUTTON2, "Mouse5" },
    { "numpadplus", VK_ADD, "Num+" }, { "numpadminus", VK_SUBTRACT, "Num-" }, { "numpadstar", VK_MULTIPLY, "Num*" },
    { "numpadslash", VK_DIVIDE, "Num/" }, { "numpaddot", VK_DECIMAL, "Num." },
    { ";", VK_OEM_1, ";" }, { "/", VK_OEM_2, "/" }, { "`", VK_OEM_3, "`" }, { "[", VK_OEM_4, "[" }, { "\\", VK_OEM_5, "\\" },
    { "]", VK_OEM_6, "]" }, { "'", VK_OEM_7, "'" }, { ",", VK_OEM_COMMA, "," }, { ".", VK_OEM_PERIOD, "." },
    { "-", VK_OEM_MINUS, "-" }, { "=", VK_OEM_PLUS, "=" },
};

// one key, spaces already gone: "alt+i", "pageup", "f10"; false when it is no key
bool ParseOne(const std::string& t, Hotkey::One& out) {
    out = {};
    std::string rest = t;
    for (;;) {                                            // Ctrl+ / Alt+ / Shift+ in front
        size_t p = rest.find('+');
        if (p == std::string::npos || p + 1 >= rest.size()) break;
        std::string m = rest.substr(0, p);
        if (m == "ctrl" || m == "control") out.mods |= CTRL;
        else if (m == "alt") out.mods |= ALT;
        else if (m == "shift") out.mods |= SHIFT;
        else return false;
        rest = rest.substr(p + 1);
    }
    for (const char* w : { "arrow" }) {                   // "Up arrow", "ArrowUp"
        size_t p = rest.find(w);
        if (p != std::string::npos && rest.size() > strlen(w)) rest.erase(p, strlen(w));
    }
    if (rest.size() == 1 && isalnum((unsigned char)rest[0])) { out.vk = (unsigned short)toupper((unsigned char)rest[0]); return true; }
    if (rest.size() >= 2 && rest[0] == 'f' && isdigit((unsigned char)rest[1])) {
        int f = atoi(rest.c_str() + 1);
        if (f >= 1 && f <= 24 && rest.find_first_not_of("0123456789", 1) == std::string::npos) { out.vk = (unsigned short)(VK_F1 + f - 1); return true; }
        return false;
    }
    for (const char* pre : { "numpad", "num" }) {
        size_t n = strlen(pre);
        if (rest.size() == n + 1 && !rest.compare(0, n, pre) && isdigit((unsigned char)rest[n])) { out.vk = (unsigned short)(VK_NUMPAD0 + rest[n] - '0'); return true; }
    }
    for (auto& k : kNames) if (rest == k.name) { out.vk = k.vk; return true; }
    return false;
}
// "Up or O", "Alt+I", "none"; false when some part is no key
bool Parse(const std::string& text, Hotkey& h) {
    h = {};
    std::string s = Low(Trim(text));
    if (s.empty()) return false;
    if (s == "none" || s == "off" || s == "nothing") return true;
    std::vector<std::string> parts;                       // split on the word "or"
    std::string cur, word;
    auto flushWord = [&]() {
        if (word == "or") { parts.push_back(cur); cur.clear(); }
        else cur += word;                                  // spaces inside a key name drop out: "page up" -> "pageup"
        word.clear();
    };
    for (char c : s) {
        if (c == ' ' || c == '\t') flushWord();
        else word += c;
    }
    flushWord();
    parts.push_back(cur);
    for (auto& p : parts) {
        if (p.empty()) return false;
        if (h.n >= 4) break;
        if (!ParseOne(p, h.k[h.n])) return false;
        h.n++;
    }
    return h.n > 0;
}

// ---- the files
struct Cache {
    FILETIME time{}; ULONGLONG checked = 0; bool exists = false, loaded = false;
    std::map<std::string, std::string> values;            // name (NameKey) -> text
    std::map<std::string, Hotkey> keys;                   // parsed, by name
};
std::map<std::string, Cache> g_cache;                     // by file (lower case)
std::set<std::string> g_warned;

fs::path PathOf(const char* file) { return g_dir / (std::string(file) + ".ini"); }

void ReadInto(const fs::path& p, std::map<std::string, std::string>& values) {
    values.clear();
    FILE* f = _wfopen(p.c_str(), L"rb");
    if (!f) return;
    char line[1024];
    bool first = true;
    while (fgets(line, sizeof line, f)) {
        std::string l = line;
        if (first && l.size() >= 3 && (unsigned char)l[0] == 0xEF && (unsigned char)l[1] == 0xBB && (unsigned char)l[2] == 0xBF) l.erase(0, 3);
        first = false;
        std::string t = Trim(l);
        if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') continue;
        size_t eq = t.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        std::string v = t.substr(eq + 1);
        size_t hash = v.find('#');                        // a note after the value
        if (hash != std::string::npos) v = v.substr(0, hash);
        values[NameKey(t.substr(0, eq))] = Trim(v);
    }
    fclose(f);
}

Cache& Fresh(const char* file) {                          // under g_lock (exclusive)
    Cache& c = g_cache[Low(file)];
    ULONGLONG now = GetTickCount64();
    if (c.checked && now - c.checked < 1000) return c;
    c.checked = now;
    WIN32_FILE_ATTRIBUTE_DATA a{};
    bool ex = !g_dir.empty() && GetFileAttributesExW(PathOf(file).c_str(), GetFileExInfoStandard, &a);
    if (ex == c.exists && (!ex || CompareFileTime(&a.ftLastWriteTime, &c.time) == 0)) return c;
    c.exists = ex; c.time = ex ? a.ftLastWriteTime : FILETIME{};
    c.keys.clear();
    if (ex) ReadInto(PathOf(file), c.values); else c.values.clear();
    if (c.loaded) Log("mod_configs: %s.ini changed: read it again (%zu settings)", file, c.values.size());
    c.loaded = true;
    return c;
}

void WriteEntry(FILE* f, const Entry& e, const char* value) {
    if (e.help.empty()) fprintf(f, "\n%s = %s\n", e.name.c_str(), value);
    else fprintf(f, "\n# %s\n%s = %s\n", e.help.c_str(), e.name.c_str(), value);
}
// a key's default is something Parse reads ("PageUp", "Alt+I", "none"): then the file gets the notes on keys
bool AnyKey(const FileDef& d) {
    for (auto& e : d.entries) { Hotkey h; if (Parse(e.def, h) || !_stricmp(e.def.c_str(), "none")) return true; }
    return false;
}
}  // namespace

static bool g_f10TurnedOn = false;                        // for the log, which starts later
static Options options;

void Init(const wchar_t* gameDir, LogFn log) {
    if (log) Log = log;
    fs::path game(gameDir);
    if (g_f10TurnedOn) Log("mod_configs: mod_loader.ini: F10 turned on (an older loader had written it off by default)");
    g_dir = game / "mod_configs";
    std::error_code ec;
    fs::create_directories(g_dir, ec);
    if (ec) { Log("mod_configs: cannot make %ls (%s): every mod keeps its default keys", g_dir.c_str(), ec.message().c_str()); return; }
    for (auto& d : g_files) {
        fs::path p = PathOf(d.file.c_str());
        if (!fs::exists(p, ec)) {
            FILE* f = _wfopen(p.c_str(), L"wb");
            if (!f) { Log("mod_configs: cannot write %s.ini", d.file.c_str()); continue; }
            if (d.file == "mod_loader") fprintf(f, "# Groundwork\n# Restart the game after changing features.\n");
            else fprintf(f, "# %s\n%s", d.title.c_str(), AnyKey(d) ? kKeyHelp : "# Change a value and save.\n");
            for (auto& e : d.entries) {
                std::string v = e.def;
                WriteEntry(f, e, v.c_str());
            }
            fclose(f);
            Log("mod_configs: wrote %s.ini with its defaults", d.file.c_str());
            continue;
        }
        std::map<std::string, std::string> have;          // an older file: add what it lacks, leave the rest alone
        ReadInto(p, have);
        std::vector<const Entry*> missing;
        for (auto& e : d.entries) if (!have.count(NameKey(e.name))) missing.push_back(&e);
        if (missing.empty()) continue;
        FILE* f = _wfopen(p.c_str(), L"ab");
        if (!f) continue;
        if (d.file == "mod_loader" && !have.count("spawner"))
            fprintf(f, "\n# Groundwork - restart after changing features.\n"
                       "# Ignore older notes on version trials, machine limits and tailgate controls.\n"
                       "# Pinned mods wait for a compatible build. Hot reload requires modder mode.\n");
        for (auto* e : missing) WriteEntry(f, *e, e->def.c_str());
        fclose(f);
        Log("mod_configs: added %zu new setting(s) to %s.ini", missing.size(), d.file.c_str());
    }
    // the settings in force, for the log
    for (auto& d : g_files) {
        if (!fs::exists(PathOf(d.file.c_str()), ec)) continue;
        std::string line;
        for (auto& e : d.entries) {
            Hotkey h;
            std::string v = Get(d.file.c_str(), e.name.c_str());
            line += std::string(line.empty() ? "" : ", ") + e.name + " " + (Parse(v, h) ? Name(h, true) : v);
        }
        Log("mod_configs: %s.ini: %s", d.file.c_str(), line.c_str());
    }
}

void Declare(const char* file, const char* title, const std::vector<Setting>& entries) {
    FileDef* f = nullptr;
    for (auto& d : g_files) if (!_stricmp(d.file.c_str(), file)) f = &d;
    if (!f) { g_files.push_back({ file, title ? title : file, {} }); f = &g_files.back(); }
    for (auto& s : entries) {
        bool have = false;
        for (auto& e : f->entries) have |= NameKey(e.name) == NameKey(s.name);
        if (!have) f->entries.push_back({ s.name, s.def, s.help });
    }
}

// where the value of `name` stands in the file's text: [from, to), without the spaces around it and without a note. The last
// line of that name, as ReadInto takes it. false: no such line
static bool FindValue(const std::string& text, const std::string& want, size_t& from, size_t& to) {
    bool found = false;
    size_t at = text.compare(0, 3, "\xEF\xBB\xBF") ? 0 : 3;
    while (at < text.size()) {
        const size_t nl = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, nl - at), t = Trim(line);
        const size_t eq = line.find('=');
        if (!t.empty() && t[0] != '#' && t[0] != ';' && t[0] != '[' && t[0] != '=' && eq != std::string::npos &&
            NameKey(line.substr(0, eq)) == want) {
            size_t a = eq + 1, b = std::min(line.find('#', a), line.size());
            while (b > a && strchr(" \t\r", line[b - 1])) b--;
            while (a < b && strchr(" \t", line[a])) a++;
            if (a == b && a < line.size() && line[a] == ' ') a = ++b;   // "a = # note": the new value goes after the first space
            from = at + a; to = at + b;
            found = true;
        }
        at = nl + 1;
    }
    return found;
}

// A virus scanner or search index may hold a file for a few milliseconds: try again for a quarter of a second.
static bool ReplaceSoon(const fs::path& from, const fs::path& to) {
    for (int i = 0; i < 26; i++) {
        if (i) Sleep(10);
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        const DWORD why = GetLastError();
        if (why != ERROR_SHARING_VIOLATION && why != ERROR_ACCESS_DENIED) break;
    }
    return false;
}

static constexpr size_t kMaxIni = 4u << 20;                // no settings file is that long: such a one is left alone

bool Set(const char* file, const char* name, const char* value) {
    if (g_dir.empty() || strpbrk(value, "\r\n#")) return false;
    static std::mutex one;                                // two writers at once would lose one of the two changes
    std::lock_guard<std::mutex> lk(one);
    const fs::path p = PathOf(file);
    std::string s;
    if (FILE* f = _wfopen(p.c_str(), L"rb")) {
        char b[4096]; size_t n;
        while (s.size() <= kMaxIni && (n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        const bool bad = ferror(f) != 0 || s.size() > kMaxIni;
        fclose(f);
        if (bad) return false;
    } else if (errno != ENOENT) return false;             // it is there and cannot be read: never write over it
    const std::string old = s;
    size_t from = 0, to = 0;
    if (FindValue(s, NameKey(name), from, to)) {
        const bool note = to < s.size() && s[to] == '#';
        s.replace(from, to - from, value + std::string(note ? " " : ""));
    } else {
        const std::string eol = s.empty() || s.find("\r\n") != std::string::npos ? "\r\n" : s.find('\n') != std::string::npos ? "\n" : "\r\n";
        if (!s.empty() && s.back() != '\n') s += eol;
        s += eol + name + " = " + value + eol;
    }
    if (s == old) return true;
    fs::path tmp = p; tmp += L".new";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
    if (fclose(f) || !ok || !ReplaceSoon(tmp, p)) { DeleteFileW(tmp.c_str()); return false; }
    AcquireSRWLockExclusive(&g_lock);
    g_cache.erase(Low(file));
    ReleaseSRWLockExclusive(&g_lock);
    return true;
}

Hotkey Key(const char* file, const char* name) {
    AcquireSRWLockExclusive(&g_lock);
    Cache& c = Fresh(file);
    std::string k = NameKey(name);
    auto it = c.keys.find(k);
    if (it != c.keys.end()) { Hotkey h = it->second; ReleaseSRWLockExclusive(&g_lock); return h; }
    Hotkey h;
    const Entry* e = DefEntry(file, name);
    auto v = c.values.find(k);
    if (v == c.values.end() || !Parse(v->second, h)) {
        if (v != c.values.end()) {
            std::string w = std::string(file) + "|" + k + "|" + v->second;
            if (g_warned.insert(w).second)
                Log("mod_configs: %s.ini: \"%s = %s\" is not a key it knows: %s stays", file, name, v->second.c_str(), e ? e->def.c_str() : "off");
        }
        if (!e || !Parse(e->def, h)) h = {};
    }
    c.keys[k] = h;
    ReleaseSRWLockExclusive(&g_lock);
    return h;
}

// ---- keys asleep
static std::atomic<ULONGLONG> g_sleepUntil{ 0 };          // 0 = awake
static std::atomic<bool> g_stillDown[256];                // down at waking and not let go since
static std::mutex g_sleepLock;

static void Wake() {                                      // under g_sleepLock
    for (int vk = 1; vk < 256; vk++) g_stillDown[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;   // also forgets taps
    g_sleepUntil = 0;
}
void SleepKeys(int milliseconds) {
    std::lock_guard<std::mutex> lk(g_sleepLock);
    if (milliseconds > 0) g_sleepUntil = GetTickCount64() + (ULONGLONG)std::min(milliseconds, 2000);
    else if (g_sleepUntil) Wake();
}
bool KeysAsleep() {
    if (!g_sleepUntil) return false;                      // nearly always
    std::lock_guard<std::mutex> lk(g_sleepLock);
    const ULONGLONG until = g_sleepUntil;
    if (!until) return false;
    if (GetTickCount64() < until) return true;
    Wake();
    return false;
}

bool Held(const Hotkey& h, bool shiftFree, bool* tapped) {
    if (tapped) *tapped = false;
    if (!h.n || KeysAsleep()) return false;
    auto dn = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    bool ctrl = dn(VK_CONTROL), alt = dn(VK_MENU), shift = dn(VK_SHIFT);
    bool any = false;
    for (int i = 0; i < h.n; i++) {
        const Hotkey::One& o = h.k[i];
        SHORT st = GetAsyncKeyState(o.vk);
        if (g_stillDown[o.vk & 255]) {
            if (st & 0x8000) st = 0;
            else g_stillDown[o.vk & 255] = false;
        }
        bool modsOk = ((o.mods & CTRL) ? ctrl : !ctrl) && ((o.mods & ALT) ? alt : !alt) &&
                      ((o.mods & SHIFT) ? shift : (shiftFree || !shift));
        if (!modsOk) continue;
        if (st & 0x8000) any = true;
        if (tapped && (st & 1)) *tapped = true;
    }
    return any;
}

std::string Name(const Hotkey& h, bool all) {
    std::string out;
    for (int i = 0; i < h.n && (all || i == 0); i++) {
        const Hotkey::One& o = h.k[i];
        std::string s;
        if (o.mods & CTRL) s += "Ctrl+";
        if (o.mods & ALT) s += "Alt+";
        if (o.mods & SHIFT) s += "Shift+";
        char b[16] = "";
        if (o.vk >= VK_F1 && o.vk <= VK_F24) snprintf(b, sizeof b, "F%d", o.vk - VK_F1 + 1);
        else if (o.vk >= VK_NUMPAD0 && o.vk <= VK_NUMPAD9) snprintf(b, sizeof b, "Num%d", o.vk - VK_NUMPAD0);
        else if ((o.vk >= 'A' && o.vk <= 'Z') || (o.vk >= '0' && o.vk <= '9')) snprintf(b, sizeof b, "%c", (char)o.vk);
        else for (auto& k : kNames) if (k.vk == o.vk) { snprintf(b, sizeof b, "%s", k.chip); break; }
        s += b;
        out += (out.empty() ? "" : " / ") + s;
    }
    return out;
}

std::string Get(const char* file, const char* name) {
    AcquireSRWLockExclusive(&g_lock);
    Cache& c = Fresh(file);
    auto v = c.values.find(NameKey(name));
    std::string r = v != c.values.end() ? v->second : "";
    ReleaseSRWLockExclusive(&g_lock);
    if (r.empty()) if (const Entry* e = DefEntry(file, name)) r = e->def;
    return r;
}
std::string Default(const char* file, const char* name) {
    const Entry* e = DefEntry(file, name);
    return e ? e->def : "";
}
}  // namespace cfg

namespace cfg {
// 4.0.0 to 4.1.0 wrote "spawner = false" on a clean install, under a comment of their own. While that comment is still
// above it nobody chose it: turn F10 on and write today's comment, so a "false" set from now on stays.
static void TurnOnOldDefault(const fs::path& ini) {
    FILE* f = _wfopen(ini.c_str(), L"rb");
    if (!f) return;
    std::string s; char b[4096]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    static const char old[] = "# Enable the optional machine menu. Restart after changing this.";
    const size_t at = s.find(old);
    if (at == std::string::npos) return;
    const size_t line = s.find('\n', at);
    if (line == std::string::npos) return;
    const size_t end = std::min(s.find('\n', line + 1), s.size());
    const std::string row = Low(Trim(s.substr(line + 1, end - line - 1)));
    const size_t eq = row.find('=');
    if (eq == std::string::npos || Trim(row.substr(0, eq)) != "spawner" || Trim(row.substr(eq + 1)) != "false") return;
    const std::string eol = s[line - 1] == '\r' ? "\r" : "";
    s.replace(at, end - at, "# The F10 machine menu. Set false to turn it off. Restart after changing this." + eol + "\nspawner = true" + eol);
    fs::path tmp = ini; tmp += L".new";
    f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    const bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
    if (fclose(f) || !ok || !MoveFileExW(tmp.c_str(), ini.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return; }
    g_f10TurnedOn = true;
}
void ReadOptions(const fs::path& game) {
    TurnOnOldDefault(game / "mod_configs" / "mod_loader.ini");
    std::map<std::string,std::string> values;
    ReadInto(game / "mod_configs" / "mod_loader.ini", values);
    auto on = [&](const char* key) {
        auto v = Low(values[key]);
        return v == "true" || v == "yes" || v == "on" || v == "1";
    };
    options = {};
    // F10 is on unless the file says otherwise (4.0.0 to 4.1.0 wrote "spawner = false" on a clean install).
    options.spawner = !values.count("spawner") || on("spawner");
    options.luau = on("extended luau");
    options.keep = !values.count("keep between starts") || on("keep between starts");
    options.developer = on("modder mode");
    if (options.developer) options.testMod = Low(values["test mod"]);
}
const Options& Features() { return options; }
bool ModderMode() { return options.developer; }
}  // namespace cfg
