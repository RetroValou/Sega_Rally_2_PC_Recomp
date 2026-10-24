/* sr2hook — proxy dinput.dll for the ORIGINAL game under Wine (study and
 * test only, never part of the recompiled build).
 *
 * Placed in games/Raw_Comparison/MUSASHI\ (COM loads MGInput with its own
 * folder as search path) and enabled with WINEDLLOVERRIDES="dinput=n,b".
 * Without SR2H_OUT in the environment it is a plain pass-through.
 *
 * What it does, all at run time and in memory only (no file of the game is
 * modified):
 *   - counts simulation steps: an int3 on the step function (0x470fd0) and a
 *     vectored handler; the displaced byte is read from memory, put back for
 *     one single-stepped instruction, then re-armed;
 *   - drives src/trace/sr2trace.c at every step: scenario commands keyed on
 *     the step number, state trace, memory dumps;
 *   - injects keys: OR-ed into the keyboard buffer of
 *     IDirectInputDevice::GetDeviceState (what MGInput reads), and posted as
 *     WM_KEYDOWN/WM_KEYUP (what the exe's own text and lobby screens read);
 *   - screenshots: writes <out>/shot.req and waits until the runner deletes
 *     it, so the picture is taken with the game stopped on a known step;
 *   - the exe's clock (QueryPerformanceCounter, timeGetTime through its IAT):
 *       clock lockstep (default): a virtual clock that advances by exactly one
 *         frame budget per drawn frame (0x4280a0) and one tick per read, so the
 *         frame gate never catches up: one step per drawn frame, as on an ideal
 *         60 Hz machine, as fast as the host draws and independent of its load.
 *         Needed because the original's state depends on pacing: the particle
 *         update (0x424e90) draws from the shared RNG per drawn frame;
 *       clock real + speed N: wall clock, N times faster (catch-up steps);
 *   - logs screen DLL loads (LoadLibraryA/FreeLibrary of the exe);
 *   - floating-point study (scenario "fpu", "fpcw", "fpsite", "fpsse"): the
 *     x87 control word and MXCSR of the main thread at every step (other
 *     threads sampled every 1000 steps), a forced control word, and int3
 *     sites on single FP instructions of the exe or a DLL (armed when the
 *     module is loaded, disarmed before it is freed) whose inputs and
 *     outputs go to <out>/fp_<name>.bin and whose result can be replaced
 *     (rounded to double or float, perturbed by ulps or a relative error,
 *     or an SSE estimate replaced by the exact value). The hook's own FP
 *     work runs between fxsave/fxrstor, so the game's FPU state is only
 *     changed where a mode asks for it.
 *
 * Environment: SR2H_OUT (Windows path of the output folder), SR2H_SCENARIO
 * (Windows path), SR2H_WMKEYS=0 to stop posting window messages.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../../src/trace/sr2trace.h"

/* eu-p3 exe (MD5 51b3da97c3c73611d3516b65bb684cb5); see analysis/exe/. */
#define EXE_TIMESTAMP 0x380e75fbu
#define STEP_ADDR 0x470fd0u     /* scene-tree update = one simulation step */
/* Only the calls made by the frame gate 0x4287f0 are steps (1 + up to 4
 * catch-up per drawn frame). The race manager also calls 0x470fd0 on its own
 * subtrees (0x417da2, 0x417dd5): nested calls, counted apart as "substep". */
#define GATE_LO 0x4287f0u
#define GATE_HI 0x428912u
#define HWND_ADDR 0x5088acu     /* the game window */
#define FRAME_ADDR 0x4280a0u    /* one drawn frame: input, gate (steps, Present, spin), draw */
#define BUDGET_MUL 0x4b2354u    /* the gate's budget multiplier n (1 or 2) */

static sr2t T;
static int active, wmkeys = 1;
static HMODULE real_dinput;
/* int3 sites: [0] is the step (the scenario clock), [1] the frame start
 * (lockstep clock), the others are the scenario's call counters. */
typedef struct {
    volatile uint8_t *at;
    uint8_t byte;
    sr2t_counter *counter;
    sr2t_fpsite *fp;            /* floating-point site (armed with its module) */
    int stepend;                /* return address of a gate call of the step: the step is over */
    HMODULE mod;
    int armed;
    FILE *rec;
    uint32_t recorded;
} site;
static site sites[2 + SR2T_MAX_COUNTERS + 4 + SR2T_MAX_FPSITES];
/* the gate's four calls of the step (0x428805, 0x428820, 0x428888, 0x4288ca: 5-byte
 * calls, verify_facts); their return addresses end a step (FP phase tagging) */
