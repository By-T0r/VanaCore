#pragma once

#include <cstdint>

// The chat log's rows as VanaCore's own whole text (chat.font on): each row's letters taken as the game prints them (their
// characters, pens and colours), the game's own left out, and each run of one colour drawn as one text in True Font from the
// game's pen of its first letter (listtext.cpp keep_chat), in VanaCore's interface pass, cut where a window drawn after the chat
// starts. Before, the game's letters were kept as it drew them and True Font's laid in their place: whatever the game drew over
// one after it (the log's corner arrow, its "Window 1: Say" caption, the mouse pointer) gave that letter back to the game's
// font (reported 2026-12-05). The game still lays the rows out (by the font's widths: chatfont.cpp hold) and draws its icons
// (the auto-translate braces), a run ending at each.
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

// chatfont.cpp's hook of the game's letter printer: letter `code` (the font sheet's cell) at pen x, y, sx x sy times 16
// pixels, `colour` over the quad's own (the renderer's corners). True: taken, the game's draw of it left out.
bool letter(const void* renderer, int code, int x, int y, std::uint32_t colour, float sx, float sy);

} // namespace vanacore::chattext
