/* d3d/detail.c — the enhanced mode's distances on the render side (src/dx6/d3d.c): draw_far's far
 * plane and the distances as set. Split from d3d.c (2026-11-20): part of d3d.c, included there, one
 * translation unit, never compiled alone. */

/* `draw_far` (an enhancement, picture only; 100 %: the game's own): MGameGL's sphere tests draw
 * the scenery to draw_far % of the game's distances (src/hle/MGameGL/cull.c e30_far); what they
 * then send would pass the projection's far plane, so the far plane of the projection the render
 * thread uses goes out by the same factor (2026-11-20, owner: the enhanced mode sees farther). The
 * game's own matrix (GetTransform) is kept; the fog is the game's. */
static float far_max = -1.0f;           /* draw_far / 100 */
static float far_k_max(void)
{
    if (far_max < 0.0f) {
        const int pct = hal_option("draw_far", SR2_ENH(100, SR2_ENH_DIST));
        far_max = pct > 100 ? (float)pct / 100.0f : 1.0f;
        if (far_max != 1.0f)
            fprintf(stderr, "[d3d] draw_far %d %%: the far plane at %g times the game's (the fog is the game's)\n", pct, (double)far_max);
    }
    return far_max;
}
static float far_k(void)
{
    return far_k_max();
}
/* the factor the sphere tests use (src/hle/MGameGL/cull.c e30_far) */
float d3d_far_factor(void)
{
    return far_k();
}
/* the same: the section walk's depth (src/hle/exe/course.c hle_47bdb0) */
float d3d_far_factor_max(void)
{
    return far_k_max();
}
/* draw_far asked (not 100 %): the course's sections go out with it (src/hle/exe/course.c
 * hle_47b170, the section walks 0x47b8b0 and 0x47bb00; docs/game/hle/exe/course.md « draw_far ») */
int d3d_far_on(void)
{
    return far_k_max() != 1.0f;
}
int d3d_sections_test;                  /* a section walk's sphere test is running (MGameGL dev_3da0) */

/* The sky with draw_far (owner, 2026-11-27; docs/game/hle/exe/sky.md « draw_far »): the course's
 * sky is three domes about the eye (exe 0x4811e0's layers), as far as the game's far plane (160 to
 * 240 units), drawn after the scenery with the depth test and write on. With draw_far above 100 %
 * the scenery goes past that and the dome covered it. Its draws are marked by the exe's 0x4811e0
 * shim (d3d_sky_layer). Option sky_far, only when draw_far is not 100 %:
 *   1 at the far depth: the depth range's far end, tested « less or equal », not
 *     written; every pixel where nothing was drawn takes the layers as before, in their order, and
 *     all the scenery past the dome stays;
 *   2 (the default, owner 2026-11-27) at the draw distance: the domes scaled about the eye by draw_far's factor, their own depth states kept: the same pixels (a uniform scale
 *     about the eye projects to the same place), the scenery hidden past the dome's new distance as
 *     the game hides it past its own at 100 % (what appears there comes out from behind the sky);
 *   0 the game's. */
static int sky_layer;
void d3d_sky_layer(int layer)
{
    DCAP(DC_SKY_LAYER, NULL, 0, 1, (uint32_t)layer);
    sky_layer = layer;
}
static int sky_mode(void)
{
    static int mode = -1;
    if (mode < 0) {
        mode = hal_option("sky_far", 2);
        mode = mode < 0 || mode > 2 ? 2 : mode;
    }
    return sky_layer && far_k_max() != 1.0f ? mode : 0;
}
static __attribute__((unused)) int sky_far(void)        /* unused: the exact build (its callers are fast-only) */
{
    return sky_mode() == 1;
}
/* sky_far=2: the draw's world w (row vectors, as Direct3D) followed by the scale k about the eye
 * e (the view's inverse applied to the origin): p (w) -> (p w - e) k + e */
