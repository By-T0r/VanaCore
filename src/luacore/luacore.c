// LuaCore.dll: VanaCore's stand-in for Windower's, so a Windower addon's own DLL finds the Lua it runs in
// (vanacore\luacore_api.h says why). Each export is a jump through a table VanaCore.Core fills (VanaCoreLuaBind): the
// caller's arguments and return address stay as they are, so variadic functions (lua_pushfstring, luaL_error) and
// functions that never return (lua_error) pass through unchanged. No Lua here: it is all VanaCore.Core's LuaJIT.
#include <windows.h>

#include <vanacore/luacore_api.h>

static void* g_functions[kLuaCoreCount];

#define VANACORE_LUACORE_INDEX(name) kIndex_##name,
enum { VANACORE_LUACORE_FUNCTIONS(VANACORE_LUACORE_INDEX) kIndexEnd };

// x86 only: a naked function is just its jump
#define VANACORE_LUACORE_THUNK(name)                                                                                     \
    __declspec(dllexport) __declspec(naked) void name(void)                                                              \
    {                                                                                                                    \
        __asm { jmp dword ptr [g_functions + 4 * kIndex_##name] }                                                        \
    }
VANACORE_LUACORE_FUNCTIONS(VANACORE_LUACORE_THUNK)

__declspec(dllexport) int __cdecl VanaCoreLuaBind(int version, void* const* functions, int count)
{
    if (version != kLuaCoreVersion || count != kLuaCoreCount || functions == NULL)
        return 0;
    for (int i = 0; i < kLuaCoreCount; ++i)
        if (functions[i] == NULL)
            return 0;
    for (int i = 0; i < kLuaCoreCount; ++i)
        g_functions[i] = functions[i];
    return 1;
}
