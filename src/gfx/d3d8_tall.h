/* Extended trees ([graphics] trees.extend, core/tall_trees.cpp): the giant trees of a zone built for the game's near fog (the
 * Sanctuary of Zi'Tah's cedars, cut off flat 120 yalms up) drawn taller. VanaCore has the game draw such a tree again through
 * a matrix of its own, higher each time; meanwhile (d3d8_set_tall) only the triangles of its band (the mesh's own y, from y_lo
 * to y_hi: y counts down) are drawn, so each copy is a piece of the trunk, not the whole tree with its roots. With a shape
 * (sides), the band's vertices are moved onto a straight frustum: radius r_bot at y_bot to r_top at y_top, each corner at the
 * nearest of `sides` angles round from `phase`; so one copy's top is the next one's bottom exactly, no seam between them, and
 * r_top 0 is the trunk's point. The band's triangles are kept as buffers of their own (an index buffer, and with a shape a
 * vertex buffer of the moved vertices), one for each of the game's draws (the mesh's parts) and shape: the copies of every
 * tree share them, so the zone's batching ([graphics.effects] batch) sends them together. on 2: the game's whole draw, its
 * normals normalized (the tree's branches drawn again, smaller). d3d8.c includes this after draw's declaration; it is no file
 * of its own. */
#pragma once

static struct
{
    int on;
    float y_lo, y_hi;                 /* the band, in the mesh's own space */
    float y_bot, y_top, r_bot, r_top; /* its shape (sides 0: none, the game's vertices as they are) */
    int sides;
    float phase; /* radians */
} g_tall;

/* a band of one of the game's draws: its indices, the vertices they index, the band and its shape; and the buffers made of it */
typedef struct
{
    uint32_t ib, start, count, prim, vb, base, stride, size, off; /* off: the position's within a vertex */
    int32_t lo, hi, rb, rt, sides; /* the band and its radii in 1/64ths */
    uint32_t cut;   /* the band's index buffer (guest pointer), 0 none made: no triangle of it is in the band */
    uint32_t verts; /* with a shape: its vertex buffer, the band's vertices moved onto it */
    uint32_t tris;
} TallCut;

#define TALL_CUTS 64
static TallCut g_tall_cuts[TALL_CUTS];
static uint32_t g_tall_ncuts;

/* what tall_band changed of the device for a draw, put back by tall_undo */
static struct
{
    int set;
    uint32_t ib, base, stream, vb;
} g_tall_was;

void d3d8_set_tall(int on, float y_bot, float y_top, float r_bot, float r_top, int sides, float phase)
{
    const float slack = 0.5f; /* the band's triangles are those whose corners are all within it, this much either way */
    g_tall.on = on;
    g_tall.y_lo = (y_bot < y_top ? y_bot : y_top) - slack, g_tall.y_hi = (y_bot < y_top ? y_top : y_bot) + slack;
    g_tall.y_bot = y_bot, g_tall.y_top = y_top, g_tall.r_bot = r_bot, g_tall.r_top = r_top;
    g_tall.sides = sides, g_tall.phase = phase;
}

/* the cuts let go: a new zone's buffers can come at the old ones' addresses */
void d3d8_tall_forget(void)
{
    for (uint32_t i = 0; i < g_tall_ncuts; ++i)
    {
        if (g_tall_cuts[i].cut)
            obj_release(g_tall_cuts[i].cut);
        if (g_tall_cuts[i].verts)
            obj_release(g_tall_cuts[i].verts);
    }
    g_tall_ncuts = 0;
}

/* vertex i's y in the mesh's own space, or 1e30 past the buffer */
static float tall_y(const Obj* vb, uint32_t stride, uint32_t off, uint32_t i)
{
    const uint32_t at = i * stride + off + 4;
    return at + 4 <= vb->size ? u2f(rd32(vb->mem + at)) : 1e30f;
}

static uint32_t tall_index(const Obj* ib, uint32_t isize, uint32_t at)
{
    return isize == 4 ? rd32(ib->mem + at * 4) : (uint32_t) * (const uint16_t*)GUEST_PTR(ib->mem + at * 2);
}

/* a static buffer of the kind, `size` bytes, its memory to fill */
static Obj* tall_buffer(uint32_t* p, int kind, uint32_t size)
{
    *p = obj_new(kind);
    Obj* b = obj(*p);
    b->size = size, b->pool = 1;
    b->mem = gheap_alloc(size, 0);
    return b;
}

