/* hal_switch.c — src/hal on the Nintendo Switch (docs/design.md D16): the
 * controllers as one game pad, the sound through audout, and an OpenGL
 * context of Mesa (devkitPro's switch-mesa, nouveau on the console's GPU)
 * through EGL for platform/gl/gfx_gl.c (gl_host.h). No keys: the game reads
 * the pad through the target's xinput patch. */
#include <errno.h>
#include <malloc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <switch.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include "hal.h"
#include "gl_host.h"
#include "nx_host.h"
#include "graphics.h"
#include "swkbd.h"
#include "gfx_gl.h"

uint32_t hle_guest_guard_check(uint32_t w[8]);   /* pcrecomp's guest_mem.c (PCR-46) */

static uint8_t keys[256];               /* no keys: all up (hal_keyboard) */
#define PLAYERS 2                       /* the game's two players (its split screen): Npad No1 (and the handheld), No2 */
static PadState pads[PLAYERS];
static const char *pad_kind(uint32_t style);
static uint32_t lone_joycon(const PadState *pad, uint32_t style);
static int pad_ready;
static int quit;

/* ---- options.txt ----
 * sdmc:/switch/sr2/port/options.txt, lines `name=value` (spaces allowed
 * around the name and the `=`; `#` lines are comments), read once at the
 * first call. An option not named there is `def`; when named twice, the first
 * counts. The same reading as the PS Vita's (platform/vita/system/hal_vita.c). */
static const char *opt_line_end(const char *l)
{
    while (*l && *l != '\n' && *l != '\r')
        l++;
    return l;
}

/* a line's value: a whole number, then nothing but spaces or a # comment */
static int opt_number(const char *q, const char *e, long *out)
{
    char *end;
    while (q < e && (*q == ' ' || *q == '\t'))
        q++;
    if (q == e)
        return 0;
    errno = 0;
    const long v = strtol(q, &end, 0);
    if (end == q || errno == ERANGE || v < -0x7fffffffL || v > 0x7fffffffL)
        return 0;
    for (const char *r = end; r < e && *r != '#'; r++)
        if (*r != ' ' && *r != '\t')
            return 0;
    *out = v;
    return 1;
}

/* the options whose value sizes memory, indexes a table or divides: brought
 * inside their bounds (said once in sr2.log) rather than crash the console */
static const struct { const char *name; int lo, hi; } opt_bounds[] = {
    {"mipmaps", 0, 2},          {"mip_bias", -40, 40},      {"aniso", 0, 1},
    {"catchup", 0, 2},          {"light_shader", 0, 2},     {"lang", 0, 4},
    {"pad_curve", 25, 400},     {"resolution", 0, 1080},     {"lod_bias", -8, 8},        {"draw_far", 10, 1000},
    {"course_lod", 10, 1000},   {"lod_far", 10, 1000},      {"view_far", 10, 1000},
    {"freeze_kb", 0, 65536},    {"course_kb", 64, 65536},   {"fz_pf", 0, 4096},
    {"static_min", 1, 65536},   {"static_min_lit", 1, 65536}, {"navi_hold", 0, 600},
};
static unsigned char opt_warned[sizeof opt_bounds / sizeof opt_bounds[0]];

static int opt_lookup(const char *name, int def)
{
    static char *text;
    static int loaded;
    if (!loaded) {
        loaded = 1;
        FILE *f = fopen(PORT_DIR "/options.txt", "rb");
        if (f) {
            long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
            if (n > 0 && n < (1 << 20) && fseek(f, 0, SEEK_SET) == 0 && (text = (char *)malloc((size_t)n + 1))) {
                size_t got = fread(text, 1, (size_t)n, f);
                text[got] = 0;
            }
            fclose(f);
        }
        for (const char *l = text; l && *l;) {
            const char *p = l, *e = opt_line_end(l);
            while (*p == ' ' || *p == '\t')
                p++;
            if (p < e && *p != '#')
                fprintf(stderr, "[opt] options.txt: %.*s\n", (int)(e - p), p);
            l = *e ? e + 1 : e;
        }
    }
    if (!text)
        return def;
    size_t len = strlen(name);
    for (const char *l = text; *l;) {
        const char *p = l, *e = opt_line_end(l);
        while (*p == ' ' || *p == '\t')
            p++;
        if (!strncmp(p, name, len)) {
            const char *q = p + len;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q == '=') {
                long v;
                if (opt_number(q + 1, e, &v))
                    return (int)v;
                fprintf(stderr, "[opt] options.txt: %.*s is not a number: %s=%d\n", (int)(e - p), p, name, def);
                return def;
            }
        }
        l = *e ? e + 1 : e;
    }
    return def;
}

