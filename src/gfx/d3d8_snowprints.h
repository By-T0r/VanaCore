/* The prints characters leave in VanaCore's settling snow, and the paths they wear in it ([graphics] weather.snow.prints,
 * weather.snow.paths; d3d8_snowfall.h): where a player, an NPC or a monster walks over the coat, each step presses a print
 * into it, which the snow fills in again over weather.snow.prints.fill seconds; and each step wears the snow under it a
 * little, so that where many go the coat grows thin and the ground shows through, until the snow has lain untrodden for
 * weather.snow.paths.fill seconds. Here the two maps and who walks; Direct3D 12's composite reads them where it lays the coat
 * (gfx_d3d12_snowprints_hlsl.h), so both show only where snow lies: none under a roof, none on bare ground. Direct3D 11 has
 * no coat and none of this runs there (gfx_scene_snow_prints says so).
 *   - a map (SpMap): n cells a side, the world laid over it as a torus (a cell is the world's cell & n - 1), so nothing moves
 *     as the camera does. The prints' is fine and small (SP_N cells of SP_CELL: 51 yalms, read within 24 of a point ahead of
 *     the camera, SP_AHEAD), the paths' coarse and wide (SPP_N of SPP_CELL: 128 yalms, read within 58), its coarseness the
 *     blur a path wants. A cell: red what it holds (a print's height about 128, or how worn from 0), green the tick it was
 *     last written at, blue the height it lies at (an eighth of a yalm, wrapped: a print under a bridge is none on the
 *     bridge), alpha which lap of the torus it is of (a cell written a map's width away is nobody's here). Nothing is faded
 *     on the CPU: the composite takes a cell's age from its tick, SP_LIFE ticks to the fill time; a few rows a frame are gone
 *     over for cells whose time has passed (sp_sweep), before the tick comes round;
 *   - a print is drawn into its map once, soft-edged (a sole pressed in, a low rim of what it pushed aside, each texel taken
 *     at four points), and only its square is uploaded. It keeps its depth a while and goes faster at the end (1 - t squared:
 *     "stayed longer, faded out slower");
 *   - a step's wear is a soft disc added to what the cells hold now (SP_TREAD of the whole, SP_TREAD_R yalms): one runner
 *     leaves next to nothing, a way a dozen have taken is bare. It fades evenly. Only a player's step wears: an NPC pacing
 *     its few yalms wore a bare strip of its own, and a monster, a pet or a trust wears none either (they leave prints);
 *   - who: each character near the player (g_chars) is followed from frame to frame by where it stands, as the coat's own
 *     follows them. Every stride walked (by its size) it leaves a print, left and right in turn, set to its side of the way
 *     it goes and turned out a little. Not from the model's feet: where a foot really lands isn't known here. Only what this
 *     game has seen walk: nothing of before the player came, or of beyond the 60 yalms characters are known within.
 * d3d8_snowfall.h includes this and calls snowprints_pass from snowfall_pass. It is no file of its own. */
#pragma once

#define SP_N 1024       /* the prints' map: cells a side (1 << SP_SHIFT) */
#define SP_SHIFT 10
#define SP_CELL 0.05f   /* ... yalms a cell: 51.2 yalms across */
#define SPP_N 512       /* the paths' map */
#define SPP_SHIFT 9
#define SPP_CELL 0.25f  /* ... 128 yalms across */
#define SP_FMT 21u      /* D3DFMT_A8R8G8B8: red what the cell holds, green its tick, blue the height it lies at, alpha its lap */
#define SP_LIFE 120     /* ticks a cell lasts: the fill time (under 256 less the sweep's round) */
#define SP_STAMPS 12    /* prints made a frame at most */
#define SP_STRIDE 0.75f /* yalms between a Hume-sized character's prints */
#define SP_AHEAD 14.0f  /* yalms along the camera's look to the middle of what the composite shows (snowfall_pass) */
#define SP_RIM 0.3f     /* how high the rim round a print stands, of its depth */
#define SP_TREAD 0.05f  /* how much a step wears the snow under it, of all the way to bare */
#define SP_TREAD_R 0.7f /* ... and how far round it, yalms */

