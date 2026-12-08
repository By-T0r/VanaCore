#include "pollogin.hpp"

#include <wincred.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

#include "imports.hpp"
#include "input.hpp"
#include "log.hpp"
#include "settings.hpp"

#pragma comment(lib, "advapi32.lib")

namespace vanacore::pollogin {
namespace {

// app.dll (PlayOnline Viewer 1.18.15f, US), as offsets from its base. Checked before use (the count method's bytes, each
// object's class), so another build ends the login with a line rather than reading the wrong things.
// - the member list's adapter (what PlayOnline's list control draws from): its class's methods, the item count the ninth.
//   +0x18 the list control, +0x1C/+0x20 a vector whose first item points at the member list
// - the member list: its class, then a vector of members (+0x4 begin, +0x8 end), in the order the screen shows them
// - the list control: +0x236 the row the cursor is on (a 16-bit number)
constexpr std::uintptr_t kAdapterClass = 0x46D54C;
constexpr std::uintptr_t kListClass = 0x46D5C8;
constexpr std::uintptr_t kCount = 0x141E31;
constexpr int kCountSlot = 9;
constexpr std::uint8_t kCountBytes[] = {0x8B, 0x41, 0x20, 0x8B, 0x51, 0x1C, 0x2B, 0xC2};
constexpr std::ptrdiff_t kAdapterControl = 0x18, kAdapterLists = 0x1C, kListBegin = 0x4, kListEnd = 0x8, kControlRow = 0x236;

// Connect to PlayOnline (the Square Enix password's dialog, CLoginConnectionEthernetSqexFrame), and what its Connect
// button runs (app.dll+0x133187, from its listener's first button, +0x130544), done here with the slot's password in
// place of the dialog's field:
// - the dialog's "button pressed" method (+0x1F4), and Save Login Information as its checkbox stands (kKeepLogin)
// - the password hashed as PlayOnline hashes it (app.dll+0x133960): polcore's SHA-1 of its characters (each a byte),
//   then of that as 40 lowercase hex digits and "playonline"
// - the member's Square Enix ID as polcore takes it (kCopyId, from the login data's +0x5358, at most 16 characters)
// - polcore's sign-in (its table +0x1778): 1 (no One-Time Password), the ID, the hash, "" (the One-Time Password)
// - the dialog's state (+0x2A8): +0x10 = 0, then +0x8 = 3, the connection's next step
constexpr std::uintptr_t kDialogNow = 0x62BF98;       // the login's connection dialog now (0 when none)
constexpr std::uintptr_t kSqexDialogClass = 0x4670C8; // its class's methods
constexpr std::uintptr_t kPolcore = 0x69BEA0;         // polcore's table of functions (each __cdecl)
constexpr std::uintptr_t kSequence = 0x62C084;        // the login sequence
constexpr std::uintptr_t kLoginData = 0x139AEC;       // the sequence's login data (__thiscall)
constexpr std::uintptr_t kCopyId = 0x141042;          // (out, kept): the ID from how the login data keeps it
constexpr std::uintptr_t kKeepLogin = 0x13C92E;       // (checked): Save Login Information
constexpr std::uintptr_t kFieldOn = 0x28A012;         // a field takes input (__thiscall): the One-Time Password's is on
constexpr std::uintptr_t kMayGo = 0x12FC88, kSetHold = 0x132B52, kSetNext = 0x1328B4; // the state's (__thiscall)
constexpr std::uintptr_t kSalt = 0x468CF0, kHexDigits = 0x56A324;
constexpr std::ptrdiff_t kHashStart = 0x176C, kHashAdd = 0x1770, kHashEnd = 0x1774, kSignIn = 0x1778;
constexpr std::ptrdiff_t kDialogOtp = 0x280, kDialogKeep = 0x284, kDialogState = 0x2A8, kDialogPressed = 0x1F4;
constexpr std::ptrdiff_t kCheckModel = 0x214, kCheckedSlot = 0x28, kKeptId = 0x5358, kKeptIdSize = 0x11;

// The code above as this app.dll has it, checked before any of it is called: each spot's bytes (as app.dll's file has
// them at its preferred base; a spot's address in them, if any, at `fixed` and moved back from where app.dll is loaded)
struct Spot {
    std::uintptr_t at = 0;
    std::uint8_t bytes[16] = {};
    std::size_t size = 0;
    std::ptrdiff_t fixed = -1;
};
constexpr std::uintptr_t kFileBase = 0x10000000;
constexpr Spot kConnectSpots[] = {
    // the listener's first button: pressed, Save Login Information, Connect
    {0x1304BB, {0x8D, 0x8F, 0x88, 0xFD, 0xFF, 0xFF, 0x8B, 0x01, 0xFF, 0x90, 0xF4, 0x01, 0x00, 0x00}, 14},
    {0x130544, {0x8B, 0x47, 0x0C, 0x8B, 0x88, 0x14, 0x02, 0x00, 0x00, 0x8B, 0x01, 0xFF, 0x50, 0x28}, 14},
    {0x130552, {0x0F, 0xB6, 0xC0, 0x50, 0xE8, 0xD3, 0xC3, 0x00, 0x00, 0x59, 0x8D, 0x8F, 0x88, 0xFD, 0xFF, 0xFF}, 16},
    {0x130562, {0xE8, 0x20, 0x2C, 0x00, 0x00}, 5},
    // Connect: the One-Time Password's field, the ID, sign-in, the state
    {0x1331F0, {0x8B, 0x8E, 0x80, 0x02, 0x00, 0x00, 0xE8, 0x17, 0x6E, 0x15, 0x00, 0x84, 0xC0}, 13},
    {0x1332A8, {0x8B, 0x0D, 0x84, 0xC0, 0x62, 0x10, 0xE8, 0x39, 0x68, 0x00, 0x00, 0x05, 0x58, 0x53, 0x00, 0x00}, 16, 2},
    {0x1332B8, {0x50, 0x8D, 0x45, 0xD4, 0x50, 0xE8, 0x80, 0xDD, 0x00, 0x00}, 10},
    {0x13331D, {0xA1, 0xA0, 0xBE, 0x69, 0x10, 0x57, 0xFF, 0x90, 0x78, 0x17, 0x00, 0x00}, 12, 1},
    {0x13335F, {0xE8, 0x24, 0xC9, 0xFF, 0xFF}, 5},
    {0x133368, {0x53, 0x8D, 0x8E, 0xA8, 0x02, 0x00, 0x00, 0xE8, 0xDE, 0xF7, 0xFF, 0xFF, 0x6A, 0x03, 0x8D, 0x8E}, 16},
    {0x13337C, {0xE8, 0x33, 0xF5, 0xFF, 0xFF}, 5},
    // the hash
    {0x1339A0, {0xA1, 0xA0, 0xBE, 0x69, 0x10, 0xFF, 0x90, 0x6C, 0x17, 0x00, 0x00}, 11, 1},
    {0x1339F6, {0xA1, 0xA0, 0xBE, 0x69, 0x10, 0xFF, 0x90, 0x70, 0x17, 0x00, 0x00}, 11, 1},
    {0x133A18, {0xA1, 0xA0, 0xBE, 0x69, 0x10, 0x57, 0xFF, 0x90, 0x74, 0x17, 0x00, 0x00}, 12, 1},
    {0x133A47, {0x8A, 0x80, 0x24, 0xA3, 0x56, 0x10}, 6, 2},
    {0x133A81, {0x6A, 0x0A, 0x8D, 0x85, 0x68, 0xFF, 0xFF, 0xFF, 0x68, 0xF0, 0x8C, 0x46, 0x10}, 13, 9},
};

constexpr ULONGLONG kStepMs = 250;    // between keys: each is taken at PlayOnline's next frame, then drawn
constexpr ULONGLONG kShownMs = 500;   // the member list counts as on screen while it was drawn this recently
constexpr ULONGLONG kSettleMs = 700;  // the member list on screen this long before its first key (a key while it comes in is lost)
constexpr ULONGLONG kOpenMs = 4000;   // an Enter on a member that didn't take: sent again after this (the list fades out slower than 1.5 s)
constexpr ULONGLONG kLoginMs = 800;   // after the member list has gone: Log In (the Login Information page's first)
constexpr ULONGLONG kFadeMs = 700;    // the password's software keyboard fading in, or out: keys meanwhile are lost
constexpr ULONGLONG kCharMs = 30;    // between the password's characters: one a frame or two (PlayOnline runs at about 60)
constexpr ULONGLONG kKeyMs = 150;     // a key that moves nothing on screen (the Enter after the last character, Connect after Down)
constexpr ULONGLONG kGiveUpMs = 60000; // the member list never seen for this long after the first PlayOnline frame: off
constexpr ULONGLONG kDialogMs = 6000;  // Connect to PlayOnline not seen this long after Log In: its keys instead
constexpr int kMostKeys = 60;

enum class Stage { Off, Patch, WaitList, Move, Opened, Prompt, Keyboard, Typed, Closed, Connect, Done };

using CountFn = int(__thiscall*)(void* self);

int g_slot = 0; // [client] retail.slot: 1 the first member
Stage g_stage = Stage::Off;
std::uintptr_t g_base = 0;
CountFn g_count = nullptr;
void* volatile g_adapter = nullptr; // the member list's adapter, as it was last drawn
volatile ULONGLONG g_drawn = 0;     // when
ULONGLONG g_since = 0, g_last_key = 0;
int g_keys = 0, g_enters = 0;
HWND g_window = nullptr;
std::wstring g_typing; // the password while it's typed, a character a frame (zeroed after)
std::size_t g_typed = 0;
bool g_by_keys = false;      // Connect to PlayOnline by its keys (the software keyboard), not called
ULONGLONG g_dialog_seen = 0; // when Connect to PlayOnline was first seen

// The mouse held still for PlayOnline while it logs in: a mouse that moves over PlayOnline puts it in mouse mode, where
// it takes no keys till a cursor key brings its keyboard cursor back, and the keys posted to it went nowhere. Its
// GetCursorPos (app.dll's, pol.exe's) answers where the mouse was when the login started, till it's done.
using CursorFn = BOOL(WINAPI*)(LPPOINT point);
CursorFn g_app_cursor = nullptr, g_pol_cursor = nullptr;
std::atomic<bool> g_hold{false};
POINT g_held{};
std::atomic<bool> g_have_held{false};

BOOL held_cursor(CursorFn real, LPPOINT point)
{
    if (!g_hold.load(std::memory_order_relaxed) || point == nullptr)
        return real(point);
    if (!g_have_held.load(std::memory_order_acquire)) {
        POINT now{};
        if (!real(&now))
            return FALSE;
        g_held = now;
        g_have_held.store(true, std::memory_order_release);
    }
    *point = g_held;
    return TRUE;
}

BOOL WINAPI app_cursor(LPPOINT point)
{
    return held_cursor(g_app_cursor, point);
}

BOOL WINAPI pol_cursor(LPPOINT point)
{
    return held_cursor(g_pol_cursor, point);
}

// The rest of PlayOnline's mouse kept from it too while it logs in, from the member list on: a hand moved over a member or a
// button picked that one, and the keys after went to the wrong place. Its DirectInput mouse reads nothing (input.cpp, as
// while the game window's frame is pressed), and its window's mouse messages are dropped (its window procedure, wrapped
// once and passing everything on after).
WNDPROC g_window_proc = nullptr;
bool g_wide = false;
std::atomic<bool> g_mouse_off{false};

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (g_mouse_off.load(std::memory_order_relaxed) && ((message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) ||
                                                         message == WM_MOUSEHOVER || message == WM_MOUSELEAVE))
        return 0;
    return g_wide ? CallWindowProcW(g_window_proc, window, message, wparam, lparam)
                  : CallWindowProcA(g_window_proc, window, message, wparam, lparam);
}

HWND pol_window();

void mouse_off(bool off)
{
    if (off == g_mouse_off.load(std::memory_order_relaxed))
        return;
    if (const HWND window = pol_window(); off && window != nullptr && g_window_proc == nullptr) {
        g_wide = IsWindowUnicode(window) != FALSE;
        g_window_proc = reinterpret_cast<WNDPROC>(g_wide ? SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&window_proc))
                                                         : SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&window_proc)));
    }
    g_mouse_off.store(off, std::memory_order_relaxed);
    input::frame_press(off);
}

