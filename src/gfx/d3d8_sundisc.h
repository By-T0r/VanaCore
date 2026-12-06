/* d3d8.c's sun disc ([graphics.effects] sun_disc, sun_disc_size, sun_disc_fade, sun_glow, sun_haze, sun_haze_size,
 * sun_haze_line, sun_haze_speed): an include unit of d3d8.c, before draw_packet. It uses that file's statics and is no file
 * of its own.
 *
 * The game's sun is a glow and a lens flare: a dish of 184 untextured triangles, 25 units across its radius, added onto the sky
 * 1000 units from the eye along the sun's light, through a view with no translation (moon_adjust has the two bodies'
 * distances; Bastok Markets' draw log, 2026-12-06), then its flare if the game's probe finds the sun in sight. There is no
 * disc: a sunset has a bright patch and nothing in it.
 *
 * Here a disc is drawn straight after that dish, at its place: a flat round of vertex colours turned square to the eye,
 * SUNDISC_DEGREES across at sun_disc_size 1 (the dish's own matrix is scaled up many times: a disc by it filled a third of
 * the sky even at 0.25, 2026-12-06), full to its inner ring and fading to nothing at its rim (sun_disc_fade of the
 * radius), in the game's own tint of the hour made as bright as it goes (sun_disc times it, to 2: past 1 the middle burns
 * out to white). It is laid over the sky and the glow, not added onto them (added, its edge was lost in the glow's white,
 * 2026-12-06), and the glow can be dimmed under it (sun_glow, sundisc_glow).
 *
 * Before it, two of light added onto the sky in the same tint, moving slowly (sun_haze_speed): a haze round the sun
 * (sun_haze, sun_haze_size times the disc's radius), its edge drifting in soft streaks, and a line of haze along the
 * horizon through it (sun_haze_line). Both grow as the sun nears the horizon (SUNDISC_LOW): the haze widens along it, and
 * the line is there only then - a sunset's band of light.
 *
 * They are draws as the game's is - draw(), so every renderer has them, tested against the world's depth (the hills hide
 * them) and under the game's cloud layers, which the game draws next and which cross them. The haze and the line are added
 * as the game's sun is, so VanaCore's clouds cover them too (sky_object); the disc, laid over, isn't taken by them. All sink
 * out as the sun goes under the horizon (over 3 degrees), where the game's own dish is still drawn. */
#pragma once

#define SUNDISC_ROWS 96                    /* the disc, in rows across it from the bottom (the heat shimmer's stripes run along them) */
#define SUNDISC_VERTS (SUNDISC_ROWS * 18)  /* a triangle list: a row's left edge, middle and right edge, two triangles each */
#define SUNDISC_STRIDE 16                  /* position (3 floats), colour */
#define SUNDISC_DEGREES 4.0f               /* across, at sun_disc_size 1 (the real sun is half a degree: lost on a screen) */
#define SUNDISC_FADE_MIN 0.04f             /* the least the rim fades over, of the radius: an edge with no steps in it */
#define SUNDISC_SINK 0.052f                /* the sine of how far under the horizon it is gone: 3 degrees */
#define SUNDISC_LOW 0.2079f                /* the sine of how high the sun is when the haze starts to grow: 12 degrees */
#define SUNDISC_NEAR 0.85f                 /* the haze and line, nearer than the dish (same size to the eye): the line's ends
                                            * reach far out to the side, and the scene's far plane is not much past the dish */

#define SUNHAZE_SEGS 96                                                     /* round the haze */
#define SUNHAZE_RINGS 6                                                     /* out from its middle */
#define SUNHAZE_VERTS (SUNHAZE_SEGS * 3 + (SUNHAZE_RINGS - 1) * SUNHAZE_SEGS * 6)
#define SUNLINE_COLS 64                                                     /* along the line */
#define SUNLINE_ROWS 4                                                      /* across it: 5 edges, its middle full */
#define SUNLINE_VERTS (SUNLINE_COLS * SUNLINE_ROWS * 6)
#define SUNLINE_LONG 0.47f                                                  /* half its length, as the tangent: 25 degrees */

static uint32_t g_sundisc_mem, g_sunhaze_mem, g_sunline_mem; /* their vertices, in guest memory (draw()'s) */
static int g_sundisc_busy;

