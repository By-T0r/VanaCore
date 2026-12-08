/* gfx_d3d12.c's, included once there (in its scope: g_mo, g_el, g_enc, g_mout, g_maskout, g_mo_*, pipeline, the ring): the redraws
 * kept and drawn together, the moving things' (mo_draw, mask_draw) and the light from the effects' (el_emit). Out of gfx_d3d12.c for
 * its length (tools\lint filelen) */
#pragma once

/* --- The moving things' redraws, drawn together ([graphics.effects] dlss_motion_batch) ----------------------------------
 * A redraw into the motion target (mo_encode) or the mask (mask_draw) was encoded just after its draw: the targets bound for it
 * and the scene's again after, its pipeline and the scene's in turn, its uniforms copied again - as dear as a draw of its own,
 * for each of a crowd's 1,300 character parts (6 ms of a 27 ms frame in a town's crowd, 2026-10-25). Each is kept instead
 * (mo_keep), with what its draw bound (g_enc), and they're drawn together (mo_flush): before the targets are read (dlss_run),
 * when the scene is done, at the frame's end, or before what they read changes - the depth they're tested against (another
 * target, a clear), a buffer or texture (its mo_batch: an upload, its end). Tested against the scene's finished depth, a moving
 * thing behind something drawn after it leaves no motion over that.
 * The light from the effects' redraws (el_emit) are kept the same way, into its target and its parts (el_redraw; mo_keep while
 * g_mob_el): each of the game's additive draws after the scene's effects was drawn again into them as it came, the targets bound
 * for it and the scene's again after - two switches of the target an effect, its uniforms and its vertices copied again, for each
 * of the 700 more draws a frame a boss's pulse made (a player's stats, 2026-12-07: 23 fps from 50, the GPU's time after the
 * effects 0.8 to 5.6 ms, the draws' encoding 4.4 to 8.9). The reflections' layer, drawn so till 2026-12-04, had cost the GPU
 * more in its switches than in its effects. Kept, they're tested against the scene's depth as it is when they're drawn: an
 * effect behind something the game drew after it gives no light over that, as the screen shows none of it there */
typedef struct MoRec
{
    ID3D12PipelineState* pso;
    GfxTex* ds;                    /* the depth it's tested against */
    GfxTex* tex[8];                /* the textures it samples, for their state */
    GfxBuf* buf[GFX_NSTREAMS + 1]; /* the buffers it reads where they are (the last: its indices), for their state */
    D3D12_GPU_VIRTUAL_ADDRESS vb[GFX_NSTREAMS], ub;
    D3D12_INDEX_BUFFER_VIEW ibv; /* BufferLocation 0: no indices */
    D3D12_VIEWPORT vp;
    uint32_t bind[16];
    uint32_t n, vstart;
    float sun[20]; /* the Sun buffer's: g_mo_m, then g_mo_f */
    uint8_t topo;  /* D3D12_PRIMITIVE_TOPOLOGY */
} MoRec;

static struct
{
    MoRec* r;
    uint32_t n, cap;
} g_mob[MOB_N]; /* by kind: the motion target's, the mask's, the light from the effects' target's and its parts' */

/* d's redraw (g_mout, g_maskout and the rest set as for draw_encode; g_mob_el for the light from the effects', g_rt its target)
 * kept for mo_flush: 1 when it's kept (or left out: its pipeline is still building, as draw_encode leaves it), 0 when it's to be
 * drawn now - a moving thing's with dlss_motion_batch 0, or its own draw wasn't the one gfx_draw just encoded */
