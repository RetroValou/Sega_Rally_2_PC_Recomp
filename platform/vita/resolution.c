/* resolution.c — the PS Vita draws at its own screen's size (owner,
 * 2026-11-02): VITA_SCREEN_W x VITA_SCREEN_H for 16:9, VITA_43_W x
 * VITA_43_H for 4:3, and only those two to choose from.
 *
 * The target's resolution patch (sr2-patcher 0.9.1: resolution.asm in
 * Options.dll, wide.asm in the exe) keeps its sizes as data in the writable
 * annexes: (width, height) pairs from the stock 640x480 and 800x600 (the
 * game's modes 0 and 1, kept) to a 0, 0 pair. Options.dll's copy also has
 * five aspect groups (first entry, entries) right before it, the sizes'
 * names after its first 0, 0 pair, and the aspect names (4:3, 16:10, 16:9,
 * 21:9, 32:9) in its code. Here those copies, in guest memory once mapped
 * (the files stay as they are), become 640x480, 800x600, the two Vita
 * sizes; the five aspect groups alternate 4:3 and 16:9 (GROUPS_VITA below),
 * named so. A [Display] Resolution in SR2.CFG that is neither Vita
 * size becomes the 16:9 one at start (main.c; the bench's own SR2.CFG too,
 * bench.c, once its files are in place: no build draws at a size the
 * screen scales, 2026-11-04). An enhancement of this platform: the Vita runs in the
 * portable mode already, not the parity one (docs/design.md D10). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "win32hle.h"
#include "vita.h"

/* the table's start and Options.dll's groups as sr2-patcher 0.9.1 writes
 * them (its full table): anything else is left as it is */
static const uint32_t STOCK[6] = { 640, 480, 800, 600, 1024, 768 };
static const uint32_t GROUPS_FULL[10] = { 0, 5, 5, 7, 12, 8, 20, 4, 24, 3 };
static const char NAMES_FULL[] = "4\0" "3\0" "16\0" "10\0" "16\0" "9\0" "21\0" "9\0" "32\0" "9";
static const char NAMES_VITA[sizeof NAMES_FULL] = "4\0" "3\0" "16\0" "9\0" "4\0" "3\0" "16\0" "9\0" "4\0" "3";

static const uint32_t TABLE[10] = { 640, 480, 800, 600, VITA_43_W, VITA_43_H, VITA_SCREEN_W, VITA_SCREEN_H, 0, 0 };
/* The page's ASPECT RATIO row: two places, 4:3 and 16:9 (the count, a
 * patch site, set to 2 in options() below). The five groups alternate
 * 4:3, 16:9, 4:3, 16:9, 4:3 all the same, so that each press still turns
 * the aspect over if the count could not be set. With the four wide groups
 * all 16:9 (until 2026-11-05) coming back to 4:3 took as many presses left
 * as had gone right (the owner). */
static const uint32_t GROUPS_VITA[10] = { 2, 1, 3, 1, 2, 1, 3, 1, 2, 1 };   /* 4:3 entry 2, 16:9 entry 3, alternating */

/* the first table in [p, p + n), or NULL; its entry count in *entries */
static uint8_t *find_table(uint8_t *p, uint32_t n, uint32_t *entries)
{
    for (uint32_t i = 0; i + sizeof STOCK + 8 <= n; i += 4) {
        if (memcmp(p + i, STOCK, sizeof STOCK))
            continue;
        uint32_t k = 0, w;
        while (i + 8 * (k + 1) <= n && (memcpy(&w, p + i + 8 * k, 4), w))
            k++;
        *entries = k;
        return p + i;
    }
    return NULL;
}

void sr2_vita_resolutions_exe(uint32_t base, uint32_t span)
{
    uint32_t entries = 0;
    uint8_t *t = find_table((uint8_t *)hle_ptr(base), span, &entries);
    if (!t || entries < 4) {
        fprintf(stderr, "[res] exe: the size table not found: sizes as the patch has them\n");
        return;
    }
    memcpy(t, TABLE, sizeof TABLE);
    fprintf(stderr, "[res] exe: %u sizes -> 640x480, 800x600, %ux%u, %ux%u\n", entries, VITA_43_W, VITA_43_H,
            VITA_SCREEN_W, VITA_SCREEN_H);
}

