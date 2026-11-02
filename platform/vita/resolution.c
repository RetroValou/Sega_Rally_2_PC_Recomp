/* resolution.c — the PS Vita draws at its own screen's size (owner,
 * 2026-11-02): 960x544 for 16:9, 724x544 for 4:3, and only those two to
 * choose from. The target's resolution patch (sr2-patcher's resolution.asm
 * in Options.dll, wide.asm in the exe) keeps its table of sizes as data in
 * the writable annexes: (width, height) pairs from the stock 640x480 and
 * 800x600 (the game's modes 0 and 1, kept) to 0, 0; Options.dll's also has
 * five aspect groups (first entry, entries) before it, the sizes' names
 * after it, and the aspect names (4:3, 16:10, 16:9, 21:9, 32:9) in its code.
 * Here those copies, in guest memory once mapped (the files stay as they
 * are), become 640x480, 800x600, 724x544, 960x544; the 4:3 group holds
 * 724x544 and every wide group 960x544, all named 16:9. A [Display]
 * Resolution in SR2.CFG that is neither of the two becomes 960X544 at start
 * (not in the bench, whose files are its own). An enhancement of this
 * platform: the Vita's run is in the portable mode already, not the parity
 * one (docs/design.md D10). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "win32hle.h"

#define W43 724
#define W169 960
#define H 544

static const uint32_t STOCK[6] = { 640, 480, 800, 600, 1024, 768 };   /* the table's start, as the patcher writes it */
static const uint32_t TABLE[10] = { 640, 480, 800, 600, W43, H, W169, H, 0, 0 };
static const uint32_t GROUPS_FULL[10] = { 0, 5, 5, 7, 12, 8, 20, 4, 24, 3 };   /* sr2-patcher 0.9.1, the full table */
static const uint32_t GROUPS_VITA[10] = { 2, 1, 3, 1, 3, 1, 3, 1, 3, 1 };
static const char NAMES_FULL[] = "4\0" "3\0" "16\0" "10\0" "16\0" "9\0" "21\0" "9\0" "32\0" "9";   /* 25 bytes */
static const char NAMES_VITA[] = "4\0" "3\0" "16\0" "9\0" "16\0" "9\0" "16\0" "9\0" "16\0" "9\0";  /* 24 + 1 */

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

static void put_table(uint8_t *t, uint32_t entries)
{
    if (entries < 4)
        return;
    memcpy(t, TABLE, sizeof TABLE);
}

void sr2_vita_resolutions_exe(uint32_t base, uint32_t span)
{
    uint32_t entries;
    uint8_t *t = find_table((uint8_t *)hle_ptr(base), span, &entries);
    if (!t) {
        fprintf(stderr, "[res] the exe's size table not found: sizes as the game has them\n");
        return;
    }
    put_table(t, entries);
    fprintf(stderr, "[res] exe: %u sizes -> 640x480, 800x600, %ux%u, %ux%u\n", entries, W43, H, W169, H);
}

static void options(uint32_t base, uint32_t span)
{
    uint8_t *img = (uint8_t *)hle_ptr(base), *t;
    uint32_t entries;
    if (!(t = find_table(img, span, &entries)) || t - img < 40 || memcmp(t - 40, GROUPS_FULL, 40)) {
        fprintf(stderr, "[res] Options.dll: the table or its groups not as expected: left as it is\n");
        return;
    }
    char *names = NULL;
    for (uint8_t *q = t - 40; q > img + sizeof NAMES_FULL && !names; q--)
        if (!memcmp(q - sizeof NAMES_FULL, NAMES_FULL, sizeof NAMES_FULL))
            names = (char *)(q - sizeof NAMES_FULL);
    /* resolution.asm finds the sizes' names after the first 0, 0 pair: the
     * new ones go right after the new table, over the old entries */
    uint8_t *old_strs = t + 8 * (entries + 1), *strs = t + sizeof TABLE;
    size_t old_room = 0;
    for (uint32_t k = 0; k < entries; k++)
        old_room += strlen((const char *)old_strs + old_room) + 1;
    size_t room = (size_t)(old_strs + old_room - strs);
    static const char STRS[] = "640X480\0" "800X600\0" "724X544\0" "960X544";
    if (entries < 4 || room < sizeof STRS) {
        fprintf(stderr, "[res] Options.dll: no room for the names: left as it is\n");
        return;
    }
    memcpy(t - 40, GROUPS_VITA, 40);
    put_table(t, entries);
    memset(strs, 0, room);
    memcpy(strs, STRS, sizeof STRS);
    if (names)
        memcpy(names, NAMES_VITA, sizeof NAMES_FULL);
    fprintf(stderr, "[res] Options.dll: 4:3 = %ux%u, 16:9 = %ux%u%s\n", W43, H, W169, H,
            names ? "" : " (aspect names not found: shown as the patch has them)");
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

/* SR2.CFG's first [Display] Resolution to 960X544 unless it is one of the two */
void sr2_vita_cfg_resolution(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = n > 0 && n < (1 << 20) ? malloc((size_t)n + 1) : NULL;
    if (!text || fread(text, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(text);
        return;
    }
    fclose(f);
    text[n] = 0;
    char *sec = find_nocase(text, "[Display]");
    char *key = NULL, *end = sec ? strchr(sec, '\n') : NULL;
    while (end && !key) {                       /* the section's lines */
        char *line = end + 1;
        if (*line == '[' || !*line)
            break;
        char *s = line + strspn(line, " \t");
        if (!strncasecmp(s, "Resolution", 10))
            key = s;
        end = strchr(line, '\n');
    }
    char *val = key ? strchr(key, '=') : NULL;
    if (val) {
        val++;
        val += strspn(val, " \t");
        size_t vl = strcspn(val, "\r\n");
        if ((vl == 7 && (!strncasecmp(val, "960x544", 7) || !strncasecmp(val, "724x544", 7))))
            goto done;
    }
    f = fopen(path, "wb");
    if (!f)
        goto done;
    if (val) {                                  /* the value replaced */
        size_t vl = strcspn(val, "\r\n");
        fwrite(text, 1, (size_t)(val - text), f);
        fputs("960X544", f);
        fputs(val + vl, f);
    } else if (sec) {                           /* a line added under the header */
        char *nl = strchr(sec, '\n');
        size_t head = nl ? (size_t)(nl - text) + 1 : (size_t)n;
        fwrite(text, 1, head, f);
        fputs("Resolution = 960X544\r\n", f);
        fputs(text + head, f);
    } else {
        fputs(text, f);
        fputs("\r\n[Display]\r\nResolution = 960X544\r\n", f);
    }
    fclose(f);
    fprintf(stderr, "[res] SR2.CFG: Resolution set to 960X544 (the Vita's screen)\n");
done:
    free(text);
}
