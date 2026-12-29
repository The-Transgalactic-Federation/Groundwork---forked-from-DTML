// Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
// What the loader says on screen (kit_notice.cpp): a slip at the top when the game starts ("Groundwork 0.3.0
// loaded - 12 mods"), the first of the notes at the top, and a line at the foot of the main menu beside the game's
// own "Dirt Town by ..." line. kit.cpp puts the call in.
#pragma once
#include <cstdint>

namespace kit::notice {
using LogFn = void (*)(const char*, ...);
// once at start; false when the main menu's foot line is not where it was (then nothing is drawn)
bool Init(std::uint8_t* ib, LogFn log);
void SetBuild(std::uint32_t gimgui, std::uint32_t addText);   // another build's ImGui and AddText (before Init)
// a text for the player, on a second slip below the first when the main menu shows (UTF-8; before the game runs)
void Say(const char* text);
}

// in place of the game's ImDrawList::AddText at the main menu's foot line (same arguments)
extern "C" void KitFooterText(void* dl, void* font, float size, const float* pos, std::uint32_t col, const char* b, const char* e,
                              float wrap, const float* clip);
// for other mods' notes: the screen y in pixels where they start, below the loader's slip; 0 when
// the loader shows nothing at the top
extern "C" float ModLoaderNoticeBottom();
// "1.9.0"
extern "C" const char* ModLoaderVersion();
