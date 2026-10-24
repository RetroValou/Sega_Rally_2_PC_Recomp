/* sr2hook_fp.c — the floating-point study of the test hook (docs/game/x87.md):
 * the x87 control word and MXCSR at every step, other threads sampled, a
 * forced control word, and FP sites (one instruction of the exe or a DLL)
 * whose inputs, outputs, phase and callers go to <out>/fp_<name>.bin and whose
 * result a mode can replace. The hook's own FP work runs between
 * fxsave/fxrstor, so the game's FPU state changes only where a mode asks.
 * Record format: docs/testing/trace-format.md. */
#include "sr2hook.h"

#include <tlhelp32.h>
#include <stdlib.h>
#include <string.h>

#define CTX_FP 0x00010008u      /* CONTEXT_i386 | CONTEXT_FLOATING_POINT */
#define CTX_FX 0x00010020u      /* CONTEXT_i386 | CONTEXT_EXTENDED_REGISTERS */
static int ctx_noted;
static uint8_t fxbuf[32][512] __attribute__((aligned(16)));

/* x87 register i (ST order) of a context: the FXSAVE image when present */
static uint8_t *ctx_st(CONTEXT *c, int i)
{
    if ((c->ContextFlags & CTX_FX) == CTX_FX)
        return c->ExtendedRegisters + 32 + 16 * i;
    return c->FloatSave.RegisterArea + 10 * i;
}

static void ctx_set_st(CONTEXT *c, int i, const uint8_t *v)
{
    memcpy(c->FloatSave.RegisterArea + 10 * i, v, 10);
    if ((c->ContextFlags & CTX_FX) == CTX_FX)
        memcpy(c->ExtendedRegisters + 32 + 16 * i, v, 10);
}

static uint16_t ctx_cw(CONTEXT *c)
{
    if ((c->ContextFlags & CTX_FX) == CTX_FX)
        return *(uint16_t *)c->ExtendedRegisters;
    return (uint16_t)c->FloatSave.ControlWord;
}

static uint32_t ctx_mxcsr(CONTEXT *c)
{
    return (c->ContextFlags & CTX_FX) == CTX_FX ? *(uint32_t *)(c->ExtendedRegisters + 24) : 0;
}

static uint8_t *ctx_xmm(CONTEXT *c, int i)
{
    return c->ExtendedRegisters + 160 + 16 * i;
}

static void note_ctx(CONTEXT *c)
{
    if (ctx_noted++)
        return;
    sr2t_event(&T, "fpu context flags %08lx: fp=%d fx=%d, cw fsave %04lx fxsave %04x", c->ContextFlags,
               (c->ContextFlags & CTX_FP) == CTX_FP, (c->ContextFlags & CTX_FX) == CTX_FX,
               c->FloatSave.ControlWord & 0xffff, *(uint16_t *)c->ExtendedRegisters);
}

/* The hook's own FP work: the live x87/SSE state is saved, set to the
 * defaults (64-bit precision, round to nearest, all masked), and restored.
 * slot selects a per-thread buffer. The values an FP mode writes go both
 * into the context and into the saved image, so they apply whether or not
 * the system restores the FPU from the context. */
static void fp_enter(int slot)
{
    static const uint32_t mx = 0x1f80;
    __asm__ volatile("fxsave %0\n\tfninit\n\tldmxcsr %1" : "=m"(fxbuf[slot]) : "m"(mx));
}

static void fp_leave(int slot)
{
    __asm__ volatile("fxrstor %0" : : "m"(fxbuf[slot]));
}

static long double ld_get(const uint8_t *v)
{
    long double x = 0;
    memcpy(&x, v, 10);
    return x;
}

static void ld_put(uint8_t *v, long double x)
{
    memcpy(v, &x, 10);
}

/* 2^e as a long double, built from its bits (no libm in the handler) */
static long double pow2(int e)
{
    uint8_t b[10] = {0, 0, 0, 0, 0, 0, 0, 0x80, 0, 0};
    int be = e + 16383;
    if (be <= 0)
        return 0;
    b[8] = (uint8_t)be;
    b[9] = (uint8_t)(be >> 8);
    return ld_get(b);
}

static int exp_of(const uint8_t *v)
{
    return ((v[9] & 0x7f) << 8 | v[8]) - 16383;
}

static long double fp_apply(const sr2t_fpsite *f, const uint8_t *v)
{
    long double x = ld_get(v);
    int e = exp_of(v), sign = v[9] & 0x80 ? -1 : 1;
    switch (f->mode) {
    case SR2T_FP_ROUND53: return (long double)(double)x;
    case SR2T_FP_ROUND24: return (long double)(float)x;
    case SR2T_FP_ULP53: return x == 0 ? x : x + sign * (long double)f->arg * pow2(e - 52);
    case SR2T_FP_ULP24: return x == 0 ? x : x + sign * (long double)f->arg * pow2(e - 23);
    case SR2T_FP_REL: return x * (1.0L + (long double)f->arg);
    }
    return x;
}