/* a vertex at y, z (y along the horizon, z up from it), white with this alpha (0 to 1) */
static uint8_t* sundisc_point(uint8_t* at, float y, float z, float alpha)
{
    const float p[3] = { 0.0f, y, z };
    const uint32_t colour = 0x00FFFFFFu | ((uint32_t)(fminf(fmaxf(alpha, 0.0f), 1.0f) * 255.0f + 0.5f) << 24);
    memcpy(at, p, 12), memcpy(at + 12, &colour, 4);
    return at + SUNDISC_STRIDE;
}

/* How much of the disc's row at z (-1 its bottom, 1 its top) shows through the heat shimmer at time tau: stripes of the sky
 * through its lower half, more and wider the lower down, running down it slowly; heat (0 to 1) how much */
static float sundisc_stripe(float z, float heat, float tau)
{
    const float depth = (-0.1f - z) / 0.9f; /* 0 a little under the middle, 1 at the bottom */
    if (!(heat > 0.0f) || !(depth > 0.0f))
        return 1.0f;
    const float wave = 0.5f + 0.5f * sinf(6.2831853f * (4.5f * sqrtf(depth) + 0.25f * tau));
    const float cut = wave * wave * wave * wave;
    return 1.0f - heat * fminf(depth * 1.6f, 1.0f) * fminf(cut * (1.0f + depth), 1.0f);
}

/* ... and how far that row sways along the horizon, in the disc's radius: the heat's shimmer at its edge */
static float sundisc_sway(float z, float heat, float tau)
{
    const float depth = (-0.1f - z) / 0.9f;
    return heat > 0.0f && depth > 0.0f ? heat * 0.035f * fminf(depth * 1.6f, 1.0f) * sinf(17.0f * z + 1.3f * tau) : 0.0f;
}

/* the disc this frame, 1 across its radius, in rows: each full inside 1 - fade of the radius and fading to nothing at its
 * rim, the lower rows cut and swayed by the heat (heat 0, none); 0 with no memory for it */
static int sundisc_build(float fade, float heat, float tau)
{
    if (!g_sundisc_mem)
        g_sundisc_mem = gheap_alloc(SUNDISC_VERTS * SUNDISC_STRIDE, 1);
    if (!g_sundisc_mem)
        return 0;
    float x[SUNDISC_ROWS + 1][4], a[SUNDISC_ROWS + 1][4], zs[SUNDISC_ROWS + 1];
    for (int r = 0; r <= SUNDISC_ROWS; ++r)
    {
        const float z = 2.0f * (float)r / SUNDISC_ROWS - 1.0f;
        const float rim = sqrtf(fmaxf(1.0f - z * z, 0.0f));
        const float in = 1.0f - fade, inner = sqrtf(fmaxf(in * in - z * z, 0.0f));
        const float stripe = sundisc_stripe(z, heat, tau), sway = sundisc_sway(z, heat, tau);
        const float at[4] = { -rim, -inner, inner, rim };
        zs[r] = z;
        for (int k = 0; k < 4; ++k)
        {
            const float d = sqrtf(at[k] * at[k] + z * z);
            x[r][k] = at[k] + sway;
            a[r][k] = fminf(fmaxf((1.0f - d) / fade, 0.0f), 1.0f) * stripe;
        }
    }
    uint8_t* v = (uint8_t*)GUEST_PTR(g_sundisc_mem);
    for (int r = 0; r < SUNDISC_ROWS; ++r)
        for (int k = 0; k < 3; ++k)
        {
            v = sundisc_point(v, x[r][k], zs[r], a[r][k]);
            v = sundisc_point(v, x[r][k + 1], zs[r], a[r][k + 1]);
            v = sundisc_point(v, x[r + 1][k + 1], zs[r + 1], a[r + 1][k + 1]);
            v = sundisc_point(v, x[r][k], zs[r], a[r][k]);
            v = sundisc_point(v, x[r + 1][k + 1], zs[r + 1], a[r + 1][k + 1]);
            v = sundisc_point(v, x[r + 1][k], zs[r + 1], a[r + 1][k]);
        }
    return 1;
}

