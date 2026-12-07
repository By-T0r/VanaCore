/* gfx_d3d12_floors.h: an include unit of gfx_d3d12.c (in its scope: g_fx, g_fxs, g_dev, g_serial, fx_draw). The glow laid again
 * over the grass (gfx_glow_over_grass), the zone's floors for the reflections (gfx_scene_floors) and the rain's wet-ground mask
 * they read too (gfx_scene_rain_mask, rain_reflects), and the settling snow's hand-over (gfx_scene_snow, snow_coat_u) */
#pragma once

/* gfx.h: VanaCore's glow round avatars and trusts, laid partway through the world as the game lays its own (gfx_glow), again over the
 * grass drawn over it once the world was done: the frame's glows (glow_kept) where the grass covers the scene, its depth not the depth
 * before it (gfx_scene_world_depth). The tufts in front of Carbuncle ate its glow (2026-11-04) */
void gfx_glow_over_grass(GfxTex* color, GfxTex* depth)
{
    BATCH_SETTLE();
    if (!g_dev || !color || !depth || g_fx.glow_kept_serial != g_serial || g_fx.wdepth_glow != depth || g_fx.wdepth_serial != g_serial ||
        !g_fx.wdepth || g_fx.wdepth->srv < 0 || depth->srv < 0 || color->type != GFX_TEX_2D || !fx_ready())
        return;
    const int fmt = fx_by_fmt(color->dxfmt);
    if (fmt < 0 || !g_fx.by_fmt[fmt].glowg)
        return;
    const int part_was = gpu_part_cur();
    gpu_part(GP_GLOW);
    tex_state(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    tex_state(g_fx.wdepth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    tex_state(color, D3D12_RESOURCE_STATE_RENDER_TARGET);
    static FxU none; /* (it reads no uniforms) */
    const int32_t in[3] = { g_fx.glow_kept.srv, depth->srv, g_fx.wdepth->srv };
    const float vp[4] = { 0, 0, (float)color->w, (float)color->h };
    fx_draw(target_view(color, 0, 0), color->w, color->h, g_fx.by_fmt[fmt].glowg, vp, &none, in, 3, 0, 0);
    gpu_part(part_was);
}

/* gfx.h: the zone's floors drawn this frame as a layer (floors.c), for the reflections to keep to kinds of ground (refl_floors) */
void gfx_scene_floors(GfxTex* id, GfxTex* depth, int state)
{
    g_fx.floors_id = id, g_fx.floors_depth = depth, g_fx.floors_state = state;
    g_fx.floors_serial = g_serial;
}

void gfx_scene_rain_mask(GfxTex* mask, float wet, float reflect, float puddles)
{
    g_fx.rain_mask = mask, g_fx.rain_wet = mask ? wet : 0.0f, g_fx.rain_reflect = reflect, g_fx.rain_puddles = puddles;
    g_fx.rain_serial = g_serial;
}

int gfx_scene_rain_mask_wanted(void)
{
    return g_dev && g_fxs.fx != 0.0f && g_fxs.refl > 0.0f;
}

/* gfx.h: the settling snow this frame (d3d8_snowfall.h), for the composite (gfx_d3d12_snow_hlsl.h) */
static struct
{
    GfxTex* shelter;
    float world, chars, at[9]; /* (at 4, 5: what the world's lit draws keep of the ambient, of the sun's light; 6: weather.snow.relief, 7 its .scale; 8 weather.snow.brightness) */
    float ents[GFX_SNOW_ENTS][4];
    uint64_t serial;
} g_snow_in;

void gfx_scene_snow(float world, float chars, GfxTex* shelter, const float* at, const float* ents)
{
    g_snow_in.world = world, g_snow_in.chars = chars, g_snow_in.shelter = shelter, g_snow_in.serial = g_serial;
    g_snow_relief = at && world > 0.0f ? at[6] : 0.0f; /* (the paving's detail draw has the parallax while it lies: gfx_pom_refl_on) */
    if (at)
        memcpy(g_snow_in.at, at, sizeof g_snow_in.at);
    if (ents)
        memcpy(g_snow_in.ents, ents, sizeof g_snow_in.ents);
    for (int k = 0; k < GFX_SNOW_ENTS && !ents; ++k) /* none followed: each far off, where no pixel is */
        g_snow_in.ents[k][0] = g_snow_in.ents[k][1] = 1e9f, g_snow_in.ents[k][2] = g_snow_in.ents[k][3] = 0.0f;
    g_fx_snow = world + chars; /* (the characters' mask: cmask_usable, from the next frame's draws on) */
    grass_set_snow(g_dev && g_fxs.fx != 0.0f ? world : 0.0f); /* VanaCore's grass stands lower in it (grass_vs.h) */
}

/* gfx.h: the prints in it and the paths worn this frame (d3d8_snowprints.h), for the composite (gfx_d3d12_snowprints_hlsl.h) */
static struct
{
    GfxTex *map, *paths;
    float at[5];
    uint64_t serial;
} g_snowp_in;

int gfx_scene_snow_prints(GfxTex* prints, GfxTex* paths, const float* at)
{
    g_snowp_in.map = at ? prints : NULL, g_snowp_in.paths = at ? paths : NULL, g_snowp_in.serial = g_serial;
    if (at)
        memcpy(g_snowp_in.at, at, sizeof g_snowp_in.at);
    return g_dev && g_fxs.fx != 0.0f;
}

/* the snow's uniforms for this scene: how far it has built, the followed characters' own, the view's inverse a row each (the
 * world from a view-space position), the scene's ambient, and the shelter map by its heap slot; none with none handed over */
static void snow_coat_u(FxU* u, const GfxScene* s)
{
    memset(u->snow, 0, sizeof u->snow), memset(u->snowp, 0, sizeof u->snowp), memset(u->snowq, 0, sizeof u->snowq);
    u->snowb[0] = u->snowb[1] = 1.0f, u->snowb[2] = u->snowb[3] = 0.0f;
    float vinv[16];
    if (g_snow_in.serial != g_serial || !(g_snow_in.world + g_snow_in.chars > 0.0f) || !mat_inverse(vinv, s->view))
        return;
    u->snow[0] = g_snow_in.world, u->snow[1] = g_snow_in.chars;
    memcpy(u->snowe, g_snow_in.ents, sizeof u->snowe);
    for (int i = 0; i < 4; ++i)
        u->snowx[i] = vinv[i * 4], u->snowy[i] = vinv[i * 4 + 1], u->snowz[i] = vinv[i * 4 + 2];
    for (int c = 0; c < 3; ++c) /* (lit as the ground under it: night_light's share of the game's light, d3d8_snowfall.h) */
        u->snowc[c] = s->ambient[c] * g_snow_in.at[4];
    u->snowm[2] = g_snow_in.at[5], u->snowm[3] = g_snow_in.at[6];
    u->snowb[0] = g_snow_in.at[8], u->snowb[1] = g_snow_in.at[7];
    GfxTex* m = g_snow_in.shelter;
    if (m && m->srv >= 0 && g_snow_in.at[3] > 0.0f)
    {
        tex_state(m, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        u->snow[2] = 1.0f / g_snow_in.at[3], u->snow[3] = (float)(m->srv + 1);
        u->snowm[0] = g_snow_in.at[0], u->snowm[1] = g_snow_in.at[2], u->snowc[3] = g_snow_in.at[1];
    }
    const int walked = g_snowp_in.serial == g_serial && g_snow_in.world > 0.0f; /* the prints in the world's, and the paths */
    GfxTex *p = walked ? g_snowp_in.map : NULL, *q = walked ? g_snowp_in.paths : NULL;
    if (walked)
        u->snowp[0] = g_snowp_in.at[0], u->snowp[1] = g_snowp_in.at[1];
    if (p && p->srv >= 0)
    {
        tex_state(p, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        u->snowp[2] = (float)(p->srv + 1), u->snowp[3] = g_snowp_in.at[2];
    }
    if (q && q->srv >= 0)
    {
        tex_state(q, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        u->snowq[0] = (float)(q->srv + 1), u->snowq[1] = g_snowp_in.at[3], u->snowq[2] = g_snowp_in.at[4];
    }
    gfx_watch_value("snow: built on the world", u->snow[0]);
    gfx_watch_value("snow: built on the characters", u->snow[1]);
}

/* fx_comp's ninth input wanted for the snow on VanaCore's grass: the world's snow lies and this scene has its depth before the
 * grass (gfx_scene_world_depth). u.snowq.w says the input is that, and snow_coat takes a pixel the grass covers for grass */
static int snow_grass_u(FxU* u, const GfxTex* depth)
{
    const int on = u->snow[0] > 0.0f && g_fx.wdepth && g_fx.wdepth_of == depth && g_fx.wdepth_serial == g_serial && g_fx.wdepth->srv >= 0;
    u->snowq[3] = on ? 1.0f : 0.0f;
    return on;
}

/* the rain's wet ground reflecting this frame (or the last: the floors are asked for before the rain pass runs): only with the
 * reflections on, whose wet patches it is (fx_ssr); off, the wet ground reflects nothing */
static int rain_reflects(void)
{
    return g_fxs.refl > 0.0f && g_fx.rain_mask && g_fx.rain_wet > 0.0f && g_fx.rain_reflect > 0.0f && g_serial - g_fx.rain_serial <= 1;
}

int gfx_scene_floors_wanted(void)
{
    if (!g_dev || g_fxs.fx == 0.0f)
        return 0;
    /* the lamp lights' and the spell lights' shadows are traced through the trees (gfx_d3d12_lamp_hlsl.h), reflections or not */
    const int lamps = ((g_fxs.elight_lamp > 0.0f && g_fxs.elight_lamp_shadow > 0.0f) ||
                                                 (g_fxs.player_light > 0.0f && g_fxs.elight_lamp_shadow > 0.0f) ||
                                                 (g_fxs.elight_spell > 0.0f && g_fxs.elight_spell_block > 0.0f)) ? 6 : 0;
    if (!(g_fxs.refl > 0.0f))
        return lamps;
    /* bit 1: the floors' layer (refl_floors); bit 2: the zone's collision for the ray-traced reflections (refl_rt); bit 4: the zone's meshes for them (refl_rt 2: zonemesh.c);
     * bit 8: the game's effects mirrored into them (refl_rt_fx: mfx_wanted), which alone read how wide each blended draw is (d3d8.c fx_wide) */
    return (g_fxs.refl_floors >= 1.0f ? 1 : 0) | (g_fxs.refl_rt > 0.0f ? 2 : 0) | (g_fxs.refl_rt >= 2.0f ? 4 : 0) | (mfx_wanted() ? 8 : 0) | lamps;
}
