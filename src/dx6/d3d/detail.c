/* d3d/detail.c — the enhanced mode's distances on the render side (src/dx6/d3d.c): draw_far's far
 * plane and the adaptive detail. Split from d3d.c (2026-11-20): part of d3d.c, included there, one
 * translation unit, never compiled alone. */

/* `draw_far` (an enhancement, picture only; 100 %: the game's own): MGameGL's sphere tests draw
 * the scenery to draw_far % of the game's distances (src/hle/MGameGL/cull.c e30_far); what they
 * then send would pass the projection's far plane, so the far plane of the projection the render
 * thread uses goes out by the same factor (2026-11-20, owner: the enhanced mode sees farther). The
 * game's own matrix (GetTransform) is kept; the fog is the game's. */
static float far_max = -1.0f;           /* draw_far / 100 */
static float far_cur = -1.0f;           /* the adaptive distance's factor now (far_max without it) */
static float far_k_max(void)
{
    if (far_max < 0.0f) {
        const int pct = hal_option("draw_far", SR2_ENH(100, SR2_ENH_DIST));
        far_max = pct > 100 ? (float)pct / 100.0f : 1.0f;
        far_cur = far_max;
        if (far_max != 1.0f)
            fprintf(stderr, "[d3d] draw_far %d %%: the far plane at %g times the game's (the fog is the game's)\n", pct, (double)far_max);
    }
    return far_max;
}
static float far_k(void)
{
    far_k_max();
    return far_cur;
}
/* the factor the sphere tests use (src/hle/MGameGL/cull.c e30_far): the adaptive distance's */
float d3d_far_factor(void)
{
    return far_k();
}
/* draw_far's factor as set (the Enhanced options), never lowered by the adaptive detail: the section
 * walk's depth (src/hle/exe/course.c hle_47bdb0). A count of sections, not a distance: lowered with
 * the adaptive detail it dropped whole far pieces of the course, behind and ahead alike (owner,
 * 2026-11-26, Riviera on the console: « pieces of the map far away do not appear »); the distances
 * the walk's sections then meet still adapt. */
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
 *   2 (the default, owner 2026-11-27) at the draw distance: the domes scaled about the eye by draw_far's factor now (the adaptive
 *     detail's, so it follows it), their own depth states kept: the same pixels (a uniform scale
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
static int sky_far(void)
{
    return sky_mode() == 1;
}
/* sky_far=2: the draw's world w (row vectors, as Direct3D) followed by the scale k about the eye
 * e (the view's inverse applied to the origin): p (w) -> (p w - e) k + e */
static void sky_world(float *w)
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

