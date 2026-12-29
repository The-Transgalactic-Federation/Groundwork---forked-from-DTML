// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// For every test program that links mod_dirs.cpp or official.cpp, or loads the real version.dll: the loader's own code moves,
// unpacks and scans what lies below %APPDATA%. Started by hand such a program would do that to the player's own mods.
// The first thing in main(), before anything is loaded:
//
//     own_profile::Require(root);                                       both folders are empty
//     own_profile::Require(root, own_profile::Roaming::prepared);       the caller wrote test files below APPDATA, and this
//                                                                       program stands in root itself
//
// root is a folder that the caller made and named (own_profile.py does it). APPDATA and LOCALAPPDATA are two folders directly in it.
// The player's own folders are refused, and all in them but a folder below the local Temp. Any doubt ends the program with code 97
// and one line without a path; nothing is written, moved or removed.
#pragma once
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace own_profile {
namespace fs = std::filesystem;
enum class Roaming { empty, prepared };
constexpr int kRefused = 97;

// The player's own folders. A test of the rule gives made-up ones.
struct Known {
    std::vector<fs::path> whole; // nothing in these: roaming, LocalLow
    std::vector<fs::path> local; // nothing in these but a folder below Temp
    std::vector<fs::path> home;  // not these themselves, nor a folder round them
};

inline bool Same(std::wstring_view a, std::wstring_view b) {
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}
// Is `path` below `folder`?
inline bool Below(const fs::path& path, const fs::path& folder) {
    const std::wstring_view p = path.native(), f = folder.native();
    return p.size() > f.size() + 1 && p[f.size()] == L'\\' && Same(p.substr(0, f.size()), f);
}
// A full path on a drive, with no other way to write it: no dots, no slashes, no \\?\, nothing that Windows cuts off.
inline bool Plain(const fs::path& path) {
    const std::wstring& s = path.native();
    if (s.size() < 4 || s[1] != L':' || s[2] != L'\\' || s.find_first_of(L"/:", 2) != s.npos || path.lexically_normal().native() != s ||
        !path.has_filename()) {
        return false;
    }
    return std::ranges::none_of(path.relative_path(), [](const fs::path& part) { return part.native().ends_with(L'.') || part.native().ends_with(L' '); });
}
// The name under which Windows opens this folder, "" when it is none.
inline fs::path Opened(const fs::path& path) {
    const HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    std::wstring name(32768, L'\0');
    const DWORD n = GetFinalPathNameByHandleW(file, name.data(), static_cast<DWORD>(name.size()), FILE_NAME_NORMALIZED);
    BY_HANDLE_FILE_INFORMATION info{};
    const bool folder = GetFileInformationByHandle(file, &info) && (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    CloseHandle(file);
    name.resize(n < name.size() ? n : 0);
    return folder && name.starts_with(L"\\\\?\\") ? fs::path(name.substr(4)) : fs::path();
}
// A folder that is reached by its own name: no junction, no link, no short name, no drive that stands for a folder.
inline bool Real(const fs::path& path) { return Plain(path) && Same(Opened(path).native(), path.native()); }

inline bool Players(const fs::path& root, const Known& known) {
    const auto round = [&](const fs::path& p) { return Same(p.native(), root.native()) || Below(p, root); };
    if (known.whole.empty() || known.local.empty() || known.home.empty()) {
        return true; // not known: then it may be
    }
    for (const auto& p : known.home) {
        if (round(p)) return true;
    }
    for (const auto& p : known.whole) {
        if (round(p) || Below(root, p)) return true;
    }
    return std::ranges::any_of(known.local, [&](const fs::path& p) { return round(p) || (Below(root, p) && !Below(root, p / L"Temp")); });
}

// Windows is asked, not the environment. shell32 is fetched here and from System32 only: linked to the program it could bring a
// version.dll that lies beside the program before main() begins.
inline Known Ask() {
    Known known;
    const HMODULE shell = LoadLibraryExW(L"shell32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const HMODULE ole = LoadLibraryExW(L"ole32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Path = HRESULT(WINAPI*)(const GUID&, DWORD, HANDLE, PWSTR*);
    using Free = void(WINAPI*)(void*);
    const auto path = shell ? reinterpret_cast<Path>(reinterpret_cast<void*>(GetProcAddress(shell, "SHGetKnownFolderPath"))) : nullptr;
    const auto free = ole ? reinterpret_cast<Free>(reinterpret_cast<void*>(GetProcAddress(ole, "CoTaskMemFree"))) : nullptr;
    const auto add = [&](std::vector<fs::path>& to, const GUID& id) {
        PWSTR text = nullptr;
        if (!path || !free) return false;
        const bool good = path(id, 0x4000 /* KF_FLAG_DONT_VERIFY */, nullptr, &text) == S_OK && text && Plain(text);
        if (good) {
            to.emplace_back(text);
            if (const fs::path opened = Opened(text); !opened.empty() && !Same(opened.native(), text)) to.push_back(opened);
        }
        free(text);
        return good;
    };
    constexpr GUID profile{0x5E6C858F, 0x0E22, 0x4760, {0x9A, 0xFE, 0xEA, 0x33, 0x17, 0xB6, 0x71, 0x73}};
    constexpr GUID roaming{0x3EB685DB, 0x65F9, 0x4CF6, {0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D}};
    constexpr GUID local{0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};
    constexpr GUID low{0xA520A1A4, 0x1780, 0x4FF6, {0xBD, 0x18, 0x16, 0x73, 0x43, 0xC5, 0xAF, 0x16}};
    return add(known.home, profile) && add(known.whole, roaming) && add(known.whole, low) && add(known.local, local) ? known : Known{};
}

// The variable as Windows and as this module's C library have it, "" when they differ or one has none.
inline fs::path Variable(const wchar_t* name) {
    std::wstring value(32768, L'\0');
    value.resize(GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
    wchar_t* own = nullptr;
    size_t n = 0;
    const bool same = !_wdupenv_s(&own, &n, name) && own && value == own;
    std::free(own);
    return same ? fs::path(value) : fs::path();
}

// Why this program must not go on, nullptr when it may.
inline const char* Refusal(const fs::path& root, Roaming content, const Known& known) {
    const fs::path roaming = Variable(L"APPDATA"), local = Variable(L"LOCALAPPDATA");
    if (!Real(root)) return "the caller named no folder of its own";
    if (Players(root, known)) return "the folder is the player's";
    if (roaming.empty() || local.empty()) return "APPDATA or LOCALAPPDATA is not set, or not the same everywhere";
    if (!Real(roaming) || !Real(local)) return "APPDATA or LOCALAPPDATA is no folder of its own";
    if (!Same(roaming.parent_path().native(), root.native()) || !Same(local.parent_path().native(), root.native()))
        return "APPDATA or LOCALAPPDATA is not in the caller's folder";
    if (Same(roaming.native(), local.native())) return "APPDATA and LOCALAPPDATA are one folder";
    std::error_code ec;
    const bool filled = !fs::is_empty(roaming, ec) || ec;
    if (!fs::is_empty(local, ec) || ec) return "LOCALAPPDATA is not empty";
    if (content == Roaming::empty) return filled ? "APPDATA is not empty" : nullptr;
    std::wstring exe(32768, L'\0');
    exe.resize(GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size())));
    return Same(fs::path(exe).parent_path().native(), root.native()) ? nullptr : "the program does not stand in the caller's folder";
}

inline void Require(const fs::path& root, Roaming content = Roaming::empty) {
    const char* const why = Refusal(root, content, Ask());
    if (!why) return;
    std::printf("REFUSED: %s\n", why);
    std::fflush(stdout);
    ExitProcess(kRefused); // not exit(): nothing of the program or the loader runs any more
}
} // namespace own_profile
