#include "chattext.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "../gfx/vanacore_gfx.h"
#include "chatfont.hpp"
#include "gametext.hpp"
#include "gamewin.hpp"
#include "listtext.hpp"

namespace vanacore::chattext {
namespace {

constexpr std::ptrdiff_t kCorner = 0x10;       // the renderer: its quad's first corner's colour (chatfont.cpp kCornerColours)
constexpr std::uint32_t kWhite = 0x80808080;   // the game's white, full (80h a channel)
constexpr int kAscii = 0x5F;                   // codes 0 to 0x5E: ' ' to '~'
constexpr int kOpen = 153, kClose = 154;       // cells the font draws as brackets (chatfont.cpp kExtras)
constexpr int kLettersMost = 512;              // letters taken before they're handed on (a chat row is about 120 at most)
// A gap of more spaces than this between letters: a new run, from the game's pen after it. The chat's rows are laid by the
// font's widths, so a run of them stays the game's length; the menus' by the game's, so a run there is placed at the game's pen
// again after a gap of two spaces (a column) and a number is a run of its own (lined up by its end, as the game's are)
constexpr float kChatGap = 4.0f, kMenuGap = 1.5f;

using listtext::Align;

struct Letter {
    wchar_t c;
    int x, y;             // its pen: the cell's top left, the interface's units
    float advance, space; // the game's step after it, and a space's, at its scale (the table the row is laid by)
    std::uint32_t colour; // the game's (A R G B, 80h full)
    float s;              // its scale (its cell 16 x s)
    int area;             // the True Font area it's in (VANA_FONT_*)
    int index;            // listtext::run_window's as it was printed
    Align align;
    bool clipped;         // a chat row's letter: clip is the game's as it was printed (left, top, right, bottom)
    int clip[4];
};
Letter g_letters[kLettersMost];
int g_count = 0;
int g_depth = 0;            // chat rows being drawn, nested
bool g_take = false;        // the row's letters are taken (the chat's True Font on as it started)
Align g_align = Align::Left; // the game's text draw printing now (right-aligned, centred; Aligned)

std::uint32_t corner_colour(const void* renderer)
{
    __try {
        return *reinterpret_cast<const std::uint32_t*>(static_cast<const char*>(renderer) + kCorner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kWhite;
    }
}

// The letter printer's colour `arg` over the quad's own `corner` (80h a channel full each), as its letter comes out
std::uint32_t modulate(std::uint32_t corner, std::uint32_t arg)
{
    std::uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const std::uint32_t v = ((corner >> shift) & 0xFFu) * ((arg >> shift) & 0xFFu) / 0x80u;
        out |= std::min<std::uint32_t>(v, 0xFFu) << shift;
    }
    return out;
}

// The character letter `code` of the font sheet is, 0 for none (an icon) or more than one
wchar_t char_of(int code)
{
    if (code >= 0 && code < kAscii)
        return static_cast<wchar_t>(0x20 + code);
    if (code == kOpen || code == kClose)
        return code == kOpen ? L'[' : L']';
    const std::string bytes = gamewin::letter_bytes(code);
    const std::wstring wide = bytes.empty() ? std::wstring() : gametext::to_wide(bytes);
    return wide.size() == 1 ? wide[0] : L'\0';
}

bool numeral(wchar_t c)
{
    return (c >= L'0' && c <= L'9') || c == L'+' || c == L'-' || c == L'.' || c == L',' || c == L'%' || c == L'/';
}

// The spaces the gap between letters `p` and `l` (l after p) stands for; -1 where l starts a run of its own (another row,
// colour, scale, area, window or draw, a step back, a gap wider than the area's, or a number after a word in the menus)
int spaces_between(const Letter& p, const Letter& l)
{
    if (l.y != p.y || l.colour != p.colour || l.s != p.s || l.area != p.area || l.index != p.index || l.align != p.align ||
        l.clipped != p.clipped || std::memcmp(l.clip, p.clip, sizeof l.clip) != 0)
        return -1;
    const float gap = static_cast<float>(l.x - p.x) - p.advance;
    if (gap < -1.5f)
        return -1;
    if (!(p.space > 0.0f))
        return gap > 1.5f ? -1 : 0;
    const float spaces = gap / p.space;
    const int n = spaces < 0.5f ? 0 : static_cast<int>(std::lround(spaces));
    if (spaces > (l.area == VANA_FONT_CHAT ? kChatGap : kMenuGap))
        return -1;
    // (a number after a word, a space between: the game's column of numbers, lined up by its end, "Cure II   12")
    const bool spaced = n > 0 || p.c == L' ';
    return l.area != VANA_FONT_CHAT && l.align == Align::Left && spaced && numeral(l.c) && !numeral(p.c) ? -1 : n;
}

bool numeric(const std::wstring& text)
{
    bool digit = false;
    for (const wchar_t c : text) {
        if (!numeral(c) && c != L' ')
            return false;
        digit = digit || (c >= L'0' && c <= L'9');
    }
    return digit;
}

// The run `text` of letters `from` to `to` (in) handed on as one text, unless it's all spaces
void hand_on(int from, int to, const std::wstring& text)
{
    if (text.find_first_not_of(L' ') == std::wstring::npos)
        return;
    const Letter& first = g_letters[from];
    const Letter& last = g_letters[to];
    listtext::Run run = {};
    run.area = first.area, run.index = first.index, run.x = first.x, run.y = first.y, run.colour = first.colour, run.s = first.s;
    run.end = last.x + static_cast<int>(std::lround(last.advance));
    // (a number in the menus lined up by its end, as the game's columns of them are; the chat's from their pens)
    run.align = first.align != Align::Left || first.area == VANA_FONT_CHAT || !numeric(text) ? first.align : Align::Right;
    run.clipped = first.clipped;
    std::memcpy(run.clip, first.clip, sizeof run.clip);
    listtext::keep_run(run, text);
}

// Whether `area`'s letters are taken outside a chat row: the menus' and Menu Lists' (the other areas are still the graphics
// layer's letters: d3d8_chatfont.h)
bool taken(int area)
{
    return (area == VANA_FONT_MENUS || area == VANA_FONT_LISTS) && listtext::runs_wanted(area);
}

} // namespace

void flush()
{
    std::wstring run;
    int start = 0;
    for (int i = 0; i < g_count; ++i) {
        const int spaces = i > start ? spaces_between(g_letters[i - 1], g_letters[i]) : 0;
        if (spaces < 0) {
            hand_on(start, i - 1, run);
            run.clear(), start = i;
        } else {
            run.append(static_cast<std::size_t>(spaces), L' ');
        }
        run += g_letters[i].c;
    }
    if (g_count > 0)
        hand_on(start, g_count - 1, run);
    g_count = 0;
}

Row::Row()
{
    if (g_depth++ == 0) {
        flush(); // (the menus' letters before it)
        g_take = listtext::runs_wanted(VANA_FONT_CHAT);
    }
}

Row::~Row()
{
    if (--g_depth == 0) {
        flush();
        g_take = false;
    }
}

Aligned::Aligned(listtext::Align align) : was_(g_align)
{
    flush(); // (a text of its own: not run on from the letters before it)
    g_align = align;
}

Aligned::~Aligned()
{
    flush();
    g_align = was_;
}

bool letter(const void* renderer, int code, int x, int y, std::uint32_t colour, float sx, float sy)
{
    int area = VANA_FONT_CHAT;
    if (g_depth > 0) {
        if (!g_take)
            return false;
    } else if (!taken(area = vanacore_gfx_text_area_now())) {
        return false;
    }
    const wchar_t c = char_of(code);
    if (c == L'\0') {
        flush(); // (an icon, the auto-translate braces: the game's own, and the run before it ends there)
        return false;
    }
    const int index = listtext::run_window();
    if (index < 0)
        return false; // (a window an addon hides: drawn into nothing, its letters with it)
    if (g_count == kLettersMost)
        flush();
    const int width = chatfont::drawn_width(code), space = chatfont::drawn_width(0);
    // (a chat row's clip, as the game has it now: it draws rows that clip hides, listtext.cpp draw_run)
    std::uint32_t vp[4] = {};
    if (g_depth > 0)
        vanacore_gfx_clip_now(vp);
    g_letters[g_count++] = {c,
                            x,
                            y,
                            static_cast<float>(std::max(width, 0)) * sx,
                            static_cast<float>(std::max(space, 0)) * sx,
                            modulate(corner_colour(renderer), colour),
                            sy,
                            area,
                            index,
                            g_depth > 0 ? Align::Left : g_align,
                            g_depth > 0 && vp[2] > 0 && vp[3] > 0,
                            {static_cast<int>(vp[0]), static_cast<int>(vp[1]), static_cast<int>(vp[0] + vp[2]),
                             static_cast<int>(vp[1] + vp[3])}};
    return true;
}

} // namespace vanacore::chattext
