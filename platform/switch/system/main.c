/* main.c — the Nintendo Switch host (docs/design.md D16, M6): the same lifted
 * game as platform/linux and platform/vita, linked in whole (the DLL lifts
 * too, Makefile), its guest memory a window of this heap (pcrecomp PCR-20).
 * The game's files are read from GAME_DIR on the SD card, which the user
 * fills from their own install (README.md): nothing of the game is in the
 * .nro. stderr goes to PORT_DIR/sr2.log, or to the PC when the app was sent
 * by `nxlink -s` (its server's console). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <switch.h>
#include "host.h"
#include "win32hle.h"
#include "hal.h"
#include "prof.h"
#include "nx_host.h"

/* the lifted code calls as deep as the game does, one C frame a call: the
 * game runs on a thread of its own with this stack (the PS Vita's main
 * thread has 8 MB) */
#define GAME_STACK (16u * 1024u * 1024u)

/* __thread must be per thread: win32hle keeps its machine lock's state there.
 * Checked at start. */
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

/* a message on the console's text screen until + is pressed, then the app
 * ends (the game's files missing: nothing else can be shown, EGL is not up) */
static void notice(const char *const *lines)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    for (int i = 0; lines[i]; i++)
        printf("%s\n", lines[i]);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    exit(1);
}

/* port/options.txt written once when it is not there: every switch, commented
 * out, at its default (hal_switch.c reads the lines `name=value`; a `#` line
 * is ignored), so the file changes nothing until a line is uncommented. An
 * existing file is never touched. */
#ifdef SR2_PROF                         /* vsync's default as text: off in the measuring builds */
#define VSYNC_S "0"
#else
#define VSYNC_S "1"
#endif
#if defined(SR2_PROF) || defined(SR2_BENCH)
#define CATCHUP_S "0"                   /* the measuring apps: every step drawn (harness.c) */
#else
#define CATCHUP_S "2"
#endif
#ifdef SR2_ENHANCED
#define ENH_S(normal, enhanced) enhanced
#else
#define ENH_S(normal, enhanced) normal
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
    fputs("# SEGA Rally 2 (Nintendo Switch) - switches, read at start. Remove the # of a line to use it.\n"
          "# Each is shown at its default.\n"
          "#\n"
          "# vsync=" VSYNC_S "            the picture waits for the screen's refresh (0: no wait, may tear; off in the diagnostics apps)\n"
          "# catchup=" CATCHUP_S "          the catch-up of late frames: 2 smooth, 1 the game's own (30 fps when late), 0 none\n"
          "# sound=1            0: no sound\n"
          "# log=1              0: no sr2.log\n"
          "# autosave=1         0: the save written only when the game is quit from its menu\n"
          "# pad_curve=100      the stick's response in percent (100: the game's; 150-200: finer near the centre)\n"
          "# resolution=0       the game's size: 0 the console's at start (1920x1080 docked, 1280x720 handheld), 720 or 1080 forced\n"
          "# lang=0             the game's text: 0 English, 1 French, 2 German, 3 Italian, 4 Spanish\n"
          "# mipmaps=" ENH_S("2", "2") "          the textures' smaller levels: 2 trilinear, 1 the nearest level, 0 none\n"
          "# aniso=" ENH_S("0", "1") "            1: the textures' anisotropic filtering\n"
          "# msaa=" ENH_S("0", "4") "             the antialiasing: 2 or 4 samples (the race drawn straight on the window), 0 none\n"
          "# (the start screen's choice, port/graphics.txt, gives these when Enhanced; a line here wins)\n"
          "# navi_hold=40       the co-driver's turn sign kept this many frames after its word (0: the game's)\n", f);
    fclose(f);
}

static int game_exit;