static const uint32_t STEP_RETURNS[4] = {0x42880a, 0x428825, 0x42888d, 0x4288cf};
static volatile int in_step;
static DWORD main_tid;
static int nsites, nfixed;      /* sites [0, nfixed) are armed once, at install */

/* A breakpoint puts the displaced byte back for one single-stepped
 * instruction; the re-arm is kept per thread, with what an FP site needs
 * from before the instruction. */
typedef struct {
    DWORD tid;
    site *s;
    uint8_t st[2][10];          /* x87 ST0, ST1 before */
    uint8_t xin[16];            /* SSE source before */
    uint16_t cw;
    uint32_t mxcsr;
} pending;
static pending pend[32];
static volatile LONG pend_lock;
static uint32_t n_substeps, n_frames;
static LONGLONG vclock, qpf;            /* lockstep: virtual QPC value, its frequency */
static void on_frame(void);
static uint8_t prev_keys[256];
static char outdir[MAX_PATH];
static unsigned speed = 1;
static unsigned long n_getstate, n_getdata;

/* ------------------------------------------------------------ memory */
static int read_mem(uint32_t addr, void *dst, uint32_t len, void *user)
{
    uintptr_t p = addr, end = (uintptr_t)addr + len;
    (void)user;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery((void *)p, &mi, sizeof mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            return -1;
        p = (uintptr_t)mi.BaseAddress + mi.RegionSize;
    }
    memcpy(dst, (void *)(uintptr_t)addr, len);
    return 0;
}

static void poke(volatile uint8_t *at, uint8_t v)
{
    DWORD old;
    VirtualProtect((void *)at, 1, PAGE_EXECUTE_READWRITE, &old);
    *at = v;
    VirtualProtect((void *)at, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, 1);
}

/* ------------------------------------------------------------ keys */
static UINT dik_to_vk(int dik, int *ext)
{
    *ext = (dik & 0x80) != 0;
    switch (dik) {
    case 0xc8: return VK_UP;
    case 0xd0: return VK_DOWN;
    case 0xcb: return VK_LEFT;
    case 0xcd: return VK_RIGHT;
    case 0x9c: return VK_RETURN;
    case 0x9d: return VK_RCONTROL;
    }
    return MapVirtualKeyA(dik & 0x7f, 1 /* MAPVK_VSC_TO_VK */);
}

static void post_keys(void)
{
    HWND hwnd = *(HWND *)(uintptr_t)HWND_ADDR;
    int k;
    for (k = 0; k < 256; k++) {
        int ext;
        UINT vk;
        LPARAM lp;
        if (T.keys[k] == prev_keys[k])
            continue;
        prev_keys[k] = T.keys[k];
        if (!wmkeys || !hwnd || !(vk = dik_to_vk(k, &ext)))
            continue;
        lp = 1 | ((LPARAM)(k & 0x7f) << 16) | ((LPARAM)ext << 24);
        if (T.keys[k])
            PostMessageA(hwnd, WM_KEYDOWN, vk, lp);
        else
            PostMessageA(hwnd, WM_KEYUP, vk, lp | (1u << 30) | (1u << 31));
    }
}

/* ------------------------------------------------------------ per step */
static void take_shot(const char *name)
{
    char req[MAX_PATH + 16];
    FILE *f;
    int i;
    snprintf(req, sizeof req, "%s\\shot.req", outdir);
    if (!(f = fopen(req, "w")))
        return;
    fprintf(f, "%s %u\n", name, T.frame - 1);
    fclose(f);
    for (i = 0; i < 3000 && GetFileAttributesA(req) != INVALID_FILE_ATTRIBUTES; i++)
        Sleep(5);
    sr2t_event(&T, "shot %s%s", name, i == 3000 ? " TIMEOUT" : "");
}

/* ------------------------------------------------------------ floating point */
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

static void fp_before(CONTEXT *c, site *s, pending *pd)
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

