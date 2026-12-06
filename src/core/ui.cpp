#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <list>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "gui.hpp"
#include "hideui.hpp"
#include "layout.hpp"

namespace vanacore::ui {
namespace {

std::list<Box> g_boxes; // stable addresses, drawn front to back in creation order
std::unordered_map<int, Box*> g_by_id; // the same boxes by id: every property an addon sets finds its box
int g_next_id = 1;
unsigned g_width = 0;
unsigned g_height = 0;

unsigned g_game_width = 0, g_game_height = 0;

// The block_mouse boxes as last drawn, for input.cpp (which may run on another thread).
std::mutex g_block_lock;
std::vector<RECT> g_block;

// A group's boxes (Box::group) as Addons > Layout has them drawn: from (ox, oy), the top-left corner of all of them as their
// addon placed them, `scale` times as big, then moved by (dx, dy). In the interface's pixels. As the last frame drew them,
// for to_own (any thread).
struct Move {
    float ox = 0, oy = 0, dx = 0, dy = 0, scale = 1;
};
std::mutex g_moves_lock;
std::map<std::string, Move> g_moves;

// A rect's colour as 0xAARRGGBB (its style.background: red, green, blue 0-255, opacity 0-1).
std::uint32_t rect_argb(const Box& box)
{
    const float* c = box.style.background;
    const auto channel = [](float v) { return static_cast<std::uint32_t>(std::lround(v < 0 ? 0 : v > 255 ? 255 : v)); };
    return channel(c[3] * 255.0f) << 24 | channel(c[0]) << 16 | channel(c[1]) << 8 | channel(c[2]);
}

// A rect with rounded corners, as a picture: each pixel covered by as much of the shape as its middle
// is inside the edge (a signed distance, so the edge is antialiased). Made again when its size,
// radius or colour changes.
void round_rect(Box& box)
{
    const std::uint32_t argb = rect_argb(box);
    const std::wstring key = L"round " + std::to_wstring(box.width) + L"x" + std::to_wstring(box.height) + L" " +
                             std::to_wstring(box.radius) + L" " + std::to_wstring(argb);
    if (key == box.loaded)
        return;
    box.loaded = key;
    const int w = box.width > 0 ? box.width : 0, h = box.height > 0 ? box.height : 0;
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(w) * h);
    const float r = (std::max)((std::min)(static_cast<float>(box.radius), (std::min)(w, h) / 2.0f), 0.5f); // (a square one too)
    const float half_w = w / 2.0f, half_h = h / 2.0f;
    const float alpha = static_cast<float>(argb >> 24);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            // from the middle, how far past the straight edges' inner box, less the radius
            const float dx = (std::max)(std::fabs(x + 0.5f - half_w) - (half_w - r), 0.0f);
            const float dy = (std::max)(std::fabs(y + 0.5f - half_h) - (half_h - r), 0.0f);
            const float distance = std::sqrt(dx * dx + dy * dy) - r;
            const float cover = distance <= -0.5f ? 1.0f : distance >= 0.5f ? 0.0f : 0.5f - distance;
            pixels[static_cast<std::size_t>(y) * w + x] =
                static_cast<std::uint32_t>(std::lround(alpha * cover)) << 24 | (argb & 0xFFFFFF);
        }
    box.sprite.set_image(std::move(pixels), w, h);
}

// Whether the box is drawn now, at its x and y, in this layer
bool on_screen(const Box& box, bool hidden, int layer)
{
    return box.visible && !hidden && !box.placed && box.layer == layer;
}

} // namespace

Box& create(const std::string& owner)
{
    Box& box = g_boxes.emplace_back();
    box.id = g_next_id++;
    box.owner = owner;
    box.style.weight = FW_NORMAL;
    g_by_id[box.id] = &box;
    return box;
}

Box* find(int id)
{
    const auto found = g_by_id.find(id);
    return found != g_by_id.end() ? found->second : nullptr;
}

void destroy(int id)
{
    for (auto it = g_boxes.begin(); it != g_boxes.end(); ++it) {
        if (it->id == id) {
            it->sprite.release();
            g_by_id.erase(id);
            g_boxes.erase(it);
            return;
        }
    }
}

void destroy_owned(const std::string& owner)
{
    for (auto it = g_boxes.begin(); it != g_boxes.end();) {
        if (it->owner == owner) {
            it->sprite.release();
            g_by_id.erase(it->id);
            it = g_boxes.erase(it);
        } else {
            ++it;
        }
    }
}

