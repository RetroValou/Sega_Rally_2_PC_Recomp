/* sr2trace — see sr2trace.h. */
#include "sr2trace.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* Defaults when a scenario declares no region: the random generator (part of
 * the state, rules.md) and the car table with the first four cars. The car
 * object is at least 0x6e0 bytes (+0x6d8/+0x6dc are documented fields). */
static const struct { const char *name; int kind; uint32_t addr, off, len; } DEFAULT_REGIONS[] = {
    {"rng", 0, 0x4cdc20, 0, 4},
    {"cartab", 0, 0x4d64bc, 0, 32},
    {"car0", 1, 0x4d64bc, 0, 0x700},
    {"car1", 1, 0x4d64c0, 0, 0x700},
    {"car2", 1, 0x4d64c4, 0, 0x700},
    {"car3", 1, 0x4d64c8, 0, 0x700},
};

static const struct { const char *name; int dik; } KEYS[] = {
    {"ESCAPE", 0x01}, {"1", 0x02}, {"2", 0x03}, {"3", 0x04}, {"4", 0x05}, {"5", 0x06},
    {"6", 0x07}, {"7", 0x08}, {"8", 0x09}, {"9", 0x0a}, {"0", 0x0b}, {"BACK", 0x0e},
    {"TAB", 0x0f}, {"Q", 0x10}, {"W", 0x11}, {"E", 0x12}, {"R", 0x13}, {"T", 0x14},
    {"Y", 0x15}, {"U", 0x16}, {"I", 0x17}, {"O", 0x18}, {"P", 0x19}, {"RETURN", 0x1c},
    {"LCONTROL", 0x1d}, {"A", 0x1e}, {"S", 0x1f}, {"D", 0x20}, {"F", 0x21}, {"G", 0x22},
    {"H", 0x23}, {"J", 0x24}, {"K", 0x25}, {"L", 0x26}, {"LSHIFT", 0x2a}, {"Z", 0x2c},
    {"X", 0x2d}, {"C", 0x2e}, {"V", 0x2f}, {"B", 0x30}, {"N", 0x31}, {"M", 0x32},
    {"RSHIFT", 0x36}, {"LMENU", 0x38}, {"SPACE", 0x39}, {"F1", 0x3b}, {"F2", 0x3c},
    {"F3", 0x3d}, {"F4", 0x3e}, {"F5", 0x3f}, {"F6", 0x40}, {"F7", 0x41}, {"F8", 0x42},
    {"F9", 0x43}, {"F10", 0x44}, {"NUMPADENTER", 0x9c}, {"RCONTROL", 0x9d},
    {"UP", 0xc8}, {"LEFT", 0xcb}, {"RIGHT", 0xcd}, {"DOWN", 0xd0},
};

uint64_t sr2t_fnv1a(const void *p, uint32_t len, uint64_t h)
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

int sr2t_key_code(const char *name)
{
    size_t i;
    for (i = 0; i < sizeof KEYS / sizeof *KEYS; i++) {
        const char *a = KEYS[i].name, *b = name;
        while (*a && toupper((unsigned char)*b) == *a)
            a++, b++;
        if (!*a && !*b)
            return KEYS[i].dik;
    }
    if (name[0] == '0' && name[1] == 'x')
        return (int)strtoul(name, NULL, 16) & 0xff;
    return -1;
}

const char *sr2t_key_name(int dik)
{
    size_t i;
    for (i = 0; i < sizeof KEYS / sizeof *KEYS; i++)
        if (KEYS[i].dik == dik)
            return KEYS[i].name;
    return "?";
}

static int add_region(sr2t *t, const char *name, int kind, uint32_t addr, uint32_t off, uint32_t len)
{
    sr2t_region *r;
    if (t->nregions >= SR2T_MAX_REGIONS || len == 0)
        return -1;
    r = &t->regions[t->nregions++];
    snprintf(r->name, sizeof r->name, "%s", name);
    r->kind = kind;
    r->addr = addr;
    r->off = off;
    r->len = len;
    return 0;
}

