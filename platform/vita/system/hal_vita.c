/* hal_vita.c — src/hal on the PS Vita: the console's controls as one game
 * pad (below) and vitaGL's context for platform/gl/gfx_gl.c (gl_host.h).
 * No keys: the game reads the pad through the target's xinput patch. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/audioout.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/display.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include "hal.h"
#include "gl_host.h"
#include "graphics.h"
#include "ime.h"
#include <psp2/appmgr.h>
/* the release asks Classic or Enhanced at start (graphics.c); the measuring builds keep their
 * build's defaults (a bench runs alone) */
#if !defined(SR2_PROF) && !defined(SR2_BENCH) && !defined(SR2_DRAWBENCH)
#define SR2_START_MENU 1
#endif
uint32_t hle_guest_guard_check(uint32_t w[8]);   /* pcrecomp's guest_mem.c (PCR-46) */
#include "gfx_gl.h"
#include "prof.h"
#include "vita.h"

static uint8_t keys[256];               /* no keys: all up (hal_keyboard) */
static unsigned pad_hidden;             /* buttons kept from the game (the screenshot's START+SELECT) */
static SceCtrlData pad;                 /* the last read, for hal_pad_state */
static int gl_ready;

#ifndef SR2_TITLE_ID
#define SR2_TITLE_ID "SRCH00002"
#endif

/* vitaGL's shader cache (HAVE_SHADER_CACHE): ux0:data/shader_cache/<title>/v2/
 * {v,f}/00..FF, one folder per first byte of a shader's hash, which vitaGL
 * makes only at its very first start (v/00 missing). A first start cut short
 * leaves folders missing, and a shader whose folder is missing is compiled
 * again at every start (a 4.5 s stall at each race start, measured). Each missing folder is made here, once per app (a
 * marker file after), without touching vitaGL: ~0.2 s a folder on a slow card,
 * paid only at the start that finds them missing. */
static void shader_cache_folders(void)
{
    static const char marker[] = PORT_DIR "/shader_cache_" SR2_TITLE_ID ".ok";
    SceIoStat st;
    if (sceIoGetstat(marker, &st) >= 0)
        return;
    char path[96];
    int made = 0, failed = 0;
    static const char *const parents[] = { "ux0:data/shader_cache", "ux0:data/shader_cache/" SR2_TITLE_ID,
                                           "ux0:data/shader_cache/" SR2_TITLE_ID "/v2",
                                           "ux0:data/shader_cache/" SR2_TITLE_ID "/v2/v",
                                           "ux0:data/shader_cache/" SR2_TITLE_ID "/v2/f" };
    for (unsigned k = 0; k < sizeof parents / sizeof parents[0]; k++)
        if (sceIoGetstat(parents[k], &st) < 0)
            sceIoMkdir(parents[k], 0777);
    for (int kind = 0; kind < 2; kind++)
        for (int i = 0; i < 256; i++) {
            snprintf(path, sizeof path, "ux0:data/shader_cache/" SR2_TITLE_ID "/v2/%c/%02X", kind ? 'f' : 'v', i);
            if (sceIoGetstat(path, &st) >= 0)
                continue;
            if (sceIoMkdir(path, 0777) >= 0)
                made++;
            else
                failed++;
        }
    fprintf(stderr, "[hal] vitaGL's shader cache: %d folders made, %d could not be (first start of this app)\n", made, failed);
    if (!failed) {
        FILE *f = fopen(marker, "w");
        if (f)
            fclose(f);
    }
}

#ifdef SR2_DIAG_APP
/* Screenshots (the diagnostics app only): START and
 * SELECT pressed together write the picture on the screen (the display's
 * buffer, as shown: msaa resolved, any size) to
 * ux0:data/sr2/port/screenshots/shot_NNNN.bmp; they accumulate during a run
 * and the folder is emptied at each start of the app. The game does not see
 * that START and SELECT press. The copy is made on the game's thread (its
 * frame is marked as a diagnostic's for the bench and the probe), the file
 * written by a thread on core 2. */
#include <pthread.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#define SHOT_DIR PORT_DIR "/screenshots"

typedef struct {
    uint8_t *bgr;                       /* bottom-up rows of w * 3 bytes, padded to 4 */
    uint32_t w, h, row;
    char path[96];
} shot_job;

