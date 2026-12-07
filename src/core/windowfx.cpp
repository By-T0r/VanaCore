#include "windowfx.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::windowfx {
namespace {

// The effects' length, in the game's ticks, is one global (CatsEyeXI 0x1036A198): a window's frame piece counts its +26h down
// from it as it opens (0x10118FA0 sets it, 0x10119276 counts it down, scale = (length - left) / length), the window draws its
// growing frame and nothing else until it's 0 (0x101176E6 jg to 0x10117812), and a closing one counts +64h down from it,
// shrinking. The game's Config setter writes it (0x10197C8B): the option's value at +30h of the settings, 0 for on, and the
// length 19h (25) for on, 0 for off:
//   mov [ecx+30h],eax; neg eax; sbb eax,eax; and al,0E7h; add eax,19h; mov [length],eax; ret 8
// Faster is a shorter length: everything that reads it scales with it. It's kept at the setting's once a frame (the setter
// writes the game's again whenever the Config changes), and only while it's the option's on.
constexpr char kSetter[] = "89 41 30 F7 D8 1B C0 24 ?? 83 C0 ?? A3 ?? ?? ?? ?? C2 08 00";
constexpr std::ptrdiff_t kAnd = 8;     // and al's byte: the add's negated (the length 0 for off)
constexpr std::ptrdiff_t kTicks = 11;  // add eax's byte: the game's length
constexpr std::ptrdiff_t kLength = 13; // mov [length],eax's address
constexpr float kSpeed[2] = {1.0f, 25.0f};

float g_speed = 1.0f;              // [client] window.effects.speed
bool g_read = false;               // ... read from the settings
bool g_searched = false;           // FFXiMain.dll was looked through
std::int32_t* g_length = nullptr;  // the effects' length; nullptr: not found
std::int32_t g_game = 0;           // the game's own length (ticks)
std::int32_t g_said = 0;           // the length last logged

void find()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t at = scan::find(game, kSetter);
    const auto* code = reinterpret_cast<const std::uint8_t*>(at);
    if (at == 0 || code[kTicks] == 0 || static_cast<std::uint8_t>(code[kAnd] + code[kTicks]) != 0) {
        log::write(L"Window effects: the game's window effects weren't found; [client] window.effects.speed does nothing");
        return;
    }
    std::uint32_t length = 0;
    std::memcpy(&length, code + kLength, sizeof length);
    g_length = reinterpret_cast<std::int32_t*>(static_cast<std::uintptr_t>(length));
    g_game = code[kTicks];
}

} // namespace

void reload(const wchar_t* ini)
{
    wchar_t text[32] = {};
    GetPrivateProfileStringW(L"client", L"window.effects.speed", L"1", text, 32, ini);
    const float speed = std::wcstof(text, nullptr);
    g_speed = std::isfinite(speed) ? std::min(kSpeed[1], std::max(kSpeed[0], speed)) : 1.0f;
    g_read = true;
}

void on_frame(const wchar_t* ini)
{
    if (!g_read && ini != nullptr && ini[0] != L'\0')
        reload(ini);
    if (!g_searched) {
        if (!(g_speed > 1.0f))
            return; // the game's: nothing to change
        find();
    }
    if (g_length == nullptr)
        return;
    const std::int32_t now = *g_length;
    if (now <= 0)
        return; // the game's option off: no effects
    const std::int32_t want = std::max<std::int32_t>(1, static_cast<std::int32_t>(std::lround(static_cast<float>(g_game) / g_speed)));
    if (now == want)
        return;
    *g_length = want;
    if (want != g_said) {
        g_said = want;
        log::write(L"Window effects: windows open and close in %d of the game's ticks, %d its own ([client] window.effects.speed=%g)",
                   want, g_game, g_speed);
    }
}

} // namespace vanacore::windowfx
