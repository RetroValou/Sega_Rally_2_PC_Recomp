/* d3d/surfaces.c — surfaces: pixel conversions, textures (converted to RGBA, uploaded),
 * the render target the game writes.
 * Part of d3d.c, included there in its place (one translation unit: d3d.c's
 * static state is shared); never compiled alone. */

/* ---- pixel conversions ----
 * The same values as d3d_channel / d3d_pack (d3d_math.h), per pixel without
 * their bit counting: a table of the 65 536 values for a 16-bit format
 * (built once per format with d3d_channel), and XRGB 8888 (the back buffer,
 * locked every frame) by its bytes: an 8-bit channel is itself both ways. */
static int xrgb8888(uint32_t rm, uint32_t gm, uint32_t bm)
{
    return rm == 0xff0000u && gm == 0xff00u && bm == 0xffu;
}

/* a cache of four tables; each converting job has its own (tex_job, write_job),
 * both on the render thread when the platform has one */
typedef struct { struct { uint32_t m[4]; uint32_t *rgba; } e[4]; int next; } lut_cache;

static const uint32_t *lut16_in(lut_cache *c, uint32_t rm, uint32_t gm, uint32_t bm, uint32_t am)
{
    for (int i = 0; i < 4; i++)
        if (c->e[i].rgba && c->e[i].m[0] == rm && c->e[i].m[1] == gm && c->e[i].m[2] == bm && c->e[i].m[3] == am)
            return c->e[i].rgba;
    int i = c->next++ & 3;
    uint32_t *l = c->e[i].rgba ? c->e[i].rgba : (uint32_t *)malloc(65536 * sizeof *l);
    if (!l)
        return NULL;
    for (uint32_t px = 0; px < 65536; px++)            /* bytes R, G, B, A in memory */
        l[px] = d3d_channel(px, rm) | d3d_channel(px, gm) << 8 | d3d_channel(px, bm) << 16 | d3d_channel(px, am) << 24;
    c->e[i].m[0] = rm, c->e[i].m[1] = gm, c->e[i].m[2] = bm, c->e[i].m[3] = am, c->e[i].rgba = l;
    return l;
}

/* ---- textures ---- */
/* A texture's texels converted to RGBA8 and uploaded where the picture calls
 * are carried out (hal_gfx_job: the render thread when the platform has one,
 * in order with the draws; else now): the game's thread gives out the id and
 * copies the raw rows. The conversion is the one it did itself before,
 * with the render thread's own 16-bit tables. */
typedef struct { int32_t id; uint32_t w, h, bpp, pitch, rm, gm, bm, am, ck, lo, hi; } tex_hdr;

static void tex_job(const void *data)
{
    /* the RGBA8 texels, grown to the largest texture seen (was a fixed 16 MB
     * array for the 2048x2048 limit: memory the Vita's game never uses) */
    static uint8_t *rgba;
    static size_t rgba_cap;
    static lut_cache luts;
    const tex_hdr *j = (const tex_hdr *)data;
    size_t need = (size_t)j->w * j->h * 4;
    if (need > rgba_cap) {
        free(rgba);
        rgba = (uint8_t *)malloc(need);
        rgba_cap = rgba ? need : 0;
        if (!rgba) {
            fprintf(stderr, "[d3d] out of memory for a %ux%u texture: not uploaded\n", (unsigned)j->w, (unsigned)j->h);
            return;
        }
    }
    const uint8_t *mem = (const uint8_t *)(j + 1);
    const uint32_t w = j->w, h = j->h, bpp = j->bpp, pitch = j->pitch, ck = j->ck, lo = j->lo, hi = j->hi;
    const uint32_t rm = j->rm, gm = j->gm, bm = j->bm, am = j->am;
    const uint32_t *l = bpp == 2 ? lut16_in(&luts, rm, gm, bm, am) : NULL;
    for (uint32_t y = 0; l && y < h; y++) {
        const uint16_t *row = (const uint16_t *)(mem + y * pitch);
        uint32_t *o = (uint32_t *)rgba + y * w;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t px = row[x];
            o[x] = ck && px >= lo && px <= hi ? 0 : l[px];
        }
    }
    for (uint32_t y = 0; !l && y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *p = mem + y * pitch + x * bpp;
            uint32_t px = bpp == 2 ? (uint32_t)(p[0] | p[1] << 8) : (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24);
            uint8_t *o = rgba + 4 * (y * w + x);
            if (ck && px >= lo && px <= hi) {
                o[0] = o[1] = o[2] = o[3] = 0;
                continue;
            }
            o[0] = (uint8_t)d3d_channel(px, rm);
            o[1] = (uint8_t)d3d_channel(px, gm);
            o[2] = (uint8_t)d3d_channel(px, bm);
            o[3] = (uint8_t)d3d_channel(px, am);
        }
    hal_gfx_texture(j->id, (int)w, (int)h, rgba);
}

