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

// A giant tree's trunk mesh and the piece of its branches placed with it. The trunk goes on from its top ring (`top`, the mesh's
// own y, counting down; radius `radius`, `sides` corners from `phase`) as its top band, from the ring `bottom` to `top`, made a
// straight piece of those sides (gfx: d3d8_tall.h): each piece kPiece tall and kNarrow times narrower at its top than its bottom,
// the next one on it exactly; a tree's own count of them, then a low point. Its branches (their own y from `twigs_lo` to
// `twigs_hi`, `twigs_at` from the trunk's middle where they grow) drawn again up it every kTwigStep, wider than the trunk says.
// Some of the trunks are built into the ground's pieces (a branch piece alone marks one, at its middle): the trunk mesh is
// drawn on from there, its first piece's bottom `lone_wide` times as wide, at `lone_start`, inside the built trunk's ragged top.
// The Sanctuary of Zi'Tah's lei_ki1_m (161 of them; read from ROM2/0/2.DAT): a trunk of 12 sides up to 82 up, of 6 from 98 to
// its open top at 119.79, radius 6.31 there (7.07 at 98.07; its corners at 30, 90, 150 degrees ...). Its branches
// _lei_eda1_m, at the same place as each trunk: two tiers of them from 31 to 108 up, their roots 5-9 from the trunk's middle.
// 62 more trunks are built into lei_stb_st2_m, lei_stb_coi2_m, lei_stb_di2_m and lei_fla2_m: their tops at 118.79-119.05, 5.4
// to 7.3 from the middle, about 6.6 at 112
struct Rule {
    const char* mesh;
    const char* twigs;
    float bottom, top, radius;
    int sides;
    float phase;
    float twigs_lo, twigs_hi, twigs_at;
    float lone_start, lone_wide;
};
constexpr Rule kRules[] = {
    {"lei_ki1_m", "_lei_eda1_m", -98.0662f, -119.791f, 6.3094f, 6, 0.5235988f, -30.7f, -108.5f, 8.5f, -112.0f, 1.16f},
};
constexpr float kPiece = 60.0f;     // yalms
constexpr float kNarrow = 0.975f;   // each piece's top over its bottom
constexpr float kPoint = 0.8f;      // the point's height over its bottom radius: a low cap, hardly seen
constexpr float kTwigStep = 55.0f;  // yalms between the branches' copies up the trunk (each 78 tall: they interleave)
constexpr float kTwigWide = 1.25f;  // their width over the trunk's there
constexpr int kMinPieces = 5, kMaxPieces = 25;

// A piece (PositionedMeshBlock, casters.cpp): its kind (2: drawn by the walk), held back to be drawn last, its high mesh (its
// name 16 characters at +8, padded with spaces), the point the renderers measure its distance from (its placement), its matrix
// (row vectors: the mesh's own space into the world; FUN_1017C8E0 multiplies it by a moving slot's) and its box's 8 corners
constexpr std::uintptr_t kChunkSize = 0x16C, kChunkType = 0x08, kChunkLast = 0x0F, kChunkHigh = 0x18, kChunkAt = 0x1C;
constexpr std::uintptr_t kChunkMatrix = 0x40, kChunkCorners = 0xF4, kMeshName = 0x08;
constexpr int kMaxCopies = kMaxPieces + 1 + static_cast<int>(kMaxPieces * kPiece / kTwigStep) + 2;

bool g_on = false;
bool g_faulted = false;
std::uintptr_t g_chunks = 0; // the slot whose trees are listed
int g_count = 0;
struct Tree {
    std::uintptr_t place = 0, trunk = 0, twigs = 0; // where it stands (its trunk or its branches'), the trunk mesh drawn, its branches (0: none)
    const Rule* rule = nullptr;
    float start = 0.0f, wide = 0.0f; // its first piece's bottom (the mesh's own y) and width
    int pieces = 0;                  // its trunk's own height, in pieces
    float turn = 0.0f;               // its branches' first copy's turn (radians), each next one turned on
    bool boxed = false; // lo/hi hold the box round all it draws (its first full draw)
    float lo[3] = {}, hi[3] = {};
};
std::vector<Tree> g_trees;
bool g_view_logged = false; // the log has said, for this zone, whether the camera's view leaves trees out
// the copies drawn, one piece of ours for each (the renderer may keep a piece's address while it draws)
alignas(16) std::uint8_t g_copy[kMaxCopies][kChunkSize];

bool named(std::uintptr_t chunk, const char* mesh_name)
{
    if (*reinterpret_cast<const std::uint8_t*>(chunk + kChunkType) != 2)
        return false;
    const auto mesh = *reinterpret_cast<const std::uintptr_t*>(chunk + kChunkHigh);
    if (mesh == 0)
        return false;
    const char* name = reinterpret_cast<const char*>(mesh + kMeshName);
    const std::size_t n = std::strlen(mesh_name);
    return std::strncmp(name, mesh_name, n) == 0 && (n == 16 || name[n] == ' ' || name[n] == '\0');
}

