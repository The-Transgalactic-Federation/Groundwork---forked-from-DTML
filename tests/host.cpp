// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// Tiny integration host with a distinct unsupported build ID. No game code.
//     host.exe ROOT      the folder of the test that it stands in, with version.dll and the test's own app-data folders
#include <windows.h>
#include <cstdio>
#include "../sdk/modloader.h"
#include "own_profile.h"

static const char format[] = "mod: loaded\0, this game reads 2\0abc123def456\0" "0.2.0\0abc123def456\0.";
extern "C" const unsigned char g_reader[], g_reader_a[], g_reader_b[];   // host_reader.asm

int main(int argc, char** argv) {
    own_profile::Require(argc == 2 ? argv[1] : "", own_profile::Roaming::prepared);   // version.dll moves mods as soon as it is loaded
    // The linker keeps what is asked for.
    if (!g_reader[0] || !g_reader_a[0] || !g_reader_b[0]) return 7;
    // Keep the build markers in the same read-only block for the detector.
    fwrite(format, 1, sizeof format, stdout);
    wchar_t file[MAX_PATH];
    if (!GetFullPathNameW(L"version.dll", MAX_PATH, file, nullptr)) return 1;
    auto module = LoadLibraryW(file);
    if (!module) return 2;
    auto version = (const char*(*)())GetProcAddress(module, "ModLoaderVersion");
    if (!version || strcmp(version(), "4.1.8")) return 3;
    auto info = (DWORD (WINAPI*)(LPCWSTR, LPDWORD))GetProcAddress(module, "GetFileVersionInfoSizeW");
    DWORD unused = 0;
    if (!info || !info(file, &unused)) return 4;
    auto api = (MLGetApiFn)GetProcAddress(module, "ModLoaderApi");
    if (!api || api(ML_API_VERSION + 1)) return 5;
    if (GetFileAttributesW(L"check-sdk") != INVALID_FILE_ATTRIBUTES) {
        auto v = MLBind();
        if (!v || v->version != ML_API_VERSION || v->engine || v->luau || !v->Log || !v->Subscribe) return 6;
    }
    // The loader has stepped back: a mod's DLL that asks finds no SDK, as with no loader at all.
    if (GetFileAttributesW(L"check-quiet") != INVALID_FILE_ATTRIBUTES && MLBind()) return 8;
    Sleep(130);
    return 0;
}
