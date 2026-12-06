// LuaCore.dll's test, outside the game. Runs parity.lua (and through it testmod.dll and paritymod.dll, two module DLLs
// that find Lua only through LuaCore.dll) in the Lua of a LuaCore.dll, and prints its transcript:
//
//   luacore_test.exe vanacore <VanaCore's LuaCore.dll> <modules folder> <parity.lua>
//       VanaCore's: bound as luacore.cpp binds it, to VanaCore's LuaJIT (linked in here as VanaCore.Core links it);
//       first, that its exports are the list's and that VanaCoreLuaBind refuses a wrong count or version
//   luacore_test.exe windower <Windower's LuaCore.dll> <modules folder> <parity.lua>
//       Windower's own, its Lua and all
//
// Everything after loading goes through the loaded LuaCore.dll by name, the same for both. run.cmd compares the two.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <vanacore/luacore_api.h>

static int bind_vanacore(HMODULE module)
{
    VanaCoreLuaBindFn bind = (VanaCoreLuaBindFn)(void*)GetProcAddress(module, VANACORE_LUACORE_BIND);
#define ADDRESS(name) (void*)&name,
    static void* const functions[] = {VANACORE_LUACORE_FUNCTIONS(ADDRESS)};
    if (bind == NULL) {
        fprintf(stderr, "luacore_test: FAIL: no %s\n", VANACORE_LUACORE_BIND);
        return 0;
    }
    if (bind(kLuaCoreVersion, functions, kLuaCoreCount - 1) != 0 || bind(kLuaCoreVersion + 1, functions, kLuaCoreCount) != 0) {
        fprintf(stderr, "luacore_test: FAIL: VanaCoreLuaBind took a wrong count or version\n");
        return 0;
    }
    if (bind(kLuaCoreVersion, functions, kLuaCoreCount) != 1) {
        fprintf(stderr, "luacore_test: FAIL: VanaCoreLuaBind refused VanaCore's Lua\n");
        return 0;
    }
    return 1;
}

static char* read_file(const char* path, size_t* size)
{
    FILE* f = NULL;
    if (fopen_s(&f, path, "rb") != 0 || f == NULL)
        return NULL;
    fseek(f, 0, SEEK_END);
    const long length = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* data = (char*)malloc((size_t)length + 1);
    if (data != NULL && fread(data, 1, (size_t)length, f) != (size_t)length) {
        free(data);
        data = NULL;
    }
    fclose(f);
    if (data != NULL)
        *size = (size_t)length;
    return data;
}

#define FROM(module, type, name) ((type)(void*)GetProcAddress(module, name))

int main(int argc, char** argv)
{
    if (argc < 5 || (strcmp(argv[1], "vanacore") != 0 && strcmp(argv[1], "windower") != 0)) {
        fprintf(stderr, "luacore_test: vanacore|windower <LuaCore.dll> <modules folder> <parity.lua>\n");
        return 2;
    }
    const int vanacore = strcmp(argv[1], "vanacore") == 0;
    HMODULE module = LoadLibraryExA(argv[2], NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (module == NULL) {
        fprintf(stderr, "luacore_test: %s didn't load (%lu)\n", argv[2], GetLastError());
        return 1;
    }
    int exports = 0;
#define COUNT_EXPORT(name) exports += GetProcAddress(module, #name) != NULL;
    VANACORE_LUACORE_FUNCTIONS(COUNT_EXPORT)
    if (exports != kLuaCoreCount) {
        fprintf(stderr, "luacore_test: FAIL: %s exports %d of the list's %d Lua functions\n", argv[2], exports, kLuaCoreCount);
        return 1;
    }
    if (vanacore && !bind_vanacore(module))
        return 1;

    lua_State* (*newstate)(void) = FROM(module, lua_State* (*)(void), "luaL_newstate");
    void (*openlibs)(lua_State*) = FROM(module, void (*)(lua_State*), "luaL_openlibs");
    int (*loadbuffer)(lua_State*, const char*, size_t, const char*) =
        FROM(module, int (*)(lua_State*, const char*, size_t, const char*), "luaL_loadbuffer");
    void (*pushstring)(lua_State*, const char*) = FROM(module, void (*)(lua_State*, const char*), "lua_pushstring");
    int (*pcall)(lua_State*, int, int, int) = FROM(module, int (*)(lua_State*, int, int, int), "lua_pcall");
    const char* (*tolstring)(lua_State*, int, size_t*) = FROM(module, const char* (*)(lua_State*, int, size_t*), "lua_tolstring");
    void (*close)(lua_State*) = FROM(module, void (*)(lua_State*), "lua_close");

    size_t size = 0;
    char* script = read_file(argv[4], &size);
    if (script == NULL) {
        fprintf(stderr, "luacore_test: can't read %s\n", argv[4]);
        return 1;
    }
    lua_State* L = newstate();
    openlibs(L);
    static const char kVersion[] = "return jit and jit.version or _VERSION";
    if (loadbuffer(L, kVersion, sizeof kVersion - 1, "=version") == 0 && pcall(L, 0, 1, 0) == 0)
        fprintf(stderr, "luacore_test: %s's LuaCore.dll: %s, %d exports\n", argv[1], tolstring(L, -1, NULL), exports);
    if (loadbuffer(L, script, size, "=parity") != 0 || (pushstring(L, argv[3]), pcall(L, 1, 1, 0)) != 0) {
        fprintf(stderr, "luacore_test: FAIL: %s\n", tolstring(L, -1, NULL));
        return 1;
    }
    size_t length = 0;
    const char* transcript = tolstring(L, -1, &length);
    fwrite(transcript, 1, length, stdout);
    fputs("\n", stdout);
    close(L);
    free(script);
    return 0;
}
