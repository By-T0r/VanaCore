// A Windower addon's own DLL as _XICamera.dll is one: built against the Lua 5.1 headers and linked to LuaCore.dll's
// import library, so the loader binds it to whichever LuaCore.dll is in the process, Windower's or VanaCore's. Each of
// its functions works one part of the Lua C API and gives back what it saw as a string; parity.lua calls them in order
// and luacore_test.exe runs that under each LuaCore.dll, so the two transcripts can be compared line by line.
//
// Between them they call every one of the 114 functions in vanacore\luacore_api.h (the list's own order is checked by
// luacore_exports.py; luacore_test.exe checks each name is exported).
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#define YESNO(x) ((x) ? 1 : 0)

// ---- the stack: gettop, settop, pushvalue, remove, insert, replace, checkstack, pushinteger, tointeger
static int stack(lua_State* L)
{
    lua_settop(L, 0);
    lua_pushinteger(L, 1);
    lua_pushinteger(L, 2);
    lua_pushinteger(L, 3);
    lua_pushvalue(L, 1); // 1 2 3 1
    lua_remove(L, 2);    // 1 3 1
    lua_insert(L, 1);    // 1 1 3
    lua_pushinteger(L, 9);
    lua_replace(L, 2); // 1 9 3
    const int ok = lua_checkstack(L, 100);
    const int top = lua_gettop(L);
    lua_pushfstring(L, "%d %d %d top=%d checkstack=%d", (int)lua_tointeger(L, 1), (int)lua_tointeger(L, 2),
                    (int)lua_tointeger(L, 3), top, ok);
    return 1;
}

// ---- each type: type, typename, isnumber, isstring, iscfunction, isuserdata, toboolean, objlen, tonumber, tolstring,
// pushnil, pushboolean, pushlightuserdata, pushnumber, pushstring, createtable, pushcclosure, newuserdata, pushthread,
// concat, tocfunction, touserdata, tothread, topointer
static int types(lua_State* L)
{
    lua_settop(L, 0);
    lua_pushnil(L);
    lua_pushboolean(L, 1);
    lua_pushlightuserdata(L, (void*)L);
    lua_pushnumber(L, 2.5);
    lua_pushstring(L, "10");
    lua_createtable(L, 2, 1);
    lua_pushinteger(L, 7);
    lua_rawseti(L, -2, 1);
    lua_pushcclosure(L, stack, 0);
    void* ud = lua_newuserdata(L, 8);
    const int main_thread = lua_pushthread(L);
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        // lua_tolstring and lua_objlen would turn a number on the stack into a string: neither is asked of one
        const int type = lua_type(L, i);
        const char* s = type == LUA_TSTRING ? lua_tolstring(L, i, NULL) : "-";
        const int len = type == LUA_TNUMBER ? -1 : (int)lua_objlen(L, i);
        lua_pushfstring(L, "[%s num=%d str=%d cf=%d ud=%d bool=%d len=%d n=%f s=%s] ", lua_typename(L, type),
                        lua_isnumber(L, i), lua_isstring(L, i), lua_iscfunction(L, i), lua_isuserdata(L, i),
                        lua_toboolean(L, i), len, lua_tonumber(L, i), s);
    }
    lua_pushfstring(L, "cfunction=%d userdata=%d thread=%d pointer=%d main=%d none=%s", YESNO(lua_tocfunction(L, 7) == stack),
                    YESNO(lua_touserdata(L, 8) == ud), YESNO(lua_tothread(L, 9) == L), YESNO(lua_topointer(L, 6) != NULL),
                    main_thread, lua_typename(L, lua_type(L, 100)));
    lua_concat(L, lua_gettop(L) - n);
    return 1;
}

// ---- strings: pushlstring, pushfstring, pushvfstring, concat with numbers
static const char* vf(lua_State* L, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const char* s = lua_pushvfstring(L, format, args);
    va_end(args);
    return s;
}

static int strings(lua_State* L)
{
    lua_settop(L, 0);
    lua_pushlstring(L, "a\0b", 3);
    const size_t embedded = lua_objlen(L, 1);
    vf(L, "%s|%d|%f|%c|%%|", "str", -42, 1.5, 'x');
    lua_pushinteger(L, 3);
    lua_pushnumber(L, 0.25);
    lua_concat(L, 3);
    lua_pushfstring(L, " embedded=%d", (int)embedded);
    lua_concat(L, 2);
    return 1;
}

