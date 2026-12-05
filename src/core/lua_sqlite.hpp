#pragma once

struct lua_State;

// require 'sqlite3' for addons: lsqlite3 over SQLite (third_party\lsqlite3, third_party\sqlite), linked in, as Windower's
// Lua host has it built in (Trust keeps its settings and item data in SQLite databases). It sets the global sqlite3 too, as
// lsqlite3 does on Lua 5.1. sqlite3.open takes the file's name as the addon has it: a path in the system's code page (what
// io.open takes) is turned into the UTF-8 SQLite wants.
namespace vanacore::lua_sqlite {

int open(lua_State* L); // package.preload['sqlite3']

} // namespace vanacore::lua_sqlite
