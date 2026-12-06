#include "mousewalk.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::mousewalk {
namespace {

// The mouse object's walk drag (CatsEyeXI FUN_10124B80, retail 2026-12 at +0x1264D0; the mouse's state +0x4D 4 while it
// walks). From idle (state 1 or 2) it picks the button: the left (key 0x8B) unless the game's mouse mode (config 0x42,
// Config > Misc. 2) is 2, then the middle (0x96), and turns a drag of that button into a walk. The mode check's je +0Ah skips
// the middle button's two lines; sent back to the function's own exit (the bytes before) instead, a left-button mode leaves
// at once, so the left button never walks; mode 2 goes on to the middle button as before. Nothing has been pushed yet there:
// the exit's pops match.
//   pop edi; pop esi; mov al,1; pop ebx; pop ecx; ret |
//   mov edi,8Bh; xor ebx,ebx; call mode; test al,al; je +0Ah; mov edi,96h; mov ebx,2
constexpr char kWalk[] = "5F 5E B0 01 5B 59 C3 BF 8B 00 00 00 33 DB E8 ?? ?? ?? ?? 84 C0 74 0A BF 96 00 00 00 BB 02 00 00 00";
constexpr std::ptrdiff_t kJump = 22;                  // the je's displacement
constexpr std::uint8_t kGame = 0x0A;                  // je over the middle button's lines (the game's)
constexpr std::uint8_t kOff = static_cast<std::uint8_t>(-(kJump + 1)); // je back to the exit at the pattern's start

bool g_on = false;         // [input] mouse.noleftwalk
bool g_searched = false;   // FFXiMain.dll was looked through
std::uint8_t* g_at = nullptr; // the je's displacement; nullptr: not found

void find()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t found = scan::find(game, kWalk);
    if (found == 0) {
        log::write(L"Mouse walk: the game's left-button walk wasn't found; [input] mouse.noleftwalk does nothing");
        return;
    }
    g_at = reinterpret_cast<std::uint8_t*>(found + kJump);
}

void apply()
{
    const std::uint8_t want = g_on ? kOff : kGame;
    if (g_at == nullptr || *g_at == want)
        return;
    DWORD protect = 0;
    if (!VirtualProtect(g_at, 1, PAGE_EXECUTE_READWRITE, &protect))
        return;
    *g_at = want;
    VirtualProtect(g_at, 1, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), g_at, 1);
    log::write(g_on ? L"Mouse walk: dragging with the left button doesn't walk your character ([input] mouse.noleftwalk=1)"
                    : L"Mouse walk: dragging with the left button walks your character, as the game has it ([input] mouse.noleftwalk=0)");
}

} // namespace

void reload(const wchar_t* ini)
{
    g_on = GetPrivateProfileIntW(L"input", L"mouse.noleftwalk", 0, ini) != 0;
}

void install(const wchar_t* ini)
{
    reload(ini);
}

void on_frame()
{
    if (!g_searched && g_on)
        find();
    apply();
}

} // namespace vanacore::mousewalk
