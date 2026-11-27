/* main.c — the native Linux host of the M3 spike (docs/design.md §7, D9):
 * pcrecomp's win32hle answers the Win32 imports, the lifted exe runs from
 * its entry point. Started in the game's folder (tests/oracle/run.py
 * --target recomp runs it in a slot); reads the exe there at run time, so
 * no game byte is in this repository (rules.md #8). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <dlfcn.h>
#include <unistd.h>
#include "host.h"
#include "win32hle.h"
#include "hal.h"

void sr2_shims_register(void);           /* shims.c */
void dinput_register(void);              /* src/dx6/dinput.c */
void xinput_register(void);              /* src/dx6/xinput.c */
void dx6_register(void);                 /* src/dx6/dx6.c */
void dsound_register(void);              /* src/dx6/dsound.c */
void sr2_harness_register(void);         /* harness.c */
void sr2_harness_start(void);
void sr2_sampler_start(void);           /* platform/common/sampler.c */

#define EXE "SEGA RALLY 2.exe"

int main(void)
{
    win32hle_trace = getenv("SR2_HLE_TRACE") != NULL;   /* every import answered, by name */
    /* ours first: a name registered earlier wins over win32hle's (DirectDraw,
     * DirectSound answered as the oracle answers them) */
    dx6_register();
    /* played: the sound; a test run has none, as the oracle, unless a measure
     * asks for it (SR2_FORCE_SOUND=1, the sound's cost: never a parity run) */
    if (!getenv("SR2H_SCENARIO") || getenv("SR2_FORCE_SOUND"))
        dsound_register();
    sr2_shims_register();
    dinput_register();
    xinput_register();
    sr2_harness_register();
    recomp_host_init();
    hal_init("SEGA Rally Championship 2");
#ifdef SR2_DRAWBENCH
    {                                       /* the draw bench (study/vita_drawbench): <dir>/cap.bin replayed */
        int d3d_drawbench_run(const char *dir);
        const char *dir = getenv("SR2_DRAWBENCH");
        if (dir) {
            /* the DLLs' lifts loaded (not started): their host functions named for the replay
             * (D3D_CAP_NAME: MGameGL's deferred lighting), as the console's one binary has them */
            char mods[1024];
            ssize_t len = readlink("/proc/self/exe", mods, sizeof mods - 16);
            char *slash = len > 0 ? (mods[len] = 0, strrchr(mods, '/')) : NULL;
            if (slash) {
                strcpy(slash, "/mods");
                DIR *d = opendir(mods);
                struct dirent *e;
                char so[1400];
                while (d && (e = readdir(d)))
                    if (strstr(e->d_name, ".so") && snprintf(so, sizeof so, "%s/%s", mods, e->d_name) < (int)sizeof so &&
                        !dlopen(so, RTLD_NOW | RTLD_LOCAL))
                        fprintf(stderr, "[drawbench] %s: %s\n", so, dlerror());
                if (d)
                    closedir(d);
            }
            hle_mem_init();
            return d3d_drawbench_run(dir);
        }
    }
#endif
#ifdef SR2_DRAWCAP
    if (getenv("SR2_VITA_SIZES")) {         /* Options.dll's sizes as the console's, when it is mapped */
        void sr2_vita_module_mapped(const char *stem, uint32_t base, uint32_t span);
        extern void (*sr2_module_mapped_hook)(const char *stem, uint32_t base, uint32_t span);
        sr2_module_mapped_hook = sr2_vita_module_mapped;
    }
#endif
    if (recomp_host_boot_permissive(EXE)) {
        fprintf(stderr, "[sr2] cannot map %s (run in the game's folder)\n", EXE);
        return 1;
    }
#ifdef SR2_DRAWCAP
    if (getenv("SR2_VITA_SIZES")) {         /* the draw capture: the console's sizes, as its main.c makes them
                                               (platform/vita/screens/resolution.c), so the game plays as there */
        void sr2_vita_resolutions_exe(uint32_t base, uint32_t span);
        uint32_t pe = 0x400000u + *(uint32_t *)hle_ptr(0x40003cu);
        sr2_vita_resolutions_exe(0x400000u, *(uint32_t *)hle_ptr(pe + 0x50u));
    }
#endif
    sr2_sampler_start();                    /* the guest functions sampled, when asked (SR2_SAMPLE, PROF) */
    sr2_harness_start();                    /* a scenario and a trace when run.py asks */
    return (int)recomp_host_run();
}