// VanaCore App's AUTO START starts the next PlayOnline once this one's login is over: settings::folder()'s
// vanacore.<pid>.login says "working" from the start and "done" once it's over, however it ended (settings.cpp's sweep
// takes it out once this process has gone)
void mark(const char* state)
{
    if (settings::folder().empty())
        return;
    const std::wstring path = settings::folder() + L"\\vanacore." + std::to_wstring(GetCurrentProcessId()) + L".login";
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    DWORD written = 0;
    WriteFile(file, state, static_cast<DWORD>(std::strlen(state)), &written, nullptr);
    CloseHandle(file);
}

void finish(const wchar_t* why)
{
    log::write(L"PlayOnline login (slot %d): %ls", g_slot, why);
    g_stage = Stage::Done;
    g_hold.store(false, std::memory_order_relaxed);
    mouse_off(false);
    SecureZeroMemory(g_typing.data(), g_typing.size() * sizeof(wchar_t));
    g_typing.clear();
    mark("done");
}

// The adapter's item count, as PlayOnline asks it each time it draws the list: whose list is on screen, and when
int __fastcall count_hook(void* self, void* /*edx*/)
{
    g_adapter = self;
    g_drawn = GetTickCount64();
    return g_count(self);
}

bool readable(std::uintptr_t address, std::size_t size)
{
    MEMORY_BASIC_INFORMATION info{};
    if (address == 0 || VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof info) == 0)
        return false;
    const DWORD ok = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE;
    return info.State == MEM_COMMIT && (info.Protect & ok) != 0 && (info.Protect & PAGE_GUARD) == 0 &&
           address + size <= reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
}

