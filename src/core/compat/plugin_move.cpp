#include "plugin_move.hpp"

#include <intrin.h>

#include <cmath>
#include <mutex>

#include "../graphics.hpp"
#include "../imports.hpp"
#include "../ui.hpp"
#include "../window.hpp"
#include "ashita/xiuiplus.hpp"

namespace vanacore::plugin_move {
namespace {

constexpr size_t kSlots = 32; // the renderer's (d3d8.c's MOVERS)
constexpr size_t kParts = 64; // and its MOVER_PARTS

std::vector<std::string> g_slots;        // the plugins that have drawn, each at its slot
std::vector<xiuiplus::Part> g_slot_parts[kSlots]; // each slot's parts as last given to the renderer (its indices)
std::string g_drawing;                   // the plugin drawing now (drawing_as), or empty
int g_slot = -1;                         // its slot
std::mutex g_moves_lock;                 // (unmoved: the mouse's thread)
std::map<std::string, Move> g_moves;
// Each part's box as drawn (moved) and its move, by owner: for unmoved
struct Moved {
    Box box;
    Move move;
};
std::map<std::string, std::vector<Moved>> g_moved;
std::vector<std::pair<std::string, std::vector<PartBox>>> g_part_boxes; // the last part_boxes()
std::map<HMODULE, std::string> g_modules; // plugin_module (g_moves_lock)
decltype(&ScreenToClient) g_screen_to_client = nullptr;

int slot_of(const std::string& owner)
{
    for (size_t i = 0; i < g_slots.size(); ++i)
        if (g_slots[i] == owner)
            return static_cast<int>(i);
    if (g_slots.size() >= kSlots)
        return -1;
    g_slots.push_back(owner);
    return static_cast<int>(g_slots.size() - 1);
}

Move move_of(const std::string& key)
{
    const std::lock_guard lock(g_moves_lock);
    const auto found = g_moves.find(key);
    return found != g_moves.end() ? found->second : Move{};
}

// The renderer told whose draws come and how they move: x to ox + (x - ox) * scale + dx, y the same; and its parts, each
// with its own move
void apply()
{
    if (g_slot < 0) {
        graphics::set_mover(-1, 0, 0, 1);
        return;
    }
    const Move m = move_of(g_drawing);
    graphics::set_mover(g_slot, m.ox * (1 - m.scale) + m.dx, m.oy * (1 - m.scale) + m.dy, m.scale);
    unsigned width = 0, height = 0;
    ui::game_screen(width, height);
    std::vector<xiuiplus::Part>& parts = g_slot_parts[g_slot];
    parts = xiuiplus::parts(g_drawing, width, height);
    if (parts.size() > kParts)
        parts.resize(kParts);
    std::vector<float> data;
    data.reserve(parts.size() * 8);
    for (const xiuiplus::Part& p : parts) {
        const Move pm = p.kind == 0 ? move_of(g_drawing + "/" + p.key) : Move{};
        const float each[8] = {p.x0, p.y0, p.x1, p.y1, pm.ox * (1 - pm.scale) + pm.dx, pm.oy * (1 - pm.scale) + pm.dy,
                               pm.scale, static_cast<float>(p.kind)};
        data.insert(data.end(), each, each + 8);
    }
    graphics::set_mover_parts(g_slot, static_cast<int>(parts.size()), data.data());
}

// A plugin's ScreenToClient (after window.cpp's, which answers in the game's pixels): on the game window, the point back
// where the plugin drew what's under it, so its own reading of the mouse (XIUI+'s GetCursorPos) finds an element moved
BOOL WINAPI moved_screen_to_client(HWND window, LPPOINT point)
{
    const BOOL ok = g_screen_to_client(window, point);
    if (!ok || point == nullptr || window != window::handle())
        return ok;
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCWSTR>(_ReturnAddress()), &module);
    std::string owner;
    {
        const std::lock_guard lock(g_moves_lock);
        const auto found = g_modules.find(module);
        if (found == g_modules.end())
            return ok;
        owner = found->second;
    }
    int x = point->x, y = point->y;
    unmoved(owner, x, y);
    point->x = x, point->y = y;
    return ok;
}

} // namespace