/* The adaptive detail (owner, 2026-11-20; options draw_adapt, on in the enhanced defaults, and
 * draw_min, the floor in % of the game's for all three settings, 80 by default: it may go below
 * the game's own). A frame's work is the time from one present to the next less what is not work:
 * the frame gate's wait for the 60 Hz line (gate.c) and the bench harness's own (harness.c), both
 * added to d3d_idle_us; it includes a wait for the render thread, so a core 1 at its limit counts.
 * One pressure p in [0, 1], judged on core 0's work alone and on a window, not a frame (owner,
 * 2026-11-27: « monitor only core 0 », core 1 is well below it; the special course's bench had the
 * pressure swing 0 <-> 0.6 in 5 s, 222 of its 348 triggers core 1's spikes the pipeline absorbed,
 * performance-facts.md §4z3): the frames since the last change, the last 30 at most, and their 90th
 * percentile w (the largest of 8 or 9, the 2nd of 10 to 19, the 3rd of 20 to 29, the 4th of 30). Up
 * when, with 10 frames or more, w passed 15.5 ms (0.05, one more 0.05 a ms past it, at most 0.2): one
 * slow frame in ten moves nothing; down (0.05) when, with 8 frames or more, w is under 15.0 ms (90 % of
 * the frame, adapt_up_pct; 14.5 ms until 2026-11-27; since then core 0's CPU time, not the wall clock): from
 * the floor to full detail in ~160 frames, 2.7 s, as before (owner, 2026-11-26, twice « a faster way
 * back up »). Each change starts a new window; the settings then move to their new values a little
 * every frame (owner, 2026-11-27: the sky and the scenery smooth, a movement every frame): 1/32 of
 * what is left a frame coming back (`adapt_ease`), 1/8 going down (`adapt_ease_down`). Options adapt_rate r (2 by default since 2026-11-21)
 * multiplies the lowering's notches by r. Between 14.5 and 15.5 ms nothing moves: the detail holds
 * where it is. Each setting goes from its value (the
 * Enhanced options) to the floor over its own part of p, the least visible for the most geometry
 * first (owner: weighted, not linear):
 *   course_lod  p 0    - 0.5   the course's sections take their simpler models nearer
 *   draw_far    p 0.25 - 0.85  the scenery's draw distance (the deferred visibility verdicts, made
 *                              for one distance, are not used across a change: cull.c vd_same_view)
 *   lod_far     p 0.6  - 1     the cars' simpler models nearer (few, close to the eye: last)
 * Picture only (the game's state does not depend on them). Cost when on: three clock reads a
 * frame; off (Classic, draw_adapt=0): one test a frame. */
int d3d_adapt_on;                       /* read by gate.c and harness.c before they time anything */
uint32_t d3d_idle_us;
/* the gate's catch-up steps (src/hle/exe/gate.c, real time only): their time is in d3d_idle_us, not
 * the frame's work (2026-11-27: counted as work, they held the detail at its floor after the GO) */
uint32_t d3d_catchup_n;
static float course_max = -1.0f, course_cur, car_max, car_cur, adapt_lo;
static float adapt_p;                   /* the pressure now (d3d_detail_now) */
static float adapt_load;                /* core 0's load over its last frames, 1 = 16.67 ms (d3d_detail_now) */
static int view_pct;                    /* view_far as set: not adapted (src/hle/exe/cardraw.c cd_view_far) */
/* this frame's draws (d3d_draw, d3d_draw_gen, skip.c's replays) and meshes newly frozen (freeze.c),
 * counted on the game's thread, read and cleared at the present (far_adapt); fz_new_max, the most
 * meshes frozen in one frame (0: no quota), freeze.c holds the rest to the next frames */
static uint32_t ad_draws, ad_fz_new, ad_fz_max, ad_fz_held;   /* ad_fz_held: held, a count for the log */
#if defined(SR2_WORK) && !defined(SR2_SCENETAG)
uint32_t sr2_scene_tag, sr2_scene_vt;   /* the scene's tags (src/hle/exe/scene.c) for work.h WK_DR_*; scenetag.c's otherwise */
#endif
static void lod_init(void)
{
    if (course_max >= 0.0f)
        return;
    int c = hal_option("course_lod", SR2_ENH(100, SR2_ENH_DIST)), l = hal_option("lod_far", SR2_ENH(100, SR2_ENH_DIST));
    const int v = hal_option("view_far", SR2_ENH(100, SR2_ENH_DIST));
    view_pct = v <= 0 ? 100 : v;
    course_max = course_cur = (float)(c < 1 ? 1 : c) / 100.0f;
    car_max = car_cur = (float)(l < 1 ? 100 : l) / 100.0f;
    const int m = hal_option("draw_min", 80);
    adapt_lo = (float)(m < 50 ? 50 : m > 100 ? 100 : m) / 100.0f;
}
/* the course's switch distance's factor now (src/hle/exe/course.c course_lod_scale) */
float d3d_course_lod_k(void)
{
    lod_init();
    return course_cur;
}
/* the cars' detail distances' factor now (src/hle/exe/cardraw.c cd_lod_far) */
float d3d_car_lod_k(void)
{
    lod_init();
    return car_cur;
}
/* The four distances now and as set, in % of the game's: course_lod, draw_far, lod_far, view_far
 * (the last never adapted), and the pressure; 0 before the first present (lod_init not run yet).
 * Read by the Vita's overlay (options.txt log=1, platform/vita/system/hal_vita.c) on the render
 * thread: single floats written by the game's thread, a frame's value at worst stale. */
