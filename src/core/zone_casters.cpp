#include "zone_casters.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "dats.hpp"
#include "log.hpp"
#include "scan.hpp"
#include "zonefloor.hpp"
#include "zonemesh.hpp"

namespace vanacore::zone_casters {
namespace {

struct Job {
    int zone = 0;
    bool shade = false; // the ray-traced reflections want the meshes' textures and colours too (refl_rt 2)
    zonemesh::Mesh mesh;
    // the canopy (canopy(), below): each cell's highest leaf, the world's y in sixteenths of a yalm; empty: none
    std::vector<std::int16_t> canopy;
    unsigned canopy_nx = 0, canopy_nz = 0, canopy_cells = 0; // ... its cells each way, and how many have leaves over them
    float canopy_lo[2] = {0, 0}, canopy_cell = 0;             // ... its corner in the world (x, z) and a cell's side
    std::vector<int> subs; // the zone's sub-areas (zonemesh::sub_areas)
    bool ok = false;
    std::string why;
    std::atomic<bool> done{false};
};

std::shared_ptr<Job> g_job; // the read under way, or done and not yet handed over
int g_wanted = 0;           // the zone whose meshes were last asked for (0: none)
bool g_shaded = false;      // ... and the read had the textures and colours the ray-traced reflections want

// The sub-area the player is in (zonemesh::sub_areas: a house's or a shop's rooms, from a DAT of their own): its meshes' solid
// parts, roofs for the rain's and the snow's shelter (vanacore_gfx_set_sub_area_mesh). The zone's DAT has the building's closed
// shell alone, and a back room of a San d'Oria house the shell has no roof over had the snow falling and lying in it (2026-12-08)
struct SubJob {
    int zone = 0, sub = 0;
    std::vector<float> pos;
    bool ok = false;
    std::string why;
    std::atomic<bool> done{false};
};

std::shared_ptr<SubJob> g_sub_job; // the read under way, or done and not yet handed over
int g_sub_wanted = 0;              // the sub-area whose meshes were last asked for (0: none)
std::vector<int> g_subs;           // the sub-areas of the zone read last (g_subs_zone)
int g_subs_zone = 0;

// The sub-area the game shows: its zone renderer (DAT_105FD284, casters.cpp) has it at +0x17C, copied from the one asked for
// (+0x48) once that one's DAT is in (FUN_10177280's steps; 0 out of every sub-area):
//   mov ecx,[esi+48h]; add esp,8; mov [esi+17Ch],ecx
// and the global the renderer hangs from, as bumpmap.cpp finds it:
//   mov ecx,[renderer]; mov [esp+78h],eax; add esp,8; cmp [ecx+39498h],ebp
constexpr char kShown[] = "8B 4E 48 83 C4 08 89 8E ?? ?? ?? ??";
constexpr std::ptrdiff_t kShownAt = 8;
constexpr char kRenderer[] = "8B 0D ?? ?? ?? ?? 89 44 24 78 83 C4 08 39 A9 98 94 03 00";
constexpr std::ptrdiff_t kRendererAt = 2;

// The zone's model DAT, as grass_floors.cpp finds it
std::uint32_t model_file(int zone)
{
    if (zone >= kRoom)
        return 100u + static_cast<std::uint32_t>(zone - kRoom);
    return zone < 0x100 ? 100u + static_cast<std::uint32_t>(zone) : 0x147B3u + static_cast<std::uint32_t>(zone - 0x100);
}

// The canopy: over a grid laid on the whole zone, the highest cut-out surface over each cell - a tree's leaves, an awning's
// cloth. The rain's shelter map has the zone's solid parts for its roofs (d3d8_set_cover_mesh) and none of these, so the settling
// snow lay as thick under a tree as in the open; with this it lies thinner there (gfx: d3d8_canopy.h, snow_open). Laid here, on
// the reading thread: East Ronfaure has 594 thousand cut-out triangles, the Sanctuary of Zi'Tah 1.5 million. A cell is a yalm,
// more in a zone too wide for 2.5 million of them (5 MB). Each triangle marks the cells whose middle it covers, and the one its
// own middle is in (a leaf narrower than a cell); the nearly upright ones (within 10 degrees: a fence, a banner, a trunk's ivy)
// cover nothing. y counts down, so the highest is the smallest.
constexpr std::int16_t kNoCanopy = INT16_MAX;

void canopy(Job& job)
{
    const zonemesh::Mesh& m = job.mesh;
    const std::size_t nv = m.cut.size() / 5;
    float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
    for (const zonemesh::Range& r : m.ranges)
        if (r.texture >= 0 && !r.rt_only && r.count >= 3 && std::size_t{r.first} + r.count <= nv) {
            lo[0] = std::min(lo[0], r.lo[0]), lo[1] = std::min(lo[1], r.lo[2]);
            hi[0] = std::max(hi[0], r.hi[0]), hi[1] = std::max(hi[1], r.hi[2]);
        }
    if (!(hi[0] > lo[0]) || !(hi[1] > lo[1]) || hi[0] - lo[0] > 1e5f || hi[1] - lo[1] > 1e5f)
        return;
    const float cell = std::max(1.0f, std::sqrt((hi[0] - lo[0]) * (hi[1] - lo[1]) / 2.5e6f));
    const int nx = static_cast<int>((hi[0] - lo[0]) / cell) + 1, nz = static_cast<int>((hi[1] - lo[1]) / cell) + 1;
    std::vector<std::int16_t> grid(static_cast<std::size_t>(nx) * static_cast<std::size_t>(nz), kNoCanopy);
    const auto put = [&](int i, int j, float y) {
        if (i < 0 || j < 0 || i >= nx || j >= nz)
            return;
        std::int16_t& at = grid[static_cast<std::size_t>(j) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(i)];
        at = std::min(at, static_cast<std::int16_t>(std::clamp(y * 16.0f, -32767.0f, 32766.0f)));
    };
    for (const zonemesh::Range& r : m.ranges) {
        if (r.texture < 0 || r.rt_only || r.count < 3 || std::size_t{r.first} + r.count > nv)
            continue;
        for (std::size_t t = r.first; t + 2 < std::size_t{r.first} + r.count; t += 3) {
            const float* a = &m.cut[t * 5];
            const float* b = a + 5;
            const float* c = a + 10;
            const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
            const float px = uy * vz - uz * vy, py = uz * vx - ux * vz, pz = ux * vy - uy * vx;
            const float l2 = px * px + py * py + pz * pz;
            if (!(l2 > 1e-12f) || py * py < 0.03f * l2)
                continue;
            put(static_cast<int>(((a[0] + b[0] + c[0]) / 3.0f - lo[0]) / cell), static_cast<int>(((a[2] + b[2] + c[2]) / 3.0f - lo[1]) / cell),
                (a[1] + b[1] + c[1]) / 3.0f);
            const int i0 = std::max(0, static_cast<int>((std::min({a[0], b[0], c[0]}) - lo[0]) / cell));
            const int i1 = std::min(nx - 1, static_cast<int>((std::max({a[0], b[0], c[0]}) - lo[0]) / cell));
            const int j0 = std::max(0, static_cast<int>((std::min({a[2], b[2], c[2]}) - lo[1]) / cell));
            const int j1 = std::min(nz - 1, static_cast<int>((std::max({a[2], b[2], c[2]}) - lo[1]) / cell));
            for (int j = j0; j <= j1; ++j)
                for (int i = i0; i <= i1; ++i) {
                    const float x = lo[0] + (static_cast<float>(i) + 0.5f) * cell, z = lo[1] + (static_cast<float>(j) + 0.5f) * cell;
                    const float d0 = (b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0]);
                    const float d1 = (c[0] - b[0]) * (z - b[2]) - (c[2] - b[2]) * (x - b[0]);
                    const float d2 = (a[0] - c[0]) * (z - c[2]) - (a[2] - c[2]) * (x - c[0]);
                    if ((d0 < 0.0f || d1 < 0.0f || d2 < 0.0f) && (d0 > 0.0f || d1 > 0.0f || d2 > 0.0f))
                        continue;
                    const float area = d0 + d1 + d2;
                    if (std::fabs(area) > 1e-9f)
                        put(i, j, (a[1] * d1 + b[1] * d2 + c[1] * d0) / area); // the height by the barycentric weights
                }
        }
    }
    job.canopy_cells = static_cast<unsigned>(std::count_if(grid.begin(), grid.end(), [](std::int16_t y) { return y != kNoCanopy; }));
    if (job.canopy_cells == 0)
        return;
    job.canopy = std::move(grid);
    job.canopy_nx = static_cast<unsigned>(nx), job.canopy_nz = static_cast<unsigned>(nz);
    job.canopy_lo[0] = lo[0], job.canopy_lo[1] = lo[1], job.canopy_cell = cell;
}

// Why: a thread's uncaught exception ends the game at once (std::terminate, no crash report). The Sanctuary of Zi'Tah's meshes
// laid in the world are 108 MB (2.07 million triangles, 2.4x the next zone), grown in vectors that each want one free block that
// size in the 32-bit game; a player whose address space was fuller than ours lost the game the moment the zone came in, and again
// at every login there (2026-11-17, the megathread). Short of memory, the shadows come from the game's draws, as with it off.
void read(std::shared_ptr<Job> job)
{
    try {
        std::vector<std::uint8_t> dat;
        if (dats::read(model_file(job->zone), dat)) {
            job->ok = zonemesh::read(dat, zonefloor::game_key_table(), game_key_table2(), job->mesh, job->why, job->shade);
            job->subs = zonemesh::sub_areas(dat);
        } else
            job->why = "its model DAT couldn't be read";
    } catch (const std::bad_alloc&) {
        job->mesh = zonemesh::Mesh{}, job->ok = false, job->why = "not enough free memory in the game for them";
    } catch (const std::exception& e) {
        job->mesh = zonemesh::Mesh{}, job->ok = false, job->why = e.what();
    }
    try { // (short of memory for it: the meshes stay, the snow lies under trees as it did)
        if (job->ok)
            canopy(*job);
    } catch (const std::exception&) {
        job->canopy.clear();
    }
    job->done = true;
}

void hand(int zone, const Job* job)
{
    const zonemesh::Mesh* m = job != nullptr ? &job->mesh : nullptr;
    VanaZoneMesh v{};
    v.zone = zone;
    std::vector<VanaZoneMeshRange> ranges;
    std::vector<VanaZoneMeshTexture> textures;
    if (m != nullptr) {
        for (const zonemesh::Range& r : m->ranges)
            ranges.push_back({r.first, r.count, r.texture, {r.lo[0], r.lo[1], r.lo[2]}, {r.hi[0], r.hi[1], r.hi[2]}, r.rt_only ? 1 : 0});
        for (const zonemesh::Texture& t : m->textures)
            textures.push_back({t.argb.data(), t.width, t.height});
        v.pos = m->pos.data(), v.npos = static_cast<unsigned>(m->pos.size() / 3);
        v.nrm = m->nrm.size() == m->pos.size() / 3 * 4 ? m->nrm.data() : nullptr;
        v.cut = m->cut.data(), v.ncut = static_cast<unsigned>(m->cut.size() / 5);
        v.ranges = ranges.data(), v.nranges = static_cast<unsigned>(ranges.size());
        if (m->uv.size() == m->pos.size() / 3 * 2 && m->col.size() == m->pos.size() / 3 && m->tex.size() == m->pos.size() / 9 &&
            m->cut_col.size() == m->cut.size() / 5)
            v.uv = m->uv.data(), v.col = m->col.data(), v.tex = m->tex.data(), v.cut_col = m->cut_col.data();
        v.textures = textures.data(), v.ntextures = static_cast<unsigned>(textures.size());
        if (!job->canopy.empty()) {
            v.canopy = job->canopy.data(), v.canopy_nx = job->canopy_nx, v.canopy_nz = job->canopy_nz;
            v.canopy_lo[0] = job->canopy_lo[0], v.canopy_lo[1] = job->canopy_lo[1], v.canopy_cell = job->canopy_cell;
        }
    }
    vanacore_gfx_set_zone_mesh(&v);
}

// A sub-area's DAT (the game's FUN_10177850: its id + 0x64, + 0x144F7 from 0x258), read as a zone's: its own meshes where its
// own ZoneDef places them, in the zone's world
void read_sub(std::shared_ptr<SubJob> job)
{
    try {
        const auto file = static_cast<std::uint32_t>(job->sub) + (job->sub < 0x258 ? 0x64u : 0x144F7u);
        std::vector<std::uint8_t> dat;
        zonemesh::Mesh mesh;
        if (dats::read(file, dat))
            job->ok = zonemesh::read(dat, zonefloor::game_key_table(), game_key_table2(), mesh, job->why, false);
        else
            job->why = "its DAT couldn't be read";
        job->pos = std::move(mesh.pos);
    } catch (const std::exception& e) {
        job->pos.clear(), job->ok = false, job->why = e.what();
    }
    job->done = true;
}

// the sub-area the game shows (0: none, or its renderer wasn't found)
int shown_sub_area()
{
    static bool searched = false;
    static const std::uintptr_t* renderer = nullptr;
    static std::uint32_t at = 0;
    if (!searched) {
        const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
        if (game == nullptr)
            return 0;
        searched = true;
        const std::uintptr_t r = scan::find(game, kRenderer), s = scan::find(game, kShown);
        renderer = r != 0 ? reinterpret_cast<const std::uintptr_t*>(scan::operand(r, kRendererAt)) : nullptr;
        at = scan::operand(s, kShownAt);
        if (renderer == nullptr || at == 0 || at > 0x1000) {
            renderer = nullptr;
            log::write(L"Graphics: the game's sub-area (a house's or a shop's rooms) wasn't found (renderer %ls, sub-area %ls): the rain "
                       L"and the snow are sheltered by the zone's buildings as it has them closed",
                       r ? L"found" : L"missing", s ? L"found" : L"missing");
        }
    }
    if (renderer == nullptr || *renderer == 0)
        return 0;
    return *reinterpret_cast<const int*>(*renderer + at);
}

// Each frame: the sub-area the game shows in `model` (the zone read last, its own sub-areas; none in a Mog House, a zone of its
// own), read on a thread and handed over once read (known_as: the zone as the renderer has it); none handed at once as it changes
void update_sub(int model, bool wanted, int known_as)
{
    int sub = wanted && model != 0 && model < kRoom && model == g_subs_zone ? shown_sub_area() : 0;
    if (sub != 0 && std::find(g_subs.begin(), g_subs.end(), sub) == g_subs.end())
        sub = 0; // (not one of this zone's: the last zone's, till the game asks for another)
    if (sub != g_sub_wanted) {
        g_sub_wanted = sub;
        g_sub_job.reset(); // another sub-area's read finishes on its own, unheard
        vanacore_gfx_set_sub_area_mesh(0, nullptr, 0);
        if (sub == 0)
            return;
        auto job = std::make_shared<SubJob>();
        job->zone = known_as, job->sub = sub;
        g_sub_job = job;
        std::thread(read_sub, std::move(job)).detach();
        return;
    }
    if (!g_sub_job || !g_sub_job->done)
        return;
    const std::shared_ptr<SubJob> job = std::move(g_sub_job);
    if (!job->ok) {
        log::write(L"Graphics: zone %d's sub-area %d (a house's or a shop's rooms) wasn't read for the rain's and the snow's roofs: %hs",
                   model, job->sub, job->why.c_str());
        return;
    }
    vanacore_gfx_set_sub_area_mesh(job->zone, job->pos.data(), static_cast<unsigned>(job->pos.size() / 3));
}

} // namespace

