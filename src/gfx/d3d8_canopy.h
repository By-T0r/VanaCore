/* The canopy: the leaves over the shelter map (d3d8_rain.h, which includes this; it is no file of its own). The map's roofs are
 * the zone's collision and the solid parts of its own meshes; a tree's leaves are neither (cut out by their texture's alpha,
 * and nobody walks on them), so the settling snow lay as thick under a tree as in the open ("I'm under a tree, wouldn't that
 * occlude the snow?"). The core lays the cut-out parts' highest surface over a grid on the whole zone, on its reading thread
 * (core/zone_casters.cpp: East Ronfaure has 594 thousand cut-out triangles, too many to cast here a cell at a time), and hands
 * the grid over with the zone's meshes (d3d8_set_canopy). The shelter map's texture carries it beside the roof's height, in
 * its blue and alpha as the roof's is in its red and green; the settling snow reads both (gfx_d3d12_snow_hlsl.h snow_open)
 * and lies thinner under leaves, none under a roof. The rain reads the red and green alone: it falls through a tree as before. */
#pragma once

static struct
{
    int16_t* y; /* a cell's highest leaf: the world's y (down) in sixteenths of a yalm, INT16_MAX none */
    uint32_t nx, nz;
    float lo[2], cell; /* the grid's corner in the world (x, z) and a cell's side */
} g_canopy;

void d3d8_set_canopy(int zone, const short* y, uint32_t nx, uint32_t nz, const float* lo, float cell)
{
    free(g_canopy.y);
    memset(&g_canopy, 0, sizeof g_canopy);
    const size_t n = (size_t)nx * nz;
    if (zone && y && lo && n && cell > 0.0f && (g_canopy.y = (int16_t*)malloc(n * sizeof(int16_t))) != NULL)
    {
        memcpy(g_canopy.y, y, n * sizeof(int16_t));
        g_canopy.nx = nx, g_canopy.nz = nz, g_canopy.lo[0] = lo[0], g_canopy.lo[1] = lo[1], g_canopy.cell = cell;
    }
    g_cover.dirty = g_cover.ready; /* the map in use goes to its texture again, with the leaves or without (cover_update) */
}

/* the highest leaf over (x, z), the world's y; COVER_SKY with none */
static float canopy_at(float x, float z)
{
    if (!g_canopy.y)
        return COVER_SKY;
    const float fi = (x - g_canopy.lo[0]) / g_canopy.cell, fj = (z - g_canopy.lo[1]) / g_canopy.cell;
    if (!(fi >= 0.0f && fj >= 0.0f && fi < (float)g_canopy.nx && fj < (float)g_canopy.nz))
        return COVER_SKY;
    const int16_t v = g_canopy.y[(size_t)fj * g_canopy.nx + (size_t)fi];
    return v == INT16_MAX ? COVER_SKY : (float)v / 16.0f;
}

/* a height as the map's texture holds it: about the map's reference, in 1/256 yalms, 0xFFFF the sky (or anything that far below) */
static uint32_t cover_q(float y)
{
    const float q = ((y >= COVER_SKY ? COVER_RANGE : y - g_cover.oy) + COVER_RANGE) * 256.0f;
    return q <= 0.0f ? 0u : q >= 65535.0f ? 65535u : (uint32_t)q;
}

/* the map's cell i as a texel (0xAARRGGBB): the roof's height in red (whole) and green (fraction), the canopy's in blue and alpha */
static uint32_t cover_texel(int i)
{
    const uint32_t v = cover_q(g_cover.map[i]);
    const uint32_t c = cover_q(canopy_at(g_cover.ox + ((float)(i % COVER_N) + 0.5f) * COVER_CELL, g_cover.oz + ((float)(i / COVER_N) + 0.5f) * COVER_CELL));
    return ((c & 255u) << 24) | ((v >> 8) << 16) | ((v & 255u) << 8) | (c >> 8);
}