/* "<addr>" -> kind 0, or "*<addr>+<off>" -> kind 1 (the pointer stored at addr, plus off) */
static int parse_spec(char *s, uint32_t *addr, uint32_t *off)
{
    if (s[0] == '*') {
        char *plus = strchr(s, '+');
        *off = plus ? (uint32_t)strtoul(plus + 1, NULL, 0) : 0;
        if (plus)
            *plus = 0;
        *addr = (uint32_t)strtoul(s + 1, NULL, 0);
        return 1;
    }
    *addr = (uint32_t)strtoul(s, NULL, 0);
    *off = 0;
    return 0;
}

static int parse_file(sr2t *t, const char *path, int depth, char *err, int errlen)
{
    FILE *f = fopen(path, "r");
    char line[512];
    int lineno = 0;

    if (!f) {
        snprintf(err, errlen, "cannot open %s", path);
        return -1;
    }
    while (fgets(line, sizeof line, f)) {
        char *tok[8], *p = line, *hash = strchr(line, '#');
        int n = 0;
        lineno++;
        if (hash)
            *hash = 0;
        while (n < 8 && (p = strtok(n ? NULL : p, " \t\r\n")))
            tok[n++] = p;
        if (!n)
            continue;
#define BAD(msg) do { snprintf(err, errlen, "%s:%d: %s", path, lineno, msg); fclose(f); return -1; } while (0)
        if (!strcmp(tok[0], "trace")) {
            /* trace <name> <addr> <len>   |   trace <name> *<addr>+<off> <len> */
            if (n != 4)
                BAD("trace <name> <addr>|*<addr>+<off> <len>");
            {
                uint32_t addr, off;
                int kind = parse_spec(tok[2], &addr, &off);
                if (strtoul(tok[3], NULL, 0) > SR2T_MAX_REGION)
                    BAD("region longer than SR2T_MAX_REGION (use dump for larger memory)");
                if (add_region(t, tok[1], kind, addr, off, (uint32_t)strtoul(tok[3], NULL, 0)))
                    BAD("too many regions");
            }
        } else if (!strcmp(tok[0], "mask")) {
            /* mask <addr> <len>  |  mask *<addr>+<off> <len> (v4) */
            sr2t_mask *m;
            if (n != 3)
                BAD("mask <addr>|*<addr>+<off> <len>");
            if (t->nmasks >= SR2T_MAX_MASKS)
                BAD("too many masks");
            m = &t->masks[t->nmasks++];
            m->kind = parse_spec(tok[1], &m->addr, &m->off);
            m->len = (uint32_t)strtoul(tok[2], NULL, 0);
        } else if (!strcmp(tok[0], "include")) {
            /* include <file>, relative to the including file's folder (v4) */
            char sub[512];
            const char *slash = strrchr(path, '/'), *bslash = strrchr(path, '\\');
            int dirlen;
            if (bslash > slash)         /* the hook gets a Windows path */
                slash = bslash;
            dirlen = slash ? (int)(slash - path) + 1 : 0;
            if (n != 2)
                BAD("include <file>");
            if (depth >= SR2T_MAX_INCLUDE)
                BAD("include nested too deep");
            if (tok[1][0] == '/' || tok[1][0] == '\\' || (tok[1][0] && tok[1][1] == ':'))
                snprintf(sub, sizeof sub, "%s", tok[1]);
            else
                snprintf(sub, sizeof sub, "%.*s%s", dirlen, path, tok[1]);
            if (parse_file(t, sub, depth + 1, err, errlen)) {
                fclose(f);
                return -1;
            }
        } else if (!strcmp(tok[0], "capture") && n == 2 && tok[1][0] == '@') {
            /* capture @<file>: one function address per line (# comments),
             * relative to this file; each a one-shot site (like cover) whose
             * first entry is captured (v8, level 2) */
            char sub[1024], entry[256];
            const char *slash = strrchr(path, '/'), *bslash = strrchr(path, '\\');
            int dirlen;
            FILE *lf;
            if (bslash && (!slash || bslash > slash))
                slash = bslash;
            dirlen = slash ? (int)(slash - path) + 1 : 0;
            if (tok[1][1] == '/' || tok[1][1] == '\\' || (tok[1][1] && tok[1][2] == ':'))
                snprintf(sub, sizeof sub, "%s", tok[1] + 1);          /* absolute */
            else
                snprintf(sub, sizeof sub, "%.*s%s", dirlen, path, tok[1] + 1);
            if (!(lf = fopen(sub, "r")))
                BAD("capture @<file>: cannot open the list");
            while (fgets(entry, sizeof entry, lf)) {
                char *comment = strchr(entry, '#'), mod[SR2T_NAME];
                unsigned a;
                if (comment)
                    *comment = 0;
                if (sscanf(entry, "%31s %x", mod, &a) == 2 && !(mod[0] == '0' && (mod[1] | 0x20) == 'x')) {
                    /* "<Module.dll> 0x<addr>": a DLL function, armed at its load */
                    if (t->ndllcaps >= SR2T_MAX_DLLCAP) {
                        fclose(lf);
                        BAD("capture @<file>: more than SR2T_MAX_DLLCAP DLL functions");
                    }
                    snprintf(t->dllcaps[t->ndllcaps].module, SR2T_NAME, "%s", mod);
                    t->dllcaps[t->ndllcaps++].pref = a;
                    continue;
                }
                if (!(a = (unsigned)strtoul(entry, NULL, 0)))
                    continue;
                if (t->ncovers >= SR2T_MAX_COVER) {
                    fclose(lf);
                    BAD("capture @<file>: more than SR2T_MAX_COVER functions");
                }
                t->covers[t->ncovers++] = a;
            }
            fclose(lf);
            t->cover_capture = 1;
        } else if (!strcmp(tok[0], "count") || !strcmp(tok[0], "logcalls") || !strcmp(tok[0], "capture")) {
            /* count <name> <addr>: calls of a guest function, in every trace line;
             * logcalls <name> <addr> <from> <to>: same, and each call between
             * steps from and to goes to events.txt with its return address;
             * capture <name> <addr> <N>: counted, the first N entries captured */
            sr2t_counter *c;
            int log = tok[0][0] == 'l', cap = tok[0][1] == 'a';
            if (n != (log ? 5 : cap ? 4 : 3))
                BAD("count <name> <addr>  |  logcalls <name> <addr> <from> <to>  |  capture <name> <addr> <N>");
            if (t->ncounters >= SR2T_MAX_COUNTERS)
                BAD("too many counters");
            c = &t->counters[t->ncounters++];
            snprintf(c->name, sizeof c->name, "%s", tok[1]);
            c->addr = (uint32_t)strtoul(tok[2], NULL, 0);
            c->n = 0;
            c->log_from = log ? (uint32_t)strtoul(tok[3], NULL, 0) : 1;
            c->log_to = log ? (uint32_t)strtoul(tok[4], NULL, 0) : 0;
            c->capture = cap ? (uint32_t)strtoul(tok[3], NULL, 0) : 0;
        } else if (!strcmp(tok[0], "fpsite") || !strcmp(tok[0], "fpsse")) {
            /* fpsite <name> <module> <addr> <mode> [<arg>] [st0|st1|st01]
             * fpsse  <name> <module> <addr> <xmm dst> <xmm src|reg+disp> <mode> [<arg>] */
            static const char *const MODES[] = {"log", "round53", "round24", "ulp53", "ulp24", "rel", "exact"};
            sr2t_fpsite *fs;
            int sse = !strcmp(tok[0], "fpsse"), m, a = sse ? 6 : 4;
            if (n < a + 1 || t->nfpsites >= SR2T_MAX_FPSITES)
                BAD("fpsite <name> <module> <addr> <mode> [<arg>] [st0|st1|st01]  |  "
                    "fpsse <name> <module> <addr> <xmm> <src> <mode>  (max 64)");
            fs = &t->fpsites[t->nfpsites];
            memset(fs, 0, sizeof *fs);
            snprintf(fs->name, sizeof fs->name, "%s", tok[1]);
            snprintf(fs->module, sizeof fs->module, "%s", tok[2]);
            fs->addr = (uint32_t)strtoul(tok[3], NULL, 0);
            for (m = 0; m < (int)(sizeof MODES / sizeof *MODES) && strcmp(tok[a], MODES[m]); m++)
                ;
            if (m == (int)(sizeof MODES / sizeof *MODES) ||
                (sse && m != SR2T_FP_LOG && m != SR2T_FP_EXACT && m != SR2T_FP_REL) ||
                (!sse && m == SR2T_FP_EXACT))
                BAD("fpsite modes: log round53 round24 ulp53 ulp24 rel; fpsse modes: log exact rel");
            fs->mode = m;
            fs->outs = SR2T_FP_ST0;
            if (sse) {
                if (strncmp(tok[4], "xmm", 3))
                    BAD("fpsse: destination must be xmm0..xmm7");
                fs->sse = 1;
                fs->sse_dst = atoi(tok[4] + 3);
                snprintf(fs->sse_src, sizeof fs->sse_src, "%s", tok[5]);
                if (n > 7)
                    fs->arg = strtod(tok[7], NULL);
            } else {
                int k;
                for (k = a + 1; k < n; k++)
                    if (!strcmp(tok[k], "st0"))
                        fs->outs = SR2T_FP_ST0;
                    else if (!strcmp(tok[k], "st1"))
                        fs->outs = SR2T_FP_ST1;
                    else if (!strcmp(tok[k], "st01"))
                        fs->outs = SR2T_FP_ST0 | SR2T_FP_ST1;
                    else
                        fs->arg = strtod(tok[k], NULL);
            }
            t->nfpsites++;
        } else if (!strcmp(tok[0], "cover")) {
            /* cover <addr>: a one-shot breakpoint; its first execution is an
             * event "cover <addr>" (v5: which candidate functions run) */
            if (n != 2)
                BAD("cover <addr>");
            if (t->ncovers >= SR2T_MAX_COVER)
                BAD("too many cover sites");
            t->covers[t->ncovers++] = (uint32_t)strtoul(tok[1], NULL, 0);
        } else if (!strcmp(tok[0], "substitute")) {
            /* substitute <addr>: the function at addr runs lifted (v6,
             * recomp-tests.md level 3); the hook installs it, run.py builds it */
            if (n != 2)
                BAD("substitute <addr> | substitute @<file>");
            if (tok[1][0] == '@') {         /* the list goes to sr2sub.dll (run.py), not here */
                t->subst_list = 1;
                continue;
            }
            if (t->nsubsts >= SR2T_MAX_SUBST)
                BAD("too many substitute lines");
            t->substs[t->nsubsts++] = (uint32_t)strtoul(tok[1], NULL, 0);
        } else if (!strcmp(tok[0], "fpu")) {
            t->fpu = 1;
        } else if (!strcmp(tok[0], "fpcw")) {
            if (n != 2)
                BAD("fpcw <control word>");
            t->force_cw = 1;
            t->cw_value = (uint32_t)strtoul(tok[1], NULL, 0) & 0xffff;
        } else if (!strcmp(tok[0], "every")) {
            if (n != 2 || !(t->every = (uint32_t)strtoul(tok[1], NULL, 0)))
                BAD("every <n>");
        } else if (!strcmp(tok[0], "clock")) {
            if (n != 2 || (strcmp(tok[1], "lockstep") && strcmp(tok[1], "real")))
                BAD("clock lockstep|real");
            t->lockstep = tok[1][0] == 'l';
        } else if (!strcmp(tok[0], "speed")) {
            if (n != 2 || !(t->speed = (uint32_t)strtoul(tok[1], NULL, 0)))
                BAD("speed <factor>");
        } else if (isdigit((unsigned char)tok[0][0])) {
            sr2t_cmd *c;
            if (t->ncmds >= SR2T_MAX_CMDS)
                BAD("too many commands");
            if (n < 2)
                BAD("<frame> <command> ...");
            c = &t->cmds[t->ncmds];
            memset(c, 0, sizeof *c);
            c->frame = (uint32_t)strtoul(tok[0], NULL, 0);
            if (!strcmp(tok[1], "down") || !strcmp(tok[1], "up") || !strcmp(tok[1], "tap")) {
                if (n < 3 || (c->key = sr2t_key_code(tok[2])) < 0)
                    BAD("unknown key (see KEYS in src/trace/sr2trace.c)");
                c->op = tok[1][0] == 'd' ? SR2T_DOWN : tok[1][0] == 'u' ? SR2T_UP : SR2T_TAP;
                c->arg = n > 3 ? (uint32_t)strtoul(tok[3], NULL, 0) : 4;
            } else if (!strcmp(tok[1], "shot") && n == 3) {
                c->op = SR2T_SHOT;
                snprintf(c->name, sizeof c->name, "%s", tok[2]);
            } else if (!strcmp(tok[1], "dump") && n == 5) {
                c->op = SR2T_DUMP;
                snprintf(c->name, sizeof c->name, "%s", tok[2]);
                if (tok[3][0] == '*') {
                    char *plus = strchr(tok[3], '+');
                    c->deref = 1;
                    c->off = plus ? (uint32_t)strtoul(plus + 1, NULL, 0) : 0;
                    if (plus)
                        *plus = 0;
                    c->addr = (uint32_t)strtoul(tok[3] + 1, NULL, 0);
                } else
                    c->addr = (uint32_t)strtoul(tok[3], NULL, 0);
                c->arg = (uint32_t)strtoul(tok[4], NULL, 0);
            } else if (!strcmp(tok[1], "mark") && n >= 3) {
                c->op = SR2T_MARK;
                snprintf(c->name, sizeof c->name, "%s", tok[2]);
            } else if ((!strcmp(tok[1], "alloc") || !strcmp(tok[1], "palloc") || !strcmp(tok[1], "valloc")) && n == 3) {
                c->op = SR2T_ALLOC;
                c->key = tok[1][0] == 'a' ? SR2T_ALLOC_GAME : tok[1][0] == 'p' ? SR2T_ALLOC_PROCESS : SR2T_ALLOC_VIRTUAL;
                c->arg = (uint32_t)strtoul(tok[2], NULL, 0);
            } else if (!strcmp(tok[1], "quit")) {
                c->op = SR2T_QUIT;
            } else
                BAD("unknown command");
            t->ncmds++;
        } else
            BAD("unknown directive");
#undef BAD
    }
    fclose(f);
    return 0;
}

