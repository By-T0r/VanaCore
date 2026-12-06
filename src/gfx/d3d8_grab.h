/* d3d8.c's take on the game's screen-grab particles ([graphics] effects.grab): an include unit of d3d8.c, after glow_draw and
 * before draw_packet. It uses that file's statics and is no file of its own.
 *
 * A spell's heat haze is drawn a particle at a time, as a pair of draws: the scene's picture under the particle copied into a
 * small target of the game's (256x256: a diamond some 40 by 25 pixels, one to one, blending off), then that target laid back
 * over the scene as a fan with its texture coordinates bent, blended by the vertices' alpha. Each pair changes the render
 * target twice and reads the scene's picture in between, so the GPU can never run two of them together. Valor Minuet has some
 * 31 of them a target: landing on 8, 248 pairs a frame for a second and a half, 3 ms of GPU and 3 of CPU on a laptop, and
 * 60 down to 30 frames a second for a player running several games on one card (Masi's report, 2026-12-03).
 *
 * Here the first draw is held, not drawn (grab_hold), and the fan is drawn twice from one copy of the scene (grab_copy: taken
 * once a frame, and again after GRAB_STALE other draws), no target changed (grab_fan): what the game's draw would add to each
 * pixel, then what it would take off.
 *   the game's:  dst = a * G + (1 - a) * dst    G: the scene at the bent place, through the fan's own stage (its vertex colour)
 *   these:       dst += a * max(G' - B', 0), then dst -= a * max(B' - G', 0)    G', B': the copy there, and at the pixel itself
 * The same picture where nothing was drawn since the copy (dst is B'). What was drawn since - the spell's other particles, the
 * hazes before this one - stays as it is under the particle rather than being bent with the rest, which a haze over a haze
 * comes to all the same, to the first order. Neither draw gives light, motion or a reflection (GfxDraw.screen_fx): a haze is
 * the picture behind it, moved.
 *
 * Anything else done with the small target while a grab is held (a draw into it that is no grab, a read that is no such fan)
 * draws the held one first, as the game had it (grab_flush). */
#pragma once

#define GRAB_VERTS 32  /* a fan's vertices at the most */
#define GRAB_STRIDE 36 /* its vertices as drawn here: position (3 floats), colour, the bent place (2), the pixel's own (3) */
#define GRAB_STALE 64  /* blended draws onto the scene before its copy is taken again: a haze laid from an old copy over a
                        * sprite drawn since would lay the edges of what the sprite covers onto it, faintly */

static struct
{
    int on;          /* [graphics] effects.grab (d3d8_set_grab) */
    int held;        /* a grab is held: d its draw, v its vertices */
    uint32_t into;   /* the texture it was to go into: the game's small target */
    uint32_t from;   /* the texture it reads: the target the particle then goes onto */
    uint32_t rt, ds; /* the surfaces bound for it (grab_flush) */
    GfxDraw d;
    uint8_t v[4 * 64];
    float m[6];      /* from a place in the small target (the fan's texture coordinates) to the one in `from` it would hold:
                      * u' = m0 u + m1 v + m2, v' = m3 u + m4 v + m5 */
    GfxTex* copy;    /* from's picture, copied (grab_copy) */
    uint32_t copy_of, copy_w, copy_h, copy_fmt;
    int fresh;       /* the copy is this frame's, and nothing solid was drawn onto `from` since */
    uint32_t since;  /* the game's other draws onto `from` since the copy: GRAB_STALE of them and it is taken again */
    int said;
} g_grab;

void d3d8_set_grab(int on) { g_grab.on = on != 0; }

/* vertex i's register r where the draw's streams have it (set_streams' cpu), NULL when it isn't there */
static const uint8_t* grab_at(const GfxDraw* d, int r, uint32_t i, uint32_t bytes)
{
    const GfxElem* e = &d->vs.el[r];
    if (!e->used || e->stream >= GFX_NSTREAMS || !d->cpu[e->stream])
        return NULL;
    const uint32_t at = i * (uint32_t)d->u.stride[e->stream] + (uint32_t)d->u.offset[r];
    return at + bytes <= d->cpu_size[e->stream] ? (const uint8_t*)d->cpu[e->stream] + at : NULL;
}

/* The grab's four corners (where in the small target, and the place in `from` each shows) as one map from the small target's
 * texture coordinates: 0 when they aren't one (three in a line, or the fourth off the others' plane). A corner at x lands on
 * the texel at x with today's pixel centres (GfxVsKey.centered), half a texel on with D3D8's. */