template <typename T>
bool read(std::uintptr_t address, T& out)
{
    if (!readable(address, sizeof(T)))
        return false;
    std::memcpy(&out, reinterpret_cast<const void*>(address), sizeof(T));
    return true;
}

// The member list's adapter's count method taken over (its class's table, in app.dll's read-only data), after checking it
bool patch()
{
    const HMODULE app = GetModuleHandleW(L"app.dll");
    if (app == nullptr) {
        finish(GetModuleHandleW(L"appEU.dll") != nullptr ? L"not for the EU PlayOnline yet; PlayOnline asks as usual"
                                                          : L"app.dll isn't loaded; PlayOnline asks as usual");
        return false;
    }
    g_base = reinterpret_cast<std::uintptr_t>(app);
    auto* slot = reinterpret_cast<std::uintptr_t*>(g_base + kAdapterClass) + kCountSlot;
    std::uintptr_t now = 0;
    if (!read(reinterpret_cast<std::uintptr_t>(slot), now) || now != g_base + kCount || !readable(now, sizeof kCountBytes) ||
        std::memcmp(reinterpret_cast<const void*>(now), kCountBytes, sizeof kCountBytes) != 0) {
        finish(L"this PlayOnline's member list isn't the one VanaCore knows (app.dll 1.18.15f); PlayOnline asks as usual");
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) {
        finish(L"the member list couldn't be watched; PlayOnline asks as usual");
        return false;
    }
    g_count = reinterpret_cast<CountFn>(now);
    *slot = reinterpret_cast<std::uintptr_t>(&count_hook);
    VirtualProtect(slot, sizeof *slot, old, &old);
    // (without them the login goes on: the mouse kept off PlayOnline's window meanwhile is all it needs)
    const bool app_held = imports::hook(app, "USER32.dll", "GetCursorPos", &app_cursor, g_app_cursor);
    const bool pol_held = imports::hook(GetModuleHandleW(nullptr), "USER32.dll", "GetCursorPos", &pol_cursor, g_pol_cursor);
    if (!app_held || !pol_held)
        log::write(L"PlayOnline login (slot %d): PlayOnline's mouse couldn't be held still; keep the mouse off its window", g_slot);
    g_hold.store(true, std::memory_order_relaxed);
    return true;
}

