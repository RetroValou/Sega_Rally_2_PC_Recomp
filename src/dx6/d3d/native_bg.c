/* d3d/native_bg.c — the .bg pictures drawn natively (fast builds, D14).
 * Part of d3d.c, included there in its place (one translation unit: d3d.c's
 * static state is shared); never compiled alone. */

/* The .bg pictures drawn natively (rules.md « Graphics that give up
 * authenticity », docs/design.md D14; only the fast-inaccuracy builds call
 * d3d_native_bg, from sr2-patcher's bgrow skipped: src/hle/gfx_native.h).
 * sr2-patcher draws a 640x480 picture into a locked back buffer of another
 * size by composing it on the CPU at the picture's scale (the picture in the
 * middle, side areas carrying a sliver of it, bands of its first and last
 * rows) into a surface that one Blt then stretches over the screen, every
 * frame: here the CPU, three passes over the screen's pixels and an upload of
 * the whole target. Instead the same composite, by the patcher's own
 * description (its asm/README.md and docs/WIDESCREEN.md « The .bg
 * screens »), is made once per picture and screen size into a texture, and
 * drawn as one quad stretched over the target with linear filtering, at the
 * Unlock of the lock it was meant for; the lock's memory is left as the
 * clear filled it. At the picture's own size the texture is the picture and
 * the quad 1:1. */
#define NBG_DIM 0x66                            /* the blurred bars' brightness, in 256ths: two fifths */

static struct {
    int pending, tex;
    uint32_t w, h, stride, tw, th, cw, ch;
    int blurred;
    uint8_t *src;                               /* the picture's rows as last composed */
    size_t n;
} nbg;

static inline uint32_t nbg_rgba(uint32_t p)     /* 565 as bytes R, G, B, 255, the high bits repeated */
{
    const uint32_t r = (p >> 11) & 0x1f, g = (p >> 5) & 0x3f, b = p & 0x1f;
    const uint32_t R = r << 3 | r >> 2, G = g << 2 | g >> 4, B = b << 3 | b >> 2;
    return R | G << 8 | B << 16 | 0xffu << 24;
}

/* the sliver [first, first + n) of a row as its bar shows it: blurred (each
 * column the box mean of the columns `reach` either side within the sliver,
 * dimmed) or the picture's corner pixel throughout; 565 into out */
static void nbg_sliver(const uint16_t *row, uint16_t corner, uint32_t first, uint32_t n, uint32_t reach,
                       int blurred, uint16_t *out)
{
    if (!blurred) {
        for (uint32_t i = 0; i < n; i++)
            out[i] = corner;
        return;
    }
    const int32_t lo = (int32_t)first, hi = (int32_t)(first + n) - 1;
    uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
    for (int32_t c = lo; c <= hi && c <= lo + (int32_t)reach; c++)
        sr += row[c] >> 11, sg += (row[c] >> 5) & 63, sb += row[c] & 31, cnt++;
    for (int32_t c = lo; c <= hi; c++) {
        const uint32_t r = sr / cnt * NBG_DIM >> 8, g = sg / cnt * NBG_DIM >> 8, b = sb / cnt * NBG_DIM >> 8;
        out[c - lo] = (uint16_t)(r << 11 | g << 5 | b);
        const int32_t o = c - (int32_t)reach, in = c + (int32_t)reach + 1;
        if (o >= lo)
            sr -= row[o] >> 11, sg -= (row[o] >> 5) & 63, sb -= row[o] & 31, cnt--;
        if (in <= hi)
            sr += row[in] >> 11, sg += (row[in] >> 5) & 63, sb += row[in] & 31, cnt++;
    }
}

typedef struct { int id; uint32_t w, h, pad; } nbg_hdr;

static void nbg_tex_job(const void *data)
{
    const nbg_hdr *j = (const nbg_hdr *)data;
    hal_gfx_texture(j->id, (int)j->w, (int)j->h, (const uint8_t *)(j + 1));
}

