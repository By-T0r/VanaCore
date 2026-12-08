/* The prints in the settling snow and the paths worn in it, in the effects' composite ([graphics] weather.snow.prints,
 * weather.snow.paths; the maps and who walks: d3d8_snowprints.h, handed over by gfx_scene_snow_prints): where the coat lies on
 * the world, the two maps are read at the pixel's place in the world. A print is shaded into the snow - the sole's dent a
 * little darker, its walls lit or shaded by the sun as a dent that deep would be, the rim round it a little brighter. A path
 * takes the snow off: where many have walked the coat is thinner, down to the ground it lies on, its edge broken up by the
 * snow's own noise. gfx_d3d12_snow_hlsl.h splices these into its own parts (SNOW_U_HLSL, SNOW_SLOT_HLSL, SNOW_PROTO_HLSL,
 * SNOW_FUNCS_HLSL, SNOW_COAT_HLSL); it is no file of its own.
 *   - a map is a torus over the world (the prints' 1024 cells of a twentieth of a yalm: SP_N, SP_CELL; the paths' 512 of a
 *     quarter: SPP_N, SPP_CELL), read by cell & its size - 1; a cell's alpha says which lap of it the cell was written in, and
 *     one of another lap is nothing here;
 *   - a cell's age is its map's clock (u.snowp.w, u.snowq.y: in ticks, 0 to 256) less its green: gone at 120 ticks (SP_LIFE),
 *     on the graphics card alone, nothing rewritten as it goes. A print keeps its depth a while and goes faster at the end
 *     (1 - t squared); a path's wear goes evenly;
 *   - its blue is the height it was made at (an eighth of a yalm, wrapped every 32): a print shows within half a yalm of it,
 *     a path within a yalm, so one made under a bridge or an eave is none on top of it;
 *   - the prints: nine cells, weighted as a quadratic B-spline, which gives the height and its slope both smooth (the four of
 *     a bilinear read gave a slope in steps a cell wide: the light on a print's wall came in bars). The paths: four, eased;
 *     only how much is wanted of them, no slope;
 *   - not on characters (the mask). Round a point ahead of the camera (u.snowp.xy): the prints faded out from 20 to 24 yalms
 *     of it, the paths from 50 to 58, each short of where its torus comes round. */
#pragma once

#define SNOWP_U_HLSL \
    "  float4 snowp;  // ... the prints in it: the x and z in the world they are shown round, their map's heap slot + 1 (0 none), the clock in ticks\n" \
    "  float4 snowq;  // ... the paths worn in it: their map's heap slot + 1 (0 none), its clock in ticks, how much of the snow a bare path loses; w 1 input 8 is the depth before VanaCore's grass (snow_coat)\n"

/* a map's cell, by its heap slot + 1 (u.snowp.z, u.snowq.x); with SNOW_MAP among the helpers Direct3D 11 swaps for its own (flat) */
#define SNOWP_SLOT_HLSL \
    "float4 snowp_map(int2 c) {\n" \
    "  [branch] if (u.snowp.z > 0.5) return tx2[(uint)u.snowp.z - 1].Load(int3(c & 1023, 0));\n" \
    "  return float4(0.5, 0.0, 0.0, 0.0);\n" \
    "}\n" \
    "float4 snowq_map(int2 c) {\n" \
    "  [branch] if (u.snowq.x > 0.5) return tx2[(uint)u.snowq.x - 1].Load(int3(c & 511, 0));\n" \
    "  return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "}\n" \
    "#define SNOWP_AT(c) snowp_map(c)\n" \
    "#define SNOWQ_AT(c) snowq_map(c)\n"

#define SNOWP_PROTO_HLSL \
    "float4 snow_prints(float3 c0, float3 c, float2 fpx, float z, float k);\n"