// The member list on screen now: how many members, the row its cursor is on. False when it isn't (or isn't as expected).
bool member_list(int& count, int& row)
{
    if (GetTickCount64() - g_drawn > kShownMs)
        return false;
    const auto adapter = reinterpret_cast<std::uintptr_t>(g_adapter);
    std::uintptr_t control = 0, lists = 0, list = 0, list_class = 0, begin = 0, end = 0;
    std::int16_t at = 0;
    if (!read(adapter + kAdapterControl, control) || !read(adapter + kAdapterLists, lists) || !read(lists, list) ||
        !read(list, list_class) || list_class != g_base + kListClass || !read(list + kListBegin, begin) ||
        !read(list + kListEnd, end) || end < begin || !read(control + kControlRow, at))
        return false;
    count = static_cast<int>((end - begin) / sizeof(std::uintptr_t));
    row = at;
    return true;
}

HWND pol_window()
{
    if (g_window != nullptr && IsWindow(g_window))
        return g_window;
    g_window = nullptr;
    EnumWindows([](HWND window, LPARAM) -> BOOL { // (this process's: another PlayOnline may run beside it)
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        wchar_t name[64] = {};
        if (process != GetCurrentProcessId() || GetClassNameW(window, name, 64) == 0 || std::wcscmp(name, L"PlayOnlineUS") != 0)
            return TRUE;
        g_window = window;
        return FALSE;
    }, 0);
    return g_window;
}

