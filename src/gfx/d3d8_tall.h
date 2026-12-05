/* Extended trees ([graphics] trees.extend, core/tall_trees.cpp): the giant trees of a zone built for the game's near fog (the
 * Sanctuary of Zi'Tah's cedars, cut off flat 120 yalms up) drawn taller. VanaCore has the game draw such a tree again through
 * a matrix of its own, smaller and higher each time; meanwhile (d3d8_set_tall) only the triangles of its band (the mesh's own
 * y, from y_lo to y_hi: y counts down) are drawn, so each copy is the top of the trunk, not the whole tree with its roots. The
 * band's triangles are kept as an index buffer of their own, one for each of the game's draws (the mesh's parts): the copies of
 * every tree share it, so the zone's batching ([graphics.effects] batch) sends them together. d3d8.c includes this after
 * draw's declaration; it is no file of its own. */
#pragma once

static struct
{
    int on;
    float y_lo, y_hi; /* the band, in the mesh's own space */
} g_tall;

/* a band of one of the game's draws: its indices, the vertices they index, the band; and the index buffer made of it */
typedef struct
{
    uint32_t ib, start, count, prim, vb, base, stride, size, off; /* off: the position's within a vertex */
    int32_t lo, hi; /* the band in 1/64ths */
    uint32_t cut;   /* the band's index buffer (guest pointer), 0 none made: no triangle of it is in the band */
    uint32_t tris;
} TallCut;

#define TALL_CUTS 64
static TallCut g_tall_cuts[TALL_CUTS];
static uint32_t g_tall_ncuts;

void d3d8_set_tall(int on, float y_lo, float y_hi)
{
    g_tall.on = on != 0, g_tall.y_lo = y_lo, g_tall.y_hi = y_hi;
}

/* the cuts let go: a new zone's buffers can come at the old ones' addresses */
void d3d8_tall_forget(void)
{
    for (uint32_t i = 0; i < g_tall_ncuts; ++i)
        if (g_tall_cuts[i].cut)
            obj_release(g_tall_cuts[i].cut);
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

/* the band's triangles of the draw (a list or a strip) as a list in a buffer of their own */
static void tall_make(TallCut* c, const Obj* ib, const Obj* vb, uint32_t isize)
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
        if ((at + 3) * isize > ib->size)
            break;
        uint32_t v[3] = { tall_index(ib, isize, at), tall_index(ib, isize, at + 1), tall_index(ib, isize, at + 2) };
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
            in = y >= lo && y <= hi;
        }
        if (!in)
            continue;
        memcpy(keep + tris * 3, v, sizeof v);
        tris++;
    }
    c->tris = tris;
    if (tris)
    {
        c->cut = obj_new(O_IB);
        Obj* b = obj(c->cut);
        b->size = tris * 3 * isize, b->format = isize == 4 ? FMT_INDEX32 : FMT_INDEX16, b->pool = 1;
        b->mem = gheap_alloc(b->size, 0);
        for (uint32_t i = 0; i < tris * 3; ++i)
            if (isize == 4)
                wr32(b->mem + i * 4, keep[i]);
            else
                *(uint16_t*)GUEST_PTR(b->mem + i * 2) = (uint16_t)keep[i];
        static_buffer_init(b);
    }
    free(keep);
}

/* A draw of the game's while a tree's copy is drawn (draw_packet, once the draw is built: its position element known, the fixed
 * function's or a vertex shader's): 0 when nothing of it is drawn; else 1, with its primitive, count and indices now the band's
 * list, and the device's index buffer the band's (DrawIndexedPrimitive puts the game's back). Only the indexed draws of the game's
 * buffers; normals normalized, as each copy is smaller (its inverse transpose larger) */
static int tall_band(GfxDraw* d, uint32_t* prim, uint32_t* count, uint32_t* indices, uint32_t index_size, uint32_t up_data)
{
    const State* s = &g_dev.cur;
    const Obj* ib = obj(s->ib);
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    const Obj* vb = e->used && e->stream < NSTREAMS ? obj(s->stream[e->stream]) : NULL;
    if (up_data || !*indices || !ib || !ib->mem || *indices < ib->mem || !vb || !vb->mem || e->type != GFX_FLOAT3 ||
        (*prim != 4 && *prim != 5) || !s->stride[e->stream])
        return 0;
    const uint32_t stride = s->stride[e->stream], off = (uint32_t)d->u.offset[GFX_R_POSITION];
    const uint32_t start = (*indices - ib->mem) / index_size;
    const int32_t lo = (int32_t)floorf(g_tall.y_lo * 64.0f), hi = (int32_t)floorf(g_tall.y_hi * 64.0f);
    TallCut* c = NULL;
    for (uint32_t i = 0; i < g_tall_ncuts && !c; ++i)
    {
        TallCut* t = &g_tall_cuts[i];
        if (t->ib == s->ib && t->start == start && t->count == *count && t->prim == *prim && t->vb == s->stream[e->stream] &&
            t->base == s->base_vertex && t->off == off && t->stride == stride && t->size == vb->size && t->lo == lo && t->hi == hi)
            c = t;
    }
    if (!c)
    {
        if (g_tall_ncuts == TALL_CUTS)
            d3d8_tall_forget();
        c = &g_tall_cuts[g_tall_ncuts++];
        memset(c, 0, sizeof *c);
        c->ib = s->ib, c->start = start, c->count = *count, c->prim = *prim, c->vb = s->stream[e->stream];
        c->base = s->base_vertex, c->off = off, c->stride = stride, c->size = vb->size, c->lo = lo, c->hi = hi;
        tall_make(c, ib, vb, index_size);
    }
    const Obj* cut = obj(c->cut);
    if (!cut || !c->tris)
        return 0;
    g_dev.cur.ib = c->cut;
    *prim = 4, *count = c->tris, *indices = cut->mem;
    d->vs.normalize = 1;
    return 1;
}

/* draw_packet's: 0 when nothing of the draw is drawn. While a giant tree's copy is drawn the draw is made its band
 * (tall_band), `n` its vertices (a triangle list's) */
static int tall_keep(GfxDraw* d, uint32_t* prim, uint32_t* count, uint32_t* indices, uint32_t index_size, uint32_t up_data,
                     uint32_t* n)
{
    if (!g_tall.on)
        return 1;
    if (!tall_band(d, prim, count, indices, index_size, up_data))
        return 0;
    *n = *count * 3;
    return 1;
}
