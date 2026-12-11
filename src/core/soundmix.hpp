#pragma once

// Action Sounds Volume and Interface Sounds Volume, under the game's Sound Effects Volume (Config > Gameplay's extended rows,
// gamesettings.cpp). The game plays every sound effect through one request (FFXiMain 2025-12-26 0x10036D60, __thiscall:
// its parameters, the volume 0 to 127) and sets a playing one's volume through another (0x10038280, __cdecl: the sound,
// the volume, the time it takes); its menus' sounds (the cursor, select, cancel, error...: fourteen functions 0x60 apart
// from 0x10037940, each a sound of its own) go through a third (0x10036D10, __thiscall: the pan, the volume) that makes
// the request. The mixer identifies candidate requests by their caller, as By-T0r's VanaSound (MIT) has it:
//   - interface: the fourteen menu sounds' calls of the third;
//   - action: the two requests the game makes for the sounds of the world and of battle (the calls whose results are kept at
//     +0x1E0 of the sound's owner, and the event's sound), and the volume set on the first of them.
// Action requests also need a recognized SeSep resource outside the zone scenery inventory and protected interaction loops.
// Timed transitions scale the native mixer target only for a tracked action handle; interpolation stays with the game.
// Request volumes use the 0 to 127 scale. The mixer stays inactive until every sound hook is installed.
namespace vanacore::soundmix {

// Both shares range from 0 to 100. The action share uses the existing sound.world setting.
// Track eligible effects from their start, including at full volume.
// Disabled startup skips hook installation and scenery reads. Previously installed hooks pass through while disabled.
void set(bool enabled, int world, int ui);

} // namespace vanacore::soundmix
