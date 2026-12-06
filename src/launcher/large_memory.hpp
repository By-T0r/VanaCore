#pragma once

#include <string>

// [client] retail.largememory (default 1): retail's pol.exe marked "large address aware" in its header, as NTCore's 4GB
// Patch does, so the game it runs gets 4 GB of address space in place of 2. FFXI with VanaCore's renderer and effects
// fills 2 GB in a long session (2026-12-06: 162 MB left, none of it 16 MB in one piece, and screenshots failed).
// VanaCore's own login needs nothing: the game runs in VanaCore.exe, linked large address aware.
namespace vanacore::large_memory {

enum class Result {
    kAlready,   // the header already says what's wanted
    kChanged,   // it does now
    kUnchanged, // it couldn't be changed: `detail` says why (the game running, no rights to its folder, not a PE file)
};

// pol.exe.backup: the one copy kept, of pol.exe as it was before the flag was last set
std::wstring backup_path(const std::wstring& exe);

// pol.exe's flag set (`want`) or cleared, before the game starts. Setting it first copies the file to backup_path(),
// replacing the copy there. Only the header's characteristics and checksum are written.
Result apply(const std::wstring& exe, bool want, std::wstring& detail);

// apply() as Start Game does it: a change said on the console, the rest logged only. The game starts either way (with 2 GB
// when the flag couldn't be set: a first try without administrator rights is followed by one with them, as pol.exe asks).
void apply_at_start(const std::wstring& exe, bool want);

} // namespace vanacore::large_memory
