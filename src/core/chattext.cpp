#include "chattext.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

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
constexpr int kLettersMost = 256;              // a row's letters taken before a run is handed on (a row is about 120 at most)
constexpr float kRunGap = 4.0f;                // a gap of more spaces than this: a new run, from the game's pen after it

struct Letter {
    wchar_t c;
    int x, y;             // its pen: the cell's top left, the interface's units
    float advance, space; // the game's step after it, and a space's, at its scale (the table the row is laid by)
    std::uint32_t colour; // the game's (A R G B, 80h full)
    float s;              // its scale (its cell 16 x s)
};
Letter g_letters[kLettersMost];
int g_count = 0;
int g_depth = 0;     // rows being drawn, nested
bool g_take = false; // the row's letters are taken (the chat's True Font on as it started)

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

// The spaces the gap between letters `p` and `l` (l after p on one row) stands for; -1 where l starts a run of its own (another
// row, colour or scale, a step back, or a gap wider than kRunGap spaces)
int spaces_between(const Letter& p, const Letter& l)
{
    if (l.y != p.y || l.colour != p.colour || l.s != p.s)
        return -1;
    const float gap = static_cast<float>(l.x - p.x) - p.advance;
    if (gap < -1.5f)
        return -1;
    if (!(p.space > 0.0f))
        return gap > 1.5f ? -1 : 0;
    const float spaces = gap / p.space;
    return spaces > kRunGap ? -1 : spaces < 0.5f ? 0 : static_cast<int>(std::lround(spaces));
}

// The run `text` from letter `from` handed on as one text, unless it's all spaces
void hand_on(int from, const std::wstring& text)
{
    if (text.find_first_not_of(L' ') == std::wstring::npos)
        return;
    const Letter& first = g_letters[from];
    listtext::keep_chat(first.x, first.y, text, first.colour, first.s);
}

// The letters taken so far handed on, run by run
void flush()
{
    std::wstring run;
    int start = 0;
    for (int i = 0; i < g_count; ++i) {
        const int spaces = i > start ? spaces_between(g_letters[i - 1], g_letters[i]) : 0;
        if (spaces < 0) {
            hand_on(start, run);
            run.clear(), start = i;
        } else {
            run.append(static_cast<std::size_t>(spaces), L' ');
        }
        run += g_letters[i].c;
    }
    if (g_count > 0)
        hand_on(start, run);
    g_count = 0;
}

} // namespace

Row::Row()
{
    if (g_depth++ == 0)
        g_take = listtext::chat_wanted(), g_count = 0;
}

Row::~Row()
{
    if (--g_depth == 0) {
        flush();
        g_take = false;
    }
}

bool letter(const void* renderer, int code, int x, int y, std::uint32_t colour, float sx, float sy)
{
    if (g_depth == 0 || !g_take)
        return false;
    const wchar_t c = char_of(code);
    if (c == L'\0') {
        flush(); // (an icon, the auto-translate braces: the game's own, and the run before it ends there)
        return false;
    }
    if (g_count == kLettersMost)
        flush();
    const int width = chatfont::drawn_width(code), space = chatfont::drawn_width(0);
    g_letters[g_count++] = {c, x, y, static_cast<float>(std::max(width, 0)) * sx, static_cast<float>(std::max(space, 0)) * sx,
                            modulate(corner_colour(renderer), colour), sy};
    return true;
}

} // namespace vanacore::chattext