static int mo_keep(const GfxDraw* d)
{
    if ((!g_mob_el && g_fxs.dlss_motion_batch == 0.0f) || g_enc.d != d)
        return 0;
    GfxTex* ds = depth_attachment();
    ID3D12PipelineState* p = pipeline(d, ds);
    if (!p)
    {
        gfx_prof_skip(GFX_SKIP_PIPELINE);
        return 1;
    }
    const int k = g_mob_el ? g_mob_el : g_maskout ? MOB_MASK : MOB_MOTION;
    if (g_mob[k].n == g_mob[k].cap)
    {
        const uint32_t cap = g_mob[k].cap ? g_mob[k].cap * 2 : 1024;
        MoRec* more = (MoRec*)realloc(g_mob[k].r, cap * sizeof(MoRec));
        if (!more)
            return 0;
        g_mob[k].r = more, g_mob[k].cap = cap;
    }
    MoRec* r = &g_mob[k].r[g_mob[k].n];
    r->pso = p, r->ds = ds;
    memcpy(r->tex, g_enc.tex, sizeof r->tex);
    memcpy(r->bind, g_enc.bind, sizeof r->bind);
    memcpy(r->vb, g_enc.vb, sizeof r->vb);
    r->ub = g_enc.ub, r->ibv = g_enc.ibv;
    memset(r->buf, 0, sizeof r->buf);
    /* a buffer of the game's: its copy in the ring when this frame's upload of it had what the draw reads (a character's,
     * rewritten between draws), else read where it is, and its next upload draws these first */
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        GfxBuf* b = d->buf[s];
        if (!b || r->vb[s] != b->gpu + d->buf_off[s])
            continue;
        const D3D12_GPU_VIRTUAL_ADDRESS up = buf_ring(b, d->buf_off[s], d->cpu_size[s]);
        if (up)
            r->vb[s] = up;
        else
            r->buf[s] = b, b->mo_batch = g_mob_id;
    }
    if (g_mout && g_mo_slot >= 0 && g_mo_slot < GFX_NSTREAMS && g_mo_va)
        r->vb[g_mo_slot] = g_mo_va; /* the frame before's positions (mo_draw) */
    r->n = vertex_count(d->prim, d->count), r->vstart = d->vertex_start;
    if (d->prim != GFX_TRIANGLEFAN && d->ibuf && r->ibv.BufferLocation)
    {
        const uint32_t ib = r->n * d->index_size;
        const D3D12_GPU_VIRTUAL_ADDRESS up = buf_ring(d->ibuf, d->ibuf_off, ib);
        if (up)
            r->ibv.BufferLocation = up, r->ibv.SizeInBytes = ib;
        else
            r->buf[GFX_NSTREAMS] = d->ibuf, d->ibuf->mo_batch = g_mob_id;
    }
    for (int i = 0; i < 8; ++i)
        if (r->tex[i])
            r->tex[i]->mo_batch = g_mob_id;
    if (ds)
        ds->mo_batch = g_mob_id;
    r->vp = viewport_for(d->vp);
    r->topo = (uint8_t)topology(d->prim);
    memcpy(r->sun, g_mo_m, sizeof g_mo_m), memcpy(r->sun + 16, g_mo_f, sizeof g_mo_f);
    g_mob[k].n++, g_mob_n++;
    return 1;
}

/* Kind k's target (mo_flush), put in its target state: its view and its size. 0: there's none */
static int mob_target(int k, D3D12_CPU_DESCRIPTOR_HANDLE* rtv, uint32_t* w, uint32_t* h)
{
    if (k == MOB_MOTION || k == MOB_MASK)
    {
        FxTex* t = k == MOB_MASK ? &g_mo.m : &g_mo.t;
        if (!t->res)
            return 0;
        fx_state(t, D3D12_RESOURCE_STATE_RENDER_TARGET);
        *rtv = heap_cpu(&g_rtv, t->rtv), *w = t->w, *h = t->h;
        return 1;
    }
    GfxTex* t = k == MOB_EMIT ? g_el.emit : g_el.part[k - MOB_PART0];
    if (!t || !t->res)
        return 0;
    tex_state(t, D3D12_RESOURCE_STATE_RENDER_TARGET);
    *rtv = target_view(t, 0, 0), *w = t->w, *h = t->h;
    return 1;
}

/* The redraws kept (mo_keep), drawn: the motion target's, the mask's, then the light from the effects' target's and its parts', each
 * bound once. timed: their time counts as the draws' encoding (not from within gfx_draw, which counts its own) */