// ---- %p in lua_pushfstring: PUC Lua 5.1 (Windower's) prints it with the C library's sprintf, LuaJIT (VanaCore's) its
// own way, so parity.lua reports this as a known difference rather than comparing it
static int pointer(lua_State* L)
{
    lua_pushfstring(L, "%p %p", (void*)NULL, (void*)0x12AB);
    return 1;
}

// ---- tables: getfield, setfield, gettable, settable, rawget, rawset, rawgeti, rawseti, next, getmetatable,
// setmetatable, equal, lessthan, rawequal (with __index, __eq, __lt)
static int mt_eq(lua_State* L)
{
    lua_pushboolean(L, 1);
    return 1;
}

static int tables(lua_State* L)
{
    lua_settop(L, 0);
    lua_createtable(L, 0, 0); // 1: t
    lua_pushstring(L, "v");
    lua_setfield(L, 1, "k");
    lua_pushstring(L, "x");
    lua_pushinteger(L, 5);
    lua_settable(L, 1);
    lua_pushstring(L, "raw");
    lua_pushinteger(L, 6);
    lua_rawset(L, 1);
    lua_pushstring(L, "i1");
    lua_rawseti(L, 1, 1);
    lua_getfield(L, 1, "k"); // 2
    lua_pushstring(L, "x");
    lua_gettable(L, 1); // 3
    lua_pushstring(L, "raw");
    lua_rawget(L, 1); // 4
    lua_rawgeti(L, 1, 1); // 5
    int keys = 0;
    lua_pushnil(L);
    while (lua_next(L, 1) != 0) {
        ++keys;
        lua_pop(L, 1);
    }
    // a metatable: __index gives "dflt", __eq says equal, __lt a < b always
    lua_createtable(L, 0, 0); // 6: mt
    lua_createtable(L, 0, 1);
    lua_pushstring(L, "dflt");
    lua_setfield(L, -2, "missing");
    lua_setfield(L, 6, "__index");
    lua_pushcclosure(L, mt_eq, 0);
    lua_setfield(L, 6, "__eq");
    lua_pushcclosure(L, mt_eq, 0);
    lua_setfield(L, 6, "__lt");
    lua_pushvalue(L, 6);
    lua_setmetatable(L, 1);
    lua_createtable(L, 0, 0); // 7: another table, same metatable
    lua_pushvalue(L, 6);
    const int set = lua_setmetatable(L, 7);
    lua_getfield(L, 1, "missing"); // 8: through __index
    lua_pushstring(L, "missing");
    lua_rawget(L, 1); // 9: nil, raw
    const int has_mt = lua_getmetatable(L, 1); // 10: mt
    const int same_mt = lua_rawequal(L, 10, 6);
    lua_pop(L, 1);
    lua_pushfstring(L, "k=%s x=%d raw=%d i1=%s keys=%d set=%d missing=%s rawmissing=%s hasmt=%d samemt=%d eq=%d rawequal=%d lt=%d numlt=%d nomt=%d",
                    lua_tostring(L, 2), (int)lua_tointeger(L, 3), (int)lua_tointeger(L, 4), lua_tostring(L, 5), keys, set,
                    lua_tostring(L, 8), lua_typename(L, lua_type(L, 9)), has_mt, same_mt, lua_equal(L, 1, 7),
                    lua_rawequal(L, 1, 7), lua_lessthan(L, 1, 7), (lua_pushinteger(L, 1), lua_pushinteger(L, 2), lua_lessthan(L, -2, -1)),
                    (lua_pushinteger(L, 0), lua_getmetatable(L, -1)));
    return 1;
}

// ---- calls: call, pcall, error, cpcall, atpanic, status
static int raise_table(lua_State* L)
{
    lua_createtable(L, 0, 1);
    lua_pushstring(L, "boom");
    lua_setfield(L, -2, "what");
    return lua_error(L);
}

static int cp_body(lua_State* L)
{
    lua_pushstring(L, (const char*)lua_touserdata(L, 1));
    lua_setfield(L, LUA_GLOBALSINDEX, "parity_cpcall");
    return 0;
}