static void options(uint32_t base, uint32_t span)
{
    uint8_t *img = (uint8_t *)hle_ptr(base), *t;
    uint32_t entries = 0;
    if (!(t = find_table(img, span, &entries)) || entries < 4 || t - img < 40 || memcmp(t - 40, GROUPS_FULL, 40)) {
        fprintf(stderr, "[res] Options.dll: the table or its groups not as expected: left as it is\n");
        return;
    }
    /* resolution.asm finds the sizes' names after the first 0, 0 pair: the
     * new ones go right after the new table, over the old entries */
    uint8_t *old_names = t + 8 * (entries + 1), *names = t + sizeof TABLE;
    size_t old_len = 0;
    for (uint32_t k = 0; k < entries; k++)
        old_len += strlen((const char *)old_names + old_len) + 1;
    char text[64];
    int len = snprintf(text, sizeof text, "640X480%c800X600%c%uX%u%c%uX%u", 0, 0, VITA_43_W, VITA_43_H, 0,
                       VITA_SCREEN_W, VITA_SCREEN_H) + 1;
    size_t room = (size_t)(old_names + old_len - names);
    if (len <= 0 || (size_t)len > room) {
        fprintf(stderr, "[res] Options.dll: no room for the sizes' names: left as it is\n");
        return;
    }
    uint8_t *aspect = NULL;                     /* the aspect names, in the code before the data */
    for (uint8_t *q = t - 40 - sizeof NAMES_FULL; q >= img && !aspect; q--)
        if (!memcmp(q, NAMES_FULL, sizeof NAMES_FULL))
            aspect = q;
    /* the row's five places down to two (owner, 2026-11-05): resolution.asm's
     * init writes the count with `mov dword [esi + 0x74], 5` at 0x1015431A;
     * its immediate is a patch site (analysis/Options/patch_sites.txt, pcrecomp
     * PCR-40), which the lifted code reads from memory: 2 here */
    static const uint8_t COUNT_INSN[7] = { 0xC7, 0x46, 0x74, 0x05, 0x00, 0x00, 0x00 };
    const uint32_t count_at = 0x1015431Au - 0x10000000u;
    int two = 0;
    if (count_at + sizeof COUNT_INSN <= span && !memcmp(img + count_at, COUNT_INSN, sizeof COUNT_INSN)) {
        img[count_at + 3] = 2;
        two = 1;
    }
    memcpy(t - 40, GROUPS_VITA, sizeof GROUPS_VITA);
    memcpy(t, TABLE, sizeof TABLE);
    memset(names, 0, room);
    memcpy(names, text, (size_t)len);
    if (aspect)
        memcpy(aspect, NAMES_VITA, sizeof NAMES_VITA);
    fprintf(stderr, "[res] Options.dll: 4:3 = %ux%u, 16:9 = %ux%u, %s%s\n", VITA_43_W, VITA_43_H, VITA_SCREEN_W,
            VITA_SCREEN_H, two ? "two aspects" : "five aspects (the count's instruction not as expected)",
            aspect ? "" : " (the aspect names not found: shown as the patch has them)");
}

void sr2_vita_module_mapped(const char *stem, uint32_t base, uint32_t span)
{
    if (!strcasecmp(stem, "Options"))
        options(base, span);
}

static char *find_nocase(char *s, const char *what)     /* newlib has no strcasestr */
{
    size_t n = strlen(what);
    for (; *s; s++)
        if (!strncasecmp(s, what, n))
            return s;
    return NULL;
}

static int is_vita_size(const char *v, size_t n)
{
    char a[16], b[16];
    snprintf(a, sizeof a, "%ux%u", VITA_SCREEN_W, VITA_SCREEN_H);
    snprintf(b, sizeof b, "%ux%u", VITA_43_W, VITA_43_H);
    return (n == strlen(a) && !strncasecmp(v, a, n)) || (n == strlen(b) && !strncasecmp(v, b, n));
}

/* the first [Display] Resolution in SR2.CFG (the one GetPrivateProfileString
 * reads) to the 16:9 size unless it is one of the two */
void sr2_vita_cfg_resolution(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = n > 0 && n < (1 << 20) ? malloc((size_t)n + 1) : NULL;
    size_t got = text ? fread(text, 1, (size_t)n, f) : 0;
    fclose(f);
    if (!text || got != (size_t)n) {
        free(text);
        return;
    }
    text[n] = 0;
    char *sec = find_nocase(text, "[Display]"), *val = NULL;
    for (char *nl = sec ? strchr(sec, '\n') : NULL; nl && !val; nl = strchr(nl + 1, '\n')) {
        char *line = nl + 1 + strspn(nl + 1, " \t");
        if (*line == '[' || !*line)
            break;
        if (!strncasecmp(line, "Resolution", 10) && (val = strchr(line, '=')))
            val += 1 + strspn(val + 1, " \t");
    }
    size_t vl = val ? strcspn(val, "\r\n") : 0;
    if (val && is_vita_size(val, vl)) {
        free(text);
        return;
    }
    char size[16];
    if (val && vl == 7 && !strncasecmp(val, "724x544", 7))   /* the 4:3 size before 2026-11-05: still 4:3 */
        snprintf(size, sizeof size, "%uX%u", VITA_43_W, VITA_43_H);
    else
        snprintf(size, sizeof size, "%uX%u", VITA_SCREEN_W, VITA_SCREEN_H);
    if ((f = fopen(path, "wb"))) {
        if (val) {                              /* the value replaced */
            fwrite(text, 1, (size_t)(val - text), f);
            fputs(size, f);
            fputs(val + vl, f);
        } else if (sec) {                       /* a line under the header */
            char *nl = strchr(sec, '\n');
            size_t head = nl ? (size_t)(nl - text) + 1 : (size_t)n;
            fwrite(text, 1, head, f);
            fprintf(f, "Resolution = %s\r\n", size);
            fputs(text + head, f);
        } else
            fprintf(f, "%s\r\n[Display]\r\nResolution = %s\r\n", text, size);
        fclose(f);
        fprintf(stderr, "[res] SR2.CFG: Resolution set to %s (the Vita's screen)\n", size);
    }
    free(text);
}