int sr2t_load(sr2t *t, const char *path, char *err, int errlen)
{
    size_t i;

    t->ncmds = t->next = t->nregions = t->nmasks = t->ncounters = t->nfpsites = t->ncovers = t->nsubsts = t->subst_list = t->cover_capture = t->ndllcaps = 0;
    t->fpu = t->force_cw = 0;
    t->frame = 0;
    t->quit = 0;
    t->nalloc = 0;
    memset(t->keys, 0, sizeof t->keys);
    memset(t->release_at, 0, sizeof t->release_at);
    t->every = 1;
    t->speed = 1;
    t->lockstep = 1;
    if (parse_file(t, path, 0, err, errlen))
        return -1;
    /* stable sort by frame, so commands on one frame keep file order */
    for (i = 1; i < (size_t)t->ncmds; i++) {
        sr2t_cmd c = t->cmds[i];
        size_t j = i;
        while (j > 0 && t->cmds[j - 1].frame > c.frame) {
            t->cmds[j] = t->cmds[j - 1];
            j--;
        }
        t->cmds[j] = c;
    }
    for (i = 1; i < (size_t)t->ncovers; i++) {    /* sorted, for the caller's lookup */
        uint32_t a = t->covers[i];
        size_t j = i;
        while (j > 0 && t->covers[j - 1] > a) {
            t->covers[j] = t->covers[j - 1];
            j--;
        }
        t->covers[j] = a;
    }
    if (!t->nregions)
        for (i = 0; i < sizeof DEFAULT_REGIONS / sizeof *DEFAULT_REGIONS; i++)
            add_region(t, DEFAULT_REGIONS[i].name, DEFAULT_REGIONS[i].kind, DEFAULT_REGIONS[i].addr,
                       DEFAULT_REGIONS[i].off, DEFAULT_REGIONS[i].len);
    return 0;
}