static void mo_flush(int timed)
{
    if (!g_mob_n)
        return;
    const uint64_t t0 = timed && gfx_profiling ? gfx_now_ns() : 0;
    g_mob_n = 0, g_mob_id++; /* (first: what's marked with the batch drawn below asks for nothing more) */
    for (int k = 0; k < MOB_N; ++k)
    {
        D3D12_CPU_DESCRIPTOR_HANDLE rtv;
        uint32_t tw, th;
        if (!g_mob[k].n || !mob_target(k, &rtv, &tw, &th))
        {
            g_mob[k].n = 0;
            continue;
        }
        const char* what = k == MOB_MASK ? "the game's (again, into the moving things' mask, kept)"
            : k == MOB_MOTION ? "the game's (again, into the motion target, kept)" : "the game's (again, into the light from the effects, kept)";
        GfxTex* bound_ds = NULL;
        int bound = 0;
        for (uint32_t i = 0; i < g_mob[k].n; ++i)
        {
            const MoRec* r = &g_mob[k].r[i];
            mob_target(k, &rtv, &tw, &th);
            for (int j = 0; j < 8; ++j)
                if (r->tex[j])
                    tex_state(r->tex[j], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            for (int s = 0; s <= GFX_NSTREAMS; ++s)
                if (r->buf[s])
                    buf_state(r->buf[s], BUF_READ);
            if (r->ds)
                tex_state(r->ds, D3D12_RESOURCE_STATE_DEPTH_WRITE);
            ID3D12GraphicsCommandList* l = list();
            if (!bound || r->ds != bound_ds)
            {
                D3D12_CPU_DESCRIPTOR_HANDLE dsv;
                if (r->ds)
                    dsv = target_view(r->ds, 0, 0);
                ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &rtv, FALSE, r->ds ? &dsv : NULL);
                const D3D12_RECT sc = { 0, 0, (LONG)tw, (LONG)th };
                ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &sc);
                bound = 1, bound_ds = r->ds;
            }
            set_pso(r->pso);
            set_topology((D3D12_PRIMITIVE_TOPOLOGY)r->topo);
            if (memcmp(&r->vp, &g_drawn.vp, sizeof r->vp))
                ID3D12GraphicsCommandList_RSSetViewports(l, 1, &r->vp), g_drawn.vp = r->vp;
            if (memcmp(r->bind, g_drawn.bind, sizeof r->bind))
                ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, ROOT_BIND, 16, r->bind, 0), memcpy(g_drawn.bind, r->bind, sizeof r->bind);
            ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, ROOT_U, r->ub);
            ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, ROOT_SUN, 20, r->sun, 0);
            for (int s = 0; s < GFX_NSTREAMS; ++s)
                if (r->vb[s] != g_drawn.stream[s])
                    ID3D12GraphicsCommandList_SetGraphicsRootShaderResourceView(l, ROOT_STREAM0 + s, r->vb[s]), g_drawn.stream[s] = r->vb[s];
            DrawNote* dn = dred_draw(l, what, r->n);
            if (dn)
                dn->flags = r->ibv.BufferLocation ? DN_INDEXED : 0, dn->start = r->ibv.BufferLocation ? 0 : r->vstart;
            if (r->ibv.BufferLocation)
            {
                set_index_buffer(&r->ibv);
                ID3D12GraphicsCommandList_DrawIndexedInstanced(l, r->n, 1, 0, 0, 0);
            }
            else
                ID3D12GraphicsCommandList_DrawInstanced(l, r->n, 1, r->vstart, 0);
            if (++g_cmd_draws >= SPLIT_DRAWS) /* (as a long scene goes: the GPU working while the rest is encoded) */
                submit(0), bound = 0;
        }
        g_mob[k].n = 0;
    }
    g_targets_bound = 0; /* the target being drawn to, bound again for the next draw */
    if (t0)
        g_prof.draw_ns += gfx_now_ns() - t0;
}
