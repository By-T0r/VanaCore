/* The zone's shadow smoothing told from the moving casters' shadows (fx_blur, sun_soft_zone): gfx_d3d12.c includes this before
 * its effect shaders (FX_HLSL), whose names it uses (u, texel, size_of, DISK). It is no file of its own. The maps and their
 * layers are bound to fx_blur by blur_moving (gfx_sun_layers.h). */
#pragma once

/* movers_at: a moving caster's shadow (a character's, an effect's) within r world units of P (view space): 1 within 0.7 r, none
 * past 1.3 r; -1 where P is outside map k. A map is a copy of its still layer (sun_near_hold, sun_far_hold) with this frame's
 * moving casters drawn over it, so where it holds something nearer the light than its layer (input k + 1) does, and nearer
 * than P, a mover stands there. tw: the map's texel, du: its depth units (world units).
 * movers: the same in the innermost map made from its layer that holds P (the sharp map, input 2 and its layer 3; the middle
 * one, 4 and 5; the far one, 6 and 7: smapn3.w, smapm3.w, smap3.w 1 when bound) */
#define SUN_MOVERS_HLSL \
    "float movers_at(uint k, float4x4 lm, float tw, float du, float3 P, float r) {\n" \
    "  float4 lc = mul(lm, float4(P, 1.0));\n" \
    "  if (max(abs(lc.x), abs(lc.y)) >= 1.0 || lc.z >= 1.0) return -1.0;\n" \
    "  float sz = size_of(k).x, rt = r / tw, m = 0.0;\n" \
    "  float2 c = float2(lc.x * 0.5 + 0.5, 0.5 - lc.y * 0.5) * sz;\n" \
    "  [loop] for (int s = 0; s < 16; ++s) {\n" \
    "    int2 q = int2(clamp(c + DISK[s] * rt, 0.0, sz - 1.0));\n" \
    "    float df = texel(k, q).r;\n" \
    "    if (df < lc.z && df < texel(k + 1, q).r - 0.05 / du) m = max(m, 1.0 - smoothstep(0.7, 1.3, length(DISK[s])));\n" \
    "  }\n" \
    "  return m;\n" \
    "}\n" \
    "float movers(float3 P, float r) {\n" \
    "  float m = -1.0;\n" \
    "  if (u.smapn3.w > 0.0) m = movers_at(2, u.lmatn, u.smapn.x, u.smapn2.x, P, r);\n" \
    "  if (m < 0.0 && u.smapm3.w > 0.0) m = movers_at(4, u.lmatm, u.smapm.x, u.smapm2.x, P, r);\n" \
    "  if (m < 0.0 && u.smap3.w > 0.0) m = movers_at(6, u.lmat, u.smap.y, u.smap2.w, P, r);\n" \
    "  return max(m, 0.0);\n" \
    "}\n"