void drawing_as(const std::string& owner)
{
    g_drawing = owner;
    g_slot = owner.empty() ? -1 : slot_of(owner);
    apply();
}

void pause()
{
    if (g_slot >= 0)
        graphics::set_mover(-1, 0, 0, 1);
}

void resume()
{
    if (g_slot >= 0)
        apply();
}

std::vector<std::pair<std::string, Box>> boxes()
{
    std::vector<std::pair<std::string, Box>> out;
    for (size_t i = 0; i < g_slots.size(); ++i) {
        float b[4] = {};
        if (graphics::mover_box(static_cast<int>(i), b) && b[2] > b[0] && b[3] > b[1])
            out.push_back({g_slots[i], Box{b[0], b[1], b[2], b[3]}});
    }
    return out;
}

std::vector<std::pair<std::string, std::vector<PartBox>>> part_boxes()
{
    g_part_boxes.clear();
    for (size_t i = 0; i < g_slots.size(); ++i) {
        std::vector<PartBox> drawn;
        const std::vector<xiuiplus::Part>& parts = g_slot_parts[i];
        for (size_t p = 0; p < parts.size(); ++p) {
            float b[4] = {};
            if (parts[p].kind == 0 && graphics::mover_part_box(static_cast<int>(i), static_cast<int>(p), b) && b[2] > b[0] &&
                b[3] > b[1])
                drawn.push_back({parts[p].key, parts[p].name, Box{b[0], b[1], b[2], b[3]}});
        }
        if (!drawn.empty())
            g_part_boxes.push_back({g_slots[i], std::move(drawn)});
    }
    return g_part_boxes;
}

void set_moves(std::map<std::string, Move> moves)
{
    std::map<std::string, std::vector<Moved>> moved;
    for (const auto& [owner, parts] : g_part_boxes)
        for (const PartBox& p : parts) {
            const auto found = moves.find(owner + "/" + p.key);
            if (found == moves.end())
                continue;
            const Move& m = found->second;
            const auto at = [&](float v, float o, float d) { return o + (v - o) * m.scale + d; };
            moved[owner].push_back({Box{at(p.box.x0, m.ox, m.dx), at(p.box.y0, m.oy, m.dy), at(p.box.x1, m.ox, m.dx),
                                        at(p.box.y1, m.oy, m.dy)},
                                    m});
        }
    const std::lock_guard lock(g_moves_lock);
    g_moves = std::move(moves);
    g_moved = std::move(moved);
}

void unmoved(const std::string& owner, int& x, int& y)
{
    Move m;
    {
        const std::lock_guard lock(g_moves_lock);
        const auto parts = g_moved.find(owner);
        bool in_part = false;
        if (parts != g_moved.end())
            for (const Moved& p : parts->second)
                if (x >= p.box.x0 && x < p.box.x1 && y >= p.box.y0 && y < p.box.y1) {
                    m = p.move, in_part = true;
                    break;
                }
        if (!in_part) {
            const auto found = g_moves.find(owner);
            if (found == g_moves.end())
                return;
            m = found->second;
        }
    }
    if (m.dx == 0 && m.dy == 0 && m.scale == 1)
        return;
    const float scale = m.scale > 0 ? m.scale : 1.0f;
    x = static_cast<int>(std::lround(m.ox + (static_cast<float>(x) - m.dx - m.ox) / scale));
    y = static_cast<int>(std::lround(m.oy + (static_cast<float>(y) - m.dy - m.oy) / scale));
}

void plugin_module(HMODULE module, const std::string& owner)
{
    if (module == nullptr)
        return;
    {
        const std::lock_guard lock(g_moves_lock);
        g_modules[module] = owner;
    }
    imports::hook(module, "USER32.dll", "ScreenToClient", &moved_screen_to_client, g_screen_to_client);
}

} // namespace vanacore::plugin_move
