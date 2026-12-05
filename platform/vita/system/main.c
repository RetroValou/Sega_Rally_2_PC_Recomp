/* main.c — the PS Vita host (test build; design §7
 * M6): the same lifted game as platform/linux, linked in whole (the DLL
 * lifts too, Makefile), its guest memory a window of this heap (pcrecomp
 * PCR-20). The game's files are read from GAME_DIR, which the user fills
 * from their own install (README.md): nothing of the game is in the
 * package. stderr goes to PORT_DIR/sr2.log. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include "host.h"
#include "win32hle.h"
#include "hal.h"
#include "prof.h"
#include "vita.h"
#include "notice.h"

/* newlib's heap: the guest window (RECOMP_GUEST_WINDOW, 128 MB) and the
 * host's own allocations; vitaGL takes its memory beside it */
unsigned int _newlib_heap_size_user = 192 * 1024 * 1024;
/* the lifted code calls as deep as the game does, one C frame a call */
int sceUserMainThreadStackSize = 8 * 1024 * 1024;

/* __thread must be per thread: win32hle keeps its machine lock's state
 * there (Makefile: pthread_cancel, emulated TLS). Checked at start. */
static __thread int tls_probe;
static void *tls_thread(void *arg)
{
    (void)arg;
    tls_probe = 2;
    return NULL;
}
static int tls_per_thread(void)
{
    pthread_t t;
    tls_probe = 1;
    if (pthread_create(&t, NULL, tls_thread, NULL))
        return 0;
    pthread_join(t, NULL);
    return tls_probe == 1;
}

/* port/options.txt written once when it is not there:
 * every switch, commented out, at its default (hal_vita.c reads the lines
 * `name=value`; a `#` line is ignored), so the file changes nothing until a
 * line is uncommented. An existing file is never touched. */