typedef struct SpMap
{
    int n, shift;  /* cells a side, a power of two */
    float cell;    /* yalms a cell */
    uint32_t zero; /* red with nothing there: 128 the prints' (a height about it), 0 the paths' */
    int ease;      /* 1: a cell keeps what it holds a while and goes faster at the end (1 - t squared); 0 evenly */
    uint32_t* px;  /* the map as the texture holds it; none until somebody walks */
    GfxTex* tex;
    int whole;     /* the texture wants all of it (new, or the map made anew) */
    uint8_t row_used[SP_N];
    double clock;  /* in ticks */
    float owed;    /* rows the sweep owes */
    int row;       /* ... and its next */
} SpMap;
static SpMap g_sp_prints = { SP_N, SP_SHIFT, SP_CELL, 128u, 1 }, g_sp_paths = { SPP_N, SPP_SHIFT, SPP_CELL, 0u, 0 };

typedef struct
{
    float x, y, z; /* where it stood last frame (y the height) */
    float walked;  /* yalms since its last print */
    uint8_t side;  /* which foot is next */
} SpChar;

static struct
{
    uint64_t last_ns;
    int zone;
    SpChar who[256];
    int nwho;
    uint32_t made; /* prints made, for the watch */
    uint8_t player[256]; /* which of g_chars are players (d3d8_set_character_players): only they wear a path */
} g_sp;

void d3d8_set_character_players(const unsigned char* players, unsigned count)
{
    memset(g_sp.player, 0, sizeof g_sp.player);
    if (players && count)
        memcpy(g_sp.player, players, count < 256 ? count : 256);
}

static float sp_smooth(float a, float b, float x)
{
    const float t = x <= a ? 0.0f : x >= b ? 1.0f : (x - a) / (b - a);
    return t * t * (3.0f - 2.0f * t);
}

static uint32_t sp_lap(const SpMap* m, int ix, int iz) { return (uint32_t)(((ix >> m->shift) & 15) | (((iz >> m->shift) & 15) << 4)); }

/* what a cell holds now, in red's units about the map's zero: none of another lap's, less by its age */
static float sp_value(const SpMap* m, uint32_t t, uint32_t lap, unsigned tick)
{
    const unsigned age = (tick - ((t >> 8) & 255u)) & 255u;
    if ((t >> 24) != lap || age >= SP_LIFE)
        return 0.0f;
    const float a = (float)age / SP_LIFE;
    return ((float)((t >> 16) & 255u) - (float)m->zero) * (1.0f - (m->ease ? a * a : a));
}

static void sp_drop(SpMap* m)
{
    free(m->px), m->px = NULL;
}

/* the device lost (d3d8_device_lost): the textures made again from the maps */
static void snowprints_lost(void)
{
    gfx_tex_destroy(g_sp_prints.tex), g_sp_prints.tex = NULL, g_sp_prints.whole = 1;
    gfx_tex_destroy(g_sp_paths.tex), g_sp_paths.tex = NULL, g_sp_paths.whole = 1;
}

static int sp_make(SpMap* m)
{
    if (!m->px)
    {
        m->px = (uint32_t*)malloc((size_t)m->n * m->n * sizeof(uint32_t));
        if (!m->px)
            return 0;
        for (int i = 0; i < m->n * m->n; ++i)
            m->px[i] = m->zero << 16;
        memset(m->row_used, 0, sizeof m->row_used);
        m->whole = 1, m->owed = 0.0f, m->row = 0;
    }
    if (!m->tex)
        m->tex = gfx_tex_create(GFX_TEX_2D, SP_FMT, (uint32_t)m->n, (uint32_t)m->n, 1, GFX_USE_SAMPLE), m->whole = 1;
    return m->tex != NULL;
}

/* a square of a map to its texture, cut where it goes round the torus */
static void sp_upload(const SpMap* m, int x0, int z0, int w, int h)
{
    const int mx = x0 & (m->n - 1), mz = z0 & (m->n - 1);
    const int w0 = mx + w > m->n ? m->n - mx : w, h0 = mz + h > m->n ? m->n - mz : h;
    for (int part = 0; part < 4; ++part)
    {
        const int ax = (part & 1) ? 0 : mx, aw = (part & 1) ? w - w0 : w0, az = (part & 2) ? 0 : mz, ah = (part & 2) ? h - h0 : h0;
        if (aw > 0 && ah > 0)
            gfx_tex_upload_rect(m->tex, 0, 0, (uint32_t)ax, (uint32_t)az, (uint32_t)aw, (uint32_t)ah, m->px + (size_t)az * m->n + ax, (uint32_t)m->n * 4);
    }
}

