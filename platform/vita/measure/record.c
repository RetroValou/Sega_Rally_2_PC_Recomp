/* record.c — the audit build records the player's keys (owner, 2026-11-15: the PC was too slow
 * to play the recording runs; the freeze audit's last two colour writers are in championship
 * races only the console's save reaches). With AUDIT=1 (scripts/build_vita.py --freeze-audit)
 * each start is a recording, unless options.txt says `record_keys=0`:
 *   port/record/runN/SR2_SAVE.DAT       the save as the run starts (the replay's starting point)
 *   port/record/runN/base.txt           the scenario the harness runs (lockstep, nothing else)
 *   port/record/runN/recorded_keys.txt  « <step> down|up 0x<dik> », written at each change of screen and at EXIT
 * The pad is given to the game as the keyboard's default bindings (hal_vita.c), so the keys
 * replay on the PC: study/tools/vita_record.py makes the scenario. A recording runs as every
 * scenario does: in lockstep, 60 steps a second, without sound. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "vita.h"

#define DIR PORT_REL "/record"

int hal_option(const char *name, int def);

static int exists(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0;
}

static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out;
    if (!in)
        return -1;
    if (!(out = fopen(to, "wb"))) {
        fclose(in);
        return -1;
    }
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        fwrite(buf, 1, n, out);
    fclose(in);
    return fclose(out);
}

/* in the game folder (the current directory), before sr2_harness_start */
void sr2_record_setup(void)
{
    char run[64], path[96];
    int n;
    if (getenv("SR2H_SCENARIO") || !hal_option("record_keys", 1))
        return;                                 /* a bench runs, or not asked */
    mkdir(DIR, 0777);
    for (n = 1; n < 1000; n++) {
        snprintf(run, sizeof run, "%s/run%d", DIR, n);
        if (!exists(run))
            break;
    }
    mkdir(run, 0777);
    snprintf(path, sizeof path, "%s/SR2_SAVE.DAT", run);
    if (copy_file("SR2_SAVE.DAT", path))
        fprintf(stderr, "[record] no SR2_SAVE.DAT to keep (the replay starts from the install's)\n");
    snprintf(path, sizeof path, "%s/base.txt", run);
    FILE *f = fopen(path, "w");
    if (!f) {
        fprintf(stderr, "[record] cannot write %s: no recording\n", path);
        return;
    }
    fputs("# the audit build's recording (platform/vita/measure/record.c)\nclock lockstep\n", f);
    fclose(f);
    setenv("SR2H_SCENARIO", path, 1);
    setenv("SR2H_OUT", run, 1);
    snprintf(path, sizeof path, "%s/recorded_keys.txt", run);
    setenv("SR2H_RECORD", path, 1);
    setenv("SR2H_SHOTS", "0", 1);
    fprintf(stderr, "[record] the player's keys recorded in %s (the pad as the keyboard; no sound)\n", run);
}