/* the kept vertices (vertex numbers, base added) copied whole, each position moved onto the band's shape */
static void tall_shape(TallCut* c, const Obj* vb, const uint32_t* keep, uint32_t n)
{
    Obj* b = tall_buffer(&c->verts, O_VB, n * c->stride);
    const float span = g_tall.y_top - g_tall.y_bot, step = 6.2831853f / (float)g_tall.sides;
    for (uint32_t i = 0; i < n; ++i)
    {
        const uint32_t from = (keep[i] + c->base) * c->stride, to = i * c->stride;
        memcpy(GUEST_PTR(b->mem + to), GUEST_PTR(vb->mem + from), c->stride);
        float* p = (float*)GUEST_PTR(b->mem + to + c->off);
        float f = span != 0.0f ? (p[1] - g_tall.y_bot) / span : 0.0f;
        f = f < 0.02f ? 0.0f : f > 0.98f ? 1.0f : f; /* a ring's own vertices exactly on it */
        const float r = g_tall.r_bot + (g_tall.r_top - g_tall.r_bot) * f;
        const float a = g_tall.phase + step * floorf((atan2f(p[2], p[0]) - g_tall.phase) / step + 0.5f);
        p[0] = r * cosf(a), p[1] = g_tall.y_bot + span * f, p[2] = r * sinf(a);
    }
    static_buffer_init(b);
}

/* the band's triangles of the draw (a list or a strip; from the index buffer ib, or with none, the vertices from c->start on: the
 * zone's meshes are DrawPrimitive's strips) as a list in a buffer of their own, of osize-byte indices: the game's vertices, or
 * with a shape (tall_shape) its own, in order */
static void tall_make(TallCut* c, const Obj* ib, const Obj* vb, uint32_t isize, uint32_t osize)
{
    const uint32_t off = c->off;
    const float lo = g_tall.y_lo, hi = g_tall.y_hi;
    const uint32_t n = c->count; /* triangles, a list's or a strip's */
    uint32_t* keep = (uint32_t*)malloc((size_t)n * 3 * sizeof *keep);
    if (!keep)
        return;
    uint32_t tris = 0;
    for (uint32_t t = 0; t < n; ++t)
    {
        const uint32_t at = c->prim == 4 ? c->start + t * 3 : c->start + t;
        if (ib && (at + 3) * isize > ib->size)
            break;
        uint32_t v[3] = { at, at + 1, at + 2 };
        if (ib)
            v[0] = tall_index(ib, isize, at), v[1] = tall_index(ib, isize, at + 1), v[2] = tall_index(ib, isize, at + 2);
        if (c->prim == 5 && (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]))
            continue; /* a strip's joining triangle */
        if (c->prim == 5 && (t & 1))
        {
            const uint32_t s = v[1];
            v[1] = v[2], v[2] = s; /* the strip's odd triangles turn the other way */
        }
        int in = 1;
        for (int k = 0; k < 3 && in; ++k)
        {
            const float y = tall_y(vb, c->stride, off, v[k] + c->base);
            in = y >= lo && y <= hi && (v[k] + c->base + 1) * c->stride <= vb->size;
        }
        if (!in)
            continue;
        memcpy(keep + tris * 3, v, sizeof v);
        tris++;
    }
    c->tris = tris;
    if (tris)
    {
        if (c->sides)
            tall_shape(c, vb, keep, tris * 3);
        Obj* b = tall_buffer(&c->cut, O_IB, tris * 3 * osize);
        b->format = osize == 4 ? FMT_INDEX32 : FMT_INDEX16;
        for (uint32_t i = 0; i < tris * 3; ++i)
        {
            const uint32_t x = c->sides ? i : keep[i];
            if (osize == 4)
                wr32(b->mem + i * 4, x);
            else
                *(uint16_t*)GUEST_PTR(b->mem + i * 2) = (uint16_t)x;
        }
        static_buffer_init(b);
    }
    free(keep);
}

/* the draw's one stream: its position's, and every other element's too (a shape's vertices are copied whole); else -1 */
static int tall_stream(const GfxDraw* d)
{
    const int st = d->vs.el[GFX_R_POSITION].stream;
    for (int r = 0; r < GFX_NREGS; ++r)
        if (d->vs.el[r].used && d->vs.el[r].stream != st)
            return -1;
    return st < NSTREAMS ? st : -1;
}

/* the cut of the draw for the band and shape (`key`: all but the buffers made), made if there's none yet */
static TallCut* tall_find(const TallCut* key, const Obj* ib, const Obj* vb, uint32_t isize, uint32_t osize)
{
    for (uint32_t i = 0; i < g_tall_ncuts; ++i)
    {
        const TallCut* t = &g_tall_cuts[i];
        if (t->ib == key->ib && t->start == key->start && t->count == key->count && t->prim == key->prim && t->vb == key->vb &&
            t->base == key->base && t->off == key->off && t->stride == key->stride && t->size == key->size &&
            t->lo == key->lo && t->hi == key->hi && t->rb == key->rb && t->rt == key->rt && t->sides == key->sides)
            return &g_tall_cuts[i];
    }
    if (g_tall_ncuts == TALL_CUTS)
        d3d8_tall_forget();
    TallCut* c = &g_tall_cuts[g_tall_ncuts++];
    *c = *key;
    tall_make(c, ib, vb, isize, osize);
    return c;
}