static int cp_fail(lua_State* L)
{
    return luaL_error(L, "cp %s", "failed");
}

static int panic(lua_State* L)
{
    (void)L;
    return 0;
}

static int calls(lua_State* L)
{
    lua_settop(L, 0);
    // call: string.rep("ab", 3)
    lua_getfield(L, LUA_GLOBALSINDEX, "string");
    lua_getfield(L, -1, "rep");
    lua_pushstring(L, "ab");
    lua_pushinteger(L, 3);
    lua_call(L, 2, 1); // 2: "ababab"
    // pcall of a function that raises a table
    lua_pushcclosure(L, raise_table, 0);
    const int perr = lua_pcall(L, 0, 0, 0); // 3: the table
    lua_getfield(L, 3, "what");             // 4
    // pcall with a message handler (debug.traceback stand-in: a function that prefixes)
    luaL_loadstring(L, "return 'handled: ' .. tostring(...)"); // 5: handler
    luaL_loadstring(L, "error('plain', 0)");
    const int perr2 = lua_pcall(L, 0, 0, 5); // 6: handled message
    const int ok_cp = lua_cpcall(L, cp_body, (void*)"via cpcall");
    lua_getfield(L, LUA_GLOBALSINDEX, "parity_cpcall"); // 7
    const int bad_cp = lua_cpcall(L, cp_fail, NULL);  // 8: its message
    lua_CFunction old = lua_atpanic(L, panic);
    const int restored = lua_atpanic(L, old) == panic;
    lua_pushfstring(L, "call=%s pcall=%d what=%s handled=%d:%s cpcall=%d:%s badcp=%d:%s atpanic=%d status=%d",
                    lua_tostring(L, 2), perr, lua_tostring(L, 4), perr2, lua_tostring(L, 6), ok_cp, lua_tostring(L, 7),
                    bad_cp, lua_tostring(L, 8), restored, lua_status(L));
    return 1;
}

// ---- chunks: load (a reader), dump (a writer), luaL_loadbuffer, luaL_loadstring, luaL_loadfile
struct reader_state {
    const char* text;
    size_t size;
    int done;
};

static const char* reader(lua_State* L, void* data, size_t* size)
{
    struct reader_state* r = (struct reader_state*)data;
    (void)L;
    if (r->done) {
        *size = 0;
        return NULL;
    }
    r->done = 1;
    *size = r->size;
    return r->text;
}

struct dump_buffer {
    char* data;
    size_t size;
};

static int writer(lua_State* L, const void* p, size_t size, void* data)
{
    struct dump_buffer* b = (struct dump_buffer*)data;
    (void)L;
    char* grown = (char*)realloc(b->data, b->size + size);
    if (grown == NULL)
        return 1;
    memcpy(grown + b->size, p, size);
    b->data = grown;
    b->size += size;
    return 0;
}

static int chunks(lua_State* L)
{
    lua_settop(L, 0);
    struct reader_state r = {"local a, b = ... return a * b", 0, 0};
    r.size = strlen(r.text);
    const int loaded = lua_load(L, reader, &r, "=reader"); // 1
    struct dump_buffer dumped = {NULL, 0};
    const int dump = lua_dump(L, writer, &dumped);
    lua_pushinteger(L, 6);
    lua_pushinteger(L, 7);
    lua_call(L, 2, 1); // 1: 42
    const int from_dump = luaL_loadbuffer(L, dumped.data, dumped.size, "=dumped"); // 2
    free(dumped.data);
    lua_pushinteger(L, 3);
    lua_pushinteger(L, 5);
    lua_call(L, 2, 1); // 2: 15
    const int buf = luaL_loadbuffer(L, "return 'buffer'", 15, "=buffer");
    lua_call(L, 0, 1); // 3
    const int str = luaL_loadstring(L, "return 'string'");
    lua_call(L, 0, 1); // 4
    const int syntax = luaL_loadstring(L, "return +"); // 5: the error
    const int file = luaL_loadfile(L, "Z:\\no\\such\\parity.lua"); // 6
    lua_pushfstring(L, "load=%d r=%d dump=%d undumped=%d r=%d buffer=%d:%s string=%d:%s syntax=%d nofile=%d",
                    loaded, (int)lua_tointeger(L, 1), dump, from_dump, (int)lua_tointeger(L, 2), buf, lua_tostring(L, 3),
                    str, lua_tostring(L, 4), syntax, file);
    return 1;
}