const float* matrix_of(std::uintptr_t chunk) { return reinterpret_cast<const float*>(chunk + kChunkMatrix); }

bool same_place(std::uintptr_t a, std::uintptr_t b)
{
    const float *A = matrix_of(a), *B = matrix_of(b);
    return std::fabs(A[12] - B[12]) < 0.05f && std::fabs(A[13] - B[13]) < 0.05f && std::fabs(A[14] - B[14]) < 0.05f;
}

// a number from the tree's place, the same each time it's drawn: its height and its branches' turn
std::uint32_t seed_of(std::uintptr_t chunk)
{
    const float* M = matrix_of(chunk);
    std::uint32_t h = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(M[12] * 4.0f))) * 73856093u ^
                      static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(M[14] * 4.0f))) * 19349663u;
    h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
    return h;
}

// 300-600 yalms on for most, 600-960 for many, 1000-1500 for a few
int pieces_of(std::uint32_t seed)
{
    const int u = static_cast<int>(seed % 100u), v = static_cast<int>((seed >> 8) % 11u);
    const int n = u < 45 ? kMinPieces + v % 6 : u < 85 ? 10 + v % 7 : 17 + v % 9;
    return std::min(n, kMaxPieces);
}

Tree tree_at(std::uintptr_t place, std::uintptr_t trunk, std::uintptr_t twigs, const Rule& r, bool lone)
{
    const std::uint32_t seed = seed_of(place);
    return {place, trunk, twigs, &r, lone ? r.lone_start : r.top, lone ? r.lone_wide : 1.0f, pieces_of(seed),
            static_cast<float>(seed >> 20) * (6.2831853f / 4096.0f)};
}

// The rule's trees in the slot: its trunks, each with the branches at its place; then the branches at no trunk's place, each a
// trunk built into the ground, drawn on from the first trunk found
void list_rule(const Rule& r, std::uintptr_t chunks, int count, unsigned& lone)
{
    std::vector<std::uintptr_t> trunks, twigs;
    for (int i = 0; i < count; ++i) {
        const std::uintptr_t chunk = chunks + static_cast<std::uintptr_t>(i) * kChunkSize;
        if (named(chunk, r.mesh))
            trunks.push_back(chunk);
        else if (r.twigs != nullptr && named(chunk, r.twigs))
            twigs.push_back(chunk);
    }
    if (trunks.empty())
        return;
    std::vector<bool> taken(twigs.size(), false);
    for (std::uintptr_t t : trunks) {
        std::uintptr_t with = 0;
        for (std::size_t i = 0; i < twigs.size() && with == 0; ++i)
            if (!taken[i] && same_place(t, twigs[i]))
                with = twigs[i], taken[i] = true;
        g_trees.push_back(tree_at(t, t, with, r, false));
    }
    for (std::size_t i = 0; i < twigs.size(); ++i)
        if (!taken[i]) {
            g_trees.push_back(tree_at(twigs[i], trunks.front(), twigs[i], r, true));
            lone++;
        }
}

