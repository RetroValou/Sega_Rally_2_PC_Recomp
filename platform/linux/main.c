/* main.c — the native Linux host of the M3 spike (docs/design.md §7, D9):
 * pcrecomp's win32hle answers the Win32 imports, the lifted exe runs from
 * its entry point. Started in the game's folder (tests/oracle/run.py
 * --target recomp runs it in a slot); reads the exe there at run time, so
 * no game byte is in this repository (rules.md #8). */
#include <stdio.h>
#include <stdlib.h>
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
    if (recomp_host_boot_permissive(EXE)) {
        fprintf(stderr, "[sr2] cannot map %s (run in the game's folder)\n", EXE);
        return 1;
    }
    sr2_sampler_start();                    /* the guest functions sampled, when asked (SR2_SAMPLE, PROF) */
    sr2_harness_start();                    /* a scenario and a trace when run.py asks */
    return (int)recomp_host_run();
}