static int grab_map(const GfxDraw* d, const Obj* into, float m[6])
{
    float p[4][2], q[4][2];
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint8_t* at = grab_at(d, GFX_R_POSITION, i, 8);
        const uint8_t* uv = grab_at(d, GFX_R_TEXCOORD0, i, 8);
        if (!at || !uv)
            return 0;
        memcpy(p[i], at, 8), memcpy(q[i], uv, 8);
    }
    const float e1x = p[1][0] - p[0][0], e1y = p[1][1] - p[0][1], e2x = p[2][0] - p[0][0], e2y = p[2][1] - p[0][1];
    const float det = e1x * e2y - e1y * e2x;
    if (!(fabsf(det) > 1.0f))
        return 0;
    float a[2][2];
    for (int k = 0; k < 2; ++k)
    {
        const float f1 = q[1][k] - q[0][k], f2 = q[2][k] - q[0][k];
        a[k][0] = (f1 * e2y - f2 * e1y) / det, a[k][1] = (f2 * e1x - f1 * e2x) / det;
    }
    const float c = d->vs.centered ? 0.0f : 0.5f, w = (float)into->width, h = (float)into->height;
    for (int k = 0; k < 2; ++k)
    {
        const float dx = p[3][0] - p[0][0], dy = p[3][1] - p[0][1];
        if (fabsf(q[0][k] + a[k][0] * dx + a[k][1] * dy - q[3][k]) > 1.0e-4f)
            return 0;
        m[3 * k] = a[k][0] * w, m[3 * k + 1] = a[k][1] * h;
        m[3 * k + 2] = q[0][k] - a[k][0] * (p[0][0] + c) - a[k][1] * (p[0][1] + c);
    }
    return 1;
}

/* A grab: one quad of transformed vertices into a small target of the game's, the picture of a large one (another target) as
 * it is, no blending, no test. Held with its vertices, not drawn: 1. */
