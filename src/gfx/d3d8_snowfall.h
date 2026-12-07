/* VanaCore's settling snow ([graphics] weather.snow.settle, d3d8_set_weather_fx): while the weather the effects follow is snow
 * or blizzards (0x057's 12 and 13, or weather.preview's), in a zone that has it, or a weather it is set to lie in besides
 * (weather.snow.in.*, weather.snow.zones snow zones only: snow falls in that too, d3d8_weather.h wx_snow_too), the snow that
 * falls (d3d8_weather.h's ice kind)
 * builds up on what is open to the sky - the world's rocks, roofs, ledges and branches, and the players, NPCs and monsters - and
 * thaws once it stops. Here only how far it has built, 0 none to 1, and the hand-over each scene (gfx_scene_snow): the coat
 * itself is laid by Direct3D 12's composite (gfx_d3d12_snow_hlsl.h), where the surfaces' own normals and the characters' mask
 * are, with the rain's shelter map (g_cover) keeping it out from under roofs. Direct3D 11 has none.
 *   - the world's builds over weather.snow.build seconds (90; a blizzard's faster, by how much falls) and thaws over
 *     weather.snow.melt (120); the characters' three times as fast, and off them four times as fast;
 *   - a zone come into while it snows has its snow lying already (found within SF_HERE seconds of zoning in: 30); the
 *     characters' builds from nothing there too;
 *   - a character that moves sheds its own (SF_SHAKE seconds), and it settles on them again once they have stood still a
 *     moment: each of the entities near the player (g_chars) is followed from frame to frame by where it stands, and the
 *     GFX_SNOW_ENTS nearest the camera handed over with their own; the rest have the common one. A coat that only follows the
 *     facing would come and go on an arm as it swings;
 *   - weather.snow.cover and weather.snow.chars (0 none to 1) how far each builds at most;
 *   - at the title screen and the character select ([client] title.snow, d3d8_set_title_snow) it lies whole on their scene
 *     from the first frame, whatever the weather and weather.snow.settle, and is gone the frame they go.
 * d3d8.c includes this after d3d8_weather.h (its settings, its kinds, the rain's zone and shelter) and calls snowfall_pass
 * after weather_pass. It is no file of its own. */
#pragma once

static float g_sf_world, g_sf_chars; /* how far the snow has built, 0 none to 1: on the world, on the characters */
static uint64_t g_sf_last_ns;
static int g_sf_zone = -1;
static float g_sf_since; /* seconds in this zone */
static int g_sf_title, g_sf_title_was; /* the title screen's scene is up (d3d8_set_title_snow), and was last tick */

void d3d8_set_title_snow(int on)
{
    g_sf_title = on != 0;
}

#define SF_HERE 30.0f /* seconds in a zone within which snow found there lies already (10 missed a preview read from the settings file 11 s in, 2026-12-04) */
#define SF_SHAKE 1.2f /* seconds a moving character takes to shed its snow */
#define SF_REST 0.5f  /* seconds stood still before it settles on them again */
#define SF_MOVES 0.5f /* yalms a second: slower is standing */

typedef struct
{
    float x, z, r; /* where it stood last frame, and its body's radius */
    float amt;     /* its own snow, 0 none to the characters' common one (g_sf_chars) */
    float still;   /* seconds since it last moved */
} SfChar;
static SfChar g_sf_char[256];
static int g_sf_nchar;

/* each character near the player moved on by dt: found again by where it stood (the nearest of last frame's within a yalm and
 * a half; one new in the list has the common snow, as if it had stood there); `rate` the common one's, a second */