static void *game_main(void *arg)
{
    (void)arg;
    sr2_cores_pin_game();
    sr2_nx_screen_choose();                 /* handheld or docked: the game's two sizes (resolution.c) */
#ifdef SR2_PROF
    sr2_prof_init();                        /* the probe: per-frame figures in sr2.log (platform/common/prof.c) */
#endif
#ifdef SR2_BENCH
    sr2_bench_setup();                      /* port/bench/bench.txt: a scenario in lockstep, timed (before the
                                               shims: it says whether sound may play) */
#endif
    dx6_register();
    /* the sound when played; a test run keeps the oracle's « no audio
     * device » (platform/linux/main.c does the same) */
    if (!getenv("SR2H_SCENARIO"))
        dsound_register();
    sr2_shims_register();
    dinput_register();
    xinput_register();
    sr2_harness_register();
    recomp_host_init();
    hle_set_drive('C', GAME_DIR);            /* the game sees C:\ */
    sr2_nx_cfg_resolution(GAME_DIR "/SR2.CFG");     /* the screen's size (resolution.c; the bench's own: bench.c) */
    hal_init("SEGA Rally Championship 2");
    if (recomp_host_boot_permissive(EXE)) {
        fprintf(stderr, "[sr2] cannot map %s/%s (copy the game there)\n", GAME_DIR, EXE);
        game_exit = 1;
        return NULL;
    }
    {                                       /* the Switch's two sizes (resolution.c) */
        uint32_t pe = 0x400000u + *(uint32_t *)hle_ptr(0x40003cu);
        sr2_nx_resolutions_exe(0x400000u, *(uint32_t *)hle_ptr(pe + 0x50u));
        sr2_module_mapped_hook = sr2_nx_module_mapped;
    }
    sr2_sampler_start();
    sr2_harness_start();
    game_exit = (int)recomp_host_run();
    return NULL;
}

int main(int argc, char **argv)
{
    (void)argc, (void)argv;
    mkdir(GAME_DIR, 0777);
    mkdir(PORT_DIR, 0777);
    options_template();
    /* the log: to the PC through nxlink when the app came that way, else the
     * SD card's sr2.log unless options.txt says log=0 */
    int linked = 0;
    if (__nxlink_host.s_addr && R_SUCCEEDED(socketInitializeDefault())) {
        linked = nxlinkConnectToHost(true, true) >= 0;
        if (!linked)
            socketExit();
    }
    if (!linked && sr2_nx_option("log", 1)) {
        if (freopen(PORT_DIR "/sr2.log", "w", stderr))
            setvbuf(stderr, NULL, _IOLBF, 0);
    }
#ifndef SR2_BUILD_KIND
#define SR2_BUILD_KIND "make"
#endif
    extern const char sr2_build_stamp[];   /* written at each link (Makefile: stamp.c) */
    fprintf(stderr, "[sr2] Nintendo Switch build " SR2_BUILD_KIND ", %s, applet type %d%s\n", sr2_build_stamp,
            (int)appletGetAppletType(), linked ? ", log through nxlink" : "");
    if (chdir(GAME_DIR)) {
        fprintf(stderr, "[sr2] chdir %s failed\n", GAME_DIR);
        return 1;
    }
    FILE *exe = fopen(EXE, "rb");
    if (!exe) {
        fprintf(stderr, "[sr2] no %s/%s: copy the game's folder there (HOW_TO_PLAY.md)\n", GAME_DIR, EXE);
        fflush(stderr);
        static const char *const msg[] = {"SEGA Rally Championship 2", "", "The game's files are missing.", "",
                                          "Copy the folder that prepare_game.py made", "from your discs to sdmc:/switch/sr2/",
                                          "(SEGA RALLY 2.exe directly in it).", "", "Press + to quit.", NULL};
        notice(msg);
    }
    fclose(exe);
    if (!tls_per_thread()) {
        fprintf(stderr, "[sr2] __thread is shared between threads: this build cannot run the game\n");
        return 1;
    }
    {                                       /* the game's language (options.txt lang; platform/common/shims.c) */
        static const char *const lang[] = {"en", "fr", "de", "it", "es"};
        const int l = sr2_nx_option("lang", 0);
        if (l > 0 && l < 5)
            setenv("SR2_LANG", lang[l], 0);
    }
    /* the game on a thread of its own: a stack the lifted code's depth needs,
     * on core 0 (cores.c) */
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, GAME_STACK);
    pthread_t t;
    if (pthread_create(&t, &at, game_main, NULL)) {
        fprintf(stderr, "[sr2] cannot start the game's thread\n");
        return 1;
    }
    pthread_join(t, NULL);
    fprintf(stderr, "[sr2] the game ended (%d)\n", game_exit);
    fflush(stderr);
    if (linked)
        socketExit();
    return game_exit;
}