/* a print's height at (u along the sole, v across it; yalms from its middle): -1 where the sole pressed, up to SP_RIM in the
 * rim round it, 0 beyond; *w how much of what lay there it takes the place of. a, b the sole's half length and half width */
static float sp_shape(float u, float v, float a, float b, float* w)
{
    v /= 1.0f + 0.22f * fminf(fmaxf(u / a, -1.5f), 1.5f); /* wider at the toes than at the heel */
    const float e = sqrtf(u * u / (a * a) + v * v / (b * b)), g = sqrtf(u * u / (a * a * a * a) + v * v / (b * b * b * b));
    const float d = e > 1e-3f ? (e - 1.0f) * e / g : -b; /* yalms outside the sole's edge, about */
    const float soft = 0.9f * b;
    *w = 1.0f - sp_smooth(1.0f * soft, 1.6f * soft, d);
    return SP_RIM * sp_smooth(0.0f, 0.45f * soft, d) * (1.0f - sp_smooth(0.45f * soft, 1.4f * soft, d)) - (1.0f - sp_smooth(-0.6f * soft, 0.15f * soft, d));
}

/* a print at (x, z), height y, the sole along (fx, fz), `s` times a Hume's, `depth` 0 to 1 */
static void sp_stamp(float x, float y, float z, float fx, float fz, float s, float depth, unsigned tick)
{
    SpMap* m = &g_sp_prints;
    const float a = 0.15f * s, b = 0.068f * s, reach = a + 1.8f * b + SP_CELL;
    const int x0 = (int)floorf((x - reach) / SP_CELL), x1 = (int)floorf((x + reach) / SP_CELL);
    const int z0 = (int)floorf((z - reach) / SP_CELL), z1 = (int)floorf((z + reach) / SP_CELL);
    const uint32_t low = ((tick & 255u) << 8) | (uint32_t)((int)floorf(y * 8.0f) & 255);
    for (int iz = z0; iz <= z1; ++iz)
    {
        m->row_used[iz & (SP_N - 1)] = 1;
        for (int ix = x0; ix <= x1; ++ix)
        {
            float h = 0.0f, w = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                const float dx = ((float)ix + 0.25f + 0.5f * (float)(k & 1)) * SP_CELL - x, dz = ((float)iz + 0.25f + 0.5f * (float)(k >> 1)) * SP_CELL - z;
                float wk;
                h += sp_shape(dx * fx + dz * fz, dz * fx - dx * fz, a, b, &wk), w += wk;
            }
            if (w <= 0.016f)
                continue;
            uint32_t* t = &m->px[(size_t)(iz & (SP_N - 1)) * SP_N + (ix & (SP_N - 1))];
            const uint32_t lap = sp_lap(m, ix, iz);
            const float was = sp_value(m, *t, lap, tick);
            const int v = 128 + (int)floorf(was + (h * 0.25f * 127.0f * depth - was) * (w * 0.25f) + 0.5f);
            *t = (lap << 24) | ((uint32_t)(v < 1 ? 1 : v > 255 ? 255 : v) << 16) | low;
        }
    }
    ++g_sp.made;
    if (!m->whole)
        sp_upload(m, x0, z0, x1 - x0 + 1, z1 - z0 + 1);
}

/* a step's wear round (x, z), height y: `amount` of the whole at its middle, falling off to r yalms */
static void sp_tread(float x, float y, float z, float r, float amount, unsigned tick)
{
    SpMap* m = &g_sp_paths;
    const int x0 = (int)floorf((x - r) / SPP_CELL), x1 = (int)floorf((x + r) / SPP_CELL);
    const int z0 = (int)floorf((z - r) / SPP_CELL), z1 = (int)floorf((z + r) / SPP_CELL);
    const uint32_t low = ((tick & 255u) << 8) | (uint32_t)((int)floorf(y * 8.0f) & 255);
    for (int iz = z0; iz <= z1; ++iz)
    {
        m->row_used[iz & (SPP_N - 1)] = 1;
        for (int ix = x0; ix <= x1; ++ix)
        {
            const float dx = ((float)ix + 0.5f) * SPP_CELL - x, dz = ((float)iz + 0.5f) * SPP_CELL - z;
            const float w = 1.0f - sp_smooth(0.3f * r, r, sqrtf(dx * dx + dz * dz));
            if (w <= 0.0f)
                continue;
            uint32_t* t = &m->px[(size_t)(iz & (SPP_N - 1)) * SPP_N + (ix & (SPP_N - 1))];
            const uint32_t lap = sp_lap(m, ix, iz);
            const int v = (int)floorf(sp_value(m, *t, lap, tick) + amount * 255.0f * w + 0.5f);
            *t = (lap << 24) | ((uint32_t)(v > 255 ? 255 : v) << 16) | low;
        }
    }
    if (!m->whole)
        sp_upload(m, x0, z0, x1 - x0 + 1, z1 - z0 + 1);
}

