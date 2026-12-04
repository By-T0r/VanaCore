#include "birds_assets.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "dat_textures.hpp"
#include "dats.hpp"
#include "gametext.hpp"
#include "json.hpp"
#include "log.hpp"
#include "pivot.hpp"

namespace vanacore::birds_assets {
namespace {

constexpr unsigned kPoses = 5;     // birds.h BIRDS_POSES
constexpr unsigned kKeys = 32;     // birds.h BIRDS_CURVE_KEYS
constexpr unsigned kMostPos = 1024; // birds.c B_MOST_POS
constexpr unsigned kMostVerts = 3072;

bool g_done = false; // read (or found not to read): not again until reload()

struct Recipe {
    std::string id, name, dat, mesh;
    std::vector<std::string> poses;
    float beat = 0.5f, scale = 1.0f, color_scale = 2.0f;
};

// The bird as read: what vanacore_gfx_birds_model is handed.
struct Bird {
    unsigned nposes = 0, npos = 0, nverts = 0;
    std::vector<float> pos, uv;
    std::vector<unsigned short> index;
    std::vector<unsigned> argb, tex;
    unsigned tex_w = 0, tex_h = 0;
    float curve[kPoses * kKeys * 2] = {};
    unsigned ncurve[kPoses] = {};
};

using gametext::wide_of;

std::uint16_t u16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }
std::uint32_t u32(const std::uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24; }
float f32(const std::uint8_t* p)
{
    float f;
    std::memcpy(&f, p, 4);
    return f;
}

// A section's data (after its 16-byte header) and its size: the first named `name` of `type`. Sections follow each other, each
// header's second word its type (low 7 bits) and its size in 16-byte units (the next 19).
bool section(const std::vector<std::uint8_t>& dat, const std::string& name, unsigned type, std::size_t& at, std::size_t& size)
{
    for (std::size_t o = 0; o + 16 <= dat.size();) {
        const std::uint32_t v = u32(&dat[o + 4]);
        const std::size_t n = static_cast<std::size_t>((v >> 7) & 0x7FFFF) * 16;
        if (n < 16 || o + n > dat.size())
            return false;
        if ((v & 0x7F) == type && name.size() == 4 && std::memcmp(&dat[o], name.data(), 4) == 0) {
            at = o + 16, size = n - 16;
            return true;
        }
        o += n;
    }
    return false;
}

// A weighted mesh (0x25), as the game's particles draw one: a word 1, its config (the low 4 bits its poses), the high byte of two
// offsets, its positions' and normals' counts, where its corners' indices are, its triangles, where their colours and texture
// coordinates are, and its texture's name; then each pose's positions (3 floats) and normals (packed, a word each).
bool read_mesh(const std::uint8_t* d, std::size_t size, Bird& b, std::string& texture, float color_scale, std::string& why)
{
    if (size < 0x20 || u16(d) != 1) {
        why = "isn't a weighted mesh";
        return false;
    }
    const unsigned poses = d[2] & 0x0F, ext = d[3] * 0x10000u, npos = u16(d + 4), nnrm = u16(d + 6);
    const std::size_t idx = u16(d + 8) + ext, colors = u16(d + 12), uvs = u16(d + 14) + ext;
    const unsigned nverts = u16(d + 10) * 3u;
    texture.assign(reinterpret_cast<const char*>(d + 16), 16);
    const std::size_t pose_bytes = static_cast<std::size_t>(npos) * 12 + static_cast<std::size_t>(nnrm) * 4;
    if (poses < 1 || poses > kPoses || npos < 3 || npos > kMostPos || nverts < 3 || nverts > kMostVerts ||
        0x20 + pose_bytes * poses > size || colors + nverts * 4u > size || uvs + nverts * 8u > size || idx + nverts * 2u > size) {
        why = "has a weighted mesh VanaCore can't read";
        return false;
    }
    b.nposes = poses, b.npos = npos, b.nverts = nverts;
    for (unsigned p = 0; p < poses; ++p)
        for (unsigned i = 0; i < npos * 3u; ++i)
            b.pos.push_back(f32(d + 0x20 + pose_bytes * p + i * 4u));
    for (unsigned i = 0; i < nverts; ++i) {
        // B, G, R, A, times the zone's 2 (color_scale), where 0x80 is full (as the game's): 255 here
        const std::uint8_t* c = d + colors + i * 4u;
        const auto scaled = [&](std::uint8_t x) { return static_cast<unsigned>(std::min(255.0f, x * color_scale * (255.0f / 128.0f) + 0.5f)); };
        b.argb.push_back(scaled(c[3]) << 24 | scaled(c[2]) << 16 | scaled(c[1]) << 8 | scaled(c[0]));
        b.uv.push_back(f32(d + uvs + i * 8u)), b.uv.push_back(f32(d + uvs + i * 8u + 4));
        const std::uint16_t k = u16(d + idx + i * 2u);
        if (k >= npos) {
            why = "has a weighted mesh whose corners name positions it hasn't";
            return false;
        }
        b.index.push_back(k);
    }
    return true;
}

// A keyframe curve (0x19): pairs of time and value, up to the one at time 1.
bool read_curve(const std::vector<std::uint8_t>& dat, const std::string& name, unsigned pose, Bird& b)
{
    std::size_t at = 0, size = 0;
    if (!section(dat, name, 0x19, at, size))
        return false;
    unsigned n = 0;
    for (std::size_t o = 0; o + 8 <= size && n < kKeys; o += 8) {
        const float t = f32(&dat[at + o]), v = f32(&dat[at + o + 4]);
        b.curve[(pose * kKeys + n) * 2] = t, b.curve[(pose * kKeys + n) * 2 + 1] = v;
        ++n;
        if (t >= 1.0f)
            break;
    }
    b.ncurve[pose] = n;
    return n > 0;
}

bool read_bird(const Recipe& r, const std::wstring& ffxi, Bird& b, std::string& why)
{
    std::wstring rel = wide_of(r.dat);
    std::replace(rel.begin(), rel.end(), L'/', L'\\');
    std::vector<std::uint8_t> dat;
    if (!dats::read_file(pivot::resolve(ffxi + rel), dat) || dat.empty()) {
        why = "isn't in the game's files";
        return false;
    }
    std::size_t at = 0, size = 0;
    std::string texture;
    if (!section(dat, r.mesh, 0x25, at, size)) {
        why = "has no weighted mesh \"" + r.mesh + "\"";
        return false;
    }
    if (!read_mesh(&dat[at], size, b, texture, r.color_scale, why))
        return false;
    for (unsigned p = 0; p < b.nposes && p < r.poses.size(); ++p)
        if (!read_curve(dat, r.poses[p], p, b)) {
            why = "has no curve \"" + r.poses[p] + "\"";
            return false;
        }
    dat_textures::Header h;
    std::vector<std::uint32_t> px;
    if (!dat_textures::find(dat, dat_textures::trimmed(texture), h) || !dat_textures::decode(dat, h, px)) {
        why = "has no texture \"" + dat_textures::trimmed(texture) + "\" VanaCore can read";
        return false;
    }
    // the texture's alpha has 0x80 for opaque, as the game's own textures do: 255 here (its colours are whole already)
    for (std::uint32_t c : px)
        b.tex.push_back((std::min(255u, ((c >> 24) * 255u + 64u) / 128u) << 24) | (c & 0xFFFFFFu));
    b.tex_w = h.width, b.tex_h = h.height;
    return true;
}

std::vector<Recipe> recipes(const std::wstring& folder)
{
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW found;
    HANDLE h = FindFirstFileW((folder + L"*.json").c_str(), &found);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                names.push_back(found.cFileName);
        } while (FindNextFileW(h, &found));
        FindClose(h);
    }
    std::sort(names.begin(), names.end());
    std::vector<Recipe> out;
    for (const std::wstring& file : names) {
        std::ifstream f(folder + file, std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        std::string error;
        json::Value v;
        if (!f || !json::parse(ss.str(), v, error) || !v.is_object()) {
            log::write(L"Graphics: birds: %ls%ls isn't a bird's recipe (%hs)", folder.c_str(), file.c_str(), error.c_str());
            continue;
        }
        Recipe r;
        r.id = gametext::utf8_of(std::wstring_view(file).substr(0, file.size() - 5));
        r.name = v.get_string("name", r.id), r.dat = v.get_string("dat"), r.mesh = v.get_string("mesh");
        if (const json::Value* poses = v.find("poses"); poses != nullptr && poses->is_array())
            for (const json::Value& p : poses->array)
                if (p.is_string())
                    r.poses.push_back(p.string);
        r.beat = static_cast<float>(std::clamp(v.get_number("beat", 0.5), 0.1, 5.0));
        r.scale = static_cast<float>(std::clamp(v.get_number("scale", 1.0), 0.1, 10.0));
        r.color_scale = static_cast<float>(std::clamp(v.get_number("color_scale", 2.0), 0.25, 4.0));
        out.push_back(std::move(r));
    }
    return out;
}

} // namespace

