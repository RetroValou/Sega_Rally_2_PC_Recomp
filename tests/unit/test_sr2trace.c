/* Unit test of src/trace/sr2trace.c: scenario parsing, key timing, trace and
 * dump output, counters. No game needed (fake guest memory). */
#define _DEFAULT_SOURCE                 /* realpath, PATH_MAX */
#include "sr2trace.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t mem[0x100];      /* guest addresses 0x1000..0x10ff */

static int read_mem(uint32_t addr, void *dst, uint32_t len, void *user)
{
    (void)user;
    if (addr < 0x1000 || addr + len > 0x1100)
        return -1;
    memcpy(dst, mem + (addr - 0x1000), len);
    return 0;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *s;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    s = malloc(n + 1);
    s[fread(s, 1, n, f)] = 0;
    fclose(f);
    return s;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    char path[512], err[256], shot[SR2T_NAME], *trace, *events;
    static sr2t t;
    FILE *f;
    int i, act;

    snprintf(path, sizeof path, "%s/scenario.txt", dir);
    f = fopen(path, "w");
    fputs("# test\n#!put ignored by the C parser\nclock real\nspeed 3\n"
          "trace v 0x1000 4\ntrace p *0x1004+4 8\ncount c 0x1234\n"
          "5 quit\n2 tap RETURN 2\n1 shot one\n3 dump d 0x1000 4\n1 down up\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == 0);
    CHECK(t.ncmds == 5 && t.nregions == 2 && t.ncounters == 1);
    CHECK(t.lockstep == 0 && t.speed == 3);
    CHECK(t.cmds[0].frame == 1 && t.cmds[4].frame == 5);   /* sorted, stable */
    CHECK(sr2t_key_code("return") == 0x1c && sr2t_key_code("UP") == 0xc8);

    memset(mem, 0, sizeof mem);
    mem[0] = 0x78; mem[1] = 0x56; mem[2] = 0x34; mem[3] = 0x12;
    mem[4] = 0x10; mem[5] = 0x10;           /* pointer 0x1010 at 0x1004 */
    CHECK(sr2t_open(&t, dir, "unit", read_mem, NULL) == 0);
    for (i = 0; i < 6 && !t.quit; i++) {
        act = sr2t_step(&t, shot, sizeof shot);
        t.counters[0].n += 2;
        if (i == 1)
            CHECK((act & SR2T_ACT_SHOT) && !strcmp(shot, "one") && (act & SR2T_ACT_KEYS));
        if (i == 2)
            CHECK(t.keys[0x1c] == 0x80);
        if (i == 4)
            CHECK(t.keys[0x1c] == 0);       /* tap of 2 steps from step 2 */
        if (i == 5)
            CHECK(act & SR2T_ACT_QUIT);
    }
    CHECK(t.quit && t.frame == 6);
    sr2t_close(&t);

    snprintf(path, sizeof path, "%s/trace.txt", dir);
    trace = slurp(path);
    {
        char head[64];
        snprintf(head, sizeof head, "# sr2trace %d target=unit", SR2T_VERSION);
        CHECK(trace && strstr(trace, head));
    }
    CHECK(trace && strstr(trace, "\n0 v=12345678 p="));
    CHECK(trace && strstr(trace, " c=4\n"));
    snprintf(path, sizeof path, "%s/events.txt", dir);
    events = slurp(path);
    CHECK(events && strstr(events, "2 key RETURN down") && strstr(events, "4 key RETURN up"));
    CHECK(events && strstr(events, "3 dump d 0x1000 0x4") && strstr(events, "5 quit"));
    snprintf(path, sizeof path, "%s/dump_d_3.bin", dir);
    f = fopen(path, "rb");
    CHECK(f != NULL);
    if (f)
        fclose(f);
    free(trace);
    free(events);

    /* version 2: floating-point study directives */
    snprintf(path, sizeof path, "%s/scenario_fp.txt", dir);
    f = fopen(path, "w");
    fputs("fpu\nfpcw 0x007f\ntrace v 0x1000 4\n"
          "fpsite s1 exe 0x47a303 log\n"
          "fpsite s2 MGameGL.dll 0x100042b8 ulp24 4 st01\n"
          "fpsse r1 exe 0x46b5a0 xmm0 esp+4 exact\n"
          "1 quit\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == 0);
    CHECK(t.fpu && t.force_cw && t.cw_value == 0x7f && t.nfpsites == 3);
    CHECK(t.fpsites[0].mode == SR2T_FP_LOG && t.fpsites[0].outs == SR2T_FP_ST0 && t.fpsites[0].addr == 0x47a303);
    CHECK(t.fpsites[1].mode == SR2T_FP_ULP24 && t.fpsites[1].arg == 4 && t.fpsites[1].outs == 3 &&
          !strcmp(t.fpsites[1].module, "MGameGL.dll"));
    CHECK(t.fpsites[2].sse && t.fpsites[2].sse_dst == 0 && !strcmp(t.fpsites[2].sse_src, "esp+4") &&
          t.fpsites[2].mode == SR2T_FP_EXACT);
    CHECK(sr2t_open(&t, dir, "unit", read_mem, NULL) == 0);
    t.fpcw = 0x027f;
    t.fpsites[0].n = 7;
    sr2t_step(&t, shot, sizeof shot);
    sr2t_step(&t, shot, sizeof shot);
    sr2t_close(&t);
    snprintf(path, sizeof path, "%s/trace.txt", dir);
    trace = slurp(path);
    CHECK(trace && strstr(trace, "s1:fp:exe:0x47a303") && strstr(trace, ",fpcw,mxcsr\n"));
    CHECK(trace && strstr(trace, "\n0 v=12345678 s1=7 s2=0 r1=0 fpcw=027f mxcsr=0000\n"));
    free(trace);
    snprintf(path, sizeof path, "%s/scenario_rel.txt", dir);
    f = fopen(path, "w");
    fputs("fpsse r exe 0x46b791 xmm1 xmm1 rel 0.5\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == 0);
    CHECK(t.nfpsites == 1 && t.fpsites[0].sse && t.fpsites[0].mode == SR2T_FP_REL && t.fpsites[0].arg == 0.5);
    snprintf(path, sizeof path, "%s/scenario_bad.txt", dir);
    f = fopen(path, "w");
    fputs("fpsse r exe 0x46b5a0 xmm0 esp+4 round53\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == -1);

    /* version 4: include, masks, alloc */
    snprintf(path, sizeof path, "%s/masks.txt", dir);
    f = fopen(path, "w");
    fputs("mask 0x1008 4\nmask *0x1004+0 6\nmask 0x2000 4   # no region there\n", f);
    fclose(f);
    snprintf(path, sizeof path, "%s/scenario_v4.txt", dir);
    f = fopen(path, "w");
    fputs("trace a 0x1000 16\ntrace p *0x1004+4 8\ninclude masks.txt\n"
          "1 alloc 100\n1 palloc 28\n9 quit\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == 0);
    CHECK(t.nmasks == 3 && t.masks[1].kind == 1 && t.masks[1].addr == 0x1004 && t.masks[1].len == 6);
    CHECK(t.ncmds == 3 && t.cmds[0].op == SR2T_ALLOC);
    memset(mem, 0, sizeof mem);
    mem[4] = 0x10; mem[5] = 0x10;           /* pointer 0x1010 at 0x1004: p = 0x1014..0x101b */
    CHECK(sr2t_open(&t, dir, "unit", read_mem, NULL) == 0);
    act = sr2t_step(&t, shot, sizeof shot);                 /* step 0: reference */
    CHECK(!(act & SR2T_ACT_ALLOC) && t.nalloc == 0);
    mem[0x09] = 0xaa;                                       /* masked in a */
    mem[0x15] = 0xbb;                                       /* object offset 5: masked in p */
    act = sr2t_step(&t, shot, sizeof shot);                 /* step 1: same hashes */
    CHECK((act & SR2T_ACT_ALLOC) && t.nalloc == 2 && t.alloc[0] == 100 && t.alloc[1] == 28 &&
          t.alloc_kind[0] == SR2T_ALLOC_GAME && t.alloc_kind[1] == SR2T_ALLOC_PROCESS);
    mem[0x0c] = 0xcc;                                       /* not masked in a */
    mem[0x16] = 0xdd;                                       /* object offset 6: not masked */
    act = sr2t_step(&t, shot, sizeof shot);                 /* step 2: both differ */
    CHECK(!(act & SR2T_ACT_ALLOC) && t.nalloc == 0);
    sr2t_close(&t);
    snprintf(path, sizeof path, "%s/trace.txt", dir);
    trace = slurp(path);
    CHECK(trace && strstr(trace, " masks=3:"));
    if (trace) {
        char l0[128] = "", l1[128] = "", l2[128] = "";
        char *a = strstr(trace, "\n0 "), *b = strstr(trace, "\n1 "), *c = strstr(trace, "\n2 ");
        if (a && b && c) {
            sscanf(a + 3, "%127[^\n]", l0);
            sscanf(b + 3, "%127[^\n]", l1);
            sscanf(c + 3, "%127[^\n]", l2);
        }
        CHECK(l0[0] && !strcmp(l0, l1));
        CHECK(l2[0] && strcmp(l1, l2) && strncmp(l1, l2, 20) && strcmp(strchr(l1, 'p'), strchr(l2, 'p')));
    }
    free(trace);
    snprintf(path, sizeof path, "%s/scenario_loop.txt", dir);
    f = fopen(path, "w");
    fputs("include scenario_loop.txt\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == -1 && strstr(err, "too deep"));

    /* cover sites (v5): parsed and sorted for the hook's binary search */
    snprintf(path, sizeof path, "%s/scenario_cover.txt", dir);
    f = fopen(path, "w");
    fputs("cover 0x401300\ncover 0x401100\ncover 0x401200\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == 0);
    CHECK(t.ncovers == 3 && t.covers[0] == 0x401100 && t.covers[1] == 0x401200 && t.covers[2] == 0x401300);

    /* substitute (v6) and substitute @list (v7): addresses kept in order, a
     * list only flagged (the list itself goes to sr2sub.dll) */
    snprintf(path, sizeof path, "%s/scenario_subst.txt", dir);
    f = fopen(path, "w");
    fputs("substitute 0x46b5f0\nsubstitute 0x46b560\nsubstitute @all.list\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == 0);
    CHECK(t.nsubsts == 2 && t.substs[0] == 0x46b5f0 && t.substs[1] == 0x46b560 && t.subst_list == 1);
    f = fopen(path, "w");
    fputs("substitute\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == -1 && strstr(err, "substitute <addr>"));

    /* a region larger than the hashing buffer is refused, not truncated */
    snprintf(path, sizeof path, "%s/scenario_big.txt", dir);
    f = fopen(path, "w");
    fputs("trace ok 0x1000 0x4000\ntrace big 0x1000 0x4001\n", f);
    fclose(f);
    CHECK(sr2t_load(&t, path, err, sizeof err) == -1 && strstr(err, ":2:") && strstr(err, "SR2T_MAX_REGION"));
    /* capture (v8): a counter that also asks for its first N entries */
    {
        static sr2t t2;
        snprintf(path, sizeof path, "%s/capture.txt", dir);
        f = fopen(path, "w");
        fputs("capture cap 0x2000 3\ncount c 0x1234\n1 quit\n", f);
        fclose(f);
        CHECK(sr2t_load(&t2, path, err, sizeof err) == 0);
        CHECK(t2.ncounters == 2 && t2.counters[0].addr == 0x2000 && t2.counters[0].capture == 3);
        CHECK(t2.counters[1].capture == 0);
        f = fopen(path, "w");
        fputs("capture cap 0x2000\n", f);       /* N missing */
        fclose(f);
        CHECK(sr2t_load(&t2, path, err, sizeof err) != 0);
        /* capture @<file>: one-shot sites from a list relative to the scenario */
        snprintf(path, sizeof path, "%s/capture.list", dir);
        f = fopen(path, "w");
        fputs("# functions\n0x3000\n\n0x1000  # first\nMGameGL.dll 0x10001230\n", f);
        fclose(f);
        snprintf(path, sizeof path, "%s/capture.txt", dir);
        f = fopen(path, "w");
        fputs("capture @capture.list\n1 quit\n", f);
        fclose(f);
        CHECK(sr2t_load(&t2, path, err, sizeof err) == 0);
        CHECK(t2.cover_capture == 1 && t2.ncovers == 2 && t2.covers[0] == 0x1000 && t2.covers[1] == 0x3000);
        CHECK(t2.ndllcaps == 1 && !strcmp(t2.dllcaps[0].module, "MGameGL.dll") && t2.dllcaps[0].pref == 0x10001230);
        {                                       /* an absolute list path, as run.py writes it in a slot */
            char list[PATH_MAX + 32], abs[PATH_MAX];
            CHECK(realpath(dir, abs) != NULL);
            snprintf(list, sizeof list, "%s/capture.list", abs);
            f = fopen(path, "w");
            fprintf(f, "capture @%s\n1 quit\n", list);
            fclose(f);
            CHECK(sr2t_load(&t2, path, err, sizeof err) == 0 && t2.ncovers == 2);
        }
    }


    printf("%s (%d failure(s))\n", failures ? "FAILED" : "ok", failures);
    return failures != 0;
}
