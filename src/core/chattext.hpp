#pragma once

#include <cstdint>

#include "listtext.hpp"

// The game's printed text as VanaCore's own whole text: the letters the game prints with its letter printer (their characters,
// pens and colours) taken, the game's own left out, and each run of one colour drawn as one text in its area's True Font
// (listtext.cpp keep_run), in VanaCore's interface pass, cut where a window drawn after its own starts.
// - The chat log's rows (chat.font on): from the game's pen of each run's first letter. Before, the game's letters were kept as it
//   drew them and True Font's laid in their place: whatever the game drew over one after it (the log's corner arrow, its "Window
//   1: Say" caption, the mouse pointer) gave that letter back to the game's font (reported 2026-12-05). The game still lays the
//   rows out (by the font's widths: chatfont.cpp hold).
// - The menus' and lists' text (menu.font, and lists.font's windows: the area the graphics layer gives the font sheet's letters
//   drawn now, vanacore_gfx_text_area_now). The game lays them out by its own widths, so a run is placed on the game's letters:
//   from its first letter's pen, a number (or a text the game right-aligns or centres: Aligned) by its end or its middle, made
//   smaller where it's longer than the game's (listtext.cpp draw_run); a gap of two spaces or more starts a new run at the game's
//   pen (a column).
// The game draws its icons (the auto-translate braces), a run ending at each. The other areas' letters are still the graphics
// layer's (d3d8_chatfont.h).
namespace vanacore::chattext {

// While the game draws one chat row (chatfont.cpp's hook of its row draw, within its Drawing): its letters taken, the runs
// handed on as it ends.
class Row {
public:
    Row();
    ~Row();
    Row(const Row&) = delete;
    Row& operator=(const Row&) = delete;
};

// While the game draws a text it right-aligns or centres (chatfont.cpp's hooks of its text draws): its letters a run of their
// own, placed by its end or its middle
class Aligned {
public:
    explicit Aligned(listtext::Align align);
    ~Aligned();
    Aligned(const Aligned&) = delete;
    Aligned& operator=(const Aligned&) = delete;

private:
    listtext::Align was_;
};

// chatfont.cpp's hook of the game's letter printer: letter `code` (the font sheet's cell) at pen x, y, sx x sy times 16
// pixels, `colour` over the quad's own (the renderer's corners). True: taken, the game's draw of it left out.
bool letter(const void* renderer, int code, int x, int y, std::uint32_t colour, float sx, float sy);

// The letters taken so far handed on as runs (listtext.cpp's draw, before it draws the frame's)
void flush();

} // namespace vanacore::chattext