static void *shot_write(void *arg)
{
    shot_job *j = (shot_job *)arg;
    FILE *f = fopen(j->path, "wb");
    if (f) {
        const uint32_t data = j->row * j->h, file = 54 + data;
        uint8_t hd[54] = { 'B', 'M' };
        const uint32_t v[] = { file, 0, 54, 40, j->w, j->h };
        for (int k = 0; k < 6; k++)
            memcpy(hd + 2 + 4 * k, &v[k], 4);
        hd[26] = 1, hd[28] = 24;        /* planes, bits per pixel */
        memcpy(hd + 34, &data, 4);
        fwrite(hd, 1, sizeof hd, f);
        fwrite(j->bgr, 1, data, f);
        fclose(f);
        fprintf(stderr, "[shot] %s (%ux%u)\n", j->path, (unsigned)j->w, (unsigned)j->h);
    } else
        fprintf(stderr, "[shot] cannot write %s\n", j->path);
    free(j->bgr);
    free(j);
    return NULL;
}

static void shot_take(void)
{
    static unsigned n;
    SceDisplayFrameBuf fb;
    memset(&fb, 0, sizeof fb);
    fb.size = sizeof fb;
    if (sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0 || !fb.base || !fb.width || !fb.height) {
        fprintf(stderr, "[shot] no display buffer\n");
        return;
    }
    shot_job *j = (shot_job *)calloc(1, sizeof *j);
    if (!j)
        return;
    j->w = fb.width, j->h = fb.height, j->row = (fb.width * 3 + 3) & ~3u;
    j->bgr = (uint8_t *)malloc((size_t)j->row * j->h);
    if (!j->bgr) {
        free(j);
        return;
    }
    PROF_WROTE();
    const uint32_t *src = (const uint32_t *)fb.base;     /* A8B8G8R8: bytes R, G, B, A */
    for (uint32_t y = 0; y < j->h; y++) {
        const uint32_t *r = src + (size_t)y * fb.pitch;
        uint8_t *o = j->bgr + (size_t)(j->h - 1 - y) * j->row;
        for (uint32_t x = 0; x < j->w; x++, o += 3) {
            const uint32_t px = r[x];
            o[0] = (uint8_t)(px >> 16), o[1] = (uint8_t)(px >> 8), o[2] = (uint8_t)px;
        }
    }
    SceIoStat st;
    do                                  /* the next free number (the folder is emptied at start) */
        snprintf(j->path, sizeof j->path, SHOT_DIR "/shot_%04u.bmp", ++n);
    while (sceIoGetstat(j->path, &st) >= 0 && n < 9999);
    {
        void sr2h_note(const char *what);       /* harness.c: events.txt at this step (a recording) */
        char note[128];
        snprintf(note, sizeof note, "vita screenshot %s", j->path);
        sr2h_note(note);
    }
    pthread_t t;
    if (pthread_create(&t, NULL, shot_write, j) == 0)
        pthread_detach(t);
    else
        shot_write(j);
}

/* at start: the folder made, the former run's shot_*.bmp removed (only ours) */
static void shot_folder_clear(void)
{
    sceIoMkdir(SHOT_DIR, 0777);
    SceUID d = sceIoDopen(SHOT_DIR);
    int removed = 0;
    if (d >= 0) {
        SceIoDirent e;
        char path[sizeof SHOT_DIR + 260];
        while (memset(&e, 0, sizeof e), sceIoDread(d, &e) > 0)
            if (!strncmp(e.d_name, "shot_", 5) && strstr(e.d_name, ".bmp")) {
                snprintf(path, sizeof path, SHOT_DIR "/%s", e.d_name);
                removed += sceIoRemove(path) >= 0;
            }
        sceIoDclose(d);
    }
    fprintf(stderr, "[shot] START+SELECT: a screenshot to " SHOT_DIR " (%d of the last run's removed)\n", removed);
}
#endif

/* ui.cpp: « Loading shaders... » and its bar (Dear ImGui) */
void sr2_ui_progress(int done, int total);
void sr2_ui_done(void);

static int direct;                     /* hal_init: the msaa option */

int gl_host_direct(void)
{
    return direct ? 2 : 0;                     /* multisampled */
}

const char *gl_host_shaders_marker(void)
{
    return PORT_DIR "/shaders_" SR2_TITLE_ID ".ok";
}

const char *gl_host_program_path(void)
{
    return PORT_DIR "/programs_" SR2_TITLE_ID ".txt";
}