int sr2_nx_option(const char *name, int def)
{
    if (!name || !*name)
        return def;
#ifdef SR2_START_MENU
    /* not named in options.txt: the graphics chosen at start (graphics.c), as the Vita's */
    int gv;
    if (sr2_gfx_option(name, &gv))
        def = gv;
#endif
    const int v = opt_lookup(name, def);
    for (unsigned i = 0; i < sizeof opt_bounds / sizeof opt_bounds[0]; i++)
        if (!strcmp(name, opt_bounds[i].name)) {
            const int c = v < opt_bounds[i].lo ? opt_bounds[i].lo : v > opt_bounds[i].hi ? opt_bounds[i].hi : v;
            if (c != v && !opt_warned[i]) {
                opt_warned[i] = 1;
                fprintf(stderr, "[opt] %s=%d is outside %d..%d: %d (the default is %d)\n", name, v,
                        opt_bounds[i].lo, opt_bounds[i].hi, c, def);
            }
            return c;
        }
    return v;
}

int hal_option(const char *name, int def)
{
    return sr2_nx_option(name, def);
}

/* ---- the window and the input ---- */
static EGLDisplay egl_dpy = EGL_NO_DISPLAY;     /* gl_host.h's context, below */

/* `msaa` (options.txt, or the start screen's « Antialiasing »): 0 none, 1 FXAA (the default of the
 * enhanced builds: the owner found 4x slow, 2026-12-06), 2 or 4 samples. devkitPro's Mesa offers no
 * multisampled window, so the samples are a multisampled framebuffer object of platform/gl, resolved when
 * shown; FXAA a pass of platform/gl's present over the race's frames */
static int aa_mode(void)
{
    const int m = sr2_nx_option("msaa", SR2_ENH(0, 1));
    return m == 1 || m == 2 || m == 4 ? m : 0;
}

int gl_host_fbo_samples(void)
{
    const int m = aa_mode();
    return m >= 2 ? m : 0;
}

int gl_host_post_aa(void)
{
    return aa_mode() == 1;
}

int hal_init(const char *title)
{
    (void)title;
    /* two players (owner, 2026-12-06: « que les 2 manettes soient prises en compte »), each a Pro
     * Controller, a Joy-Con pair, or one Joy-Con held sideways (the hold type Horizontal); the
     * handheld is player 1 */
    padConfigureInput(PLAYERS, HidNpadStyleSet_NpadStandard);
    hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal);
    padInitialize(&pads[0], HidNpadIdType_No1, HidNpadIdType_Handheld);
    padInitialize(&pads[1], HidNpadIdType_No2);
    pad_ready = 1;
    /* Mesa's context made here, on the game's thread, for the start screen and the programs; the render
     * thread takes it afterwards (gl_host_current) */
    if (!gl_host_current())
        return 0;
#ifdef SR2_START_MENU
    sr2_ui_start_menu();
#endif
    /* Every drawing program made now, at each start, with its progress screen (owner, 2026-12-06: the
     * loadings were very slow). devkitPro's Mesa keeps no shader cache (its disk_cache is built
     * empty): without this each program compiled at its first draw, in the loadings and the race's
     * start. The marker is removed first, so that gfxgl_compile_all makes them every time. */
    remove(gl_host_shaders_marker());
    gfxgl_compile_all(sr2_ui_progress);
    sr2_ui_done();
    eglMakeCurrent(egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);   /* for the render thread */
    return 0;
}

void hal_pump(void)
{
    /* the system's messages (HOME, sleep, the exit asked from the HOME menu):
     * appletMainLoop answers false when the app must close */
    if (!quit && !appletMainLoop()) {
        quit = 1;
        fprintf(stderr, "[hal] the system asks the app to close\n");
        fflush(stderr);
        exit(0);
    }
    if (pad_ready) {
        for (int i = 0; i < PLAYERS; i++)
            padUpdate(&pads[i]);
        sr2_kbd_tick(padGetButtons(&pads[0]) | padGetButtons(&pads[1]));   /* a text field: swkbd.c */
        static uint32_t styles[PLAYERS];
        for (int i = 0; i < PLAYERS; i++)
            if (padGetStyleSet(&pads[i]) != styles[i]) {
                styles[i] = padGetStyleSet(&pads[i]);
                fprintf(stderr, "[hal] player %d: %s\n", i + 1,
                        styles[i] ? pad_kind(lone_joycon(&pads[i], styles[i])) : "no controller");
            }
    }
}

int hal_quit_requested(void)
{
    return quit;
}