void list(std::uintptr_t chunks, int count)
{
    g_chunks = chunks, g_count = count;
    g_trees.clear();
    g_view_logged = false;
    vanacore_gfx_tall_forget();
    unsigned lone = 0;
    for (const Rule& r : kRules)
        list_rule(r, chunks, count, lone);
    if (!g_trees.empty())
        log::write(L"Graphics: %u of the zone's giant trees drawn taller, their trunks going on up (%u of them built into the "
                   L"ground's pieces; trees.extend)",
                   static_cast<unsigned>(g_trees.size()), lone);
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

float det3(const float* m)
{
    return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
}

// A copy's place in the mesh's own space: p -> p * A + (0, dy, 0), A turned `turn` round its y, `wide` times as wide and
// `tall` times as tall; its corners' y kept from `lo` to `hi` (the band; lo > hi: all of them)
struct Place {
    float wide, tall, dy, turn, lo, hi;
};

// The piece `chunk` (its mesh, its box) put where `place` stands through the copy's place there, its distance point that place,
// its box's corners round what is drawn of it. A trunk drawn at a mirrored place is mirrored back (it's round: no one sees),
// as the game draws it by its own matrix's way round. False if a matrix can't be undone
bool make_copy(std::uint8_t* copy, std::uintptr_t chunk, std::uintptr_t place, const Place& p)
{
    std::memcpy(copy, reinterpret_cast<const void*>(chunk), kChunkSize);
    const float* M = matrix_of(chunk); // rows: x, y, z axes, then the placement
    const float* F = matrix_of(place);
    float inv[9];
    if (!invert3(M, inv))
        return false;
    const float c = std::cos(p.turn), s = std::sin(p.turn);
    const float flip = (det3(M) < 0.0f) != (det3(F) < 0.0f) ? -1.0f : 1.0f;
    const float A[3][3] = {{flip * p.wide * c, 0.0f, -flip * p.wide * s}, {0.0f, p.tall, 0.0f}, {p.wide * s, 0.0f, p.wide * c}};
    // (the copy's fields read and written through memcpy: it's bytes)
    float N[16], at[3], now[24];
    std::memcpy(N, copy + kChunkMatrix, sizeof N);
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            N[i * 4 + k] = A[i][0] * F[0 + k] + A[i][1] * F[4 + k] + A[i][2] * F[8 + k];
    for (int k = 0; k < 3; ++k)
        N[12 + k] = F[12 + k] + p.dy * F[4 + k], at[k] = F[12 + k];
    std::memcpy(copy + kChunkMatrix, N, sizeof N);
    std::memcpy(copy + kChunkAt, at, sizeof at);
    // the corners: each back into the mesh's space, its y kept to the band, then out through the copy's matrix
    const auto* was = reinterpret_cast<const float*>(chunk + kChunkCorners);
    for (int n = 0; n < 8; ++n) {
        const float w[3] = {was[n * 3] - M[12], was[n * 3 + 1] - M[13], was[n * 3 + 2] - M[14]};
        float q[3];
        for (int k = 0; k < 3; ++k)
            q[k] = w[0] * inv[k] + w[1] * inv[3 + k] + w[2] * inv[6 + k];
        if (p.lo <= p.hi)
            q[1] = std::clamp(q[1], p.lo, p.hi);
        for (int k = 0; k < 3; ++k)
            now[n * 3 + k] = q[0] * N[k] + q[1] * N[4 + k] + q[2] * N[8 + k] + N[12 + k];
    }
    std::memcpy(copy + kChunkCorners, now, sizeof now);
    copy[kChunkLast] = 0; // drawn now, not held back
    return true;
}

// The camera the giant trees are drawn through, to leave out what it can't see (Zi'Tah, 2026-12-06: its 223 trees, each up to
// 55 pieces, were all drawn whatever the camera looked at; trees.extend cost 15 ms a frame there at 10x). Its view and projection as the scene tracked them
// (vanacore_gfx_camera), taken only when their eye is the renderer's (the pass that draws through the camera), with a margin
// round the screen for a frame's turn of the camera. Off: everything drawn
struct View {
    bool on = false;
    float vp[16] = {};
};
constexpr float kSlack = 1.25f;    // the screen's edges pushed out by this, in its own half-widths
constexpr float kSameEye = 2.0f;   // yalms: the tracked camera's eye and the renderer's the same one
constexpr std::uintptr_t kCameraEye = 0x390F0;

View view_of(std::uintptr_t renderer)
{
    View v;
    float V[16], P[16];
    std::uint32_t viewport[6];
    if (!vanacore_gfx_camera(V, P, viewport))
        return v;
    // the eye of a row-vector view (p * R + t = 0): -t R^T
    const auto* eye = reinterpret_cast<const float*>(renderer + kCameraEye);
    float d2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float e = -(V[12] * V[k * 4] + V[13] * V[k * 4 + 1] + V[14] * V[k * 4 + 2]);
        d2 += (e - eye[k]) * (e - eye[k]);
    }
    if (d2 > kSameEye * kSameEye)
        return v;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            v.vp[i * 4 + j] = V[i * 4] * P[j] + V[i * 4 + 1] * P[4 + j] + V[i * 4 + 2] * P[8 + j] + V[i * 4 + 3] * P[12 + j];
    v.on = true;
    return v;
}

// a box's 8 corners all past one side of the view (left, right, below, above, behind): the clip space's planes, linear in it
bool outside(const View& v, const float* corners)
{
    if (!v.on)
        return false;
    int out[5] = {};
    for (int c = 0; c < 8; ++c) {
        float q[4];
        for (int k = 0; k < 4; ++k)
            q[k] = corners[c * 3] * v.vp[k] + corners[c * 3 + 1] * v.vp[4 + k] + corners[c * 3 + 2] * v.vp[8 + k] + v.vp[12 + k];
        out[0] += q[0] < -kSlack * q[3], out[1] += q[0] > kSlack * q[3];
        out[2] += q[1] < -kSlack * q[3], out[3] += q[1] > kSlack * q[3];
        out[4] += q[2] < 0.0f;
    }
    return std::find(out, out + 5, 8) != out + 5;
}

