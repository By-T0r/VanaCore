/* gfx_d3d12_parts.h: an include unit of gfx_d3d12.c (in its scope: GS_*, GP_*, CF_*, g_dev, gpu_part, gpu_part_cur). The frame
 * profile's scopes, parts and composite features named for VanaCore's /vana stats (vanacore_gfx_scope_name, vanacore_gfx_part_name,
 * vanacore_gfx_feature_name, vanacore_gfx_work_name), and VanaCore's world given parts of their own (gfx_work_part: gfx.h's
 * gfx_work, from d3d8.c's scene end and sky.c) */
#pragma once

typedef char world_parts_follow_the_work[GP_N - GP_TRUESKY == GFX_WORK_N ? 1 : -1];

/* gfx.h: from here the GPU's time is VanaCore's work's (GFX_WORK_*: GP_TRUESKY on, in the same order), the part it was in
 * returned; work < 0: back to part `was`. The kept draws go first, as the part before's */
int gfx_work_part(int work, int was)
{
    if (!g_dev)
        return 0;
    BATCH_SETTLE();
    const int part = gpu_part_cur();
    gpu_part(work >= 0 && work < GFX_WORK_N ? GP_TRUESKY + work : was >= 0 && was < GP_N ? was : GP_REST);
    return part;
}

#ifdef VANACORE
typedef char world_parts_match_the_header[GP_TRUESKY == VANA_GPU_PART_WORLD ? 1 : -1];
typedef char works_match_the_header[GFX_WORK_N == VANA_GFX_WORKS ? 1 : -1];
typedef char grass_work_matches_the_header[GFX_WORK_GRASS == VANA_GFX_WORK_GRASS ? 1 : -1];

const char* vanacore_gfx_scope_name(int i)
{
    static const char* const NAMES[GS_N] = { "The game's scene (world, characters, particles)", "Sun shadow maps",
        "Effects setup (the scene copied)", "Ambient occlusion", "Bloom", "God rays",
        "Composite (fog, shadows, colour grade, outlines)", "Reflections, bounce light and clarity", "Depth of field", "FXAA", "DLSS",
        "The interface drawn over the scene, and the rest", "The profile measuring the composite (an extra draw a frame, while it's open)" };
    return i >= 0 && i < GS_N ? NAMES[i] : "";
}

const char* vanacore_gfx_part_name(int scope, int part)
{
    static const char* const NAMES[GP_N] = { "The rest (state changes between its passes)",
        "The GPU idle between command lists (waiting for the CPU to hand it more)",
        "VanaCore's glow (a character's picture blurred, laid over)", "Mip chains for textures drawn smaller (the scene filter)",
        "The far map (sun_distance)", "The near, sharp map (sun_near)", "The characters' own map (sun_soft_chars)",
        "The scene copied (for the passes to read)", "Depth for it (linear, and three smaller levels)",
        "The lookups (occlusion, the sun's maps)", "Blurred (across, then down)",
        "Blended with the frame before (temporal)", "The bright parts, at a quarter size", "Blurred at a quarter size",
        "At an eighth, blurred", "The bright sky (the mask)", "The rays (64 steps toward the sun)", "Blurred",
        "Smoothing (the cel look's filter, smooth)", "The composite shader (all its features in one pass)",
        "The sky's colour (fog_color=sky)", "Clarity: its blur (at a quarter size)", "Clarity: laid over",
        "Reflections (a layer at the occlusion's size)", "Bounce light (a layer at the occlusion's size)",
        "Bounce light blended with the frame before (temporal)", "Reflections and bounce light laid over the scene",
        "The focus (one texel)", "The scene at half size", "The blur (40 taps)",
        "Laid over the scene", "FXAA", "Its inputs (colour, depth, motion)", "Its output onto the frame (and the colour grade, laid last)",
        "Waiting on the helper's DLSS (its own queue)", "The interface held for DLSS, drawn over its output",
        "Frame generation: the frame handed over (copied)", "Waiting on the helper's frame generation (its own queue)",
        "The frame onto the window (and sharpen)", "VanaCore's interface (ImGui) laid over", "The FPS overlay",
        "Light from the effects (what flames and spells added, blurred, laid over)",
        "Frame generation: the names over heads drawn onto its frames (nameplates.framegen)",
        "The occlusion test (the zone's pieces against the scene's depth: occl)",
        /* VanaCore's world (GP_TRUESKY on) */
        "True Sky (sky): VanaCore's sky and clouds, in place of the game's dome", "Mass Grass (grass)",
        "Water (water): VanaCore's, laid over the world", "Rain (rain)",
        "Weather (weather): the snow, dust, leaves, embers, motes and ash in the air", "Settling snow (weather.snow.settle)",
        "Snow Trails (snow): footprints in the zones' snowfields", "Mass Birds (birds)",
        "The zone's floors, a layer for the reflections (refl_floors)",
        "The zone's own meshes for the sun's maps (sun_zone_mesh)" };
    if (scope < 0 || scope >= GS_N || part < 0 || part >= GP_N)
        return "";
    if (part == GP_REST && scope == GS_SCENE)
        return "The game's draws";
    if (part == GP_REST && scope == GS_SUN)
        return "The rest (the cache, clears, state changes)";
    if (part == GP_REST && scope == GS_UI)
        return "The game's interface draws, and the rest";
    if (part == GP_REST && scope == GS_MEASURE)
        return "The composite shader, drawn again";
    if (part == GP_GAP && scope == GS_SCENE)
        return "The GPU idle between command lists (waiting for the game's draws)";
    return NAMES[part];
}

const char* vanacore_gfx_work_name(int work)
{
    return work >= 0 && work < GFX_WORK_N ? vanacore_gfx_part_name(GS_SCENE, GP_TRUESKY + work) : "";
}

const char* vanacore_gfx_feature_name(int feature, int* parent)
{
    static const char* const NAMES[CF_N] = { "The whole draw, as measured", "Ambient occlusion and shadows laid on",
        "Ink lines (outline)", "Creases (outline_crease)", "Cel bands (bands)", "Height fog (fog)", "Zone lines",
        "Bloom laid on", "God rays laid on", "Settling snow laid on (weather.snow.settle)",
        "Every feature off (reading the scene and depth, writing it)" };
    if (parent)
        *parent = feature == CF_CREASE ? CF_LINES : -1;
    return feature >= 0 && feature < CF_N ? NAMES[feature] : "";
}
#endif