/* SR2_TEX_LOG (a study, 2026-11-28: which textures the race's first frames send, study/draw-chain-review.md
 * §5): each upload's present count, how it was sent (at the present after its first write, or at a
 * draw), whether the surface had been sent before, its size. Nothing else changes. */
static int tex_log = -1, tex_via_present;
static uint32_t tex_presents;

static int upload(uint32_t s)
{
    if (tex_log < 0)
        tex_log = getenv("SR2_TEX_LOG") != NULL;
    if (tex_log)
        fprintf(stderr, "[tex] present %u %s %s %ux%u bpp %u surf 0x%x\n", tex_presents,
                tex_via_present ? "at-present" : "at-draw", MEM32(s + S_HAL) ? "again" : "new",
                MEM32(s + S_W), MEM32(s + S_H), MEM32(s + S_BPP), s);
    uint32_t w = MEM32(s + S_W), h = MEM32(s + S_H), bpp = MEM32(s + S_BPP), pitch = MEM32(s + S_PITCH);
    const uint8_t *mem = (const uint8_t *)hle_ptr(MEM32(s + S_MEM));
    if (!w || !h || w > 2048 || h > 2048 || !mem || (bpp != 2 && bpp != 4))
        return 0;
#ifdef SR2_FAST_INACCURACY
    if (!MEM32(s + S_HAL))
        fz_reset_why = 1, fz_reset();           /* a texture made: a stage load, the frozen scenery forgotten */
#endif
    int id = hal_gfx_texture_id((int)MEM32(s + S_HAL));
    if ((uint32_t)id != MEM32(s + S_HAL))
        tex_gen++;                              /* a new id: kept states may name it (course_native) */
    MEM32(s + S_HAL) = (uint32_t)id;
    if (id > 0) {
        PROF_BEGIN(t_up);
        size_t n = (size_t)pitch * (h - 1) + (size_t)w * bpp;   /* the rows' bytes, the last one's without its pad */
        tex_hdr *j = (tex_hdr *)hal_gfx_job_space(tex_job, sizeof *j + n);
        WORK_ADD(WK_TEX_UPLOADS, 1);
        WORK_ADD(WK_TEX_BYTES, n);
        j->id = id, j->w = w, j->h = h, j->bpp = bpp, j->pitch = pitch;
        j->rm = MEM32(s + S_RMASK), j->gm = MEM32(s + S_RMASK + 4), j->bm = MEM32(s + S_RMASK + 8), j->am = MEM32(s + S_RMASK + 12);
        j->ck = MEM32(s + S_CK), j->lo = MEM32(s + S_CK_LO), j->hi = MEM32(s + S_CK_HI);
        memcpy(j + 1, mem, n);
        hal_gfx_job_done();
        PROF_END(PROF_B_TEXUP, t_up);
    }
    PROF_TEXTURE((int)w, (int)h);
    MEM32(s + S_DIRTY) = 0;
    return (int)MEM32(s + S_HAL);
}

/* A texture written for the first time is sent at the end of its frame
 * (d3d_present), not at its first draw. The game writes a
 * stage's textures in the last frames of its loading screen, then the
 * target's loadhold patch keeps that screen up for 3 s: sent at the present,
 * they are converted and uploaded by the render thread during that wait; at
 * the first draw they all fell on the race's first frame, which on the Vita
 * came up late with the countdown's « 3 » already playing. A texture drawn
 * before the present is sent at that draw, as before; one written again
 * after it is sent again at its next draw (S_DIRTY), as before. Measured on
 * Linux over the arcade scenario: the textures alive at once 9.1 MB sent at
 * the draw, 9.4 MB sent at the first write (each write: 471 uploads against
 * 249, the stage's textures written several times; one per frame here). */
#define PENDING_MAX 1024
static uint32_t pending[PENDING_MAX];
static int npending;

static void pending_add(uint32_t s)
{
    for (int i = 0; i < npending; i++)
        if (pending[i] == s)
            return;
    if (npending < PENDING_MAX)
        pending[npending++] = s;
}