/* each character near the player moved on a frame: found again by where it stood (its place in the list is last frame's
 * nearly always; else the nearest of them within a yalm and a half), and each stride it has walked a print made (depth 0:
 * none) and, under a player, the snow worn (wear 0: not); tick, wtick the two maps' */
static void sp_walk(float depth, float wear, unsigned tick, unsigned wtick)
{
    static SpChar now[256];
    int n = 0, stamps = 0;
    for (unsigned i = 0; i < g_nchars; ++i)
    {
        const float* c = g_chars[i];
        if (c[3] < 0.0f) /* a fixture */
            continue;
        SpChar e = { c[0], c[1], c[2], 0.0f, (uint8_t)(i & 1) };
        const SpChar* p = NULL;
        float best = 1.5f * 1.5f;
        if (n < g_sp.nwho)
        {
            const float dx = g_sp.who[n].x - e.x, dz = g_sp.who[n].z - e.z, d = dx * dx + dz * dz;
            if (d < 0.25f)
                best = d, p = &g_sp.who[n];
        }
        for (int j = 0; !p && j < g_sp.nwho; ++j)
        {
            const float dx = g_sp.who[j].x - e.x, dz = g_sp.who[j].z - e.z, d = dx * dx + dz * dz;
            if (d < best)
                best = d, p = &g_sp.who[j];
        }
        if (p)
        {
            /* its feet against a Hume's, from its hitbox (a Tarutaru's 0.3, a Hume's 0.4, a Galka's 0.8; 0 not known) */
            const float hb = c[3] > 0.0f ? c[3] : 0.4f, s = hb < 0.4f ? fmaxf(hb / 0.4f, 0.6f) : fminf(1.0f + 0.9f * (hb - 0.4f), 2.5f);
            const float d = sqrtf(best), stride = SP_STRIDE * s;
            e.walked = p->walked + d, e.side = p->side;
            if (e.walked >= stride && d > 1e-4f)
            {
                e.walked = e.walked - stride < stride ? e.walked - stride : 0.0f;
                e.side ^= 1;
                if (stamps < SP_STAMPS && depth > 0.0f && sp_make(&g_sp_prints)) /* (a map is made at its first print) */
                {
                    /* to its side of the way it goes, the toes turned out a little */
                    const float gx = (e.x - p->x) / d, gz = (e.z - p->z) / d, sd = e.side ? 1.0f : -1.0f;
                    const float co = 0.9903f, si = 0.1392f * sd;
                    sp_stamp(e.x - gz * sd * 0.07f * s, e.y, e.z + gx * sd * 0.07f * s, gx * co - gz * si, gz * co + gx * si, s, depth, tick);
                }
                if (stamps < SP_STAMPS && wear > 0.0f && g_sp.player[i] && sp_make(&g_sp_paths))
                    sp_tread(e.x, e.y, e.z, SP_TREAD_R * fminf(s, 1.5f), wear, wtick);
                ++stamps;
            }
        }
        now[n++] = e;
    }
    memcpy(g_sp.who, now, sizeof(SpChar) * (size_t)n), g_sp.nwho = n;
}

/* `rows` of a map gone over: a cell whose time has passed, or another lap's (cx, cz the shown middle's cell: a cell is its
 * world's cell within half the map of it), is emptied, before its tick comes round and it shows again */
