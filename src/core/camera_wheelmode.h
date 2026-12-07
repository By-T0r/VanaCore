// The wheel zooms in the game's first mouse option as in its third (camera.cpp). Its Config > Misc. 2 mouse option (config 0x42,
// which the keyboard size there sets too) is [[0x1062DACC]+0x44], and FUN_1025C600 is true for its third choice, 2, only. Two of
// its checks keep the wheel from the camera in the others: the window procedure's WM_MOUSEWHEEL goes to the wheel's reader when
// it's true (the menu under the pointer, else the camera's count: wheel_menu_open) and to the mouse as a move when it isn't (the
// menu under the pointer, never the camera), and the zoom reads the count only when it's true. Both call wheel_mode() instead,
// true for 0 as well as 2, so with the first choice too the wheel scrolls the menu under the pointer and zooms everywhere else.
// The option's other uses (which button walks, the left button's camera drag, the edge turn) are left as the game has them.
// camera.cpp includes this inside its anonymous namespace, after patch_wheel()'s helpers; it is no file of its own.
#pragma once

std::uintptr_t g_mouse_option = 0; // where the game keeps its options' pointer ([0x1062DACC]); 0: not found, the checks are the game's

// FUN_1025C600 for 0 and 2. Only eax and the flags change, as with the game's: its callers may keep ecx and edx across it.
__declspec(naked) void wheel_mode()
{
    __asm {
        mov eax, g_mouse_option
        mov eax, [eax]
        test eax, eax
        jz other
        mov eax, [eax + 44h]
        test eax, eax
        jz zooms
        cmp eax, 2
        jne other
    zooms:
        mov eax, 1
        ret
    other:
        xor eax, eax
        ret
    }
}

// The wheel is the camera's in this mouse option (read_zoom, for zoom=distance)
bool wheel_zooms()
{
    if (g_mouse_option == 0)
        return g_game.mouse();
    const auto* options = *reinterpret_cast<const std::uint8_t* const*>(g_mouse_option);
    if (options == nullptr)
        return false;
    const std::int32_t option = *reinterpret_cast<const std::int32_t*>(options + 0x44);
    return option == 0 || option == 2;
}

// The window procedure's WM_MOUSEWHEEL: call mode; test al,al; je move; shr esi,10h; push esi; call reader; add esp,4
constexpr char kWheelMessage[] = "E8 ?? ?? ?? ?? 84 C0 74 14 C1 EE 10 56 E8 ?? ?? ?? ?? 83 C4 04";
constexpr std::ptrdiff_t kWheelReader = 13;
// FUN_1025C600: mov eax,[options]; test eax,eax; je no; cmp dword [eax+44h],2; jne no; mov eax,1; ret
constexpr char kModeCode[] = "A1 ?? ?? ?? ?? 85 C0 74 0C 83 78 44 02 75 06 B8 01 00 00 00 C3";
constexpr std::size_t kModeCodeSize = 21;

// `reader` is the wheel's message reader (patch_wheel's kWheelCalls[1], at its start); the zoom's check needs the zoom found
void patch_wheel_mode(HMODULE module, std::uintptr_t reader)
{
    const std::uintptr_t message = g_found ? scan::find(module, kWheelMessage) : 0;
    const std::uintptr_t mode = message != 0 ? call_target(message) : 0;
    const std::uintptr_t zoom_check = g_game.zoom + kCallMouse;
    const bool ok = mode != 0 && call_target(message + kWheelReader) == reader && call_target(zoom_check) == mode &&
                    scan::find(mode, kModeCodeSize, kModeCode) == mode;
    std::uint8_t call[2][5] = {};
    if (ok) {
        std::memcpy(&g_mouse_option, reinterpret_cast<const void*>(mode + 1), sizeof(std::uint32_t));
        branch(call[0], 0xE8, message, reinterpret_cast<std::uintptr_t>(&wheel_mode));
        branch(call[1], 0xE8, zoom_check, reinterpret_cast<std::uintptr_t>(&wheel_mode));
    }
    if (ok && write_code(message, call[0], sizeof call[0]) && write_code(zoom_check, call[1], sizeof call[1]))
        log::write(L"Camera: the mouse wheel zooms in the game's first mouse option (Config > Misc. 2) as in its third");
    else
        log::write(L"Camera: the game's mouse option check for the wheel wasn't found; the wheel zooms only in its third mouse option");
}
