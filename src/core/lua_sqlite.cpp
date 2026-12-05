#include "lua_sqlite.hpp"

#include <lua.hpp>
#include <windows.h>

#include <string>

extern "C" int luaopen_lsqlite3(lua_State* L); // third_party\lsqlite3\lsqlite3.c

namespace vanacore::lua_sqlite {
namespace {

// A name in the system's code page (io.open's, and Windower's addon_path) as UTF-8; one that is UTF-8 already (or plain
// ASCII) stays as it is.
bool to_utf8(const char* text, size_t length, std::string& out)
{
    if (length == 0 || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, static_cast<int>(length), nullptr, 0) != 0)
        return false;
    const int wide_length = MultiByteToWideChar(CP_ACP, 0, text, static_cast<int>(length), nullptr, 0);
    if (wide_length <= 0)
        return false;
    std::wstring wide(static_cast<size_t>(wide_length), L'\0');
    MultiByteToWideChar(CP_ACP, 0, text, static_cast<int>(length), wide.data(), wide_length);
    const int utf8_length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_length, nullptr, 0, nullptr, nullptr);
    if (utf8_length <= 0)
        return false;
    out.assign(static_cast<size_t>(utf8_length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_length, out.data(), utf8_length, nullptr, nullptr);
    return true;
}

// sqlite3.open(filename, flags): lsqlite3's (upvalue 1), with the file's name in UTF-8
int open_database(lua_State* L)
{
    size_t length = 0;
    const char* name = luaL_checklstring(L, 1, &length);
    std::string utf8;
    if (to_utf8(name, length, utf8)) {
        lua_pushlstring(L, utf8.data(), utf8.size());
        lua_replace(L, 1);
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

} // namespace

int open(lua_State* L)
{
    luaopen_lsqlite3(L); // the module, on the top of the stack (and the global sqlite3)
    lua_pushstring(L, "open");
    lua_pushstring(L, "open");
    lua_rawget(L, -3);
    lua_pushcclosure(L, &open_database, 1);
    lua_rawset(L, -3);
    return 1;
}

} // namespace vanacore::lua_sqlite