static void fp_after(CONTEXT *c, pending *pd, int slot)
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
        if (f->mode == SR2T_FP_EXACT) {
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
                if (rsqrt) {
                    float sq;
                    __asm__ volatile("sqrtss %1, %0" : "=x"(sq) : "x"((float)x));
                    q = one / sq;
                } else
                    q = one / x;
                out[i] = q;
            }
            fp_leave(slot);
            memcpy(dst, out, 16);
            memcpy(fxbuf[slot] + 160 + 16 * (f->sse_dst & 7), out, 16);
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
static void arm_fpsites(void)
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

static void disarm_module(HMODULE h)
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

static void on_step_fpu(CONTEXT *c)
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

static void force_cw(CONTEXT *c)
{
    uint16_t cw = (uint16_t)T.cw_value;
    c->FloatSave.ControlWord = (c->FloatSave.ControlWord & 0xffff0000u) | cw;
    if ((c->ContextFlags & CTX_FX) == CTX_FX)
        *(uint16_t *)c->ExtendedRegisters = cw;
    __asm__ volatile("fldcw %0" : : "m"(cw));    /* live, in case the context is not restored */
}

static void on_step(void)
{
    char shot[SR2T_NAME];
    int act = sr2t_step(&T, shot, sizeof shot);
    if (act & SR2T_ACT_KEYS)
        post_keys();
    if (act & SR2T_ACT_SHOT)
        take_shot(shot);
    if (act & SR2T_ACT_QUIT) {
        int i;
        sr2t_event(&T, "getdevicestate %lu getdevicedata %lu substeps %u frames %u", n_getstate, n_getdata, n_substeps, n_frames);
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
        sr2t_close(&T);
        TerminateProcess(GetCurrentProcess(), 0);
    }
}

static pending *pend_get(DWORD tid, int create)
{
    pending *p = NULL;
    int i;
    while (InterlockedCompareExchange(&pend_lock, 1, 0))
        ;
    for (i = 0; i < (int)(sizeof pend / sizeof *pend) && !p; i++)
        if (pend[i].tid == tid)
            p = &pend[i];
    for (i = 0; create && !p && i < (int)(sizeof pend / sizeof *pend); i++)
        if (!pend[i].tid) {
            p = &pend[i];
            p->tid = tid;
        }
    InterlockedExchange(&pend_lock, 0);
    return p;
}

static LONG CALLBACK veh(EXCEPTION_POINTERS *e)
{
    DWORD code = e->ExceptionRecord->ExceptionCode, tid = GetCurrentThreadId();
    CONTEXT *ctx = e->ContextRecord;
    int i;
    if (code == EXCEPTION_BREAKPOINT) {
        site *first = NULL;
        pending *pd;
        uint32_t ret = *(uint32_t *)(uintptr_t)ctx->Esp;
        /* several sites may share an address (a counter on the frame start):
         * all of them act, the first holds the displaced byte */
        for (i = 0; i < nsites; i++) {
            if (e->ExceptionRecord->ExceptionAddress != (void *)sites[i].at || sites[i].armed != 1)
                continue;
            if (!first)
                first = &sites[i];
            if (i == 0) {
                if (ret >= GATE_LO && ret < GATE_HI) {
                    main_tid = tid;
                    in_step = 1;
                    on_step_fpu(ctx);
                    on_step();
                    arm_fpsites();
                    if (T.force_cw)
                        force_cw(ctx);
                } else
                    n_substeps++;
            } else if (i == 1) {
                on_frame();
            } else if (sites[i].stepend) {
                in_step = 0;
            } else if (sites[i].counter) {
                sr2t_counter *c = sites[i].counter;
                c->n++;
                if (T.frame >= c->log_from && T.frame <= c->log_to)
                    sr2t_event(&T, "call %s from 0x%08x", c->name, ret);
            }
        }
        if (!first)
            return EXCEPTION_CONTINUE_SEARCH;
        if (!(pd = pend_get(tid, 1)))
            return EXCEPTION_CONTINUE_SEARCH;
        pd->s = first;
        if (first->fp)
            fp_before(ctx, first, pd);
        poke(first->at, first->byte);
        ctx->Eip = (DWORD)(uintptr_t)first->at;
        ctx->EFlags |= 0x100;      /* trap after the displaced instruction */
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code == EXCEPTION_SINGLE_STEP) {
        pending *pd = pend_get(tid, 0);
        site *s;
        if (!pd || !pd->s)
            return EXCEPTION_CONTINUE_SEARCH;
        s = pd->s;
        if (s->fp)
            fp_after(ctx, pd, (int)(pd - pend));
        if (s->armed == 1)
            poke(s->at, 0xcc);
        pd->s = NULL;
        InterlockedExchange((volatile LONG *)&pd->tid, 0);     /* free the slot for any thread */
        ctx->EFlags &= ~0x100u;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void add_site(uint32_t addr, sr2t_counter *counter)
{
    site *s = &sites[nsites++];
    int i;
    s->at = (volatile uint8_t *)(uintptr_t)addr;
    s->byte = *s->at;
    for (i = 0; i < nsites - 1; i++)    /* shared address: the original byte is the first site's */
        if (sites[i].at == s->at)
            s->byte = sites[i].byte;
    s->counter = counter;
    s->armed = 1;
}

/* ------------------------------------------------------------ IAT of the exe */
static void **iat_slot(HMODULE mod, const char *dll, const char *func)
{
    uint8_t *base = (uint8_t *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
    for (; dir->VirtualAddress && d->Name; d++) {
        IMAGE_THUNK_DATA *names, *slots;
        if (lstrcmpiA((char *)base + d->Name, dll))
            continue;
        names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        slots = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++)
            if (!(names->u1.Ordinal & IMAGE_ORDINAL_FLAG) &&
                !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, func))
                return (void **)&slots->u1.Function;
    }
    return NULL;
}

static void *iat_hook(const char *dll, const char *func, void *fn)
{
    void **slot = iat_slot(GetModuleHandleA(NULL), dll, func), *old;
    DWORD prot;
    if (!slot)
        return NULL;
    old = *slot;
    VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &prot);
    *slot = fn;
    VirtualProtect(slot, sizeof *slot, prot, &prot);
    return old;
}