static void sf_chars_tick(float dt, float rate)
{
    static SfChar now[256];
    int n = 0;
    for (unsigned i = 0; i < g_nchars; ++i)
    {
        const float* c = g_chars[i];
        if (c[3] < 0.0f) /* a fixture */
            continue;
        SfChar e = { c[0], c[2], fmaxf(c[3], 0.3f), g_sf_chars, SF_REST };
        int from = -1;
        float best = 1.5f * 1.5f;
        for (int j = 0; j < g_sf_nchar; ++j)
        {
            const float dx = g_sf_char[j].x - e.x, dz = g_sf_char[j].z - e.z, d = dx * dx + dz * dz;
            if (d < best)
                best = d, from = j;
        }
        if (from >= 0)
        {
            e.amt = g_sf_char[from].amt, e.still = g_sf_char[from].still;
            if (dt > 0.0f)
                e.still = sqrtf(best) > SF_MOVES * dt ? 0.0f : e.still + dt;
        }
        e.amt = fminf(fmaxf(e.amt + dt * (e.still < SF_REST ? -1.0f / SF_SHAKE : rate), 0.0f), g_sf_chars);
        now[n++] = e;
    }
    memcpy(g_sf_char, now, sizeof(SfChar) * (size_t)n), g_sf_nchar = n;
}

/* the GFX_SNOW_ENTS of them nearest (cx, cz), for the composite: x, z, its snow times `cap`, its radius; the rest of the
 * list far off, where no pixel is */
static void sf_chars_near(float cx, float cz, float cap, float out[GFX_SNOW_ENTS][4])
{
    uint8_t taken[256] = { 0 };
    for (int k = 0; k < GFX_SNOW_ENTS; ++k)
    {
        int pick = -1;
        float best = 1e30f;
        for (int i = 0; i < g_sf_nchar; ++i)
        {
            const float dx = g_sf_char[i].x - cx, dz = g_sf_char[i].z - cz, d = dx * dx + dz * dz;
            if (!taken[i] && d < best)
                best = d, pick = i;
        }
        out[k][0] = out[k][1] = 1e9f, out[k][2] = out[k][3] = 0.0f;
        if (pick < 0)
            continue;
        taken[pick] = 1;
        out[k][0] = g_sf_char[pick].x, out[k][1] = g_sf_char[pick].z, out[k][2] = g_sf_char[pick].amt * cap, out[k][3] = g_sf_char[pick].r;
    }
}

/* it snows: what wx_tick eases the flakes toward - the weather's own, or snow beside a weather the snow is set to lie in */
static int sf_snowing(void)
{
    const int weather = wx_weather();
    return g_wx_set.on && weather >= 0 && g_wx_set.amount[3] > 0.0f &&
           ((wx_zone_has(weather) && wx_kind_of(weather) == 3) || wx_snow_too(weather));
}

/* the snow lies on the world: in a weather it is set to lie in (weather.snow.in.*: as made snow and blizzards, and clouds),
 * with weather.snow.zones only in a zone whose own files have snow or blizzards, a preview's weather or no - and only while
 * snow falls: in one that is not snow it falls too (wx_snow_too), so none lies under a sky nothing falls from */
enum { SF_LIES, SF_NO_WEATHER, SF_NOT_TICKED, SF_NOT_SNOW_ZONE, SF_NOT_FALLING, SF_INDOORS }; /* sf_lies: it lies, or why not */
static int sf_lies(int snowing)
{
    const int weather = wx_weather();
    if (weather < 0 || weather > 19)
        return SF_NO_WEATHER;
    if (!(g_wx_set.settle_in >> weather & 1u))
        return SF_NOT_TICKED;
    if (wx_kind_of(weather) != 3 && wx_indoors()) /* (snow beside a weather that is not snow: outdoors only, wx_snow_too) */
        return SF_INDOORS;
    if (g_wx_set.settle_zones && !((g_rain_zone_weathers & 0x80000000u) && (g_rain_zone_weathers & (1u << 12 | 1u << 13))))
        return SF_NOT_SNOW_ZONE;
    return snowing ? SF_LIES : SF_NOT_FALLING;
}

/* DIAGNOSTIC, to come out once it is answered (Josh, 2026-12-04: "Why does the snow fade sometimes? can we add logs?"): the
 * world's snow's comings and goings in the vanacore log, with the rule that decided each. A line a change, never one a
 * frame, SF_NOTES a session at most; nothing a player sees. */
