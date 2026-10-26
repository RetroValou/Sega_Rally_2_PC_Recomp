/* shims.c — the Win32 imports the game calls that win32hle does not answer
 * (M3 spike): each is the smallest answer that lets the game go on, the
 * one a machine without that device gives, and logs its arguments. Found
 * one by one: a permissive bind stops at the first one called
 * (recomp_host_boot_permissive). */
#include <stdio.h>
#include "win32hle.h"

#define LOG(...) fprintf(stderr, "[sr2 shim] " __VA_ARGS__)

/* winmm: no mixer device */
static void w_mixerGetNumDevs(void)
{
    LOG("mixerGetNumDevs() -> 0\n");
    RET(0, 0);
}

static const win32hle_shim sr2_shims[] = {
    { "mixerGetNumDevs", w_mixerGetNumDevs },
    { NULL, NULL },
};

void sr2_shims_register(void)
{
    win32hle_register(sr2_shims);
}