static __attribute__((unused)) void sky_world(float *w)
{
    if (sky_mode() != 2)
        return;
    const float k = far_k();
    const float *v = view;                      /* p_view = p M + t, M the upper 3 x 3, t row 3 */
    const double a = v[0], b = v[1], c = v[2], d = v[4], e_ = v[5], f = v[6], g = v[8], h = v[9], i = v[10];
    const double det = a * (e_ * i - f * h) - b * (d * i - f * g) + c * (d * h - e_ * g);
    if (det == 0.0)
        return;
    /* e M = -t: e = -t M^-1 */
    const double inv[9] = {(e_ * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e_) / det,
                           (f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det,
                           (d * h - e_ * g) / det, (b * g - a * h) / det, (a * e_ - b * d) / det};
    double eye[3];
    for (int col = 0; col < 3; col++)
        eye[col] = -(v[12] * inv[0 * 3 + col] + v[13] * inv[1 * 3 + col] + v[14] * inv[2 * 3 + col]);
    float s[16] = {0};
    s[0] = s[5] = s[10] = k, s[15] = 1.0f;
    for (int col = 0; col < 3; col++)
        s[12 + col] = (float)(eye[col] * (1.0 - (double)k));
    float r[16];
    mul(w, s, r);
    memcpy(w, r, sizeof r);
}

/* The distances as set (the Enhanced options; 100 % in Classic). The adaptive detail that moved them
 * with core 0's load (2026-11-20 to 2026-11-27) was removed on 2026-11-30 (owner: a fixed number of
 * draws instead: the draw limit, itself removed the same night as slower; its history: platform/vita/docs/performance-facts.md
 * §4z3-§4z4). fz_new_max, the most meshes frozen in one frame (0, the default: no quota), stays:
 * freeze.c holds the rest to the next frames. */
static float course_max = -1.0f, car_max;
static int view_pct;                    /* view_far as set (src/hle/exe/cardraw.c cd_view_far) */
static uint32_t ad_fz_new, ad_fz_max;   /* this frame's newly frozen, fz_new_max */
#if defined(SR2_WORK) && !defined(SR2_SCENETAG)
uint32_t sr2_scene_tag, sr2_scene_vt;   /* the scene's tags (src/hle/exe/scene.c) for work.h WK_DR_*; scenetag.c's otherwise */
#endif
static void lod_init(void)
{
    if (course_max >= 0.0f)
        return;
    int c = hal_option("course_lod", SR2_ENH(100, SR2_ENH_DETAIL)), l = hal_option("lod_far", SR2_ENH(100, SR2_ENH_DETAIL));
    const int v = hal_option("view_far", SR2_ENH(100, SR2_ENH_DIST));
    view_pct = v <= 0 ? 100 : v;
    course_max = (float)(c < 1 ? 1 : c) / 100.0f;
    car_max = (float)(l < 1 ? 100 : l) / 100.0f;
    const int fm = hal_option("fz_new_max", 0);
    ad_fz_max = fm > 0 ? (uint32_t)fm : 0u;
}
/* the course's switch distance's factor (src/hle/exe/course.c course_lod_scale) */
float d3d_course_lod_k(void)
{
    lod_init();
    return course_max;
}
/* the cars' detail distances' factor (src/hle/exe/cardraw.c cd_lod_far) */
float d3d_car_lod_k(void)
{
    lod_init();
    return car_max;
}
/* the present: this frame's count of newly frozen meshes cleared (fz_new_max's quota) */
static void detail_frame(void)
{
    lod_init();
    ad_fz_new = 0;
}

/* The fog is the game's everywhere (owner, 2026-11-20): neither scaled with draw_far nor held
 * before the scenery's distance (a fade tried that day made the fog thicker than the game's). */
/* a perspective projection (z' = a z + b, w = c z: Direct3D's own form has c = 1) with its far plane
 * at k times, its near one kept: zn = -b / a, zf = -b / (a - c); a' = c zf' / (zf' - zn), b' = -a' zn.
 * The game makes two: the menus' (c 1, 0.1 to 1000) and the race's (c 0.906, 0.5 to 240). */
static void far_plane_out(float *m, float k)
{
    const double a = m[10], b = m[14], c = m[11];
    if (m[15] != 0.0f || !(c > 0.0) || !(a > c) || !(b < 0.0) || m[3] != 0.0f || m[7] != 0.0f) {
        static int shown;
        if (shown++ < 2)
            fprintf(stderr, "[d3d] draw_far: a projection not of the perspective form, its far plane left: "
                    "%g %g %g %g | %g %g %g %g | %g %g %g %g | %g %g %g %g\n", (double)m[0], (double)m[1], (double)m[2],
                    (double)m[3], (double)m[4], (double)m[5], (double)m[6], (double)m[7], (double)m[8], (double)m[9],
                    (double)m[10], (double)m[11], (double)m[12], (double)m[13], (double)m[14], (double)m[15]);
        return;                                 /* not that form: left as the game made it */
    }
    const double zn = -b / a, zf = -b / (a - c), zf2 = zf * (double)k;
    const double a2 = c * zf2 / (zf2 - zn);
    m[10] = (float)a2, m[14] = (float)(-a2 * zn);
    static int shown;
    if (shown++ < 4)
        fprintf(stderr, "[d3d] draw_far: a projection's far plane %g -> %g (near %g, w = %g z)\n", zf, zf2, zn, c);
}
