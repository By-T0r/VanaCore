#include "luacore.hpp"

#include <windows.h>

#include <lua.hpp>
#include <vanacore/luacore_api.h>

#include <string>

#include "log.hpp"

namespace vanacore::luacore {
namespace {

static_assert(kLuaCoreCount == 114, "Windower's LuaCore.dll exports 114 Lua functions");

bool g_tried = false;

// This DLL's folder, with a trailing backslash
std::wstring own_folder()
{
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&ensure), &self))
        return {};
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0)
            return {};
        if (length < path.size()) {
            path.resize(length);
            break;
        }
        path.resize(path.size() * 2);
    }
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
}

} // namespace

void ensure()
{
    if (g_tried)
        return;
    g_tried = true;
    if (GetModuleHandleW(L"LuaCore.dll") != nullptr) {
        log::write(L"Addons: a LuaCore.dll is in the game already; VanaCore's isn't loaded");
        return;
    }
    const std::wstring path = own_folder() + L"LuaCore.dll";
    const HMODULE module = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (module == nullptr) {
        log::write(L"Addons: %ls didn't load (error %lu): a Windower addon's own DLL won't find Lua", path.c_str(),
                   GetLastError());
        return;
    }
    const auto bind = reinterpret_cast<VanaCoreLuaBindFn>(reinterpret_cast<void*>(GetProcAddress(module, VANACORE_LUACORE_BIND)));
#define VANACORE_LUACORE_ADDRESS(name) reinterpret_cast<void*>(&name),
    static void* const functions[] = {VANACORE_LUACORE_FUNCTIONS(VANACORE_LUACORE_ADDRESS)};
#undef VANACORE_LUACORE_ADDRESS
    if (bind == nullptr || bind(kLuaCoreVersion, functions, kLuaCoreCount) == 0) {
        // not this VanaCore's (an older or newer one's): gone again, so nothing finds a LuaCore.dll that isn't bound
        FreeLibrary(module);
        log::write(L"Addons: %ls isn't this VanaCore's (it took no Lua): a Windower addon's own DLL won't find Lua",
                   path.c_str());
        return;
    }
    log::write(L"Addons: LuaCore.dll loaded, for Windower addons' own DLLs");
} // cppcheck-suppress resourceLeak ; kept loaded for the game's life: Windower addons' own DLLs find Lua in it

} // namespace vanacore::luacore
