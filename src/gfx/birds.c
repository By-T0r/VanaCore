/* MassBirds (birds.h): the game's own bird, flown by VanaCore in flocks across the sky round the player.
 *
 * The bird is the mesh the core read from the player's DAT (birds_assets.cpp): a few poses of the same positions, blended by
 * weights that follow curves over one wing beat, as the game's particle effects blend a weighted mesh (the gulls of Eastern
 * Adoulin: `kam1`, poses weighted by `pt02` and `pt01`). Each frame every bird's mesh is blended, turned to where it flies and
 * put in the world on the CPU, then drawn in a few draws, fixed function: its texture times its colour, blended over the scene,
 * depth-tested against it and writing none, in the scene's fog.
 *
 * A flock comes in from well past `range` round the player (B_FAR times it) at a random side, faint, filling in as it comes
 * inside the range, crosses near them and fades out again past it at the far side; birds of prey fly in, circle over the player
 * for a while and go. Birds in the fog fade out into it too, so none is a flat shape against the sky. The birds keep their place
 * in the flock loosely, each wandering about it, beating their wings or gliding, and each catching up with its place at a pace of
 * its own: a swarm's birds lag behind it by more and less, so it stretches out behind as it goes, sweeps wide on its turns, and
 * spreads out as it flies. World space is the game's: y down, so up is -y. */
#include "birds.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define B_MOST 256          /* birds in the sky at once */
#define B_FLOCKS 8          /* flocks in the sky at once */
#define B_MOST_POS 1024     /* a model's positions in each pose */
#define B_MOST_VERTS 3072   /* ... and its triangles' corners */
#define B_CHUNK 8190        /* corners to a draw */
#define B_PI 3.14159265f
#define B_FAR 1.6f          /* a flock comes in from (and is gone by) this times the range: none appears out of nothing */

typedef struct BVert
{
    float x, y, z;
    uint32_t c;
    float u, v;
} BVert;

/* a kind's own: how many to a flock (least, most), their size (times the model's), speed (yalms a second), height over the
 * player (yalms, least and most), how far apart they fly, how fast their wings beat (times the model's), the share of the time
 * they glide, their colour (times the texture's), and how often the kind comes, against the others (the swarm has its own
 * setting) */
typedef struct BKind
{
    int least, most;
    float size, speed, low, high, spread, beat, glide;
    float tint[3];
    float chance;
} BKind;

static const BKind k_kinds[BIRDS_KINDS] = {
    { 4, 9, 1.0f, 8.0f, 16.0f, 32.0f, 5.0f, 1.0f, 0.35f, { 1.0f, 1.0f, 1.0f }, 0.45f },        /* gulls */
    { 36, 70, 0.55f, 11.0f, 14.0f, 26.0f, 7.0f, 1.8f, 0.04f, { 0.24f, 0.23f, 0.25f }, 0.0f }, /* a swarm */
    { 7, 13, 1.35f, 10.0f, 40.0f, 55.0f, 2.4f, 0.75f, 0.10f, { 0.46f, 0.42f, 0.36f }, 0.30f }, /* geese (grey-brown) */
    { 1, 2, 1.7f, 6.5f, 30.0f, 45.0f, 10.0f, 0.6f, 0.85f, { 0.62f, 0.48f, 0.36f }, 0.25f },    /* birds of prey */
};
static const char* const k_names[BIRDS_KINDS] = { "gulls", "a swarm", "geese", "birds of prey" };

typedef struct BFlock
{
    int used, kind, near, circling;
    float x, y, z;           /* its middle */
    float heading, drift;    /* the way it flies, about the up axis: (cos, sin) on (x, z); and how fast that wanders, a second */
    float speed, age, seed;
    float size;              /* the birds' size, times their kind's: picked between birds.size's pins as it came */
    float cx, cz, radius;    /* birds of prey: the circle over the player, */
    float turn, left;        /* its turning (radians a second, signed) and the seconds they keep circling */
} BFlock;

typedef struct BBird
{
    int flock, placed;
    float ox, oy, oz;           /* its place in the flock: ahead, up and to the side (yalms) */
    float phase, beat, glide;   /* how far through a wing beat (0 to 1), beats a second, seconds left gliding */
    float size, wander;
    float lag;                  /* how fast it catches up with its place (its gap shrinks as e^-lag a second): low ones trail */
    float x, y, z;              /* where it is */
    float yaw, pitch, bank;     /* how it's turned */
} BBird;

