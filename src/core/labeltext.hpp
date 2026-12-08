#pragma once

#include <cstdint>

// The Config windows' labels as VanaCore's own text: a window's title ("Misc. 2"), its settings' names ("Clipping Plane",
// "Min", "Max") and its options' labels ("ON", "Compact 1"), each one whole text in True Font, drawn in VanaCore's interface
// pass where the game puts its own, as the macro bar's names and keys' labels are (macrotext.cpp).
// Before, the game's letters were kept as it drew them (a sprite of the "font    font" sheet each) and True Font's laid in their
// place, a word at a time: names came apart before a letter that hangs below the line ("St yle Lock", "Footste p Effects",
// "Cli ppin g Plane"), more of them with the cursor near (reported 2026-11-12, the cause not looked for: "can we update
// these to be proper text printed and not texture replacement?").
//   A label is read off the shape the game is about to draw (buttons.cpp's shape hooks): the window's frame holds its title
//   and its settings' names among its background, bullets and wells, an option's button its label twice (a shadow, taken away
//   from what's under it, then the letters). The letters on one line, each beside the last, are a label; a gap of 3 units or
//   more is a space. The bold slanted letters of the "menu    menu2fon" sheet are read too (the Chat Filters' "Hold" and "OFF":
//   the cursor's hand and the mouse's pointer over one gave it back to the game's font, reported 2026-12-06).
//   Its letters are left out of the game's draw one by one (itemslot.cpp's picture hook), and the text kept with the draw's
//   place and colour (the cursor's option gold, buttons.text's colours): in the buttons' font (buttons.font) for a shape with
//   a button's bars in it, the frame's wells too, else the titles' (titles.font), as the letters were before. A font with no
//   outline gets the game's shadow under it, a black copy as far down and right; an area with a soft shadow
//   (<area>.font.shadow) its soft shadow instead, made as the letters laid one by one have theirs (chatfont::shadow_picture).
// The main menu's windows the same way (chatfont::main_menu_window: "menuwind" and "socialme", VanaCore's one list of them,
// and the menus they open in its place, the Config list and its Windows and Log lists among them): their buttons' labels in
// the main menu's font (mainmenu.font). Laid one letter at a time from the game's, the same letter came out a pixel different
// from one label to the next ("Bazaar" not quite like the rest, 2026-12-08). A label the game squeezes to fit its button
// ("Communication", "Alter Ego Points": its letters drawn narrower than their texels) is taken too while mainmenu.font.fixed is
// on (unset), drawn at the font's full size, its gaps of 2 units spaces.
// A label is drawn at its window's scale (hudwin's <id>.scale, mainmenu.scale) about the window's point, sized for the layer
// (listtext::layer_scale: [ffxi] resolution.ui), and cut where a window drawn after its own starts (listtext::uncovered), as
// the item lists' names are.
// A label stays the game's letters (as before) while its area's True Font is off, where one of its sprites isn't a label's
// letter or isn't drawn a texel to a unit (but a squeezed main menu label's, above), in a shape drawn at a scale (a picked
// option's flash), where it doesn't stand whole inside its window (the game cuts what's past it), and in a window an addon
// hides (vana.gameui.hide). The Action Menu's windows (action.font) aren't taken.
namespace vanacore::labeltext {

// Whether `layout` (a window's, its +4) is a Config window's: "menu    conf...", "cfilter", "fxfilter", "textcol...", not the
// Config list itself nor its Windows and Log lists (the main menu's). Its name read as it is: the caller makes sure it can be.
bool config_window(const char* layout);

// Around the game's drawing of a window (chat.cpp's window draw), its layout (the window's +4; null none): a Config window
// ("menu    conf...", "cfilter", "fxfilter", "textcol...") or a main menu window told apart, whose labels are taken. Its
// texts of a draw before are let go, and those of another window that stand under it.
struct Window {
    Window(const void* window, const char* layout);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

private:
    const void* was_;
    short was_rect_[4];
    bool was_menu_;
    float was_scale_[3];
};

// Around the game's draw of `shape` (buttons.cpp's shape hooks): in a Config or main menu window, its labels read
struct Shape {
    explicit Shape(const void* shape);
    ~Shape();
    Shape(const Shape&) = delete;
    Shape& operator=(const Shape&) = delete;

private:
    bool pushed_;
};

// The game is about to draw `quad` of the shape being drawn, the shape at x, y (the interface's units) at a scale in `colour`
// (itemslot.cpp's picture hook, after buttons.cpp has set a button's label's colour and place): true for a letter of a
// label taken, which is then not drawn (its label kept to be drawn whole, at its first letter)
bool letter(const char* quad, int x, int y, float sx, float sy, std::uint32_t colour);

// The picture hook is wanted: the menus' labels' True Font is on
bool wants_quads();

// In VanaCore's interface pass (`width` x `height` the drawn pixels): the labels the game drew this frame.
void draw(void* device, unsigned width, unsigned height);

} // namespace vanacore::labeltext