/* A draw of the game's while a tree's copy is drawn (draw_packet, once the draw is built: its position element known, the fixed
 * function's or a vertex shader's): 0 when nothing of it is drawn; else 1, with its primitive, count and indices now the band's
 * list, and the device's index buffer the band's - with a shape its stream the band's vertices too - and for a draw with no
 * indices (DrawPrimitive's: the zone's meshes are strips of their buffers, Zi'Tah's cedars among them) its base vertex 0, the
 * band's indices being the buffer's own vertices. tall_undo puts the game's back. Only the game's buffers, not ...UP's;
 * normals normalized, as each copy is scaled */
static int tall_band(GfxDraw* d, uint32_t* prim, uint32_t* count, uint32_t start, uint32_t* indices, uint32_t* index_size,
                     uint32_t up_data)
{
    const State* s = &g_dev.cur;
    const Obj* ib = *indices ? obj(s->ib) : NULL;
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    const int st = tall_stream(d);
    const Obj* vb = e->used && st >= 0 ? obj(s->stream[st]) : NULL;
    if (up_data || (*indices && (!ib || !ib->mem || *indices < ib->mem)) || !vb || !vb->mem || e->type != GFX_FLOAT3 ||
        (*prim != 4 && *prim != 5) || !s->stride[st])
        return 0;
    TallCut key;
    memset(&key, 0, sizeof key);
    key.ib = ib ? s->ib : 0, key.start = ib ? (*indices - ib->mem) / *index_size : start, key.count = *count, key.prim = *prim;
    key.vb = s->stream[st], key.base = ib ? s->base_vertex : 0, key.stride = s->stride[st], key.size = vb->size;
    key.off = (uint32_t)d->u.offset[GFX_R_POSITION];
    key.lo = (int32_t)floorf(g_tall.y_lo * 64.0f), key.hi = (int32_t)floorf(g_tall.y_hi * 64.0f), key.sides = g_tall.sides;
    key.rb = key.sides ? (int32_t)floorf(g_tall.r_bot * 64.0f) : 0, key.rt = key.sides ? (int32_t)floorf(g_tall.r_top * 64.0f) : 0;
    const uint32_t osize = ib && !g_tall.sides ? *index_size : 4;
    const TallCut* c = tall_find(&key, ib, vb, ib ? *index_size : 0, osize);
    const Obj* cut = obj(c->cut);
    if (!cut || !c->tris || (c->sides && !c->verts))
        return 0;
    if (!g_tall_was.set)
    {
        g_tall_was.set = 1, g_tall_was.ib = s->ib, g_tall_was.base = s->base_vertex;
        g_tall_was.stream = (uint32_t)st, g_tall_was.vb = s->stream[st];
    }
    g_dev.cur.ib = c->cut;
    if (!ib || c->sides)
        g_dev.cur.base_vertex = 0;
    if (c->sides)
        g_dev.cur.stream[st] = c->verts;
    *prim = 4, *count = c->tris, *indices = cut->mem, *index_size = osize;
    d->vs.normalize = 1;
    return 1;
}

/* DrawPrimitive's and DrawIndexedPrimitive's, after the draw: the game's buffers back, if a tree's copy took their place */
static void tall_undo(void)
{
    if (!g_tall_was.set)
        return;
    g_dev.cur.ib = g_tall_was.ib, g_dev.cur.base_vertex = g_tall_was.base;
    g_dev.cur.stream[g_tall_was.stream] = g_tall_was.vb;
    g_tall_was.set = 0;
}

/* draw_packet's: 0 when nothing of the draw is drawn. While a giant tree's copy is drawn the draw is made its band
 * (tall_band), `n` its vertices (a triangle list's); while its branches are, the draw is as it is, normals normalized */
static int tall_keep(GfxDraw* d, uint32_t* prim, uint32_t* count, uint32_t start, uint32_t* indices, uint32_t* index_size,
                     uint32_t up_data, uint32_t* n)
{
    if (!g_tall.on)
        return 1;
    if (g_tall.on == 2)
    {
        d->vs.normalize = 1;
        return 1;
    }
    if (!tall_band(d, prim, count, start, indices, index_size, up_data))
        return 0;
    *n = *count * 3;
    return 1;
}
