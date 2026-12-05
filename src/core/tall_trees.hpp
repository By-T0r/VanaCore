#pragma once

#include <cstdint>

// Extended trees ([graphics] trees.extend, on): the giant trees of a zone built for the game's near fog drawn taller. The
// Sanctuary of Zi'Tah's cedars are cut off flat 120 yalms up, where its fog hid them; with the fog pushed out (drawdistance, fog)
// their tops stood open against the sky. Each such tree is drawn again by the game's own renderer through a matrix of ours, the
// top band of its trunk only (gfx: d3d8_tall.h), a little smaller and higher each time: its trunk goes on tapering, to a point
// far overhead. Called from the end of each zone slot's draw (casters.cpp's hook, the camera's own view and eye).

namespace vanacore::tall_trees {

// the game's thiscall piece renderers, called as fastcalls (casters.cpp): the slot's lights, the piece, 1 for a moving slot
using RenderChunk = void(__fastcall*)(std::uintptr_t renderer, void* edx, std::uintptr_t lights, std::uintptr_t chunk, int moving);

// [graphics] trees.extend, as the settings have it
void set_on(bool on);
// ... and it wants the hook at the slot's end (on, and not faulted)
bool wanted();

// At the end of a zone slot's draw: its pieces (`count` of 0x16C bytes from `chunks`) and lights, the renderer the game uses
void slot_drawn(std::uintptr_t renderer, std::uintptr_t lights, std::uintptr_t chunks, int count, RenderChunk render);

} // namespace vanacore::tall_trees