#define SF_NOTES 200
static int g_sf_notes, g_sf_said = -1; /* lines written; the last sf_lies told (-1: none yet in this zone) */
static uint64_t g_sf_said_ns;          /* ... and when */
#define SF_NOTE(...) \
    do \
    { \
        if (g_sf_notes < SF_NOTES) \
            ++g_sf_notes, rt_log("[recomp] snow: " __VA_ARGS__); \
    } while (0)

/* sf_lies has changed its mind: the snow comes (lying at once in a zone just come into, or building), thaws, or stays away */
static void sf_note_rule(int why, int snowing, float was, uint64_t now)
{
    static const char* const whys[] = { "", "no weather is known", "its weather.snow.in box isn't ticked",
                                        "weather.snow.zones is on and the zone's files have no snow",
                                        "nothing falls (the weather effects off, weather.snow 0, or the zone's files have not this weather)",
                                        "indoors (a Mog House, a fixed light's zone, or the sun not seen moving yet): this weather's snow is outdoors only" };
    const int weather = wx_weather();
    /* (no weather yet at a zone-in is no news, nor is indoors with none lying: every zone is that for its first second or two) */
    if (why == g_sf_said || ((why == SF_NO_WEATHER || why == SF_INDOORS) && !(was > 0.0f)))
        return;
    if (why != SF_LIES)
        SF_NOTE("weather %d, zone %d, %.1f s in the zone: %s from %.2f: %s\n", weather, g_sf_zone, g_sf_since, was > 0.0f ? "thaws" : "none", was, whys[why]);
    else if (g_sf_since < SF_HERE)
        SF_NOTE("weather %d, zone %d, %.1f s in the zone: lying at once (in the zone under %.0f s)\n", weather, g_sf_zone, g_sf_since, SF_HERE);
    else
        SF_NOTE("weather %d, zone %d, %.1f s in the zone: comes from %.2f, building as it falls%s\n", weather, g_sf_zone, g_sf_since, was, snowing && wx_kind_of(weather) != 3 ? " (snow beside this weather)" : "");
    g_sf_said = why, g_sf_said_ns = now;
}

/* ... and it has got there: whole, or gone */
static void sf_note_ends(float was, uint64_t now)
{
    const double took = (double)(now - g_sf_said_ns) * 1e-9;
    if (was < 1.0f && g_sf_world >= 1.0f && took > 0.5)
        SF_NOTE("whole after %.0f s (zone %d)\n", took, g_sf_zone);
    if (was > 0.0f && !(g_sf_world > 0.0f))
        SF_NOTE("gone after %.0f s (zone %d)\n", took, g_sf_zone);
}

static void sf_tick(void)
{
    const uint64_t now = gfx_now_ns();
    double dt = g_sf_last_ns ? (double)(now - g_sf_last_ns) * 1e-9 : 0.0;
    g_sf_last_ns = now;
    if (dt > 0.25 || g_rain_set.freeze) /* a pause or a zone change; rain.freeze holds this still too */
        dt = 0.0;
    if (g_rain_zone != g_sf_zone)
    {
        if (g_sf_world > 0.0f)
            SF_NOTE("put to none from %.2f: zone %d left for %d\n", g_sf_world, g_sf_zone, g_rain_zone);
        g_sf_zone = g_rain_zone, g_sf_since = 0.0f, g_sf_world = g_sf_chars = 0.0f, g_sf_nchar = 0, g_sf_said = -1;
    }
    /* the title screen's scene: whole at once, every character on it too; none the moment it goes (a login, not a thaw) */
    if (g_sf_title || g_sf_title_was)
    {
        g_sf_title_was = g_sf_title;
        g_sf_world = g_sf_chars = g_sf_title ? 1.0f : 0.0f;
        sf_chars_tick(0.0f, 0.0f);
        for (int i = 0; i < g_sf_nchar; ++i)
            g_sf_char[i].amt = g_sf_chars;
        return;
    }
    if (!g_wx_set.settle)
    {
        if (g_sf_world > 0.0f)
            SF_NOTE("put to none from %.2f: weather.snow.settle off (zone %d)\n", g_sf_world, g_sf_zone);
        g_sf_world = g_sf_chars = 0.0f, g_sf_nchar = 0, g_sf_said = -1;
        return;
    }
    const int why = sf_lies(sf_snowing()), snowing = why == SF_LIES; /* (it lies only while it falls) */
    const float was = g_sf_world;
    sf_note_rule(why, snowing, was, now);
    const float build = fmaxf(g_wx_set.build, 1.0f), melt = fmaxf(g_wx_set.melt, 1.0f);
    /* by how much falls: the flakes' own amount (a blizzard's 2.2 times snow's, weather.snow times that), within reason */
    const float heavy = fminf(fmaxf(g_wx_amt[3], 0.5f), 2.5f);
    g_sf_since += (float)dt;
    if (snowing && g_sf_since < SF_HERE) /* it snowed here before the player came */
        g_sf_world = 1.0f;
    g_sf_world += (float)dt * (snowing ? heavy / build : -1.0f / melt);
    g_sf_chars += (float)dt * (snowing ? 3.0f * heavy / build : -4.0f / melt);
    g_sf_world = saturate_f(g_sf_world), g_sf_chars = saturate_f(g_sf_chars);
    sf_note_ends(was, now);
    sf_chars_tick((float)dt, snowing ? 3.0f * heavy / build : -4.0f / melt);
}

