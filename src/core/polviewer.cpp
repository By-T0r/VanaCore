#include "polviewer.hpp"

#include <winsock2.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>

#include "imports.hpp"
#include "log.hpp"
#include "mcp.hpp"
#include "pollogin.hpp"
#include "scan.hpp"
#include "shutdown.hpp"

namespace vanacore::polviewer {
namespace {

// polcore's function that hands out its table of functions: `*out = &table; return 0` (`pop ebp; ret 8` ends the one before).
// The table's address is the last 4 bytes of the pattern's "C7 00" (mov [eax], imm32).
constexpr char kTableGetter[] = "5D C2 08 00 55 8B EC 8B 45 0C C7 00";
constexpr std::ptrdiff_t kTableAt = 12;
// The table's entries for the member limit's switch: its setter (`mov eax,[esp+4]; mov [flag],eax; ret`) and getter
// (`mov eax,[flag]; ret`). 1 is up to 20 members, 0 PlayOnline's 4.
constexpr std::size_t kSetterAt = 0x10CC;
constexpr std::size_t kGetterAt = 0x10C8;

// PlayOnline's top-page server, and its ports (51304; JP's 51300)
constexpr std::uint8_t kTopServer[4] = {202, 67, 54, 55};
constexpr std::uint16_t kTopPorts[2] = {51304, 51300};
// The page sent in place of its first: a timer that goes to FINAL FANTASY XI at once
constexpr char kGamePage[] = "HTTP/1.1 200 OK\r\n"
                             "Content-Length: 68\r\n"
                             "\r\n"
                             "<pml><body><timer href=\"gameto:1\" enable=\"1\" delay=\"0\"></body></pml>";
constexpr int kGamePageSize = static_cast<int>(sizeof(kGamePage) - 1);
static_assert(kGamePageSize == 39 + 68, "Content-Length must be the body's");

// app.dll's frame wait while PlayOnline's window isn't in front: 12 x SleepEx(16, ...), about 0.2 s a frame on top of the
// usual wait. The 16 (push 10h) is the third byte; 0 makes each a SleepEx(0), as Windower's "Prevent POL background
// throttling" does.
constexpr char kBackgroundWait[] = "53 6A 10 FF 15 ?? ?? ?? ?? 83 6D EC 01 75 EA 57";
constexpr std::ptrdiff_t kWaitAt = 2;

// app.dll's frame: the SleepEx that waits for its next frame (push eax; call [SleepEx]; push [esi+4]; call [IsIconic]),
// once a frame on PlayOnline's own thread. That call is made through VanaCore's pointer (g_frame_call), which runs what
// the MCP server's tools asked of the game's thread before it sleeps: before FINAL FANTASY XI draws there's no Present to
// run them, so the lua tool had nothing to run on. The call's operand is the third byte (FF 15 imm32).
constexpr char kFrameWait[] = "50 FF 15 ?? ?? ?? ?? FF 76 04 FF 15";
constexpr std::ptrdiff_t kFrameCallAt = 3;
using SleepExFn = DWORD(WINAPI*)(DWORD ms, BOOL alertable);
SleepExFn* g_sleep_slot = nullptr; // app.dll's import of SleepEx, called through each time (a later hook of it is kept)
SleepExFn g_frame_call = nullptr;   // what the patched call reads: frame_wait

using Recv = int(WINAPI*)(SOCKET socket, char* data, int size, int flags);
using SetHook = HHOOK(WINAPI*)(int id, HOOKPROC proc, HINSTANCE module, DWORD thread);
SetHook g_set_hook = nullptr;
HMODULE g_polhook = nullptr;
Recv g_recv = nullptr;
std::atomic<bool> g_fast{false}; // the page is still to replace

bool in_module(HMODULE module, std::uintptr_t address, std::size_t size)
{
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    return address >= base && address + size <= base + nt->OptionalHeader.SizeOfImage;
}

// polcore.dll (or polcoreEU.dll) as it loads, before its DllMain: the switch is in its zeroed data, which nothing else sets
void on_polcore(HMODULE module)
{
    const std::uintptr_t site = scan::find(module, kTableGetter);
    const std::uintptr_t table = scan::operand(site, kTableAt);
    if (site == 0 || !in_module(module, table, kSetterAt + 4)) {
        log::write(L"PlayOnline: polcore's table wasn't found; the member list stays at 4 accounts");
        return;
    }
    const auto setter = *reinterpret_cast<const std::uintptr_t*>(table + kSetterAt);
    const auto getter = *reinterpret_cast<const std::uintptr_t*>(table + kGetterAt);
    const auto* set = reinterpret_cast<const std::uint8_t*>(setter);
    const auto* get = reinterpret_cast<const std::uint8_t*>(getter);
    // Both must be the switch's, on the same flag
    const bool known = in_module(module, setter, 10) && in_module(module, getter, 6) &&
                       std::memcmp(set, "\x8B\x44\x24\x04\xA3", 5) == 0 && set[9] == 0xC3 && get[0] == 0xA1 &&
                       get[5] == 0xC3 && std::memcmp(set + 5, get + 1, 4) == 0;
    if (!known) {
        log::write(L"PlayOnline: polcore's member limit switch isn't where it was (table+0x%X); the member list stays at 4 accounts",
                   static_cast<unsigned>(kSetterAt));
        return;
    }
    reinterpret_cast<void(__cdecl*)(int)>(setter)(1);
    log::write(L"PlayOnline: the member list takes up to 20 accounts ([client] retail.accounts)");
}

bool g_background = true; // [client] retail.background

// FINAL FANTASY XI in this PlayOnline: FFXiMain.dll has loaded (g_game), and when it was last looked for since
std::atomic<bool> g_game{false};
ULONGLONG g_game_looked = 0;

void on_game(HMODULE /*module*/)
{
    g_game.store(true, std::memory_order_relaxed);
}

// PlayOnline ends with the game. It did only when the game's teardown faulted (the crash handler ends the process); a game
// that closed cleanly, /shutdown's included, went back to PlayOnline's screens, and players had a PlayOnline to close by
// hand for each (five boxed with /shutdown sent to all, 2026-12-08: every one came back). Once FFXiMain.dll has gone
// (the game's teardown done, back in PlayOnline's frames), the process ends: addons and plugins unloaded first, if the
// game's window closing hadn't done it already. Looked at once a second, on PlayOnline's frame thread.
void end_with_game()
{
    if (!g_game.load(std::memory_order_relaxed))
        return;
    const ULONGLONG now = GetTickCount64();
    if (now - g_game_looked < 1000)
        return;
    g_game_looked = now;
    if (GetModuleHandleW(L"FFXiMain.dll") != nullptr)
        return;
    log::write(L"PlayOnline: FINAL FANTASY XI has closed; PlayOnline ends with it");
    shutdown::run_bounded(L"FFXI has closed", 3000);
    TerminateProcess(GetCurrentProcess(), 0);
}

DWORD WINAPI frame_wait(DWORD ms, BOOL alertable)
{
    end_with_game();
    mcp::on_pol_frame();
    pollogin::on_frame();
    return (*g_sleep_slot)(ms, alertable);
}

void patch_frame(HMODULE module)
{
    const std::uintptr_t site = scan::find(module, kFrameWait);
    auto* operand = reinterpret_cast<SleepExFn**>(site + kFrameCallAt);
    DWORD old = 0;
    if (site == 0 || !in_module(module, reinterpret_cast<std::uintptr_t>(*operand), sizeof(SleepExFn)) ||
        !VirtualProtect(operand, sizeof(*operand), PAGE_EXECUTE_READWRITE, &old)) {
        log::write(L"PlayOnline: app.dll's frame wait wasn't found; the MCP server's tools wait for the game's first frame");
        return;
    }
    g_sleep_slot = *operand;
    g_frame_call = &frame_wait;
    *operand = &g_frame_call;
    VirtualProtect(operand, sizeof(*operand), old, &old);
    FlushInstructionCache(GetCurrentProcess(), operand, sizeof(*operand));
}

void patch_background(HMODULE module)
{
    const std::uintptr_t site = scan::find(module, kBackgroundWait);
    auto* wait = reinterpret_cast<std::uint8_t*>(site + kWaitAt);
    DWORD old = 0;
    if (site == 0 || *wait != 0x10 || !VirtualProtect(wait, 1, PAGE_EXECUTE_READWRITE, &old)) {
        log::write(L"PlayOnline: app.dll's background wait wasn't found; PlayOnline slows down out of focus as usual");
        return;
    }
    *wait = 0;
    VirtualProtect(wait, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), wait, 1);
    log::write(L"PlayOnline: runs at full speed in the background ([client] retail.background)");
}

// app.dll (or appEU.dll) as it loads, before its DllMain
void on_app(HMODULE module)
{
    patch_frame(module);
    if (g_background)
        patch_background(module);
}

// PolHook.dll's SetWindowsHookExA: its MakeHook (called by pol.exe with its window, the result not looked at) asks for a
// desktop-wide WH_MOUSE hook (thread 0) whose callback only posts PlayOnline's window 0x401 when the cursor has moved,
// anywhere. Windows runs a 32-bit desktop-wide hook for a 64-bit program's mouse input on the thread that set it, the game's
// own, which reads its messages once a frame: Explorer's highlights and other programs' mouse lagged while PlayOnline ran
// (found by Ender, 2026-12-06; taking the hook off in a running game made Explorer smooth at once). Windower's Hook.dll
// leaves it out too. Only that hook is refused: another type, a thread's own hook or another module's callback goes on.
HHOOK WINAPI set_hook_filtered(int id, HOOKPROC proc, HINSTANCE module, DWORD thread)
{
    HMODULE owner = nullptr;
    if (id == WH_MOUSE && thread == 0 &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(proc), &owner) &&
        owner == g_polhook) {
        log::write(L"PlayOnline: its desktop-wide mouse hook (PolHook.dll) left out, so other programs' mouse doesn't wait "
                   L"on the game ([client] retail.mouse)");
        SetLastError(ERROR_ACCESS_DENIED);
        return nullptr;
    }
    return g_set_hook(id, proc, module, thread);
}