// the box lo..hi's 8 corners
void corners_of(const float* lo, const float* hi, float out[24])
{
    for (int c = 0; c < 8; ++c)
        for (int k = 0; k < 3; ++k)
            out[c * 3 + k] = (c >> k) & 1 ? hi[k] : lo[k];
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

struct Drawer {
    std::uintptr_t renderer = 0, lights = 0;
    RenderChunk render = nullptr;
    const View* view = nullptr;
    int used = 0;
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; // round every copy made
    void draw(std::uintptr_t chunk, std::uintptr_t place, const Place& p)
    {
        if (g_faulted || used >= kMaxCopies)
            return;
        std::uint8_t* copy = g_copy[used];
        if (!make_copy(copy, chunk, place, p))
            return;
        float corners[24];
        std::memcpy(corners, copy + kChunkCorners, sizeof corners);
        for (int c = 0; c < 8; ++c)
            for (int k = 0; k < 3; ++k)
                lo[k] = std::min(lo[k], corners[c * 3 + k]), hi[k] = std::max(hi[k], corners[c * 3 + k]);
        if (outside(*view, corners))
            return; // (its copy free for the next)
        ++used;
        g_faulted = !render_copy(render, renderer, lights, copy);
    }
};

// its branches up the trunk, from `from` to `to` yalms over the trunk's top: each copy's lowest kTwigStep over the last's,
// wider than the trunk is there, turned on each time
void draw_twigs(const Tree& t, Drawer& d, float from, float to)
{
    const Rule& r = *t.rule;
    const float up = r.top < r.bottom ? -1.0f : 1.0f, span = std::fabs(r.twigs_hi - r.twigs_lo);
    vanacore_gfx_tall(2, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f);
    float turn = t.turn;
    for (; from + span <= to; from += kTwigStep) {
        const float mid = from + span * 0.5f;
        const float g = kTwigWide * t.wide * std::pow(kNarrow, mid / kPiece) * r.radius / r.twigs_at;
        d.draw(t.twigs, t.place, {g, 1.0f, r.top + up * from - r.twigs_lo, turn, 1.0f, 0.0f});
        turn += 2.3999632f; // the golden angle: no two copies turned alike
    }
}

// The trunk on up from its top: the tree's pieces, each on the last, then its low point; and its branches up it. The mesh's
// own up is its y going down (r.top < r.bottom)
void draw_tree(const Tree& t, Drawer& d)
{
    const Rule& r = *t.rule;
    const float up = r.top < r.bottom ? -1.0f : 1.0f, band = std::fabs(r.bottom - r.top), lo = std::min(r.bottom, r.top);
    const float hi = std::max(r.bottom, r.top);
    float wide = t.wide, base = t.start; // the next piece's width (over the band's top ring) and where its bottom goes
    const float tall = kPiece / band;
    vanacore_gfx_tall(1, r.bottom, r.top, r.radius, r.radius * kNarrow, r.sides, r.phase);
    for (int k = 0; k < t.pieces; ++k) {
        d.draw(t.trunk, t.place, {wide, tall, base - r.bottom * tall, 0.0f, lo, hi});
        base += up * kPiece, wide *= kNarrow;
    }
    const float point = kPoint * r.radius * wide / band;
    vanacore_gfx_tall(1, r.bottom, r.top, r.radius, 0.0f, r.sides, r.phase);
    d.draw(t.trunk, t.place, {wide, point, base - r.bottom * point, 0.0f, lo, hi});
    if (t.twigs != 0)
        draw_twigs(t, d, std::fabs(r.top - r.twigs_hi) * 0.5f + 4.0f, std::fabs(base - r.top));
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
    const View view = view_of(renderer);
    int drawn = 0, copies = 0;
    for (Tree& t : g_trees) {
        if (g_faulted)
            break;
        if (t.boxed) {
            float corners[24];
            corners_of(t.lo, t.hi, corners);
            if (outside(view, corners))
                continue; // the whole tree out of view
        }
        Drawer d{renderer, lights, render, &view};
        draw_tree(t, d);
        ++drawn, copies += d.used;
        if (!t.boxed && !g_faulted) {
            std::copy(d.lo, d.lo + 3, t.lo), std::copy(d.hi, d.hi + 3, t.hi);
            t.boxed = true;
        }
    }
    vanacore_gfx_tall(0, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f);
    if (!g_view_logged && std::all_of(g_trees.begin(), g_trees.end(), [](const Tree& t) { return t.boxed; })) {
        g_view_logged = true; // (once every tree has been drawn once and its box is known)
        log::write(view.on ? L"Graphics: giant trees: %d of %u in the camera's view, %d pieces drawn (trees.extend)"
                           : L"Graphics: giant trees: all %d of %u drawn, %d pieces; no camera view to leave out those it can't "
                             L"see (trees.extend)",
                   drawn, static_cast<unsigned>(g_trees.size()), copies);
    }
    if (g_faulted)
        log::write(L"Graphics: the game's renderer faulted drawing a giant tree taller; that's off until VanaCore starts again "
                   L"(trees.extend)");
}

} // namespace vanacore::tall_trees
