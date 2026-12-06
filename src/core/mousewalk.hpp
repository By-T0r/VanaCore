#pragma once

// [input] mouse.noleftwalk: holding the left mouse button and dragging over the world no longer walks your character.
// The game walks you towards the cursor while the left button is dragged, unless its Config > Misc. 2 option (config 0x42)
// is on its third choice, where the middle button walks instead and the left turns the camera ([camera] mouse.noleftdrag
// stops that). Changing the keyboard size in that menu changes it as well. With this on the left button never walks, whatever
// that option says; the middle button's walk, in that mode, stays.
namespace vanacore::mousewalk {

// `ini` (vanacore.ini): [input] mouse.noleftwalk read now, and again by reload whenever vanacore.ini changes.
void install(const wchar_t* ini);
void reload(const wchar_t* ini);

// Once a frame on the game's thread: finds the game's mouse walk the first time (once FFXiMain.dll is unpacked) and puts the
// setting's byte in.
void on_frame();

} // namespace vanacore::mousewalk
