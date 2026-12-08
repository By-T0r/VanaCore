/* The settling snow in the effects' composite ([graphics] weather.snow.settle, d3d8_snowfall.h, gfx_scene_snow): a coat of
 * snow laid over the scene's colour where the world and the characters face up and are open to the sky, before the composite
 * lays the occlusion, the sun's shadows and the fog, so the snow is shaded and fogged as the surface it lies on. gfx_d3d12.c
 * includes this for FX_HLSL; it is no file of its own. Direct3D 11 takes the HLSL too and has none (u.snow 0, gfx_d3d11.c).
 *
 *   - the facing, two ways: the slope from the depth (snow_face: the triangle's own), and the scene's smooth normal (smooth_at:
 *     the model's, as the game lights it), else a normal-mapped draw's (normal_det). The world's snow lies by the smooth one,
 *     which is even across a rock's facets, and no more than the slope allows: a spire's sides, a rock's foot and a far model's
 *     few triangles have vertex normals that lean to the sky, and wore snow up their sides ("we need some slope detection").
 *     With the smooth normals drawn and neither at the pixel, no snow: VanaCore's water, its grass, a zone shader with no
 *     normal - the depth's own facing would lay it on a lake. With none drawn at all (the sun's shading off), the depth's;
 *   - where: the pixel's place in the world (u.snowx, y, z: the view's inverse, a row each) read against the rain's shelter map
 *     (snow_open, as gfx_hlsl_rain.h's `open`: nine cells, a tent each): none under a roof, a bridge or in a cave, and
 *     less under a tree's leaves (the map's canopy: d3d8_canopy.h);
 *   - how much: u.snow.x on the world, and on a character (the stencil's mask, input 10) its own (snow_on: u.snowe, the
 *     characters followed, what they shed as they moved off them), each 0 to 1 as it builds. The world's settles first where it
 *     lies flattest, the line it has reached broken up by a gradient noise laid in the world and taken across a wide band, so
 *     it comes as a dusting that thickens and climbs the slopes (a value noise cut at a narrow threshold came as square
 *     patches: "super pixelated"); a character's is its facing alone (a pattern laid in the world would slide over them);
 *   - the lip (snow_lip): under an edge whose top has snow, a little of it hangs over - the wall's own top edge is found
 *     (the wall followed up its face until what shows is behind it), and the wall just under it wears the top's snow too,
 *     as far down as a noise along the edge says: the same from every camera, the top seen or not. It thickens the snow
 *     on a rail or a branch the same way;
 *   - its colour: no albedo is known, so the light is taken two ways and the brighter kept - the scene's ambient and sun on a
 *     surface turned half toward the sky, and the pixel's own brightness lifted (a lamp's pool at night lights the snow in it).
 *     Never darker than what it covers (max): what the game blended over the surface since - a spell, a falling flake - shows
 *     through where it is brighter than the snow. The world's keeps a share of what it lies on, so ground that is snow already
 *     shows its own texture and the prints pressed into it;
 *   - on Stone Relief's paving (snow_relief, weather.snow.relief): it lies on the stones and thins out down the joints, by the
 *     relief's own depth as the reflections read it, further down in some stretches than others (a noise in the world);
 *   - VanaCore's grass (u.snowq.w: input 8 is the depth before it, and a pixel whose depth differs is a tuft's): a blade has
 *     no facing to go by, so it wears what a level top holds at its own place in the world - the same pattern and shelter
 *     as the ground it stands in, white in the snow and green on a bare patch or under a roof - nine tenths at most, so a
 *     blade still tells from the snow round it. The tufts stand lower too as it builds (grass_vs.h);
 *   - what the composite does with it (snowk, how much of the pixel is snow): the occlusion leaves it (dark blotches round a
 *     character's feet on white), and the player's light, a gain made for dark ground, is held back on it (snow_pl);
 *   - no reflection where it lies (SNOW_REFL_HLSL, in the reflections' layer): the floor under it is not seen. */
#pragma once

/* weather.snow.relief while the world's snow lies (gfx_scene_snow, gfx_d3d12_floors.h), 0 none: the paving's draw in the detail
 * target then has the parallax, as for pom_refl, so the coat can read how deep in the stones a pixel is (snow_relief) */
static float g_snow_relief;

#include "gfx_d3d12_snowprints_hlsl.h" /* the prints characters leave in it (SNOWP_*: spliced into the parts below) */