#pragma pack(push, 1)
typedef struct {
    uint32_t step;
    uint16_t cw;
    uint8_t kind;               /* 0 x87, 1 SSE */
    uint8_t modified;
    uint32_t mxcsr;
    uint8_t in[2][10];          /* x87 ST0 ST1 before; SSE: source (16 bytes) */
    uint8_t out[2][10];         /* x87 ST0 ST1 after the instruction; SSE: destination (16 bytes) */
    uint8_t wr[10];             /* the value written by the mode (x87 first changed output) */
    uint8_t phase;              /* 1: inside a simulation step, 0: outside (drawing, menus), 2: another thread */
    uint8_t ncallers;
    uint32_t callers[3];        /* return addresses found on the stack, at their module's preferred base */
    uint8_t caller_mod[3];      /* module ids, see the "fpmod" events */
    uint8_t pad;
} fp_record;                    /* 80 bytes, docs/testing/trace-format.md */
#pragma pack(pop)
#define FP_RECORD_ALL 262144u   /* every execution up to this many, then one in 64 */

static uint32_t reg_of(CONTEXT *c, const char *name)
{
    static const char *const N[] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
    DWORD v[8] = {c->Eax, c->Ecx, c->Edx, c->Ebx, c->Esp, c->Ebp, c->Esi, c->Edi};
    int i;
    for (i = 0; i < 8; i++)
        if (!strncmp(name, N[i], 3))
            return v[i];
    return 0;
}

/* SSE estimate site: opcode (after an optional F3 prefix) 0F 53 = rcp, 0F 52 = rsqrt */
static void sse_kind(const site *s, int *scalar, int *rsqrt)
{
    const uint8_t *p = (const uint8_t *)s->at;
    uint8_t b0 = s->byte;
    int i = 0;
    *scalar = b0 == 0xf3;
    if (*scalar)
        i = 1;
    *rsqrt = (i ? p[i + 1] : p[1]) == 0x52;
}

/* Modules seen on the stack: base, size, preferred base, executable ranges. */
typedef struct { uintptr_t base, end, pref, x0[2], x1[2]; } modinfo;
static modinfo mods[64];
static int nmods;
static volatile LONG mods_lock;