int sr2t_open(sr2t *t, const char *outdir, const char *target, sr2t_read_fn read, void *user)
{
    char path[600];
    int i;
    snprintf(t->outdir, sizeof t->outdir, "%s", outdir);
    t->read = read;
    t->user = user;
    snprintf(path, sizeof path, "%s/trace.txt", outdir);
    t->trace = fopen(path, "w");
    snprintf(path, sizeof path, "%s/events.txt", outdir);
    t->events = fopen(path, "w");
    if (!t->trace || !t->events)
        return -1;
    fprintf(t->trace, "# sr2trace %d target=%s every=%u regions=", SR2T_VERSION, target, t->every);
    for (i = 0; i < t->nregions; i++) {
        const sr2t_region *r = &t->regions[i];
        if (r->kind)
            fprintf(t->trace, "%s%s:*0x%x+0x%x:0x%x", i ? "," : "", r->name, r->addr, r->off, r->len);
        else
            fprintf(t->trace, "%s%s:0x%x:0x%x", i ? "," : "", r->name, r->addr, r->len);
    }
    for (i = 0; i < t->ncounters; i++)
        fprintf(t->trace, "%s%s:count:0x%x", i || t->nregions ? "," : "", t->counters[i].name, t->counters[i].addr);
    for (i = 0; i < t->nfpsites; i++)
        fprintf(t->trace, "%s%s:fp:%s:0x%x", i || t->nregions || t->ncounters ? "," : "", t->fpsites[i].name,
                t->fpsites[i].module, t->fpsites[i].addr);
    if (t->fpu)
        fprintf(t->trace, "%sfpcw,mxcsr", t->nregions || t->ncounters || t->nfpsites ? "," : "");
    if (t->nmasks) {
        uint64_t h = 0;
        for (i = 0; i < t->nmasks; i++) {
            uint32_t m[4] = {(uint32_t)t->masks[i].kind, t->masks[i].addr, t->masks[i].off, t->masks[i].len};
            h = sr2t_fnv1a(m, sizeof m, h);
        }
        fprintf(t->trace, " masks=%d:%016llx", t->nmasks, (unsigned long long)h);
    }
    fputc('\n', t->trace);
    return 0;
}