void refresh(Box& box)
{
    if (box.rect) {
        if (box.radius > 0)
            round_rect(box);
        return;
    }
    if (box.image) {
        // its colour (not its opacity, which it's drawn with) made into the picture
        const std::uint32_t tint = rect_argb(box) & 0xFFFFFF;
        const int across = box.repeat_x > 1 ? box.repeat_x : 1, down = box.repeat_y > 1 ? box.repeat_y : 1;
        const std::wstring key = box.file + L"|" + std::to_wstring(box.width) + L"x" + std::to_wstring(box.height) + L"|" +
                                 std::to_wstring(across) + L"x" + std::to_wstring(down) + L"|" + std::to_wstring(tint);
        if (key == box.loaded)
            return;
        box.loaded = key;
        // one tile's size: the box's over the repeats (its own size when the box has none)
        int width = box.width > 0 ? std::max(1, box.width / across) : 0;
        int height = box.height > 0 ? std::max(1, box.height / down) : 0;
        std::vector<std::uint32_t> pixels;
        if (box.file.empty() || !text::load_image(box.file, width, height, pixels) || width <= 0 || height <= 0) {
            box.sprite.set_image({}, 0, 0);
            return;
        }
        if (across > 1 || down > 1) {
            std::vector<std::uint32_t> tiled(static_cast<size_t>(width) * across * height * down);
            for (int y = 0; y < height * down; ++y)
                for (int x = 0; x < width * across; ++x)
                    tiled[static_cast<size_t>(y) * width * across + x] = pixels[static_cast<size_t>(y % height) * width + x % width];
            pixels.swap(tiled);
            width *= across;
            height *= down;
        }
        if (tint != 0xFFFFFF) {
            const std::uint32_t tr = tint >> 16 & 0xFF, tg = tint >> 8 & 0xFF, tb = tint & 0xFF;
            for (std::uint32_t& p : pixels)
                p = (p & 0xFF000000) | ((p >> 16 & 0xFF) * tr / 255) << 16 | ((p >> 8 & 0xFF) * tg / 255) << 8 | (p & 0xFF) * tb / 255;
        }
        box.sprite.set_image(std::move(pixels), width, height);
        return;
    }
    text::Style style = box.style;
    style.align_right = box.right;
    box.sprite.set(box.text, style);
}

void refresh_placed(Box& box)
{
    if (box.rect)
        round_rect(box);
    else
        refresh(box);
}

namespace {

// A box's rectangle where its addon put it (its text or picture made first); false when it has no size
bool placed_rect(Box& box, RECT& r)
{
    if (!box.rect)
        refresh(box);
    const int w = box.rect ? box.width : box.sprite.width(), h = box.rect ? box.height : box.sprite.height();
    const int x = !box.rect && box.right ? box.x - w : box.x;
    r = RECT{x, box.y, x + w, box.y + h};
    return w > 0 && h > 0;
}

// Nothing of it to see: a text box with no text (Bars keeps empty text objects shown at 0,0), a rectangle or picture with no
// colour or no file. Not part of its group's place and size, which would be the whole screen.
bool draws_nothing(const Box& box)
{
    if (box.opacity <= 0.0f)
        return true;
    if (box.rect)
        return (rect_argb(box) >> 24) == 0;
    if (box.image)
        return box.file.empty() || box.style.background[3] <= 0.0f;
    return box.text.empty();
}

// Each group's boxes on the screen told to Addons > Layout as one window (in ImGui's pixels, the game's back buffer's), and
// how it has them moved and scaled kept (g_moves) for this frame's drawing and the mouse
void update_groups(bool hidden)
{
    std::map<std::string, RECT> boxes;
    for (Box& box : g_boxes) {
        RECT r{};
        if (hidden || box.group.empty() || !box.visible || box.placed || draws_nothing(box) || !placed_rect(box, r))
            continue;
        const auto [it, fresh] = boxes.try_emplace(box.group, r);
        if (!fresh) {
            RECT& all = it->second;
            all = RECT{std::min(all.left, r.left), std::min(all.top, r.top), std::max(all.right, r.right),
                       std::max(all.bottom, r.bottom)};
        }
    }
    // the interface's pixels to ImGui's
    const float gx = g_width > 0 && g_game_width > 0 ? static_cast<float>(g_game_width) / static_cast<float>(g_width) : 1.0f;
    const float gy = g_height > 0 && g_game_height > 0 ? static_cast<float>(g_game_height) / static_cast<float>(g_height) : 1.0f;
    std::vector<layout::ObjectGroup> groups;
    for (const auto& [group, r] : boxes)
        groups.push_back({"Text and shapes##objects/" + group, group, static_cast<float>(r.left) * gx,
                          static_cast<float>(r.top) * gy, static_cast<float>(r.right - r.left) * gx,
                          static_cast<float>(r.bottom - r.top) * gy});
    const std::vector<layout::ObjectMove> moves = layout::objects(groups, 1);
    std::map<std::string, Move> now;
    size_t i = 0;
    for (const auto& [group, r] : boxes) {
        if (i < moves.size())
            now[group] = {static_cast<float>(r.left), static_cast<float>(r.top), moves[i].dx / gx, moves[i].dy / gy, moves[i].scale};
        ++i;
    }
    const std::lock_guard lock(g_moves_lock);
    g_moves.swap(now);
}

// Where a box's point (x, y) is drawn, its group moved `m` (nullptr: where it is)
POINT moved(const Move* m, int x, int y)
{
    if (m == nullptr)
        return POINT{x, y};
    return POINT{static_cast<LONG>(std::lround(m->ox + (static_cast<float>(x) - m->ox) * m->scale + m->dx)),
                 static_cast<LONG>(std::lround(m->oy + (static_cast<float>(y) - m->oy) * m->scale + m->dy))};
}

// One box drawn, its group moved `m` (nullptr: as it is); a block_mouse box's rectangle added to `block`
void draw_box(void* device, Box& box, const Move* m, std::vector<RECT>& block)
{
    const float scale = m != nullptr ? m->scale : 1.0f;
    RECT r{};
    if (box.block_mouse) {
        placed_rect(box, r);
        const POINT a = moved(m, r.left, r.top), b = moved(m, r.right, r.bottom);
        block.push_back(RECT{a.x, a.y, b.x, b.y});
    }
    if (box.rect && box.radius <= 0) {
        std::uint32_t argb = rect_argb(box);
        if (box.opacity < 1.0f)
            argb = static_cast<std::uint32_t>(std::lround(static_cast<float>(argb >> 24) * box.opacity)) << 24 | (argb & 0xFFFFFF);
        const POINT a = moved(m, box.x, box.y), b = moved(m, box.x + box.width, box.y + box.height);
        if (box.width > 0 && box.height > 0 && b.x > a.x && b.y > a.y && (argb >> 24) != 0)
            text::fill(device, a.x, a.y, b.x - a.x, b.y - a.y, argb);
        return;
    }
    if (box.rect) {
        round_rect(box);
        const POINT a = moved(m, box.x, box.y);
        if (box.width > 0 && box.height > 0 && box.sprite.upload(device))
            box.sprite.draw(device, a.x, a.y, box.opacity, scale);
        return;
    }
    refresh(box);
    if (!box.image)
        box.sprite.set_dissolve(box.dissolve, box.dissolve_edge);
    const POINT a = moved(m, box.right ? box.x - box.sprite.width() : box.x, box.y);
    if (box.sprite.upload(device))
        box.sprite.draw(device, a.x, a.y, (box.image ? box.style.background[3] : 1.0f) * box.opacity, scale,
                        {box.wave, box.wave_length, box.wave_phase});
}

} // namespace

