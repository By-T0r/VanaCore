#pragma once

// PlayOnline as installed ([client] retail=1): three of Windower's PlayOnline options.
// - [client] retail.accounts (default 1): PlayOnline's member list takes up to 20 accounts in place of 4. polcore has the
//   switch itself (a flag that only its own setter and getter touch); VanaCore turns it on as polcore loads, as Windower's
//   "Increase POL account limit" does.
// - [client] retail.fastlogin (default 1): once PlayOnline has logged in, it goes straight to FINAL FANTASY XI. The first
//   page PlayOnline's top-page server (202.67.54.55, port 51304; JP's 51300) sends is replaced by one whose timer goes to
//   the game at once ("gameto:1"), as Windower's "Enable fast POL login" does. Once per start.
// - [client] retail.background (default 1): PlayOnline doesn't slow down when its window isn't in front. app.dll waits
//   about 0.2 s more a frame then (12 x SleepEx(16)); VanaCore makes those SleepEx(0), as Windower's "Prevent POL
//   background throttling" does.
// - [client] retail.mouse (default 1): PlayOnline's desktop-wide mouse hook (PolHook.dll's WH_MOUSE) is left out, as
//   Windower's Hook.dll does: run on the game's thread, it made other programs' mouse (Explorer's highlights) lag. 0 lets
//   PlayOnline put it in.
// - Always: app.dll's wait for its next frame runs what the MCP server's tools asked of the game's thread first
//   (mcp::on_pol_frame), so the lua tool works in PlayOnline's own screens, before FINAL FANTASY XI draws its first frame.
// - Always: PlayOnline ends once FINAL FANTASY XI has closed (FFXiMain.dll gone), however it closed; before, it ended
//   only when the game's teardown faulted, and a game that closed cleanly (/shutdown too) went back to PlayOnline.
namespace vanacore::polviewer {

// Reads them from `ini` and puts in what they ask for. Call once, for retail only, before polcore.dll and ws2_32.dll load.
void install(const wchar_t* ini);

} // namespace vanacore::polviewer