#define SNOW_U_HLSL \
    "  float4 snow;   // the settling snow (fx_comp): how far it has built on the world (0 none to 1), on the characters; z 1 over\n" \
    "                 // the shelter map's width (world units; 0 no map), w its heap slot + 1\n" \
    "  float4 snowx;  // ... the world's x at a view-space position: the view's inverse's row, w the camera's\n" \
    "  float4 snowy;  // ... the world's y (down)\n" \
    "  float4 snowz;  // ... the world's z\n" \
    "  float4 snowc;  // ... the scene's ambient light; w the shelter map's reference height\n" \
    "  float4 snowm;  // ... the shelter map's corner in the world (x, z); z what the night leaves of the sun's or moon's light, w weather.snow.relief\n" \
    "  float4 snowe[16]; // ... the characters nearest the camera, each its own snow: x, z, how far it has built, its body's radius\n" \
    SNOWP_U_HLSL \
    "  float4 snowb;  // ... x weather.snow.brightness, y weather.snow.relief.scale\n"

/* the shelter map's texel (d3d8_rain.h g_cover: the roof's height in red and green), by its heap slot + 1 in u.snow.w. Among
 * the helpers Direct3D 11 swaps for its own (gfx_d3d11.c fx_source's BIND: open sky). Behind a real branch (SLOT_READS_HLSL) */
#define SNOW_SLOT_HLSL \
    "float4 snow_map(int2 c) {\n" \
    "  [branch] if (u.snow.w > 0.5) return tx2[(uint)u.snow.w - 1].Load(int3(c, 0));\n" \
    "  return float4(1.0, 1.0, 1.0, 1.0);\n" \
    "}\n" \
    "#define SNOW_MAP(c) snow_map(c)\n" \
    SNOWP_SLOT_HLSL

/* what fx_comp calls, declared ahead of it: the functions themselves are in FX_HLSL's last part (SNOW_FUNCS_HLSL), the part
 * the composite is in having no room for them (a literal holds 65535 bytes) */
#define SNOW_PROTO_HLSL \
    "float4 snow_coat(float3 c, float2 fpx, float z);\n" \
    "float snow_pl(float3 c, float3 pl, float k);\n" \
    "float snow_lies(uint dk, float2 fpx, float3 P, out float3 N, out float lump);\n" \
    SNOWP_PROTO_HLSL

/* fx_ssr (the reflections' layer), once the pixel is known for a floor that reflects and before its ray: snow reflects
 * nothing, so where the coat lies whole no ray is sent - nor the effects' (mfx_half sends its own by this layer's weight) nor
 * the sun's glint - and where it is thin the floor reflects by what shows through it. The same answer as the composite's
 * coat, asked at the layer's pixel (its depth is input 0 here). A plaza under snow was 9 ms of reflections nobody saw
 * (Lower Jeuno, 2026-12-04: 35 fps, 53 with the reflections off) */
#define SNOW_REFL_HLSL \
    "  if (!chr && u.snow.x > 0.001) {\n" \
    "    float3 sn_; float sl_; float sk = snow_lies(0, px, P, sn_, sl_);\n" \
    "    if (sk >= 0.97) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "    flat_ *= 1.0 - saturate(sk);\n" \
    "  }\n"

