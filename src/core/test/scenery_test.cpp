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
    unsigned id = 8008;
    for (const char* folder : {"door", "lift", "xdoo", "effe", "mode", "weat", "@123"}) {
        section(folder, 1); section("snd0", 61, id++); section("end ", 0);
    }
    section("even", 1); section("_456", 1); section("snd0", 61, 8082);
    section("end ", 0); section("end ", 0);
    section("misc", 1); section("snd0", 61, 128001); section("end ", 0); section("end ", 0);
    dat.close();

    using vanacore::zoneweather::scenery_sounds;
    const auto valid = sample.wstring() + L".valid";
    std::filesystem::rename(sample, valid);
    assert(!scenery_sounds(1)); // Path known, file not available yet.
    std::filesystem::copy_file(valid, sample);
    const auto size = std::filesystem::file_size(sample);
    for (const auto length : {0u, 32u, 35u, 52u, 80u}) {
        std::filesystem::resize_file(sample, length);
        assert(!scenery_sounds(1)); // Empty, missing closing section, partial header or partial payload.
        std::filesystem::copy_file(valid, sample, std::filesystem::copy_options::overwrite_existing);
    }
    // A short sound section amid otherwise valid sections must also invalidate the inventory.
    {
        dat.open(sample, std::ios::binary | std::ios::trunc);
        section("zone", 1); section("lift", 1); section("snd0", 61); section("end ", 0); section("end ", 0);
        dat.close();
    }
    assert(!scenery_sounds(1));
    std::filesystem::copy_file(valid, sample, std::filesystem::copy_options::overwrite_existing);
    {
        std::ofstream tail(sample, std::ios::binary | std::ios::app);
        char zero[16]{};
        tail.write(zero, sizeof zero);
    }
    assert(!scenery_sounds(1)); // Invalid length after a complete list.
    std::filesystem::resize_file(sample, size);
    auto ids = scenery_sounds(1);
    assert(ids && *ids == std::vector<std::uint32_t>({8008, 8009, 8010, 8011, 8012, 8013, 8014, 8082}));
    dat.open(sample, std::ios::binary | std::ios::trunc);
    section("zone", 1); section("end ", 0);
    dat.close();
    auto empty = scenery_sounds(2);
    assert(empty && empty->empty());
    assert(scenery_sounds(1) == ids); // Only successful reads are cached.
    std::filesystem::remove(sample);
    std::filesystem::remove(valid);
}