int d3d_detail_now(float now[4], float set[4], float *pressure, float *load)
{
    *load = d3d_adapt_on ? adapt_load * 100.0f : 0.0f;
    if (course_max < 0.0f || far_max < 0.0f)
        return 0;
    now[0] = course_cur * 100.0f, set[0] = course_max * 100.0f;
    now[1] = far_cur * 100.0f, set[1] = far_max * 100.0f;
    now[2] = car_cur * 100.0f, set[2] = car_max * 100.0f;
    now[3] = set[3] = (float)view_pct;
    *pressure = d3d_adapt_on ? adapt_p : 0.0f;
    return 1;
}
static float adapt_part(float p, float a, float b, float max)
{
    const float t = p <= a ? 0.0f : p >= b ? 1.0f : (p - a) / (b - a);
    return max <= adapt_lo ? max : max - (max - adapt_lo) * t;
}
/* the way up's target at pressure p (owner, 2026-11-27: « everything back to 100 % first; a priority
 * is some coming back faster than others, but all come back »): from the floor up to the game's own
 * distance (100 %) all together over p 1 - 0.85, then each from 100 % to its value over p 0.85 - a,
 * a its own (the course 0.45, the scenery 0.2, the cars 0): all move, the course the fastest */
static float adapt_up(float p, float a, float max)
{
    const float q = 0.85f;
    if (max <= adapt_lo)
        return max;
    if (p >= q) {
        const float top = max < 1.0f ? max : 1.0f, t = (1.0f - p) / (1.0f - q);
        return top <= adapt_lo ? top : adapt_lo + (top - adapt_lo) * t;
    }
    if (max <= 1.0f)
        return max;
    const float t = p <= a ? 1.0f : (q - p) / (q - a);
    return 1.0f + (max - 1.0f) * t;
}
static void far_adapt(void)
{
    static int on = -1;
    static float p;
    static uint32_t win[30];                    /* core 0's work (us) of the frames since the last change, a ring */
    static unsigned win_n, win_at;
    static float ease_to[3] = {-1.0f, -1.0f, -1.0f};   /* course, scenery, cars: where they are going */
    static float ease_up = 1.0f / 32.0f, ease_down = 1.0f / 8.0f;
    static float p_over = -1.0f;                /* the pressure the last overload left (below), -1 none */
    static unsigned fc, since_over;             /* frames since the last change, since that overload */
    static float step = 0.05f;
    static uint64_t last;
    static int brake_on = 1, fz_late = 1;       /* adapt_draws, adapt_fz_late (below) */
    static float room = 0.95f;                  /* adapt_room / 100 */
    static uint32_t up_us = 15000u;             /* adapt_up_pct (90 %) of 16.67 ms: the way up's limit */
    static int use_cpu = 1;                     /* adapt_cpu */
    static float load_ema;                      /* core 0's work, over 4 frames (the overlay) */
    static float load8;                         /* over 8 frames (the way up's brake) */
    static uint32_t wdr[30];                    /* the window's draws, beside win[] */
    /* the draws of the calm frames (under 13.5 ms), averaged over ~64: what core 0 is known to hold
     * (owner, 2026-11-27: the race's core 0 11-14 ms at any detail, its spikes the game's own) */
    static float draws_ok;
    static float geo_m = 0.10f;                 /* adapt_geo / 100: the margin past draws_ok */
    static unsigned spikes;                     /* slow frames or windows left: not the draws (the log) */
    static unsigned below_n = 5;                /* adapt_below: frames over 100 % that open the way under 100 % */
    static float upd = 0.0f, draws_ema = 0.0f;  /* core 0's us a draw, the draws a frame: averages */
    static unsigned brakes, fz_lates;           /* for the 5 s line */
    if (on < 0) {
        /* adapt_rate (owner, 2026-11-21: « faster changes », the way back up left as it was; 2 by
         * default, 1 the first tuning of 2026-11-20): the detail's lowering only, its notches that
         * much larger */
        int r = hal_option("adapt_rate", 2);
        r = r < 1 ? 1 : r > 6 ? 6 : r;
        step = 0.05f * (float)r;
        lod_init();
        far_k_max();
        /* adapt_ease / adapt_ease_down (owner, 2026-11-27: « smooth, the sky and the scenery; a
         * movement every frame »): each setting goes to its new value a little every frame, a
         * fraction 1 / n of what is left: n = adapt_ease (32) when the detail comes back, the part
         * that shows, adapt_ease_down (8) when it goes, which must be quick (run5: a lowering
         * spread over 0.5 s left 6.6 % of the frames over 16.67 ms); 0 or 1 at once. The scene
         * list's deferred verdicts take the previous frame's distance (cull.c vd_same_far) */
        const int eu = hal_option("adapt_ease", 32), ed = hal_option("adapt_ease_down", 8);
        ease_up = eu > 1 ? 1.0f / (float)eu : 1.0f;
        ease_down = ed > 1 ? 1.0f / (float)ed : 1.0f;
        /* The draws' brake (adapt_draws, owner 2026-11-27, « M1 »: run7's slow frames were the detail
         * coming back, 360 draws against 184). Core 0's time a frame follows its draws (~25 us each on
         * the special course); upd, its average us a draw (all of the frame's work over its draws, so
         * the budget 14.5 ms / upd is low far from it and exact at it: base + c d = 14.5 ms when
         * d = 14.5 ms d / (base + c d)). A way back up stops where it is once the draws pass room
         * (adapt_room, 95 %) of that budget, the step undone in the pressure and remembered as an
         * overload; no new step up while the draws are over 90 % of room. 0: the controller alone. */
        brake_on = hal_option("adapt_draws", 1) != 0;
        /* adapt_up_pct (owner, 2026-11-27: « the way back up stops at 90 % of the CPU »): a step up only
         * with the window under that share of 16.67 ms, and a setting coming back stops once core 0's
         * last frames (over 4) reach it */
        const int um = hal_option("adapt_up_pct", 90);
        up_us = (uint32_t)((um < 50 ? 50 : um > 95 ? 95 : um) * 16667 / 100);
        use_cpu = hal_option("adapt_cpu", 1) != 0;
        /* adapt_geo (owner, 2026-11-27): a slow frame or window lowers the detail only when its draws
         * pass those core 0 is known to hold (draws_ok) by this percent; the game's own spikes, at the
         * same draws, leave it. 0: every slow frame lowers, as before */
        /* adapt_below (owner, 2026-11-27: « make going under 100 % harder: several frames over 100 % of
         * the CPU »): a lowering takes a setting under the game's own distance only when the window
         * holds this many frames over 16.67 ms of core 0; else it stops at 100 %. 0: no such step */
        const int bn = hal_option("adapt_below", 5);
        below_n = bn < 0 ? 0u : bn > 30 ? 30u : (unsigned)bn;
        const int gm = hal_option("adapt_geo", 10);
        geo_m = gm <= 0 ? -1.0f : (float)(gm > 100 ? 100 : gm) / 100.0f;
        const int rm = hal_option("adapt_room", 95);
        room = (float)(rm < 50 ? 50 : rm > 150 ? 150 : rm) / 100.0f;
        /* adapt_fz_late (owner 2026-11-27, « M4 »): a late frame that froze new meshes does not lower
         * the detail by itself (new geometry costs its first frames, then is drawn frozen); the window
         * still counts it. fz_new_max: the most meshes frozen a frame (0, the default: no quota) */
        fz_late = hal_option("adapt_fz_late", 1) != 0;
        const int fm = hal_option("fz_new_max", 0);
        ad_fz_max = fm > 0 ? (uint32_t)fm : 0u;
        /* off by default (owner, 2026-11-27 evening: « leave the way up for now, off by default »;
         * on in the enhanced defaults from 2026-11-20) */
        on = hal_option("draw_adapt", 0) != 0;
        if (on)
            fprintf(stderr, "[d3d] the adaptive detail: course %g, scenery %g, cars %g down to %g of the game's; draws' brake %s "
                    "(room %d %%), a late frame with new frozen meshes %s, frozen a frame %s%d\n",
                    (double)course_max, (double)far_max, (double)car_max, (double)adapt_lo, brake_on ? "on" : "off",
                    (int)(room * 100.0f + 0.5f), fz_late ? "left alone" : "lowers", ad_fz_max ? "at most " : "no limit ",
                    (int)ad_fz_max);
        d3d_adapt_on = on;
    }
    const uint32_t draws = ad_draws, fz_new = ad_fz_new;
    ad_draws = ad_fz_new = 0;
    if (!on)
        return;
    int act = 0, ease_dir = 0;
    /* What a frame costs (2026-11-23, owner: the cores nearly idle, the detail at its floor): the
     * time from one present to the next less the gate's and the harness's waits and less the game's
     * thread's wait for the render thread: core 0's own work. Core 1's (its lists less the present)
     * and the frames that missed a vblank with core 0 under 15.5 ms counted too until 2026-11-27;
     * they are logged only (owner: core 0 alone). */
    const uint64_t now = hal_now_us();
    uint64_t w_tot, b_tot, p_tot;
    hal_gfx_times(&w_tot, &b_tot, &p_tot);
    static uint64_t w_last, b_last, p_last;
    const uint64_t span = last ? now - last : 0, idle = d3d_idle_us;
    const uint64_t dw = w_tot - w_last, db = b_tot - b_last, dp = p_tot - p_last;
    w_last = w_tot, b_last = b_tot, p_last = p_tot;
    last = now, d3d_idle_us = 0;
    /* core 0's CPU time (owner, 2026-11-27: « the pressure stays at 1 in the race though core 0
     * rarely passes 80 % »; the release's log: 16.35 ms of « work » for a period of 16.37 ms, no
     * catch-up step): the wall clock less the known waits counted every blocked wait the game's
     * thread makes elsewhere (its Sleep calls, a lock, a file) as work the detail could cut. The
     * thread's own run time less the gate's busy wait is what the console's meter shows.
     * `adapt_cpu=0`: the wall clock as before. If that time runs faster than the wall clock (30
     * frames), the platform's figure is taken as wrong and the wall clock used, said once. */
    static uint64_t cpu_last;
    static int cpu_bad;
    const uint64_t cpu = use_cpu && cpu_bad < 30 ? hal_thread_cpu_us() : 0;
    const uint64_t dcpu = cpu && cpu_last && cpu >= cpu_last ? cpu - cpu_last : 0;
    cpu_last = cpu;
    if (!span)
        return;
    if (dcpu > span + span / 10 + 500u && ++cpu_bad == 30)
        fprintf(stderr, "[d3d] the adaptive detail: the thread's CPU time runs faster than the clock; the wall clock used\n");
    const uint64_t period = span > idle ? span - idle : 0;          /* as before: the frame's time */
    uint64_t core0 = period > dw ? period - dw : 0;                 /* the game's thread's own work */
    if (!b_tot && core0 > dp)                                       /* no render thread: its present apart */
        core0 -= dp;
    const uint64_t ccpu = dcpu > idle ? dcpu - idle : 0;            /* its CPU less the gate's busy wait */
    const uint64_t us = cpu && cpu_bad < 30 && dcpu ? ccpu : core0;
    load_ema = load_ema + ((float)us - load_ema) / 4.0f;
    load8 = load8 + ((float)us - load8) / 8.0f;
    adapt_load = load_ema / 16667.0f;
    const int gpu_miss = period > 17500u && us <= 15500u;           /* logged only */
    {                                                               /* the log: every 300 frames (~5 s) */
        static unsigned n, misses;
        static uint64_t s0, s1, sp;
        static uint64_t sd, sc;
        n++, s0 += core0, s1 += db, sp += period, misses += gpu_miss, sd += draws, sc += ccpu;
        if (n == 300) {
            fprintf(stderr, "[d3d] adaptive: core 0's CPU %.2f ms a frame (%s)\n", (double)sc / n / 1000.0,
                    cpu && cpu_bad < 30 ? "judged on" : "not used: the wall clock judged");
            sc = 0;
            fprintf(stderr, "[d3d] adaptive: pressure %.2f (course %g, scenery %g, cars %g); a frame: core 0 %.2f ms, core 1 %.2f ms, "
                    "period %.2f ms, GPU misses %u of 300; draws %.0f, budget %.0f (%.1f us a draw), brakes %u, late frames "
                    "with new frozen meshes left %u, freezes held %u, catch-up steps %u (not counted as work), slow frames left as the game's own %u, calm draws %.0f\n", (double)p, (double)course_cur, (double)far_cur,
                    (double)car_cur, (double)s0 / n / 1000.0, (double)s1 / n / 1000.0, (double)sp / n / 1000.0, misses,
                    (double)sd / n, upd > 0.0f ? (double)up_us / (double)upd : 0.0, (double)upd, brakes, fz_lates, ad_fz_held, d3d_catchup_n, spikes, (double)draws_ok);
            n = misses = 0, s0 = s1 = sp = sd = 0, brakes = fz_lates = ad_fz_held = d3d_catchup_n = spikes = 0;
        }
    }
    if (period > 200000u) {             /* a loading frame says nothing of the view */
        /* and the frames before it (the menus, the loads) neither: the next race starts at full
         * detail, lowered again only if its own frames need it (2026-11-26: the start-up's loads
         * had left the pressure at 1, every setting at its floor before the first race, and
         * Riviera's frames, rarely under 13.5 ms, never brought it back up) */
        win_n = win_at = 0, p_over = -1.0f, fc = 0, draws_ok = 0.0f;
        if (p != 0.0f || ease_to[1] >= 0.0f) {
            p = adapt_p = 0.0f, ease_to[0] = ease_to[1] = ease_to[2] = -1.0f;
            course_cur = course_max, far_cur = far_max, car_cur = car_max;
            fprintf(stderr, "[d3d] the adaptive detail: a load, back to full detail\n");
        }
        WORK_SET(WK_AD_ACT, 5);
        return;
    }
    if (draws >= 50u) {                         /* the draws' averages (adapt_draws): race frames */
        const float k = (float)us / (float)draws;
        upd = upd > 0.0f ? upd + (k - upd) / 32.0f : k;
    }
    draws_ema = draws_ema > 0.0f ? draws_ema + ((float)draws - draws_ema) / 4.0f : (float)draws;
    const float budget = upd > 0.0f ? (float)up_us / upd : 0.0f;
    const int braking = brake_on && budget > 0.0f;
    if (us < 13500u && draws >= 30u)
        draws_ok = draws_ok > 0.0f ? draws_ok + ((float)draws - draws_ok) / 64.0f : (float)draws;
    win[win_at] = us > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)us;
    wdr[win_at] = draws;
    win_at = (win_at + 1) % 30u;
    win_n += win_n < 30u;
    uint32_t w = 0;                                                 /* the window's 90th percentile */
    uint64_t m_sum = 0, sd_sum = 0;                                 /* its mean; the slow frames' draws */
    unsigned sd_n = 0, over100 = 0;                                 /* and its frames over 16.67 ms */
    for (unsigned i = 0; i < win_n; i++) {
        const unsigned k = (win_at + 30u - win_n + i) % 30u;
        m_sum += win[k];
        over100 += win[k] > 16667u;
        if (win[k] > 15500u)
            sd_sum += wdr[k], sd_n++;
    }
    const uint32_t m = win_n ? (uint32_t)(m_sum / win_n) : 0;
    /* more draws than core 0 is known to hold: the detail can help */
