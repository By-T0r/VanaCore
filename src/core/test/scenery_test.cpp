// From a Visual Studio developer prompt:
// cl /EHsc /std:c++20 /DNOMINMAX scenery_test.cpp ../zoneweather.cpp
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "../zoneweather.hpp"
#include "../dats.hpp"

static std::filesystem::path sample;
namespace vanacore::dats {
std::wstring path(std::uint32_t) { return sample.wstring(); }
}

int main() {
    wchar_t dir[MAX_PATH], name[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, dir) || !GetTempFileNameW(dir, L"vcs", 0, name)) return 1;
    sample = name;
    std::ofstream dat(sample, std::ios::binary);
    auto section = [&](const char* tag, unsigned kind, unsigned sound = 0) {
        unsigned meta = ((sound ? 2u : 1u) << 7) | kind;
        char padding[8]{};
        dat.write(tag, 4).write(reinterpret_cast<char*>(&meta), 4).write(padding, 8);
        if (sound) dat.write("SeSep\0\0\0", 8).write(reinterpret_cast<char*>(&sound), 4).write(padding, 4);
    };
    section("zone", 1);
    for (const char* folder : {"door", "lift", "xdoo", "effe", "mode", "weat", "@123"}) {
        section(folder, 1); section("snd0", 61, 8008); section("end ", 0);
    }
    section("even", 1); section("_456", 1); section("snd0", 61, 8082);
    section("end ", 0); section("end ", 0);
    section("misc", 1); section("snd0", 61, 128001); section("end ", 0); section("end ", 0);
    dat.close();
    auto ids = vanacore::zoneweather::scenery_sounds(1);
    std::filesystem::remove(sample);
    assert(ids && *ids == std::vector<std::uint32_t>({8008, 8082}));
}