static BOOL (WINAPI *real_qpc)(LARGE_INTEGER *);
static DWORD (WINAPI *real_tgt)(void);
static HMODULE (WINAPI *real_loadlib)(LPCSTR);
static BOOL (WINAPI *real_freelib)(HMODULE);
static LONGLONG qpc_base;
static DWORD tgt_base;

static BOOL WINAPI my_qpc(LARGE_INTEGER *c)
{
    BOOL r;
    if (T.lockstep) {
        c->QuadPart = ++vclock;
        return TRUE;
    }
    r = real_qpc(c);
    if (r)
        c->QuadPart = qpc_base + (c->QuadPart - qpc_base) * speed;
    return r;
}

static DWORD WINAPI my_tgt(void)
{
    if (T.lockstep)
        return (DWORD)(++vclock * 1000 / qpf);
    return tgt_base + (real_tgt() - tgt_base) * speed;
}

/* Frame k starts at virtual time k * n * budget: the gate then sees just
 * under one budget elapsed (no catch-up) and its spin exits after a few
 * reads. */
static void on_frame(void)
{
    LONGLONG start = qpc_base + (LONGLONG)++n_frames * (qpf / 60) * (*(uint32_t *)(uintptr_t)BUDGET_MUL ? *(uint32_t *)(uintptr_t)BUDGET_MUL : 1);
    if (start > vclock)
        vclock = start;
}

static HMODULE WINAPI my_loadlib(LPCSTR name)
{
    HMODULE h = real_loadlib(name);
    sr2t_event(&T, "load %s %p", name ? name : "(null)", (void *)h);
    return h;
}

static BOOL WINAPI my_freelib(HMODULE h)
{
    char name[MAX_PATH] = "?";
    GetModuleFileNameA(h, name, sizeof name);
    sr2t_event(&T, "free %s", strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name);
    disarm_module(h);
    return real_freelib(h);
}

/* ------------------------------------------------------------ DirectInput wrapping */
/* Wine's vtables are shared by every object of a class: a slot is patched
 * once and the original kept per (vtable, slot). */
typedef struct { void **vtbl; int slot; void *orig; } patch_rec;
static patch_rec patches[64];
static int npatches;

static void *orig_of(void *obj, int slot)
{
    void **vtbl = *(void ***)obj;
    int i;
    for (i = 0; i < npatches; i++)
        if (patches[i].vtbl == vtbl && patches[i].slot == slot)
            return patches[i].orig;
    return vtbl[slot];
}