#ifdef SR2_PROF                         /* vsync's default as text: off in the measuring builds */
#define VSYNC_S "0"
#else
#define VSYNC_S "1"
#endif
#ifdef SR2_ENHANCED                     /* a default as text: the enhanced build's or the other's */
#define ENH_S(normal, enhanced) enhanced
#else
#define ENH_S(normal, enhanced) normal
#endif
#if defined(SR2_PROF) || defined(SR2_HOTPROBE) || defined(SR2_BENCH)
#define CATCHUP_S "0"                   /* the measuring apps: every step drawn (harness.c) */
#else
#define CATCHUP_S "2"
#endif
static void options_template(void)
{
    FILE *f = fopen(PORT_DIR "/options.txt", "rb");
    if (f) {
        fclose(f);
        return;
    }
    if (!(f = fopen(PORT_DIR "/options.txt", "wb")))
        return;
    fputs("# SEGA Rally 2 (PS Vita) - switches, read at start. Remove the # of a line to use it.\n"
          "# Each is shown at its default.\n"
          "#\n"
          "# vsync=" VSYNC_S "            the picture waits for the screen's refresh (0: no wait, may tear; off in the diagnostics apps)\n"
          "# catchup=" CATCHUP_S "          the catch-up of late frames: 2 smooth (a little late costs no picture), 1 the game's own (a frame a little late shown twice: 30 fps), 0 none (a late frame slows the game)\n"
          "# sound=1            0: no sound\n"
          "# sema=1             0: plain sleeps between the game and render threads\n"
          "# shader_variants=1  0: one shader for every case (slower)\n"
          "# native_bg=1        0: the patcher's own .bg picture copy (slower)\n"
          "# defer_light=1      0: the lighting on the game's core (slower)\n"
          "# light_shader=1     that lighting by the GPU, per vertex as the game (2: point lights per pixel, heavier on the GPU; 0: the CPU's)\n"
          "# freeze=1           0: the scenery's vertices copied at every draw (slower)\n"
          "# freeze_kb=8192     the memory the frozen scenery may take\n"
          "# fz_pf=256          how far ahead the frozen scenery's check asks the cache for bytes (0: not)\n"
          "# static_vbo=1       0: the frozen meshes copied to the GPU at every draw instead of kept in its memory\n"
          "# static_min=32      the frozen meshes kept in the GPU's memory: this many vertices or more (smaller: merged)\n"
          "# static_min_lit=4   the same for those lit by the GPU (never merged)\n"
          "# (ux0:data/sr2/port/programs_<title>.txt: the drawing programs made ahead at the first loading picture)\n"
          "# msaa=" ENH_S("0", "4") "             the display's multisampling: 2 or 4 (0: none, drawn through a texture)\n"
          "# buffers=2          the display's buffers: 2 (less latency) or 3 (vitaGL's default)\n"
          "# navi_hold=40       the co-driver's turn sign kept this many frames after its word (0: the game's, gone at the next word)\n"
          "# pad_curve=100      the stick's response in percent (100: the game's; 150-200: finer near the centre)\n"
          "# uv_clamp=1         0: textures wrapped at a quad's border as the game asks (lines at tiles' and sprites' edges)\n"
          "# ckey_fix=1         0: the colour-keyed textures' dark halo at their edges, as before\n"
          "# mipmaps=" ENH_S("0", "2") "          the textures' smaller levels: 2 trilinear, 1 the nearest level, 0 none\n"
          "# aniso=" ENH_S("0", "1") "            1: the textures' anisotropic filtering (sharper at a grazing angle)\n"
          "# mip_bias=" ENH_S("-10", "-15") "       their bias in tenths: lower is sharper (the blur further away)\n"
          "# freeze_lit=1       0: the lit meshes copied each frame (set 0 if models or the crowd flicker)\n"
          "# fz_lit_early=1     0: a lit mesh copied for its first 30 draws before it is frozen (watched instead)\n"
          "# (the fast builds' draw chain, 2026-11-28/29: 0 turns one off to tell which is at fault)\n"
          "# scene_cache=1      0: the scenery's frozen items drawn through the game's chain, not from their record\n"
          "# course_native=1    0: the course's cached nodes sent through the game's item loop\n"
          "# course_vbo=1       0: the course's nodes copied to the GPU at every draw instead of kept in one arena\n"
          "# course_kb=16384    the course's arena in the GPU's memory\n"
          "# fade_gpu=1         0: the scenery's colour fades made on the render thread's CPU\n"
          "# fade_lit_step=1    0: the lit faded meshes faded again at every frame (1: every 1/16 of the fade)\n"
          "# fz_short=1         0: the frozen scenery's checks made at every draw\n"
          "# grid_fast=1        0: the sprites' grid pass through the game's arithmetic protocol\n"
          "# sec_pretest=1      0: no depth pre-test of the course's sections\n"
          "# vis_defer=1        0: the scene list's visibility tested on the game's core (slower)\n"
          "# wx_c2=1            0: the snow and rain updated on core 0 with the game's RNG (1: on core 2, their own)\n"
          "# strip_c2=1         the particles' trails built on core 2, the same picture (0: on core 0)\n"
          "# fx_rng=1           0: the particles shaken with the game's RNG (1: their own; the race's later draws differ)\n"
          "# lang=0             the game's text: 0 English, 1 French, 2 German, 3 Italian, 4 Spanish\n"
          "# log=0              1: sr2.log written (the release; the diagnostics always)\n"
          "# log_sync=0         1: sr2.log written by the printing thread (slow frames; a crash loses no line)\n"
          "# autosave=1         0: the save (championship, records) written only when the game is quit from its menu\n"
          "# draw_far=" ENH_S("100", "140") "       the scenery drawn up to this percent of the game's distances (picture only)\n"
          "# lod_far=" ENH_S("100", "150") "        the cars' detailed models up to this percent of the game's distances\n"
          "# view_far=" ENH_S("100", "140") "       the cars the game hides far away drawn up to this percent of its threshold\n"
          "# lod_bias=0         added to the level (0-3) of the cars' model the game picks\n"
          "# course_lod=" ENH_S("100", "150") "     the course's detailed sections up to this percent of the game's distance (10000: always)\n", f);
    fclose(f);
}

