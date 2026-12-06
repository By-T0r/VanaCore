// A Windower addon's own DLL as Chronicle's _chronicle.dll is one: it links nothing of Lua and takes the Lua C API by name
// from the LuaCore.dll in the process (luacore_test.c loads VanaCore's and binds it). require 'testmod' gives
// {add, fmt, fail}: plain calls, a variadic function (lua_pushfstring) and one that never returns (luaL_error).
#include <stddef.h>
#include <windows.h>

typedef struct lua_State lua_State;
typedef int(__cdecl* lua_CFunction)(lua_State*);

static void(__cdecl* p_createtable)(lua_State*, int, int);
static void(__cdecl* p_pushcclosure)(lua_State*, lua_CFunction, int);
static void(__cdecl* p_setfield)(lua_State*, int, const char*);
static double(__cdecl* p_tonumber)(lua_State*, int);
static void(__cdecl* p_pushnumber)(lua_State*, double);
static const char*(__cdecl* p_tolstring)(lua_State*, int, size_t*);
static const char*(__cdecl* p_pushfstring)(lua_State*, const char*, ...);
static int(__cdecl* p_error)(lua_State*, const char*, ...);
static ptrdiff_t(__cdecl* p_checkinteger)(lua_State*, int);

static int __cdecl add(lua_State* L)
{
    p_pushnumber(L, p_tonumber(L, 1) + p_tonumber(L, 2));
    return 1;
}

static int __cdecl fmt(lua_State* L)
{
    p_pushfstring(L, "%s=%d", p_tolstring(L, 1, NULL), (int)p_checkinteger(L, 2));
    return 1;
}

static int __cdecl fail(lua_State* L)
{
    return p_error(L, "%s %d", p_tolstring(L, 1, NULL), (int)p_checkinteger(L, 2));
}

#define BIND(var, name) var = (void*)GetProcAddress(m, name); if (var == NULL) return 0;

__declspec(dllexport) int __cdecl luaopen_testmod(lua_State* L)
{
    HMODULE m = GetModuleHandleA("LuaCore.dll");
    if (m == NULL)
        return 0;
    BIND(p_createtable, "lua_createtable")
    BIND(p_pushcclosure, "lua_pushcclosure")
    BIND(p_setfield, "lua_setfield")
    BIND(p_tonumber, "lua_tonumber")
    BIND(p_pushnumber, "lua_pushnumber")
    BIND(p_tolstring, "lua_tolstring")
    BIND(p_pushfstring, "lua_pushfstring")
    BIND(p_error, "luaL_error")
    BIND(p_checkinteger, "luaL_checkinteger")
    p_createtable(L, 0, 3);
    p_pushcclosure(L, add, 0);
    p_setfield(L, -2, "add");
    p_pushcclosure(L, fmt, 0);
    p_setfield(L, -2, "fmt");
    p_pushcclosure(L, fail, 0);
    p_setfield(L, -2, "fail");
    return 1;
}