// PolHook.dll (pol.exe's own import, so in the process already)
void on_polhook(HMODULE module)
{
    if (g_set_hook != nullptr)
        return;
    g_polhook = module;
    if (!imports::hook(module, "USER32.dll", "SetWindowsHookExA", &set_hook_filtered, g_set_hook))
        log::write(L"PlayOnline: PolHook.dll's SetWindowsHookExA couldn't be patched; its desktop-wide mouse hook stays");
}

bool from_top_server(SOCKET socket)
{
    sockaddr_in peer{};
    int size = sizeof(peer);
    if (getpeername(socket, reinterpret_cast<sockaddr*>(&peer), &size) != 0 || peer.sin_family != AF_INET)
        return false;
    if (std::memcmp(&peer.sin_addr, kTopServer, sizeof(kTopServer)) != 0)
        return false;
    const std::uint16_t port = ntohs(peer.sin_port);
    return port == kTopPorts[0] || port == kTopPorts[1];
}

int WINAPI recv_fast(SOCKET socket, char* data, int size, int flags)
{
    if (g_fast.load(std::memory_order_relaxed) && size >= kGamePageSize && (flags & MSG_PEEK) == 0 &&
        from_top_server(socket) && g_fast.exchange(false)) {
        std::memcpy(data, kGamePage, kGamePageSize);
        log::write(L"PlayOnline: logged in; straight to FINAL FANTASY XI ([client] retail.fastlogin)");
        return kGamePageSize;
    }
    return g_recv(socket, data, size, flags);
}

