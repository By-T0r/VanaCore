#include "titlesnow.hpp"

#include <windows.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "autologin.hpp"
#include "game.hpp"
#include "gamewin.hpp"
#include "gui.hpp"
#include "uispace.hpp"

namespace vanacore::titlesnow {
namespace {

// Three layers, far to near: smaller, fainter and slower further off. Sizes in pixels at 1080 high; places and speeds in
// screen heights (so the fall looks the same at any resolution), the counts for a 16:9 screen (more on a wider one).
struct Layer {
    int count;
    float size_lo, size_hi;   // radius
    float fall_lo, fall_hi;   // heights a second
    float sway;               // heights, at most, either side
    float alpha;
};
constexpr Layer kLayers[] = {
    {170, 0.9f, 1.4f, 0.030f, 0.045f, 0.006f, 0.45f},
    {90, 1.6f, 2.3f, 0.050f, 0.070f, 0.010f, 0.70f},
    {30, 2.6f, 3.8f, 0.085f, 0.115f, 0.016f, 0.90f},
};
constexpr int kLayerCount = static_cast<int>(sizeof kLayers / sizeof kLayers[0]);
constexpr float kWide = 16.0f / 9.0f;
constexpr float kWind = 0.012f;     // heights a second to the right, the near layer's (the far ones less)
constexpr float kFadeIn = 2.5f;     // seconds
constexpr float kFadeOut = 0.8f;
constexpr float kMargin = 0.02f;    // heights above and below the screen a flake wraps through
constexpr float kMostCover = 0.4f;  // a game window bigger than this share of the screen isn't one the snow goes behind
constexpr ULONGLONG kCheckMs = 250; // how often the lobby is looked for

struct Flake {
    float x, y;  // heights from the top left
    float r;     // radius, pixels at 1080
    float fall;  // heights a second
    float sway, rate, phase;
    int layer;
};

bool g_on = true;
std::vector<Flake> g_flakes;
float g_aspect = 0.0f; // the screen's the flakes were laid for
float g_shown = 0.0f;  // 0 none to 1, eased
double g_clock = 0.0;
LARGE_INTEGER g_last{}, g_frequency{};
ULONGLONG g_next_check = 0;
bool g_title = false;
bool g_space = false;
std::uint32_t g_seed = 0x2F6B1C3Du;

float rnd()
{
    g_seed ^= g_seed << 13, g_seed ^= g_seed >> 17, g_seed ^= g_seed << 5;
    return static_cast<float>(g_seed & 0xFFFFFFu) / 16777216.0f;
}

float between(float lo, float hi) { return lo + (hi - lo) * rnd(); }

Flake made(int layer, float aspect, float y)
{
    const Layer& l = kLayers[layer];
    return {rnd() * aspect, y, between(l.size_lo, l.size_hi), between(l.fall_lo, l.fall_hi),
            l.sway * between(0.4f, 1.0f), between(0.25f, 0.7f), rnd() * 6.2831853f, layer};
}

// Laid across the whole screen at once: it is snowing already as the title fades in
void lay(float aspect)
{
    g_flakes.clear();
    for (int layer = 0; layer < kLayerCount; ++layer) {
        const int count = static_cast<int>(std::lround(kLayers[layer].count * std::clamp(aspect / kWide, 0.5f, 3.0f)));
        for (int i = 0; i < count; ++i)
            g_flakes.push_back(made(layer, aspect, between(-kMargin, 1.0f + kMargin)));
    }
    g_aspect = aspect;
}

// At the title screen or the character select: the lobby is up and no character is in the world
bool at_title()
{
    const ULONGLONG now = GetTickCount64();
    if (now >= g_next_check) {
        g_next_check = now + kCheckMs;
        g_title = autologin::lobby_up() && game::local_player_name().empty();
    }
    return g_title;
}

struct Box {
    float x0, y0, x1, y1;
};

// The game's windows up, in ImGui's pixels: the snow is left out over them
void covered(float w, float h, std::vector<Box>& out)
{
    out.clear();
    if (!g_space)
        g_space = uispace::find(GetModuleHandleW(L"FFXiMain.dll"));
    if (!g_space)
        return;
    for (const gamewin::Rect& r : gamewin::rects()) {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0, scale = 0;
        if (!uispace::to_pixels(static_cast<float>(r.left), static_cast<float>(r.top), static_cast<unsigned>(w),
                                static_cast<unsigned>(h), x0, y0, scale) ||
            !uispace::to_pixels(static_cast<float>(r.right), static_cast<float>(r.bottom), static_cast<unsigned>(w),
                                static_cast<unsigned>(h), x1, y1, scale))
            continue;
        if (x1 <= x0 || y1 <= y0 || x1 <= 0 || y1 <= 0 || x0 >= w || y0 >= h)
            continue;
        if ((x1 - x0) * (y1 - y0) > kMostCover * w * h) // a backdrop rather than a menu
            continue;
        out.push_back({x0, y0, x1, y1});
    }
}

} // namespace

void reload(const wchar_t* ini)
{
    g_on = GetPrivateProfileIntW(L"client", L"title.snow", 1, ini) != 0;
}

void draw()
{
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (g_frequency.QuadPart == 0)
        QueryPerformanceFrequency(&g_frequency);
    float dt = g_last.QuadPart != 0 ? static_cast<float>(now.QuadPart - g_last.QuadPart) / static_cast<float>(g_frequency.QuadPart) : 0.0f;
    g_last = now;
    if (dt < 0.0f || dt > 0.25f) // a pause (a load, the window dragged)
        dt = 0.0f;

    const bool want = g_on && at_title();
    vanacore_gfx_set_title_snow(want ? 1 : 0); // ... and lying on the ground of its scene at once (d3d8_snowfall.h)
    g_shown = want ? std::min(1.0f, g_shown + dt / kFadeIn) : std::max(0.0f, g_shown - dt / kFadeOut);
    if (g_shown <= 0.0f) {
        if (!want)
            g_flakes.clear(); // laid afresh next time
        return;
    }
    if (!gui::in_frame()) // (ImGui not open this frame: a lost device, no context)
        return;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (size.x < 1.0f || size.y < 1.0f)
        return;
    const float aspect = size.x / size.y;
    if (g_flakes.empty() || std::fabs(aspect - g_aspect) > 0.01f)
        lay(aspect);

    g_clock = std::fmod(g_clock + dt, 3600.0);
    const float t = static_cast<float>(g_clock);
    static std::vector<Box> boxes;
    covered(size.x, size.y, boxes);
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    const float px = size.y / 1080.0f; // pixels a 1080 pixel
    for (Flake& f : g_flakes) {
        const float depth = static_cast<float>(f.layer + 1) / kLayerCount;
        f.y += f.fall * dt;
        f.x += kWind * depth * dt;
        if (f.y > 1.0f + kMargin)
            f = made(f.layer, aspect, -kMargin);
        if (f.x > aspect + kMargin)
            f.x -= aspect + 2 * kMargin;
        const float x = (f.x + f.sway * std::sin(t * f.rate * 6.2831853f + f.phase)) * size.y, y = f.y * size.y;
        const float r = std::max(0.75f, f.r * px);
        bool hidden = false;
        for (const Box& b : boxes)
            hidden = hidden || (x + r > b.x0 && x - r < b.x1 && y + r > b.y0 && y - r < b.y1);
        if (hidden)
            continue;
        const float a = kLayers[f.layer].alpha * g_shown;
        list->AddCircleFilled(ImVec2(x, y), r * 2.0f, IM_COL32(235, 243, 255, static_cast<int>(a * 40.0f)));
        list->AddCircleFilled(ImVec2(x, y), r, IM_COL32(248, 251, 255, static_cast<int>(a * 255.0f)));
    }
}

} // namespace vanacore::titlesnow