static struct
{
    BirdsSettings set;
    int zone, indoor, want; /* want: a kind birds_send asked for, -2 none */
    float fade;             /* all the birds, 1 shown, eased to 0 indoors */
    /* the model */
    unsigned nposes, npos, nverts;
    float* pos;
    uint16_t* index;
    float* uv;
    uint32_t* argb;
    float centre[3];
    float curve[BIRDS_POSES][BIRDS_CURVE_KEYS][2];
    unsigned ncurve[BIRDS_POSES];
    float scale, beat;
    uint32_t* px;
    unsigned tw, th;
    GfxTex* tex;
    /* the sky */
    BFlock flock[B_FLOCKS];
    BBird bird[B_MOST];
    unsigned nbird;
    double now, next_at;
    uint64_t last_ns;
    uint32_t rng;
} g = { .want = -2, .fade = 1.0f, .rng = 0x9E3779B9u };

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

static float rnd(void)
{
    g.rng ^= g.rng << 13, g.rng ^= g.rng >> 17, g.rng ^= g.rng << 5;
    return (float)(g.rng >> 8) / 16777216.0f;
}

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

/* 0 to 1 eased at both ends, x taken to 0 to 1 */
static float smooth01(float x)
{
    x = clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

/* somewhere between a setting's two pins (its least and most) */
static float pick(const float* pins) { return lerpf(pins[0], pins[1], rnd()); }

/* ---- the model ---- */

static void model_free(void)
{
    free(g.pos), free(g.index), free(g.uv), free(g.argb), free(g.px);
    g.pos = NULL, g.index = NULL, g.uv = NULL, g.argb = NULL, g.px = NULL;
    g.nposes = g.npos = g.nverts = 0, g.tw = g.th = 0;
    gfx_tex_destroy(g.tex), g.tex = NULL;
}

/* the middle of its last pose's box (the wings level, as it glides): what the bird is turned about */
static void model_centre(void)
{
    const float* p = g.pos + (size_t)(g.nposes - 1) * g.npos * 3;
    for (int a = 0; a < 3; ++a)
    {
        float lo = p[a], hi = p[a];
        for (unsigned i = 1; i < g.npos; ++i)
            lo = fminf(lo, p[i * 3 + a]), hi = fmaxf(hi, p[i * 3 + a]);
        g.centre[a] = (lo + hi) * 0.5f;
    }
}

static int model_take(const BirdsModel* m)
{
    if (!m || m->nposes < 1 || m->nposes > BIRDS_POSES || m->npos < 3 || m->npos > B_MOST_POS || m->nverts < 3 ||
        m->nverts > B_MOST_VERTS || m->nverts % 3 || !m->pos || !m->index || !m->uv || !m->argb || !m->tex || !m->tex_w ||
        !m->tex_h || m->tex_w > 1024 || m->tex_h > 1024)
        return 0;
    for (unsigned i = 0; i < m->nverts; ++i)
        if (m->index[i] >= m->npos)
            return 0;
    const size_t np = (size_t)m->nposes * m->npos * 3, nt = (size_t)m->tex_w * m->tex_h;
    g.pos = (float*)malloc(np * 4), g.index = (uint16_t*)malloc(m->nverts * 2u), g.uv = (float*)malloc(m->nverts * 8u);
    g.argb = (uint32_t*)malloc(m->nverts * 4u), g.px = (uint32_t*)malloc(nt * 4);
    if (!g.pos || !g.index || !g.uv || !g.argb || !g.px)
        return 0;
    memcpy(g.pos, m->pos, np * 4), memcpy(g.index, m->index, m->nverts * 2u), memcpy(g.uv, m->uv, m->nverts * 8u);
    memcpy(g.argb, m->argb, m->nverts * 4u), memcpy(g.px, m->tex, nt * 4);
    g.nposes = m->nposes, g.npos = m->npos, g.nverts = m->nverts, g.tw = m->tex_w, g.th = m->tex_h;
    memcpy(g.curve, m->curve, sizeof g.curve);
    for (unsigned p = 0; p < BIRDS_POSES; ++p)
        g.ncurve[p] = m->ncurve[p] < BIRDS_CURVE_KEYS ? m->ncurve[p] : BIRDS_CURVE_KEYS;
    g.scale = clampf(m->scale, 0.1f, 10.0f), g.beat = clampf(m->beat, 0.1f, 5.0f);
    model_centre();
    return 1;
}

/* its texture and its smaller levels, each a box of four of the one before */
static void tex_make(void)
{
    unsigned levels = 1;
    for (unsigned w = g.tw, h = g.th; w > 1 || h > 1; w = w > 1 ? w / 2 : 1, h = h > 1 ? h / 2 : 1)
        ++levels;
    g.tex = gfx_tex_create(GFX_TEX_2D, 21 /* A8R8G8B8 */, g.tw, g.th, levels, GFX_USE_SAMPLE);
    uint32_t* a = (uint32_t*)malloc((size_t)g.tw * g.th * 4);
    if (!g.tex || !a)
    {
        free(a);
        return;
    }
    memcpy(a, g.px, (size_t)g.tw * g.th * 4);
    unsigned w = g.tw, h = g.th;
    for (unsigned l = 0; l < levels; ++l)
    {
        gfx_tex_upload(g.tex, 0, l, a, w * 4);
        const unsigned nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
        for (unsigned y = 0; y < nh; ++y)
            for (unsigned x = 0; x < nw; ++x)
            {
                /* (a side already 1 reads its one texel twice) */
                const unsigned x0 = w > 1 ? x * 2 : x, x1 = w > 1 ? x * 2 + 1 : x, y0 = h > 1 ? y * 2 : y, y1 = h > 1 ? y * 2 + 1 : y;
                const uint32_t q[4] = { a[y0 * w + x0], a[y0 * w + x1], a[y1 * w + x0], a[y1 * w + x1] };
                uint32_t out = 0;
                for (int c = 0; c < 32; c += 8)
                    out |= ((((q[0] >> c) & 255) + ((q[1] >> c) & 255) + ((q[2] >> c) & 255) + ((q[3] >> c) & 255) + 2) / 4) << c;
                a[y * nw + x] = out; /* (written behind where the reads have got to) */
            }
        w = nw, h = nh;
    }
    free(a);
}

/* a pose's weight at t (0 to 1) of a wing beat: its curve between the keys either side (the first key's value before it) */
static float curve_at(unsigned p, float t)
{
    const unsigned n = g.ncurve[p];
    if (!n)
        return p == 0 ? 1.0f : 0.0f;
    float(*k)[2] = g.curve[p];
    if (t >= 1.0f || t >= k[n - 1][0])
        return k[n - 1][1];
    unsigned i = 0;
    while (i < n && k[i][0] <= t)
        ++i;
    if (i == 0)
        return k[0][1];
    const float span = k[i][0] - k[i - 1][0];
    const float f = span > 1e-6f ? (t - k[i - 1][0]) / span : 1.0f;
    return lerpf(k[i - 1][1], k[i][1], f);
}

/* the bird's positions at t of a wing beat: its poses by their weights, as shares of their sum */
static void blend(float t, float* out)
{
    float w[BIRDS_POSES], sum = 0.0f;
    for (unsigned p = 0; p < g.nposes; ++p)
        w[p] = curve_at(p, t), sum += w[p];
    if (fabsf(sum) > 1e-6f)
        for (unsigned p = 0; p < g.nposes; ++p)
            w[p] /= sum;
    else
        for (unsigned p = 0; p < g.nposes; ++p)
            w[p] = p == 0 ? 1.0f : 0.0f;
    const size_t n = (size_t)g.npos * 3;
    for (size_t i = 0; i < n; ++i)
    {
        float v = 0.0f;
        for (unsigned p = 0; p < g.nposes; ++p)
            v += g.pos[p * n + i] * w[p];
        out[i] = v;
    }
}

/* ---- the flocks ---- */

static unsigned count_kind(int kind)
{
    unsigned n = 0;
    for (int i = 0; i < B_FLOCKS; ++i)
        n += g.flock[i].used && g.flock[i].kind == kind;
    return n;
}

static int pick_kind(void)
{
    if (rnd() < g.set.swarm)
        return BIRDS_SWARM;
    float total = 0.0f;
    for (int k = 0; k < BIRDS_KINDS; ++k)
        total += k == BIRDS_HAWKS && (!g.set.circling || count_kind(BIRDS_HAWKS)) ? 0.0f : k_kinds[k].chance;
    float r = rnd() * total;
    for (int k = 0; k < BIRDS_KINDS; ++k)
    {
        const float c = k == BIRDS_HAWKS && (!g.set.circling || count_kind(BIRDS_HAWKS)) ? 0.0f : k_kinds[k].chance;
        if (c > 0.0f && r < c)
            return k;
        r -= c;
    }
    return BIRDS_GULLS;
}

/* the birds' places in it: geese in a V behind the first; the rest scattered through a flattened ball */
static void flock_birds(int f, int kind, unsigned n)
{
    const BKind* k = &k_kinds[kind];
    for (unsigned i = 0; i < n && g.nbird < B_MOST; ++i)
    {
        BBird* b = &g.bird[g.nbird++];
        memset(b, 0, sizeof *b);
        b->flock = f;
        if (kind == BIRDS_GEESE)
        {
            const float rank = (float)((i + 1) / 2), side = i % 2 ? 1.0f : -1.0f;
            b->ox = -rank * k->spread * 0.9f, b->oz = side * rank * k->spread, b->oy = (rnd() - 0.5f) * 0.6f;
        }
        else
        {
            const float a = rnd() * 2.0f * B_PI, r = sqrtf(rnd()) * k->spread;
            b->ox = cosf(a) * r, b->oz = sinf(a) * r;
            b->oy = (rnd() - 0.5f) * k->spread * (kind == BIRDS_SWARM ? 1.2f : 0.7f);
        }
        b->phase = rnd(), b->beat = k->beat * (0.85f + 0.3f * rnd()) / g.beat;
        b->size = k->size * g.flock[f].size * g.scale * (0.9f + 0.2f * rnd());
        b->wander = rnd() * 2.0f * B_PI;
        /* a swarm's: most keep up, some trail well behind (1 - r r: more of them high); the rest keep up much alike */
        b->lag = kind == BIRDS_SWARM ? 0.45f + 2.8f * (1.0f - rnd() * rnd()) : 2.5f + rnd();
    }
}

/* birds of prey: a circle over the player, somewhere within 20 yalms, that they fly to and round */
static void flock_circle(BFlock* f, const float* focus)
{
    const float a = rnd() * 2.0f * B_PI, r = rnd() * 20.0f;
    f->cx = focus[0] + cosf(a) * r, f->cz = focus[2] + sinf(a) * r;
    f->radius = 14.0f + rnd() * 16.0f;
    f->turn = (rnd() < 0.5f ? -1.0f : 1.0f) * f->speed / f->radius;
    f->left = 30.0f + rnd() * 45.0f;
    f->heading = atan2f(f->cz - f->z, f->cx - f->x);
}

static void flock_send(int kind, const float* focus)
{
    int f = -1;
    for (int i = 0; i < B_FLOCKS && f < 0; ++i)
        if (!g.flock[i].used)
            f = i;
    const BKind* k = &k_kinds[kind];
    const unsigned room = B_MOST - g.nbird;
    unsigned n = (unsigned)(lerpf((float)k->least, (float)k->most, rnd()) * pick(g.set.amount) + 0.5f);
    n = n < 1 ? 1 : n > room ? room : n;
    if (f < 0 || room == 0)
        return;
    BFlock* fl = &g.flock[f];
    memset(fl, 0, sizeof *fl);
    fl->used = 1, fl->kind = kind, fl->seed = rnd() * 100.0f, fl->size = pick(g.set.size);
    /* in from well past the range (unseen there) at a random side, toward a point near the player across from it */
    const float a = rnd() * 2.0f * B_PI, far = g.set.range * B_FAR;
    fl->x = focus[0] + cosf(a) * far, fl->z = focus[2] + sinf(a) * far;
    const float off = (rnd() - 0.5f) * g.set.range * 0.9f;
    const float tx = focus[0] - sinf(a) * off, tz = focus[2] + cosf(a) * off;
    fl->heading = atan2f(tz - fl->z, tx - fl->x);
    fl->drift = (rnd() - 0.5f) * 0.08f;
    fl->speed = k->speed * pick(g.set.speed) * (0.85f + 0.3f * rnd());
    fl->y = focus[1] - lerpf(k->low, k->high, rnd()) * pick(g.set.height);
    if (kind == BIRDS_HAWKS)
        flock_circle(fl, focus);
    flock_birds(f, kind, n);
    if (g.set.log)
        rt_log("[recomp] birds: %s, %u of them, in zone %d, %.0f yalms up, %.0f yalms a second, size %.2f\n", k_names[kind], n,
            g.zone, focus[1] - fl->y, fl->speed, fl->size);
}

static void flock_drop(int f)
{
    unsigned n = 0;
    for (unsigned i = 0; i < g.nbird; ++i)
        if (g.bird[i].flock != f)
            g.bird[n++] = g.bird[i];
    g.nbird = n;
    g.flock[f].used = 0;
}

/* on its way: birds of prey to their circle, round it, then off; a swarm wheeling from side to side as it goes; the rest straight
 * on, the way wandering a little. Gone once it has been inside the range and is back out where it came in from (faded out by
 * then), or wandered half as far again, or after ten minutes */
static void flock_step(int i, float dt, const float* focus)
{
    BFlock* f = &g.flock[i];
    f->age += dt;
    if (f->kind == BIRDS_HAWKS && f->left > 0.0f)
    {
        const float dx = f->x - f->cx, dz = f->z - f->cz;
        if (!f->circling && dx * dx + dz * dz <= (f->radius + 2.0f) * (f->radius + 2.0f))
            f->circling = 1;
        if (f->circling)
        {
            const float th = atan2f(dz, dx) + f->turn * dt;
            f->x = f->cx + cosf(th) * f->radius, f->z = f->cz + sinf(th) * f->radius;
            f->heading = th + (f->turn > 0.0f ? 0.5f : -0.5f) * B_PI;
            f->left -= dt;
            return;
        }
        f->heading = atan2f(f->cz - f->z, f->cx - f->x);
    }
    else
        f->heading += (f->drift + (f->kind == BIRDS_SWARM ? sinf(f->age * 0.35f + f->seed) * 0.22f : 0.0f)) * dt;
    f->x += cosf(f->heading) * f->speed * dt, f->z += sinf(f->heading) * f->speed * dt;
    const float dx = f->x - focus[0], dz = f->z - focus[2], d = sqrtf(dx * dx + dz * dz), far = g.set.range * B_FAR;
    if (d < g.set.range)
        f->near = 1;
    if ((f->near && d > far) || f->age > 600.0f || d > far * 1.4f)
        flock_drop(i);
}

/* ---- the birds ---- */

/* where it wants to be: its place in the flock, wandering about it (a swarm's ball turning, stretching and rolling, spreading out
 * over its first twenty seconds or so, rising and falling as a whole) */
static void bird_target(const BBird* b, const BFlock* f, float* t)
{
    const float tm = f->age, w = b->wander;
    float ox = b->ox, oy = b->oy, oz = b->oz, rise = 0.0f;
    if (f->kind == BIRDS_SWARM)
    {
        const float grow = 0.55f + 0.75f * smooth01(tm / 22.0f);
        ox *= grow, oy *= grow, oz *= grow, rise = sinf(tm * 0.42f + f->seed) * 4.0f;
        const float a = tm * 0.45f + f->seed, ca = cosf(a), sa = sinf(a), s = 1.0f + 0.45f * sinf(tm * 0.6f + f->seed);
        const float rx = ox * ca - oz * sa, rz = ox * sa + oz * ca;
        ox = rx * s, oz = rz / s, oy = oy * (1.0f + 0.5f * cosf(tm * 0.5f + f->seed)) + sinf(tm * 0.9f + rx * 0.15f) * 2.0f;
    }
    ox += sinf(tm * 0.5f + w) * 0.8f, oy += sinf(tm * 0.9f + w * 1.7f) * 0.6f, oz += cosf(tm * 0.4f + w) * 0.8f;
    const float c = cosf(f->heading), s = sinf(f->heading);
    t[0] = f->x + c * ox - s * oz;
    t[1] = f->y - oy - rise;
    t[2] = f->z + s * ox + c * oz;
}

/* its wings: a beat after a beat, or held level gliding (only ever starting a glide as a beat ends) */
static void bird_wings(BBird* b, float dt, const BKind* k)
{
    if (b->glide > 0.0f)
    {
        b->glide -= dt, b->phase = 0.0f;
        return;
    }
    b->phase += dt * b->beat;
    if (b->phase >= 1.0f)
    {
        b->phase -= floorf(b->phase);
        if (rnd() < k->glide * 0.5f)
            b->glide = (0.8f + 2.2f * rnd()) * (0.5f + k->glide), b->phase = 0.0f;
    }
}

static float angle_to(float from, float to)
{
    float d = to - from;
    while (d > B_PI)
        d -= 2.0f * B_PI;
    while (d < -B_PI)
        d += 2.0f * B_PI;
    return d;
}

static void bird_step(BBird* b, float dt)
{
    const BFlock* f = &g.flock[b->flock];
    const BKind* k = &k_kinds[f->kind];
    float t[3];
    bird_target(b, f, t);
    if (!b->placed)
        b->x = t[0], b->y = t[1], b->z = t[2], b->yaw = f->heading, b->placed = 1;
    /* toward its place at its own pace: a slow one trails, speed / lag yalms behind (and cuts in on a turn) */
    const float e = 1.0f - expf(-b->lag * dt);
    const float nx = lerpf(b->x, t[0], e), ny = lerpf(b->y, t[1], e), nz = lerpf(b->z, t[2], e);
    /* (turned the way it moves, the flock's way a little: one caught up still faces ahead) */
    const float lead = f->speed * dt * 0.25f;
    const float vx = nx - b->x + cosf(f->heading) * lead, vz = nz - b->z + sinf(f->heading) * lead;
    const float vy = ny - b->y, h = sqrtf(vx * vx + vz * vz);
    b->x = nx, b->y = ny, b->z = nz;
    const float yaw = h > 1e-4f ? atan2f(vz, vx) : f->heading, turn = dt > 0.0f ? angle_to(b->yaw, yaw) / dt : 0.0f;
    b->yaw += angle_to(b->yaw, yaw) * clampf(dt * 4.0f, 0.0f, 1.0f);
    b->pitch = lerpf(b->pitch, clampf(atan2f(-vy, h > 1e-4f ? h : 1e-4f), -0.5f, 0.5f), clampf(dt * 3.0f, 0.0f, 1.0f));
    b->bank = lerpf(b->bank, clampf(turn * 0.6f, -0.7f, 0.7f), clampf(dt * 2.0f, 0.0f, 1.0f));
    bird_wings(b, dt, k);
}

/* ---- drawing ---- */

/* the scene's view times its projection, into wvp (the birds' corners are in the world already) */
static void view_proj(float* wvp, const GfxScene* s)
{
    for (int i = 0; i < 16; ++i) {
        const float* v = s->view + (i & ~3);
        const float* p = s->proj + (i & 3);
        wvp[i] = v[0] * p[0] + v[1] * p[4] + v[2] * p[8] + v[3] * p[12];
    }
}

/* the fixed function: the texture times the corners' colour, blended over the scene in its fog, depth-tested against it and
 * writing none, seen from both sides; the scene's camera and viewport, and DLSS's jitter */
static void draw_state(GfxDraw* d, const GfxScene* s)
{
    static const float I[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    memset(d, 0, sizeof *d);
    d->vs.el[GFX_R_POSITION] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d->vs.el[GFX_R_DIFFUSE] = (GfxElem){ 1, 0, GFX_D3DCOLOR, 0 };
    d->vs.el[GFX_R_TEXCOORD0] = (GfxElem){ 1, 0, GFX_FLOAT2, 0 };
    d->u.offset[GFX_R_DIFFUSE] = (int32_t)offsetof(BVert, c), d->u.offset[GFX_R_TEXCOORD0] = (int32_t)offsetof(BVert, u);
    d->u.stride[0] = (int32_t)sizeof(BVert);
    d->vs.ntex = 1;
    d->fs.nstages = 1;
    d->fs.st[0] = (GfxStage){ 4 /* MODULATE */, 2 /* TEXTURE */, 0 /* DIFFUSE */, 1, 4, 2, 0, 1, 1, 1, 0, 2 };
    d->fs.alpha_func = 5 /* GREATER */, d->u.params[1] = 8.0f;
    if (s->fog[2] != 0.0f)
        d->fs.fog = 3, d->u.params[2] = s->fog[0], d->u.params[3] = s->fog[1];
    memcpy(d->u.fogcolor, s->fogcolor, sizeof d->u.fogcolor);
    for (int i = 0; i < 4; ++i)
        d->u.vp[i] = (float)s->vp[i], d->u.mat_d[i] = d->u.mat_a[i] = d->u.ambient[i] = d->u.tfactor[i] = 1.0f;
    float jit[2];
    if (gfx_dlss_jitter(jit))
        memcpy(&d->u.pad0[0], &jit[0], 4), memcpy(&d->u.pad0[1], &jit[1], 4);
    memcpy(d->vp, s->vp, sizeof d->vp);
    view_proj(d->u.wvp, s);
    memcpy(d->u.wv, s->view, 64);
    memcpy(d->u.wvit, I, 64);
    d->pipe.write_mask = 0x7;
    d->pipe.blend = 1, d->pipe.src = 5 /* SRCALPHA */, d->pipe.dst = 6 /* INVSRCALPHA */, d->pipe.op = 1;
    d->depth.zenable = 1, d->depth.zwrite = 0, d->depth.zfunc = 4 /* LESSEQUAL */;
    d->cull = 1, d->fill = 3;
    d->prim = GFX_TRIANGLELIST;
    d->tex[0] = g.tex;
    d->samp[0] = (GfxSampler){ 1, 1, 1, 2, 2, 2, 1, 0, 0, 0, { 0, 0 }, 0 }; /* wrapped, linear, mipped */
}

/* the light on them: the scene's ambient and half its sun, times brightness */
static void light_of(const GfxScene* s, float* l)
{
    const float sun = s->sun_dir[3] != 0.0f ? 0.55f : 0.0f;
    for (int c = 0; c < 3; ++c)
        l[c] = clampf((s->ambient[c] + s->sun_color[c] * sun) * g.set.brightness, 0.0f, 2.0f);
}

/* where the camera is: the view's move taken back through its turn (a D3D view: its first rows the axes, its last the move) */
static void eye_of(const GfxScene* s, float* eye)
{
    const float* v = s->view;
    for (int j = 0; j < 3; ++j)
        eye[j] = -(v[12] * v[j * 4] + v[13] * v[j * 4 + 1] + v[14] * v[j * 4 + 2]);
}

/* how much of it shows: nothing where its flock came in from (B_FAR times the range), all of it inside the range, eased between;
 * in over two seconds as the flock comes; and out into the scene's fog over the far part of it, so a bird there is gone, not a
 * flat shape in the fog's colour against the sky */
static float bird_alpha(const BBird* b, const BFlock* f, const GfxScene* s, const float* eye)
{
    const float dx = b->x - s->focus[0], dz = b->z - s->focus[2], d = sqrtf(dx * dx + dz * dz);
    const float range = g.set.range, far = range * B_FAR;
    float a = smooth01((far - d) / (far - range)) * clampf(f->age / 2.0f, 0.0f, 1.0f) * g.fade;
    const float fs = s->fog[0], fe = s->fog[1];
    if (s->fog[2] != 0.0f && fe > fs)
    {
        const float ex = b->x - eye[0], ey = b->y - eye[1], ez = b->z - eye[2], de = sqrtf(ex * ex + ey * ey + ez * ez);
        a *= 1.0f - smooth01((de - (fs + (fe - fs) * 0.35f)) / ((fe - fs) * 0.6f));
    }
    return a;
}

/* its corners into v: its mesh at its wing beat, about its middle, sized and turned to its heading, pitch and bank */
static unsigned bird_corners(const BBird* b, const float* light, float alpha, BVert* v)
{
    static float p[B_MOST_POS * 3];
    blend(b->phase, p);
    const float cp = cosf(b->pitch), F[3] = { cosf(b->yaw) * cp, -sinf(b->pitch), sinf(b->yaw) * cp };
    float R0[3] = { -F[2], 0.0f, F[0] }; /* F x (0, -1, 0) */
    const float rl = sqrtf(R0[0] * R0[0] + R0[2] * R0[2]);
    R0[0] /= rl > 1e-6f ? rl : 1.0f, R0[2] /= rl > 1e-6f ? rl : 1.0f;
    const float U0[3] = { R0[1] * F[2] - R0[2] * F[1], R0[2] * F[0] - R0[0] * F[2], R0[0] * F[1] - R0[1] * F[0] };
    const float cb = cosf(b->bank), sb = sinf(b->bank);
    float U[3], R[3];
    for (int a = 0; a < 3; ++a)
        U[a] = U0[a] * cb + R0[a] * sb, R[a] = R0[a] * cb - U0[a] * sb;
    const BKind* k = &k_kinds[g.flock[b->flock].kind];
    for (unsigned i = 0; i < g.nverts; ++i)
    {
        const float* q = p + g.index[i] * 3u;
        const float lx = (q[0] - g.centre[0]) * b->size, ly = (q[1] - g.centre[1]) * b->size, lz = (q[2] - g.centre[2]) * b->size;
        BVert* o = &v[i];
        o->x = b->x + lx * F[0] - ly * U[0] + lz * R[0];
        o->y = b->y + lx * F[1] - ly * U[1] + lz * R[1];
        o->z = b->z + lx * F[2] - ly * U[2] + lz * R[2];
        const uint32_t c = g.argb[i];
        const float r = ((c >> 16) & 255) / 255.0f * k->tint[0] * light[0], gr = ((c >> 8) & 255) / 255.0f * k->tint[1] * light[1];
        const float bl = (c & 255) / 255.0f * k->tint[2] * light[2], a = (c >> 24) / 255.0f * alpha;
        o->c = (uint32_t)(clampf(a, 0, 1) * 255.0f) << 24 | (uint32_t)(clampf(r, 0, 1) * 255.0f) << 16 |
               (uint32_t)(clampf(gr, 0, 1) * 255.0f) << 8 | (uint32_t)(clampf(bl, 0, 1) * 255.0f);
        o->u = g.uv[i * 2], o->v = g.uv[i * 2 + 1];
    }
    return g.nverts;
}

static void draw_birds(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    static BVert v[B_CHUNK];
    static GfxDraw d;
    float light[3], eye[3];
    light_of(s, light);
    eye_of(s, eye);
    draw_state(&d, s);
    gfx_set_targets(color, 0, 0, depth);
    unsigned n = 0;
    for (unsigned i = 0; i < g.nbird; ++i)
    {
        const BBird* b = &g.bird[i];
        const float alpha = bird_alpha(b, &g.flock[b->flock], s, eye);
        if (alpha <= 0.01f)
            continue;
        if (n + g.nverts > B_CHUNK)
            d.data[0] = v, d.size[0] = n * (uint32_t)sizeof(BVert), d.count = n / 3, gfx_draw(&d), n = 0;
        n += bird_corners(b, light, alpha, v + n);
    }
    if (n)
        d.data[0] = v, d.size[0] = n * (uint32_t)sizeof(BVert), d.count = n / 3, gfx_draw(&d);
}

/* ---- when they come ---- */

/* the next flock: between birds.every's pins from now, times share (the first after a zone-in sooner) */
static void schedule(float share)
{
    g.next_at = g.now + pick(g.set.every) * share;
}

/* a flock asked for (birds_send), or one due: by day (or at night with birds.night), outdoors */
static void maybe_send(const GfxScene* s)
{
    const int night = s->night_clock > 0.6f && !g.set.night;
    if (g.want != -2 && !g.indoor)
    {
        flock_send(g.want == BIRDS_ANY ? pick_kind() : g.want, s->focus);
        g.want = -2;
        schedule(1.0f);
    }
    if (g.next_at <= 0.0)
        schedule(0.6f);
    if (g.now < g.next_at)
        return;
    schedule(1.0f);
    if (!g.indoor && !night)
        flock_send(pick_kind(), s->focus);
}

static void clear_sky(void)
{
    memset(g.flock, 0, sizeof g.flock);
    g.nbird = 0;
}

/* ---- the interface ---- */

void birds_configure(const BirdsSettings* in)
{
    BirdsSettings n = *in;
    n.range = clampf(n.range, 30.0f, 250.0f);
    n.brightness = clampf(n.brightness, 0.0f, 3.0f), n.swarm = clampf(n.swarm, 0.0f, 1.0f);
    for (int i = 0; i < 2; ++i)
    {
        n.every[i] = clampf(n.every[i], 5.0f, 900.0f);
        n.amount[i] = clampf(n.amount[i], 0.25f, 3.0f), n.size[i] = clampf(n.size[i], 0.25f, 4.0f);
        n.height[i] = clampf(n.height[i], 0.25f, 3.0f), n.speed[i] = clampf(n.speed[i], 0.25f, 3.0f);
    }
    if (n.every[0] != g.set.every[0] || n.every[1] != g.set.every[1])
        g.next_at = 0.0; /* the next one by the new times */
    g.set = n;
    if (!n.enabled)
        clear_sky();
}

void birds_set_model(const BirdsModel* m)
{
    model_free();
    clear_sky();
    if (m && !model_take(m))
    {
        rt_log("[recomp] birds: the bird the core read can't be drawn (%u poses, %u positions, %u corners, texture %ux%u)\n",
            m->nposes, m->npos, m->nverts, m->tex_w, m->tex_h);
        model_free();
    }
}

void birds_set_zone(int zone)
{
    if (zone == g.zone)
        return;
    g.zone = zone;
    clear_sky();
    g.next_at = 0.0;
}

int birds_send(int kind)
{
    if (!g.set.enabled || !g.nverts)
        return 0;
    if (g.indoor)
        return -1;
    g.want = kind >= 0 && kind < BIRDS_KINDS ? kind : BIRDS_ANY;
    return 1;
}

void birds_count(unsigned* birds, unsigned* flocks)
{
    unsigned n = 0;
    for (int i = 0; i < B_FLOCKS; ++i)
        n += g.flock[i].used;
    if (birds)
        *birds = g.nbird;
    if (flocks)
        *flocks = n;
}

void birds_device_lost(void)
{
    gfx_tex_destroy(g.tex), g.tex = NULL;
}

void birds_scene(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    if (!g.set.enabled || !g.nverts || !color || !depth || s->focus[3] == 0.0f)
        return;
    const uint64_t ns = gfx_now_ns();
    const float dt = g.last_ns ? clampf((float)((double)(ns - g.last_ns) * 1e-9), 0.0f, 0.1f) : 0.0f;
    g.last_ns = ns, g.now += dt;
    g.indoor = s->inside > 0.5f;
    g.fade = clampf(g.fade + (g.indoor ? -dt : dt), 0.0f, 1.0f);
    if (g.indoor && g.fade <= 0.0f)
        clear_sky();
    maybe_send(s);
    for (int i = 0; i < B_FLOCKS; ++i)
        if (g.flock[i].used)
            flock_step(i, dt, s->focus);
    for (unsigned i = 0; i < g.nbird; ++i)
        bird_step(&g.bird[i], dt);
    if (!g.nbird)
        return;
    if (!g.tex)
        tex_make();
    if (g.tex)
        draw_birds(color, depth, s);
}