const uint8_t *hal_keyboard(void)
{
    {   /* the Switch's keyboard typing into a game text field (screens/swkbd.c) */
        static uint8_t held;
        const uint8_t k = sr2_kbd_key();
        if (held)
            keys[held] = 0;
        if (k)
            keys[k] = 0x80;
        held = k;
    }
    sr2_harness_live_keys(keys);
    const uint8_t *scripted = sr2_harness_keys();
    if (scripted)
        return scripted;
    sr2_harness_play_keys(keys);
    return keys;
}

/* The controllers, one game pad per player (player 1: Npad No1 or the handheld; player 2: No2), which the
 * target's xinput patch reads as Xbox pads 0 and 1 (src/dx6/xinput.c). A and B as the Switch's own games
 * use them (owner, 2026-12-06): A (right) confirms, the Xbox A, B (bottom) goes back, the Xbox B; Y (left)
 * the Xbox X, X (top) its Y; + and - Start and Back, the stick clicks the stick buttons, the d-pad the
 * hat. Both shoulders of a side are one pedal (owner): R and ZR the accelerator (the right trigger), L
 * and ZL the brake (the left one), digital; no Xbox shoulder button (LB, RB), as on the PS Vita. Two
 * additions, as on the PS Vita: the d-pad's left and right also steer at full lock, and the right
 * stick's y is an analog accelerator (up) and brake (down).
 *
 * One Joy-Con held sideways (owner: « les 2 types de manettes »): libnx's pad gives its buttons by their
 * names, so they are turned here to where they sit sideways, the right one confirming as the A of a
 * pair: the left Joy-Con's Down, Left, Up, Right are A, B, Y, X; the right one's X, A, Y, B are A, B, Y,
 * X. SR (right, on top) accelerates, SL (left) brakes; its + or - is Start; its stick steers, turned a
 * quarter here (HID gives it as held upright, seen by the owner on the console; options.txt
 * `joy_rotate=0` leaves it so). None while a
 * scenario plays (the harness's keys only). */
#define STICK_DEAD 6000                         /* of 32767: the right stick's rest */
static int16_t pedal(int d)                     /* a right-stick half, 0..32767 */
{
    if (d <= STICK_DEAD)
        return 0;
    int a = (d - STICK_DEAD) * 32767 / (28000 - STICK_DEAD);   /* full a little before the edge */
    return (int16_t)(a > 32767 ? 32767 : a);
}