void sr2t_event(sr2t *t, const char *fmt, ...)
{
    va_list ap;
    if (!t->events)
        return;
    fprintf(t->events, "%u ", t->frame);
    va_start(ap, fmt);
    vfprintf(t->events, fmt, ap);
    va_end(ap);
    fputc('\n', t->events);
    fflush(t->events);
}

/* Zeroes the masked bytes of a region's copy (buf holds len bytes of it) */
static void apply_masks(const sr2t *t, const sr2t_region *r, uint8_t *buf, uint32_t len)
{
    int i;
    for (i = 0; i < t->nmasks; i++) {
        const sr2t_mask *m = &t->masks[i];
        uint32_t start = r->kind ? r->off : r->addr, mstart = m->kind ? m->off : m->addr;
        uint32_t lo, hi;
        if (m->kind != r->kind || (m->kind && m->addr != r->addr))
            continue;
        lo = mstart > start ? mstart - start : 0;
        if (mstart + m->len <= start || mstart >= start + len)
            continue;
        hi = mstart + m->len - start;
        if (hi > len)
            hi = len;
        memset(buf + lo, 0, hi - lo);
    }
}

static void write_region(sr2t *t, const sr2t_region *r)
{
    uint8_t buf[SR2T_MAX_REGION];
    uint32_t addr = r->addr, len = r->len;     /* <= SR2T_MAX_REGION (parse_file) */
    if (r->kind == 1) {
        uint32_t ptr;
        if (t->read(r->addr, &ptr, 4, t->user) || !ptr) {
            fprintf(t->trace, " %s=-", r->name);
            return;
        }
        addr = ptr + r->off;
    }
    if (t->read(addr, buf, len, t->user)) {
        fprintf(t->trace, " %s=?", r->name);
        return;
    }
    apply_masks(t, r, buf, len);
    if (len <= 4) {
        uint32_t v = 0;
        memcpy(&v, buf, len);
        fprintf(t->trace, " %s=%08x", r->name, v);
    } else
        fprintf(t->trace, " %s=%016llx", r->name, (unsigned long long)sr2t_fnv1a(buf, len, 0));
}

