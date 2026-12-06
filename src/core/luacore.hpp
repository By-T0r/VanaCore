#pragma once

// LuaCore.dll, VanaCore's stand-in for Windower's (vanacore\luacore_api.h, src\luacore): loaded from beside VanaCore.Core.dll
// the first time a Windower addon is opened, and given VanaCore's LuaJIT, so the addon's own DLL (require '_chronicle')
// finds the Lua C API under the name it looks for. Once a game; what goes wrong goes to the log only.
namespace vanacore::luacore {

void ensure();

} // namespace vanacore::luacore
