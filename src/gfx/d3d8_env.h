/* The scene's ambient and fog, kept steady: a vote among the frame's depth-writing fixed-function draws (the characters and
 * props), as the sun's is among their lights (d3d8_sun.c). d3d8.c includes this after g_scene, before scene_finish and
 * scene_note, which call it. It uses GfxScene (gfx.h) alone, so the tests include it too (d3d8_test.c). It is no file of its
 * own. */
#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>

/* FFXI sets the ambient and the fog's colour per object: one standing under a roof has the indoors' pair where the square
 * outside has the day's (Port Jeuno by day: fog 0.06 and ambient 0.24 against 0.37 and 0.46). The scene took the frame's first
 * such draw's, and which is first follows the game's draw order, so the camera's angle: with the camera circling a character
 * the two pairs took turns a dozen frames at a time - the effects' fog over the ground pulsed darker and lighter, and the sea
 * (the water takes the scene's pair as it is) stepped with it (2026-12-03). Instead each draw is a vote for its pair, the
 * scores fading over a second or two: the pair most drawn with is the scene's. Another takes over once it's clearly ahead
 * (half as much again), or once the scene's has had no draw for ENV_GONE scenes. A fogged draw's (the world's) goes over any
 * other's at once, as before the vote. The colours drift with the hour and the weather: a vote within ENV_NEAR of a pair, each
 * channel, is that pair's, taken as it is now. */
#define ENV_VOTES 8
#define ENV_NEAR 0.04f
#define ENV_GONE 30u
/* frames without a pick (the world not drawn: a zone change, as d3d8_sun_pick's new place) after which the scores are
 * another place's and are dropped */
#define ENV_GAP 30u

typedef struct EnvVote
{
    float ambient[4], fogcolor[4], fog[2]; /* as last voted for; the fog's start and end */
    float score, frame;                    /* votes, fading; this scene's so far */
    int fogged;
} EnvVote;

static struct
{
    EnvVote v[ENV_VOTES];
    int pick;       /* the scene's; -1 none yet */
    int picked;     /* env_pick has run (last holds a frame) */
    uint32_t gone;  /* scenes in a row the pick had no vote */
    uint32_t last;  /* the frame env_pick last ran */
    uint32_t first; /* with no pick: the rank written into the scene at once this scene (2 fogged, 1 not, 0 none) */
} g_env = { .pick = -1 };

static void env_write(GfxScene* sc, const EnvVote* e)
{
    memcpy(sc->ambient, e->ambient, sizeof e->ambient);
    memcpy(sc->fogcolor, e->fogcolor, sizeof e->fogcolor);
    sc->fog[0] = e->fog[0], sc->fog[1] = e->fog[1], sc->fog[2] = e->fogged ? 1.0f : 0.0f;
}

static int env_same(const EnvVote* e, const float* ambient, const float* fogcolor, int fogged)
{
    if (e->fogged != fogged)
        return 0;
    for (int c = 0; c < 3; ++c)
        if (fabsf(e->ambient[c] - ambient[c]) > ENV_NEAR || fabsf(e->fogcolor[c] - fogcolor[c]) > ENV_NEAR)
            return 0;
    return 1;
}

/* one vote, from a depth-writing fixed-function draw through a perspective camera: its ambient, its fog's colour, start and
 * end, and whether it is fogged - for the pair already counted that it is near, else in place of the weakest of the others */
static void env_vote(GfxScene* sc, const float ambient[4], const float fogcolor[4], float start, float end, int fogged)
{
    fogged = fogged != 0;
    int at = -1, low = -1;
    for (int k = 0; k < ENV_VOTES; ++k)
    {
        const EnvVote* e = &g_env.v[k];
        if (e->score + e->frame > 0.0f && env_same(e, ambient, fogcolor, fogged))
        {
            at = k;
            break;
        }
        if (k != g_env.pick && (low < 0 || e->score + e->frame < g_env.v[low].score + g_env.v[low].frame))
            low = k;
    }
    if (at < 0)
    {
        if (low < 0)
            return;
        at = low;
        memset(&g_env.v[at], 0, sizeof g_env.v[at]);
    }
    EnvVote* e = &g_env.v[at];
    memcpy(e->ambient, ambient, sizeof e->ambient); /* as they are now: they move with the hour */
    memcpy(e->fogcolor, fogcolor, sizeof e->fogcolor);
    e->fog[0] = start, e->fog[1] = end, e->fogged = fogged;
    e->frame += 1.0f;
    /* no pick yet (the first scene, a new zone): the first draw's at once, a fogged one's over it, as before the vote, so
     * what reads the scene's pair before the scene ends (the water's layers, the rain) has one */
    const uint32_t rank = fogged ? 2u : 1u;
    if (g_env.pick < 0 && rank > g_env.first)
        g_env.first = rank, env_write(sc, e);
}

/* once a scene, before the world's effects: the votes counted, the pair picked, into the scene. A scene with no vote, or with
 * none for the pick while it is held, leaves the scene's pair as it was */
static void env_pick(GfxScene* sc, uint32_t frame)
{
    if (g_env.picked && frame - g_env.last >= ENV_GAP)
    {
        for (int k = 0; k < ENV_VOTES; ++k)
            g_env.v[k].score = 0.0f;
        g_env.pick = -1;
    }
    g_env.picked = 1, g_env.last = frame, g_env.first = 0;
    int voted[ENV_VOTES], any_fogged = 0, best = -1;
    for (int k = 0; k < ENV_VOTES; ++k)
        any_fogged |= g_env.v[k].frame > 0.0f && g_env.v[k].fogged;
    for (int k = 0; k < ENV_VOTES; ++k)
    {
        EnvVote* e = &g_env.v[k];
        voted[k] = e->frame > 0.0f;
        e->score = e->score * 0.99f + e->frame;
        e->frame = 0.0f;
        if (voted[k] && (e->fogged || !any_fogged) && (best < 0 || e->score > g_env.v[best].score))
            best = k;
    }
    if (best < 0)
        return;
    const int pick = g_env.pick;
    if (pick >= 0 && voted[pick] && (g_env.v[pick].fogged || !any_fogged))
    {
        g_env.gone = 0;
        if (best != pick && g_env.v[best].score > 1.5f * g_env.v[pick].score)
            g_env.pick = best;
    }
    else if (pick < 0 || (any_fogged && !g_env.v[pick].fogged) || ++g_env.gone >= ENV_GONE)
        g_env.pick = best, g_env.gone = 0;
    if (voted[g_env.pick])
        env_write(sc, &g_env.v[g_env.pick]);
}