/* How much of the haze is at an angle round it and a way out (0 its middle, 1 its edge), at time tau: full in the middle,
 * fading out, its outer part drifting in streaks of light (three waves round it, each its own way and pace) and breathing */
static float sunhaze_alpha(float a, float t, float tau)
{
    const float streak = 0.55f + 0.25f * sinf(7.0f * a + 0.35f * tau) + 0.12f * sinf(13.0f * a - 0.5f * tau + 1.3f) +
                         0.08f * sinf(23.0f * a + 0.8f * tau + 4.1f);
    const float out = 1.0f - t;
    return out * out * (1.0f + t * (streak - 1.0f)) * (1.0f + 0.08f * sinf(0.7f * tau));
}

/* the haze this frame, 1 across its radius and wide along the horizon by wide: 0 with no memory for it */
static int sunhaze_build(float tau, float wide)
{
    if (!g_sunhaze_mem)
        g_sunhaze_mem = gheap_alloc(SUNHAZE_VERTS * SUNDISC_STRIDE, 1);
    if (!g_sunhaze_mem)
        return 0;
    static const float ring[SUNHAZE_RINGS] = { 0.06f, 0.16f, 0.32f, 0.55f, 0.8f, 1.0f };
    uint8_t* v = (uint8_t*)GUEST_PTR(g_sunhaze_mem);
    for (int i = 0; i < SUNHAZE_SEGS; ++i)
    {
        const float a = 6.2831853f * (float)i / SUNHAZE_SEGS, b = 6.2831853f * (float)(i + 1) / SUNHAZE_SEGS;
        const float ca = cosf(a) * wide, sa = sinf(a), cb = cosf(b) * wide, sb = sinf(b);
        v = sundisc_point(v, 0.0f, 0.0f, sunhaze_alpha(a, 0.0f, tau));
        v = sundisc_point(v, ring[0] * ca, ring[0] * sa, sunhaze_alpha(a, ring[0], tau));
        v = sundisc_point(v, ring[0] * cb, ring[0] * sb, sunhaze_alpha(b, ring[0], tau));
        for (int r = 1; r < SUNHAZE_RINGS; ++r)
        {
            const float p = ring[r - 1], q = ring[r];
            const float ap = sunhaze_alpha(a, p, tau), bp = sunhaze_alpha(b, p, tau);
            const float aq = sunhaze_alpha(a, q, tau), bq = sunhaze_alpha(b, q, tau);
            v = sundisc_point(v, p * ca, p * sa, ap);
            v = sundisc_point(v, q * ca, q * sa, aq);
            v = sundisc_point(v, q * cb, q * sb, bq);
            v = sundisc_point(v, p * ca, p * sa, ap);
            v = sundisc_point(v, q * cb, q * sb, bq);
            v = sundisc_point(v, p * cb, p * sb, bp);
        }
    }
    return 1;
}

/* the line along the horizon this frame: SUNLINE_LONG each way (as the tangent), tall across, at time tau; its light
 * strongest through the sun, thinning to its ends, with slow waves of light running along it */
static int sunline_build(float tau, float tall)
{
    if (!g_sunline_mem)
        g_sunline_mem = gheap_alloc(SUNLINE_VERTS * SUNDISC_STRIDE, 1);
    if (!g_sunline_mem)
        return 0;
    static const float edge[SUNLINE_ROWS + 1] = { -1.0f, -0.4f, 0.0f, 0.4f, 1.0f };
    static const float across[SUNLINE_ROWS + 1] = { 0.0f, 0.45f, 1.0f, 0.45f, 0.0f };
    float along[SUNLINE_COLS + 1];
    for (int c = 0; c <= SUNLINE_COLS; ++c)
    {
        const float x = 2.0f * (float)c / SUNLINE_COLS - 1.0f, ends = 1.0f - fabsf(x);
        along[c] = ends * sqrtf(ends) * (0.75f + 0.25f * sinf(9.0f * x - 0.4f * tau) * sinf(4.0f * x + 0.25f * tau + 1.0f));
    }
    uint8_t* v = (uint8_t*)GUEST_PTR(g_sunline_mem);
    for (int c = 0; c < SUNLINE_COLS; ++c)
    {
        const float y0 = (2.0f * (float)c / SUNLINE_COLS - 1.0f) * SUNLINE_LONG,
                    y1 = (2.0f * (float)(c + 1) / SUNLINE_COLS - 1.0f) * SUNLINE_LONG;
        for (int r = 0; r < SUNLINE_ROWS; ++r)
        {
            const float z0 = edge[r] * tall, z1 = edge[r + 1] * tall;
            const float a00 = along[c] * across[r], a10 = along[c + 1] * across[r];
            const float a01 = along[c] * across[r + 1], a11 = along[c + 1] * across[r + 1];
            v = sundisc_point(v, y0, z0, a00);
            v = sundisc_point(v, y1, z0, a10);
            v = sundisc_point(v, y1, z1, a11);
            v = sundisc_point(v, y0, z0, a00);
            v = sundisc_point(v, y1, z1, a11);
            v = sundisc_point(v, y0, z1, a01);
        }
    }
    return 1;
}