/* the composite of the picture for a W x H target, uploaded as nbg.tex */
static void nbg_compose(const uint8_t *src, uint32_t w, uint32_t h, uint32_t stride, uint32_t W, uint32_t H, int blurred)
{
    uint32_t dw, dh;                            /* the drawn size: the largest of the picture's aspect that fits */
    if ((uint64_t)W * h > (uint64_t)H * w)
        dw = (uint32_t)((uint64_t)H * w / h), dh = H;
    else
        dw = W, dh = (uint32_t)((uint64_t)W * h / w);
    const uint32_t side = (W - dw) / 2 * w / dw, band = (H - dh) / 2 * h / dh;
    uint32_t sl = (uint32_t)((uint64_t)(W - dw) * w / (2 * W)) + 2;    /* the sliver a side area shows */
    if (sl > w)
        sl = w;
    const uint32_t step = (uint32_t)(((uint64_t)dw << 16) / W), reach = w >> 6 ? w >> 6 : 1;
    const uint32_t cw = w + 2 * side, ch = h + 2 * band;
    if (cw > 4096 || ch > 4096)
        return;
    int id = hal_gfx_texture_id(nbg.tex);
    if (id <= 0)
        return;
    nbg.tex = id;
    nbg_hdr *j = (nbg_hdr *)hal_gfx_job_space(nbg_tex_job, sizeof *j + (size_t)cw * ch * 4);
    j->id = id, j->w = cw, j->h = ch;
    uint32_t *out = (uint32_t *)(j + 1);
    uint16_t *row = (uint16_t *)malloc((size_t)w * 2), *sliv = (uint16_t *)malloc((size_t)sl * 2 + 2);
    uint16_t corner;
    memcpy(&corner, src, 2);
    for (uint32_t y = 0; row && sliv && y < h; y++) {
        memcpy(row, src + (size_t)y * stride, (size_t)w * 2);
        uint32_t *o = out + (size_t)(y + band) * cw;
        if (side) {
            nbg_sliver(row, corner, 0, sl, reach, blurred, sliv);
            for (uint32_t i = 0, f = 0; i < side; i++, f += step)
                o[i] = nbg_rgba(sliv[f >> 16 < sl ? f >> 16 : sl - 1]);
        }
        for (uint32_t x = 0; x < w; x++)
            o[side + x] = nbg_rgba(row[x]);
        if (side) {
            nbg_sliver(row, corner, w - sl, sl, reach, blurred, sliv);
            for (uint32_t i = 0, f = 0; i < side; i++, f += step)
                o[side + w + i] = nbg_rgba(sliv[f >> 16 < sl ? f >> 16 : sl - 1]);
        }
    }
    for (uint32_t y = 0; y < band; y++) {       /* the bands: the first composed row above, the last below */
        memcpy(out + (size_t)y * cw, out + (size_t)band * cw, (size_t)cw * 4);
        memcpy(out + (size_t)(band + h + y) * cw, out + (size_t)(band + h - 1) * cw, (size_t)cw * 4);
    }
    free(row);
    free(sliv);
    hal_gfx_job_done();
    nbg.cw = cw, nbg.ch = ch;
}

void d3d_native_bg(uint32_t src, uint32_t w, uint32_t h, uint32_t stride, int blurred)
{
    DCAP(DC_NATIVE_BG, NULL, 0, 5, src, w, h, stride, (uint32_t)blurred);
    hal_gfx_prewarm();                          /* a loading picture: the programs of a former start made now */
    if (hal_gfx_ready() || !w || !h || w > 2048 || h > 2048 || stride < 2 * w)
        return;
    const uint8_t *p = (const uint8_t *)hle_ptr(src);
    const size_t n = (size_t)stride * (h - 1) + (size_t)w * 2;
    once("a .bg picture drawn natively (fast-inaccuracy: sr2-patcher's bgrow skipped)");
    if (!(nbg.tex > 0 && nbg.w == w && nbg.h == h && nbg.stride == stride && nbg.tw == HAL_GFX_W && nbg.th == HAL_GFX_H &&
          nbg.blurred == blurred && nbg.n == n && !memcmp(nbg.src, p, n))) {
        if (nbg.n != n) {
            free(nbg.src);
            nbg.src = (uint8_t *)malloc(n);
            nbg.n = nbg.src ? n : 0;
            if (!nbg.src)
                return;
        }
        memcpy(nbg.src, p, n);
        nbg.w = w, nbg.h = h, nbg.stride = stride, nbg.tw = HAL_GFX_W, nbg.th = HAL_GFX_H, nbg.blurred = blurred;
        nbg_compose(nbg.src, w, h, stride, HAL_GFX_W, HAL_GFX_H, blurred);
    }
    nbg.pending = nbg.tex > 0;
}

/* the composite over the whole target, opaque, no depth */
static void nbg_draw(void)
{
    hal_draw_state st;
    memset(&st, 0, sizeof st);
    st.texture = nbg.tex;
    st.tex_linear_mag = st.tex_linear_min = 1;
    st.tex_blend = 1;                           /* decal: the texel */
    st.z_func = 8;                              /* D3DCMP_ALWAYS (no test anyway) */
    st.vp_w = (int)HAL_GFX_W, st.vp_h = (int)HAL_GFX_H;
    st.z_min = 0.0f, st.z_max = 1.0f;
    hal_vertex v[4];
    memset(v, 0, sizeof v);
    static const float P[4][4] = { { -1, 1, 0, 0 }, { 1, 1, 1, 0 }, { -1, -1, 0, 1 }, { 1, -1, 1, 1 } };
    for (int i = 0; i < 4; i++) {
        v[i].x = P[i][0], v[i].y = P[i][1], v[i].z = 0.0f, v[i].w = 1.0f;
        v[i].u = P[i][2], v[i].v = P[i][3];
        v[i].diffuse = 0xffffffffu;
    }
    hal_gfx_draw(&st, HAL_TRIANGLE_STRIP, v, 4, NULL, 0);
}