static void sp_sweep(SpMap* m, int rows, int cx, int cz, unsigned tick)
{
    const int n = m->n, bx = cx - n / 2, bz = cz - n / 2;
    for (; rows > 0; --rows, m->row = (m->row + 1) & (n - 1))
    {
        const int r = m->row;
        if (!m->row_used[r])
            continue;
        uint32_t* t = m->px + (size_t)r * n;
        const int iz = bz + ((r - bz) & (n - 1));
        int kept = 0, changed = 0;
        for (int c = 0; c < n; ++c)
        {
            if (((t[c] >> 16) & 255u) == m->zero)
                continue;
            const uint32_t lap = sp_lap(m, bx + ((c - bx) & (n - 1)), iz);
            if ((t[c] >> 24) == lap && ((tick - ((t[c] >> 8) & 255u)) & 255u) < SP_LIFE)
                kept = 1;
            else
                t[c] = (lap << 24) | (m->zero << 16), changed = 1;
        }
        m->row_used[r] = (uint8_t)kept;
        if (changed && !m->whole)
            gfx_tex_upload_rect(m->tex, 0, 0, 0, (uint32_t)r, (uint32_t)n, 1, t, (uint32_t)n * 4);
    }
}

/* a map's upkeep for the frame (dt seconds; `fill` seconds a cell lasts; (cx, cz) the shown middle): its sweep, and all of it
 * to a new texture. Returns the texture with anything in it, else NULL: the composite reads nine cells of a map handed
 * over at every pixel of snow near the camera */
static GfxTex* sp_keep(SpMap* m, float dt, float fill, float cx, float cz, unsigned tick)
{
    if (!m->px || !m->tex)
        return NULL; /* nobody has walked yet */
    m->owed += dt * (float)m->n / (0.4f * fill);
    const int rows = m->owed > 64.0f ? 64 : (int)m->owed;
    m->owed -= (float)rows;
    sp_sweep(m, rows, (int)floorf(cx / m->cell), (int)floorf(cz / m->cell), tick);
    if (m->whole)
    {
        for (int r = 0; r < m->n; r += 64) /* (in strips: 4 MB at once is more than the upload ring is asked for elsewhere) */
            gfx_tex_upload_rect(m->tex, 0, 0, 0, (uint32_t)r, (uint32_t)m->n, 64, m->px + (size_t)r * m->n, (uint32_t)m->n * 4);
        m->whole = 0;
    }
    return memchr(m->row_used, 1, (size_t)m->n) ? m->tex : NULL;
}

/* From snowfall_pass, each scene: the prints and the paths moved on and handed to the back end. (cx, cz) the middle of what
 * is shown, in the world; `world` how far the coat has built there, 0 none (and the maps are let go) */
static void snowprints_pass(float cx, float cz, float world)
{
    const uint64_t ns = gfx_now_ns();
    double dt = g_sp.last_ns ? (double)(ns - g_sp.last_ns) * 1e-9 : 0.0;
    g_sp.last_ns = ns;
    if (dt > 0.25 || g_rain_set.freeze)
        dt = 0.0;
    const float deep = saturate_f(g_wx_set.prints), worn = saturate_f(g_wx_set.paths);
    const int gone = g_rain_zone != g_sp.zone || !(world > 0.0f) || !(deep + worn > 0.0f) || !gfx_scene_snow_prints(NULL, NULL, NULL);
    if (gone || !(deep > 0.0f))
        sp_drop(&g_sp_prints);
    if (gone || !(worn > 0.0f))
        sp_drop(&g_sp_paths);
    if (gone)
    {
        g_sp.zone = g_rain_zone, g_sp.nwho = 0;
        return;
    }
    const float fill = fminf(fmaxf(g_wx_set.prints_fill, 5.0f), 3600.0f), wfill = fminf(fmaxf(g_wx_set.paths_fill, 30.0f), 7200.0f);
    g_sp_prints.clock += dt * SP_LIFE / fill, g_sp_paths.clock += dt * SP_LIFE / wfill;
    const unsigned tick = (unsigned)fmod(g_sp_prints.clock, 256.0), wtick = (unsigned)fmod(g_sp_paths.clock, 256.0);
    /* no print in a dusting, and nothing worn: the coat lies whole on level ground from about two thirds built (snow_lies) */
    const float built = sp_smooth(0.3f, 0.7f, world);
    sp_walk(deep * built, worn > 0.0f ? SP_TREAD * built : 0.0f, tick, wtick);
    GfxTex* prints = sp_keep(&g_sp_prints, (float)dt, fill, cx, cz, tick);
    GfxTex* paths = sp_keep(&g_sp_paths, (float)dt, wfill, cx, cz, wtick);
    const float at[5] = { cx, cz, (float)fmod(g_sp_prints.clock, 256.0), (float)fmod(g_sp_paths.clock, 256.0), worn };
    if (prints || paths)
        gfx_scene_snow_prints(prints, paths, at);
    gfx_watch_value("snow: prints made", (float)g_sp.made);
}
