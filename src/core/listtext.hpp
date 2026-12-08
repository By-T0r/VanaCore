#pragma once

#include <cstdint>
#include <string>

// The item lists' names as VanaCore's own text: each name in the Items, Satchel, Mog storage and bank lists one whole text in
// True Font (the items' area: items.font), drawn in VanaCore's interface pass where the game prints it, as the macro bar's names
// are (macrotext.cpp).
// Before, the game's letters were kept as it drew them and True Font's laid in their place a word at a time: whatever the game
// drew over one after it (the cursor's box, Use / Drop opened over the list) gave that letter back to the game's font at the game's
// place, so under the cursor a name was in two fonts and a long one's last letter stood apart from it (reported 2026-11-13:
// "Hydro Baghnakh  s"; asked for: "make inventory true text boxes and not just texture replacements, since we should know the
// full proper text being passed in").
//   The name is taken at the game's coloured text draw (0x10129A40, itemrarity.cpp's hook: x, y, the text, its colour) from a list's
//   cell (the cell drawer's code), in a list window (told apart by its layout's name), with the colour the game or items.equipped
//   and items.rarity gave it; the game prints nothing for it.
//   The text is drawn over the game's picture, so a window the game drew after the list (Use / Drop, a Yes / No box, the quantity
//   box) is over it: the text is cut where such a window's rectangle starts, and where the list's own ends.
// A name past ASCII, a list window whose rectangle can't be read, or the items' True Font off: the game's own letters.
//
// The Equipment window's slot names the same way (reported 2026-11-13, "are we doing texture replacements? we should just be hiding
// the vanilla textures and writing out as pure text box our own, with custom padding from the top left of the square"): the game's
// letters left out (chatfont.cpp: vanacore_gfx_hide_letters, as equip.font=hide does), and each of its 16 squares' name ("Main",
// "Sub", ... "Ear 1", "Ring 2": always the same words) one whole text in the Equipment Slots' True Font (equip.font), its top left
// kPadLeft, kPadTop in from the square's. The squares are read off the picture hook as the game draws them (itemslot.cpp), in rows
// of four; a square with an item's icon over it (the item-icon hook, itemrarity.cpp) has no name, as the game's was under the icon.
//
// The party list's and the alliance lists' names and numbers the same way (asked for 2026-12-05: "doesn't the party get the
// character name so it would know that, and what number to render for hp"): the game has each as a string where it prints it,
// a member's name at its row's name draw (partylist.cpp points those calls at itself) and its HP, MP and TP, and the zone of a
// member elsewhere, at the right-aligned text draw (chatfont.cpp's hook). Before, each letter was a sprite kept by the graphics
// layer and laid a word at a time. Each is one whole text in the list's True Font (party.font, alliance.font; a number in
// party.font.numbers.size's while that's set), drawn at the window's own scale (<id>.scale). The party list's pet's name too.
//
// The chat log's rows the same way (chattext.cpp, asked for 2026-12-05: "could we make chat into a true text and not a
// replacement?"): each run of one colour of a row one whole text in the chat's True Font (chat.font) from the game's pen of its
// first letter, cut to the chat window's rectangle and where a window drawn after it starts.
//
// The menus' and lists' text the same way (Menus & Lists, menu.font; Menu Lists, lists.font): every letter the game prints in
// them taken (chattext.cpp) and each run of one colour one whole text in its area's True Font, placed by the game's letters: from
// its first letter's pen, a number ending where the game's ends, made smaller where it's longer than the game's (the game lays
// them by its own widths, so the font's text may be wider than the room it left).
namespace vanacore::listtext {

// The items' True Font is on: itemrarity.cpp puts its text hook in for it
bool wanted();

// The Equipment slots' True Font is on: the slot names are VanaCore's own text (itemslot.cpp's picture hook is wanted for it)
bool equip_wanted();

// Around the game's drawing of a window (chat.cpp's window draw), its layout (a window's +4; null none): every window drawn is
// noted with its rectangle, in the order they're drawn (what's drawn later is over what's earlier), an item list's ("menu
// inventor", "mnstorag", "itmstora", "bank") has the names printed in it taken, and the Equipment window ("menu    equip   ")
// has its squares and icons noted
struct Window {
    Window(const void* window, const char* layout);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

private:
    int was_;
    int was_equip_;
    int was_cur_;
    int was_party_;
    bool was_veiled_;
    int index_;
    const void* window_;
};

// The Equipment window is being drawn and its slot names are VanaCore's own
bool in_equip();

// The game draws one of the Equipment window's slot squares with its top left at x, y (the interface's units), or an item's icon
// there (a square's own place within a few units): noted for the frame's names
void equip_square(int x, int y);
void equip_icon(int x, int y);

// A string the game is about to print from an item list's cell, its top-left at x, y (the interface's units), in `colour` (the
// game's, 80h a channel full): kept to be drawn whole (true: the game prints nothing). False outside an item list, with the items'
// True Font off, or for a name past ASCII: the game's own print.
bool keep(int x, int y, const char* text, std::uint32_t colour);

// One line of the Equipment window's stats (equipstats.cpp's: its label and its number in the stats box, the Check window's box
// too) as VanaCore's own whole text in `area`'s True Font (VANA_FONT_*), white, its top at y and its left at x, or with `right`
// ending at x (the interface's units): kept to be drawn in the interface pass, so what the game draws over it after (the
// selection cursor's hand, a highlight) leaves it whole (reported 2026-11-14: the numbers under the cursor went back to the game's
// letters). The text is cut where a window drawn after the one it was drawn in starts. False (the caller prints it as before)
// outside a window noted, with the area's True Font off or its letters left out, or for text past ASCII.
bool keep_stat(int area, int x, int y, const char* text, bool right);

// [client] equip.stats is on (equipstats.cpp's reload): every window drawn is noted, as keep_stat's text is kept in the one it's
// drawn in
void set_stats(bool on);

// The party list's or the alliance lists' True Font is on: partylist.cpp points the rows' name draws at itself for it
bool party_wanted();

// A name the game is about to print in the party list or an alliance list being drawn, its letters' top left at x, y (the
// interface's units), in `colour` (the game's): kept to be drawn whole (true: the game prints nothing). `room` 0 for a member's
// (the game's rule: one longer than 8 letters is its first 7 and an ellipsis), else the units the pet's name has, cut to fit them.
// False outside those windows, with the list's True Font off, in a window an addon hides, or for a name past ASCII.
bool keep_party_name(int x, int y, const char* text, std::uint32_t colour, int room);

// The same for a text the game right-aligns there, ending at x (a member's HP, MP or TP, or "(Zone)" for one elsewhere). A
// number whose own size is 0 (party.font.numbers.size) is left out: true, and nothing is drawn.
bool keep_party_number(int x, int y, const char* text, std::uint32_t colour);

// `area`'s (VANA_FONT_CHAT, _MENUS, _LISTS) True Font is on: chattext.cpp takes the letters the game prints in it
bool runs_wanted(int area);

// The place in this frame's windows of the letters printed now: the window being drawn's, else one noted for letters printed in
// none (where they come in the order, so the windows drawn after still cut them); -1 in a window an addon hides (its draw goes
// into nothing: the game's letters with it), or with no room
int run_window();

// The place in this frame's windows of the window being drawn, -1 none (or one an addon hides): for a text another module keeps
// in it (labeltext.cpp's labels), cut by the windows drawn after it as this module's are (uncovered). The windows are noted while
// the menus' labels are drawn whole too (chatfont::labels_on).
int window_now();

// A rectangle in the drawn pixels: left and top in, right and bottom out
struct Rect {
    int left, top, right, bottom;
};
// What of `own` (a text's picture, the drawn pixels, `width` x `height` of them) the windows drawn after the one placed `index`
// (window_now's as the text was kept) leave uncovered this frame: up to `most` rectangles into `out`, how many (0: all of it
// covered); `own` whole for -1. Only before draw, which lets the frame's windows go (overlay.cpp draws labeltext's first).
int uncovered(int index, const Rect& own, unsigned width, unsigned height, Rect* out, int most);

// The drawn layer's pixels per interface unit over those True Font's areas are built at (1 where the window is the frame's size;
// under 1 with the frame drawn larger, [ffxi] resolution.ui): a text sized by its area is drawn that many times its size
float layer_scale(unsigned width, unsigned height);

// How a run is placed on the game's letters: from its first letter's pen, ending where its last ends, or centred between
enum class Align { Left, Right, Centre };

// A run of letters the game printed (chattext.cpp): one colour, one row
struct Run {
    int area;             // the True Font area it's in (VANA_FONT_*)
    int index;            // run_window's as its letters were printed
    int x, y;             // its first letter's cell's top left (the interface's units)
    int end;              // where the game's last letter ends (its pen and its step)
    std::uint32_t colour; // the game's (A R G B, 80h full)
    float s;              // its letters' scale (their cells 16 x s units)
    Align align;
    bool clipped;         // a chat row's: clip is the game's as it printed the row (its viewport: left, top, right, bottom)
    int clip[4];
};

// `run` with its `text`: kept to be drawn whole. False with no room for it this frame.
bool keep_run(const Run& run, const std::wstring& text);

// In VanaCore's interface pass (`width` x `height` the drawn pixels): the names the game printed this frame, and the runs.
void draw(void* device, unsigned width, unsigned height);

} // namespace vanacore::listtext