int hal_init(const char *title)
{
    (void)title;
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
#ifdef SR2_DIAG_APP
    shot_folder_clear();
#endif
    /* vitaGL with its shader compiler on the console (needs the user's
     * ur0:data/libshacccg.suprx) */
    vglSetupRuntimeShaderCompiler(SHARK_OPT_UNSAFE, GL_TRUE, GL_TRUE, GL_TRUE);
    vglSetVDMBufferSize(2048u * 1024u);
    vglSetVertexBufferSize(8192u * 1024u);
    vglSetFragmentBufferSize(2048u * 1024u);
    vglSetUSSEBufferSize(128u * 1024u);
    vglSetParamBufferSize(16u * 1024u * 1024u);
    /* vitaGL's garbage collector thread on core 2 with the other threads
     * (cores.c): by default it may run on any core, the game's included */
    vglSetupGarbageCollector(0x10000100, SCE_KERNEL_CPU_MASK_USER_2);
    /* `msaa` (options.txt): the display's multisampling (2, 4), the picture
     * then drawn straight on it (gl_host_direct); 0 by default while the
     * console's speed is short (owner, 2026-11-09), 4 in the enhanced build */
    const int msaa = sr2_vita_option("msaa", SR2_ENH(0, 4));
    direct = msaa == 2 || msaa == 4;
    /* `buffers` (2): the display's buffers, 2 (at most one
     * picture waiting for the screen: less latency) or 3 (vitaGL's default) */
    const int buffers = sr2_vita_option("buffers", 2) == 3 ? 3 : 2;
    vglSetDisplayBufferCount(buffers);
    fprintf(stderr, "[hal] %d display buffers\n", buffers);
    vglInitExtended(0, VITA_SCREEN_W, VITA_SCREEN_H, 16 * 1024 * 1024,
                    msaa == 4 ? SCE_GXM_MULTISAMPLE_4X : msaa == 2 ? SCE_GXM_MULTISAMPLE_2X : SCE_GXM_MULTISAMPLE_NONE);
    fprintf(stderr, "[hal] msaa %dx: %s\n", direct ? msaa : 0, direct ? "drawn straight on the display" : "through a framebuffer object");
    shader_cache_folders();
    /* the swap waits for the screen's refresh (frames on
     * at even lengths, no tearing); the game's own 60 Hz gate then follows
     * the screen's rate (logged below) through the render thread. `vsync=0` in
     * options.txt: as before (a frame over 16.7 ms then shows at once
     * instead of waiting a refresh) */
    /* off by default in the measuring builds (owner, 2026-11-13: the swap then waits for the
     * GPU only, which says whether it keeps up, runs 28-30), on in the release */
#ifdef SR2_PROF
#define SR2_VSYNC_DEF 0
#else
#define SR2_VSYNC_DEF 1
#endif
    const int vsync = sr2_vita_option("vsync", SR2_VSYNC_DEF) != 0;
    vglWaitVblankStart(vsync ? GL_TRUE : GL_FALSE);
    float hz = 0;
    sceDisplayGetRefreshRate(&hz);      /* the screen's own rate (the game's gate runs at 60.000) */
    fprintf(stderr, "[hal] vsync %s, the screen refreshes at %.4f Hz\n", vsync ? "on" : "off (options.txt)", hz);
    gl_ready = 1;
    fprintf(stderr, "[hal] vitaGL: %s\n", (const char *)glGetString(GL_VERSION));
    /* what is left once newlib's heap (main.c) and vitaGL are made: the
     * margin a bigger guest window would take from */
    SceKernelFreeMemorySizeInfo fm = { .size = sizeof fm };
    if (sceKernelGetFreeMemorySize(&fm) >= 0)
        fprintf(stderr, "[hal] free memory: main %d KB, cdram %d KB, phycont %d KB\n", fm.size_user >> 10,
                fm.size_cdram >> 10, fm.size_phycont >> 10);
    /* a first start, or shaders changed by an update: every drawing program
     * made now, once, with a progress screen (vitaGL then keeps them in its
     * cache on the card) */
#ifdef SR2_START_MENU
    /* the graphics chosen (owner, 2026-11-20): the display's multisampling is made with vitaGL's
     * context, so a choice that changes it starts the application again (once) */
    sr2_ui_start_menu();
    if (sr2_vita_option("msaa", SR2_ENH(0, 4)) != msaa) {
        fprintf(stderr, "[hal] the antialiasing chosen differs: the application starts again\n");
        sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
    }
#endif
    if (gfxgl_compile_all(sr2_ui_progress))
        sr2_ui_done();
#ifdef SR2_START_MENU
    sr2_ui_done();                      /* the screen's resources, before the game draws */
#endif
    return 0;
}

