/* main.c — the PS Vita host (owner's test build, 2026-10-31; design §7
 * M6): the same lifted game as platform/linux, linked in whole (the DLL
 * lifts too, Makefile), its guest memory a window of this heap (pcrecomp
 * PCR-20). The game's files are read from GAME_DIR, which the user fills
 * from their own install (README.md): nothing of the game is in the
 * package. stderr goes to GAME_DIR/sr2.log. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include "host.h"
#include "win32hle.h"
#include "hal.h"
#include "prof.h"

#define GAME_DIR "ux0:data/sr2"
#define EXE "SEGA RALLY 2.exe"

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

void sr2_shims_register(void);           /* platform/common/shims.c */
void dinput_register(void);              /* src/dx6/dinput.c */
void xinput_register(void);              /* src/dx6/xinput.c */
void dx6_register(void);                 /* src/dx6/dx6.c */
void sr2_harness_register(void);         /* platform/common/harness.c */
void sr2_harness_start(void);
void sr2_sampler_start(void);           /* platform/common/sampler.c */
void sr2_cores_pin_game(void);          /* cores.c */
void sr2_bench_setup(void);             /* bench.c */

void sr2_vita_resolutions_exe(uint32_t base, uint32_t span);           /* resolution.c */
void sr2_vita_module_mapped(const char *stem, uint32_t base, uint32_t span);
void sr2_vita_cfg_resolution(const char *path);
extern void (*sr2_module_mapped_hook)(const char *stem, uint32_t base, uint32_t span);   /* modules.c */

int main(void)
{
    /* the folder and the log first, so that a missing game says so */
    sceIoMkdir(GAME_DIR, 0777);
    if (!freopen(GAME_DIR "/sr2.log", "w", stderr))
        sceKernelExitProcess(1);
    setvbuf(stderr, NULL, _IOLBF, 0);
    fprintf(stderr, "[sr2] PS Vita test build, " __DATE__ " " __TIME__ "\n");
    if (chdir(GAME_DIR)) {
        fprintf(stderr, "[sr2] chdir %s failed\n", GAME_DIR);
        sceKernelExitProcess(1);
    }
    FILE *exe = fopen(EXE, "rb");
    if (!exe) {
        fprintf(stderr, "[sr2] no %s/%s: copy the game's folder there (platform/vita/README.md)\n", GAME_DIR, EXE);
        sceKernelExitProcess(1);
    }
    fclose(exe);
    if (!tls_per_thread()) {
        fprintf(stderr, "[sr2] __thread is shared between threads: this build cannot run the game\n");
        sceKernelExitProcess(1);
    }
    FILE *trace = fopen("trace.on", "rb");      /* every Win32 call answered, by name (big) */
    if (trace) {
        win32hle_trace = 1;
        fclose(trace);
    }
    FILE *no_thread = fopen("gfx_thread.off", "rb");   /* every vitaGL call on the game's thread, as before the render thread */
    if (no_thread) {
        setenv("SR2_GFX_THREAD", "0", 1);
        fclose(no_thread);
        fprintf(stderr, "[sr2] gfx_thread.off: no render thread\n");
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
    dx6_register();
    sr2_shims_register();
    dinput_register();
    xinput_register();
    sr2_harness_register();
    recomp_host_init();
    hle_set_drive('C', GAME_DIR);            /* the game sees C:\ */
#ifndef SR2_BENCH
    sr2_vita_cfg_resolution(GAME_DIR "/SR2.CFG");   /* the bench's files are its own */
#endif
    fprintf(stderr, "[sr2] starting vitaGL (needs ur0:data/libshacccg.suprx)\n");
    hal_init("SEGA Rally Championship 2");
    if (recomp_host_boot_permissive(EXE)) {
        fprintf(stderr, "[sr2] cannot map %s/%s (copy the game there)\n", GAME_DIR, EXE);
        sceKernelExitProcess(1);
    }
    {                                       /* the Vita's two sizes (resolution.c) */
        uint32_t pe = 0x400000u + *(uint32_t *)hle_ptr(0x40003cu);
        sr2_vita_resolutions_exe(0x400000u, *(uint32_t *)hle_ptr(pe + 0x50u));
        sr2_module_mapped_hook = sr2_vita_module_mapped;
    }
    sr2_sampler_start();                    /* the guest functions sampled, when asked (SR2_SAMPLE, PROF) */
#ifdef SR2_BENCH
    sr2_bench_setup();                      /* bench/bench.txt: a scenario in lockstep, timed */
#endif
    sr2_harness_start();
    int r = (int)recomp_host_run();
    sceKernelExitProcess(r);
    return r;
}
