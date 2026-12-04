#pragma once

#include <string>

// MassBirds' bird (src/gfx/birds.c): the game's own, read from the player's own files as Mass Grass's recipes are (through pivot's
// overlays, as the game reads them), so no game art ships with VanaCore. A recipe in addons\vanacore\vana\birds\*.json names the
// DAT, the weighted mesh (a section of type 0x25: a few poses of the same positions, which the game blends to beat the wings),
// the curve (type 0x19) that weights each pose over a wing beat, in the mesh's order, the seconds a beat takes and the size the
// game draws it at:
//
//   { "name": "Seagull", "dat": "ROM9/0/4.DAT", "mesh": "kam1", "poses": ["pt02", "pt01"], "beat": 0.48, "scale": 1.5 }
//
// (Eastern Adoulin's gulls, its effects kam0 to kam3.) The texture is the one the mesh names, from the same DAT. The first recipe
// in name order that reads is the bird; none, and no birds fly.
namespace vanacore::birds_assets {

// With MassBirds on ([graphics] birds), the bird read and handed to the graphics, once (after reload(), again); `dir` VanaCore.exe's
// folder. It waits for the game's folder (FFXiMain.dll loaded): call it again later. Off, it does nothing (the bird read is kept).
void apply(bool enabled, const std::wstring& dir);
// The recipes are read again at the next apply().
void reload();

} // namespace vanacore::birds_assets