void hal_pump(void)
{
    memset(&pad, 0, sizeof pad);
    sceCtrlPeekBufferPositive(0, &pad, 1);
#ifdef SR2_DIAG_APP
    {
        const unsigned both = SCE_CTRL_START | SCE_CTRL_SELECT;
        if ((pad.buttons & both) == both && !pad_hidden) {
            pad_hidden = both;          /* hidden from the game until both are up */
            shot_take();
        } else if (pad_hidden && !(pad.buttons & both))
            pad_hidden = 0;
    }
#endif
    /* no keys: the console's controls are the game pad below; as keys too,
     * circle would be escape (the race's pause) as well as B (handbrake) */
#ifdef SR2_PROF
    /* the probe (src/hal/prof.h): SELECT alone, released, reports and opens a
     * new window; SELECT held with RIGHT / LEFT picks the next / previous
     * ablation, with DOWN none. The game sees those d-pad presses too. */
    static unsigned prev;
    static int used;
    unsigned pressed = pad.buttons & ~prev;
    if (pad_hidden)                     /* START+SELECT, the screenshot's: no report */
        used = 1;
    if (pad.buttons & SCE_CTRL_SELECT) {
        if (pressed & SCE_CTRL_RIGHT)
            sr2_prof_next_mode(1), used = 1;
        else if (pressed & SCE_CTRL_LEFT)
            sr2_prof_next_mode(-1), used = 1;
        else if (pressed & SCE_CTRL_DOWN)
            sr2_prof_next_mode(0), used = 1;
    } else if (prev & SCE_CTRL_SELECT) {
        if (!used)
            sr2_prof_mark();
        used = 0;
    }
    prev = pad.buttons;
#endif
}

int hal_quit_requested(void)
{
    return 0;
}