#define AD_GEO(d) (geo_m < 0.0f || draws_ok <= 0.0f || (float)(d) > draws_ok * (1.0f + geo_m))
    if (win_n >= 8u) {
        uint32_t v[30];
        for (unsigned i = 0; i < win_n; i++)
            v[i] = win[(win_at + 30u - win_n + i) % 30u];
        const unsigned rank = (win_n * 9u + 9u) / 10u - 1u;        /* ceil(0.9 n) - 1, from the smallest */
        for (unsigned i = 0; i <= rank; i++)                       /* a partial selection: the rank's smallest */
            for (unsigned j = i + 1; j < win_n; j++)
                if (v[j] < v[i]) {
                    const uint32_t t = v[i];
                    v[i] = v[j], v[j] = t;
                }
        w = v[rank];
    }
    if (ease_to[1] >= 0.0f) {                  /* on the way: a step a frame, smaller as it nears */
        float *cur[3] = {&course_cur, &far_cur, &car_cur};
        int left = 0;
        for (int i = 0; i < 3; i++)
            if (ease_to[i] - *cur[i] >= 0.002f)
                ease_dir |= 1;
        if ((ease_dir & 1) && ((braking && draws_ema > budget * room) || load8 > (float)up_us)) {
            /* the brake: what comes back stops where it is, the step undone, an overload remembered */
            for (int i = 0; i < 3; i++)
                if (ease_to[i] > *cur[i])
                    ease_to[i] = *cur[i];
            p = adapt_p = p + 0.05f > 1.0f ? 1.0f : p + 0.05f;
            p_over = p, since_over = 0;
            win_n = win_at = 0, fc = 0;
            act = 6, brakes++;
        }
        for (int i = 0; i < 3; i++) {
            const float d = ease_to[i] - *cur[i];
            if (d > -0.002f && d < 0.002f)
                *cur[i] = ease_to[i];
            else
                *cur[i] += d * (d < 0.0f ? ease_down : ease_up), left = 1, ease_dir |= d < 0.0f ? 2 : 0;
        }
        if (!left)
            ease_to[0] = ease_to[1] = ease_to[2] = -1.0f;
    }
    /* (owner, 2026-11-27, run6: the pressure still swung 0 <-> 0.8) a frame really late lowers at once,
     * not after the window; the pressure an overload left is remembered for 10 s (600 frames): coming
     * back past it needs 120 frames since the last change with the window under 13.5 ms, so the detail
     * settles under the level that overloaded instead of climbing back to it */
    fc++;
    if (p_over >= 0.0f && ++since_over >= 600u)
        p_over = -1.0f;
    float q = p;
    int late = us > 16670u && fc >= 4u;
    if (late && fz_late && fz_new) {            /* new meshes frozen in it: left to the window */
        late = 0, act = 7, fz_lates++;
    }
    if (late && !AD_GEO(draws))                 /* the game's own spike: the detail would not help */
        late = 0, act = 8, spikes++;
    int win_over = win_n >= 10u && w > 15500u;
    if (win_over && !AD_GEO(sd_n ? sd_sum / sd_n : 0)) {
        win_over = 0;
        if (!act)
            act = 8;
        if (fc % 30u == 0u)
            spikes++;
    }
    /* up only while the draws leave room (adapt_draws) */
    const int up_ok = !braking || draws_ema < budget * room * 0.9f;
    if (late || win_over) {                     /* down fast: a notch, one more a ms past 15.5, at most 4 */
        act = late ? 1 : 2;
        const uint32_t x = late && us > w ? (uint32_t)us : w;
        q += step * (float)(1u + ((x - 15500u) / 1000u > 3u ? 3u : (x - 15500u) / 1000u));
        q = q > 1.0f ? 1.0f : q;
        p_over = q, since_over = 0;
    } else if (p_over >= 0.0f && p - 0.05f < p_over) {   /* near the level that overloaded: slowly */
        if (fc >= 120u && win_n >= 30u && m < 13500u && up_ok)
            q -= 0.05f, act = 3;
    } else if (win_n >= 8u && m < up_us && up_ok) /* up while the window's mean is under adapt_up_pct */
        q -= 0.05f, act = 4;
    q = q < 0.0f ? 0.0f : q > 1.0f ? 1.0f : q;
    const unsigned over100_at = over100;        /* the window's count, before the change resets it */
    if (q != p) {
        const int down = q > p;
        p = adapt_p = q;
        win_n = win_at = 0, fc = 0;
        /* Two orders (owner, 2026-11-27: « the course first on the way back up, the way up stopping
         * at 90 % of the CPU »; then « all come back, some faster »). Down, the least visible first: course_lod over p 0-0.5, draw_far 0.25-0.85,
         * lod_far 0.6-1. Up (adapt_up): all three back to 100 % together, then all on to their values, the
         * course the fastest (« 90 % » was the CPU: adapt_up_pct above). Each setting only goes the change's way from where it
         * is going (a lowering never raises one, a rise never lowers one), so the two orders
         * never make a setting jump back. */
        float *cur[3] = {&course_cur, &far_cur, &car_cur};
        const float mx[3] = {course_max, far_max, car_max};
        static const float dn[3][2] = {{0.0f, 0.5f}, {0.25f, 0.85f}, {0.6f, 1.0f}};
        static const float upr[3] = {0.45f, 0.2f, 0.0f};   /* adapt_up: where each reaches its value */
        for (int i = 0; i < 3; i++) {
            const float from = ease_to[i] >= 0.0f ? ease_to[i] : *cur[i];
            if (down) {
                float t = adapt_part(p, dn[i][0], dn[i][1], mx[i]);
                const float hold = mx[i] < 1.0f ? mx[i] : 1.0f;      /* the game's own distance */
                if (t < hold && below_n && over100_at < below_n)
                    t = hold;                                        /* adapt_below: not under 100 % yet */
                ease_to[i] = t < from ? t : from;
            } else {
                const float t = adapt_up(p, upr[i], mx[i]);
                ease_to[i] = t > from ? t : from;
            }
        }
        static unsigned changes;
        changes++;
        if (!(changes & (changes - 1)))
            fprintf(stderr, "[d3d] the adaptive detail: %u changes, now pressure %.2f (towards course %g, scenery %g, cars %g)\n",
                    changes, (double)p, (double)ease_to[0], (double)ease_to[1], (double)ease_to[2]);
    } else if (act >= 1 && act <= 4)
        act = 0;                                /* at the bounds: nothing moved */
    WORK_SET(WK_AD_CORE0_US, us > 0xFFFFFFFFu ? 0xFFFFFFFFu : us);
    WORK_SET(WK_AD_WIN_US, w);
    WORK_SET(WK_AD_P, p * 1000.0f + 0.5f);
    WORK_SET(WK_AD_COURSE, course_cur * 1000.0f + 0.5f);
    WORK_SET(WK_AD_FAR, far_cur * 1000.0f + 0.5f);
    WORK_SET(WK_AD_CAR, car_cur * 1000.0f + 0.5f);
    WORK_SET(WK_AD_ACT, act);
    WORK_SET(WK_AD_EASE, ease_dir);
    WORK_SET(WK_AD_BUDGET, braking ? budget + 0.5f : 0.0f);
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