// A key pressed and let go, as the keyboard sends it (PlayOnline takes keys from its window's messages)
void press(UINT key)
{
    const HWND window = pol_window();
    if (window == nullptr)
        return;
    const UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC);
    const bool extended = key == VK_UP || key == VK_DOWN;
    const LPARAM down = 1 | (static_cast<LPARAM>(scan) << 16) | (extended ? 1 << 24 : 0);
    PostMessageW(window, WM_KEYDOWN, key, down);
    PostMessageW(window, WM_KEYUP, key, down | (static_cast<LPARAM>(3) << 30));
    g_last_key = GetTickCount64();
    ++g_keys;
}

// The slot's password from Windows Credential Manager (what VanaCore App saved), or false
bool slot_password(std::wstring& password)
{
    const std::wstring target = L"VanaCore/PlayOnline/slot " + std::to_wstring(g_slot);
    PCREDENTIALW found = nullptr;
    if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &found))
        return false;
    password.assign(reinterpret_cast<const wchar_t*>(found->CredentialBlob), found->CredentialBlobSize / sizeof(wchar_t));
    SecureZeroMemory(found->CredentialBlob, found->CredentialBlobSize);
    CredFree(found);
    return !password.empty();
}

// The member list: the cursor taken to the slot's row, one key at a time (each read back after it's drawn), then Enter
void move(ULONGLONG now)
{
    int count = 0, row = 0;
    if (!member_list(count, row) || now - g_last_key < kStepMs || (g_keys == 0 && now - g_since < kSettleMs))
        return;
    if (g_slot > count) {
        finish((L"PlayOnline lists " + std::to_wstring(count) + L" members, not " + std::to_wstring(g_slot) +
                L"; PlayOnline asks as usual").c_str());
        return;
    }
    if (g_keys >= kMostKeys) {
        finish(L"the cursor didn't reach the member; PlayOnline asks as usual");
        return;
    }
    if (g_keys == 0 && row == g_slot - 1) { // (a cursor key first: one in mouse mode only brings the keyboard's cursor back)
        press(row + 1 < count ? VK_DOWN : VK_UP);
        return;
    }
    if (row == g_slot - 1) {
        press(VK_RETURN);
        ++g_enters;
        g_stage = Stage::Opened;
        g_since = now;
        log::write(L"PlayOnline login (slot %d): member %d of %d opened", g_slot, g_slot, count);
        return;
    }
    press(row < g_slot - 1 ? VK_DOWN : VK_UP);
}

