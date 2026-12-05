/* shims.c — the Win32 imports the game calls that win32hle does not answer
 * (M3 spike): each is the smallest answer that lets the game go on, the
 * one a machine without that device gives, and logs its arguments. Found
 * one by one: a permissive bind stops at the first one called
 * (recomp_host_boot_permissive). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"

#define LOG(...) fprintf(stderr, "[sr2 shim] " __VA_ARGS__)

/* winmm: no mixer device */
static void w_mixerGetNumDevs(void)
{
    LOG("mixerGetNumDevs() -> 0\n");
    RET(0, 0);
}

/* kernel32: page locking means nothing here; the pages stay where they are */
static void k_VirtualLock(void)
{
    LOG("VirtualLock(0x%08x, %u) -> TRUE\n", A32(0), A32(1));
    RET(1, 2);
}
static void k_VirtualUnlock(void)
{
    LOG("VirtualUnlock(0x%08x, %u) -> TRUE\n", A32(0), A32(1));
    RET(1, 2);
}

/* dsound: no device, as in the oracle (its Wine prefix has no audio driver:
 * DirectSoundCreate fails, "invalid parameter: lpcGUID" under +dsound), so the game takes its no-sound path. Sound is
 * M5's; win32hle's DirectSound would play it (the game's sound set-up
 * crashed on it then: a stack imbalance not yet found). */
static void s_DirectSoundCreate(void)                  /* (guid, &ds, outer) */
{
    LOG("DirectSoundCreate -> DSERR_INVALIDPARAM (no audio, as the oracle)\n");
    if (A32(1))
        MEM32(A32(1)) = 0;
    RET(0x80070057u, 3);
}

/* kernel32: the host sends no thread notifications to DLLs anyway */
static void k_DisableThreadLibraryCalls(void)
{
    RET(1, 1);
}

/* kernel32: a host thread cannot be killed safely; the guest's thread is
 * left to run (MGAudio stops its own this way) and the call reports success.
 * A thread that matters for the state would show in the trace. */
static void k_TerminateThread(void)
{
    LOG("TerminateThread(0x%x, %u): thread left running\n", A32(0), A32(1));
    RET(1, 2);
}

/* kernel32: the user's language, which the game reads at each start (exe 0x4272b0, called from
 * 0x427672: [config+0x60], its primary language 7..0x11 choosing the text: German 7, English 9,
 * Spanish 0xa, French 0xc, Italian 0x10). SR2_LANG (en, fr, de, it, es; the PS Vita: options.txt
 * lang) gives what a Windows set to that language answers; unset or unknown: US English, 0x0409,
 * the oracle's (2026-11-25, owner: the game in the other languages). Every language installs the
 * same game files (scripts/prepare_game.py: only HELP/ and README.txt differ). */
static void k_GetUserDefaultLangID(void)
{
    static const struct { const char *k; uint32_t id; } langs[] = {
        {"en", 0x0409u}, {"fr", 0x040Cu}, {"de", 0x0407u}, {"it", 0x0410u}, {"es", 0x040Au},
    };
    static int logged;
    const char *e = getenv("SR2_LANG");
    uint32_t id = 0x0409u;
    for (unsigned i = 0; e && i < sizeof langs / sizeof langs[0]; i++)
        if (!strcmp(e, langs[i].k))
            id = langs[i].id;
    if (!logged++)
        LOG("GetUserDefaultLangID -> 0x%04x (SR2_LANG %s)\n", id, e ? e : "unset");
    RET(id, 0);
}

static const win32hle_shim sr2_shims[] = {
    { "GetUserDefaultLangID", k_GetUserDefaultLangID },
    { "TerminateThread", k_TerminateThread },
    { "DisableThreadLibraryCalls", k_DisableThreadLibraryCalls },
    { "dsound.dll#1", s_DirectSoundCreate },
    { "DirectSoundCreate", s_DirectSoundCreate },
    { "mixerGetNumDevs", w_mixerGetNumDevs },
    { "VirtualLock", k_VirtualLock },
    { "VirtualUnlock", k_VirtualUnlock },
    { NULL, NULL },
};

void sr2_shims_register(void)
{
    win32hle_register(sr2_shims);
}
