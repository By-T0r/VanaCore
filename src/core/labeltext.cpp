#include "labeltext.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cwctype>
#include <string>

#include "../gfx/vanacore_gfx.h"
#include "chatfont.hpp"
#include "gameui.hpp"
#include "hudwin.hpp"
#include "listtext.hpp"
#include "text.hpp"
#include "textcache.hpp"
#include "uispace.hpp"

namespace vanacore::labeltext {
namespace {

// The windows taken, by their layout's own name's first letters (after "menu    "): what the Config list opens (its input,
// FUN_10194EC0, read live 2026-11-12: conf2win, conf3win, conf4, conf6win, conf7, conf12wi, conf13wi, conftxtc, cfilter,
// fxfilter) and what those open (conf5win, conf5w1, conf5w2, conf11l, conf11s, textcol1 to 3, confyn). The Config list
// ("configwi") and its Windows and Log lists ("conf5m", "conf11m") are the main menu's windows: left out below. The main menu's
// windows are taken too (chatfont::main_menu_window: "menuwind" and "socialme", one list in VanaCore's, and the menus they open
// in its place), their buttons' labels in mainmenu.font: laid one letter at a time from the game's, the same letter came out a
// pixel different from one label to the next, "Bazaar" not quite like the rest (reported 2026-12-08: "is this glyph replacement
// or true text replacement?").
constexpr const char* kWindows[] = {"conf", "cfilter ", "fxfilter", "textcol"};
constexpr std::ptrdiff_t kLayoutName = 0x46; // a layout's name, 16 letters
constexpr std::ptrdiff_t kRect = 0x3A;       // a window's left, top, right and bottom (shorts, the interface's units)

// A shape (buttons.cpp's): its quads' list (+4: the first node, a node's next at +0, its quad at +10h) and their count (+14h).
// A quad (jplabels.cpp's): its picture's width and height (+8, +0Ah) and place (+0Ch, +0Eh) on its texture, texels; its
// blending's A (+2Eh: 2, taken away: a label's shadow copy); its texture's name (+32h, 16 letters); its first corner's colour
// (+60h: B G R A, 80h full, doubled as it's drawn); its corners in the shape's units, x shorts at +C0h and y at +C8h.
// Read live 2026-11-12 ("menu    conf12wi", Misc. 3): the frame's shape is 154 quads, its background ("menu    newtex"), the
// title's bar ("menu    gauge") and letters, then for each setting a bullet, its name's letters and its options' wells
// ("menu    buttonto"); a name's letters stand on one line (each sprite's top plus its own baseline), each starting where the
// last ends (within a unit either way), a space 4 units; no shadow copies. An option's shape (88 x 16): its two bars, its
// label's shadow (A 2, alpha 31h, 2 units right and down of the letters), then its letters (alpha C0h).
constexpr std::ptrdiff_t kList = 4, kCount = 0x14, kNodeQuad = 0x10;
constexpr std::ptrdiff_t kSize = 0x08, kPlace = 0x0C, kBlendA = 0x2E, kName = 0x32, kTint = 0x60, kOwnX = 0xC0, kOwnY = 0xC8;
// The bold slanted letters of the windows' own pictures are another sheet's ("menu    menu2fon"): the Chat Filters' "Hold" and
// "OFF", each a quad a texel to a unit as the labels' are. Left the game's (True Font's laid one by one over them), the cursor's
// hand and the mouse's pointer over one gave that letter back to the game's font (reported 2026-12-06).
constexpr char kLetterSheet[] = "font    font    ", kCaptionSheet[] = "menu    menu2fon", kBar[] = "menu    button";
constexpr int kTakenAway = 2;
constexpr int kQuadsMost = 2048, kLettersMost = 768, kLabelsMost = 128, kDepthMost = 4;
constexpr std::size_t kTextSize = 48; // a label's letters kept ("Furniture Camera Collision" is 26)
constexpr int kSpace = 3;             // a gap this wide between a label's letters is a space (gamewin.cpp's)
// ... and in a label the game squeezes to fit its button (its letters' quads narrower than their texels, "Communication" 7 units
// for 9; the main menu's alone, mainmenu.font.fixed): its spaces are 2 ("Alter Ego Points", "Remove Member", "Edit Equip. Set":
// ROM\119\51.DAT's labels, every gap of 2 in one a space)
constexpr int kSqueezedSpace = 2;
constexpr int kJoin = 8;             // ... and one wider than this another label on the line ("Min" and "Max")
constexpr int kOverlap = 4;           // a letter may start this far left of the last's end (a "y" under the next letter)
constexpr int kUnderMost = 4;         // a label's shadow copy stands no further than this right and down of it
constexpr int kEdge = 2;              // a label may pass its window's edge by this and still be taken

struct Letter {
    const char* quad;
    short left, right, top, bottom; // its own corners' box, the shape's units
    short base;                     // what it stands on
    char c;                         // 0: not a label's letter, or not drawn a texel to a unit
    bool shadow;
    bool squeezed; // drawn narrower than its texels (a main menu label the game squeezes)
    std::uint32_t tint; // A R G B
    short label;        // its label in the frame's, -1 none
};
enum State : std::uint8_t { kUndecided, kTaken, kLeft };
struct Label {
    char text[kTextSize];
    std::uint8_t n;                // its letters (and spaces)
    short left, right, top, bottom, base;
    std::uint32_t tint;
    bool shadow, ok;               // ok: every letter of it known, and room for them
    bool squeezed;                 // a letter of it drawn narrower than its texels (kSqueezedSpace)
    short of;                     // a shadow copy's label, -1 none found
    short under_x, under_y;        // a label's shadow copy: how far right and down of it,
    std::uint8_t under;            // ... and its alpha (0: it has none)
    State state;                   // this draw: taken (drawn whole) or left to the game
    bool kept;
};
// The shape being drawn's letters and labels (a shape drawn inside another's draw: its own)
struct Frame {
    const void* window;
    short rect[4];
    bool button;  // bars in it: its labels are the buttons' (in a main menu window, the main menu's)
    bool menu;    // a main menu window's
    bool squeeze; // ... whose squeezed labels are taken too (mainmenu.font.fixed)
    float scale[3]; // its window's scale and the point it's about (Now's)
    Letter letters[kLettersMost];
    int count;
    Label labels[kLabelsMost];
    int label_count;
    int next; // the letter after the last one found (they're drawn in the shape's order)
};
Frame g_frames[kDepthMost];
int g_depth = 0;

// The window being drawn, if it's one taken
struct Now {
    const void* window;
    short rect[4];
    bool menu;      // a main menu window (chatfont::main_menu_window), not a Config window
    float scale[3]; // its scale (hudwin's <id>.scale, mainmenu.scale; 1 none) and the point it's about
};
Now g_now = {};

struct Text {
    const void* window;
    int index;            // its window's place in the frame's windows (listtext::window_now; -1 none): what's drawn after it
    float scale[3];       // its window's scale and the point it's about (Frame's)
    int area;             // VANA_FONT_BUTTONS, VANA_FONT_MAINMENU or VANA_FONT_TITLES
    int x, base;          // its pen's start and its baseline, the interface's units
    std::uint32_t colour; // as drawn: A R G B, FFh full
    short under_x, under_y;
    std::uint8_t under; // its shadow copy's alpha as drawn, 0 none
    char text[kTextSize];
};
constexpr int kTextsMost = 256;
Text g_texts[kTextsMost] = {}; // this frame's, kept as the game drew its windows (draw takes them)
int g_count = 0;
DWORD g_when = 0;             // GetTickCount as a window taken was last drawn
constexpr DWORD kStale = 250; // texts older than this were never drawn (the interface hidden): dropped

// The texts' pictures, each made once and kept while it's drawn (textcache.hpp): the main menu's two dozen labels, a list it
// opened and a Config window, each with its game's shadow copy, at once
text::SpriteCache<256> g_sprites;
text::MadeCache<64> g_shades; // ... and their soft shadows (<area>.font.shadow), where their area has one

template <typename T> T at(const void* base, std::ptrdiff_t offset)
{
    T value;
    std::memcpy(&value, static_cast<const char*>(base) + offset, sizeof value);
    return value;
}

bool read_rect(const void* window, short (&rect)[4])
{
    __try {
        std::memcpy(rect, static_cast<const char*>(window) + kRect, sizeof rect);
        return rect[2] > rect[0] && rect[3] > rect[1];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The texts kept for `window` at a draw before (it's drawn again), and another window's that start under it: let go
void forget(const void* window, const short (&rect)[4])
{
    int n = 0;
    for (int i = 0; i < g_count; ++i) {
        const Text& t = g_texts[i];
        const bool under = t.x >= rect[0] && t.x < rect[2] && t.base >= rect[1] && t.base < rect[3];
        if (t.window != window && !under)
            g_texts[n++] = t;
    }
    g_count = n;
}

// A letter of `quad`: known where its sprite is a label's letter drawn a texel to a unit, or (`squeeze`) narrower across alone
void read_letter(const char* quad, bool caption, bool squeeze, Letter& l)
{
    short xs[4], ys[4];
    std::memcpy(xs, quad + kOwnX, sizeof xs);
    std::memcpy(ys, quad + kOwnY, sizeof ys);
    l.quad = quad;
    l.left = *std::min_element(xs, xs + 4), l.right = *std::max_element(xs, xs + 4);
    l.top = *std::min_element(ys, ys + 4), l.bottom = *std::max_element(ys, ys + 4);
    l.shadow = at<std::uint8_t>(quad, kBlendA) == kTakenAway;
    l.tint = at<std::uint32_t>(quad, kTint);
    l.label = -1;
    int base = 0;
    const int u = at<std::uint16_t>(quad, kPlace), v = at<std::uint16_t>(quad, kPlace + 2);
    const int w = at<std::uint16_t>(quad, kSize), across = l.right - l.left;
    l.squeezed = across > 0 && across < w;
    const bool known = (caption ? chatfont::caption_letter(u, v, l.c, base) : chatfont::label_letter(u, v, l.c, base)) &&
                       (across == w || (squeeze && l.squeezed)) && l.bottom - l.top == at<std::uint16_t>(quad, kSize + 2);
    if (!known)
        l.c = 0;
    l.base = static_cast<short>(l.top + base);
}

// `shape`'s letters (the label sheet's quads) and whether it has a button's bars; false: it couldn't be read, or it's past
// what's kept (nothing of it is taken then)
bool collect(Frame& f, const char* shape)
{
    __try {
        const int count = at<int>(shape, kCount);
        const char* node = at<const char*>(shape, kList);
        if (count <= 0 || count > kQuadsMost)
            return false;
        for (int i = 0; i < count && node != nullptr; ++i, node = at<const char*>(node, 0)) {
            const char* quad = at<const char*>(node, kNodeQuad);
            if (quad == nullptr)
                continue;
            if (std::memcmp(quad + kName, kBar, sizeof kBar - 1) == 0)
                f.button = true;
            const bool caption = std::memcmp(quad + kName, kCaptionSheet, sizeof kCaptionSheet - 1) == 0;
            if (!caption && std::memcmp(quad + kName, kLetterSheet, sizeof kLetterSheet - 1) != 0)
                continue;
            if (f.count == kLettersMost)
                return false;
            read_letter(quad, caption, f.squeeze, f.letters[f.count++]);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Letter b goes on after a: of its pass, on its line, in its colour, beside it
bool joined(const Letter& a, const Letter& b)
{
    const int gap = b.left - a.right;
    return a.shadow == b.shadow && a.base == b.base && a.tint == b.tint && gap >= -kOverlap && gap <= kJoin;
}

int begin_label(Frame& f, const Letter& first)
{
    Label& label = f.labels[f.label_count];
    label = {};
    label.left = label.right = first.left, label.top = first.top, label.bottom = first.bottom, label.base = first.base;
    label.tint = first.tint, label.shadow = first.shadow, label.ok = true, label.of = -1;
    return f.label_count++;
}

void add_letter(Label& label, const Letter& l)
{
    const auto push = [&label](char c) {
        if (c == 0 || label.n + 1u >= kTextSize)
            label.ok = false;
        else
            label.text[label.n++] = c;
    };
    label.squeezed |= l.squeezed;
    if (label.n > 0 && l.left - label.right >= (label.squeezed ? kSqueezedSpace : kSpace))
        push(' ');
    push(l.c);
    label.right = std::max(label.right, l.right);
    label.top = std::min(label.top, l.top), label.bottom = std::max(label.bottom, l.bottom);
}

// The frame's letters put together into labels: each pass's (the letters', then the shadow copies'), line by line, left to right
void group(Frame& f)
{
    static short order[kLettersMost];
    for (int i = 0; i < f.count; ++i)
        order[i] = static_cast<short>(i);
    std::sort(order, order + f.count, [&f](short a, short b) {
        const Letter &x = f.letters[a], &y = f.letters[b];
        if (x.shadow != y.shadow)
            return y.shadow;
        if (x.base != y.base)
            return x.base < y.base;
        return x.left != y.left ? x.left < y.left : a < b;
    });
    int current = -1;
    const Letter* last = nullptr;
    for (int i = 0; i < f.count; ++i) {
        Letter& l = f.letters[order[i]];
        if (last == nullptr || !joined(*last, l))
            current = f.label_count < kLabelsMost ? begin_label(f, l) : -1;
        if (current >= 0)
            add_letter(f.labels[current], l);
        l.label = static_cast<short>(current);
        last = &l;
    }
}

// Shadow copy `shadow` is label `main`'s: its letters, a little right and down of it
bool shadow_of(const Label& shadow, const Label& main)
{
    const int dx = shadow.left - main.left, dy = shadow.base - main.base;
    return !main.shadow && main.ok && main.under == 0 && dx >= 0 && dx <= kUnderMost && dy >= 0 && dy <= kUnderMost &&
           std::strcmp(shadow.text, main.text) == 0;
}

// Each shadow copy told which label it's under (it's left out with it, and the text gets one of its own)
void pair_shadows(Frame& f)
{
    for (int s = 0; s < f.label_count; ++s) {
        Label& shadow = f.labels[s];
        if (!shadow.shadow || !shadow.ok)
            continue;
        for (int m = 0; m < f.label_count && shadow.of < 0; ++m) {
            Label& main = f.labels[m];
            if (!shadow_of(shadow, main))
                continue;
            shadow.of = static_cast<short>(m);
            main.under_x = static_cast<short>(shadow.left - main.left), main.under_y = static_cast<short>(shadow.base - main.base);
            main.under = static_cast<std::uint8_t>(std::max<std::uint32_t>(1, shadow.tint >> 24));
        }
    }
}

Letter* find(Frame& f, const char* quad)
{
    for (int i = 0; i < f.count; ++i) {
        const int at = (f.next + i) % f.count;
        if (f.letters[at].quad == quad) {
            f.next = at + 1;
            return &f.letters[at];
        }
    }
    return nullptr;
}

int area_of(const Frame& f)
{
    // (as d3d8_chatfont.h cf_what takes a label's letter: a button's in a main menu window the main menu's, any other the
    // buttons', the rest the titles')
    if (!f.button)
        return VANA_FONT_TITLES;
    return f.menu ? VANA_FONT_MAINMENU : VANA_FONT_BUTTONS;
}

// Whether `label`, its shape drawn at x, y at a scale, is drawn whole: at the game's own size, its font True Font's, all of it
// inside its window (what's past the window the game cuts, and VanaCore's text isn't cut: the game's letters there)
bool takes(const Frame& f, const Label& label, int x, int y, float sx, float sy)
{
    if (std::fabs(sx - 1.0f) > 0.001f || std::fabs(sy - 1.0f) > 0.001f || g_count == kTextsMost || !chatfont::area_on(area_of(f)))
        return false;
    return x + label.left >= f.rect[0] - kEdge && x + label.right <= f.rect[2] + kEdge && y + label.top >= f.rect[1] - kEdge &&
           y + label.bottom <= f.rect[3] + kEdge;
}

// A quad's colour as it's drawn in `colour`: each channel the two multiplied, 80h full in both, doubled
std::uint32_t drawn_colour(std::uint32_t tint, std::uint32_t colour)
{
    std::uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8)
        out |= std::min<std::uint32_t>(255, (tint >> shift & 0xFF) * (colour >> shift & 0xFF) / 64) << shift;
    return out;
}

void keep(const Frame& f, const Label& label, int x, int y, std::uint32_t colour)
{
    Text& t = g_texts[g_count++]; // (takes saw there's room)
    t.window = f.window, t.area = area_of(f), t.index = listtext::window_now();
    std::memcpy(t.scale, f.scale, sizeof t.scale);
    t.x = x + label.left, t.base = y + label.base;
    t.colour = drawn_colour(label.tint, colour);
    t.under_x = label.under_x, t.under_y = label.under_y;
    t.under = static_cast<std::uint8_t>(std::min<std::uint32_t>(255, label.under * (colour >> 24) / 64));
    std::memcpy(t.text, label.text, sizeof t.text);
}

// A text's look: its area's True Font as built with its outline in the same picture, in the colour the game drew its letters
// in. False while the area's letters are left out (its size 0)
bool style_of(const Text& t, text::Style& style, bool& upper)
{
    text::Style letters, stroked;
    float opacity = 0.0f;
    if (!chatfont::area_style(t.area, letters, stroked, upper, opacity))
        return false;
    style = letters;
    for (int i = 0; i < 3; ++i)
        style.color[i] = static_cast<float>(t.colour >> (16 - 8 * i) & 0xFF);
    style.color[3] = 1.0f;
    style.stroke = stroked.stroke, style.exact_stroke = stroked.exact_stroke;
    style.stroke_color[3] = stroked.stroke > 0 ? opacity : 0.0f;
    style.background[3] = 0.0f;
    return true;
}

// `style` `ratio` times its size: its letters and its outline that much (as listtext.cpp's texts are)
void fit(text::Style& style, float ratio)
{
    if (ratio == 1.0f)
        return;
    style.size = std::max(1, static_cast<int>(std::lround(static_cast<float>(style.size) * ratio)));
    style.exact_stroke *= ratio;
    style.stroke = static_cast<int>(std::ceil(style.exact_stroke));
}

// Where a text is drawn: its window's place in the frame's windows (those drawn after it cut it), its area (VANA_FONT_*), the
// drawn pixels, and how many times its area's own size it's drawn (the layer's ratio by its window's scale)
struct Place {
    int index, area;
    unsigned width, height;
    float scale;
};
constexpr int kPartsMost = 16; // the pieces the windows over a text leave of it (listtext.cpp's)

// `sprite` with its top left at x, y, `scale` times its size: the parts of it no window drawn after the text's covers
void draw_cut(void* device, const text::Sprite& sprite, const Place& at, int x, int y, float opacity, float scale)
{
    const listtext::Rect own = {x, y, x + static_cast<int>(std::ceil(static_cast<float>(sprite.width()) * scale)),
                                y + static_cast<int>(std::ceil(static_cast<float>(sprite.height()) * scale))};
    listtext::Rect parts[kPartsMost];
    const int n = listtext::uncovered(at.index, own, at.width, at.height, parts, kPartsMost);
    for (int i = 0; i < n; ++i) {
        const text::Crop crop = {parts[i].left, parts[i].top, parts[i].right, parts[i].bottom};
        sprite.draw(device, x, y, opacity, scale, text::Wave{}, &crop);
    }
}

void draw_sprite(void* device, const std::wstring& text, const text::Style& style, const Place& at, int x, int y, float opacity)
{
    text::Sprite& sprite = g_sprites.get(text, style);
    if (sprite.upload(device))
        draw_cut(device, sprite, at, x - sprite.pen_left(), y - sprite.baseline(), opacity, 1.0f);
}

// `shown`'s soft shadow under it where its area has one (<area>.font.shadow; false none), the text's pen at x, y on its
// baseline: made at the area's own size (`style` the text's as its area has it), drawn at the text's
bool draw_shade(void* device, const std::wstring& shown, const text::Style& style, const Place& at, int x, int y, float opacity)
{
    chatfont::Shadow soft;
    const int area = at.area;
    if (!chatfont::area_shadow(area, soft))
        return false;
    text::Style font = style; // (the shadow goes by the letters' font, not their colour: the cursor's gold has the same one)
    font.color[0] = font.color[1] = font.color[2] = 0.0f;
    const text::MadeCache<64>::Extra extra = {soft.blur, soft.thick, static_cast<float>(soft.x), static_cast<float>(soft.y),
                                              soft.opacity, static_cast<float>(area)};
    text::Made& made = g_shades.get(shown, font, extra, [&](std::vector<std::uint32_t>& pixels, int& w, int& h, int& at_x, int& at_y) {
        return chatfont::shadow_picture(area, shown, pixels, w, h, at_x, at_y);
    });
    if (made.any && made.sprite.upload(device))
        draw_cut(device, made.sprite, at, x + static_cast<int>(std::lround(static_cast<float>(made.x) * at.scale)),
                 y + static_cast<int>(std::lround(static_cast<float>(made.y) * at.scale)), opacity, at.scale);
    return true;
}

// One text from its pen's start on its baseline, as see-through as the game drew its letters, `ratio` (the layer's,
// listtext::layer_scale) times its area's size. Under it its area's soft shadow, where it has one, else under a font with no
// outline the game's shadow, a black copy where the game's stood (an outline or the soft shadow stands in for it, as for the
// letters kept one by one). What a window drawn after its own covers is cut away.
void draw_text(void* device, unsigned width, unsigned height, float ratio, const Text& t)
{
    // (a window drawn at a scale of its own: the text that many times its size, its place taken about the window's point)
    const float s = t.scale[0];
    const float tx = t.scale[1] + (static_cast<float>(t.x) - t.scale[1]) * s;
    const float ty = t.scale[2] + (static_cast<float>(t.base) - t.scale[2]) * s;
    text::Style style;
    bool upper = false;
    float px = 0.0f, py = 0.0f, scale = 0.0f;
    if (!style_of(t, style, upper) || !uispace::to_pixels(tx, ty, width, height, px, py, scale))
        return;
    const text::Style own = style;
    const Place at = {t.index, t.area, width, height, ratio * s};
    fit(style, at.scale);
    std::wstring shown(t.text, t.text + std::strlen(t.text));
    if (upper)
        for (wchar_t& c : shown)
            c = static_cast<wchar_t>(std::towupper(c));
    const int x = static_cast<int>(std::lround(px)), y = static_cast<int>(std::lround(py));
    const float opacity = static_cast<float>(t.colour >> 24) / 255.0f;
    if (!draw_shade(device, shown, own, at, x, y, opacity) && t.under != 0 && style.stroke == 0) {
        text::Style dark = style;
        dark.color[0] = dark.color[1] = dark.color[2] = 0.0f;
        draw_sprite(device, shown, dark, at, x + static_cast<int>(std::lround(static_cast<float>(t.under_x) * scale * s)),
                    y + static_cast<int>(std::lround(static_cast<float>(t.under_y) * scale * s)), static_cast<float>(t.under) / 255.0f);
    }
    draw_sprite(device, shown, style, at, x, y, opacity);
}

} // namespace

bool config_window(const char* layout)
{
    const char* name = layout + kLayoutName;
    if (std::memcmp(name, "menu    ", 8) != 0)
        return false;
    for (const char* window : kWindows)
        if (std::strncmp(name + 8, window, std::strlen(window)) == 0)
            return !chatfont::main_menu_window(layout) && !chatfont::action_menu_window(layout);
    return false;
}

Window::Window(const void* window, const char* layout) : was_(g_now.window), was_menu_(g_now.menu)
{
    std::memcpy(was_scale_, g_now.scale, sizeof was_scale_);
    std::memcpy(was_rect_, g_now.rect, sizeof was_rect_);
    g_now = {};
    if (window == nullptr || layout == nullptr || !chatfont::labels_on())
        return;
    const bool menu = chatfont::main_menu_window(layout);
    if (!(menu || config_window(layout)) || gameui::veiled(window) || !read_rect(window, g_now.rect))
        return;
    g_now.window = window, g_now.menu = menu;
    // (a window drawn at a scale of its own: its labels that many times their size about its point; read off the window and
    // its settings, as hudwin's Scaled reads it around the draw)
    double s = 1.0, ox = 0.0, oy = 0.0;
    const bool scaled = hudwin::scaled(window, s, ox, oy) && s > 0.0;
    g_now.scale[0] = scaled ? static_cast<float>(s) : 1.0f;
    g_now.scale[1] = static_cast<float>(ox), g_now.scale[2] = static_cast<float>(oy);
    forget(window, g_now.rect);
    g_when = GetTickCount();
}

Window::~Window()
{
    g_now.window = was_;
    std::memcpy(g_now.rect, was_rect_, sizeof was_rect_);
    g_now.menu = was_menu_;
    std::memcpy(g_now.scale, was_scale_, sizeof was_scale_);
}

Shape::Shape(const void* shape) : pushed_(false)
{
    if (g_now.window == nullptr || shape == nullptr || g_depth == kDepthMost)
        return;
    Frame& f = g_frames[g_depth++];
    pushed_ = true;
    f.window = g_now.window, f.button = false, f.count = 0, f.label_count = 0, f.next = 0;
    f.menu = g_now.menu, f.squeeze = g_now.menu && chatfont::label_fixed();
    std::memcpy(f.scale, g_now.scale, sizeof f.scale);
    std::memcpy(f.rect, g_now.rect, sizeof f.rect);
    if (!collect(f, static_cast<const char*>(shape))) {
        f.count = 0;
        return;
    }
    group(f);
    pair_shadows(f);
}

Shape::~Shape()
{
    if (pushed_ && g_depth > 0)
        --g_depth;
}

bool letter(const char* quad, int x, int y, float sx, float sy, std::uint32_t colour)
{
    if (g_depth == 0)
        return false;
    Frame& f = g_frames[g_depth - 1];
    const Letter* l = find(f, quad);
    if (l == nullptr || l->label < 0)
        return false;
    const Label& own = f.labels[l->label];
    if (!own.ok || (own.shadow && own.of < 0))
        return false; // (a sprite not known in it, or a shadow copy of no label taken: the game's)
    Label& label = own.shadow ? f.labels[own.of] : f.labels[l->label];
    if (label.state == kUndecided)
        label.state = takes(f, label, x, y, sx, sy) ? kTaken : kLeft;
    if (label.state != kTaken)
        return false;
    if (!own.shadow && !label.kept) { // (at a letter, not its shadow copy: buttons.cpp gives the letters their colour)
        label.kept = true;
        keep(f, label, x, y, colour);
    }
    return true;
}

bool wants_quads()
{
    return chatfont::labels_on();
}

void draw(void* device, unsigned width, unsigned height)
{
    const int count = g_count;
    g_count = 0;
    if (count == 0 || GetTickCount() - g_when > kStale)
        return;
    g_sprites.begin(device);
    g_shades.begin(device);
    const float ratio = listtext::layer_scale(width, height);
    for (int i = 0; i < count; ++i)
        draw_text(device, width, height, ratio, g_texts[i]);
}

} // namespace vanacore::labeltext
