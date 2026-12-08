#include "listtext.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cwctype>
#include <string>

#include "../gfx/vanacore_gfx.h"
#include "chatfont.hpp"
#include "chattext.hpp"
#include "gameui.hpp"
#include "gamewin.hpp"
#include "hudwin.hpp"
#include "log.hpp"
#include "text.hpp"
#include "textcache.hpp"
#include "textshade.hpp"
#include "uispace.hpp"

namespace vanacore::listtext {
namespace {

constexpr std::ptrdiff_t kLayoutName = 0x46; // a layout's name, 16 letters
constexpr std::ptrdiff_t kRect = 0x3A;       // a window's left, top, right and bottom (shorts, the interface's units)
// The windows taken, by their layout's own name's first letters (after "menu    "): Items, Satchel and the other bags
// ("inventor"), Mog House's storage ("mnstorag", "itmstora") and the banks'
constexpr const char* kLists[] = {"inventor", "mnstorag", "itmstora", "bank"};
constexpr char kEquipLayout[16] = {'m', 'e', 'n', 'u', ' ', ' ', ' ', ' ', 'e', 'q', 'u', 'i', 'p', ' ', ' ', ' '};
constexpr int kCellBaseline = 14; // the menu font's 16 x 16 cell: its capitals stand on row 14, below the text draw's y
constexpr std::size_t kLetters = 64;
constexpr int kTextsMost = 256, kWindowsMost = 96, kPiecesMost = 16;
constexpr DWORD kStale = 250; // texts older than this were never drawn (the interface hidden): dropped

// The Equipment window's squares, left to right in rows of four, and the name each has (the same words in English and Japanese:
// the digits of "Ear 1" and "Ring 2" are the game's own small numerals, left out with its letters)
constexpr int kSlots = 16, kPerRow = 4, kSquareSide = 32, kSquaresMost = 32, kIconsMost = 32;
constexpr const char* kSlotNames[kSlots] = {"Main", "Sub",  "Range", "Ammo", "Head", "Neck", "Ear 1", "Ear 2",
                                            "Body", "Hands", "Ring 1", "Ring 2", "Back", "Waist", "Legs", "Feet"};
// A name's top left in from its square's (the interface's units), its colour (the game's: 80h a channel full, alpha 66h of 80h)
constexpr int kPadLeft = 3, kPadTop = 2;
constexpr std::uint32_t kSlotColour = 0x66707078;
constexpr std::uint32_t kStatColour = 0x80808080; // a stat's: white, full (equipstats.cpp's kWhite)
constexpr int kRowGap = 16; // squares whose tops are further apart than this are on different rows (a row is 35 apart)
constexpr int kIconSlack = 2; // an icon covers a square when the square's middle is inside the icon's 32, this much out
// The party list's and the alliance lists' letters: the name plates' big ones, each a 19 x 23 texel sprite drawn 9 x 11 units with
// its top left at the pen (the left-aligned draw 0x101C7F10 and the right-aligned 0x101C82B0, whose last letter ends a unit past
// its x; the shapes read live 2026-12-05). A capital stands 21 texels below its sprite's top: 10 units below the pen's y.
constexpr int kBigBaseline = 10, kBigPast = 1;
// A member's name longer than 8 letters is its first 7 and an ellipsis (the game's name draw, 0x101C88E0); the pet's name is cut
// to its room, the ellipsis taking a letter's (8 units)
constexpr std::size_t kNameMost = 8, kNameCut = 7;
constexpr int kMoreRoom = 8;
constexpr wchar_t kEllipsis = L'\x2026';
constexpr char kPartyLayout[] = "partywin", kAllianceLayout[] = "raid";
// The runs the game printed (chattext.cpp): kept a frame, each at most this long; a chat window's rows above about 30, the log
// maximized's about 50, a run of each colour in them; a menu's rows and its columns
constexpr int kRunsMost = 1024, kChatSprites = 512, kMenuSprites = 512;
constexpr std::size_t kRunLetters = 160;
// A run longer than the game's letters (not the chat's: its rows are laid by the font's widths) is made smaller to fit them, to
// at most this much smaller (past that it runs on: a font far wider than the game's)
constexpr float kFitLeast = 0.8f;

struct Placed {
    const void* window;
    short rect[4];
};
struct Text {
    const void* window; // the list's
    int index;          // its place in the frame's windows, in the order they were drawn
    int x, base;        // its pen's start and its baseline, the interface's units (corner: its top)
    std::uint32_t colour; // the game's draw's (A R G B, 80h full)
    bool corner;        // x, base are where the text's top left goes (a slot name): not a pen on a baseline (a list's name)
    int area;           // the True Font area it's in (VANA_FONT_ITEMS, VANA_FONT_EQUIP, VANA_FONT_EQUIP_STATS)
    bool right;         // x is where its pen ends, not where it starts (a stat's number)
    bool own;           // cut to its own box, not its window's rectangle (a stats box that stands outside the window)
    bool more;          // an ellipsis after it (a party list's name cut short)
    float s, ox, oy;    // its window's scale about ox, oy (hudwin's <id>.scale: the party list's); 1 none
    char text[kLetters];
};
// A run the game printed (keep_run)
struct KeptRun {
    Run run;
    bool own;         // in no window noted: not cut to one's rectangle
    float ws, ox, oy; // its window's scale about ox, oy (hudwin's <id>.scale); 1 none
    std::size_t n;
    wchar_t text[kRunLetters];
};
// A square or an icon the Equipment window drew: its window (and its place in the frame's windows) and top left
struct Spot {
    const void* window;
    int index;
    int x, y;
    int row;
};
// A rectangle in the drawn pixels: left and top in, right and bottom out
struct Box {
    int left, top, right, bottom;
};
struct Pieces {
    Box box[kPiecesMost] = {};
    int count = 0;
    void add(const Box& b)
    {
        if (b.right > b.left && b.bottom > b.top && count < kPiecesMost)
            box[count++] = b;
    }
};
// This frame's windows in the drawn pixels (`known`: its rectangle could be placed; `covers`: it hides what's under it), the
// order they were drawn in
struct Frame {
    Box boxes[kWindowsMost] = {};
    bool known[kWindowsMost] = {};
    bool covers[kWindowsMost] = {};
    int windows = 0;
};
// A window under this (interface units, a text row is 16) in either direction shows nothing over what's under it: the hold
// window (a Chat Filters channel on Hold, "spoolmsg") with no lines held is 5 high, laid on the chat log's top, and cut a
// band out of its top row (reported 2026-12-06), as the chat log with none is 6, the status icons with none 5 (chat.cpp's
// kMinRaised)
constexpr int kMinCover = 16;
// The items' True Font as built, and whether its letters are capitals; the size it's built at (before it's fitted to the layer:
// its soft shadow's picture is made at that size, textshade.hpp) and whether it has a soft shadow (<area>.font.shadow)
struct Look {
    text::Style style;
    bool upper = false;
    int built = 0;
    bool shade = false;
};

Placed g_windows[kWindowsMost] = {}; // this frame's windows as they were drawn (draw takes them)
int g_window_count = 0;
int g_now = -1;       // the item list being drawn's place in them, -1 none
int g_equip_now = -1; // the Equipment window being drawn's, -1 none
int g_cur = -1;       // the window being drawn's, whichever it is (a stat is kept in it), -1 none
int g_party = -1;     // the True Font area (VANA_FONT_PARTY, _ALLIANCE) of the party or alliance list being drawn, -1 none
float g_party_scale[3] = {1.0f, 0.0f, 0.0f}; // ... its scale and the point it's about
Text g_texts[kTextsMost] = {};
int g_count = 0;
Spot g_squares[kSquaresMost] = {}, g_icons[kIconsMost] = {}; // the Equipment window's squares and icons this frame
int g_square_count = 0, g_icon_count = 0;
DWORD g_when = 0; // GetTickCount as an item list (or the Equipment window) was last drawn

text::SpriteCache<256> g_sprites; // the names' and stats' pictures, each made once and kept while it's drawn (textcache.hpp)
KeptRun g_runs[kRunsMost] = {};
int g_run_count = 0;
bool g_veiled = false;                          // the window being drawn is one an addon hides (gameui::veiled)
const char g_run_mark = 0;                      // the window noted for runs printed in none (run_window)
text::SpriteCache<kChatSprites> g_chat_sprites; // the chat runs' pictures
text::SpriteCache<kMenuSprites> g_menu_sprites; // the other runs'
// The texts' soft shadows (<area>.font.shadow), where their area has one: the runs' (the menus', Menu Lists', the chat's) and the
// names' and stats'
text::MadeCache<kMenuSprites> g_run_shades;
text::MadeCache<128> g_text_shades;

bool read_rect(const void* window, short (&rect)[4])
{
    __try {
        std::memcpy(rect, static_cast<const char*>(window) + kRect, sizeof rect);
        return rect[2] > rect[0] && rect[3] > rect[1];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool list_window(const char* layout)
{
    const char* name = layout + kLayoutName;
    if (std::memcmp(name, "menu    ", 8) != 0)
        return false;
    for (const char* list : kLists)
        if (std::strncmp(name + 8, list, std::strlen(list)) == 0)
            return true;
    return false;
}

bool equip_layout(const char* layout) { return std::memcmp(layout + kLayoutName, kEquipLayout, sizeof kEquipLayout) == 0; }

// The True Font area of the party list's layout ("menu    partywin") or an alliance list's ("raid1", "raid2"), -1 for any other
int party_area(const char* layout)
{
    const char* name = layout + kLayoutName;
    if (std::memcmp(name, "menu    ", 8) != 0)
        return -1;
    if (std::memcmp(name + 8, kPartyLayout, sizeof kPartyLayout - 1) == 0)
        return VANA_FONT_PARTY;
    return std::memcmp(name + 8, kAllianceLayout, sizeof kAllianceLayout - 1) == 0 ? VANA_FONT_ALLIANCE : -1;
}

bool g_stats_on = false; // [client] equip.stats (set_stats)

// The stats' text is VanaCore's own: equip.stats is on and its area's True Font is (the Check window's box is in the menus' when
// the stats' own is off: equipstats_check.h)
bool stats_wanted()
{
    return g_stats_on && (chatfont::area_on(VANA_FONT_EQUIP_STATS) || chatfont::area_on(VANA_FONT_MENUS));
}

// Window `window`'s texts of an earlier draw (it's drawn again): let go
void forget(const void* window)
{
    int n = 0;
    for (int i = 0; i < g_count; ++i)
        if (g_texts[i].window != window)
            g_texts[n++] = g_texts[i];
    g_count = n;
}

// `spots`' (`count` of them) of window `window`'s: let go
void forget_in(Spot* spots, int& count, const void* window)
{
    int n = 0;
    for (int i = 0; i < count; ++i)
        if (spots[i].window != window)
            spots[n++] = spots[i];
    count = n;
}

// The same for `window`'s squares and icons
void forget_spots(const void* window)
{
    forget_in(g_squares, g_square_count, window);
    forget_in(g_icons, g_icon_count, window);
}

// A spot of window `window` (placed `index`) at x, y, noted once
void note(Spot* spots, int& count, const void* window, int index, int x, int y)
{
    for (int i = 0; i < count; ++i)
        if (spots[i].window == window && spots[i].x == x && spots[i].y == y)
            return;
    if (count < kSquaresMost)
        spots[count++] = {window, index, x, y, 0};
}

bool to_box(const short (&rect)[4], unsigned width, unsigned height, Box& box)
{
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f, scale = 0.0f;
    if (!uispace::to_pixels(static_cast<float>(rect[0]), static_cast<float>(rect[1]), width, height, x0, y0, scale) ||
        !uispace::to_pixels(static_cast<float>(rect[2]), static_cast<float>(rect[3]), width, height, x1, y1, scale))
        return false;
    box = {static_cast<int>(std::lround(x0)), static_cast<int>(std::lround(y0)), static_cast<int>(std::lround(x1)),
           static_cast<int>(std::lround(y1))};
    return true;
}

bool overlaps(const Box& a, const Box& b)
{
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

// `pieces` less what `hole` covers: each piece it touches becomes the bands of it that are left (above, below, left and right)
void cut(Pieces& pieces, const Box& hole)
{
    Pieces left;
    for (int i = 0; i < pieces.count; ++i) {
        const Box& q = pieces.box[i];
        if (!overlaps(q, hole)) {
            left.add(q);
            continue;
        }
        const int top = std::max(q.top, hole.top), bottom = std::min(q.bottom, hole.bottom);
        left.add({q.left, q.top, q.right, hole.top});
        left.add({q.left, hole.bottom, q.right, q.bottom});
        left.add({q.left, top, hole.left, bottom});
        left.add({hole.right, top, q.right, bottom});
    }
    pieces = left;
}

// `area`'s (the items' or the Equipment slots') True Font as built, with its outline in the same picture. False while it's off (or
// its letters left out: size 0)
bool look_of(int area, Look& look)
{
    text::Style stroked;
    float opacity = 0.0f;
    if (!chatfont::area_style(area, look.style, stroked, look.upper, opacity))
        return false;
    look.style.stroke = stroked.stroke, look.style.exact_stroke = stroked.exact_stroke;
    look.style.stroke_color[3] = stroked.stroke > 0 ? opacity : 0.0f;
    look.style.background[3] = 0.0f;
    look.built = look.style.size;
    chatfont::Shadow soft;
    look.shade = chatfont::area_shadow(area, soft);
    return true;
}

// How big a text is in VanaCore's own layer (the window's pixels, graphics.hpp own_pixels) against the sizes True Font's areas are
// built at (the game's frame's pixels, chatfont.hpp: the screen's pixels per interface pixel): the window's pixels per interface
// unit over those. 1 where the window is the frame's size; with the frame drawn larger than the window ([ffxi] resolution.ui or
// the scene 3840 x 2160 on a 2560 wide window) it's under 1, and a text sized by the area came out that much too large (reported
// 2026-11-14: the Equipment stats 1.4 times what they were as the game's letters)
float layer_ratio(unsigned width, unsigned height)
{
    float sx = 0.0f, sy = 0.0f, px = 0.0f, py = 0.0f, scale = 0.0f;
    if (!vanacore_gfx_chat_scale(&sx, &sy) || !(sy > 0.0f) || !uispace::to_pixels(0.0f, 0.0f, width, height, px, py, scale) ||
        !(scale > 0.0f))
        return 1.0f;
    const float ratio = scale / sy;
    return std::fabs(ratio - 1.0f) < 0.03f ? 1.0f : std::clamp(ratio, 0.25f, 4.0f);
}

// `style` `ratio` times its size: its letters and its outline that much
void fit_style(text::Style& style, float ratio)
{
    if (ratio == 1.0f)
        return;
    style.size = std::max(1, static_cast<int>(std::lround(static_cast<float>(style.size) * ratio)));
    style.exact_stroke *= ratio;
    style.stroke = static_cast<int>(std::ceil(style.exact_stroke));
}

// `look` for a layer `ratio` the frame's size
void fit_look(Look& look, float ratio) { fit_style(look.style, ratio); }

// The Looks of the areas this frame's texts are in (the items', the stats'), each built once a frame at `ratio` (layer_ratio); none
// for an area that's off
struct Looks {
    static constexpr int kMost = 8;
    int area[kMost] = {};
    bool ok[kMost] = {};
    Look look[kMost];
    int count = 0;
    float ratio = 1.0f;
    const Look* of(int wanted_area)
    {
        for (int i = 0; i < count; ++i)
            if (area[i] == wanted_area)
                return ok[i] ? &look[i] : nullptr;
        if (count == kMost)
            return nullptr;
        const int at = count++;
        area[at] = wanted_area;
        ok[at] = look_of(wanted_area, look[at]);
        if (ok[at])
            fit_look(look[at], ratio);
        return ok[at] ? &look[at] : nullptr;
    }
};

// The game's colour (80h a channel full) as the text's own, 0 to 255
void set_colour(text::Style& style, std::uint32_t colour)
{
    for (int i = 0; i < 3; ++i)
        style.color[i] = std::min(255.0f, static_cast<float>(colour >> (16 - 8 * i) & 0xFF) * 2.0f);
    style.color[3] = 1.0f;
}

// What of box `own` (a text's picture) is left inside the rectangle of the window placed `index` (`alone`: not cut to it) after
// the windows drawn after that one
Pieces visible(const Box& own, int index, bool alone, const Frame& frame)
{
    const Box& list = frame.boxes[index];
    Pieces pieces;
    if (alone)
        pieces.add(own);
    else
        pieces.add({std::max(own.left, list.left), std::max(own.top, list.top), std::min(own.right, list.right),
                    std::min(own.bottom, list.bottom)});
    for (int w = index + 1; w < frame.windows && pieces.count > 0; ++w)
        if (frame.known[w] && frame.covers[w])
            cut(pieces, frame.boxes[w]);
    return pieces;
}

Box within(const Box& a, const Box& b)
{
    return {std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
}

// What a chat row (draw_run's `k`, from `left` to `right` across, the drawn pixels) is drawn in (`limit`); false where the game
// shows none of it. The game draws rows its clip hides (the one over a chat window's top row, a row sliding in, the room kept for
// the chat line while a menu is up) and rows a window drawn after covers. Its letters stand in their cells (16 x s units from y,
// on row 14), where True Font's reach past them (descenders, a larger font): a row hidden that way showed its letters' bottoms,
// specks over the top row of an NPC's lines (reported 2026-12-08). Not drawn: its baseline over the clip's top (no more than
// its letters' tails would show), its cells' top rows under its bottom, or what of its cells the clip leaves all covered. Cut
// at the clip's top or bottom where its cells cross it; inside the clip it's cut by its window, as before.
bool row_limit(const KeptRun& k, float left, float right, unsigned width, unsigned height, const Frame& frame, bool alone,
               Box& limit)
{
    constexpr int kFar = 1 << 28;
    constexpr float kCell = 16.0f, kInk = 4.0f, kSlack = 0.5f; // (the game's cell; its letters' first row; half a unit is none)
    limit = {-kFar, -kFar, kFar, kFar};
    const Run& r = k.run;
    if (!r.clipped)
        return true;
    const float top = static_cast<float>(r.y), bottom = top + kCell * r.s;
    const float clip_top = static_cast<float>(r.clip[1]), clip_bottom = static_cast<float>(r.clip[3]);
    if (top + static_cast<float>(kCellBaseline) * r.s <= clip_top + kSlack || top + kInk * r.s >= clip_bottom - kSlack)
        return false;
    const float at[4] = {top, bottom, clip_top, clip_bottom};
    int ys[4] = {};
    for (int i = 0; i < 4; ++i) {
        float px = 0.0f, py = 0.0f, scale = 0.0f;
        if (!uispace::to_pixels(k.ox + (static_cast<float>(r.x) - k.ox) * k.ws, k.oy + (at[i] - k.oy) * k.ws, width, height, px, py,
                                scale))
            return true;
        ys[i] = static_cast<int>(std::lround(py));
    }
    const Box cells = {static_cast<int>(std::floor(left)), std::max(ys[0], ys[2]), static_cast<int>(std::ceil(right)),
                       std::min(ys[1], ys[3])};
    if (visible(cells, r.index, alone, frame).count == 0)
        return false;
    if (top < clip_top - kSlack)
        limit.top = ys[2];
    if (bottom > clip_bottom + kSlack)
        limit.bottom = ys[3];
    return true;
}

// `style` (look's, fitted for a text) against the size its area is built at: how many times that size the text is drawn
float shade_scale(const Look& look, const text::Style& style)
{
    return look.built > 0 ? static_cast<float>(style.size) / static_cast<float>(look.built) : 1.0f;
}

// What a text's window leaves of it: the window's place in the frame's windows (those drawn after it cut it), and `alone`: not
// cut to its own rectangle (visible)
struct Clip {
    int index = 0;
    bool alone = false;
    const Frame& frame;
    const Box* limit = nullptr; // (a chat row's: row_limit)
};

// A text's soft shadow (its area's, <area>.font.shadow; none while it has none), placed `at` (textshade.hpp: its crop unused),
// the parts of it the text's window keeps that no window drawn later covers
template <std::size_t N>
void draw_shade(void* device, text::MadeCache<N>& cache, const Look& look, const std::wstring& shown, const textshade::Place& at,
                const Clip& clip)
{
    text::Made* made = textshade::get(cache, at.area, shown, look.style);
    if (made == nullptr || !made->sprite.upload(device))
        return;
    const int x = textshade::left(*made, at), y = textshade::top(*made, at);
    Box own = {x, y, x + static_cast<int>(std::ceil(static_cast<float>(made->sprite.width()) * at.scale)),
               y + static_cast<int>(std::ceil(static_cast<float>(made->sprite.height()) * at.scale))};
    if (clip.limit != nullptr)
        own = within(own, *clip.limit);
    const Pieces pieces = visible(own, clip.index, clip.alone, clip.frame);
    for (int i = 0; i < pieces.count; ++i) {
        const text::Crop crop = {pieces.box[i].left, pieces.box[i].top, pieces.box[i].right, pieces.box[i].bottom};
        made->sprite.draw(device, x, y, at.opacity, at.scale, text::Wave{}, &crop);
    }
}

// One text from its pen's start on its baseline (a slot name: its top left at its place), as see-through as the game drew it, the
// parts of it no window drawn later covers; `shade`: its soft shadow alone, where its area has one (draw draws every text's
// before any text's letters, so a row's shadow is never over its neighbour's letters)
void draw_text(void* device, unsigned width, unsigned height, const Look& look, const Text& t, const Frame& frame, bool shade)
{
    // (a window drawn at a scale of its own: the text that many times its size, its place taken about the window's point)
    const bool scaled = t.s > 0.0f && t.s != 1.0f;
    text::Style style = look.style;
    if (scaled)
        fit_style(style, t.s);
    set_colour(style, t.colour);
    std::wstring shown(t.text, t.text + std::strlen(t.text));
    if (look.upper)
        for (wchar_t& c : shown)
            c = static_cast<wchar_t>(std::towupper(c));
    if (t.more)
        shown += kEllipsis;
    text::Sprite& sprite = g_sprites.get(shown, style);
    const float tx = scaled ? t.ox + (static_cast<float>(t.x) - t.ox) * t.s : static_cast<float>(t.x);
    const float ty = scaled ? t.oy + (static_cast<float>(t.base) - t.oy) * t.s : static_cast<float>(t.base);
    float px = 0.0f, py = 0.0f, scale = 0.0f;
    if (!frame.known[t.index] || !uispace::to_pixels(tx, ty, width, height, px, py, scale) || !sprite.upload(device))
        return;
    const int x = static_cast<int>(std::lround(px)) - sprite.pen_left() - (t.right ? sprite.advance() : 0);
    const int y = static_cast<int>(std::lround(py)) - (t.corner ? 0 : sprite.baseline());
    const float opacity = std::min(1.0f, static_cast<float>(t.colour >> 24) / 128.0f);
    if (shade) {
        const textshade::Place at = {t.area, x + sprite.pen_left(), y + sprite.baseline(), shade_scale(look, style), opacity};
        draw_shade(device, g_text_shades, look, shown, at, {t.index, t.own, frame});
        return;
    }
    const Box own = {x, y, x + sprite.width(), y + sprite.height()};
    const Pieces pieces = visible(own, t.index, t.own, frame);
    for (int i = 0; i < pieces.count; ++i) {
        const text::Crop crop = {pieces.box[i].left, pieces.box[i].top, pieces.box[i].right, pieces.box[i].bottom};
        sprite.draw(device, x, y, opacity, 1.0f, text::Wave{}, &crop);
    }
}

// A run (keep_run) on the baseline its cells have, placed on the game's letters as it's aligned and made smaller where it's longer
// than they are, as see-through as the game drew it, the parts of it no window drawn later covers; `shade`: its soft shadow alone
// (draw_text's)
void draw_run(void* device, unsigned width, unsigned height, const Look& look, const KeptRun& k, const Frame& frame, bool shade)
{
    const Run& r = k.run;
    if (!frame.known[r.index])
        return;
    const float s = r.s * k.ws;
    text::Style style = look.style;
    if (s > 0.0f && s != 1.0f)
        fit_style(style, s);
    set_colour(style, r.colour);
    std::wstring shown(k.text, k.n);
    if (look.upper)
        for (wchar_t& c : shown)
            c = static_cast<wchar_t>(std::towupper(c));
    const bool chat = r.area == VANA_FONT_CHAT;
    const float base = static_cast<float>(r.y) + static_cast<float>(kCellBaseline) * r.s, ty = k.oy + (base - k.oy) * k.ws;
    float left = 0.0f, right = 0.0f, py = 0.0f, scale = 0.0f;
    if (!uispace::to_pixels(k.ox + (static_cast<float>(r.x) - k.ox) * k.ws, ty, width, height, left, py, scale) ||
        !uispace::to_pixels(k.ox + (static_cast<float>(r.end) - k.ox) * k.ws, ty, width, height, right, py, scale))
        return;
    text::Sprite* sprite = chat ? &g_chat_sprites.get(shown, style) : &g_menu_sprites.get(shown, style);
    const float room = right - left;
    if (!chat && room > 0.0f && static_cast<float>(sprite->advance()) > room + 1.0f) {
        fit_style(style, std::max(kFitLeast, room / static_cast<float>(sprite->advance())));
        sprite = &g_menu_sprites.get(shown, style);
    }
    if (!sprite->upload(device))
        return;
    const float advance = static_cast<float>(sprite->advance());
    const float pen = r.align == Align::Right ? right - advance : r.align == Align::Centre ? (left + right - advance) * 0.5f : left;
    const int x = static_cast<int>(std::lround(pen)) - sprite->pen_left();
    const int y = static_cast<int>(std::lround(py)) - sprite->baseline();
    // (its first letter left or right of its window's rectangle: the window isn't drawn there, so its rectangle doesn't cut it.
    // The title screen's windows are drawn about their rectangle's corner: the terms' text cut in half at the screen's middle,
    // reported 2026-12-05. Above or below it is a list's row scrolled out of it, which the rectangle does cut.)
    const Box& own = frame.boxes[r.index];
    const bool inside = left >= static_cast<float>(own.left) - 1.0f && left <= static_cast<float>(own.right);
    const float opacity = std::min(1.0f, static_cast<float>(r.colour >> 24) / 128.0f);
    Box limit;
    if (!row_limit(k, left, right, width, height, frame, k.own || !inside, limit))
        return;
    if (shade) {
        const textshade::Place at = {r.area, x + sprite->pen_left(), y + sprite->baseline(), shade_scale(look, style), opacity};
        draw_shade(device, g_run_shades, look, shown, at, {r.index, k.own || !inside, frame, &limit});
        return;
    }
    const Pieces pieces = visible(within({x, y, x + sprite->width(), y + sprite->height()}, limit), r.index, k.own || !inside, frame);
    for (int i = 0; i < pieces.count; ++i) {
        const text::Crop crop = {pieces.box[i].left, pieces.box[i].top, pieces.box[i].right, pieces.box[i].bottom};
        sprite->draw(device, x, y, opacity, 1.0f, text::Wave{}, &crop);
    }
}

// The Equipment window's squares of the first one's window, row by row and left to right (a row's squares share a top, to within
// kRowGap): how many
int ordered_squares(Spot (&out)[kSquaresMost])
{
    int n = 0;
    for (int i = 0; i < g_square_count; ++i)
        if (g_squares[i].window == g_squares[0].window)
            out[n++] = g_squares[i];
    std::sort(out, out + n, [](const Spot& a, const Spot& b) { return a.y < b.y; });
    for (int i = 1, row = 0; i < n; ++i) {
        if (out[i].y - out[i - 1].y > kRowGap)
            ++row;
        out[i].row = row;
    }
    std::sort(out, out + n, [](const Spot& a, const Spot& b) { return a.row != b.row ? a.row < b.row : a.x < b.x; });
    return n;
}

// An item's icon was drawn over the middle of this square: the game's name was under it, so ours isn't drawn
bool covered(const Spot& square)
{
    const int mx = square.x + kSquareSide / 2, my = square.y + kSquareSide / 2;
    for (int i = 0; i < g_icon_count; ++i) {
        const Spot& icon = g_icons[i];
        if (icon.window == square.window && mx >= icon.x - kIconSlack && mx < icon.x + kSquareSide + kIconSlack &&
            my >= icon.y - kIconSlack && my < icon.y + kSquareSide + kIconSlack)
            return true;
    }
    return false;
}

// Each of the Equipment window's 16 slots' name, in the squares the game drew this frame that no icon covers. Nothing unless all
// 16 squares are there in four rows: the names can't be told apart otherwise
void draw_slots(void* device, unsigned width, unsigned height, const Look& look, const Frame& frame, bool shade)
{
    Spot squares[kSquaresMost] = {};
    const int n = g_square_count > 0 ? ordered_squares(squares) : 0;
    if (n != kSlots || squares[n - 1].row != kSlots / kPerRow - 1)
        return;
    static bool said = false;
    if (!said && g_icon_count > 0) { // (once: where the first square and icon were, if a name was drawn over an icon it's seen here)
        said = true;
        log::write(L"Equipment slot names: %d icons, the first at %d,%d; the squares' first at %d,%d, the last at %d,%d", g_icon_count,
                   g_icons[0].x, g_icons[0].y, squares[0].x, squares[0].y, squares[n - 1].x, squares[n - 1].y);
    }
    for (int i = 0; i < n; ++i) {
        if (covered(squares[i]))
            continue;
        Text t = {};
        t.window = squares[i].window, t.index = squares[i].index, t.x = squares[i].x + kPadLeft, t.base = squares[i].y + kPadTop;
        t.colour = kSlotColour, t.corner = true, t.area = VANA_FONT_EQUIP;
        const std::size_t length = std::strlen(kSlotNames[i]);
        std::memcpy(t.text, kSlotNames[i], length < kLetters - 1 ? length : kLetters - 1);
        draw_text(device, width, height, look, t, frame, shade);
    }
}

// The next text of the frame with `text` in it and nothing else set but what most have (no ellipsis, no scale), not yet counted;
// null with no room for one, or for a text that's empty, past ASCII or longer than a text is (the game's own letters then)
Text* next_text(const char* text)
{
    if (text == nullptr || g_count == kTextsMost)
        return nullptr;
    Text& t = g_texts[g_count];
    std::size_t n = 0;
    for (; text[n] != '\0'; ++n) {
        const auto c = static_cast<unsigned char>(text[n]);
        if (c < 0x20 || c > 0x7E || n + 1 >= kLetters)
            return nullptr;
        t.text[n] = static_cast<char>(c);
    }
    if (n == 0)
        return nullptr;
    t.text[n] = '\0';
    t.corner = false, t.right = false, t.own = false, t.more = false, t.s = 1.0f, t.ox = 0.0f, t.oy = 0.0f;
    return &t;
}

// The party list or an alliance list being drawn (`window`, placed `index`), its True Font on: its names and numbers are taken,
// at the scale the window is drawn at (hudwin's <id>.scale, which the renderer gives the game's own letters)
void enter_party(const void* window, const char* layout)
{
    const int area = party_area(layout);
    if (area < 0 || !chatfont::area_on(area))
        return;
    double s = 1.0, ox = 0.0, oy = 0.0;
    const bool scaled = hudwin::scaled(window, s, ox, oy);
    g_party_scale[0] = scaled ? static_cast<float>(s) : 1.0f;
    g_party_scale[1] = static_cast<float>(ox), g_party_scale[2] = static_cast<float>(oy);
    g_party = area;
    forget(window);
    g_when = GetTickCount();
}

// `t` (next_text's) kept in the party or alliance list being drawn, in `area`: its letters' top left at x, y (`right`: its end)
void keep_party(Text& t, int area, int x, int y, std::uint32_t colour, bool right)
{
    t.window = g_windows[g_cur].window, t.index = g_cur, t.x = x, t.base = y + kBigBaseline, t.colour = colour;
    t.area = area, t.right = right, t.own = true;
    t.s = g_party_scale[0], t.ox = g_party_scale[1], t.oy = g_party_scale[2];
    ++g_count;
    g_when = GetTickCount();
}

// A number as the lists' numbers' own size takes one (d3d8_chatfont_big.h cf_number_part): digits, with their signs and points
bool numeric(const char* text)
{
    bool digit = false;
    for (const char* c = text; *c != '\0'; ++c) {
        if (*c >= '0' && *c <= '9')
            digit = true;
        else if (std::strchr("+-.,%", *c) == nullptr)
            return false;
    }
    return digit;
}

} // namespace

bool wanted()
{
    return chatfont::area_on(VANA_FONT_ITEMS);
}

bool party_wanted()
{
    return chatfont::area_on(VANA_FONT_PARTY) || chatfont::area_on(VANA_FONT_ALLIANCE);
}

bool equip_wanted()
{
    return chatfont::area_on(VANA_FONT_EQUIP);
}

bool runs_wanted(int area)
{
    return chatfont::area_on(area);
}

Window::Window(const void* window, const char* layout)
    : was_(g_now), was_equip_(g_equip_now), was_cur_(g_cur), was_party_(g_party), was_veiled_(g_veiled), index_(-1), window_(window)
{
    g_now = g_equip_now = g_cur = g_party = -1;
    short rect[4];
    const bool items = wanted(), slots = equip_wanted(), stats = stats_wanted(), lists = party_wanted();
    const bool runs = runs_wanted(VANA_FONT_CHAT) || runs_wanted(VANA_FONT_MENUS) || runs_wanted(VANA_FONT_LISTS);
    const bool any = items || slots || stats || lists || runs || chatfont::labels_on(); // (labeltext.cpp's are cut by them too)
    g_veiled = window != nullptr && any && gameui::veiled(window);
    if (window == nullptr || !any || g_veiled || !read_rect(window, rect))
        return;
    if (g_window_count == kWindowsMost) // (the interface hidden: nothing draws, so nothing takes them)
        g_window_count = 0, g_count = 0, g_square_count = 0, g_icon_count = 0, g_run_count = 0;
    Placed& placed = g_windows[g_window_count];
    placed.window = window;
    std::memcpy(placed.rect, rect, sizeof rect);
    index_ = g_window_count++;
    g_cur = index_;
    if (stats)
        forget(window); // (its stats of an earlier draw)
    if (layout == nullptr)
        return;
    if (lists)
        enter_party(window, layout);
    if (items && list_window(layout)) {
        g_now = index_;
        forget(window);
        g_when = GetTickCount();
    }
    if (slots && equip_layout(layout)) {
        g_equip_now = index_;
        forget_spots(window);
        g_when = GetTickCount();
    }
}

bool in_equip()
{
    return g_equip_now >= 0;
}

void equip_square(int x, int y)
{
    if (g_equip_now >= 0)
        note(g_squares, g_square_count, g_windows[g_equip_now].window, g_equip_now, x, y);
}

// (The Equipment window's icon draw passes its place as two shorts read from one place on its stack, so x and y come with the next
// short in their upper half: only the lower 16 bits are the place, as the game's own draw takes them. Seen at the icon draw
// 2026-11-13: x 0x008E0142, y 0x0162008E for the place 322, 142.)
void equip_icon(int x, int y)
{
    if (g_equip_now >= 0)
        note(g_icons, g_icon_count, g_windows[g_equip_now].window, g_equip_now, static_cast<short>(x), static_cast<short>(y));
}

Window::~Window()
{
    g_now = was_;
    g_equip_now = was_equip_;
    g_cur = was_cur_;
    g_party = was_party_;
    g_veiled = was_veiled_;
    short rect[4];
    // (the rectangle as the draw left it: a window the game places as it draws is laid out inside its draw)
    if (index_ >= 0 && index_ < g_window_count && g_windows[index_].window == window_ && read_rect(window_, rect))
        std::memcpy(g_windows[index_].rect, rect, sizeof rect);
}

bool keep(int x, int y, const char* text, std::uint32_t colour)
{
    Text* const t = g_now >= 0 ? next_text(text) : nullptr;
    if (t == nullptr)
        return false; // (past ASCII, or longer than a name: the game's own letters)
    t->window = g_windows[g_now].window, t->index = g_now, t->x = x, t->base = y + kCellBaseline, t->colour = colour;
    t->area = VANA_FONT_ITEMS;
    ++g_count;
    return true;
}

bool keep_stat(int area, int x, int y, const char* text, bool right)
{
    Text* const t = g_cur >= 0 && g_cur < g_window_count && chatfont::area_on(area) ? next_text(text) : nullptr;
    if (t == nullptr)
        return false; // (past ASCII, or longer than a stat's line: the game's own letters)
    t->window = g_windows[g_cur].window, t->index = g_cur, t->x = x, t->base = y + kCellBaseline, t->colour = kStatColour;
    t->area = area, t->right = right, t->own = true;
    ++g_count;
    g_when = GetTickCount();
    return true;
}

bool keep_party_name(int x, int y, const char* text, std::uint32_t colour, int room)
{
    Text* const t = g_party >= 0 && g_cur >= 0 && g_cur < g_window_count ? next_text(text) : nullptr;
    if (t == nullptr)
        return false;
    std::size_t n = std::strlen(t->text);
    if (room <= 0 && n > kNameMost)
        n = kNameCut, t->more = true;
    t->text[n] = '\0';
    // (the pet's: the letters that fit its room in the list's font, an ellipsis after them when any are left out)
    while (room > 0 && n > 1 && chatfont::text_width(g_party, t->text) > static_cast<float>(room - (t->more ? kMoreRoom : 0)))
        t->text[--n] = '\0', t->more = true;
    gamewin::label(x, y, t->text, colour, false); // vana.gameui.window: the window's text as the game's letters gave it
    keep_party(*t, g_party, x, y, colour, false);
    return true;
}

bool keep_party_number(int x, int y, const char* text, std::uint32_t colour)
{
    if (g_party < 0 || g_cur < 0 || g_cur >= g_window_count || text == nullptr)
        return false;
    const int numbers = g_party == VANA_FONT_PARTY ? VANA_FONT_PARTY_NUMBERS : VANA_FONT_ALLIANCE_NUMBERS;
    const bool number = numeric(text);
    Text* const t = next_text(text);
    if (t == nullptr)
        return false;
    gamewin::label(x, y, t->text, colour, true);
    if (number && chatfont::area_left_out(numbers))
        return true; // (party.font.numbers.size 0: the numbers not drawn)
    keep_party(*t, number && chatfont::area_on(numbers) ? numbers : g_party, x + kBigPast, y, colour, true);
    return true;
}

int run_window()
{
    if (g_veiled)
        return -1;
    if (g_cur >= 0 && g_cur < g_window_count)
        return g_cur;
    if (g_window_count > 0 && g_windows[g_window_count - 1].window == &g_run_mark)
        return g_window_count - 1;
    if (g_window_count == kWindowsMost)
        return -1;
    Placed& placed = g_windows[g_window_count];
    placed.window = &g_run_mark;
    placed.rect[0] = placed.rect[1] = -32768, placed.rect[2] = placed.rect[3] = 32767;
    return g_window_count++;
}

int window_now()
{
    return g_veiled || g_cur < 0 || g_cur >= g_window_count ? -1 : g_cur;
}

int uncovered(int index, const Rect& own, unsigned width, unsigned height, Rect* out, int most)
{
    Pieces pieces;
    pieces.add({own.left, own.top, own.right, own.bottom});
    for (int w = index + 1; index >= 0 && w < g_window_count && pieces.count > 0; ++w) {
        const short* r = g_windows[w].rect;
        Box box;
        // (a window too small to hide anything doesn't, as in draw's frame; nor the mark for letters printed in none, no window)
        if (g_windows[w].window != &g_run_mark && r[2] - r[0] >= kMinCover && r[3] - r[1] >= kMinCover &&
            to_box(g_windows[w].rect, width, height, box))
            cut(pieces, box);
    }
    int n = 0;
    for (; n < pieces.count && n < most; ++n)
        out[n] = {pieces.box[n].left, pieces.box[n].top, pieces.box[n].right, pieces.box[n].bottom};
    return n;
}

float layer_scale(unsigned width, unsigned height)
{
    return layer_ratio(width, height);
}

bool keep_run(const Run& run, const std::wstring& text)
{
    if (g_run_count >= kRunsMost || text.empty() || run.index < 0 || run.index >= g_window_count)
        return false;
    KeptRun& k = g_runs[g_run_count++];
    k.run = run;
    k.run.s = run.s > 0.0f ? run.s : 1.0f;
    k.own = g_windows[run.index].window == &g_run_mark;
    double ws = 1.0, ox = 0.0, oy = 0.0;
    const bool scaled = !k.own && hudwin::scaled(g_windows[run.index].window, ws, ox, oy);
    k.ws = scaled ? static_cast<float>(ws) : 1.0f, k.ox = static_cast<float>(ox), k.oy = static_cast<float>(oy);
    k.n = std::min(text.size(), kRunLetters);
    std::copy_n(text.data(), k.n, k.text);
    g_when = GetTickCount();
    return true;
}

void set_stats(bool on)
{
    g_stats_on = on;
}

void draw(void* device, unsigned width, unsigned height)
{
    chattext::flush(); // (the letters printed last that no row or window ended)
    const int count = g_count, windows = g_window_count, runs = g_run_count;
    g_count = 0, g_window_count = 0, g_run_count = 0;
    Look slots;
    const bool equip = g_square_count > 0 && look_of(VANA_FONT_EQUIP, slots);
    if ((count > 0 || equip || runs > 0) && GetTickCount() - g_when <= kStale) {
        Frame frame;
        frame.windows = windows;
        for (int w = 0; w < windows; ++w) {
            const short* r = g_windows[w].rect;
            frame.known[w] = to_box(g_windows[w].rect, width, height, frame.boxes[w]);
            frame.covers[w] = r[2] - r[0] >= kMinCover && r[3] - r[1] >= kMinCover;
        }
        g_sprites.begin(device), g_text_shades.begin(device);
        Looks looks;
        looks.ratio = layer_ratio(width, height);
        if (runs > 0)
            g_chat_sprites.begin(device), g_menu_sprites.begin(device), g_run_shades.begin(device);
        // (every text's soft shadow first, where its area has one, then every text's letters: a row's shadow is never over the
        // letters of the row above it, as the letters laid one by one draw every outline before any letter, d3d8_chatfont.h cf_draw)
        for (int pass = 0; pass < 2; ++pass) {
            const bool shade = pass == 0;
            for (int i = 0; i < runs; ++i)
                if (const Look* look = looks.of(g_runs[i].run.area); look != nullptr && (look->shade || !shade))
                    draw_run(device, width, height, *look, g_runs[i], frame, shade);
            for (int i = 0; i < count; ++i)
                if (const Look* look = looks.of(g_texts[i].area); look != nullptr && (look->shade || !shade))
                    draw_text(device, width, height, *look, g_texts[i], frame, shade);
            if (equip && (slots.shade || !shade))
                draw_slots(device, width, height, slots, frame, shade);
        }
    }
    g_square_count = 0, g_icon_count = 0;
}

} // namespace vanacore::listtext
