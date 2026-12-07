#pragma once

// [client] window.effects.speed: the game's Window Effects (its Config option that has a window's frame grow open before its
// contents show, and shrink away as it closes) played faster, 1 (the game's, about 0.4 s) to 25 times. With the option off
// in the game's Config there are no effects, and this changes nothing.
namespace vanacore::windowfx {

// `ini` (the settings file): [client] window.effects.speed read again whenever the file changes.
void reload(const wchar_t* ini);

// Once a frame on the game's thread: [client] window.effects.speed read from `ini` the first time, the effects' length found
// the first time it's needed (once FFXiMain.dll is unpacked), and kept at the setting's.
void on_frame(const wchar_t* ini);

} // namespace vanacore::windowfx