// The Login Information page: once the member list has gone, Log In (its first button, where its cursor starts)
void opened(ULONGLONG now)
{
    int count = 0, row = 0;
    if (member_list(count, row)) { // still the list: the Enter didn't take
        if (now - g_since >= kOpenMs) {
            if (g_enters >= 3) {
                finish(L"the member didn't open; PlayOnline asks as usual");
                return;
            }
            g_stage = Stage::Move;
        }
        return;
    }
    if (now - g_drawn < kLoginMs || now - g_last_key < kLoginMs)
        return;
    press(VK_RETURN);
    g_stage = Stage::Prompt;
    g_since = now;
    log::write(L"PlayOnline login (slot %d): Log In", g_slot);
}

// The next character of the password, as the keyboard's characters reach PlayOnline (any letter, case or symbol as it
// is). One a frame: PlayOnline takes about one key a frame, and of several posted at once it keeps only some.
void type_next()
{
    if (const HWND window = pol_window(); window != nullptr && g_typed < g_typing.size())
        PostMessageW(window, WM_CHAR, g_typing[g_typed], 1);
    ++g_typed;
    g_last_key = GetTickCount64();
}

// This app.dll's Connect is the one kConnectSpots describes
bool connect_known()
{
    for (const Spot& spot : kConnectSpots) {
        std::uint8_t live[16] = {};
        if (!readable(g_base + spot.at, spot.size))
            return false;
        std::memcpy(live, reinterpret_cast<const void*>(g_base + spot.at), spot.size);
        if (spot.fixed >= 0) {
            std::uint32_t address = 0;
            std::memcpy(&address, live + spot.fixed, sizeof address);
            address = address - static_cast<std::uint32_t>(g_base) + static_cast<std::uint32_t>(kFileBase);
            std::memcpy(live + spot.fixed, &address, sizeof address);
        }
        if (std::memcmp(live, spot.bytes, spot.size) != 0)
            return false;
    }
    return readable(g_base + kSalt, 11) && readable(g_base + kHexDigits, 16) &&
           std::memcmp(reinterpret_cast<const void*>(g_base + kSalt), "playonline", 11) == 0 &&
           std::memcmp(reinterpret_cast<const void*>(g_base + kHexDigits), "0123456789abcdef", 16) == 0;
}

// Connect to PlayOnline on screen now (the Square Enix password's), or 0
std::uintptr_t connect_dialog()
{
    std::uintptr_t dialog = 0, methods = 0;
    if (!read(g_base + kDialogNow, dialog) || !read(dialog, methods) || methods != g_base + kSqexDialogClass)
        return 0;
    return dialog;
}

// The dialog's One-Time Password takes input: the account has one
bool otp_on(std::uintptr_t dialog)
{
    std::uintptr_t field = 0;
    if (!read(dialog + kDialogOtp, field) || !readable(field, 0x100))
        return true; // (as if it had: the keys, which leave the One-Time Password to the player)
    return reinterpret_cast<bool(__thiscall*)(std::uintptr_t)>(g_base + kFieldOn)(field);
}