static int grab_hold(GfxDraw* d, const Obj* into, uint32_t nverts)
{
    const Obj* from = obj(g_dev.cur.tex[0]);
    const GfxElem* pe = &d->vs.el[GFX_R_POSITION];
    if (!d->vs.rhw || d->vs.prog || d->fs.prog || g_packed || d->pipe.blend || d->pipe.write_mask != 0xF || d->depth.zenable ||
        d->depth.stencil || (d->fs.alpha_func && d->fs.alpha_func != 8) || d->prim != GFX_TRIANGLESTRIP || d->count != 2 ||
        nverts != 4 || d->indices || d->fs.nstages != 1 || d->fs.st[0].cop != 2 || d->fs.st[0].ca1 != 2 /* the texture, alone */)
        return 0;
    if (!into || into->kind != O_TEXTURE || !(into->usage & USAGE_RENDERTARGET) || !d->small_rt || !into->width || !into->height)
        return 0;
    /* Not the game's 16x16 occlusion probes (the sun's and its flare's, the lanterns': lock_rect's): the same quad, but its
     * target is read back (CopyRects, a read-only lock), never laid over the scene, and no draw follows to flush a held
     * one. Held, the copy was never drawn, and the sun's probe - the one read for real - counted nothing: no sun and no
     * flare, in any zone, from 0.9.33 (found 2026-12-06). */
    if (into->width <= 16 && into->height <= 16)
        return 0;
    if (!from || from == into || from->kind != O_TEXTURE || !(from->usage & USAGE_RENDERTARGET) || !from->gpu ||
        d->tex[0] != from->gpu || from->width < 512 || from->height < 512)
        return 0;
    const uint32_t stride = pe->used && pe->stream < GFX_NSTREAMS ? (uint32_t)d->u.stride[pe->stream] : 0;
    if (!stride || stride * 4 > sizeof g_grab.v || pe->type != GFX_FLOAT4 || d->vs.el[GFX_R_TEXCOORD0].type != GFX_FLOAT2 ||
        !d->cpu[pe->stream] || d->cpu_size[pe->stream] < stride * 4)
        return 0;
    for (int r = 0; r < GFX_NREGS; ++r)
        if (d->vs.el[r].used && d->vs.el[r].stream != pe->stream)
            return 0;
    float m[6];
    if (!grab_map(d, into, m))
        return 0;
    if (!glow_draw(d)) /* (as draw_packet asks of every draw; a grab it would leave out is none of this file's) */
        return 0;
    const int st = pe->stream;
    g_grab.d = *d;
    memcpy(g_grab.v, d->cpu[st], stride * 4);
    g_grab.d.data[st] = g_grab.d.cpu[st] = g_grab.v, g_grab.d.size[st] = g_grab.d.cpu_size[st] = stride * 4;
    g_grab.d.buf[st] = NULL, g_grab.d.buf_off[st] = 0;
    memcpy(g_grab.m, m, sizeof m);
    g_grab.into = into->guest, g_grab.from = from->guest, g_grab.rt = g_dev.rt, g_grab.ds = g_dev.ds;
    g_grab.held = 1;
    if (g_cap)
        fprintf(g_cap, "  grab: held, not drawn (u %g %g %g, v %g %g %g)\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    return 1;
}

/* The held grab drawn after all, into its own target, as the game had it: something other than its fan wants the small
 * target's picture. The caller's targets are bound again by its own draw (apply_targets). */
static void grab_flush(void)
{
    g_grab.held = 0;
    const Obj* from = obj(g_grab.from);
    if (!obj(g_grab.rt) || !from || from->gpu != g_grab.d.tex[0])
        return;
    const uint32_t rt = g_dev.rt, ds = g_dev.ds;
    g_dev.rt = g_grab.rt, g_dev.ds = g_grab.ds;
    apply_targets();
    gfx_draw(&g_grab.d);
    g_dev.rt = rt, g_dev.ds = ds;
    if (g_cap)
        fprintf(g_cap, "  grab: the held one drawn first, into its target\n");
}

/* from's picture as it is now, in a texture of its own: copied once a frame, and again once something solid has been drawn
 * onto it since (grab_draw). 0 when there is none to read. */
static int grab_copy(const Obj* from)
{
    const uint32_t w = from->pw ? from->pw : from->width, h = from->ph ? from->ph : from->height;
    if (!g_grab.copy || g_grab.copy_w != w || g_grab.copy_h != h || g_grab.copy_fmt != from->format)
    {
        gfx_tex_destroy(g_grab.copy);
        g_grab.copy = gfx_tex_create(GFX_TEX_2D, from->format, w, h, 1, GFX_USE_SAMPLE);
        g_grab.copy_w = w, g_grab.copy_h = h, g_grab.copy_fmt = from->format, g_grab.fresh = 0;
    }
    if (!g_grab.copy)
        return 0;
    if (!g_grab.fresh || g_grab.copy_of != from->guest)
    {
        gfx_copy(from->gpu, 0, 0, 0, 0, w, h, g_grab.copy, 0, 0, 0, 0);
        g_grab.copy_of = from->guest, g_grab.fresh = 1, g_grab.since = 0;
        if (g_cap)
            fprintf(g_cap, "  grab: the scene copied (%ux%u)\n", w, h);
    }
    return 1;
}

/* a fan's one stage: its colour the texture's alone or times the vertices' (or the texture factor's), its alpha none of the
 * texture's - the small target's alpha isn't the scene's */
static int grab_stage(const GfxStage* st)
{
    const int tex1 = st->ca1 == 2, tex2 = st->ca2 == 2;
    const int plain1 = st->ca1 == 0 || st->ca1 == 1 || st->ca1 == 3, plain2 = st->ca2 == 0 || st->ca2 == 1 || st->ca2 == 3;
    const int colour = st->cop == 2 ? tex1 : st->cop >= 4 && st->cop <= 6 ? (tex1 && plain2) || (plain1 && tex2) : 0;
    const int a1 = (st->aa1 & 0xF) != 2, a2 = (st->aa2 & 0xF) != 2;
    const int alpha = st->aop <= 1 || (st->aop == 2 ? a1 : st->aop == 3 ? a2 : st->aop <= 6 ? a1 && a2 : 0);
    return colour && alpha;
}

/* The fan's vertices made again for the two draws (GRAB_STRIDE each): its positions and colours, the place in the copy each
 * would show (through the held grab's map), and its own place on the target - as the vertex function puts it there: the
 * viewport, the pixel centres' half a pixel and DLSS's step (gfx_hlsl.c gfx_hlsl_vs_return) - times its w with the w after it,
 * so it comes out the pixel's own whatever the fan's slant. 0 when a vertex can't be read. */
static int grab_vertices(const GfxDraw* d, const Obj* onto, uint32_t nverts, uint8_t* out)
{
    const float* M = d->u.wvp;
    float jit[2];
    memcpy(jit, d->u.pad0, sizeof jit);
    const float hw = d->u.vp[2] * 0.5f, hh = d->u.vp[3] * 0.5f;
    const float kx = d->u.vp[0] + 0.5f + (1.0f + jit[0]) * hw, ky = d->u.vp[1] + 0.5f + (1.0f - jit[1]) * hh;
    for (uint32_t i = 0; i < nverts; ++i)
    {
        const uint8_t* at = grab_at(d, GFX_R_POSITION, i, 12);
        const uint8_t* uv = grab_at(d, GFX_R_TEXCOORD0, i, 8);
        const uint8_t* col = grab_at(d, GFX_R_DIFFUSE, i, 4);
        if (!at || !uv)
            return 0;
        float p[3], t[2], o[5];
        uint32_t c = 0xFFFFFFFFu;
        memcpy(p, at, 12), memcpy(t, uv, 8);
        if (col)
            memcpy(&c, col, 4);
        const float cx = p[0] * M[0] + p[1] * M[4] + p[2] * M[8] + M[12], cy = p[0] * M[1] + p[1] * M[5] + p[2] * M[9] + M[13];
        const float cw = p[0] * M[3] + p[1] * M[7] + p[2] * M[11] + M[15];
        o[0] = g_grab.m[0] * t[0] + g_grab.m[1] * t[1] + g_grab.m[2], o[1] = g_grab.m[3] * t[0] + g_grab.m[4] * t[1] + g_grab.m[5];
        o[2] = (kx * cw + cx * hw) / (float)onto->width, o[3] = (ky * cw - cy * hh) / (float)onto->height, o[4] = cw;
        uint8_t* v = out + i * GRAB_STRIDE;
        memcpy(v, p, 12), memcpy(v + 12, &c, 4), memcpy(v + 16, o, 20);
    }
    return 1;
}

/* The held grab's fan: 3D onto the target the grab read, the small target its one texture, blended over by alpha. Drawn twice
 * from the copy, d made over for it (it is drawn no other way): 1. 0 when it is no such draw, or there is no copy. */
static int grab_fan(GfxDraw* d, const Obj* onto, uint32_t nverts)
{
    static const float I[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static uint8_t v[GRAB_VERTS * GRAB_STRIDE];
    if (d->vs.rhw || d->vs.prog || d->fs.prog || g_packed || d->vs.lighting || d->fs.fog || d->vs.fog_vertex || d->fs.specular_add ||
        d->fs.nmap || d->fs.water || d->water || !d->pipe.blend || d->pipe.src != 5 || d->pipe.dst != 6 || d->pipe.op != 1 ||
        d->indices || nverts < 3 || nverts > GRAB_VERTS || d->fs.nstages != 1 || d->vs.tci[0] || d->vs.ttf[0] || !grab_stage(&d->fs.st[0]))
        return 0;
    if (d->vs.el[GFX_R_POSITION].type != GFX_FLOAT3 || d->vs.el[GFX_R_TEXCOORD0].type != GFX_FLOAT2 ||
        (d->vs.el[GFX_R_DIFFUSE].used && d->vs.el[GFX_R_DIFFUSE].type != GFX_D3DCOLOR) || !onto->gpu || !onto->width || !onto->height)
        return 0;
    if (!grab_vertices(d, onto, nverts, v))
        return 0;
    apply_targets();
    if (!grab_copy(onto))
        return 0;
    memset(d->vs.el, 0, sizeof d->vs.el);
    memset(d->u.offset, 0, sizeof d->u.offset);
    for (int s = 0; s < GFX_NSTREAMS; ++s)
        d->data[s] = d->cpu[s] = NULL, d->size[s] = d->cpu_size[s] = 0, d->buf[s] = NULL, d->buf_off[s] = 0, d->u.stride[s] = 0;
    d->vs.el[GFX_R_POSITION] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d->vs.el[GFX_R_DIFFUSE] = (GfxElem){ 1, 0, GFX_D3DCOLOR, 0 };
    d->vs.el[GFX_R_TEXCOORD0] = (GfxElem){ 1, 0, GFX_FLOAT2, 0 };
    d->vs.el[GFX_R_TEXCOORD0 + 1] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d->u.offset[GFX_R_DIFFUSE] = 12, d->u.offset[GFX_R_TEXCOORD0] = 16, d->u.offset[GFX_R_TEXCOORD0 + 1] = 24;
    d->u.stride[0] = GRAB_STRIDE;
    d->data[0] = d->cpu[0] = v, d->size[0] = d->cpu_size[0] = nverts * GRAB_STRIDE;
    /* stage 1: the copy at the pixel's own place (its coordinates divided by their third), taken from stage 0's colour - or
     * that from it, for the second draw; the alpha stage 0's */
    d->vs.ntex = 2, d->vs.tci[1] = 1, d->vs.ttf[1] = 3 | 0x80;
    memcpy(d->u.texm[1], I, sizeof I);
    d->fs.nstages = 2;
    d->fs.st[0].tex = 1, d->fs.st[0].projected = 0, d->fs.st[0].ncoord = 2;
    d->fs.st[1] = (GfxStage){ 10 /* SUBTRACT */, 1 /* CURRENT */, 2 /* TEXTURE */, 1, 2 /* SELECTARG1 */, 1, 1, 1, 1, 1, 1, 3 };
    d->tex[0] = d->tex[1] = g_grab.copy;
    d->samp[0].addr_u = d->samp[0].addr_v = 3 /* CLAMP */, d->samp[0].mip = 0, d->samp[0].max_level = 0, d->samp[0].lod_cap = 0;
    d->samp[1] = d->samp[0];
    d->samp[1].mag = d->samp[1].min = 1; /* POINT: the texel under the pixel */
    d->pipe.dst = 2 /* ONE */, d->pipe.write_mask &= 7; /* (the target's alpha left as it is) */
    d->screen_fx = 1, d->overlay = 0, d->label = 0, d->caster = 0, d->el_lantern = d->el_early = 0, d->fx_wide = 0;
    gfx_draw(d); /* what it adds */
    d->fs.st[1].ca1 = 2, d->fs.st[1].ca2 = 1, d->pipe.op = 3 /* REVSUBTRACT */;
    gfx_draw(d); /* what it takes off */
    if (!g_grab.said)
        g_grab.said = 1, rt_log("[recomp] d3d8: a screen-grab particle (a %ux%u target's picture laid back over itself through a "
                                "small one) drawn from a copy of it, no target changed (effects.grab)\n", onto->width, onto->height);
    if (g_cap)
        fprintf(g_cap, "  grab: the fan drawn twice from the copy, the draw above not sent\n");
    return 1;
}

/* draw_packet's, for each of the game's draws just before its targets are bound: 1 when the draw is taken here (a grab held,
 * or its fan drawn from the copy) and draw_packet is to send nothing for it */
static int grab_draw(GfxDraw* d, uint32_t nverts)
{
    if (!g_grab.on && !g_grab.held)
        return 0;
    const Obj* rt = obj(g_dev.rt);
    const Obj* into = rt ? pixels_of(rt) : NULL;
    const uint32_t onto = into ? into->guest : 0;
    if (g_grab.held)
    {
        if (g_grab.on && onto == g_grab.from && g_dev.cur.tex[0] == g_grab.into && grab_fan(d, into, nverts))
            return 1;
        const Obj* small = obj(g_grab.into);
        int touches = !small || onto == g_grab.into;
        for (int i = 0; i < 8 && !touches; ++i)
            touches = d->tex[i] && d->tex[i] == small->gpu;
        if (touches)
        {
            if (g_grab.on && grab_hold(d, into, nverts)) /* the next particle's: the one held had its fan, or has none */
                return 1;
            grab_flush();
        }
    }
    else if (grab_hold(d, into, nverts))
        return 1;
    /* something solid onto the copied target, or enough that isn't: the next fan's copy is taken again */
    if (g_grab.fresh && onto == g_grab.copy_of && (!d->pipe.blend || d->depth.zwrite || ++g_grab.since >= GRAB_STALE))
        g_grab.fresh = 0;
    return 0;
}

/* at Present: a grab still held had no fan this frame, and the copy is the frame's */
static void grab_present(void) { g_grab.held = 0, g_grab.fresh = 0; }

/* d3d8_device_lost's */
static void grab_lost(void)
{
    gfx_tex_destroy(g_grab.copy);
    g_grab.copy = NULL, g_grab.held = 0, g_grab.fresh = 0;
}
