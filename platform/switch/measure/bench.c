/* bench.c — the bench mode (BENCH=1; the Switch's copy of platform/vita/measure/bench.c): a
 * scenario of tests/oracle/scenarios replayed on the console in lockstep,
 * each drawn frame timed (platform/common/harness.c), so that two builds
 * are compared on the same steps rather than on two races played by hand.
 *
 * study/tools/vita_bench.py pack makes the folder to copy to
 * sdmc:/switch/sr2/port/bench/ (the same pack as the Vita's: its paths are relative):
 *   bench.txt          "scenario <path>", "out <folder>", "file <name>" lines
 *   scenarios/, noise/ the scenario and the files it includes
 *   files/<name>       the game folder's mutable files as the oracle starts
 *                      them (.pristine: SR2.CFG, the save...) and the
 *                      scenario's #!put files (SALU.SR2)
 * Each run writes <out>/runN/ (trace.txt, events.txt, bench.csv, bench.txt).
 *
 * The player's own files are set aside while the bench runs and put back
 * at its end: <name> becomes <name>.play; bench/swapped.txt records what
 * was done before anything is touched, and every start (bench or not) undoes
 * a swap a crash left behind. The replay does not match the PC's bit for
 * bit: the consoles run the portable float mode (design D10). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "nx_host.h"

#define DIR PORT_REL "/bench"
#define SWAPPED DIR "/swapped.txt"

extern void (*sr2_harness_quit_hook)(void);   /* platform/common/harness.c */

static int exists(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0;
}

static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out;
    char buf[16384];
    size_t n;
    if (!in)
        return -1;
    if (!(out = fopen(to, "wb"))) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        fwrite(buf, 1, n, out);
    fclose(in);
    return fclose(out);
}

/* put the player's files back: "P name" (it existed: <name>.play) or
 * "A name" (it was absent: the bench's copy removed) */
static void restore(void)
{
    FILE *f = fopen(SWAPPED, "r");
    char line[300], play[320];
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        char kind = line[0], *name = line + 2;
        name[strcspn(name, "\r\n")] = 0;
        if (!*name)
            continue;
        snprintf(play, sizeof play, "%s.play", name);
        if (kind == 'P' && exists(play)) {
            remove(name);
            rename(play, name);
        } else if (kind == 'A') {
            remove(name);
        }
    }
    fclose(f);
    remove(SWAPPED);
    fprintf(stderr, "[bench] the player's files put back\n");
}

static void quit_hook(void)
{
    restore();
}

/* in the game folder (the current directory), before sr2_harness_start */
void sr2_bench_setup(void)
{
    char line[300], scen[300] = "", out[300] = "", run[340], src[640];
    char names[32][300];
    int nnames = 0, n;
    FILE *f, *sw;

    restore();                          /* a bench a crash interrupted */
    if (!(f = fopen(DIR "/bench.txt", "r")))
        return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "scenario ", 9))
            snprintf(scen, sizeof scen, "%s", line + 9);
        else if (!strncmp(line, "out ", 4))
            snprintf(out, sizeof out, "%s", line + 4);
        else if (!strncmp(line, "file ", 5) && nnames < 32 && !strchr(line + 5, '/'))
            snprintf(names[nnames++], sizeof names[0], "%s", line + 5);
    }
    fclose(f);
    if (!*scen || !*out || !exists(scen)) {
        fprintf(stderr, "[bench] %s/bench.txt: no scenario or no out, or %s missing: no bench\n", DIR, scen);
        return;
    }
    mkdir(out, 0777);
    for (n = 1; n < 1000; n++) {
        snprintf(run, sizeof run, "%s/run%d", out, n);
        if (!exists(run))
            break;
    }
    mkdir(run, 0777);

    /* record first, then swap */
    if (!(sw = fopen(SWAPPED, "w"))) {
        fprintf(stderr, "[bench] cannot write %s: no bench\n", SWAPPED);
        return;
    }
    for (int i = 0; i < nnames; i++)
        fprintf(sw, "%c %s\n", exists(names[i]) ? 'P' : 'A', names[i]);
    fclose(sw);
    for (int i = 0; i < nnames; i++) {
        char play[320];
        snprintf(play, sizeof play, "%.250s.play", names[i]);
        snprintf(src, sizeof src, "%s/files/%.250s", DIR, names[i]);
        if (exists(names[i]))
            rename(names[i], play);
        if (copy_file(src, names[i]))
            fprintf(stderr, "[bench] cannot copy %s\n", src);
    }
    sr2_nx_cfg_resolution(GAME_DIR "/SR2.CFG");    /* at the screen's size, as the player's */
    sr2_harness_quit_hook = quit_hook;

    setenv("SR2H_SCENARIO", scen, 1);
    setenv("SR2H_OUT", run, 1);
    setenv("SR2H_BENCH", "1", 1);
    setenv("SR2H_SHOTS", "0", 1);
    fprintf(stderr, "[bench] scenario %s, out %s, %d files set aside\n", scen, run, nnames);
}