// ---- coroutines: newthread, xmove, resume, yield (cyield, from parity.lua), status
static int cyield(lua_State* L)
{
    lua_pushinteger(L, lua_tointeger(L, 1) * 10);
    return lua_yield(L, 1);
}

static int threads(lua_State* L)
{
    lua_settop(L, 0);
    lua_State* co = lua_newthread(L); // 1
    luaL_loadstring(co, "local a = ... local b = coroutine.yield(a + 1) return b * 2");
    lua_pushinteger(L, 1);
    lua_xmove(L, co, 1);
    const int first = lua_resume(co, 1);
    const int yielded = (int)lua_tointeger(co, -1);
    const int status_yield = lua_status(co);
    lua_settop(co, 0);
    lua_pushinteger(co, 5);
    const int second = lua_resume(co, 1);
    const int returned = (int)lua_tointeger(co, -1);
    lua_xmove(co, L, 1); // 2
    const int in_thread = lua_pushthread(co);
    lua_pushfstring(L, "resume=%d yielded=%d status=%d resume=%d returned=%d moved=%d main=%d status=%d", first, yielded,
                    status_yield, second, returned, (int)lua_tointeger(L, 2), in_thread, lua_status(co));
    return 1;
}

// ---- the collector and states: gc, getallocf, setallocf, newstate, close, luaL_newstate, luaL_openlibs
static void* parity_alloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    (void)osize;
    ++*(int*)ud;
    if (nsize == 0) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, nsize);
}

static int states(lua_State* L)
{
    const int count = lua_gc(L, LUA_GCCOUNT, 0) > 0;
    const int stop = lua_gc(L, LUA_GCSTOP, 0);
    const int restart = lua_gc(L, LUA_GCRESTART, 0);
    const int collect = lua_gc(L, LUA_GCCOLLECT, 0);
    void* ud = NULL;
    lua_Alloc f = lua_getallocf(L, &ud);
    lua_setallocf(L, f, ud);
    void* ud2 = NULL;
    const int same = lua_getallocf(L, &ud2) == f && ud2 == ud;
    int calls = 0;
    lua_State* own = lua_newstate(parity_alloc, &calls);
    int own_ok = own != NULL;
    if (own != NULL) {
        lua_pushstring(own, "in its own state");
        own_ok = strcmp(lua_tostring(own, -1), "in its own state") == 0;
        lua_close(own);
    }
    lua_State* fresh = luaL_newstate();
    int fresh_ok = 0;
    if (fresh != NULL) {
        luaL_openlibs(fresh);
        fresh_ok = luaL_loadstring(fresh, "return string.format('%d', math.max(3, 8))") == 0 &&
                   lua_pcall(fresh, 0, 1, 0) == 0 && strcmp(lua_tostring(fresh, -1), "8") == 0;
        lua_close(fresh);
    }
    lua_pushfstring(L, "count=%d stop=%d restart=%d collect=%d allocf=%d newstate=%d allocated=%d luaL_newstate=%d", count,
                    stop, restart, collect, same, own_ok, YESNO(calls > 0), fresh_ok);
    return 1;
}

// ---- the debug interface: getstack, getinfo, getlocal, setlocal, getupvalue, setupvalue, sethook, gethook,
// gethookmask, gethookcount, getfenv, setfenv
static void hook(lua_State* L, lua_Debug* ar)
{
    (void)L;
    (void)ar;
}

static int locals(lua_State* L) // called from a Lua function whose first local is 5: sets it to 99
{
    lua_Debug ar;
    if (!lua_getstack(L, 1, &ar))
        return luaL_error(L, "no caller");
    lua_getinfo(L, "Sln", &ar);
    const char* name = lua_getlocal(L, &ar, 1);
    const int value = (int)lua_tointeger(L, -1);
    lua_pop(L, 1);
    lua_pushinteger(L, 99);
    const char* set = lua_setlocal(L, &ar, 1);
    lua_pushfstring(L, "what=%s src=%s line=%d defined=%d local=%s=%d set=%s nolevel=%d", ar.what, ar.short_src,
                    ar.currentline, ar.linedefined, name, value, set, lua_getstack(L, 50, &ar));
    return 1;
}