static int mod_of(uintptr_t v)
{
    MEMORY_BASIC_INFORMATION mi;
    int i, id = -1;
    while (InterlockedCompareExchange(&mods_lock, 1, 0))
        ;
    for (i = 0; i < nmods && id < 0; i++)
        if (v >= mods[i].base && v < mods[i].end)
            id = i;
    /* only mapped images; no loader or stdio call here (exception handler) */
    if (id < 0 && nmods < 64 && VirtualQuery((void *)v, &mi, sizeof mi) && mi.State == MEM_COMMIT &&
        mi.Type == MEM_IMAGE && mi.AllocationBase && *(uint16_t *)mi.AllocationBase == 0x5a4d) {
        uint8_t *b = (uint8_t *)mi.AllocationBase;
        IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
        IMAGE_SECTION_HEADER *sh = IMAGE_FIRST_SECTION(nt);
        modinfo *m = &mods[nmods];
        int k, x = 0;
        memset(m, 0, sizeof *m);
        m->base = (uintptr_t)b;
        m->end = m->base + nt->OptionalHeader.SizeOfImage;
        m->pref = nt->OptionalHeader.ImageBase;
        for (k = 0; k < nt->FileHeader.NumberOfSections && x < 2; k++)
            if (sh[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) {
                (x ? m->x1 : m->x0)[0] = m->base + sh[k].VirtualAddress;
                (x ? m->x1 : m->x0)[1] = m->base + sh[k].VirtualAddress + sh[k].Misc.VirtualSize;
                x++;
            }
        id = nmods++;
    }
    InterlockedExchange(&mods_lock, 0);
    return id;
}

/* v is a return address: inside an executable section, right after a call
 * (E8 rel32, or FF /2 with 0 to 5 bytes of SIB/displacement). */
static int is_return(uintptr_t v, int *mod)
{
    const uint8_t *p = (const uint8_t *)v;
    const modinfo *m;
    int id = mod_of(v), k;
    if (id < 0)
        return 0;
    m = &mods[id];
    if (!((v >= m->x0[0] + 7 && v <= m->x0[1]) || (v >= m->x1[0] + 7 && v <= m->x1[1])))
        return 0;
    *mod = id;
    if (p[-5] == 0xe8)
        return 1;
    for (k = 2; k <= 7; k++)
        if (p[-k] == 0xff && (p[-k + 1] & 0x38) == 0x10)
            return 1;
    return 0;
}

static void scan_callers(CONTEXT *c, fp_record *r)
{
    uint32_t stack[96];
    int i;
    if (read_mem(c->Esp, stack, sizeof stack, NULL))
        return;
    for (i = 0; i < 96 && r->ncallers < 3; i++) {
        int mod;
        if (is_return(stack[i], &mod)) {
            r->callers[r->ncallers] = (uint32_t)(stack[i] - mods[mod].base + mods[mod].pref);
            r->caller_mod[r->ncallers++] = (uint8_t)mod;
        }
    }
}

void fp_before(CONTEXT *c, site *s, pending *pd)
{
    sr2t_fpsite *f = s->fp;
    pd->cw = ctx_cw(c);
    pd->mxcsr = ctx_mxcsr(c);
    if (!f->sse) {
        memcpy(pd->st[0], ctx_st(c, 0), 10);
        memcpy(pd->st[1], ctx_st(c, 1), 10);
    } else if (!strncmp(f->sse_src, "xmm", 3)) {
        memcpy(pd->xin, ctx_xmm(c, atoi(f->sse_src + 3) & 7), 16);
    } else {
        const char *plus = strchr(f->sse_src, '+');
        uint32_t a = reg_of(c, f->sse_src) + (plus ? (uint32_t)strtoul(plus + 1, NULL, 0) : 0);
        if (read_mem(a, pd->xin, 16, NULL) && read_mem(a, pd->xin, 4, NULL))
            memset(pd->xin, 0, 16);
    }
}

void fp_after(CONTEXT *c, pending *pd, int slot)
{
    site *s = pd->s;
    sr2t_fpsite *f = s->fp;
    fp_record r;
    memset(&r, 0, sizeof r);
    r.step = T.frame;
    r.cw = pd->cw;
    r.mxcsr = pd->mxcsr;
    r.kind = (uint8_t)f->sse;
    r.phase = GetCurrentThreadId() != main_tid ? 2 : in_step ? 1 : 0;
    scan_callers(c, &r);
    f->n++;
    if (!f->sse) {
        memcpy(r.in, pd->st, 20);
        memcpy(r.out[0], ctx_st(c, 0), 10);
        memcpy(r.out[1], ctx_st(c, 1), 10);
        if (f->mode != SR2T_FP_LOG) {
            int i;
            fp_enter(slot);
            for (i = 0; i < 2; i++) {
                uint8_t v[10];
                if (!(f->outs & (1 << i)))
                    continue;
                ld_put(v, fp_apply(f, r.out[i]));
                ctx_set_st(c, i, v);
                /* the live image too: x87 registers sit at +32 in FXSAVE */
                memcpy(fxbuf[slot] + 32 + 16 * i, v, 10);
                if (!r.modified)
                    memcpy(r.wr, v, 10);
                r.modified = 1;
            }
            fp_leave(slot);
        }
    } else {
        uint8_t *dst = ctx_xmm(c, f->sse_dst & 7);
        memcpy(r.in, pd->xin, 16);
        memcpy(r.out, dst, 16);
        if (f->mode == SR2T_FP_EXACT || f->mode == SR2T_FP_REL) {
            int scalar, rsqrt, lanes, i;
            float in[4], out[4];
            sse_kind(s, &scalar, &rsqrt);
            lanes = scalar ? 1 : 4;
            memcpy(in, pd->xin, 16);
            memcpy(out, dst, 16);
            fp_enter(slot);
            for (i = 0; i < lanes; i++) {
                /* SSE arithmetic (-mfpmath=sse): correctly rounded float */
                volatile float x = in[i], one = 1.0f, q;
                if (f->mode == SR2T_FP_REL) {
                    out[i] = (float)(out[i] * (1.0 + f->arg));
                    continue;
                }
                if (rsqrt) {
                    float sq;
                    __asm__ volatile("sqrtss %1, %0" : "=x"(sq) : "x"((float)x));
                    q = one / sq;
                } else
                    q = one / x;
                out[i] = q;
            }
            /* the live image before it is restored (as for x87 above), and
             * the context: the value applies whichever the system uses */
            memcpy(fxbuf[slot] + 160 + 16 * (f->sse_dst & 7), out, 16);
            fp_leave(slot);
            memcpy(dst, out, 16);
            memcpy(r.wr, out, 10);
            r.modified = 1;
        }
    }
    if (!s->rec) {
        char path[MAX_PATH + 40];
        snprintf(path, sizeof path, "%s\\fp_%s.bin", outdir, f->name);
        s->rec = fopen(path, "wb");
    }
    if (s->rec && (f->n <= FP_RECORD_ALL || f->n % 64 == 0)) {
        fwrite(&r, sizeof r, 1, s->rec);
        s->recorded++;
    }
}

/* Other threads' FPU state: suspended one at a time, read, resumed. */
static void sample_threads(void)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    if (snap == INVALID_HANDLE_VALUE)
        return;
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            HANDLE h;
            CONTEXT c;
            int ok = 0;
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == me)
                continue;
            if (!(h = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID)))
                continue;
            memset(&c, 0, sizeof c);
            c.ContextFlags = CTX_FP | CTX_FX;
            if (SuspendThread(h) != (DWORD)-1) {
                ok = GetThreadContext(h, &c);
                ResumeThread(h);
            }
            CloseHandle(h);
            if (ok)
                sr2t_event(&T, "fpu thread %lu cw=%04x mxcsr=%04lx", te.th32ThreadID, ctx_cw(&c),
                           (unsigned long)ctx_mxcsr(&c));
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
}