/* The game's sun dish, as it was just drawn: added onto the scene, untextured and unfogged, no depth written, placed 1000
 * units off through a view with no translation (the moon's models, 900 off, are textured). */
static int sundisc_is_sun(const GfxDraw* d, const State* s)
{
    if (d->vs.rhw || d->vs.prog || d->fs.prog || !d->pipe.blend || d->pipe.dst != 2 || d->pipe.op != 1 || d->depth.zwrite ||
        d->fs.fog || d->vs.fog_vertex || d->fs.st[0].tex)
        return 0;
    const float* V = s->xf[2];
    const float* W = s->xf[24];
    if (V[12] != 0.0f || V[13] != 0.0f || V[14] != 0.0f)
        return 0;
    const float r2 = W[12] * W[12] + W[13] * W[13] + W[14] * W[14];
    return r2 > 950.0f * 950.0f && r2 < 1050.0f * 1050.0f;
}

/* The sine of how high the sun is over the horizon: its place through the draw's own view, then back out of the scene's
 * camera (the world's up is -y); 1 (high) while the scene has no camera yet. */
static float sundisc_sine(const State* s)
{
    if (!g_scene.cam)
        return 1.0f;
    const float* V = s->xf[2];
    const float* W = s->xf[24];
    const float* C = g_scene.s.view;
    float p[3];
    for (int j = 0; j < 3; ++j)
        p[j] = W[12] * V[j] + W[13] * V[4 + j] + W[14] * V[8 + j];
    const float len = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (!(len > 0.0f))
        return 1.0f;
    return -(p[0] * C[4] + p[1] * C[5] + p[2] * C[6]) / len;
}

/* The world's down (its +y) in the space the dish is placed in: the scene camera's y row, back through the dish's own view
 * (its rotation; the dish's world may be the camera's space, not the world's). +y while the scene has no camera yet. */
static void sundisc_down(const State* s, float* g)
{
    g[0] = 0.0f, g[1] = 1.0f, g[2] = 0.0f;
    if (!g_scene.cam)
        return;
    const float* V = s->xf[2];
    const float* C = g_scene.s.view;
    float q[3];
    for (int k = 0; k < 3; ++k)
        q[k] = C[4] * V[k * 4] + C[5] * V[k * 4 + 1] + C[6] * V[k * 4 + 2];
    const float len = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
    if (len > 0.0f)
        g[0] = q[0] / len, g[1] = q[1] / len, g[2] = q[2] / len;
}

/* A world at the dish's place pulled to pull of the way (the eye is at the view's origin): its y and z square to the line
 * from the eye, y along the horizon and z up (g the world's down), as long as the tangent of radius (y as wide times that)
 * at that distance, its x along the line. 0 with the dish at the eye. */