static int upvalues(lua_State* L) // a Lua closure with one upvalue
{
    const char* name = lua_getupvalue(L, 1, 1);
    const int value = (int)lua_tointeger(L, -1);
    lua_pop(L, 1);
    lua_pushinteger(L, value + 1);
    const char* set = lua_setupvalue(L, 1, 1);
    lua_sethook(L, hook, LUA_MASKCOUNT, 1000);
    const int got = lua_gethook(L) == hook && lua_gethookmask(L) == LUA_MASKCOUNT && lua_gethookcount(L) == 1000;
    lua_sethook(L, NULL, 0, 0);
    // fenv: the closure's environment is a fresh table with y = 3
    lua_getfenv(L, 1);
    const int env_is_globals = lua_rawequal(L, -1, LUA_GLOBALSINDEX);
    lua_pop(L, 1);
    lua_createtable(L, 0, 1);
    lua_pushinteger(L, 3);
    lua_setfield(L, -2, "y");
    const int setenv = lua_setfenv(L, 1);
    lua_pushfstring(L, "up=%s=%d set=%s hook=%d unhooked=%d globals=%d setfenv=%d", name, value, set, got,
                    YESNO(lua_gethook(L) == NULL), env_is_globals, setenv);
    return 1;
}

// ---- the auxiliary library's arguments: checkany, checkinteger, checklstring, checknumber, checkoption, checktype,
// checkstack, optinteger, optlstring, optnumber, argerror, typerror, where
static int args(lua_State* L) // (int, string, number, option[, int, string, number])
{
    static const char* const options[] = {"red", "green", "blue", NULL};
    luaL_checkany(L, 1);
    const lua_Integer i = luaL_checkinteger(L, 1);
    size_t len = 0;
    const char* s = luaL_checklstring(L, 2, &len);
    const lua_Number n = luaL_checknumber(L, 3);
    const int option = luaL_checkoption(L, 4, "green", options);
    luaL_checkstack(L, 50, "parity");
    const lua_Integer oi = luaL_optinteger(L, 5, -1);
    const char* os = luaL_optlstring(L, 6, "dflt", NULL);
    const lua_Number on = luaL_optnumber(L, 7, 0.5);
    lua_pushfstring(L, "i=%d s=%s len=%d n=%f option=%d opt=%d,%s,%f", (int)i, s, (int)len, n, option, (int)oi, os, on);
    return 1;
}

static int need_table(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_pushstring(L, "table");
    return 1;
}

static int bad_arg(lua_State* L)
{
    return luaL_argerror(L, 2, "made up");
}

static int bad_type(lua_State* L)
{
    return luaL_typerror(L, 1, "widget");
}

static int where(lua_State* L)
{
    luaL_where(L, 1);
    return 1;
}

static int raise(lua_State* L)
{
    return luaL_error(L, "%s #%d", "raised", 7);
}

// ---- the auxiliary library's tables, metatables, references and buffers: findtable, register, openlib,
// newmetatable, getmetafield, callmeta, checkudata, ref, unref, gsub, buffinit, addlstring, addstring, addvalue,
// prepbuffer, pushresult
static int reg_one(lua_State* L)
{
    lua_pushstring(L, "one");
    return 1;
}

static int reg_two(lua_State* L)
{
    lua_pushstring(L, "two");
    return 1;
}

static int udata_tostring(lua_State* L)
{
    lua_pushfstring(L, "widget %d", *(int*)luaL_checkudata(L, 1, "parity.widget"));
    return 1;
}