int main(void)
{
    /* the folder and the log first, so that a missing game says so */
    sceIoMkdir(GAME_DIR, 0777);
    sceIoMkdir(PORT_DIR, 0777);
    options_template();
    /* the release writes no sr2.log unless options.txt says log=1 (owner, 2026-11-23: the final
     * version spares the players' cards); the diagnostics apps always write it */
#if defined(SR2_DIAG_APP) || defined(SR2_DRAWBENCH)
    const int want_log = 1;
#else
    const int want_log = sr2_vita_option("log", 0) != 0;
#endif
    if (want_log) {
        if (!freopen(PORT_DIR "/sr2.log", "w", stderr))
            sceKernelExitProcess(1);
        setvbuf(stderr, NULL, _IOLBF, 0);
        void sr2_log_async(void);           /* log.c: the card written by a thread of its own */
        sr2_log_async();
    }
    void sr2_log_flush(void);
#ifndef SR2_BUILD_KIND
#define SR2_BUILD_KIND "make"
#endif
    extern const char sr2_build_stamp[];   /* written at each link (Makefile: stamp.c) */
    fprintf(stderr, "[sr2] PS Vita build " SR2_BUILD_KIND ", %s\n", sr2_build_stamp);
    if (chdir(GAME_DIR)) {
        fprintf(stderr, "[sr2] chdir %s failed\n", GAME_DIR);
        sceKernelExitProcess(1);
    }
    FILE *exe = fopen(EXE, "rb");
    if (!exe) {
        fprintf(stderr, "[sr2] no %s/%s: copy the game's folder there (platform/vita/playing.md)\n", GAME_DIR, EXE);
        sr2_log_flush();
        static const char *const msg[] = {"SEGA Rally Championship 2", "", "The game's files are missing.", "",
                                          "Copy the folder that prepare_game.py made", "from your discs to ux0:data/sr2/",
                                          "(SEGA RALLY 2.exe directly in it).", "", "Press START to quit.", NULL};
        sr2_notice(msg);
    }
    fclose(exe);
    {                                       /* vitaGL's shader compiler (gxm.c start_shader_compiler: these two places) */
        SceIoStat st;
        if (sceIoGetstat("ur0:data/libshacccg.suprx", &st) < 0 && sceIoGetstat("ur0:data/external/libshacccg.suprx", &st) < 0) {
            fprintf(stderr, "[sr2] no ur0:data/libshacccg.suprx: the shader compiler (platform/vita/playing.md)\n");
            sr2_log_flush();
            static const char *const msg[] = {"SEGA Rally Championship 2", "", "The shader compiler is missing:",
                                              "ur0:data/libshacccg.suprx", "", "Install SharkF00D and run it once:",
                                              "it extracts that file from the system.", "", "Press START to quit.", NULL};
            sr2_notice(msg);
        }
    }
    if (!tls_per_thread()) {
        fprintf(stderr, "[sr2] __thread is shared between threads: this build cannot run the game\n");
        sceKernelExitProcess(1);
    }
    FILE *trace = fopen(PORT_REL "/trace.on", "rb");      /* every Win32 call answered, by name (big) */
    if (trace) {
        win32hle_trace = 1;
        fclose(trace);
    }
    FILE *no_thread = fopen(PORT_REL "/gfx_thread.off", "rb");   /* every vitaGL call on the game's thread, as before the render thread */
    if (no_thread) {
        setenv("SR2_GFX_THREAD", "0", 1);
        fclose(no_thread);
        fprintf(stderr, "[sr2] gfx_thread.off: no render thread\n");
    }
    {                                       /* Game HLE routines left to the lifted code: line N of hle_skip.txt */
        const int set = sr2_vita_option("hle_skip_set", 0);
        FILE *f = set > 0 ? fopen(PORT_REL "/hle_skip.txt", "rb") : NULL;
        static char line[4096];
        int n = 0;
        while (f && fgets(line, sizeof line, f))
            if (line[0] != '#' && ++n == set) {
                line[strcspn(line, "\r\n")] = 0;
                setenv("SR2_HLE_SKIP", line, 1);
                fprintf(stderr, "[sr2] hle_skip_set=%d: %s\n", set, line);
                break;
            }
        if (f)
            fclose(f);
        if (set > 0 && n != set)
            fprintf(stderr, "[sr2] hle_skip_set=%d: no such line in hle_skip.txt\n", set);
    }
    {                                                   /* the game's language (options.txt lang: 0 English, 1 French,
                                                           2 German, 3 Italian, 4 Spanish; platform/common/shims.c) */
        static const char *const lang[] = {"en", "fr", "de", "it", "es"};
        const int l = sr2_vita_option("lang", 0);
        if (l > 0 && l < 5)
            setenv("SR2_LANG", lang[l], 0);
    }
    setenv("SR2HP_OUT", PORT_DIR "/hotprobe.txt", 0);    /* platform/common/hotprobe.c */
    setenv("SR2HP_SPIKE_REL", "6000", 0);               /* its slow frames: 6 ms over their neighbours */
    {                                                   /* each frame over hp_dump_ms written alone (options.txt;
                                                           0 none; 2026-11-25: the mid-race slow frames) */
        static char dms[16];
        const int ms = sr2_vita_option("hp_dump_ms", 30);
        if (ms > 0) {
            snprintf(dms, sizeof dms, "%d", ms * 1000);
            setenv("SR2HP_FRAME_DUMP_US", dms, 0);
            setenv("SR2HP_FRAMES_OUT", PORT_DIR "/hotframes.txt", 0);
        }
    }
    {                                                   /* the probe's and the sampler's window (options.txt
                                                           hp_seconds, 10 by default; 2 to see a course's heavy
                                                           views apart, 2026-11-19) */
        static char sec[16];
        snprintf(sec, sizeof sec, "%d", sr2_vita_option("hp_seconds", 10));
        setenv("SR2_SAMPLE_SECONDS", sec, 0);
    }
    setenv("SR2_PROF_CFG", PORT_DIR "/prof.cfg", 0);     /* platform/common/prof.c */
    {
        extern int sr2_fastdiv;             /* fastdiv.c: the divisions through the VFP (exact) */
        sr2_fastdiv = sr2_vita_option("fastdiv", 1) != 0;
        if (!sr2_fastdiv)
            fprintf(stderr, "[sr2] fastdiv=0: libgcc's divisions\n");
        extern int sr2_fastmem;             /* fastmem.c: small copies inline, memcmp the system's */
        sr2_fastmem = sr2_vita_option("fastmem", 1) != 0;
        if (!sr2_fastmem)
            fprintf(stderr, "[sr2] fastmem=0: newlib's memcpy, memmove, memcmp\n");
    }
    sr2_cores_pin_game();
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
#ifdef SR2_PROF
    /* a measurement is only worth what the clocks were: say them */
    fprintf(stderr, "[prof] PROFILING BUILD; clocks MHz: arm %d bus %d gpu %d gpu-xbar %d\n", scePowerGetArmClockFrequency(),
            scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
    sr2_prof_init();
#endif
#ifdef SR2_DRAWBENCH
    {                                       /* the draw bench (study/vita_drawbench): no game, src/dx6's drawing
                                               replayed from port/drawbench/cap.bin (src/dx6/d3d/drawcap.c) */
        int d3d_drawbench_run(const char *dir);
        hle_mem_init();
        hal_init("SR2 draw bench");
        fprintf(stderr, "[sr2] draw bench: " PORT_DIR "/drawbench\n");
        const int r = d3d_drawbench_run(PORT_DIR "/drawbench");
        sr2_log_flush();
        sceKernelExitProcess(r);
        return r;
    }
#endif
#ifdef SR2_BENCH
    sr2_bench_setup();                      /* port/bench/bench.txt: a scenario in lockstep, timed (before the shims: it says if sound may play) */
#endif
    dx6_register();
    /* the sound when played; a bench, like every test run, keeps the
     * oracle's « no audio device » (platform/linux/main.c does the same) */
    if (!getenv("SR2H_SCENARIO"))
        dsound_register();
    sr2_shims_register();
    dinput_register();
    xinput_register();
    sr2_harness_register();
    recomp_host_init();
    hle_set_drive('C', GAME_DIR);            /* the game sees C:\ */
    sr2_vita_cfg_resolution(GAME_DIR "/SR2.CFG");   /* the bench's own files: bench.c, once in place */
    fprintf(stderr, "[sr2] starting vitaGL (needs ur0:data/libshacccg.suprx)\n");
    hal_init("SEGA Rally Championship 2");
    if (recomp_host_boot_permissive(EXE)) {
        fprintf(stderr, "[sr2] cannot map %s/%s (copy the game there)\n", GAME_DIR, EXE);
        sr2_log_flush();
        sceKernelExitProcess(1);
    }
    {                                       /* the Vita's two sizes (resolution.c) */
        uint32_t pe = 0x400000u + *(uint32_t *)hle_ptr(0x40003cu);
        sr2_vita_resolutions_exe(0x400000u, *(uint32_t *)hle_ptr(pe + 0x50u));
        sr2_module_mapped_hook = sr2_vita_module_mapped;
    }
    sr2_sampler_start();                    /* the guest functions sampled, when asked (SR2_SAMPLE, PROF) */
    sr2_harness_start();
    int r = (int)recomp_host_run();
    sr2_log_flush();
    sceKernelExitProcess(r);
    return r;
}
