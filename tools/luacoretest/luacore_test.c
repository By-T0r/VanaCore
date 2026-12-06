// LuaCore.dll's test, outside the game: VanaCore's LuaJIT linked in as VanaCore.Core links it, LuaCore.dll loaded and
// bound as luacore.cpp does, then a module DLL that finds Lua only through LuaCore.dll (testmod.c) required and called.
//
//   luacore_test.exe <folder with LuaCore.dll and testmod.dll>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <vanacore/luacore_api.h>

static const char* const kTest =
    "package.cpath = ...\n"
    "local m = require('testmod')\n"
    "assert(type(m) == 'table', 'require gave ' .. type(m))\n"
    "assert(m.add(2, 3) == 5, 'add')\n"
    "assert(m.fmt('a', 1) == 'a=1', 'fmt gave ' .. tostring(m.fmt('a', 1)))\n"
    "local ok, err = pcall(m.fail, 'x', 7)\n"
    "assert(not ok and err:find('x 7', 1, true), 'fail gave ' .. tostring(err))\n"
    "for i = 1, 10000 do assert(m.add(i, 1) == i + 1) end\n";

int main(int argc, char** argv)
{
    if (argc < 2) {
        fprintf(stderr, "luacore_test: give the folder with LuaCore.dll and testmod.dll\n");
        return 2;
    }
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\LuaCore.dll", argv[1]);
    HMODULE module = LoadLibraryA(path);
    if (module == NULL) {
        fprintf(stderr, "luacore_test: %s didn't load (%lu)\n", path, GetLastError());
        return 1;
    }
    VanaCoreLuaBindFn bind = (VanaCoreLuaBindFn)(void*)GetProcAddress(module, VANACORE_LUACORE_BIND);
#define ADDRESS(name) (void*)&name,
    static void* const functions[] = {VANACORE_LUACORE_FUNCTIONS(ADDRESS)};
    if (bind == NULL || bind(kLuaCoreVersion, functions, kLuaCoreCount - 1) != 0 || bind(kLuaCoreVersion + 1, functions, kLuaCoreCount) != 0) {
        fprintf(stderr, "luacore_test: FAIL: VanaCoreLuaBind took a wrong count or version\n");
        return 1;
    }
    if (bind(kLuaCoreVersion, functions, kLuaCoreCount) != 1) {
        fprintf(stderr, "luacore_test: FAIL: VanaCoreLuaBind refused VanaCore's Lua\n");
        return 1;
    }
    int exports = 0;
#define COUNT_EXPORT(name) exports += GetProcAddress(module, #name) != NULL;
    VANACORE_LUACORE_FUNCTIONS(COUNT_EXPORT)
    if (exports != kLuaCoreCount) {
        fprintf(stderr, "luacore_test: FAIL: LuaCore.dll exports %d of the %d Lua functions\n", exports, kLuaCoreCount);
        return 1;
    }

    lua_State* L = luaL_newstate();
    luaL_openlibs(L);
    char cpath[MAX_PATH + 8];
    snprintf(cpath, sizeof cpath, "%s\\?.dll", argv[1]);
    if (luaL_loadstring(L, kTest) != 0 || (lua_pushstring(L, cpath), lua_pcall(L, 1, 0, 0)) != 0) {
        fprintf(stderr, "luacore_test: FAIL: %s\n", lua_tostring(L, -1));
        return 1;
    }
    lua_close(L);
    printf("luacore_test: ok (%d exports, a module DLL's require, calls, lua_pushfstring and luaL_error through them)\n", exports);
    return 0;
}