void apply(bool enabled, const std::wstring& dir)
{
    if (!enabled || g_done)
        return;
    const std::wstring ffxi = dats::ffxi_folder();
    if (ffxi.empty())
        return; // the game isn't loaded yet: the next apply
    g_done = true;
    for (const Recipe& r : recipes(dir + L"\\addons\\vanacore\\vana\\birds\\")) {
        Bird b;
        std::string why;
        if (r.dat.empty() || r.mesh.size() != 4 || !read_bird(r, ffxi, b, why)) {
            log::write(L"Graphics: birds: %ls (%hs %hs) %hs; left out", wide_of(r.id).c_str(), r.dat.c_str(), r.mesh.c_str(),
                       why.empty() ? "names no DAT or mesh" : why.c_str());
            continue;
        }
        VanaBirdsModel m{};
        m.nposes = b.nposes, m.npos = b.npos, m.nverts = b.nverts;
        m.pos = b.pos.data(), m.index = b.index.data(), m.uv = b.uv.data(), m.argb = b.argb.data();
        m.tex = b.tex.data(), m.tex_w = b.tex_w, m.tex_h = b.tex_h;
        m.curve = b.curve, m.ncurve = b.ncurve;
        m.scale = r.scale, m.beat = r.beat;
        vanacore_gfx_birds_model(&m);
        log::write(L"Graphics: birds: the bird is %ls, %ls's %hs (%u poses, %u triangles, texture %ux%u)", wide_of(r.name).c_str(),
                   wide_of(r.dat).c_str(), r.mesh.c_str(), b.nposes, b.nverts / 3, b.tex_w, b.tex_h);
        return;
    }
    log::write(L"Graphics: birds: no bird could be read from the game's files (addons\\vanacore\\vana\\birds): none fly");
    vanacore_gfx_birds_model(nullptr);
}

void reload()
{
    g_done = false;
}

} // namespace vanacore::birds_assets
