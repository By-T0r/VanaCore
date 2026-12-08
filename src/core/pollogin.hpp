#pragma once

#include <windows.h>

// PlayOnline's login done for the player (retail): [client] retail.slot=<n> (1 to 20, VanaCore App's profile form writes
// it; unset or 0: off, PlayOnline as it is). Once a start, when PlayOnline's member list is up, VanaCore moves its cursor to
// the n-th member (the list's order, from the top), opens it and presses Log In, as the keyboard would (Up, Down, Enter
// posted to PlayOnline's window). At the password prompt (Connect to PlayOnline) it calls what Connect runs, with the slot's
// password from Windows Credential Manager ("VanaCore/PlayOnline/slot <n>", a generic credential the App saves) in place
// of the dialog's field; where that can't be (a One-Time Password, another dialog) it types the password on the dialog's
// software keyboard and presses Connect, and with a One-Time Password (two-step) that one's keyboard is left open for the
// player. No password saved: PlayOnline asks as usual. From the member list on, PlayOnline gets no mouse till it's done (the
// mouse is held still for it, its DirectInput mouse reads nothing and its window's mouse messages are dropped), so a mouse
// moved over it can't pick another member or button; and %TEMP%\VanaCore\vanacore.<pid>.login says "working", then "done",
// for VanaCore App's AUTO START, which starts the next PlayOnline once it's done.
// Anything it doesn't find as it expects (another PlayOnline build, fewer members than n) ends it for this start, with a
// line in the log; it never tries twice.
namespace vanacore::pollogin {

// Reads [client] retail.slot from `ini`. Retail only, from polviewer::install.
void install(const wchar_t* ini);

// Once a PlayOnline frame, on its thread (polviewer.cpp's frame wait)
void on_frame();

} // namespace vanacore::pollogin