static void pending_drop(uint32_t s)
{
    for (int i = 0; i < npending; i++)
        if (pending[i] == s) {
            pending[i] = pending[--npending];
            return;
        }
}

static void pending_send(void)
{
    tex_presents++;
    tex_via_present = 1;
    for (int i = 0; i < npending; i++) {
        uint32_t s = pending[i];
        if (!MEM32(s + S_HAL) && MEM32(s + S_DIRTY))
            upload(s);
    }
    tex_via_present = 0;
    npending = 0;
}

/* the render target (the back buffer the device draws into) is the
 * platform's: a Lock reads it into the surface's memory at the surface's
 * format, an Unlock writes the memory back (the game puts its 2D
 * backgrounds there every frame: Title, MGLBackground) */
static uint8_t *target;
static size_t target_size;

/* Two shortcuts that give the same bytes (the Title's frame: Clear, Lock,
 * the background put back, Unlock, then the draws):
 * - since a colour clear of the whole target and nothing drawn or written
 *   after it, the target holds the clear colour, RGBA8 exactly as glClear
 *   stores it: a Lock fills with it instead of reading the GPU back (a wait
 *   for the render thread and glReadPixels; 156 ms a frame on the Vita);
 * - an Unlock whose memory equals the last one written, at the same size
 *   and format, draws the last upload again (hal_gfx_write(NULL)) instead of
 *   converting and uploading it again. */
static struct { int on; uint32_t w, h; uint8_t rgba[4]; } cleared;
static struct { int on; uint32_t w, h, pitch, bpp, rm, gm, bm; size_t n; uint8_t *mem; } written;

static void target_drawn(void)              /* the target changed by a draw, a write or a resize */
{
    cleared.on = 0;
}

void d3d_target_resized(void)
{
    DCAP(DC_RESIZED, NULL, 0, 0);
    cleared.on = 0;
    written.on = 0;
}

static int is_target(uint32_t s)
{
    if (!(MEM32(s + S_CAPS) & DDSCAPS_3DDEVICE) || MEM32(s + S_W) != HAL_GFX_W || MEM32(s + S_H) != HAL_GFX_H)
        return 0;
    size_t need = (size_t)HAL_GFX_W * HAL_GFX_H * 4;
    if (target_size < need) {
        free(target);
        target = malloc(need);
        target_size = target ? need : 0;
    }
    return target != NULL;
}

static void surface_locked_body(uint32_t s);
void d3d_surface_locked(uint32_t s)
{
    DCAP(DC_SURF_LOCKED, NULL, 0, 1, s);
    WORK_T0(t);
    surface_locked_body(s);
    WORK_NS(WK_DX6_SURF_NS, t);
}