const uint8_t *hal_keyboard(void)
{
#ifdef SR2_FREEZE_AUDIT
    /* a recording (record.c): the pad as the keyboard's default bindings (docs/game/musashi.md:
     * LEFT / RIGHT steer, X accelerator, C brake, UP / DOWN the gears and the menus, V the view,
     * RETURN select or pause on cross, ESCAPE back), so the keys replay on the PC */
    if (getenv("SR2H_RECORD")) {
        const unsigned b = pad.buttons & ~pad_hidden;
        memset(keys, 0, sizeof keys);
        keys[0xcb] = (b & SCE_CTRL_LEFT) || pad.lx < 64 ? 0x80 : 0;
        keys[0xcd] = (b & SCE_CTRL_RIGHT) || pad.lx > 192 ? 0x80 : 0;
        keys[0xc8] = b & SCE_CTRL_UP ? 0x80 : 0;
        keys[0xd0] = b & SCE_CTRL_DOWN ? 0x80 : 0;
        keys[0x2d] = b & SCE_CTRL_RTRIGGER ? 0x80 : 0;
        keys[0x2e] = b & SCE_CTRL_LTRIGGER ? 0x80 : 0;
        keys[0x1c] = b & SCE_CTRL_CROSS ? 0x80 : 0;   /* START left out: a race's pause stops the steps */
        keys[0x01] = b & SCE_CTRL_CIRCLE ? 0x80 : 0;
        keys[0x2f] = b & SCE_CTRL_TRIANGLE ? 0x80 : 0;
    }
#endif
    {   /* the PS Vita's keyboard typing into a game text field (ime.c) */
        static uint8_t held;
        const uint8_t k = sr2_ime_key();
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

/* The console's controls as one game pad, which the target's xinput patch
 * reads as an Xbox pad (src/dx6/xinput.c): the left stick analog, R and L as
 * the triggers (accelerate and brake in the patch's default bindings), cross,
 * circle, square, triangle where A, B, X, Y sit (shift up, handbrake and
 * back, shift down, view), START and SELECT as Start and Back, the d-pad as
 * the hat. Two additions for the console: the d-pad's
 * left and right also steer at full lock (the left stick's x), and the right
 * stick's y is an analog accelerator (up) and brake (down), with R and L
 * still full. None while a scenario plays (the harness's keys only). */
#define STICK_DEAD 24                           /* of 128: the right stick's rest */
static int16_t stick(uint8_t v)                 /* 0..255, 128 centred */
{
    int a = ((int)v - 128) * 256;
    return (int16_t)(a > 32767 ? 32767 : a < -32768 ? -32768 : a);
}

static int16_t pedal(int d)                     /* a right-stick half, 0..128 */
{
    if (d <= STICK_DEAD)
        return 0;
    int a = (d - STICK_DEAD) * 32767 / (112 - STICK_DEAD);   /* full a little before the edge */
    return (int16_t)(a > 32767 ? 32767 : a);
}

/* How far the sticks really go: each new extreme of the left stick's x,
 * written at most every two seconds (sr2.log), to check the travel. */
static void stick_extents(const SceCtrlData *c)
{
    static int lo = 128, hi = 128, told_lo = 128, told_hi = 128;
    static SceUInt64 last;
    if (c->lx < lo) lo = c->lx;
    if (c->lx > hi) hi = c->lx;
    if ((lo != told_lo || hi != told_hi) && c->timeStamp - last > 2000000u) {
        fprintf(stderr, "[pad] left stick x seen %d..%d (0..255, 128 centred)\n", lo, hi);
        told_lo = lo, told_hi = hi, last = c->timeStamp;
    }
}

int hal_pad_count(void)
{
    return sr2_harness_keys() ? 0 : 1;
}

int hal_pad_state(int i, hal_pad *out)
{
    static const unsigned BUTTONS[10] = {
        SCE_CTRL_CROSS, SCE_CTRL_CIRCLE, SCE_CTRL_SQUARE, SCE_CTRL_TRIANGLE, 0, 0,
        SCE_CTRL_SELECT, SCE_CTRL_START, 0, 0,   /* LB, RB and the stick clicks: none on the console */
    };
    static const int32_t HAT[3][3] = { { 31500, 0, 4500 }, { 27000, -1, 9000 }, { 22500, 18000, 13500 } };
    if (i != 0 || sr2_harness_keys())
        return 0;
    memset(out, 0, sizeof *out);
    if (sr2_ime_blocks_pad()) {         /* the system's keyboard has the pad (ime.c) */
        out->hat = HAT[1][1];
        return 1;
    }
    stick_extents(&pad);
    const unsigned buttons = pad.buttons & ~pad_hidden;
    int up = !!(buttons & SCE_CTRL_UP), down = !!(buttons & SCE_CTRL_DOWN);
    int left = !!(buttons & SCE_CTRL_LEFT), right = !!(buttons & SCE_CTRL_RIGHT);
    out->axis[0] = left != right ? (left ? -32768 : 32767) : stick(pad.lx);
    out->axis[1] = stick(pad.ly);
    int ry = (int)pad.ry - 128;                 /* up is negative */
    int16_t gas = pedal(-ry), brake = pedal(ry);
    out->axis[2] = buttons & SCE_CTRL_RTRIGGER ? 32767 : gas;
    out->axis[5] = buttons & SCE_CTRL_LTRIGGER ? 32767 : brake;
    /* the right stick is the pedals only: not passed on as a stick */
    for (int b = 0; b < 10; b++)
        out->button[b] = BUTTONS[b] && (buttons & BUTTONS[b]) ? 1 : 0;
    out->hat = HAT[1 - up + down][1 - left + right];
    return 1;
}

const char *hal_pad_name(int i)
{
    return i == 0 ? "PS Vita" : NULL;
}

/* ---- gl_host.h: one vitaGL context, usable from any thread ---- */
int gl_host_current(void)
{
    return gl_ready;
}

void *gl_host_proc(const char *name)
{
    return vglGetProcAddress(name);
}

const char *gl_host_shader_head(void)
{
    return "#version 140\nprecision lowp int;\nprecision highp float;\n";
}

void gl_host_size(int *w, int *h)
{
    *w = VITA_SCREEN_W, *h = VITA_SCREEN_H;
}

/* vitaGL's own memory (how much room for larger
 * textures?). sceKernelGetFreeMemorySize says little once vitaGL has taken
 * the rest of the memory for its pools; vglMemFree says what is left in
 * them. At the first present, then every 1 800 (~30 s), with the lowest
 * seen since the start. The render thread's: vitaGL's allocator is its. */
static void mem_report(void)
{
    static unsigned presents;
    static size_t low[3] = { (size_t)-1, (size_t)-1, (size_t)-1 };
    static const vglMemType KIND[3] = { VGL_MEM_VRAM, VGL_MEM_RAM, VGL_MEM_PHYCONT };
    size_t f[3];
    for (int k = 0; k < 3; k++) {
        f[k] = vglMemFree(KIND[k]);
        if (f[k] < low[k])
            low[k] = f[k];
    }
    if (presents % 600 == 0) {          /* the guard past the guest's window (pcrecomp PCR-46), once in 10 s */
        static int told;
        uint32_t w[8];
        const uint32_t at = told ? 0 : hle_guest_guard_check(w);
        if (at) {
            told = 1;
            fprintf(stderr, "[mem] the guest wrote past its window, from guest 0x%08x: %08x %08x %08x %08x %08x %08x %08x %08x "
                    "(the guard took it: no host memory overwritten)\n", (unsigned)at, (unsigned)w[0], (unsigned)w[1],
                    (unsigned)w[2], (unsigned)w[3], (unsigned)w[4], (unsigned)w[5], (unsigned)w[6], (unsigned)w[7]);
        }
    }
    if (presents++ % 1800)
        return;
    fprintf(stderr, "[mem] vitaGL free: vram %.1f of %.1f MB, ram %.1f of %.1f MB, phycont %.1f of %.1f MB | lowest vram %.1f ram %.1f phycont %.1f\n",
            f[0] / 1048576.0, vglMemTotal(VGL_MEM_VRAM) / 1048576.0, f[1] / 1048576.0, vglMemTotal(VGL_MEM_RAM) / 1048576.0,
            f[2] / 1048576.0, vglMemTotal(VGL_MEM_PHYCONT) / 1048576.0, low[0] / 1048576.0, low[1] / 1048576.0, low[2] / 1048576.0);
}

void gl_host_swap(void)
{
    vglSwapBuffers(sr2_ime_tick(pad.buttons) ? GL_TRUE : GL_FALSE);   /* GL_TRUE: the keyboard's dialog drawn */
    mem_report();
}

/* ux0:data/sr2/port/options.txt, lines `name=value` (spaces allowed around
 * the name and the `=`; `#` lines are comments): the port's switches, read
 * once, at the first call (main's thread, before the render thread exists).
 * An option not named there is `def`; when named twice, the first counts.
 * The whole file is read (main.c's own template is longer than 1 KB). Each line set is said in
 * sr2.log. */
static const char *opt_line_end(const char *l)
{
    while (*l && *l != '\n' && *l != '\r')
        l++;
    return l;
}

/* a line's value: a whole number, then nothing but spaces or a # comment; 0 when it is not
 * (« msaa=x », « freeze_kb=8 MB », a value past an int: the caller's default, said in sr2.log) */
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

/* the options whose value sizes memory, indexes a table or divides: a value outside these bounds,
 * mistyped in options.txt, is brought back inside (said once in sr2.log) rather than crash the
 * console. The other options are switches (0 or not) and need none. */
static const struct { const char *name; int lo, hi; } opt_bounds[] = {
    {"buffers", 2, 3},          {"msaa", 0, 4},             {"mipmaps", 0, 2},
    {"mip_bias", -40, 40},      {"aniso", 0, 1},            {"catchup", 0, 2},
    {"light_shader", 0, 2},     {"sky_far", 0, 2},          {"lang", 0, 4},
    {"pad_curve", 25, 400},     {"lod_bias", -8, 8},        {"hidden_lamps_off", -1, 10000},
    {"draw_far", 10, 1000},     {"course_lod", 10, 1000},   {"lod_far", 10, 1000},
    {"view_far", 10, 1000},     {"freeze_kb", 0, 65536},    {"course_kb", 64, 65536},
    {"run_kb", 0, 65536},       {"fz_pf", 0, 4096},         {"static_min", 1, 65536},
    {"static_min_lit", 1, 65536}, {"static_age", 0, 100000}, {"static_ban", 0, 100000},
    {"run_age", 0, 100000},     {"run_keep", 0, 100000},    {"course_age", 0, 100000},
    {"fz_new_max", 0, 1000000}, {"hp_seconds", 1, 3600},    {"hp_dump_ms", 0, 100000},
    {"hp_mode", 0, 3},          {"hle_skip_set", 0, 10000}, {"cullstat_min", 0, 1000000},
    {"cullstat_max", 0, 1000000}, {"occstat_min", 0, 1000000}, {"occstat_max", 0, 1000000},
    {"occstat_report", 1, 1000000},
    {"navi_hold", 0, 600},
};
static unsigned char opt_warned[sizeof opt_bounds / sizeof opt_bounds[0]];

static int opt_bounded(const char *name, int v, int def)
{
    for (unsigned i = 0; i < sizeof opt_bounds / sizeof opt_bounds[0]; i++)
        if (!strcmp(name, opt_bounds[i].name)) {
            const int c = v < opt_bounds[i].lo ? opt_bounds[i].lo : v > opt_bounds[i].hi ? opt_bounds[i].hi : v;
            if (c != v && !opt_warned[i]) {
                opt_warned[i] = 1;      /* a race between two threads only says it twice */
                fprintf(stderr, "[opt] %s=%d is outside %d..%d: %d (the default is %d)\n", name, v,
                        opt_bounds[i].lo, opt_bounds[i].hi, c, def);
            }
            return c;
        }
    return v;
}

static int opt_lookup(const char *name, int def);

int sr2_vita_option(const char *name, int def)
{
    if (!name || !*name)
        return def;
    return opt_bounded(name, opt_lookup(name, def), def);
}

static int opt_lookup(const char *name, int def)
{
#ifdef SR2_DRAWBENCH
    (void)name;                             /* the draw bench: the build's defaults, as the PC capture had them
                                               (neither options.txt nor graphics.txt: study/vita_drawbench) */
    return def;
#endif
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
#ifdef SR2_START_MENU
    int gv;
    if (!text)
        return sr2_gfx_option(name, &gv) ? gv : def;
#else
    if (!text)
        return def;
#endif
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
#ifdef SR2_START_MENU
    if (sr2_gfx_option(name, &gv))      /* not named in options.txt: the graphics chosen at start */
        return gv;
#endif
    return def;
}

/* the waits between the game's thread and the render thread: a kernel
 * semaphore each, waited on with the caller's timeout (the old sleep's
 * length), signalled by the other thread when the state it waits for may
 * have changed (`sema=0` in options.txt: plain sleeps, as before) */
static SceUID wake_sema[2] = { -1, -1 };
static int sema_on = -1;

void gl_host_wait(int who, unsigned us)
{
    if (sema_on < 0) {
        sema_on = sr2_vita_option("sema", 1);
        for (int k = 0; sema_on && k < 2; k++)
            if ((wake_sema[k] = sceKernelCreateSema(k ? "sr2_wake_render" : "sr2_wake_game", 0, 0, 1, NULL)) < 0)
                sema_on = 0;
        fprintf(stderr, "[gfx] thread wake-ups: %s\n", sema_on ? "kernel semaphores" : "sleeps");
    }
    if (!sema_on) {
        sceKernelDelayThread(us);
        return;
    }
    SceUInt t = us;
    sceKernelWaitSema(wake_sema[who & 1], 1, &t);
}

void gl_host_wake(int who)
{
    if (sema_on > 0)
        sceKernelSignalSema(wake_sema[who & 1], 1);
}

/* the auxiliary worker's wake-up (platform/common/aux_worker.c, its thread on
 * core 2): a kernel semaphore, made by the first of the two calls (the poster
 * makes the worker before it signals) */
static SceUID aux_sema = -1;
static SceUID aux_sema_get(void)
{
    static volatile int made;
    if (!__atomic_exchange_n(&made, 1, __ATOMIC_ACQ_REL))
        __atomic_store_n(&aux_sema, sceKernelCreateSema("sr2_aux", 0, 0, 0x7fffffff, NULL), __ATOMIC_RELEASE);
    SceUID s;
    while ((s = __atomic_load_n(&aux_sema, __ATOMIC_ACQUIRE)) == -1)
        sceKernelDelayThread(100);
    return s;
}

void aux_host_wait(void)
{
    const SceUID s = aux_sema_get();
    if (s < 0) {
        sceKernelDelayThread(1000);
        return;
    }
    sceKernelWaitSema(s, 1, NULL);
}

void aux_host_wake(void)
{
    const SceUID s = aux_sema_get();
    if (s >= 0)
        sceKernelSignalSema(s, 1);
}

/* gl_host.h: the bound texture's minification anisotropic. vitaGL refuses any
 * GL_TEXTURE_MAX_ANISOTROPY_EXT but 1, so the filter is set in the texture's
 * sceGxm descriptor, which vitaGL hands out for that (vglGetGxmTexture): its
 * first control word's two bits 10-11, 0 point and 1 linear, 2 and 3 their
 * anisotropic forms (🔶: VitaSDK names 2 and 3 MIPMAP_LINEAR and MIPMAP_POINT;
 * the anisotropic reading is not checked on the console). vitaGL writes the
 * field again at each glTexParameteri of the filter, an upload and
 * glGenerateMipmap; gfx_gl.c calls this after the first and forgets a texture's
 * filters at the other two, so it is set again before the texture is drawn. */
void gl_host_tex_aniso(int on)
{
    uint32_t *cw = (uint32_t *)(void *)vglGetGxmTexture(GL_TEXTURE_2D);
    if (cw)
        cw[0] = on ? cw[0] | 2u << 10 : cw[0] & ~(2u << 10);
}

/* the draw bench's clock (study/vita_drawbench): sceKernelGetProcessTimeLow, the cheapest read
 * (388 ns, performance-facts.md §1; µs steps), its 32 bits carried over; one thread's */
uint64_t hal_bench_ns(void)
{
    /* the 64-bit counter: no wrap to follow (the 32-bit one widened by statics miscounted a wrap
     * when two threads read it, 2026-12-03: the draw bench's core-1 split gained 2^32 us at times) */
    return (uint64_t)sceKernelGetProcessTimeWide() * 1000u;
}

int hal_option(const char *name, int def)
{
    return sr2_vita_option(name, def);
}

/* The sound: src/dx6/dsound.c's mixer (host code, no guest code
 * in it) called by a thread of its own on core 2, each block handed to a BGM
 * port at the game's 44 100 Hz (the MAIN port takes 48 kHz only); the
 * output blocks while the port plays the previous block, which paces the
 * thread. `sound=0` in options.txt leaves it off (the game then hears « no
 * driver », as before). */
#define AUDIO_GRAIN 512                     /* frames a block: 11.6 ms */
static void (*audio_mix)(int16_t *out, int frames);
static int audio_port = -1;

static int audio_thread(SceSize args, void *argp)
{
    static int16_t block[2][2 * AUDIO_GRAIN];
    (void)args, (void)argp;
    PROF_CORE2();
    for (int k = 0;; k ^= 1) {
        PROF_BEGIN(t_mix);
        audio_mix(block[k], AUDIO_GRAIN);
        PROF_END(PROF_B_MIX, t_mix);
        sceAudioOutOutput(audio_port, block[k]);
    }
    return 0;
}

int hal_audio_open(void (*mix)(int16_t *out, int frames))
{
    if (!sr2_vita_option("sound", 1)) {
        fprintf(stderr, "[hal] audio: off (options.txt)\n");
        return -1;
    }
    audio_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, AUDIO_GRAIN, HAL_AUDIO_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (audio_port < 0) {
        fprintf(stderr, "[hal] audio: no port (0x%x)\n", (unsigned)audio_port);
        return -1;
    }
    int vol[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
    sceAudioOutSetVolume(audio_port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vol);
    audio_mix = mix;
    SceUID th = sceKernelCreateThread("sr2_audio", audio_thread, 0x40, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);   /* high: it sleeps in the output */
    if (th < 0 || sceKernelStartThread(th, 0, NULL) < 0) {
        fprintf(stderr, "[hal] audio: no thread (0x%x)\n", (unsigned)th);
        sceAudioOutReleasePort(audio_port);
        audio_port = -1;
        return -1;
    }
    fprintf(stderr, "[hal] audio: BGM port, %d Hz, %d-frame blocks, its thread on core 2\n", HAL_AUDIO_RATE, AUDIO_GRAIN);
    return 0;
}

static SceUID render_thid = -1;
void gl_host_render_thread(void)            /* every vitaGL call on core 1 */
{
    render_thid = sceKernelGetThreadId();
    sr2_cores_pin_render();
}

/* what the kernel says of the render thread: asleep on what (a semaphore's
 * name), running (run clocks growing between two reports), or killed (status
 * 32: the thread manager's answer to a stack overflow, with no crash report) */
void gl_host_thread_report(void)
{
    SceKernelThreadInfo t;
    memset(&t, 0, sizeof t);
    t.size = sizeof t;
    int r = sceKernelGetThreadInfo(render_thid, &t);
    if (r < 0) {
        fprintf(stderr, "[gfx] render thread 0x%x: no info, 0x%x\n", (unsigned)render_thid, (unsigned)r);
        return;
    }
    fprintf(stderr, "[gfx] render thread: status %u, stack %d bytes, cpu %d, wait type 0x%x id 0x%x, run clocks %llu\n", (unsigned)t.status, (int)t.stackSize,
            (int)t.currentCpuId, (unsigned)t.waitType, (unsigned)t.waitId, (unsigned long long)t.runClocks);
    SceKernelSemaInfo s;
    memset(&s, 0, sizeof s);
    s.size = sizeof s;
    if (t.waitId > 0 && sceKernelGetSemaInfo(t.waitId, &s) >= 0)
        fprintf(stderr, "[gfx] it waits on semaphore \"%s\": count %d of %d, %d waiting\n", s.name, s.currentCount, s.maxCount, s.numWaitThreads);
}

void gl_host_picture(uint32_t w, uint32_t h)        /* the screen is fixed: present scales */
{
    (void)w, (void)h;
}