#include "d3d8_snowprints.h" /* the prints characters leave in the world's snow (snowprints_pass) */

/* After weather_pass (d3d8.c scene end), each scene: the snow moved on and handed to the back end, with the shelter map kept
 * round the camera while the snow lies and neither the rain's pass nor the weathers' lays it (a thaw after the last flake) */
static void snowfall_pass(const GfxScene* s)
{
    sf_tick();
    const float world = g_sf_world * saturate_f(g_wx_set.cover), chars = g_sf_chars * saturate_f(g_wx_set.chars);
    float inv[16];
    if (!(world + chars > 0.0f) || !g_scene.cam || !water_affine_inv(inv, s->view))
    {
        gfx_scene_snow(0.0f, 0.0f, NULL, NULL, NULL);
        snowprints_pass(0.0f, 0.0f, 0.0f);
        return;
    }
    int laid = g_rain_set.rain && (g_rain_fall > 0.001f || g_rain_wet > 0.0f);
    for (int k = 0; k < WX_KINDS; ++k)
        laid |= g_wx_amt[k] > 0.001f;
    if (!laid)
        cover_update(inv[12], inv[13], inv[14]);
    /* (4, 5: what the world's lit draws keep of the game's ambient and of its sun's or moon's light - Night, the brighteners:
     * night_light - so the coat is lit as the ground under it. The effects' ambient stays the game's, and by it the snow
     * kept the day's light through a night that had taken three quarters of the world's: four times the cobbles' brightness
     * in Lower Jeuno, white under every lamp) */
    float kd, ka, nd, na;
    d3d8_brighten(&kd, &ka), night_dim(&nd, &na);
    const float at[9] = { g_cover.ox, g_cover.oy, g_cover.oz, COVER_N * COVER_CELL, ka * na, kd * nd, saturate_f(g_wx_set.relief),
                          fminf(fmaxf(g_wx_set.relief_scale, 0.25f), 4.0f), fminf(fmaxf(g_wx_set.bright, 0.5f), 1.5f) };
    float ents[GFX_SNOW_ENTS][4];
    sf_chars_near(inv[12], inv[14], saturate_f(g_wx_set.chars), ents);
    gfx_scene_snow(world, chars, g_cover.tex && g_cover.ready && g_rain_set.shelter ? g_cover.tex : NULL, at, &ents[0][0]);
    /* the prints characters leave in the world's (d3d8_snowprints.h): shown round a point SP_AHEAD yalms along the way the
     * camera looks, where what it sees is. Round the camera itself, one drawn back or set high saw none of them */
    const float ahead = s->proj[11] < 0.0f ? -SP_AHEAD : SP_AHEAD;
    snowprints_pass(inv[12] + ahead * inv[8], inv[14] + ahead * inv[10], world);
}