static int sundisc_world(float* M, const float* W, const float* g, float radius, float wide, float pull)
{
    const float t[3] = { W[12] * pull, W[13] * pull, W[14] * pull };
    const float dist = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    if (!(dist > 0.0f))
        return 0;
    const float n[3] = { t[0] / dist, t[1] / dist, t[2] / dist };
    /* along the horizon: square to down and to the line (a sun straight overhead has no horizon: any way) */
    const int over = fabsf(n[0] * g[0] + n[1] * g[1] + n[2] * g[2]) > 0.99f;
    const float a[3] = { over ? 1.0f : g[0], over ? 0.0f : g[1], over ? 0.0f : g[2] };
    float u[3] = { a[1] * n[2] - a[2] * n[1], a[2] * n[0] - a[0] * n[2], a[0] * n[1] - a[1] * n[0] };
    const float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    for (int i = 0; i < 3; ++i)
        u[i] /= ul;
    float w[3] = { n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0] };
    if (w[0] * g[0] + w[1] * g[1] + w[2] * g[2] > 0.0f) /* z up: the heat's stripes are at the bottom */
        w[0] = -w[0], w[1] = -w[1], w[2] = -w[2];
    const float r = dist * radius;
    memset(M, 0, 64);
    for (int i = 0; i < 3; ++i)
        M[i] = n[i], M[4 + i] = u[i] * r * wide, M[8 + i] = w[i] * r, M[12 + i] = t[i];
    M[15] = 1.0f;
    return 1;
}

/* draw_build's, for the game's sun dish while there is a disc: its glow dimmed to sun_glow (1 as the game draws it, 0 none),
 * so the disc's edge can stand clear of it. Its colour only: the dish's alpha is its blend's (SRCALPHA). */
static void sundisc_glow(GfxDraw* d, const State* s)
{
    if (!(g_gfx_sun_disc > 0.0f) || g_gfx_sun_glow == 1.0f || g_sundisc_busy || !sundisc_is_sun(d, s))
        return;
    for (int i = 0; i < 3; ++i)
        d->u.tfactor[i] *= g_gfx_sun_glow;
}

/* the game's tint of the hour (tint: its TEXTUREFACTOR, as bright as it goes), times k, with this alpha, as a D3DCOLOR */
static uint32_t sundisc_colour(const float* tint, float k, float alpha)
{
    const float top = fmaxf(fmaxf(tint[0], tint[1]), tint[2]);
    uint32_t colour = (uint32_t)(fminf(fmaxf(alpha, 0.0f), 1.0f) * 255.0f + 0.5f) << 24;
    for (int i = 0; i < 3; ++i)
    {
        const float c = (top > 0.004f ? tint[i] / top : 1.0f) * k;
        colour |= (uint32_t)(fminf(fmaxf(c, 0.0f), 1.0f) * 255.0f + 0.5f) << (16 - 8 * i);
    }
    return colour;
}

/* One of the three: its vertices (mem, a triangle list) by the world M, in colour (the stage doubles it, MODULATE2X, and
 * takes its alpha times the vertices'), added onto the scene (dst ONE) or laid over it (INVSRCALPHA). The state is the
 * game's again after it. */
static void sundisc_draw(uint32_t mem, uint32_t verts, const float* M, uint32_t colour, uint32_t dst_blend)
{
    State* s = &g_dev.cur;
    const uint32_t vs = s->vs, tex0 = s->tex[0], cull = s->rs[22], src = s->rs[19], dst = s->rs[20], factor = s->rs[60], cop1 = s->tss[1][1];
    const uint32_t lit = s->rs[137], atest = s->rs[15];
    uint32_t st0[7];
    float world[16];
    memcpy(st0, s->tss[0], sizeof st0);
    memcpy(world, s->xf[24], 64);
    memcpy(s->xf[24], M, 64);
    s->rs[137] = 0; /* LIGHTING off: the vertices' own colours, and they have no normals */
    s->rs[15] = 0;  /* ALPHATESTENABLE off: the edges fade to nothing, and a test would cut them */
    s->vs = 0x042; /* XYZ | DIFFUSE */
    s->tex[0] = 0;
    s->tss[0][1] = 5 /* MODULATE2X */, s->tss[0][2] = 0 /* DIFFUSE */, s->tss[0][3] = 3 /* TFACTOR */;
    s->tss[0][4] = 4 /* MODULATE */, s->tss[0][5] = 0, s->tss[0][6] = 3;
    s->tss[1][1] = 1; /* stage 1 off */
    s->rs[19] = 5;    /* SRCALPHA */
    s->rs[20] = dst_blend;
    s->rs[22] = 1;    /* CULLMODE none: either side toward the eye */
    s->rs[60] = colour;
    draw(4 /* TRIANGLELIST */, verts / 3, 0, 0, 0, mem, SUNDISC_STRIDE);
    s->vs = vs, s->tex[0] = tex0, s->rs[22] = cull, s->rs[19] = src, s->rs[20] = dst, s->rs[60] = factor, s->tss[1][1] = cop1;
    s->rs[137] = lit, s->rs[15] = atest;
    memcpy(s->tss[0], st0, sizeof st0);
    memcpy(s->xf[24], world, 64);
}

