/* VanaCore's MassBirds (birds.c): flocks of birds that cross the sky round the player from time to time, now and then a swarm
 * of them, and birds of prey that circle high over them, to give the world a little more life. The bird is the game's own (its
 * mesh, flapping between its poses, and its texture), read from the player's own files by the core (birds_assets.cpp: a recipe
 * names the DAT, so no game art ships with VanaCore) and handed over once with birds_set_model. VanaCore flies them: drawn into
 * the 3D scene with its camera, behind what stands in front of them. */
#pragma once

#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the kinds of flock (birds_send's kind): gulls as the game has them, a loose flock; a swarm, many small dark birds wheeling
 * together; geese in a V, high; a bird of prey or two circling high, mostly gliding */
enum
{
    BIRDS_ANY = -1,
    BIRDS_GULLS = 0,
    BIRDS_SWARM,
    BIRDS_GEESE,
    BIRDS_HAWKS,
    BIRDS_KINDS,
};

/* [graphics] birds*: enabled; range how far from the player (yalms, 30 to 250) the birds are all there: a flock comes in from
 * well past it, faint, and fades out past it as it goes; brightness the light on them (0 to 3); swarm the share (0 to 1) of the
 * flocks that are a swarm; and each as a least and a most, picked between them for each flock: every the seconds from one
 * flock to the next (5 to 900); amount the birds to it, times a kind's own (0.25 to 3); size their size, times their own (0.25
 * to 4); height how high they fly, times their own (0.25 to 3); speed how fast, times their own (0.25 to 3).
 * circling 1: birds of prey come too; night 1: they fly at night too (else they keep to the day); log 1: a line in the log as
 * each flock comes */
typedef struct BirdsSettings
{
    int enabled;
    float range, brightness, swarm;
    float every[2], amount[2], size[2], height[2], speed[2];
    int circling, night, log;
} BirdsSettings;

/* the most poses a bird's mesh blends between, and keys in each pose's curve */
#define BIRDS_POSES 5
#define BIRDS_CURVE_KEYS 32

/* The game's bird, as birds_assets.cpp read it from the DAT: a mesh of npos positions in each of nposes poses (pos: pose after
 * pose, x y z each, the mesh's own space: its beak toward +x, its wings along z, up toward -y), drawn as nverts / 3 triangles
 * whose corners each name a position (index), with their own texture coordinates (uv) and colour (argb, the zone's x2 already
 * applied); its texture (w x h, 0xAARRGGBB rows top first); and for each pose, the curve of its weight over one wing beat
 * (curve[p]: ncurve[p] pairs of time 0 to 1 and weight; the weights are taken as shares of their sum); scale its size as the
 * game draws it; beat the seconds of one wing beat. NULL lets it go: no birds fly. */
typedef struct BirdsModel
{
    unsigned nposes, npos, nverts;
    const float* pos;
    const uint16_t* index;
    const float* uv;
    const uint32_t* argb;
    const uint32_t* tex;
    unsigned tex_w, tex_h;
    float curve[BIRDS_POSES][BIRDS_CURVE_KEYS][2];
    unsigned ncurve[BIRDS_POSES];
    float scale, beat;
} BirdsModel;

void birds_configure(const BirdsSettings* settings);
void birds_set_model(const BirdsModel* model);
/* The zone the player is in, each frame: the birds in the sky are let go as it changes. */
void birds_set_zone(int zone);
/* A flock of that kind (BIRDS_*, BIRDS_ANY: one picked as they come) sent on its way at the next scene, whatever the time: for
 * trying them. 1 sent; 0 MassBirds is off or has no bird; -1 the player is indoors (none fly there) */
int birds_send(int kind);
/* How many birds are in the sky now, and the flocks they're in (the /vana panel's line) */
void birds_count(unsigned* birds, unsigned* flocks);
/* The graphics device lost and made again (d3d8_device_lost): the birds' picture went with it. */
void birds_device_lost(void);
/* The frame's 3D scene is finished in color, drawn with depth (after water_pass, before rain_pass and gfx_scene_done): the birds
 * are moved on and drawn into it with the scene's camera, depth-tested, writing none. */
void birds_scene(GfxTex* color, GfxTex* depth, const GfxScene* s);

#ifdef __cplusplus
}
#endif
