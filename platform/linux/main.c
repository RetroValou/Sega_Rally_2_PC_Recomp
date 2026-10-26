/* main.c — the native Linux host of the M3 spike (docs/design.md §7, D9):
 * pcrecomp's win32hle answers the Win32 imports, the lifted exe runs from
 * its entry point. Started in the game's folder (tests/oracle/run.py
 * --target recomp runs it in a slot); reads the exe there at run time, so
 * no game byte is in this repository (rules.md #8). */
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "win32hle.h"

void sr2_shims_register(void);           /* shims.c */
void sr2_dinput_register(void);          /* dinput.c */

#define EXE "SEGA RALLY 2.exe"

int main(void)
{
    win32hle_trace = getenv("SR2_HLE_TRACE") != NULL;   /* every import answered, by name */
    recomp_host_init();
    sr2_shims_register();
    sr2_dinput_register();
    if (recomp_host_boot_permissive(EXE)) {
        fprintf(stderr, "[sr2] cannot map %s (run in the game's folder)\n", EXE);
        return 1;
    }
    return (int)recomp_host_run();
}