/* FP sites follow their module: armed once it is loaded (checked every step),
 * disarmed before the exe frees it (my_freelib). */
void fp_arm_sites(void)
{
    int i;
    for (i = nfixed; i < nsites; i++) {
        site *s = &sites[i];
        const sr2t_fpsite *f = s->fp;
        HMODULE h;
        IMAGE_NT_HEADERS *nt;
        MEMORY_BASIC_INFORMATION mi;
        if (s->armed)
            continue;
        h = !lstrcmpiA(f->module, "exe") ? GetModuleHandleA(NULL) : GetModuleHandleA(f->module);
        if (!h)
            continue;
        nt = (IMAGE_NT_HEADERS *)((uint8_t *)h + ((IMAGE_DOS_HEADER *)h)->e_lfanew);
        s->at = (volatile uint8_t *)((uint8_t *)h + (f->addr - nt->OptionalHeader.ImageBase));
        if (!VirtualQuery((void *)s->at, &mi, sizeof mi) || mi.State != MEM_COMMIT ||
            !(mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
            sr2t_event(&T, "fpsite %s: 0x%08x not executable in %s", f->name, f->addr, f->module);
            s->armed = -1;
            continue;
        }
        s->mod = h;
        s->byte = *s->at;
        s->armed = 1;
        poke(s->at, 0xcc);
        sr2t_event(&T, "fpsite %s armed at %p (%s 0x%08x)", f->name, (void *)s->at, f->module, f->addr);
    }
}

void fp_disarm_module(HMODULE h)
{
    int i;
    for (i = nfixed; i < nsites; i++)
        if (sites[i].armed == 1 && sites[i].mod == h) {
            poke(sites[i].at, sites[i].byte);
            sites[i].armed = 0;
            sr2t_event(&T, "fpsite %s disarmed (module freed)", sites[i].fp->name);
        }
}

static uint32_t last_cw = 0xffffffffu;

void fp_on_step(CONTEXT *c)
{
    note_ctx(c);
    T.fpcw = ctx_cw(c);
    T.mxcsr = ctx_mxcsr(c);
    if (T.fpu && T.fpcw != last_cw) {
        sr2t_event(&T, "fpcw %04x (precision %s, rounding %s) mxcsr %04lx", T.fpcw,
                   (const char *[]){"24", "?", "53", "64"}[(T.fpcw >> 8) & 3],
                   (const char *[]){"nearest", "down", "up", "zero"}[(T.fpcw >> 10) & 3], (unsigned long)T.mxcsr);
        last_cw = T.fpcw;
    }
    if (T.fpu && T.frame % 1000 == 0)
        sample_threads();
}

void fp_force_cw(CONTEXT *c)
{
    uint16_t cw = (uint16_t)T.cw_value;
    c->FloatSave.ControlWord = (c->FloatSave.ControlWord & 0xffff0000u) | cw;
    if ((c->ContextFlags & CTX_FX) == CTX_FX)
        *(uint16_t *)c->ExtendedRegisters = cw;
    __asm__ volatile("fldcw %0" : : "m"(cw));    /* live, in case the context is not restored */
}

void fp_report(void)
{
    int i;
    for (i = 0; i < nmods; i++) {
        char name[MAX_PATH] = "?";
        GetModuleFileNameA((HMODULE)mods[i].base, name, sizeof name);
        sr2t_event(&T, "fpmod %d %s base %p", i, strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name,
                   (void *)mods[i].base);
    }
    for (i = nfixed; i < nsites; i++) {
        sr2t_event(&T, "fpsite %s executions %u recorded %u%s", sites[i].fp->name, sites[i].fp->n,
                   sites[i].recorded, sites[i].armed == 1 ? "" : sites[i].armed ? " (not executable)" : " (not armed at the end)");
        if (sites[i].rec)
            fclose(sites[i].rec);
    }
}
