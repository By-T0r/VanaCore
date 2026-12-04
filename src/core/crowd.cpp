#include "crowd.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "log.hpp"
#include "scan.hpp"
#include "window.hpp"

namespace vanacore::crowd {
namespace {

// The game's crowd system (PS2 client: PutDisplayList; FFXiMain.dll VA 0x10095710). Every frame each character is put
// in one of 1,024 lists by its distance from the player, and the lists are walked nearest first, giving a model
// (ObjectNew) to: the player's pet and a few flagged ones; NPCs and the like (they never count against the limit);
// party members, the target and players right beside you; then whoever is nearest, until the count reaches the limit.
// The rest have their models deleted: in a crowd of 90, forty people aren't there at all. The limit is a variable the
// game only reads (its DISPOBJMAX; the PS2 client lowered it when memory ran short), 50, with 130 in the Mog House:
//
//   mov al,[in the Mog House]; test al,al; jz +6; mov eax,82h; ret; mov eax,[limit]; cmp eax,1; jge +5; mov eax,1; ret
//
// Each model past the party's is about a tenth of a millisecond of a frame, the game's animation of it and its draws
// (Lower Jeuno by the auction house, 2026-12-04: 50 models 19.0 ms, 30 18.0, 15 14.8; 89, everyone there, 21.9).
constexpr char kLimit[] = "A0 ?? ?? ?? ?? 84 C0 74 06 B8 82 00 00 00 C3 A1 ?? ?? ?? ?? 83 F8 01 7D 05 B8 01 00 00 00 C3";
constexpr std::ptrdiff_t kLimitAt = 16;
constexpr int kGame = 50; // the game's own

// crowd.fps: the frames of the last half second, by their middle one (a model loading, a zone line: one long frame says
// nothing). Over the rate's frame time by a twenty-fifth: fewer, by what the overrun is in models. At it or under:
// one more. Between the two nothing moves, so the farthest character isn't shown and hidden by turns.
constexpr int kFewest = 10;
constexpr double kWindow = 0.5;   // seconds
constexpr double kModelMs = 0.12; // a model's part of a frame, for the step down
constexpr int kFrames = 256;

bool g_searched = false;
std::int32_t* g_var = nullptr; // the game's limit
int g_written = kGame;
int g_held = kGame; // crowd.fps: the limit it has come to
LONGLONG g_last = 0, g_window = 0;
double g_ms_per_tick = 0.0;
float g_frames[kFrames];
int g_count = 0;
LONGLONG g_said = 0;

void find()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t site = scan::find(game, kLimit);
    auto* var = reinterpret_cast<std::int32_t*>(scan::operand(site, kLimitAt));
    MEMORY_BASIC_INFORMATION page{};
    if (var == nullptr || VirtualQuery(var, &page, sizeof(page)) == 0 || page.AllocationBase != static_cast<void*>(game) ||
        (page.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0) {
        log::write(L"Graphics: couldn't find the game's limit on characters shown at once; it stays the game's own "
                   L"([graphics] crowd)");
        return;
    }
    if (*var != kGame) { // someone else's value there: theirs
        log::write(L"Graphics: the game's limit on characters shown at once is %d, not its own %d: left as it is "
                   L"([graphics] crowd)", static_cast<int>(*var), kGame);
        return;
    }
    g_var = var;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    g_ms_per_tick = 1000.0 / static_cast<double>(frequency.QuadPart);
}

// crowd.fps: `limit` or fewer, by the frame times
int held(const Settings& settings, LONGLONG now)
{
    const int most = settings.limit;
    if (settings.fps <= 0) {
        g_count = 0, g_window = 0;
        return g_held = most;
    }
    g_held = std::clamp(g_held, std::min(kFewest, most), most);
    const double ms = g_last != 0 ? static_cast<double>(now - g_last) * g_ms_per_tick : 0.0;
    if (window::in_background() || g_window == 0) { // (the background's frame rate is fps.background's, not the scene's)
        g_count = 0, g_window = now;
        return g_held;
    }
    if (g_count < kFrames)
        g_frames[g_count++] = static_cast<float>(ms);
    if (static_cast<double>(now - g_window) * g_ms_per_tick < kWindow * 1000.0 || g_count < 8)
        return g_held;
    std::nth_element(g_frames, g_frames + g_count / 2, g_frames + g_count);
    const double middle = g_frames[g_count / 2], target = 1000.0 / settings.fps;
    g_count = 0, g_window = now;
    if (middle > target * 1.04)
        g_held -= std::clamp(static_cast<int>(std::ceil((middle - target * 1.02) / kModelMs)), 1, 8);
    else if (middle <= target * 1.005)
        g_held += 1;
    return g_held = std::clamp(g_held, std::min(kFewest, most), most);
}

} // namespace

void apply(const Settings& settings)
{
    if (!g_searched) {
        if (settings.limit == kGame && settings.fps <= 0)
            return; // the game's own: nothing looked for
        find();
    }
    if (g_var == nullptr)
        return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const int limit = held(settings, now.QuadPart);
    g_last = now.QuadPart;
    if (limit == g_written)
        return;
    *g_var = limit;
    // a line when a setting changed it, and one in ten seconds at most while crowd.fps moves it
    const bool by_rate = settings.fps > 0 && limit != settings.limit;
    if (!by_rate || g_said == 0 || static_cast<double>(now.QuadPart - g_said) * g_ms_per_tick > 10000.0) {
        if (by_rate)
            log::write(L"Graphics: at most %d characters shown at once, of %d, to hold %d FPS ([graphics] crowd.fps)", limit,
                       settings.limit, settings.fps);
        else
            log::write(L"Graphics: at most %d characters shown at once%ls ([graphics] crowd)", limit,
                       limit == kGame ? L", the game's own" : L"");
        g_said = by_rate ? now.QuadPart : 0;
    }
    g_written = limit;
}

} // namespace vanacore::crowd