// Connect pressed as its button does, with the slot's password (see kConnectSpots). False, with nothing done, when what
// it needs isn't there.
bool connect(std::uintptr_t dialog, const std::wstring& password)
{
    std::uintptr_t table = 0, sequence = 0, keep = 0, keep_model = 0, keep_methods = 0, methods = 0;
    if (!read(g_base + kPolcore, table) || !readable(table + kHashStart, kSignIn - kHashStart + 4) ||
        !read(g_base + kSequence, sequence) || sequence == 0 || !read(dialog, methods) ||
        !readable(methods + kDialogPressed, 4) || !read(dialog + kDialogKeep, keep) ||
        !read(keep + kCheckModel, keep_model) || !read(keep_model, keep_methods) || !readable(keep_methods + kCheckedSlot, 4))
        return false;
    const auto* kept = reinterpret_cast<std::uint8_t*(__thiscall*)(std::uintptr_t)>(g_base + kLoginData)(sequence) + kKeptId;
    std::int8_t id_size = 0;
    if (!read(reinterpret_cast<std::uintptr_t>(kept) + kKeptIdSize, id_size) || id_size < 1 || id_size > 16)
        return false;

    const auto at = [table](std::ptrdiff_t offset) { return *reinterpret_cast<void* const*>(table + offset); };
    const auto start = reinterpret_cast<void(__cdecl*)(void* state)>(at(kHashStart));
    const auto add = reinterpret_cast<void(__cdecl*)(void* state, const void* data, int size)>(at(kHashAdd));
    const auto end = reinterpret_cast<void(__cdecl*)(void* out, void* state)>(at(kHashEnd));
    const auto sign_in = reinterpret_cast<void(__cdecl*)(int how, const char* id, const std::uint8_t* hash, const char* otp)>(at(kSignIn));

    // the button pressed, Save Login Information as it stands
    reinterpret_cast<void(__thiscall*)(std::uintptr_t)>(*reinterpret_cast<std::uintptr_t*>(methods + kDialogPressed))(dialog);
    const bool checked =
        reinterpret_cast<bool(__thiscall*)(std::uintptr_t)>(*reinterpret_cast<std::uintptr_t*>(keep_methods + kCheckedSlot))(keep_model);
    reinterpret_cast<void(__cdecl*)(int)>(g_base + kKeepLogin)(checked ? 1 : 0);

    alignas(16) std::uint8_t state[0x200] = {}; // (PlayOnline's own is 0x70)
    std::uint8_t hash[20] = {};
    start(state);
    for (const wchar_t c : password) {
        const auto byte = static_cast<std::uint8_t>(c);
        add(state, &byte, 1);
    }
    end(hash, state);
    start(state);
    const auto* digits = reinterpret_cast<const char*>(g_base + kHexDigits);
    for (const std::uint8_t byte : hash) {
        const char pair[2] = {digits[byte >> 4], digits[byte & 0xF]};
        add(state, pair, 2);
    }
    add(state, reinterpret_cast<const void*>(g_base + kSalt), 10);
    end(hash, state);

    char id[32] = {};
    reinterpret_cast<void(__cdecl*)(char* out, const std::uint8_t* kept)>(g_base + kCopyId)(id, kept);
    id[16] = '\0';
    const char otp[8] = {};
    sign_in(1, id, hash, otp);
    SecureZeroMemory(state, sizeof state);
    SecureZeroMemory(hash, sizeof hash);
    SecureZeroMemory(id, sizeof id);

    const std::uintptr_t steps = dialog + kDialogState;
    if (reinterpret_cast<bool(__cdecl*)()>(g_base + kMayGo)())
        reinterpret_cast<void(__thiscall*)(std::uintptr_t, int)>(g_base + kSetHold)(steps, 0);
    reinterpret_cast<void(__thiscall*)(std::uintptr_t, int)>(g_base + kSetNext)(steps, 3);
    return true;
}

// Connect to PlayOnline, once it's on screen (kFadeMs after it's first seen), to call its Connect: 0 while it's coming,
// and 0 with g_by_keys set when it can't be called (another dialog or app.dll, a One-Time Password, the dialog never
// seen): the keys instead. One try.
std::uintptr_t dialog_to_call(ULONGLONG now)
{
    const std::uintptr_t dialog = connect_dialog();
    if (dialog == 0) {
        if (now - g_since >= kDialogMs) {
            g_by_keys = true;
            log::write(L"PlayOnline login (slot %d): Connect to PlayOnline isn't the dialog VanaCore knows; the password typed", g_slot);
        }
        return 0;
    }
    if (g_dialog_seen == 0)
        g_dialog_seen = now;
    if (now - g_dialog_seen < kFadeMs)
        return 0;
    g_by_keys = true;
    if (otp_on(dialog)) {
        log::write(L"PlayOnline login (slot %d): the account has a One-Time Password; the password typed", g_slot);
        return 0;
    }
    if (!connect_known()) {
        log::write(L"PlayOnline login (slot %d): this PlayOnline's Connect isn't the one VanaCore knows (app.dll 1.18.15f); the password typed", g_slot);
        return 0;
    }
    return dialog;
}