static void patch_slot(void *obj, int slot, void *fn)
{
    void **vtbl = *(void ***)obj;
    DWORD prot;
    if (vtbl[slot] == fn || npatches >= (int)(sizeof patches / sizeof *patches))
        return;
    patches[npatches].vtbl = vtbl;
    patches[npatches].slot = slot;
    patches[npatches].orig = vtbl[slot];
    npatches++;
    VirtualProtect(&vtbl[slot], sizeof(void *), PAGE_READWRITE, &prot);
    vtbl[slot] = fn;
    VirtualProtect(&vtbl[slot], sizeof(void *), prot, &prot);
}

typedef HRESULT (WINAPI *qi_fn)(void *, REFIID, void **);
typedef HRESULT (WINAPI *create_dev_fn)(void *, REFGUID, void **, void *);
typedef HRESULT (WINAPI *get_state_fn)(void *, DWORD, void *);
typedef HRESULT (WINAPI *get_data_fn)(void *, DWORD, void *, DWORD *, DWORD);

static void wrap_device(void *dev);
static void wrap_dinput(void *di);

static int is_device_iid(REFIID r)
{
    return r->Data1 == 0x5944e680 || r->Data1 == 0x5944e682 || r->Data1 == 0x57d7c6bc;
}

static int is_dinput_iid(REFIID r)
{
    return r->Data1 == 0x89521360 || r->Data1 == 0x5944e662 || r->Data1 == 0x9a4cb684;
}

static HRESULT WINAPI dev_getstate(void *self, DWORD cb, void *data)
{
    HRESULT r = ((get_state_fn)orig_of(self, 9))(self, cb, data);
    n_getstate++;
    if (SUCCEEDED(r) && cb == 256 && active) {
        uint8_t *k = (uint8_t *)data;
        int i;
        for (i = 0; i < 256; i++)
            k[i] |= T.keys[i];
    }
    return r;
}

static HRESULT WINAPI dev_getdata(void *self, DWORD cb, void *data, DWORD *n, DWORD flags)
{
    n_getdata++;
    return ((get_data_fn)orig_of(self, 10))(self, cb, data, n, flags);
}

static HRESULT WINAPI dev_qi(void *self, REFIID riid, void **out)
{
    HRESULT r = ((qi_fn)orig_of(self, 0))(self, riid, out);
    if (SUCCEEDED(r) && out && *out && is_device_iid(riid))
        wrap_device(*out);
    return r;
}

static HRESULT WINAPI di_qi(void *self, REFIID riid, void **out)
{
    HRESULT r = ((qi_fn)orig_of(self, 0))(self, riid, out);
    if (SUCCEEDED(r) && out && *out && is_dinput_iid(riid))
        wrap_dinput(*out);
    return r;
}

static HRESULT WINAPI di_create_device(void *self, REFGUID guid, void **out, void *outer)
{
    HRESULT r = ((create_dev_fn)orig_of(self, 3))(self, guid, out, outer);
    sr2t_event(&T, "dinput CreateDevice {%08lx} -> %08lx", guid ? guid->Data1 : 0, (unsigned long)r);
    if (SUCCEEDED(r) && out && *out)
        wrap_device(*out);
    return r;
}

static void wrap_device(void *dev)
{
    patch_slot(dev, 0, (void *)dev_qi);
    patch_slot(dev, 9, (void *)dev_getstate);
    patch_slot(dev, 10, (void *)dev_getdata);
}

static void wrap_dinput(void *di)
{
    patch_slot(di, 0, (void *)di_qi);
    patch_slot(di, 3, (void *)di_create_device);
}