void draw(void* device)
{
    std::vector<RECT> block;
    const bool hidden = hideui::hidden(); // the game's interface hidden ([ui] hide.key): none drawn, none taking the mouse
    update_groups(hidden);
    // by layer, the lowest first (almost always the one, 0), each in creation order
    std::set<int> layers;
    for (const Box& box : g_boxes)
        layers.insert(box.layer);
    for (const int layer : layers)
    for (Box& box : g_boxes) {
        if (!on_screen(box, hidden, layer))
            continue;
        const auto found = box.group.empty() ? g_moves.end() : g_moves.find(box.group);
        draw_box(device, box, found != g_moves.end() ? &found->second : nullptr, block);
    }
    const std::lock_guard lock(g_block_lock);
    g_block.swap(block);
}

void to_own(const std::string& group, int& x, int& y)
{
    const std::lock_guard lock(g_moves_lock);
    const auto found = g_moves.find(group);
    if (found == g_moves.end() || !(found->second.scale > 0.0f))
        return;
    const Move& m = found->second;
    x = static_cast<int>(std::lround(m.ox + (static_cast<float>(x) - m.dx - m.ox) / m.scale));
    y = static_cast<int>(std::lround(m.oy + (static_cast<float>(y) - m.dy - m.oy) / m.scale));
}

bool boxes_block_mouse(int x, int y)
{
    const std::lock_guard lock(g_block_lock);
    for (const RECT& r : g_block)
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom)
            return true;
    return false;
}

bool blocks_mouse(int x, int y)
{
    return boxes_block_mouse(x, y) || gui::blocks_mouse(x, y);
}

void release()
{
    for (Box& box : g_boxes)
        box.sprite.release();
}

void set_screen(unsigned width, unsigned height)
{
    g_width = width;
    g_height = height;
}

void screen(unsigned& width, unsigned& height)
{
    width = g_width;
    height = g_height;
}

void set_game_screen(unsigned width, unsigned height)
{
    g_game_width = width;
    g_game_height = height;
}

void game_screen(unsigned& width, unsigned& height)
{
    width = g_game_width;
    height = g_game_height;
}

} // namespace vanacore::ui