#define SNOW_FUNCS_HLSL \
    "float snow_hash(float2 p) { float3 q = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }\n" \
    /* a gradient noise, 0 to 1 about 0.5: no lattice shows in it as it does in a value noise cut at a threshold (square patches) */ \
    "float snow_noise(float2 p) { float2 i = floor(p), f = p - i; float2 w = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);\n" \
    "  float4 h = float4(snow_hash(i), snow_hash(i + float2(1.0, 0.0)), snow_hash(i + float2(0.0, 1.0)), snow_hash(i + float2(1.0, 1.0))) * 6.2831853;\n" \
    "  float4 cs = cos(h), sn = sin(h);\n" \
    "  float a = cs.x * f.x + sn.x * f.y, b = cs.y * (f.x - 1.0) + sn.y * f.y, c = cs.z * f.x + sn.z * (f.y - 1.0), d = cs.w * (f.x - 1.0) + sn.w * (f.y - 1.0);\n" \
    "  return saturate(0.5 + 0.75 * lerp(lerp(a, b, w.x), lerp(c, d, w.x), w.y)); }\n" \
    /* the world's pattern at q: x what breaks up the line the snow has reached (two sizes of patch and a little of the fine), \
     * y the fine mottle of its surface. Each size turned off the world's axes, and left at its mean where a pixel covers too \
     * much ground for it (foot: world units a pixel), or it shimmers far off and along the ground */ \
    "float2 snow_pat(float2 q, float foot) {\n" \
    "  float2 r = float2(q.x * 0.8 - q.y * 0.6, q.x * 0.6 + q.y * 0.8);\n" \
    "  float a = lerp(snow_noise(r * 0.23), 0.5, smoothstep(0.15, 0.5, foot * 0.23));\n" \
    "  r = float2(r.x * 0.6 - r.y * 0.8, r.x * 0.8 + r.y * 0.6);\n" \
    "  float b = lerp(snow_noise(r * 0.71 + 17.0), 0.5, smoothstep(0.15, 0.5, foot * 0.71));\n" \
    "  r = float2(r.x * 0.6 - r.y * 0.8, r.x * 0.8 + r.y * 0.6);\n" \
    "  float m = lerp(snow_noise(r * 2.6 + 41.0), 0.5, smoothstep(0.15, 0.5, foot * 2.6));\n" \
    "  return float2(a * 0.55 + b * 0.3 + m * 0.15, m);\n" \
    "}\n" \
    /* the roof over the map's cell c in x, and in y the leaves (d3d8_canopy.h: a tree's, in the map's blue and alpha) - each the \
     * world's y, down; 1e9 open sky, and off the map: 128 cells a side, COVER_N */ \
    "float2 snow_roof(float2 c) {\n" \
    "  if (any(c < 0.0) || any(c > 127.0)) return float2(1e9, 1e9);\n" \
    "  float4 t = SNOW_MAP(int2(c)); float2 v = float2(t.r, t.b) * (255.0 * 256.0) + float2(t.g, t.a) * 255.0;\n" \
    "  return float2(v.x >= 65534.0 ? 1e9 : u.snowc.w + v.x / 256.0 - 128.0, v.y >= 65534.0 ? 1e9 : u.snowc.w + v.y / 256.0 - 128.0);\n" \
    "}\n" \
    /* how open to the sky the world's point W is, 0 under a roof to 1: a roof counts 1.2 yalms or more over it. Under a \
     * tree's leaves, patches: some of the snow comes through the gaps in them, so a noise in the world (some three yalms \
     * across, a finer one in it) says how much - next to none in one spot, as much as the open in the next, most of it \
     * between. The coat's own threshold (snow_lies2) turns that into bare ground, a dusting and drifts (a tree's three \
     * tenths everywhere were an even grey under it) */ \
    "float snow_open(float3 W) {\n" \
    "  if (u.snow.z <= 0.0) return 1.0;\n" \
    "  float2 tc = (W.xz - u.snowm.xy) * u.snow.z * 128.0 - 0.5; float2 tb = floor(tc + 0.5); float sw = 0.0, so = 0.0, sl = 0.0;\n" \
    "  [unroll] for (int oy = -1; oy <= 1; ++oy) { [unroll] for (int ox = -1; ox <= 1; ++ox) {\n" \
    "    float2 c = tb + float2(ox, oy); float2 dd = abs(tc - c);\n" \
    "    float wt = max(0.0, 1.0 - dd.x / 1.5) * max(0.0, 1.0 - dd.y / 1.5);\n" \
    "    float2 rf = snow_roof(c);\n" \
    "    if (W.y > rf.x + 1.2) {} else if (W.y > rf.y + 1.2) sl += wt; else so += wt;\n" \
    "    sw += wt;\n" \
    "  } }\n" \
    "  [branch] if (sl > 0.0) {\n" \
    "    float2 q = float2(W.x * 0.6 + W.z * 0.8, W.z * 0.6 - W.x * 0.8);\n" \
    "    float n = 0.62 * snow_noise(q * 0.33 + 13.0) + 0.38 * snow_noise(q * 1.1 + 29.0);\n" \
    "    so += sl * lerp(0.04, 1.0, smoothstep(0.36, 0.66, n));\n" \
    "  }\n" \
    "  return sw > 0.0 ? so / sw : 1.0;\n" \
    "}\n" \
    /* a character's own snow at W: that of the followed character it is nearest (u.snowe: within a yalm of its body), else \
     * the characters' common one */ \
    "float snow_on(float3 W) {\n" \
    "  float best = 1.0, a = u.snow.y;\n" \
    "  [unroll] for (int k = 0; k < 16; ++k) { float m = length(W.xz - u.snowe[k].xy) - u.snowe[k].w; if (m < best) { best = m; a = u.snowe[k].z; } }\n" \
    "  return a;\n" \
    "}\n" \
    /* how much of the player's light (pl, a gain on the scene's) the snow takes, k how much of the pixel is snow: no more than \
     * brings it to 0.78, and six tenths at most - a gain made for dark ground turns a surface this pale flat white */ \
    "float snow_pl(float3 c, float3 pl, float k) {\n" \
    "  float room = max(0.78 / max(max(c.r, c.g), max(c.b, 1e-3)) - 1.0, 0.0);\n" \
    "  return lerp(1.0, min(0.6, room / max(max(pl.r, pl.g), max(pl.b, 1e-3))), k);\n" \
    "}\n" \
    "float3 snow_world(float3 P) { return float3(dot(P, u.snowx.xyz) + u.snowx.w, dot(P, u.snowy.xyz) + u.snowy.w, dot(P, u.snowz.xyz) + u.snowz.w); }\n" \
    /* the slope at fpx (P its place in view space), from the depth: the triangle's own facing, by the neighbour nearer in depth \
     * each way (not across an edge), turned to the camera; foot how much of the surface the pixel covers (world units) */ \
    "float3 snow_face(uint dk, float2 fpx, float3 P, out float foot) {\n" \
    "  float3 ga = pos_at(dk, fpx + float2(1.0, 0.0)) - P, gb = P - pos_at(dk, fpx - float2(1.0, 0.0));\n" \
    "  float3 gc = pos_at(dk, fpx + float2(0.0, 1.0)) - P, gd = P - pos_at(dk, fpx - float2(0.0, 1.0));\n" \
    "  float3 dx = abs(ga.z) < abs(gb.z) ? ga : gb, dy = abs(gc.z) < abs(gd.z) ? gc : gd;\n" \
    "  foot = max(length(dx), length(dy));\n" \
    "  float3 G = cross(dx, dy);\n" \
    "  G *= rsqrt(max(dot(G, G), 1e-12));\n" \
    "  return dot(G, P) > 0.0 ? -G : G;\n" \
    "}\n" \
    /* how much of the world's snow lies at the pixel fpx, 0 none to 1, or -1 where nothing tells its facing; N the normal it \
     * is lit by, lump the mottle of its surface; dk the pass's input that is the depth. By the vertex normals where they agree with the slope and no more than the \
     * slope allows; the slope's own facets fade out far off, where the depth is too coarse for them. (The height in the \
     * pattern too: on a bank it would run in streaks down the world's y) */ \
    /* how much of the coat Stone Relief's paving keeps at a pixel (weather.snow.relief, u.snowm.w): the snow lies on the stones \
     * and thins out down the joints between them, so the paving stays cut under it - by how deep in the stones the pixel is, \
     * as the reflections read it (the detail target's bent normal, shortened 1 to a half: gfx_hlsl.c POM_DIP, gfx_pom.h \
     * pom_refl). How far down it reaches goes by a noise in the world, some ten yalms and three across - drifted full in one \
     * stretch, the joints bare in the next - and further as the snow builds; the noise drawn u.snowb.y times larger \
     * (weather.snow.relief.scale). Not where a pixel covers more ground than a joint is wide (foot): far off it would be a \
     * shimmer */ \
    "float snow_relief(float2 fpx, float3 W, float amt, float foot) {\n" \
    "  float4 nd = detail_at(fpx);\n" \
    "  float dep = saturate(2.0 * (1.0 - sqrt(dot(nd.xyz, nd.xyz))));\n" \
    "  float2 q = float2(W.x * 0.8 - W.z * 0.6, W.x * 0.6 + W.z * 0.8) / max(u.snowb.y, 0.25);\n" \
    "  float n = 0.65 * snow_noise(q * 0.11 + 5.0) + 0.35 * snow_noise(q * 0.37 + 31.0);\n" \
    "  float reach = lerp(0.32, 1.2, smoothstep(0.36, 0.64, n)) + 0.3 * (amt - 0.7);\n" \
    "  return 1.0 - smoothstep(reach, reach + 0.3, dep) * u.snowm.w * (1.0 - smoothstep(0.03, 0.09, foot));\n" \
    "}\n" \
    /* (snow_lies2: the cover before the relief, what the relief leaves of it apart in rel, and fg how level the triangle is - \
     * the lip is looked for by those, snow_coat) */ \
    "float snow_lies2(uint dk, float2 fpx, float3 P, out float3 N, out float lump, out float rel, out float fg) {\n" \
    "  float foot; bool paved = false, cut = false;\n" \
    "  float3 G = snow_face(dk, fpx, P, foot), up = -u.snowy.xyz;\n" \
    "  N = G; lump = 0.5; rel = 1.0; fg = dot(G, up);\n" \
    "  if (u.sunuv.w > 0.0) {\n" \
    "    float4 Ns = smooth_at(fpx, P);\n" \
    "    if (Ns.w > 0.0) { float4 nd = detail_at(fpx); cut = dot(nd.xyz, nd.xyz) > 12.25; }\n" \
    "    else { Ns = normal_det(1.0, fpx, P); paved = Ns.w > 0.0; }\n" \
    "    if (Ns.w <= 0.0) return -1.0;\n" \
    "    N = (cut ? dot(Ns.xyz, up) < 0.0 : dot(Ns.xyz, P) > 0.0) ? -Ns.xyz : Ns.xyz;\n" \
    "  }\n" \
    "  float fs = dot(N, up);\n" \
    /* (a two-sided cut-out - a tree's leaves and branch cards, its smooth normal four or five long - goes by its face to the \
     * sky alone: the depth's slope is the face the camera sees, and through the gaps in the leaves no slope at all. fg 1 \
     * leaves it no lip, whose search runs up the face through those gaps) */ \
    "  if (cut) fg = 1.0;\n" \
    "  if (max(fs, cut ? fs : fg) <= 0.2) return 0.0;\n" \
    "  float3 W = snow_world(P);\n" \
    "  float amt = u.snow.x * snow_open(W);\n" \
    "  if (amt <= 0.001) return 0.0;\n" \
    "  float fu = cut ? fs : lerp(fs, min(fs, fg + 0.25), 1.0 - smoothstep(70.0, 120.0, length(P)));\n" \
    "  float2 pat = snow_pat(W.xz + W.y * float2(0.37, -0.29), foot);\n" \
    "  lump = pat.y;\n" \
    "  float th = lerp(1.32, 0.64, amt);\n" \
    "  if (paved && u.snowm.w > 0.0) rel = snow_relief(fpx, W, amt, foot);\n" \
    "  return smoothstep(th - 0.14, th + 0.14, fu + (pat.x - 0.5) * 0.36);\n" \
    "}\n" \
    "float snow_lies(uint dk, float2 fpx, float3 P, out float3 N, out float lump) {\n" \
    "  float rel, fg, k = snow_lies2(dk, fpx, P, N, lump, rel, fg);\n" \
    "  return k * rel;\n" \
    "}\n" \
    /* the pixel the view-space point Q shows at */ \
    "float2 snow_px(float3 Q) {\n" \
    "  float2 nd = float2(Q.x * u.proj.x + Q.z * u.proj.z, Q.y * u.proj.y + Q.z * u.proj.w) / max(Q.z * u.hand.x, 1e-4);\n" \
    "  return floor(u.vp.xy + float2(nd.x * 0.5 + 0.5, 0.5 - nd.y * 0.5) * u.vp.zw) + 0.5;\n" \
    "}\n" \
    /* what shows where the point X of the plane through P facing G would: S it, x its pixel; how far S is in front of the \
     * plane (toward the camera), under 0 behind it; the sky is behind everything */ \
    "float snow_off(float3 X, float3 G, out float3 S, out float2 x) {\n" \
    "  x = snow_px(X); S = pos_at(2, x);\n" \
    "  return abs(S.z) < 1e-6 ? -1e9 : dot(S - X, G);\n" \
    "}\n" \
    /* what a level top open to the sky holds at the world's W: snow_lies's answer for a surface facing straight up */ \
    "float snow_top(float3 W, float foot) {\n" \
    "  float amt = u.snow.x * snow_open(W);\n" \
    "  if (amt <= 0.001) return 0.0;\n" \
    "  float th = lerp(1.32, 0.64, amt);\n" \
    "  return smoothstep(th - 0.14, th + 0.14, 1.0 + (snow_pat(W.xz + W.y * float2(0.37, -0.29), foot).x - 0.5) * 0.36);\n" \
    "}\n" \
    /* the lip at a pixel the snow doesn't lie on (P): what lies on the top over it, hung a little over the edge. The wall's \
     * own top edge is found, so the lip is the same from every camera: the wall is followed up its own face (U) for a \
     * foot (0.3 of height); where what shows there is behind the wall's plane the wall has ended under it, and eight \
     * halvings say where (something in front of the plane - an eave, a crate, a character - and nothing is known: no lip). \
     * The edge is `rise` over P, and its snow comes down the wall as far as a noise along the edge says (0.1 to 0.28). How \
     * much: the top's own where it shows right behind the edge (a steep roof, water: none), else a level top's there - a \
     * stair's tread from below is hidden by its own riser. (It was the pixel a foot over P that was looked at, and the \
     * snow seen there copied: from a low camera that pixel is the next riser up, and the lip went or slid down the \
     * riser.) Not on a floor or an underside, not under a pixel's size */ \
    "float snow_lip(float2 fpx, float3 P) {\n" \
    "  float3 up = -u.snowy.xyz, Th, S; float foot, lip = 0.0; float2 hx, x;\n" \
    "  float3 G = snow_face(2, fpx, P, foot);\n" \
    "  float gu = dot(G, up);\n" \
    "  float3 U = up - G * gu; U *= rsqrt(max(dot(U, U), 1e-6));\n" \
    "  float uh = max(dot(U, up), 0.5), hi = 0.3 / uh, lo = 0.0, tol = 0.02 + 0.0015 * length(P);\n" \
    "  float off = snow_off(P + U * hi, G, Th, hx);\n" \
    "  if (gu > 0.7 || gu < -0.3 || distance(hx, fpx) < 1.5 || any(hx < u.vp.xy) || any(hx > u.vp.xy + u.vp.zw)) return 0.0;\n" \
    "  [branch] if (off < -tol) {\n" \
    "    bool front = false;\n" \
    "    [unroll] for (int k = 0; k < 8; ++k) {\n" \
    "      float m = 0.5 * (lo + hi), s = snow_off(P + U * m, G, S, x);\n" \
    "      if (s < -tol) { hi = m; Th = S; hx = x; } else { lo = m; front = front || s > tol; }\n" \
    "    }\n" \
    "    float m = 0.5 * (lo + hi), rise = m * uh;\n" \
    "    float3 E = P + U * m, W = snow_world(E), D = Th - E, N2; float l2, top;\n" \
    "    float hang = 0.1 + 0.18 * snow_noise((W.xz + W.y * float2(0.37, -0.29)) * 3.1 + 7.0);\n" \
    "    [branch] if (!front && rise < hang) {\n" \
    "      float2 hm = u.aoc.w > 0.0 ? texel(10, int2(hx)).rg : float2(0.0, 0.0);\n" /* (a character's top; the game's water's) */ \
    "      [branch] if (hm.g > 0.5 && hm.r <= 0.5) top = 0.0;\n" \
    "      else [branch] if (dot(D, D) < 0.03 && hm.r <= 0.5) top = max(snow_lies(2, hx, Th, N2, l2), 0.0);\n" \
    "      else top = snow_top(W, foot);\n" \
    "      lip = top * (1.0 - smoothstep(0.6 * hang, hang, rise));\n" \
    "    }\n" \
    "  }\n" \
    "  return lip;\n" \
    "}\n" \
    /* the scene's colour c at the pixel with its snow, and in alpha how much of it is snow (the occlusion leaves that much) */ \
    "float4 snow_coat(float3 c, float2 fpx, float z) {\n" \
    "  float3 P = view_pos(fpx, z), up = -u.snowy.xyz, N;\n" \
    "  float cover, lump = 0.5, lip = 0.0, rel = 1.0, fg;\n" \
    "  bool grs = u.snowq.w > 0.5 && texel(8, int2(fpx)).r != texel(2, int2(fpx)).r;\n" \
    "  float2 cm = !grs && u.aoc.w > 0.0 ? texel(10, int2(fpx)).rg : float2(0.0, 0.0);\n" \
    "  bool chr = cm.r > 0.5;\n" \
    /* (the game's water, or the bed seen through it: the mask's green, gfx_d3d12_cmask.h wmask_usable) */ \
    "  if (!chr && cm.g > 0.5) return float4(c, 0.0);\n" \
    "  if (grs) {\n" \
    "    N = up; fg = 1.0;\n" \
    "    cover = 0.9 * snow_top(snow_world(P), 2.0 * abs(z) / max(abs(u.proj.x) * u.vp.z, 1e-3));\n" \
    "  } else if (chr) {\n" \
    "    float foot;\n" \
    "    N = snow_face(2, fpx, P, foot);\n" \
    "    float4 Ns = smooth_at(fpx, P);\n" \
    "    if (Ns.w > 0.0) N = dot(Ns.xyz, P) > 0.0 ? -Ns.xyz : Ns.xyz;\n" \
    "    float3 W = snow_world(P);\n" \
    "    float amt = snow_on(W);\n" \
    "    if (amt > 0.001) amt *= snow_open(W);\n" \
    "    float th = lerp(1.25, 0.56, amt);\n" \
    "    cover = 0.85 * smoothstep(th - 0.12, th + 0.14, dot(N, up));\n" \
    "  } else {\n" \
    "    cover = snow_lies2(2, fpx, P, N, lump, rel, fg);\n" \
    "    if (cover < 0.0) return float4(c, 0.0);\n" \
    /* (the lip only on a face it can hang down, snow_lip's own test, and asked here: level ground the snow half covers - \
     * while it settles or thaws, and all of Stone Relief's paving up close - went through the lip's search at every pixel, \
     * some 5 ms of a frame at 2560x1600, 2026-12-04) */ \
    "    [branch] if (cover < 0.98 && u.snow.x > 0.001 && fg <= 0.7 && fg >= -0.3) lip = snow_lip(fpx, P);\n" \
    "  }\n" \
    "  lip = saturate(lip - cover);\n" \
    "  cover = cover * rel + lip;\n" \
    "  if (cover <= 0.0) return float4(c, 0.0);\n" \
    "  float3 Nn = normalize(lerp(N, up, 0.5));\n" \
    "  float ndl = u.sun.w > 0.0 ? saturate(dot(Nn, u.sun.xyz) * 0.6 + 0.4) : 0.0;\n" \
    "  float3 L = u.snowc.rgb + u.suncol.rgb * (ndl * u.snowm.z);\n" \
    "  float lm = max(max(L.r, L.g), max(L.b, 1e-3));\n" \
    "  float lp = dot(c, LUMA);\n" \
    /* (0.78: at eight tenths it stood out of a dusk as the brightest thing in it, at seven it was grey by day; the night's own \
     * dimming is in u.snowc and u.snowm.z; the lamps' own ceiling on a pale surface is fx_elc's light_ease) */ \
    "  float lit = min(max(dot(L, LUMA) * 0.78, sqrt(max(lp, 0.0)) * 0.74), 0.78);\n" \
    "  float3 S = float3(0.92, 0.95, 1.0) * lerp(float3(1.0, 1.0, 1.0), L / lm, 0.5) * lit * (0.95 + 0.1 * lump);\n" \
    /* (the world's keeps a share of what it lies on: ground that is snow already - a snowfield's own texture, the prints \
     * pressed into it - shows through, and it lies thinner on dark rock; the lip's underside a little darker) */ \
    "  if (!chr) S *= (0.72 + 0.28 * saturate(lp / max(lit, 1e-3))) * (1.0 - 0.12 * lip / cover);\n" \
    "  S *= u.snowb.x;\n" /* (weather.snow.brightness) */ \
    "  return float4(lerp(c, max(c, S), cover), cover);\n" \
    "}\n" \
    SNOWP_FUNCS_HLSL

/* fx_comp, once the pixel's colour c and view z are read: the coat, before the occlusion and the shadows; snowk how much of
 * the pixel is snow now, which the occlusion leaves alone (fx_comp's own line) */
#define SNOW_COAT_HLSL \
    SNOWP_PRE_HLSL \
    "  float snowk = 0.0;\n" \
    "  if (u.snow.x + u.snow.y > 0.0 && z != 0.0) { float4 sc = snow_coat(c.rgb, i.pos.xy, z); c.rgb = sc.rgb; snowk = sc.a; }\n" \
    SNOWP_COAT_HLSL