const std::uint8_t* game_key_table2()
{
    static std::mutex lock;
    static bool tried = false, have = false;
    static std::uint8_t table[256];
    const std::lock_guard guard(lock);
    if (!tried) {
        const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
        if (game == nullptr)
            return nullptr;
        tried = true;
        wchar_t path[MAX_PATH] = L"";
        std::vector<std::uint8_t> dll;
        have = GetModuleFileNameW(game, path, MAX_PATH) != 0 && dats::read_file(path, dll) && zonemesh::key_table2(dll, table);
    }
    return have ? table : nullptr;
}

namespace {

// the zone's own meshes (update)
void update_zone(int zone, int known_as)
{
    // (the reflections turned to ray tracing in a zone already read without what they want: read it again)
    if (zone != 0 && zone == g_wanted && !g_job && !g_shaded && (vanacore_gfx_floors_wanted() & 4) != 0)
        g_wanted = -1;
    if (zone != g_wanted) {
        g_wanted = zone;
        g_job.reset(); // another zone's read finishes on its own, unheard
        hand(0, nullptr);
        if (zone != g_subs_zone) // (the same zone read again keeps them)
            g_subs.clear(), g_subs_zone = 0;
        if (zone == 0)
            return;
        auto job = std::make_shared<Job>();
        job->zone = zone;
        job->shade = (vanacore_gfx_floors_wanted() & 4) != 0;
        g_shaded = job->shade;
        g_job = job;
        std::thread(read, std::move(job)).detach();
        return;
    }
    if (!g_job || !g_job->done)
        return;
    const std::shared_ptr<Job> job = std::move(g_job);
    const zonemesh::Mesh& m = job->mesh;
    g_subs = job->subs, g_subs_zone = zone;
    if (!job->ok) {
        log::write(L"Graphics: zone %d's own meshes weren't read for the sun's shadows (file %u: %hs); they come from what the game "
                   L"draws ([graphics.effects] sun_zone_mesh)",
                   zone, model_file(zone), job->why.c_str());
        return;
    }
    log::write(L"Graphics: zone %d's own meshes for the sun's shadows: %u of its %u placements (%u collision stand-ins and %u that "
               L"move left out, %u with no mesh), %u meshes, %llu triangles, %u blended parts left out, %u cut-out textures "
               L"([graphics.effects] sun_zone_mesh)",
               zone, m.placed, m.placements, m.stand_ins, m.moving, m.unfound, m.meshes, static_cast<unsigned long long>(m.triangles),
               m.blended, static_cast<unsigned>(m.textures.size()));
    if (!m.unfound_names.empty()) {
        std::string names;
        for (const std::string& n : m.unfound_names)
            names += (names.empty() ? "" : ", ") + n;
        log::write(L"Graphics: zone %d: placements with no mesh in the model DAT, the first: %hs", zone, names.c_str());
    }
    if (!job->canopy.empty())
        log::write(L"Graphics: zone %d's canopy for the settling snow: %u by %u cells of %.2f yalms, %u under leaves", zone, job->canopy_nx,
                   job->canopy_nz, static_cast<double>(job->canopy_cell), job->canopy_cells);
    hand(known_as, job.get());
}

} // namespace

void update(int zone, bool wanted, int known_as)
{
    update_zone(wanted ? zone : 0, known_as);
    update_sub(wanted ? zone : 0, wanted, known_as);
}

void forget()
{
    g_wanted = 0, g_sub_wanted = 0;
    g_job.reset(), g_sub_job.reset();
}

} // namespace vanacore::zone_casters