static int16_t axis_of(int v)
{
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

static const char *pad_kind(uint32_t style)
{
    return style & HidNpadStyleTag_NpadHandheld ? "handheld"
         : style & HidNpadStyleTag_NpadFullKey  ? "Pro Controller"
         : style & HidNpadStyleTag_NpadJoyDual  ? "two Joy-Con"
         : style & HidNpadStyleTag_NpadJoyLeft  ? "left Joy-Con, sideways"
         : style & HidNpadStyleTag_NpadJoyRight ? "right Joy-Con, sideways"
         : "a controller";
}

/* a single Joy-Con's buttons as a full controller's (sideways); 0: not a single Joy-Con */
static uint64_t single_joycon(uint32_t style, uint64_t b)
{
    uint64_t o = 0;
    if (style & HidNpadStyleTag_NpadJoyLeft) {
        if (b & HidNpadButton_Down) o |= HidNpadButton_A;
        if (b & HidNpadButton_Left) o |= HidNpadButton_B;
        if (b & HidNpadButton_Up) o |= HidNpadButton_Y;
        if (b & HidNpadButton_Right) o |= HidNpadButton_X;
        if (b & HidNpadButton_LeftSR) o |= HidNpadButton_ZR;
        if (b & HidNpadButton_LeftSL) o |= HidNpadButton_ZL;
        if (b & HidNpadButton_Minus) o |= HidNpadButton_Plus;
        if (b & HidNpadButton_StickL) o |= HidNpadButton_StickL;
    } else {
        if (b & HidNpadButton_X) o |= HidNpadButton_A;
        if (b & HidNpadButton_A) o |= HidNpadButton_B;
        if (b & HidNpadButton_Y) o |= HidNpadButton_X;
        if (b & HidNpadButton_B) o |= HidNpadButton_Y;
        if (b & HidNpadButton_RightSR) o |= HidNpadButton_ZR;
        if (b & HidNpadButton_RightSL) o |= HidNpadButton_ZL;
        if (b & HidNpadButton_Plus) o |= HidNpadButton_Plus;
        if (b & HidNpadButton_StickR) o |= HidNpadButton_StickL;
    }
    return o;
}

/* a player's style, with a Joy-Con alone seen as held sideways: the system reports one Joy-Con of a
 * pair whose other half is off as the pair (JoyDual), one side connected; detected here, no setting */
static uint32_t lone_joycon(const PadState *pad, uint32_t style)
{
    if (!(style & HidNpadStyleTag_NpadJoyDual) || (style & (HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadFullKey)))
        return style;
    const uint32_t at = padGetAttributes(pad);
    const int lc = !!(at & HidNpadAttribute_IsLeftConnected), rc = !!(at & HidNpadAttribute_IsRightConnected);
    if (lc == rc)
        return style;
    return lc ? HidNpadStyleTag_NpadJoyLeft : HidNpadStyleTag_NpadJoyRight;
}

static int player_here(int i)
{
    return padIsConnected(&pads[i]);
}

int hal_pad_count(void)
{
    if (sr2_harness_keys() || !pad_ready)
        return 0;
    return player_here(1) ? 2 : 1;              /* player 1 always there (as before); player 2 when connected */
}

/* player i's buttons as a full controller's and its two sticks (a single Joy-Con's turned for the
 * sideways hold); also the start screen's (screens/ui.cpp: update 1, before the game reads them) */
uint64_t sr2_nx_pad_read(int i, int update, HidAnalogStickState *l_out, HidAnalogStickState *r_out)
{
    PadState *pad = &pads[i];
    if (update)
        padUpdate(pad);
    uint32_t style = padGetStyleSet(pad);
    uint64_t b = padGetButtons(pad);
    HidAnalogStickState l = padGetStickPos(pad, 0), r = padGetStickPos(pad, 1);
    style = lone_joycon(pad, style);
    const int single = (style & (HidNpadStyleTag_NpadJoyLeft | HidNpadStyleTag_NpadJoyRight)) &&
                       !(style & (HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadFullKey | HidNpadStyleTag_NpadJoyDual));
    if (single) {
        const HidAnalogStickState s = style & HidNpadStyleTag_NpadJoyLeft ? l : r;
        l = s, r = (HidAnalogStickState){ 0, 0 };
        if (sr2_nx_option("joy_rotate", 1)) {   /* the stick turned here (HID does not): left a quarter, right the other way */
            const int left = !!(style & HidNpadStyleTag_NpadJoyLeft);
            l = (HidAnalogStickState){ left ? -s.y : s.y, left ? s.x : -s.x };
        }
        b = single_joycon(style, b);
    }
    *l_out = l, *r_out = r;
    return b;
}

int hal_pad_state(int i, hal_pad *out)
{
    static const uint64_t BUTTONS[10] = {
        HidNpadButton_A, HidNpadButton_B, HidNpadButton_Y, HidNpadButton_X, 0, 0,   /* no LB, RB: L, R are pedals */
        HidNpadButton_Minus, HidNpadButton_Plus, HidNpadButton_StickL, HidNpadButton_StickR,
    };
    static const int32_t HAT[3][3] = { { 31500, 0, 4500 }, { 27000, -1, 9000 }, { 22500, 18000, 13500 } };
    if (i < 0 || i >= PLAYERS || !pad_ready || sr2_harness_keys() || (i > 0 && !player_here(i)))
        return 0;
    memset(out, 0, sizeof *out);
    if (sr2_kbd_blocks_pad()) {                 /* the system's keyboard has the pad (swkbd.c) */
        out->hat = HAT[1][1];
        return 1;
    }
    HidAnalogStickState l, r;
    const uint64_t b = sr2_nx_pad_read(i, 0, &l, &r);
    const int up = !!(b & HidNpadButton_Up), down = !!(b & HidNpadButton_Down);
    const int left = !!(b & HidNpadButton_Left), right = !!(b & HidNpadButton_Right);
    out->axis[0] = left != right ? (left ? -32768 : 32767) : axis_of(l.x);
    out->axis[1] = axis_of(-l.y);               /* DirectInput: up is negative */
    const int16_t gas = pedal(r.y), brake = pedal(-r.y);
    out->axis[2] = b & (HidNpadButton_ZR | HidNpadButton_R) ? 32767 : gas;
    out->axis[5] = b & (HidNpadButton_ZL | HidNpadButton_L) ? 32767 : brake;
    /* the right stick is the pedals only: not passed on as a stick */
    for (int k = 0; k < 10; k++)
        out->button[k] = BUTTONS[k] && (b & BUTTONS[k]) ? 1 : 0;
    out->hat = HAT[1 - up + down][1 - left + right];
    return 1;
}

const char *hal_pad_name(int i)
{
    return i == 0 ? "Nintendo Switch 1" : i == 1 ? "Nintendo Switch 2" : NULL;
}

uint64_t hal_bench_ns(void)
{
    return armTicksToNs(armGetSystemTick());
}

/* ---- gl_host.h: one EGL context of Mesa, made by the first thread that
 * asks (the render thread, platform/gl/gfx_thread.c) ---- */
static EGLSurface egl_surf = EGL_NO_SURFACE;
static EGLContext egl_ctx = EGL_NO_CONTEXT;
static EGLConfig egl_cfg;
static uint32_t win_w, win_h;           /* the window's buffers (out_size at their making) */
static void window_report(const char *when);
static int ctx_state;                   /* 0 not tried, 1 ready, -1 failed */
static int ctx_es;                      /* an OpenGL ES 2 context (the fallback) */

/* the screen's size: the TV's 1920x1080 docked, the console's 1280x720 handheld (owner, 2026-12-06: followed
 * when the console is docked or undocked); appletGetOperationMode reads the mode libnx keeps (appletMainLoop) */
static void out_size(uint32_t *w, uint32_t *h)
{
    const int docked = appletGetOperationMode() == AppletOperationMode_Console;
    *w = docked ? 1920 : 1280, *h = docked ? 1080 : 720;
}

/* platform/gl's render size for a game of w x h: the screen's height, the game's aspect */
void gl_host_render_size(uint32_t w, uint32_t h, uint32_t *out_w, uint32_t *out_h)
{
    uint32_t ow, oh;
    out_size(&ow, &oh);
    if (sr2_nx_option("render_follow", 1) == 0 || !h)  /* 0: the game's own size, scaled by the present */
        ow = w, oh = h;
    *out_h = oh, *out_w = (uint32_t)((uint64_t)w * oh / h);
}

static EGLContext make_context(EGLConfig cfg, int es)
{
    if (eglBindAPI(es ? EGL_OPENGL_ES_API : EGL_OPENGL_API) == EGL_FALSE)
        return EGL_NO_CONTEXT;
    /* desktop OpenGL in its compatibility profile: gfx_gl.c draws from client
     * arrays and its shaders are GLSL 1.20, as on Linux; ES 2.0 if refused */
    static const EGLint gl_attr[] = { EGL_CONTEXT_OPENGL_PROFILE_MASK_KHR, EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT_KHR,
                                      EGL_CONTEXT_MAJOR_VERSION_KHR, 2, EGL_CONTEXT_MINOR_VERSION_KHR, 1, EGL_NONE };
    static const EGLint es_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    return eglCreateContext(egl_dpy, cfg, EGL_NO_CONTEXT, es ? es_attr : gl_attr);
}

static int context_make(void)
{
    egl_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (egl_dpy == EGL_NO_DISPLAY || !eglInitialize(egl_dpy, NULL, NULL)) {
        fprintf(stderr, "[hal] EGL: no display (0x%x)\n", (unsigned)eglGetError());
        return 0;
    }
    for (int es = 0; es < 2; es++) {
        eglBindAPI(es ? EGL_OPENGL_ES_API : EGL_OPENGL_API);
        /* a plain window: the antialiasing is platform/gl's multisampled framebuffer (gl_host_fbo_samples) */
        EGLConfig cfg;
        EGLint n = 0;
        const EGLint cfg_attr[] = { EGL_RENDERABLE_TYPE, es ? EGL_OPENGL_ES2_BIT : EGL_OPENGL_BIT, EGL_RED_SIZE, 8,
                                    EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24,
                                    EGL_STENCIL_SIZE, 8, EGL_NONE };
        if (!eglChooseConfig(egl_dpy, cfg_attr, &cfg, 1, &n))
            n = 0;
        if (n < 1) {
            fprintf(stderr, "[hal] EGL: no %s config (0x%x)\n", es ? "ES 2" : "OpenGL", (unsigned)eglGetError());
            continue;
        }
        if (egl_surf == EGL_NO_SURFACE) {
            /* the window's buffers at the screen's size now (out_size; made again at a change of mode) */
            out_size(&win_w, &win_h);
            NWindow *win = nwindowGetDefault();
            nwindowSetDimensions(win, win_w, win_h);
            egl_surf = eglCreateWindowSurface(egl_dpy, cfg, (EGLNativeWindowType)win, NULL);
        }
        egl_cfg = cfg;
        if (egl_surf == EGL_NO_SURFACE) {
            fprintf(stderr, "[hal] EGL: no window surface (0x%x)\n", (unsigned)eglGetError());
            return 0;
        }
        egl_ctx = make_context(cfg, es);
        if (egl_ctx == EGL_NO_CONTEXT) {
            fprintf(stderr, "[hal] EGL: no %s context (0x%x)\n", es ? "ES 2" : "OpenGL compatibility", (unsigned)eglGetError());
            continue;
        }
        if (!eglMakeCurrent(egl_dpy, egl_surf, egl_surf, egl_ctx)) {
            fprintf(stderr, "[hal] EGL: cannot make the context current (0x%x)\n", (unsigned)eglGetError());
            return 0;
        }
        ctx_es = es;
        break;
    }
    if (egl_ctx == EGL_NO_CONTEXT)
        return 0;
    if (!gladLoadGL()) {
        fprintf(stderr, "[hal] glad could not load OpenGL\n");
        return 0;
    }
#ifdef SR2_PROF                         /* off by default in the measuring builds, as the Vita's: the swap then
                                           waits for the GPU only, which says whether it keeps up */
#define SR2_VSYNC_DEF 0
#else
#define SR2_VSYNC_DEF 1
#endif
    const int vsync = sr2_nx_option("vsync", SR2_VSYNC_DEF) != 0;
    eglSwapInterval(egl_dpy, vsync ? 1 : 0);
    fprintf(stderr, "[hal] %s: %s, %s; vsync %s\n", ctx_es ? "OpenGL ES" : "OpenGL", (const char *)glGetString(GL_VERSION),
            (const char *)glGetString(GL_RENDERER), vsync ? "on" : "off (options.txt)");
    window_report("at start");
    return 1;
}

int gl_host_current(void)
{
    if (ctx_state == 0)
        ctx_state = context_make() ? 1 : -1;
    /* made on the game's thread (hal_init), then taken by the render thread: current where asked */
    if (ctx_state == 1 && eglGetCurrentContext() != egl_ctx &&
        !eglMakeCurrent(egl_dpy, egl_surf, egl_surf, egl_ctx)) {
        fprintf(stderr, "[hal] EGL: the context cannot be made current here (0x%x)\n", (unsigned)eglGetError());
        return 0;
    }
    return ctx_state == 1;
}

void *gl_host_proc(const char *name)
{
    return (void *)eglGetProcAddress(name);
}

const char *gl_host_shader_head(void)
{
    /* desktop GL: the lights' loop bounded by their count (gfx_gl/programs.c SR2_LIGHT_LOOP_UNIFORM:
     * the 32 iterations unrolled took seconds in Mesa and nouveau); ES 2.0 needs a constant bound */
    return ctx_es ? "#version 100\nprecision highp float;\n" : "#version 120\n#define SR2_LIGHT_LOOP_UNIFORM 1\n";
}

void gl_host_size(int *w, int *h)
{
    /* the window's buffers as made (nwindowSetDimensions): eglQuerySurface gives 0x0 on devkitPro's Mesa
     * (sr2.log, 2026-12-06), so the fallback below took 1280x720 docked too (the picture in a corner) */
    if (win_w && win_h && egl_surf != EGL_NO_SURFACE) {
        *w = (int)win_w, *h = (int)win_h;
        return;
    }
    EGLint ew = 0, eh = 0;
    if (egl_surf != EGL_NO_SURFACE && eglQuerySurface(egl_dpy, egl_surf, EGL_WIDTH, &ew) &&
        eglQuerySurface(egl_dpy, egl_surf, EGL_HEIGHT, &eh) && ew > 0 && eh > 0)
        *w = ew, *h = eh;
    else
        *w = NX_SCREEN_W, *h = NX_SCREEN_H;
}

/* the window as EGL, libnx and GL see it, for the log (the dock's picture in a corner, owner 2026-12-06) */
static void window_report(const char *when)
{
    EGLint ew = 0, eh = 0;
    eglQuerySurface(egl_dpy, egl_surf, EGL_WIDTH, &ew);
    eglQuerySurface(egl_dpy, egl_surf, EGL_HEIGHT, &eh);
    u32 nw = 0, nh = 0;
    nwindowGetDimensions(nwindowGetDefault(), &nw, &nh);
    GLint vp[4] = { 0, 0, 0, 0 };
    glGetIntegerv(GL_VIEWPORT, vp);
    fprintf(stderr, "[hal] %s: EGL surface %dx%d, nwindow %ux%u, GL viewport %d,%d %dx%d, mode %s\n", when, (int)ew,
            (int)eh, (unsigned)nw, (unsigned)nh, (int)vp[0], (int)vp[1], (int)vp[2], (int)vp[3],
            appletGetOperationMode() == AppletOperationMode_Console ? "docked" : "handheld");
}

/* docked or undocked: the window's buffers made again at the new screen's size, on the render thread
 * (its context current), between two pictures; platform/gl then draws at it from the next frame */
static void window_follow(void)
{
    uint32_t w, h;
    out_size(&w, &h);
    if (w == win_w && h == win_h)
        return;
    const uint64_t t0 = armGetSystemTick();
    eglMakeCurrent(egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(egl_dpy, egl_surf);
    NWindow *win = nwindowGetDefault();
    const Result rc = nwindowSetDimensions(win, w, h);
    egl_surf = eglCreateWindowSurface(egl_dpy, egl_cfg, (EGLNativeWindowType)win, NULL);
    if (egl_surf == EGL_NO_SURFACE || !eglMakeCurrent(egl_dpy, egl_surf, egl_surf, egl_ctx)) {
        fprintf(stderr, "[hal] the window at %ux%u could not be made (0x%x, rc 0x%x)\n", (unsigned)w, (unsigned)h,
                (unsigned)eglGetError(), (unsigned)rc);
        return;
    }
    eglSwapInterval(egl_dpy, sr2_nx_option("vsync", SR2_VSYNC_DEF) != 0 ? 1 : 0);
    fprintf(stderr, "[hal] %s: the window at %ux%u (was %ux%u), %llu us\n", h == 1080 ? "docked" : "handheld",
            (unsigned)w, (unsigned)h, (unsigned)win_w, (unsigned)win_h,
            (unsigned long long)(armTicksToNs(armGetSystemTick() - t0) / 1000u));
    win_w = w, win_h = h;
    window_report("after the change");
}

void gl_host_swap(void)
{
    eglSwapBuffers(egl_dpy, egl_surf);
    window_follow();
    static unsigned swaps;
    static int told;
    if (!told && swaps++ % 600 == 0) {          /* the guard past the guest's window (pcrecomp PCR-46) */
        uint32_t w[8];
        const uint32_t at = hle_guest_guard_check(w);
        if (at) {
            told = 1;
            fprintf(stderr, "[mem] the guest wrote past its window, from guest 0x%08x: %08x %08x %08x %08x %08x %08x %08x %08x "
                    "(the guard took it: no host memory overwritten)\n", (unsigned)at, (unsigned)w[0], (unsigned)w[1],
                    (unsigned)w[2], (unsigned)w[3], (unsigned)w[4], (unsigned)w[5], (unsigned)w[6], (unsigned)w[7]);
        }
    }
}

void gl_host_picture(uint32_t w, uint32_t h)        /* the screen is fixed: present scales */
{
    (void)w, (void)h;
}

int gl_host_direct(void)                /* never on the window: the framebuffer object, multisampled or not */
{
    return 0;
}

/* the drawing cases a former start drew (gfxgl_compile_all makes them with the known ones) */
const char *gl_host_program_path(void)
{
    return PORT_DIR "/programs.txt";
}

/* written by gfxgl_compile_all, removed by hal_init before it: every program made at each start */
const char *gl_host_shaders_marker(void)
{
    return PORT_DIR "/shaders.ok";
}

/* GL_EXT_texture_filter_anisotropic at the context's maximum, when it has the
 * extension (as on Linux) */
void gl_host_tex_aniso(int on)
{
    static float max = -1.0f;
    if (max < 0.0f) {
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        max = 0.0f;
        if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic"))
            glGetFloatv(0x84FF, &max);          /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */
        fprintf(stderr, "[gfx] anisotropic filtering: %s (%.0fx)\n", max > 1.0f ? "the GL extension" : "not available", max);
    }
    if (max > 1.0f)
        glTexParameterf(GL_TEXTURE_2D, 0x84FE, on ? max : 1.0f);   /* GL_TEXTURE_MAX_ANISOTROPY_EXT */
}

void gl_host_render_thread(void)
{
    sr2_cores_pin_render();
}

void gl_host_thread_report(void)
{
}

/* the waits between the game's thread and the render thread: a user-mode
 * event each (auto-cleared), waited on with the caller's timeout, signalled
 * by the other thread when the state it waits for may have changed */
static UEvent wake_ev[2];
static int wake_made;

void gl_host_wait(int who, unsigned us)
{
    if (!__atomic_load_n(&wake_made, __ATOMIC_ACQUIRE)) {
        svcSleepThread((int64_t)us * 1000);
        return;
    }
    waitSingle(waiterForUEvent(&wake_ev[who & 1]), (uint64_t)us * 1000);
}

void gl_host_wake(int who)
{
    if (__atomic_load_n(&wake_made, __ATOMIC_ACQUIRE))
        ueventSignal(&wake_ev[who & 1]);
}

__attribute__((constructor)) static void wake_init(void)
{
    ueventCreate(&wake_ev[0], true);
    ueventCreate(&wake_ev[1], true);
    __atomic_store_n(&wake_made, 1, __ATOMIC_RELEASE);
}

/* the auxiliary worker's wake-up (platform/common/aux_worker.c, its thread
 * on core 2): a counting semaphore of libnx */
static Semaphore aux_sema;
__attribute__((constructor)) static void aux_init(void)
{
    semaphoreInit(&aux_sema, 0);
}

void aux_host_wait(void)
{
    semaphoreWait(&aux_sema);
}

void aux_host_wake(void)
{
    semaphoreSignal(&aux_sema);
}

/* ---- the sound: src/dx6/dsound.c's mixer, at the game's 44 100 Hz, called
 * by a thread of its own on core 2 (cores.c), its blocks resampled to
 * audout's 48 000 Hz (linear: the sound is no game state) and queued, three
 * buffers of 20 ms; the thread waits while audout plays. `sound=0` in
 * options.txt leaves it off (the game then hears « no driver »). ---- */
#define OUT_FRAMES 960                          /* 20 ms at 48 kHz */
#define OUT_BUFS 3
#define SRC_FRAMES 512
static void (*audio_mix)(int16_t *out, int frames);
static AudioOutBuffer out_buf[OUT_BUFS];
static uint32_t out_rate = 48000;

static void resample(int16_t *out, int frames)
{
    static int16_t src[2 * SRC_FRAMES];
    static int src_n;                           /* frames held in src */
    static uint64_t pos;                        /* 32.32 frames into src */
    const uint64_t step = ((uint64_t)HAL_AUDIO_RATE << 32) / out_rate;
    for (int k = 0; k < frames; k++) {
        while ((int)(pos >> 32) + 1 >= src_n) {
            if (src_n > 0) {                    /* the last frame kept: it is the next one's left side */
                src[0] = src[2 * (src_n - 1)], src[1] = src[2 * (src_n - 1) + 1];
                pos -= (uint64_t)(src_n - 1) << 32;
                src_n = 1;
            }
            audio_mix(src + 2 * src_n, SRC_FRAMES - src_n);
            src_n = SRC_FRAMES;
        }
        const int i = (int)(pos >> 32);
        const int32_t f = (int32_t)((pos >> 16) & 0xffff);
        for (int c = 0; c < 2; c++) {
            const int32_t a = src[2 * i + c], b = src[2 * i + 2 + c];
            out[2 * k + c] = (int16_t)(a + (((b - a) * f) >> 16));
        }
        pos += step;
    }
}

static void *audio_thread(void *arg)
{
    (void)arg;
    for (int k = 0; k < OUT_BUFS; k++) {
        resample((int16_t *)out_buf[k].buffer, OUT_FRAMES);
        audoutAppendAudioOutBuffer(&out_buf[k]);
    }
    for (;;) {
        AudioOutBuffer *done = NULL;
        u32 n = 0;
        if (R_FAILED(audoutWaitPlayFinish(&done, &n, UINT64_MAX)) || !done || !n)
            continue;
        resample((int16_t *)done->buffer, OUT_FRAMES);
        audoutAppendAudioOutBuffer(done);
    }
    return NULL;
}

int hal_audio_open(void (*mix)(int16_t *out, int frames))
{
    if (!sr2_nx_option("sound", 1)) {
        fprintf(stderr, "[hal] audio: off (options.txt)\n");
        return -1;
    }
    Result rc = audoutInitialize();
    if (R_SUCCEEDED(rc))
        rc = audoutStartAudioOut();
    if (R_FAILED(rc)) {
        fprintf(stderr, "[hal] audio: audout failed (0x%x)\n", (unsigned)rc);
        return -1;
    }
    out_rate = audoutGetSampleRate();
    if (!out_rate || audoutGetChannelCount() != 2 || audoutGetPcmFormat() != PcmFormat_Int16) {
        fprintf(stderr, "[hal] audio: audout's format is not 16-bit stereo (%u Hz, %u channels)\n", (unsigned)out_rate,
                (unsigned)audoutGetChannelCount());
        audoutExit();
        return -1;
    }
    const size_t bytes = (OUT_FRAMES * 4 + 0xfff) & ~(size_t)0xfff;
    for (int k = 0; k < OUT_BUFS; k++) {
        void *p = memalign(0x1000, bytes);
        if (!p) {
            audoutExit();
            return -1;
        }
        memset(p, 0, bytes);
        out_buf[k] = (AudioOutBuffer){ .buffer = p, .buffer_size = bytes, .data_size = OUT_FRAMES * 4, .data_offset = 0 };
    }
    audio_mix = mix;
    pthread_t t;
    if (pthread_create(&t, NULL, audio_thread, NULL)) {       /* on core 2 (cores.c) */
        fprintf(stderr, "[hal] audio: no thread\n");
        audoutExit();
        return -1;
    }
    pthread_detach(t);
    fprintf(stderr, "[hal] audio: audout at %u Hz, the game's %d Hz resampled, %d buffers of %d frames\n", (unsigned)out_rate,
            HAL_AUDIO_RATE, OUT_BUFS, OUT_FRAMES);
    return 0;
}
