/* dxrec.c — the native side of the DirectDraw / Direct3D record
 * (docs/testing/ddraw-record.md): the calls src/dx6 receives from the
 * lifted game, written as tests/oracle/ddrec/ddrec.c writes the original's
 * under Wine, so tests/oracle/ddrec_compare.py can set them side by side.
 * Enabled by SR2D_STEPS=<from>:<to> with SR2H_OUT (run.py --ddrec). Object
 * ids follow creation order as ddrec's do; the facade makes fewer objects
 * than Wine (no separate IDirectDraw4 interface), so the comparison
 * ignores ids. The record is game-derived: it lives in the run folder. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "dx6.h"

void (*dx6_now)(uint32_t *step, uint32_t *frame);    /* the harness's clock, when a scenario runs */

static FILE *out;
static uint32_t from_step, to_step, last_step = ~0u;
static int tried;
int dxrec_off;

static FILE *rec_file(void)
{
    if (!tried) {
        const char *steps = getenv("SR2D_STEPS"), *dir = getenv("SR2H_OUT");
        unsigned a, b;
        char path[600];
        tried = 1;
        if (!steps || !dir || sscanf(steps, "%u:%u", &a, &b) != 2) {
            dxrec_off = 1;
            return NULL;
        }
        from_step = a;
        to_step = b;
        snprintf(path, sizeof path, "%s/ddraw.txt", dir);
        if (!(out = fopen(path, "w"))) {
            fprintf(stderr, "[dx6] cannot write %s\n", path);
            dxrec_off = 1;
            return NULL;
        }
        setvbuf(out, NULL, _IOFBF, 1 << 20);
        fprintf(out, "# ddrec 3 steps=%u:%u\n", from_step, to_step);
    }
    return out;
}

int dxrec_on(void)
{
    uint32_t s = 0, f = 0;
    if (!rec_file())
        return 0;
    if (dx6_now)
        dx6_now(&s, &f);
    return s >= from_step && s <= to_step;
}

void dxrec_line_(const char *fmt, ...)
{
    uint32_t s = 0, f = 0;
    va_list ap;
    if (dx6_now)
        dx6_now(&s, &f);
    if (s != last_step) {       /* the run ends with _exit: flush each finished step */
        fflush(out);
        last_step = s;
    }
    fprintf(out, "%u %u ", s, f);
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fputc('\n', out);
}

void dxrec_flush(void)
{
    if (out)
        fflush(out);
}

uint64_t dxrec_fnv(const void *p, uint32_t len, uint64_t h)
{
    const uint8_t *b = (const uint8_t *)p;
    if (!h)
        h = 0xcbf29ce484222325ull;
    while (len--) {
        h ^= *b++;
        h *= 0x100000001b3ull;
    }
    return h;
}

/* the vertices without D3DFVF_RESERVED1's dword (ddrec.c's fnv_vertices) */
uint64_t dxrec_fnv_vertices(const void *v, uint32_t n, uint32_t fvf)
{
    uint32_t size = fvf_size(fvf), res = (fvf & 0xe) == 0x4 ? 16 : 12;
    uint64_t h = 0;
    if (fvf & 0x10)
        res += 12;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *p = (const uint8_t *)v + (size_t)i * size;
        if (fvf & 0x20) {
            h = dxrec_fnv(p, res, h);
            h = dxrec_fnv(p + res + 4, size - res - 4, h);
        } else
            h = dxrec_fnv(p, size, h);
    }
    return h;
}
