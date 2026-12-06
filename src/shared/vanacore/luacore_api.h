#pragma once

// LuaCore.dll, VanaCore's stand-in for Windower's (src\luacore): the Lua C API Windower's LuaCore.dll exports, by name, so
// a Windower addon's own DLL (Chronicle's _chronicle.dll, XICamera's _XICamera.dll) finds the Lua it runs in. Windower's
// Lua is in LuaCore.dll; VanaCore's LuaJIT is linked into VanaCore.Core.dll and exports nothing, so such a module found no
// Lua and gave require no table. VanaCore.Core loads LuaCore.dll before a Windower addon runs and hands it the address of
// each function below (luacore.cpp); each export jumps to its function.
//
// The list is Windower's LuaCore.dll's exports, all 114 of the Lua API (its CreateInstance and GetInterfaceVersion are
// the plugin's own, not Lua's). Both sides build from this one list, so the order is the same on each; add only at the
// end, and raise kLuaCoreVersion with any change.

#define VANACORE_LUACORE_FUNCTIONS(X) \
    X(luaL_addlstring) X(luaL_addstring) X(luaL_addvalue) X(luaL_argerror) X(luaL_buffinit) X(luaL_callmeta) \
    X(luaL_checkany) X(luaL_checkinteger) X(luaL_checklstring) X(luaL_checknumber) X(luaL_checkoption) \
    X(luaL_checkstack) X(luaL_checktype) X(luaL_checkudata) X(luaL_error) X(luaL_findtable) X(luaL_getmetafield) \
    X(luaL_gsub) X(luaL_loadbuffer) X(luaL_loadfile) X(luaL_loadstring) X(luaL_newmetatable) X(luaL_newstate) \
    X(luaL_openlib) X(luaL_openlibs) X(luaL_optinteger) X(luaL_optlstring) X(luaL_optnumber) X(luaL_prepbuffer) \
    X(luaL_pushresult) X(luaL_ref) X(luaL_register) X(luaL_typerror) X(luaL_unref) X(luaL_where) \
    X(lua_atpanic) X(lua_call) X(lua_checkstack) X(lua_close) X(lua_concat) X(lua_cpcall) X(lua_createtable) \
    X(lua_dump) X(lua_equal) X(lua_error) X(lua_gc) X(lua_getallocf) X(lua_getfenv) X(lua_getfield) X(lua_gethook) \
    X(lua_gethookcount) X(lua_gethookmask) X(lua_getinfo) X(lua_getlocal) X(lua_getmetatable) X(lua_getstack) \
    X(lua_gettable) X(lua_gettop) X(lua_getupvalue) X(lua_insert) X(lua_iscfunction) X(lua_isnumber) X(lua_isstring) \
    X(lua_isuserdata) X(lua_lessthan) X(lua_load) X(lua_newstate) X(lua_newthread) X(lua_newuserdata) X(lua_next) \
    X(lua_objlen) X(lua_pcall) X(lua_pushboolean) X(lua_pushcclosure) X(lua_pushfstring) X(lua_pushinteger) \
    X(lua_pushlightuserdata) X(lua_pushlstring) X(lua_pushnil) X(lua_pushnumber) X(lua_pushstring) X(lua_pushthread) \
    X(lua_pushvalue) X(lua_pushvfstring) X(lua_rawequal) X(lua_rawget) X(lua_rawgeti) X(lua_rawset) X(lua_rawseti) \
    X(lua_remove) X(lua_replace) X(lua_resume) X(lua_setallocf) X(lua_setfenv) X(lua_setfield) X(lua_sethook) \
    X(lua_setlocal) X(lua_setmetatable) X(lua_settable) X(lua_settop) X(lua_setupvalue) X(lua_status) \
    X(lua_toboolean) X(lua_tocfunction) X(lua_tointeger) X(lua_tolstring) X(lua_tonumber) X(lua_topointer) \
    X(lua_tothread) X(lua_touserdata) X(lua_type) X(lua_typename) X(lua_xmove) X(lua_yield)

#define VANACORE_LUACORE_COUNT_ONE(name) +1
enum { kLuaCoreCount = 0 VANACORE_LUACORE_FUNCTIONS(VANACORE_LUACORE_COUNT_ONE) };
enum { kLuaCoreVersion = 1 };

// LuaCore.dll's one export of its own: takes `count` addresses, in the list's order. True when the version and count are
// the ones it was built with and none is null; until then every export is unbound.
typedef int(__cdecl* VanaCoreLuaBindFn)(int version, void* const* functions, int count);
#define VANACORE_LUACORE_BIND "VanaCoreLuaBind"