// The password prompt (Connect to PlayOnline), its cursor on Square Enix Password as Log In by key leaves it:
// - Prompt: Enter opens the password's software keyboard (its cursor on its keys)
// - Keyboard, once it has faded in: the password typed, a character a frame (the keyboard's cursor moves to its line of
//   text as it's typed)
// - Typed: Enter on that line takes it and closes the keyboard; the cursor is back on the password
// - Closed, once it has faded out: Down, to Connect (One-Time Password and the checkbox are passed over while the
//   One-Time Password is greyed)
// - Connect: Enter. With a One-Time Password the Down is on it instead, and the Enter opens its keyboard for the player.
void prompt(Stage stage, ULONGLONG now)
{
    const ULONGLONG wait = stage == Stage::Typed || stage == Stage::Connect ? kKeyMs
                           : stage == Stage::Keyboard && g_typed > 0       ? kCharMs
                                                                          : kFadeMs;
    if (now - g_since < kLoginMs || now - g_last_key < wait)
        return;
    switch (stage) {
    case Stage::Prompt: {
        std::uintptr_t dialog = 0;
        if (!g_by_keys && (dialog = dialog_to_call(now)) == 0 && !g_by_keys)
            return; // (the dialog still coming)
        std::wstring password;
        if (!slot_password(password)) {
            finish(L"no password saved for this slot (VanaCore App: the profile's PlayOnline slot); PlayOnline asks for it");
            return;
        }
        const bool connected = dialog != 0 && connect(dialog, password);
        SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));
        if (connected) {
            finish(L"Connect called with the slot's password");
            return;
        }
        if (dialog != 0)
            log::write(L"PlayOnline login (slot %d): Connect couldn't be called; the password typed", g_slot);
        press(VK_RETURN);
        g_stage = Stage::Keyboard;
        log::write(L"PlayOnline login (slot %d): the password's keyboard opened", g_slot);
        break;
    }
    case Stage::Keyboard:
        if (g_typed == 0 && !slot_password(g_typing)) {
            finish(L"the slot's password went from Windows Credential Manager; PlayOnline asks for it");
            return;
        }
        type_next();
        if (g_typed < g_typing.size())
            break;
        log::write(L"PlayOnline login (slot %d): %d characters typed", g_slot, static_cast<int>(g_typing.size()));
        SecureZeroMemory(g_typing.data(), g_typing.size() * sizeof(wchar_t));
        g_typing.clear();
        g_stage = Stage::Typed;
        break;
    case Stage::Typed:
        press(VK_RETURN);
        g_stage = Stage::Closed;
        break;
    case Stage::Closed:
        press(VK_DOWN);
        g_stage = Stage::Connect;
        log::write(L"PlayOnline login (slot %d): the keyboard closed, Down to Connect", g_slot);
        break;
    default:
        press(VK_RETURN);
        finish(L"password typed and Connect pressed");
        break;
    }
}

} // namespace

void install(const wchar_t* ini)
{
    if (ini == nullptr || ini[0] == L'\0')
        return;
    const int slot = static_cast<int>(GetPrivateProfileIntW(L"client", L"retail.slot", 0, ini));
    if (slot < 1 || slot > 20)
        return;
    g_slot = slot;
    g_stage = Stage::Patch;
    mark("working");
    log::write(L"PlayOnline login: member slot %d is picked for you ([client] retail.slot)", slot);
}

void on_frame()
{
    if (g_stage == Stage::Off || g_stage == Stage::Done)
        return;
    const ULONGLONG now = GetTickCount64();
    switch (g_stage) {
    case Stage::Patch:
        if (patch()) {
            g_stage = Stage::WaitList;
            g_since = now;
        }
        break;
    case Stage::WaitList: {
        int count = 0, row = 0;
        if (member_list(count, row)) {
            g_stage = Stage::Move;
            g_since = now; // (kSettleMs from here)
            mouse_off(true);
        }
        else if (now - g_since > kGiveUpMs)
            finish(L"PlayOnline's member list didn't come up; nothing done");
        break;
    }
    case Stage::Move:
        move(now);
        break;
    case Stage::Opened:
        opened(now);
        break;
    case Stage::Prompt:
    case Stage::Keyboard:
    case Stage::Typed:
    case Stage::Closed:
    case Stage::Connect:
        prompt(g_stage, now);
        break;
    default:
        break;
    }
}

} // namespace vanacore::pollogin