/* draw_packet's, after a draw went out: the game's sun dish is followed by the haze, the line and the disc. They draw
 * again (draw(): d is the disc's after it), so it is called last. */
static void sundisc_after(const GfxDraw* d)
{
    const State* s = &g_dev.cur;
    if (!(g_gfx_sun_disc > 0.0f) || g_sundisc_busy || !sundisc_is_sun(d, s))
        return;
    const float sine = sundisc_sine(s);
    const float up = fminf(fmaxf((sine + SUNDISC_SINK) / SUNDISC_SINK, 0.0f), 1.0f);
    if (!(up > 0.0f))
        return;
    /* how near the horizon: 0 from SUNDISC_LOW up, 1 at it and under */
    const float low = 1.0f - fminf(fmaxf(sine / SUNDISC_LOW, 0.0f), 1.0f);
    const float tau = g_gfx_sun_haze_speed * (float)((double)(gfx_now_ns() % 3600000000000ull) / 1e9);
    const float radius = tanf(0.5f * SUNDISC_DEGREES * g_gfx_sun_disc_size * 0.017453293f);
    /* the game's tint of the hour (its TEXTUREFACTOR: d's is dimmed by sun_glow) */
    float tint[4];
    color4(tint, s->rs[60]);
    float M[16], down[3];
    sundisc_down(s, down);
    g_sundisc_busy = 1;
    /* the haze: wider along the horizon as the sun nears it, and stronger */
    const float haze = g_gfx_sun_haze * up * (0.35f + 0.65f * low);
    if (haze > 0.0f && sundisc_world(M, s->xf[24], down, radius * g_gfx_sun_haze_size, 1.0f + 0.8f * low, SUNDISC_NEAR) &&
        sunhaze_build(tau, 1.0f))
        sundisc_draw(g_sunhaze_mem, SUNHAZE_VERTS, M, sundisc_colour(tint, 0.5f * fminf(haze, 2.0f), 1.0f), 2 /* ONE */);
    /* the line along the horizon: only near it */
    const float line = g_gfx_sun_haze_line * up * low * low;
    if (line > 0.0f && sundisc_world(M, s->xf[24], down, 1.0f, 1.0f, SUNDISC_NEAR) &&
        sunline_build(tau, radius * fmaxf(0.6f, 0.35f * g_gfx_sun_haze_size)))
        sundisc_draw(g_sunline_mem, SUNLINE_VERTS, M, sundisc_colour(tint, 0.5f * fminf(line, 2.0f), 1.0f), 2 /* ONE */);
    /* the disc, over them: it fades by its alpha, never its colour - laid over the sky, a darker colour is a darker disc,
     * and setting (up) or dimmed under 1, it showed as a black one (2026-12-06) */
    uint32_t colour = 0;
    /* ... cut in stripes by the heat near the horizon (sun_shimmer) */
    const float heat = fminf(g_gfx_sun_shimmer, 1.0f) * low * low;
    const float fade = fmaxf(g_gfx_sun_disc_fade, SUNDISC_FADE_MIN);
    if (sundisc_world(M, s->xf[24], down, radius, 1.0f, 1.0f) && sundisc_build(fade, heat, tau))
    {
        colour = sundisc_colour(tint, 0.5f * fmaxf(g_gfx_sun_disc, 1.0f), fminf(g_gfx_sun_disc, 1.0f) * up);
        sundisc_draw(g_sundisc_mem, SUNDISC_VERTS, M, colour, 6 /* INVSRCALPHA */);
    }
    if (g_cap)
        fprintf(g_cap, "  sun disc: drawn after the sun above (%g degrees across, fade %g, colour %08x, %g of it over the "
                       "horizon, %g of the way down to it; haze %g, line %g, shimmer %g)\n",
            SUNDISC_DEGREES * g_gfx_sun_disc_size, fade, colour, up, low, haze, line, heat);
    g_sundisc_busy = 0;
}