void on_winsock(HMODULE module)
{
    if (g_recv != nullptr)
        return;
    const auto function = reinterpret_cast<Recv>(GetProcAddress(module, "recv"));
    if (function == nullptr || !imports::detour_auto(function, &recv_fast, g_recv)) {
        g_fast = false;
        log::write(L"PlayOnline: winsock's recv couldn't be patched; fast login is off for this start");
        return;
    }
    log::write(L"PlayOnline: fast login on: the first page after logging in starts FINAL FANTASY XI");
}

} // namespace

void install(const wchar_t* ini)
{
    const bool has_ini = ini != nullptr && ini[0] != L'\0';
    if (!has_ini || GetPrivateProfileIntW(L"client", L"retail.accounts", 1, ini) != 0) {
        imports::when_loaded(L"polcore.dll", &on_polcore);
        imports::when_loaded(L"polcoreEU.dll", &on_polcore);
    }
    g_background = !has_ini || GetPrivateProfileIntW(L"client", L"retail.background", 1, ini) != 0;
    pollogin::install(ini); // [client] retail.slot: its frames come from the frame wait
    imports::when_loaded(L"app.dll", &on_app);
    imports::when_loaded(L"appEU.dll", &on_app);
    imports::when_loaded(L"FFXiMain.dll", &on_game); // PlayOnline ends with the game (end_with_game)
    if (!has_ini || GetPrivateProfileIntW(L"client", L"retail.mouse", 1, ini) != 0)
        imports::when_loaded(L"PolHook.dll", &on_polhook);
    if (!has_ini || GetPrivateProfileIntW(L"client", L"retail.fastlogin", 1, ini) != 0) {
        g_fast = true;
        imports::when_loaded(L"ws2_32.dll", &on_winsock);
    }
}

} // namespace vanacore::polviewer