static void surface_locked_body(uint32_t s)
{
    if (!is_target(s) || hal_gfx_ready() || PROF_ABL(PROF_ABL_NOREADBACK))
        return;
    uint32_t bpp = MEM32(s + S_BPP), pitch = MEM32(s + S_PITCH);
    uint32_t rm = MEM32(s + S_RMASK), gm = MEM32(s + S_RMASK + 4), bm = MEM32(s + S_RMASK + 8);
    uint8_t *mem = (uint8_t *)hle_ptr(MEM32(s + S_MEM));
    if (cleared.on && cleared.w == HAL_GFX_W && cleared.h == HAL_GFX_H) {
        /* one colour: its pixel in the surface's format once, then the rows
         * filled with it (the conversion below gives every pixel that value) */
        const uint8_t *c = cleared.rgba;
        uint32_t px = bpp == 4 && xrgb8888(rm, gm, bm) ? (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]
                                                       : d3d_pack(c[0], rm) | d3d_pack(c[1], gm) | d3d_pack(c[2], bm);
        once("a Lock of the target just cleared: filled with the clear colour, not read back");
        /* the first row pixel by pixel, the others copies of it: a memcpy of
         * bpp bytes a pixel cost ~5 ms a title frame at 960x544 on the Vita
         * (console log, « conv ») */
        PROF_BEGIN(t_fill);
        if (bpp == 2) {
            const uint16_t p16 = (uint16_t)px;
            for (uint32_t x = 0; x < HAL_GFX_W; x++)
                memcpy(mem + 2 * x, &p16, 2);
        } else
            for (uint32_t x = 0; x < HAL_GFX_W; x++)
                memcpy(mem + x * bpp, &px, bpp);
        for (uint32_t y = 1; y < HAL_GFX_H; y++)
            memcpy(mem + y * pitch, mem, (size_t)HAL_GFX_W * bpp);
        PROF_END(PROF_B_CONV, t_fill);
        return;
    } else {
        if (hal_gfx_direct()) {                 /* drawn on the display (multisampled): not read back */
            once("a Lock of the target: not read back (the picture is drawn on the display, msaa)");
            return;
        }
        /* SR2_LOCKLOG=1 (a diagnostic): each read back, its present and the
         * guest function that locked the target */
        static int lock_log = -1;
        static uint32_t reads;
        if (lock_log < 0)
            lock_log = getenv("SR2_LOCKLOG") != NULL;
        if (lock_log) {
            fprintf(stderr, "[lock] read back #%u at present %u, locked by guest 0x%08x\n", ++reads, presents, g_cur_func);
        }
        PROF_BEGIN(t_read);
        hal_gfx_read(target);
        PROF_END(PROF_B_READ, t_read);
    }
    PROF_BEGIN(t_conv);
    if (bpp == 4 && xrgb8888(rm, gm, bm))
        for (uint32_t y = 0; y < HAL_GFX_H; y++) {
            const uint8_t *c = target + 4 * y * HAL_GFX_W;
            uint8_t *o = mem + y * pitch;
            for (uint32_t x = 0; x < HAL_GFX_W; x++, c += 4, o += 4)
                o[0] = c[2], o[1] = c[1], o[2] = c[0], o[3] = 0;
        }
    else {
        uint32_t pr[256], pg[256], pb[256];
        for (uint32_t v = 0; v < 256; v++)
            pr[v] = d3d_pack(v, rm), pg[v] = d3d_pack(v, gm), pb[v] = d3d_pack(v, bm);
        for (uint32_t y = 0; y < HAL_GFX_H; y++)
            for (uint32_t x = 0; x < HAL_GFX_W; x++) {
                const uint8_t *c = target + 4 * (y * HAL_GFX_W + x);
                uint32_t px = pr[c[0]] | pg[c[1]] | pb[c[2]];
                memcpy(mem + y * pitch + x * bpp, &px, bpp);
            }
    }
    PROF_END(PROF_B_CONV, t_conv);
}

/* The target written by the game (an Unlock of the back buffer), converted to
 * RGBA8 and uploaded where the picture calls are carried out (hal_gfx_job: on
 * the render thread when the platform has one, a frame late as the draws;
 * else now): the game's thread only copies the rows. The conversion is the
 * one it did itself before, with the render thread's own tables. */
typedef struct { uint32_t w, h, pitch, bpp, rm, gm, bm, pad; } write_hdr;

static void write_job(const void *data)
{
    static lut_cache luts;
    static uint8_t *out;
    static size_t cap;
    const write_hdr *j = (const write_hdr *)data;
    const uint8_t *mem = (const uint8_t *)(j + 1);
    const uint32_t W = j->w, H = j->h, pitch = j->pitch, bpp = j->bpp, rm = j->rm, gm = j->gm, bm = j->bm;
    size_t need = (size_t)W * H * 4;
    if (cap < need) {
        free(out);
        out = (uint8_t *)malloc(need);
        cap = out ? need : 0;
    }
    if (!out)
        return;
    const uint32_t *l = bpp == 2 ? lut16_in(&luts, rm, gm, bm, 0) : NULL;
    int fast = bpp == 4 && xrgb8888(rm, gm, bm);
    for (uint32_t y = 0; fast && y < H; y++) {
        const uint8_t *c = mem + y * pitch;
        uint8_t *o = out + 4 * y * W;
        for (uint32_t x = 0; x < W; x++, c += 4, o += 4)
            o[0] = c[2], o[1] = c[1], o[2] = c[0], o[3] = 255;
    }
    for (uint32_t y = 0; l && y < H; y++) {
        const uint16_t *row = (const uint16_t *)(mem + y * pitch);
        uint32_t *o = (uint32_t *)out + y * W;
        for (uint32_t x = 0; x < W; x++)
            o[x] = l[row[x]] | 0xff000000u;
    }
    for (uint32_t y = 0; !fast && !l && y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            uint32_t px = 0;
            memcpy(&px, mem + y * pitch + x * bpp, bpp);
            uint8_t *o = out + 4 * (y * W + x);
            o[0] = (uint8_t)d3d_channel(px, rm);
            o[1] = (uint8_t)d3d_channel(px, gm);
            o[2] = (uint8_t)d3d_channel(px, bm);
            o[3] = 255;
        }
    hal_gfx_write(out);
}