/* ------------------------------------------------------------ setup */
static void install(void)
{
    char scen[MAX_PATH], err[256], buf[16];
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)dos + dos->e_lfanew);
    LARGE_INTEGER now;
    int i;

    if (!GetEnvironmentVariableA("SR2H_OUT", outdir, sizeof outdir))
        return;
    if (GetEnvironmentVariableA("SR2H_WMKEYS", buf, sizeof buf) && buf[0] == '0')
        wmkeys = 0;
    if (!GetEnvironmentVariableA("SR2H_SCENARIO", scen, sizeof scen) ||
        sr2t_load(&T, scen, err, sizeof err)) {
        if (!scen[0])
            snprintf(err, sizeof err, "SR2H_SCENARIO not set");
        MessageBoxA(NULL, err, "sr2hook", MB_OK);
        return;
    }
    if (sr2t_open(&T, outdir, "original", read_mem, NULL))
        return;
    if (nt->FileHeader.TimeDateStamp != EXE_TIMESTAMP) {
        sr2t_event(&T, "ERROR exe timestamp %08lx, expected the eu-p3 build %08x: hook disabled",
                   nt->FileHeader.TimeDateStamp, EXE_TIMESTAMP);
        sr2t_close(&T);
        return;
    }
    speed = T.speed;
    real_qpc = iat_hook("KERNEL32.dll", "QueryPerformanceCounter", (void *)my_qpc);
    real_tgt = iat_hook("WINMM.dll", "timeGetTime", (void *)my_tgt);
    real_loadlib = iat_hook("KERNEL32.dll", "LoadLibraryA", (void *)my_loadlib);
    real_freelib = iat_hook("KERNEL32.dll", "FreeLibrary", (void *)my_freelib);
    QueryPerformanceFrequency(&now);
    qpf = now.QuadPart;
    QueryPerformanceCounter(&now);          /* the exe may have read the real clock already */
    qpc_base = vclock = now.QuadPart;
    if (real_tgt)
        tgt_base = real_tgt();
    add_site(STEP_ADDR, NULL);
    add_site(FRAME_ADDR, NULL);
    for (i = 0; i < T.ncounters; i++)
        add_site(T.counters[i].addr, &T.counters[i]);
    if (T.nfpsites)
        for (i = 0; i < 4; i++) {
            add_site(STEP_RETURNS[i], NULL);
            sites[nsites - 1].stepend = 1;
        }
    nfixed = nsites;
    for (i = 0; i < T.nfpsites; i++) {
        site *s = &sites[nsites++];
        memset(s, 0, sizeof *s);
        s->fp = &T.fpsites[i];
    }
    AddVectoredExceptionHandler(1, veh);
    active = 1;
    for (i = 0; i < nfixed; i++)
        poke(sites[i].at, 0xcc);
    arm_fpsites();
    sr2t_event(&T, "hook installed: scenario %s, %d commands, %d regions, %d counters, %d fp sites, clock %s speed %u, iat qpc=%d tgt=%d load=%d",
               scen, T.ncmds, T.nregions, T.ncounters, T.nfpsites, T.lockstep ? "lockstep" : "real", speed, real_qpc != NULL, real_tgt != NULL, real_loadlib != NULL);
}

static FARPROC real_proc(const char *name)
{
    if (!real_dinput) {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, sizeof path);
        lstrcatA(path, "\\dinput.dll");
        real_dinput = LoadLibraryA(path);
    }
    return real_dinput ? GetProcAddress(real_dinput, name) : NULL;
}

/* ------------------------------------------------------------ exports */
typedef HRESULT (WINAPI *create_fn)(HINSTANCE, DWORD, void **, void *);
typedef HRESULT (WINAPI *create_ex_fn)(HINSTANCE, DWORD, REFIID, void **, void *);

__declspec(dllexport) HRESULT WINAPI DirectInputCreateA(HINSTANCE h, DWORD ver, void **out, void *outer)
{
    create_fn f = (create_fn)real_proc("DirectInputCreateA");
    HRESULT r = f ? f(h, ver, out, outer) : E_FAIL;
    if (active)
        sr2t_event(&T, "dinput DirectInputCreateA ver %lx -> %08lx", ver, (unsigned long)r);
    if (SUCCEEDED(r) && out && *out)
        wrap_dinput(*out);
    return r;
}

__declspec(dllexport) HRESULT WINAPI DirectInputCreateW(HINSTANCE h, DWORD ver, void **out, void *outer)
{
    create_fn f = (create_fn)real_proc("DirectInputCreateW");
    return f ? f(h, ver, out, outer) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DirectInputCreateEx(HINSTANCE h, DWORD ver, REFIID riid, void **out, void *outer)
{
    create_ex_fn f = (create_ex_fn)real_proc("DirectInputCreateEx");
    return f ? f(h, ver, riid, out, outer) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}

__declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID c, REFIID i, void **o)
{
    HRESULT (WINAPI *f)(REFCLSID, REFIID, void **) =
        (HRESULT (WINAPI *)(REFCLSID, REFIID, void **))real_proc("DllGetClassObject");
    return f ? f(c, i, o) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DllRegisterServer(void) { return S_OK; }
__declspec(dllexport) HRESULT WINAPI DllUnregisterServer(void) { return S_OK; }

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        install();
    }
    return TRUE;
}