#define SNOWP_FUNCS_HLSL \
    /* the prints' height at the cell c for a pixel at the world's height wy (y is down): -1 a sole's floor to 0.3 a rim */ \
    "float snowp_tap(int2 c, float wy) {\n" \
    "  float4 t = SNOWP_AT(c) * 255.0;\n" \
    "  if (abs(t.a - float(((c.x >> 10) & 15) + ((c.y >> 10) & 15) * 16)) > 0.5) return 0.0;\n" \
    "  float age = u.snowp.w - t.g; age += age < 0.0 ? 256.0 : 0.0; age = saturate(age / 120.0);\n" \
    "  float dh = abs(frac((wy * 8.0 - t.b) / 256.0 + 0.5) - 0.5) * 32.0;\n" \
    "  return (t.r - 128.0) / 127.0 * (1.0 - age * age) * (1.0 - smoothstep(0.5, 0.9, dh));\n" \
    "}\n" \
    /* the prints at the world's W: xy the height's slope along the world's x and z (a yalm), z the height */ \
    "float3 snowp_at(float3 W) {\n" \
    "  float2 q = W.xz * 20.0 - 0.5, b = floor(q + 0.5), f = q - b;\n" \
    "  float3 wx = float3(0.5 * (0.5 - f.x) * (0.5 - f.x), 0.75 - f.x * f.x, 0.5 * (0.5 + f.x) * (0.5 + f.x));\n" \
    "  float3 wz = float3(0.5 * (0.5 - f.y) * (0.5 - f.y), 0.75 - f.y * f.y, 0.5 * (0.5 + f.y) * (0.5 + f.y));\n" \
    "  float3 dx = float3(f.x - 0.5, -2.0 * f.x, f.x + 0.5), dz = float3(f.y - 0.5, -2.0 * f.y, f.y + 0.5);\n" \
    "  float3 o = float3(0.0, 0.0, 0.0);\n" \
    "  [unroll] for (int j = 0; j < 3; ++j) { [unroll] for (int k = 0; k < 3; ++k) {\n" \
    "    float t = snowp_tap(int2(b) + int2(k - 1, j - 1), W.y);\n" \
    "    o += t * float3(dx[k] * wz[j], wx[k] * dz[j], wx[k] * wz[j]);\n" \
    "  } }\n" \
    "  return float3(o.xy * 20.0, o.z);\n" \
    "}\n" \
    /* how worn the snow is at the paths' cell c, 0 untrodden to 1 */ \
    "float snowq_tap(int2 c, float wy) {\n" \
    "  float4 t = SNOWQ_AT(c) * 255.0;\n" \
    "  if (abs(t.a - float(((c.x >> 9) & 15) + ((c.y >> 9) & 15) * 16)) > 0.5) return 0.0;\n" \
    "  float age = u.snowq.y - t.g; age += age < 0.0 ? 256.0 : 0.0;\n" \
    "  float dh = abs(frac((wy * 8.0 - t.b) / 256.0 + 0.5) - 0.5) * 32.0;\n" \
    "  return t.r / 255.0 * saturate(1.0 - age / 120.0) * (1.0 - smoothstep(1.0, 1.6, dh));\n" \
    "}\n" \
    /* ... and at the world's W, between its four cells */ \
    "float snowq_at(float3 W) {\n" \
    "  float2 q = W.xz * 4.0 - 0.5, b = floor(q), f = q - b; int2 c = int2(b);\n" \
    "  f = f * f * (3.0 - 2.0 * f);\n" \
    "  return lerp(lerp(snowq_tap(c, W.y), snowq_tap(c + int2(1, 0), W.y), f.x), lerp(snowq_tap(c + int2(0, 1), W.y), snowq_tap(c + int2(1, 1), W.y), f.x), f.y);\n" \
    "}\n" \
    /* what the paths and the prints make of the snow at the pixel fpx (view z): c its colour with the coat, c0 without, k how \
     * much of the pixel is snow; the colour and k after them. A path first: by how worn the snow is there (one who passed \
     * leaves next to nothing, a dozen leave it bare; a noise in the world breaks the line up, left at its mean far off) the \
     * coat is taken back toward what it lies on and counts for less, and what is left is packed a little darker. Then the \
     * prints, in what snow is left: its surface as they leave it is the level one tilted by their slope (a dent 0.09 deep at \
     * its floor) - darker by how far it is tilted from the sky and by how deep, lit by the sun as it faces it against how \
     * level snow does */ \
    "float4 snow_prints(float3 c0, float3 c, float2 fpx, float z, float k) {\n" \
    "  if (u.aoc.w > 0.0 && any(texel(10, int2(fpx)).rg > 0.5)) return float4(c, k);\n" /* (a character; the game's water) */ \
    "  float3 P = view_pos(fpx, z), W = snow_world(P);\n" \
    "  float2 off = abs(W.xz - u.snowp.xy);\n" \
    "  float fo = max(off.x, off.y);\n" \
    "  [branch] if (u.snowq.x > 0.5 && fo < 58.0) {\n" \
    "    float w = snowq_at(W) * (1.0 - smoothstep(50.0, 58.0, fo));\n" \
    "    [branch] if (w > 0.004) {\n" \
    "      float n = lerp(snow_noise(W.xz * 0.9 + 9.0) * 0.6 + snow_noise(W.xz * 2.7 + 3.0) * 0.4, 0.5, smoothstep(25.0, 45.0, length(P)));\n" \
    "      float thin = 0.85 * u.snowq.z * smoothstep(0.12, 0.85, w * (0.6 + 0.8 * n));\n" \
    "      c = lerp(c * (1.0 - 0.08 * saturate(k) * smoothstep(0.03, 0.3, w)), c0, thin);\n" \
    "      k *= 1.0 - thin;\n" \
    "    }\n" \
    "  }\n" \
    "  float edge = 1.0 - smoothstep(20.0, 24.0, fo);\n" \
    "  [branch] if (u.snowp.z > 0.5 && edge > 0.0) {\n" \
    "    float3 g = snowp_at(W);\n" \
    "    float3 up = -u.snowy.xyz, Np = normalize(up - 0.09 * (g.x * u.snowx.xyz + g.y * u.snowz.xyz));\n" \
    "    float v = 0.08 * max(g.z, 0.0) - 0.22 * max(-g.z, 0.0) - 0.35 * (1.0 - dot(Np, up));\n" \
    "    if (u.sun.w > 0.0) v += 0.5 * (dot(Np, u.sun.xyz) - dot(up, u.sun.xyz));\n" \
    "    c *= 1.0 + clamp(v, -0.45, 0.3) * edge * saturate(k * 1.5);\n" \
    "  }\n" \
    "  return float4(c, k);\n" \
    "}\n"

/* fx_comp: before the coat (SNOW_COAT_HLSL), the colour it is laid over; and after it (snowk how much of the pixel is snow) */
#define SNOWP_PRE_HLSL \
    "  float3 snow0 = c.rgb;\n"
#define SNOWP_COAT_HLSL \
    "  if (snowk > 0.0 && u.snowp.z + u.snowq.x > 0.5) { float4 sp = snow_prints(snow0, c.rgb, i.pos.xy, z, snowk); c.rgb = sp.rgb; snowk = sp.a; }\n"
