#pragma once

// [client] title.snow: snow falling over the title screen and the character select (default 1, on; 0 off). Drawn by
// VanaCore on ImGui's background, under every ImGui window, and left out where the game's own windows are, so it falls
// behind the menus. Any renderer. It starts as the lobby does (the lobby's menu or character list is up: autologin.cpp's
// owners) and fades out once it goes (a character picked and in the world). With it, the settling snow lies whole on the
// title screen's scene from its first frame (Direct3D 12's: d3d8_snowfall.h), and is gone the frame the lobby goes.
namespace vanacore::titlesnow {

// `ini` (the settings file the game reads): [client] title.snow read, with the overlay's settings (at its start and
// whenever the file changes).
void reload(const wchar_t* ini);

// Once a frame, just after ImGui's frame begins (overlay.cpp), before any window is begun: the flakes moved and drawn.
void draw();

} // namespace vanacore::titlesnow
