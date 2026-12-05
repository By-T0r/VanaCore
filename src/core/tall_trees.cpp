#include "tall_trees.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "log.hpp"

namespace vanacore::tall_trees {
namespace {

// A giant tree's mesh and the band of its trunk drawn again over it (the mesh's own y, counting down): from `bottom` (a ring of
// the trunk) to `top` (its cut-off end), the trunk `taper` times narrower at the top than at the bottom. Copy k is the band
// taper^k the size, its bottom on the copy below's top: a cone of `tiers` copies, each ring as wide as the one under it.
// The Sanctuary of Zi'Tah's lei_ki1_m (161 of them; read from ROM2/0/2.DAT): a six-sided trunk ringed every 16 yalms, 8.85
// across at 66 up and 6.31 at its open top, 120 up; its roots and the parts round them (blended and not) are all below 26.
struct Rule {
    const char* mesh;
    float bottom, top, taper;
    int tiers;
};
constexpr Rule kRules[] = {
    {"lei_ki1_m", -66.0f, -120.0f, 0.713f, 6},
};
constexpr float kBandSlack = 0.5f; // the band's triangles are those whose corners are all within it, this much either way

// A piece (PositionedMeshBlock, casters.cpp): its kind (2: drawn by the walk), held back to be drawn last, its high mesh (its
// name 16 characters at +8, padded with spaces), the point the renderers measure its distance from (its placement), its matrix
// (row vectors: the mesh's own space into the world; FUN_1017C8E0 multiplies it by a moving slot's) and its box's 8 corners
constexpr std::uintptr_t kChunkSize = 0x16C, kChunkType = 0x08, kChunkLast = 0x0F, kChunkHigh = 0x18, kChunkAt = 0x1C;
constexpr std::uintptr_t kChunkMatrix = 0x40, kChunkCorners = 0xF4, kMeshName = 0x08;
constexpr int kMaxTiers = 8;

bool g_on = true;
bool g_faulted = false;
std::uintptr_t g_chunks = 0; // the slot whose trees are listed
int g_count = 0;
struct Tree {
    std::uintptr_t chunk;
    const Rule* rule;
};
std::vector<Tree> g_trees;
// the copies drawn, one piece of ours for each tier (the renderer may keep a piece's address while it draws)
alignas(16) std::uint8_t g_copy[kMaxTiers][kChunkSize];

const Rule* rule_of(std::uintptr_t chunk)
{
    if (*reinterpret_cast<const std::uint8_t*>(chunk + kChunkType) != 2)
        return nullptr;
    const auto mesh = *reinterpret_cast<const std::uintptr_t*>(chunk + kChunkHigh);
    if (mesh == 0)
        return nullptr;
    const char* name = reinterpret_cast<const char*>(mesh + kMeshName);
    for (const Rule& r : kRules) {
        const std::size_t n = std::strlen(r.mesh);
        if (std::strncmp(name, r.mesh, n) == 0 && (n == 16 || name[n] == ' ' || name[n] == '\0'))
            return &r;
    }
    return nullptr;
}

void list(std::uintptr_t chunks, int count)
{
    g_chunks = chunks, g_count = count;
    g_trees.clear();
    vanacore_gfx_tall_forget();
    for (int i = 0; i < count; ++i) {
        const std::uintptr_t chunk = chunks + static_cast<std::uintptr_t>(i) * kChunkSize;
        if (const Rule* r = rule_of(chunk))
            g_trees.push_back({chunk, r});
    }
    if (!g_trees.empty())
        log::write(L"Graphics: %u of the zone's giant trees drawn taller, their trunks going on up (trees.extend)",
                   static_cast<unsigned>(g_trees.size()));
}

// the inverse of the matrix's 3x3 (row vectors); false if it has none
bool invert3(const float* m, float out[9])
{
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (std::fabs(det) < 1e-12f)
        return false;
    const float k = 1.0f / det;
    out[0] = (e * i - f * h) * k, out[1] = (c * h - b * i) * k, out[2] = (b * f - c * e) * k;
    out[3] = (f * g - d * i) * k, out[4] = (a * i - c * g) * k, out[5] = (c * d - a * f) * k;
    out[6] = (d * h - e * g) * k, out[7] = (b * g - a * h) * k, out[8] = (a * e - b * d) * k;
    return true;
}

// Copy `tier` (1 on) of the tree: the piece with its matrix through the copy's place in the mesh's own space (size s, its band's
// bottom at `base`), its distance point at the band's middle and its corners round the band. False if the matrix can't be undone
bool make_copy(std::uint8_t* copy, std::uintptr_t chunk, const Rule& r, float s, float base)
{
    std::memcpy(copy, reinterpret_cast<const void*>(chunk), kChunkSize);
    const auto* M = reinterpret_cast<const float*>(chunk + kChunkMatrix); // rows: x, y, z axes, then the placement
    float inv[9];
    if (!invert3(M, inv))
        return false;
    auto* N = reinterpret_cast<float*>(copy + kChunkMatrix);
    const float ty = base - r.bottom * s; // the mesh's y goes to y * s + ty
    for (int k = 0; k < 3; ++k) {
        N[0 + k] = M[0 + k] * s, N[4 + k] = M[4 + k] * s, N[8 + k] = M[8 + k] * s;
        N[12 + k] = M[12 + k] + ty * M[4 + k];
    }
    const float mid = base + 0.5f * (r.top - r.bottom) * s;
    auto* at = reinterpret_cast<float*>(copy + kChunkAt);
    for (int k = 0; k < 3; ++k)
        at[k] = M[12 + k] + mid * M[4 + k];
    // the corners: each back into the mesh's space, its y kept to the band, then out through the copy's matrix
    const auto* was = reinterpret_cast<const float*>(chunk + kChunkCorners);
    auto* now = reinterpret_cast<float*>(copy + kChunkCorners);
    const float lo = std::min(r.bottom, r.top), hi = std::max(r.bottom, r.top);
    for (int c = 0; c < 8; ++c) {
        const float w[3] = {was[c * 3] - M[12], was[c * 3 + 1] - M[13], was[c * 3 + 2] - M[14]};
        float p[3];
        for (int k = 0; k < 3; ++k)
            p[k] = w[0] * inv[k] + w[1] * inv[3 + k] + w[2] * inv[6 + k];
        p[1] = std::clamp(p[1], lo, hi);
        for (int k = 0; k < 3; ++k)
            now[c * 3 + k] = p[0] * N[k] + p[1] * N[4 + k] + p[2] * N[8 + k] + N[12 + k];
    }
    copy[kChunkLast] = 0; // drawn now, not held back
    return true;
}

bool render_copy(RenderChunk render, std::uintptr_t renderer, std::uintptr_t lights, std::uint8_t* copy)
{
    __try {
        render(renderer, nullptr, lights, reinterpret_cast<std::uintptr_t>(copy), 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void draw_tree(const Tree& t, std::uintptr_t renderer, std::uintptr_t lights, RenderChunk render)
{
    const Rule& r = *t.rule;
    float s = 1.0f, base = r.top;
    for (int k = 1; k <= std::min(r.tiers, kMaxTiers) && !g_faulted; ++k) {
        s *= r.taper;
        std::uint8_t* copy = g_copy[k - 1];
        if (!make_copy(copy, t.chunk, r, s, base))
            return;
        g_faulted = !render_copy(render, renderer, lights, copy);
        base += (r.top - r.bottom) * s;
    }
}

} // namespace

void set_on(bool on)
{
    if (on != g_on)
        log::write(on ? L"Graphics: giant trees drawn taller (trees.extend)" : L"Graphics: giant trees as the zone has them (trees.extend)");
    g_on = on;
}

bool wanted() { return g_on && !g_faulted; }

void slot_drawn(std::uintptr_t renderer, std::uintptr_t lights, std::uintptr_t chunks, int count, RenderChunk render)
{
    if (!wanted() || render == nullptr || chunks == 0 || count <= 0)
        return;
    if (chunks != g_chunks || count != g_count)
        list(chunks, count);
    if (g_trees.empty())
        return;
    for (const Tree& t : g_trees) {
        if (g_faulted)
            break;
        vanacore_gfx_tall(1, std::min(t.rule->bottom, t.rule->top) - kBandSlack, std::max(t.rule->bottom, t.rule->top) + kBandSlack);
        draw_tree(t, renderer, lights, render);
    }
    vanacore_gfx_tall(0, 0.0f, 0.0f);
    if (g_faulted)
        log::write(L"Graphics: the game's renderer faulted drawing a giant tree taller; that's off until VanaCore starts again "
                   L"(trees.extend)");
}

} // namespace vanacore::tall_trees
