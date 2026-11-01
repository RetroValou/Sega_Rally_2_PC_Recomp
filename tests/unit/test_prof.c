/* test_prof.c — the performance probe's arithmetic (src/hal/prof.h,
 * platform/common/prof.c), no game and no GPU: known triangles give known
 * screen areas, a window is reported, the ablations cycle. The report goes
 * to a file (stderr is redirected) and is read back. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "prof.h"

/* the render target's size, which the platform owns (platform/gl/gfx_gl.c) */
uint32_t hal_gfx_w = 640, hal_gfx_h = 480;

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stdout, "FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

/* a vertex at clip-space (x, y), w = 1 */
static hal_vertex V(float x, float y)
{
    hal_vertex v;
    memset(&v, 0, sizeof v);
    v.x = x, v.y = y, v.w = 1;
    return v;
}

static hal_draw_state state(void)
{
    hal_draw_state s;
    memset(&s, 0, sizeof s);
    s.vp_w = HAL_GFX_W, s.vp_h = HAL_GFX_H;
    s.z_test = 1;
    return s;
}

/* the last report's "screens drawn: all X blend Y ..." */
static int screens(const char *log, const char *name, double *out)
{
    char key[32];
    const char *p = strstr(log, "screens drawn:");
    if (!p)
        return 0;
    snprintf(key, sizeof key, " %s ", name);
    p = strstr(p, key);
    if (!p)
        return 0;
    *out = atof(p + strlen(key));
    return 1;
}

static char *slurp(const char *name)
{
    static char buf[1 << 16];
    FILE *f = fopen(name, "r");
    size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
    if (f)
        fclose(f);
    buf[n] = 0;
    return buf;
}

int main(void)
{
    const char *log = "test_prof.log";
    FILE *cfg = fopen("prof.cfg", "w");
    fputs("interval=4\nsettle=0\ncsv=0\n# a comment\n", cfg);
    fclose(cfg);
    if (!freopen(log, "w", stderr))
        return 2;
    sr2_prof_init();
    CHECK(sr2_prof_cfg_int("interval", 0) == 4);
    CHECK(sr2_prof_cfg_int("nothing", 7) == 7);

    hal_draw_state s = state();
    /* the whole screen as two triangles: one screen */
    const hal_vertex quad[4] = { V(-1, -1), V(1, -1), V(1, 1), V(-1, 1) };
    const uint16_t qi[6] = { 0, 1, 2, 0, 2, 3 };
    /* half of it: a right triangle on the left half's diagonal */
    const hal_vertex half[3] = { V(-1, -1), V(1, -1), V(1, 1) };
    /* a triangle crossing the near plane (w <= 0) is not measured */
    hal_vertex bad[3] = { V(-1, -1), V(1, -1), V(1, 1) };
    bad[1].w = -1;

    for (int f = 0; f < 5; f++) {             /* the first frame only sets the clock */
        hal_draw_state a = s, b = s, c = s;
        PROF_DRAW(&a, HAL_TRIANGLES, quad, 4, qi, 6);           /* 1.0, opaque */
        b.blend = 1, b.texture = 3, b.colorkey = 1, b.fog = 1, b.z_test = 0;
        PROF_DRAW(&b, HAL_TRIANGLE_STRIP, quad, 4, NULL, 0);    /* the strip of the same quad: 1.0 */
        PROF_DRAW(&c, HAL_TRIANGLES, half, 3, NULL, 0);         /* 0.5 */
        PROF_DRAW(&c, HAL_TRIANGLE_FAN, quad, 4, NULL, 0);      /* a fan of the quad: 1.0 */
        PROF_DRAW(&c, HAL_TRIANGLES, bad, 3, NULL, 0);          /* near-clipped: 0 */
        c.vp_x = 0, c.vp_y = 0, c.vp_w = HAL_GFX_W / 2, c.vp_h = HAL_GFX_H;
        PROF_DRAW(&c, HAL_TRIANGLES, quad, 4, qi, 6);           /* scissor on the left half: 0.5 */
        sr2_prof_texture(64, 64);
        PROF_FRAME();
    }
    fflush(stderr);
    char *out = slurp(log);
    double v;
    CHECK(strstr(out, "[prof] #1 (window) mode=none"));
    CHECK(strstr(out, "frames=4"));
    CHECK(screens(out, "all", &v) && v > 3.99 && v < 4.01);     /* 1 + 1 + 0.5 + 1 + 0 + 0.5 */
    CHECK(screens(out, "blend", &v) && v > 0.99 && v < 1.01);
    CHECK(screens(out, "key", &v) && v > 0.99 && v < 1.01);
    CHECK(screens(out, "fog", &v) && v > 0.99 && v < 1.01);
    CHECK(screens(out, "tex", &v) && v > 0.99 && v < 1.01);
    CHECK(screens(out, "noz", &v) && v > 0.99 && v < 1.01);
    CHECK(strstr(out, "draws 6 "));
    CHECK(strstr(out, "near-clipped 1)"));
    CHECK(strstr(out, "texups 1.0 (0.02 MB)"));

    /* the ablations cycle: none -> nodraw -> ... -> back to none, and DOWN clears */
    CHECK(sr2_prof_ablate_mask == 0);
    sr2_prof_next_mode(1);
    CHECK(sr2_prof_ablate_mask == PROF_ABL_NODRAW && PROF_ABL(PROF_ABL_NODRAW));
    sr2_prof_next_mode(1);
    CHECK(sr2_prof_ablate_mask == PROF_ABL_TINY);
    sr2_prof_next_mode(-1);
    sr2_prof_next_mode(-1);
    CHECK(sr2_prof_ablate_mask == 0);
    sr2_prof_next_mode(-1);                   /* before none comes the last one */
    CHECK(sr2_prof_ablate_mask == PROF_ABL_NOBLIT);
    sr2_prof_next_mode(0);
    CHECK(sr2_prof_ablate_mask == 0);

    /* a mark reports what the window holds */
    PROF_FRAME();
    PROF_FRAME();
    sr2_prof_mark();
    fflush(stderr);
    CHECK(strstr(slurp(log), "[prof] mark 1"));

    remove("prof.cfg");
    remove(log);
    fprintf(stdout, failures ? "test_prof: %d failure(s)\n" : "test_prof: ok\n", failures);
    return failures != 0;
}