static void dump(sr2t *t, const sr2t_cmd *c)
{
    char path[700];
    uint8_t *buf = (uint8_t *)malloc(c->arg ? c->arg : 1);
    uint32_t addr = c->addr;
    FILE *f;
    if (!buf)
        return;
    if (c->deref) {
        uint32_t ptr = 0;
        if (t->read(c->addr, &ptr, 4, t->user) || !ptr) {
            sr2t_event(t, "dump %s *0x%x null", c->name, c->addr);
            free(buf);
            return;
        }
        addr = ptr + c->off;
    }
    snprintf(path, sizeof path, "%s/dump_%s_%u.bin", t->outdir, c->name, t->frame);
    if (t->read(addr, buf, c->arg, t->user) == 0 && (f = fopen(path, "wb"))) {
        fwrite(buf, 1, c->arg, f);
        fclose(f);
        sr2t_event(t, "dump %s 0x%x 0x%x", c->name, addr, c->arg);
    } else
        sr2t_event(t, "dump %s 0x%x 0x%x FAILED", c->name, addr, c->arg);
    free(buf);
}

int sr2t_step(sr2t *t, char *shot_name, int shot_len)
{
    int act = 0, k;
    t->nalloc = 0;
    for (k = 0; k < 256; k++)
        if (t->release_at[k] && t->release_at[k] == t->frame) {
            t->keys[k] = 0;
            t->release_at[k] = 0;
            act |= SR2T_ACT_KEYS;
            sr2t_event(t, "key %s up", sr2t_key_name(k));
        }
    while (t->next < t->ncmds && t->cmds[t->next].frame <= t->frame) {
        const sr2t_cmd *c = &t->cmds[t->next++];
        switch (c->op) {
        case SR2T_DOWN:
        case SR2T_TAP:
            t->keys[c->key] = 0x80;
            t->release_at[c->key] = c->op == SR2T_TAP ? t->frame + (c->arg ? c->arg : 1) : 0;
            act |= SR2T_ACT_KEYS;
            sr2t_event(t, "key %s down", sr2t_key_name(c->key));
            break;
        case SR2T_UP:
            t->keys[c->key] = 0;
            t->release_at[c->key] = 0;
            act |= SR2T_ACT_KEYS;
            sr2t_event(t, "key %s up", sr2t_key_name(c->key));
            break;
        case SR2T_SHOT:
            if (shot_name && !(act & SR2T_ACT_SHOT)) {
                snprintf(shot_name, shot_len, "%s", c->name);
                act |= SR2T_ACT_SHOT;
            }
            break;
        case SR2T_DUMP:
            dump(t, c);
            break;
        case SR2T_MARK:
            sr2t_event(t, "mark %s", c->name);
            break;
        case SR2T_ALLOC:
            if (t->nalloc < (int)(sizeof t->alloc / sizeof *t->alloc)) {
                t->alloc_kind[t->nalloc] = c->key;
                t->alloc[t->nalloc++] = c->arg;
                act |= SR2T_ACT_ALLOC;
            }
            break;
        case SR2T_QUIT:
            act |= SR2T_ACT_QUIT;
            break;
        }
    }
    if (t->trace && t->frame % t->every == 0) {
        int i;
        fprintf(t->trace, "%u", t->frame);
        for (i = 0; i < t->nregions; i++)
            write_region(t, &t->regions[i]);
        for (i = 0; i < t->ncounters; i++)
            fprintf(t->trace, " %s=%u", t->counters[i].name, t->counters[i].n);
        for (i = 0; i < t->nfpsites; i++)
            fprintf(t->trace, " %s=%u", t->fpsites[i].name, t->fpsites[i].n);
        if (t->fpu)
            fprintf(t->trace, " fpcw=%04x mxcsr=%04x", t->fpcw, t->mxcsr);
        fputc('\n', t->trace);
        fflush(t->trace);       /* a crash keeps every finished step; run.py watches the file grow */
    }
    if (act & SR2T_ACT_QUIT) {
        sr2t_event(t, "quit");
        t->quit = 1;
    }
    t->frame++;
    return act;
}

void sr2t_close(sr2t *t)
{
    if (t->trace)
        fclose(t->trace);
    if (t->events)
        fclose(t->events);
    t->trace = t->events = NULL;
}