static int aux(lua_State* L)
{
    static const luaL_Reg one[] = {{"one", reg_one}, {NULL, NULL}};
    static const luaL_Reg two[] = {{"two", reg_two}, {NULL, NULL}};
    lua_settop(L, 0);
    const char* found = luaL_findtable(L, LUA_GLOBALSINDEX, "parity_a.b.c", 1); // 1
    const char* clash = (lua_pushstring(L, "x"), lua_setfield(L, LUA_GLOBALSINDEX, "parity_s"),
                         luaL_findtable(L, LUA_GLOBALSINDEX, "parity_s.t", 1)); // "parity_s.t": parity_s isn't a table
    lua_settop(L, 0);
    luaL_register(L, "parity_reg", one); // 1: the global table parity_reg
    luaL_openlib(L, NULL, two, 0);       // into it too
    lua_getfield(L, 1, "two");
    lua_call(L, 0, 1); // 2
    const int fresh = luaL_newmetatable(L, "parity.widget"); // 3
    const int again = luaL_newmetatable(L, "parity.widget"); // 4
    lua_pop(L, 1);
    lua_pushcclosure(L, udata_tostring, 0);
    lua_setfield(L, 3, "__tostring");
    lua_pushstring(L, "parity.widget");
    lua_setfield(L, 3, "__name");
    int* w = (int*)lua_newuserdata(L, sizeof(int)); // 4
    *w = 12;
    lua_pushvalue(L, 3);
    lua_setmetatable(L, 4);
    const int meta = luaL_getmetafield(L, 4, "__name"); // 5: the name
    const int nometa = luaL_getmetafield(L, 4, "__nothing");
    const int called = luaL_callmeta(L, 4, "__tostring"); // 6: "widget 12"
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);       // takes 6
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);               // 6 again
    luaL_unref(L, LUA_REGISTRYINDEX, ref);
    lua_pushnil(L);
    const int nilref = luaL_ref(L, LUA_REGISTRYINDEX);
    const char* g = luaL_gsub(L, "a-b-c", "-", "+"); // 7
    luaL_Buffer b;
    luaL_buffinit(L, &b);
    luaL_addlstring(&b, "len|", 4);
    luaL_addstring(&b, "str|");
    char* room = luaL_prepbuffer(&b);
    memcpy(room, "prep|", 5);
    luaL_addsize(&b, 5);
    for (int i = 0; i < 3000; ++i) // past LUAL_BUFFERSIZE: the buffer goes to the stack and back
        luaL_addchar(&b, (char)('a' + i % 26));
    lua_pushstring(L, "|value");
    luaL_addvalue(&b);
    luaL_pushresult(&b); // 8
    size_t blen = 0;
    const char* bs = lua_tolstring(L, -1, &blen);
    lua_pushlstring(L, bs, 13); // 9: the buffer's start
    lua_pushfstring(L, "findtable=%s clash=%s two=%s newmt=%d,%d getmetafield=%d:%s nometa=%d callmeta=%d ref=%s nilref=%d gsub=%s buffer=%d:%s...%s",
                    found == NULL ? "ok" : found, clash == NULL ? "none" : clash, lua_tostring(L, 2), fresh, again, meta,
                    lua_tostring(L, 5), nometa, called, lua_tostring(L, 6), nilref, g, (int)blen, lua_tostring(L, 9),
                    bs + blen - 10);
    return 1;
}

static int make_widget(lua_State* L)
{
    *(int*)lua_newuserdata(L, sizeof(int)) = (int)luaL_checkinteger(L, 1);
    luaL_getmetatable(L, "parity.widget");
    lua_setmetatable(L, -2);
    return 1;
}

static int widget_value(lua_State* L)
{
    lua_pushinteger(L, *(int*)luaL_checkudata(L, 1, "parity.widget"));
    return 1;
}

static const luaL_Reg kFunctions[] = {
    {"stack", stack},        {"types", types},     {"strings", strings},         {"pointer", pointer},
    {"tables", tables},
    {"calls", calls},        {"chunks", chunks},   {"threads", threads},         {"states", states},
    {"locals", locals},      {"upvalues", upvalues}, {"args", args},             {"need_table", need_table},
    {"bad_arg", bad_arg},    {"bad_type", bad_type}, {"where", where},           {"raise", raise},
    {"aux", aux},            {"cyield", cyield},   {"make_widget", make_widget}, {"widget_value", widget_value},
    {"raise_table", raise_table}, {NULL, NULL}};

__declspec(dllexport) int luaopen_paritymod(lua_State* L)
{
    lua_createtable(L, 0, sizeof kFunctions / sizeof kFunctions[0]);
    luaL_openlib(L, NULL, kFunctions, 0);
    return 1;
}
