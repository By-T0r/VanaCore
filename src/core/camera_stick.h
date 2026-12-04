// [camera] stick.ramp (camera.cpp): the controller's camera stick turns the camera slowly as it leaves its rest and at its full
// speed stick.ramp seconds on (stick_turn; find_stick, stick_frame). camera.cpp includes this inside its anonymous namespace,
// after camera_walls.h; it is no file of its own.
#pragma once

// The game's camera code asks for its two turning inputs as it starts (FUN_1001EC70): push 6; push 3Fh; call input; fstp
// [esp+24h]; push 7; push 3Fh; call input (across, then up and down: -1 to 1 each). The input (FUN_10123570) gives the larger
// of an action's two readers, from a table (mov ecx,[eax*8+table] at +4Dh: the controller's first, then the keys' and the
// mouse's). The controller's is the stick as the game keeps it, a byte about 80h, times 1/128: push ecx; mov ecx,[pad]; xor
// eax,eax; mov al,[ecx+250h] (251h up and down). So a stick pushed right over turns the camera at its full speed from the
// first frame ("gradual speed-up" asked for 2026-12-04, as other games' aiming has it). With stick.ramp the two calls go
// through stick_turn(), which gives the stick's part kStickStart of it as the stick leaves its rest, rising to all of it
// stick.ramp seconds on; the keys' and the mouse's turning (whenever the game's answer isn't the stick's own) pass as they are.
constexpr std::ptrdiff_t kStickCalls[2] = {-0x820, -0x813}; // the two calls (E8), from the zoom's start
constexpr std::uint8_t kStickAction[2] = {6, 7};            // the actions they ask for: across, up and down
constexpr std::ptrdiff_t kStickTable = 0x4D;                // in the input: 8B 0C C5, then the table
constexpr std::ptrdiff_t kStickByte = 9;                    // in a controller's reader: 8A 81 50 02 00 00 (51 up and down)
constexpr float kStickRest = 0.1f;                          // the stick within this of its middle is at rest
constexpr float kStickStart = 0.25f;                        // the share of the stick's turning as it leaves its rest
constexpr float kStickRamp[2] = {0.0f, 3.0f};               // stick.ramp: seconds (0: the game's, full speed at once)

using StickInputFn = float(__cdecl*)(int group, int action);
using StickPadFn = float(__cdecl*)();
std::uintptr_t g_stick_site[2] = {};  // the two calls
StickInputFn g_stick_input = nullptr; // the game's input (nullptr: not found)
StickPadFn g_stick_pad[2] = {};       // the controller's readers: across, up and down
bool g_stick_searched = false;
bool g_stick_failed = false;          // a call couldn't be changed: not tried again
bool g_stick_patched = false;         // the calls go through stick_turn()
ULONGLONG g_stick_since = 0;          // when the stick left its rest (0: at rest)
float g_stick_share = 1.0f;           // the share of the stick's turning this frame

// The camera code's two calls for its turning inputs: the game's answer, the stick's own made smaller while it ramps up
float __cdecl stick_turn(int group, int action)
{
    const float value = g_stick_input(group, action);
    const float ramp = g_settings.stick_ramp;
    if (!(ramp > 0.0f))
        return value;
    const int axis = action == kStickAction[0] ? 0 : 1;
    if (axis == 0) { // (asked for first each frame: the share for both)
        const ULONGLONG now = GetTickCount64();
        if (std::fabs(g_stick_pad[0]()) < kStickRest && std::fabs(g_stick_pad[1]()) < kStickRest)
            g_stick_since = 0;
        else if (g_stick_since == 0)
            g_stick_since = now;
        const float along = g_stick_since != 0 ? static_cast<float>(now - g_stick_since) / (ramp * 1000.0f) : 0.0f;
        g_stick_share = kStickStart + (1.0f - kStickStart) * std::min(along, 1.0f);
    }
    return value == g_stick_pad[axis]() ? value * g_stick_share : value;
}

// The two calls, the game's input they call and the controller's readers in its table, each where the game's code is as it
// should be (another build's, or a call something else took: stick.ramp does nothing, said once)
void find_stick()
{
    g_stick_searched = true;
    std::uintptr_t input = 0;
    bool ok = g_game.zoom != 0;
    for (int i = 0; i < 2 && ok; ++i) {
        const std::uintptr_t site = g_game.zoom + kStickCalls[i];
        const auto* code = reinterpret_cast<const std::uint8_t*>(site);
        ok = code[-4] == 0x6A && code[-3] == kStickAction[i] && code[-2] == 0x6A && code[-1] == 0x3F && code[0] == 0xE8 &&
             (i == 0 || call_target(site) == input);
        input = ok ? call_target(site) : 0;
        g_stick_site[i] = site;
    }
    const auto* reader = reinterpret_cast<const std::uint8_t*>(input);
    ok = ok && reader[kStickTable] == 0x8B && reader[kStickTable + 1] == 0x0C && reader[kStickTable + 2] == 0xC5;
    for (int i = 0; i < 2 && ok; ++i) {
        std::uint32_t table = 0, pad = 0;
        std::memcpy(&table, reader + kStickTable + 3, sizeof table);
        std::memcpy(&pad, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(table) + kStickAction[i] * 8u), sizeof pad);
        const std::uint8_t byte[6] = {0x8A, 0x81, static_cast<std::uint8_t>(0x50 + i), 0x02, 0x00, 0x00};
        ok = pad != 0 && std::memcmp(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(pad) + kStickByte), byte, sizeof byte) == 0;
        g_stick_pad[i] = reinterpret_cast<StickPadFn>(static_cast<std::uintptr_t>(pad));
    }
    if (!ok) {
        log::write(L"Camera: couldn't find the game's camera stick in FFXiMain.dll; [camera] stick.ramp does nothing");
        return;
    }
    g_stick_input = reinterpret_cast<StickInputFn>(input);
}

// Each frame: the two calls through stick_turn() while stick.ramp is set and a character is in the world, else straight to the
// game's input again
void stick_frame(bool world)
{
    const bool on = world && g_settings.stick_ramp > 0.0f;
    if (on == g_stick_patched || !g_found)
        return;
    if (!g_stick_searched)
        find_stick();
    if (g_stick_input == nullptr || g_stick_failed)
        return;
    const std::uintptr_t to = on ? reinterpret_cast<std::uintptr_t>(&stick_turn) : reinterpret_cast<std::uintptr_t>(g_stick_input);
    for (const std::uintptr_t site : g_stick_site) {
        std::uint8_t call[5];
        branch(call, 0xE8, site, to);
        if (!write_code(site, call, sizeof call)) {
            log::write(L"Camera: couldn't change the game's camera stick; [camera] stick.ramp does nothing");
            g_stick_failed = true; // (a call already changed stays as it is: either way it ends in the game's input)
            return;
        }
    }
    g_stick_patched = on;
    g_stick_since = 0;
    if (on)
        log::write(L"Camera: the controller's camera stick turns the camera at %g of its speed at first, all of it %g s on "
                   L"([camera] stick.ramp)",
                   kStickStart, g_settings.stick_ramp);
}
