/* sub_rt.c — runtime of sr2sub.dll: the state pcrecomp's lifted code works
 * on, and the bridge from the game's code into a lifted function.
 *
 * The hook (tests/oracle/hook, directive `substitute <addr>`) writes a jmp at
 * the original entry to sr2sub_entry(i). The game reaches it by its own
 * `call`, so esp points at the return address:
 *
 *   1. a per-entry stub stores its index and jumps to sr2sub_common;
 *   2. sr2sub_common saves the eight registers into pcrecomp's g_* and moves
 *      esp to a private stack: the lifted code reads and writes the game's
 *      stack through g_esp, below the game's esp, where this C code's own
 *      frames would otherwise be;
 *   3. sr2sub_run calls the lifted body, which pops the return address and
 *      any stdcall arguments from g_esp like the original `ret`;
 *   4. the registers come back from g_*, esp from g_esp, and the stub jumps
 *      to the return address read at entry.
 *
 * The FPU and SSE state cross too. At entry `fnsave` takes the game's x87
 * state; its live registers become g_st (80-bit -> double, g_st[0] = st(0)),
 * g_fp_top their number, g_fpu_cw its control word, which is loaded again
 * (fnsave resets it to 64-bit precision; the game runs at 53). xmm0-7 and
 * MXCSR go to g_xmm / g_mxcsr. At exit an FSAVE image is rebuilt from g_st
 * (TOP moved by the change of depth, tags, double -> 80-bit) and `frstor`ed;
 * xmm0-7 and MXCSR are loaded from g_xmm / g_mxcsr. C0-C3 of the status
 * word are the game's from entry (the lift keeps compares local).
 *
 * Lifted -> real (sr2sub_call_real, docs HYBRID.md of pcrecomp, its three
 * rules): a callee that is not lifted (extract.py makes it a stub), an
 * import or any target of a call through a pointer that the DLL does not
 * hold runs as real code: x87 and SSE state materialised from g_st/g_xmm,
 * every register loaded from g_* (ebp too: rule 1), esp = g_esp + 4 so
 * the `call` writes its return address over RECOMP_CALL's dummy one; after
 * it eax and edx (rule 3), esp (with any `ret N`) and the FPU come back.
 * Reentrant (rule 2): the real code may call a substituted function again;
 * each entry keeps its FSAVE image on the private stack, and the private
 * stack's top moves below the frames of an entry that went out to real code.
 *
 * Limits, checked or stated: one thread at a time (one private stack); EFLAGS
 * are not handed back (the game's callers are C and do not read flags after
 * a call).
 *
 * SR2SUB_FAULT=1 in the environment adds 1 to eax after every substituted
 * call: the deliberate fault that must make a comparison fail
 * (before-you-start.md §5). */
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RECOMP_TRACK_CALL_SITES
#include "recomp_types.h"
#include "sr2sub.h"

/* ---- pcrecomp's machine state (declared in recomp_types.h) ---- */
uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp;
ptrdiff_t g_mem_base;                   /* 0: the exe is at its own base, 0x400000 */
uint32_t g_cur_func;
double g_st[8];
int g_fp_top;
uint16_t g_fpu_cw;
xmm_t g_xmm[8];
uint32_t g_mxcsr;
uint32_t g_fs_base;                     /* fs: is the thread's TEB (SEH chain at fs:[0]) */
uint32_t g_call_site;                   /* the original return address of the call being made (PCR-10) */

/* the original return addresses of the calls out to real code in progress,
 * innermost last: the hook reports them instead of the bridge's own */
#define MAX_DEPTH 256
static uint32_t site_stack[MAX_DEPTH];
static int site_depth;

/* ---- the bridge ---- */
#define STACK_BYTES (1u << 20)
uint32_t sr2sub_idx, sr2sub_ret, sr2sub_stack_top, sr2sub_target, sr2sub_priv_sp;
static unsigned long *calls, other_thread, real_calls;
static unsigned char *wanted;           /* SR2SUB_LIST: the entries this run substitutes */
static DWORD first_tid;
static uint8_t *stubs;                  /* one stub of STUB_BYTES bytes per entry, executable */
#define STUB_BYTES 15
static int fault;

/* SR2SUB_FPUTRACE=<n>: the x87 stack (depth, values) at the entry, around
 * every call out to real code and at the exit of the first n entries, to
 * <SR2H_OUT>\\sub_fpu.txt: the hand-over of the FPU made visible */
static long fputrace;
static FILE *fpu_log;

static void fpu_note(const char *what, uint32_t at)
{
    int i;
    if (!fpu_log)
        return;
    fprintf(fpu_log, "%-6s %08x depth %d:", what, at, g_fp_top);
    for (i = 0; i < g_fp_top && i < 8; i++)
        fprintf(fpu_log, " %.9g", g_st[i]);
    fprintf(fpu_log, "\n");
}

/* trails, not "last" (pcrecomp HYBRID.md): the last calls out to real code
 * and the last entries from it, written by crash_veh on an access violation */
#define TRAIL 32
static struct { uint32_t target, from, esp; } out_trail[TRAIL], in_trail[TRAIL];
static unsigned out_n, in_n;

#define XMM_TO_G \
    "    movups %xmm0, _g_xmm\n" "    movups %xmm1, _g_xmm+16\n" "    movups %xmm2, _g_xmm+32\n" \
    "    movups %xmm3, _g_xmm+48\n" "    movups %xmm4, _g_xmm+64\n" "    movups %xmm5, _g_xmm+80\n" \
    "    movups %xmm6, _g_xmm+96\n" "    movups %xmm7, _g_xmm+112\n" "    stmxcsr _g_mxcsr\n"
#define G_TO_XMM \
    "    ldmxcsr _g_mxcsr\n" \
    "    movups _g_xmm, %xmm0\n" "    movups _g_xmm+16, %xmm1\n" "    movups _g_xmm+32, %xmm2\n" \
    "    movups _g_xmm+48, %xmm3\n" "    movups _g_xmm+64, %xmm4\n" "    movups _g_xmm+80, %xmm5\n" \
    "    movups _g_xmm+96, %xmm6\n" "    movups _g_xmm+112, %xmm7\n"
#define REGS_TO_G \
    "    movl %eax, _g_eax\n" "    movl %ecx, _g_ecx\n" "    movl %edx, _g_edx\n" "    movl %ebx, _g_ebx\n" \
    "    movl %esi, _g_esi\n" "    movl %edi, _g_edi\n" "    movl %ebp, _g_ebp\n" "    movl %esp, _g_esp\n"
#define G_TO_REGS_BUT_ESP \
    "    movl _g_ecx, %ecx\n" "    movl _g_edx, %edx\n" "    movl _g_ebx, %ebx\n" "    movl _g_esi, %esi\n" \
    "    movl _g_edi, %edi\n" "    movl _g_ebp, %ebp\n" "    movl _g_eax, %eax\n"

/* real -> lifted: the stubs jump here, the game's return address at [esp] */
void sr2sub_common(void);
uint32_t sr2sub_run(uint8_t *img, uint32_t i);
__asm__(
    ".text\n"
    ".globl _sr2sub_common\n"
    "_sr2sub_common:\n"
    REGS_TO_G
    "    movl _sr2sub_stack_top, %esp\n"
    "    subl $112, %esp\n"                  /* this entry's FSAVE image */
    "    fnsave (%esp)\n"
    XMM_TO_G
    "    movl %esp, %eax\n"
    "    pushl _sr2sub_idx\n"
    "    pushl %eax\n"
    "    call _sr2sub_run\n"                 /* -> the return address */
    "    addl $8, %esp\n"
    "    movl %eax, _sr2sub_ret\n"
    G_TO_XMM
    "    frstor (%esp)\n"
    G_TO_REGS_BUT_ESP
    "    movl _g_esp, %esp\n"
    "    jmp *_sr2sub_ret\n");

/* lifted -> real: sr2sub_real_asm(target, img); img holds the FPU image to
 * load, and gets the one the real code left */
void sr2sub_real_asm(uint32_t target, uint8_t *img);
__asm__(
    ".text\n"
    ".globl _sr2sub_real_asm\n"
    "_sr2sub_real_asm:\n"
    "    pushl %ebp\n"
    "    pushl %ebx\n"
    "    pushl %esi\n"
    "    pushl %edi\n"
    "    movl 20(%esp), %eax\n"
    "    movl %eax, _sr2sub_target\n"
    "    movl 24(%esp), %eax\n"
    "    pushl %eax\n"                       /* img, for after */
    "    frstor (%eax)\n"
    G_TO_XMM
    "    pushl _sr2sub_stack_top\n"         /* a nested entry starts below these frames */
    "    leal -256(%esp), %eax\n"
    "    andl $-16, %eax\n"
    "    movl %eax, _sr2sub_stack_top\n"
    "    pushl _sr2sub_priv_sp\n"
    "    movl %esp, _sr2sub_priv_sp\n"
    "    movl _g_esp, %esp\n"
    "    addl $4, %esp\n"                    /* the call's return address goes over the dummy one */
    G_TO_REGS_BUT_ESP
    "    call *_sr2sub_target\n"
    REGS_TO_G
    "    movl _sr2sub_priv_sp, %esp\n"
    "    popl _sr2sub_priv_sp\n"
    "    popl _sr2sub_stack_top\n"
    XMM_TO_G
    "    popl %eax\n"
    "    fnsave (%eax)\n"
    "    popl %edi\n"
    "    popl %esi\n"
    "    popl %ebx\n"
    "    popl %ebp\n"
    "    ret\n");

/* x87 80-bit <-> double, by the bits (no FP instruction: the FPU is the
 * game's state in transit) */
static double ext_to_double(const uint8_t *r)
{
    uint64_t m, bits;
    int e, s;
    memcpy(&m, r, 8);
    e = (r[8] | r[9] << 8) & 0x7fff;
    s = r[9] >> 7;
    if (e == 0 && m == 0)
        bits = 0;
    else if (e == 0x7fff)                       /* inf, nan */
        bits = 0x7ff0000000000000ull | ((m << 1) >> 12) | (m << 1 ? 1ull << 51 : 0);
    else {
        int de = e - 16383 + 1023;
        uint64_t frac = m >> 11, rest = m & 0x7ff;
        if (de <= 0 || de >= 0x7ff)             /* outside double's normal range: not met here */
            return (s ? -1.0 : 1.0) * ldexp((double)(m >> 11), e - 16383 - 52);
        if (rest > 0x400 || (rest == 0x400 && (frac & 1)))  /* round to nearest even */
            frac++;
        bits = ((uint64_t)de << 52) + (frac & 0x000fffffffffffffull) + ((frac >> 53) << 52);
    }
    bits |= (uint64_t)s << 63;
    {
        double d;
        memcpy(&d, &bits, 8);
        return d;
    }
}

/* tag: 0 valid, 1 zero, 2 special */
static int double_to_ext(double d, uint8_t *r)
{
    uint64_t bits, m;
    int e, s, x, tag = 0;
    memcpy(&bits, &d, 8);
    s = (int)(bits >> 63);
    e = (int)(bits >> 52) & 0x7ff;
    m = bits & 0x000fffffffffffffull;
    if (e == 0 && m == 0) {
        x = 0; tag = 1;
    } else if (e == 0x7ff) {
        x = 0x7fff; m = 1ull << 63 | m << 11; tag = 2;
    } else if (e == 0) {                        /* denormal double: a normal extended */
        int sh = 0;
        while (!(m & (1ull << 52))) {
            m <<= 1;
            sh++;
        }
        x = 1 - 1023 + 16383 - sh;
        m <<= 11;
    } else {
        x = e - 1023 + 16383;
        m = 1ull << 63 | m << 11;
    }
    memcpy(r, &m, 8);
    r[8] = (uint8_t)x;
    r[9] = (uint8_t)(x >> 8 | s << 7);
    return tag;
}

/* an FSAVE image -> g_st, g_fp_top, g_fpu_cw; returns the depth */
static int fpu_in(const uint8_t *img)
{
    uint16_t sw = (uint16_t)(img[4] | img[5] << 8), tw = (uint16_t)(img[8] | img[9] << 8);
    int top = sw >> 11 & 7, i, depth;
    g_fpu_cw = (uint16_t)(img[0] | img[1] << 8);
    for (i = 0; i < 8 && (tw >> 2 * ((top + i) & 7) & 3) != 3; i++)
        g_st[i] = ext_to_double(img + 28 + 10 * i);
    depth = g_fp_top = i;
    for (; i < 8; i++)
        g_st[i] = 0.0;
    __asm__ volatile("fldcw %0" : : "m"(g_fpu_cw));
    return depth;
}

/* g_st -> the FSAVE image img, which held a state of depth_in registers:
 * TOP moves by the change of depth */
static void fpu_out(uint8_t *img, int depth_in)
{
    uint16_t sw = (uint16_t)(img[4] | img[5] << 8), tw = 0xffff;
    int depth = g_fp_top < 0 ? 0 : g_fp_top > 8 ? 8 : g_fp_top;
    int top = ((sw >> 11 & 7) + depth_in - depth) & 7, i;
    for (i = 0; i < depth; i++) {
        int phys = (top + i) & 7, tag = double_to_ext(g_st[i], img + 28 + 10 * i);
        tw = (uint16_t)((tw & ~(3u << 2 * phys)) | (unsigned)tag << 2 * phys);
    }
    sw = (uint16_t)((sw & ~0x3800) | top << 11);
    img[4] = (uint8_t)sw; img[5] = (uint8_t)(sw >> 8);
    img[8] = (uint8_t)tw; img[9] = (uint8_t)(tw >> 8);
    /* the control word: the lifted code's (fldcw is lifted into g_fpu_cw) */
    img[0] = (uint8_t)g_fpu_cw; img[1] = (uint8_t)(g_fpu_cw >> 8);
}

uint32_t sr2sub_run(uint8_t *img, uint32_t i)
{
    DWORD tid = GetCurrentThreadId();
    uint32_t ret = *(volatile uint32_t *)(uintptr_t)g_esp;
    int depth;
    calls[i]++;
    in_trail[in_n % TRAIL].target = SR2SUB_ROOTS[i].addr;
    in_trail[in_n % TRAIL].from = ret;
    in_trail[in_n++ % TRAIL].esp = g_esp;
    if (!first_tid)
        first_tid = tid;
    else if (tid != first_tid)
        other_thread++;                 /* the one-thread limit broken: reported */
    depth = fpu_in(img);
    __asm__ volatile("movl %%fs:0x18, %0" : "=r"(g_fs_base));    /* the TEB's own address */
    if (fpu_log && fputrace-- <= 0) {
        fclose(fpu_log);
        fpu_log = NULL;
    }
    fpu_note("enter", SR2SUB_ROOTS[i].addr);
    SR2SUB_ROOTS[i].fn();
    if (fault)
        g_eax += 1;
    fpu_note("exit", SR2SUB_ROOTS[i].addr);
    fpu_out(img, depth);
    return ret;
}

/* lifted -> real: the target runs as the machine code it is */
void sr2sub_call_real(uint32_t target)
{
    uint8_t img[108] __attribute__((aligned(16)));
    real_calls++;
    out_trail[out_n % TRAIL].target = target;
    out_trail[out_n % TRAIL].from = g_cur_func;
    out_trail[out_n++ % TRAIL].esp = g_esp;
    __asm__ volatile("fnsave %0" : "=m"(img));  /* an empty FPU of this state: the template */
    fpu_note("out", target);
    fpu_out(img, 0);
    if (site_depth < MAX_DEPTH)
        site_stack[site_depth] = g_call_site;
    site_depth++;
    g_call_site = 0;                    /* set again by the next call: a jump leaves it 0 */
    sr2sub_real_asm(target, img);
    site_depth--;
    fpu_in(img);
    fpu_note("back", target);
}

/* calls through a pointer: a function of this DLL, else the real code */
static uint32_t icall_va;

static void real_icall(void)
{
    sr2sub_call_real(icall_va);
}

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    (void)va;
    return NULL;
}

static int root_index(uint32_t va)
{
    int lo = 0, hi = SR2SUB_NROOTS - 1;
    while (lo <= hi) {                  /* SR2SUB_ROOTS is sorted */
        int mid = (lo + hi) / 2;
        if (SR2SUB_ROOTS[mid].addr == va)
            return mid;
        if (SR2SUB_ROOTS[mid].addr < va)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

/* the switch: lifted when that entry is on, real otherwise */
recomp_func_t recomp_lookup(uint32_t va)
{
    int i = root_index(va);
    return i < 0 ? NULL : SR2SUB_ROOTS[i].fn;
}

/* a call through a pointer to exe code with no lifted body here: a
 * fallback hit (rules.md: every one logged). Each distinct target once,
 * with the lifted function that made the call, appended to
 * <SR2H_OUT>\\fallbacks.txt as it happens (the game ends by
 * TerminateProcess: nothing runs at exit). Imports and DLL code are not
 * hits: they are real code by design. */
#define EXE_LO 0x401000u
#define EXE_HI 0x63c000u
static uint32_t *hit_set;
static unsigned hit_n, hit_cap;

static void fallback_hit(uint32_t va)
{
    unsigned i;
    char path[MAX_PATH];
    FILE *f;
    for (i = 0; i < hit_n; i++)
        if (hit_set[i] == va)
            return;
    if (hit_n == hit_cap) {
        uint32_t *more = realloc(hit_set, (hit_cap = hit_cap ? 2 * hit_cap : 256) * sizeof *hit_set);
        if (!more)
            return;
        hit_set = more;
    }
    hit_set[hit_n++] = va;
    if (GetEnvironmentVariableA("SR2H_OUT", path, sizeof path - 20)) {
        strcat(path, "\\fallbacks.txt");
        if ((f = fopen(path, "a"))) {
            /* a call sets g_call_site (PCR-10), a jump through a pointer does not:
             * only a call proves an entry */
            fprintf(f, "0x%08x %s from 0x%08x\n", va, g_call_site ? "call" : "jump", g_cur_func);
            fclose(f);
        }
    }
}

/* import census (TODO M2a): the exe's import table read at init (the exe is
 * mapped at 0x400000); the first call of each import from lifted code is
 * appended to <SR2H_OUT>\\imports.txt. Calls made by real code (start-up
 * before the hook, the hook's instruments) are not seen here. */
#define MAX_IMPORTS 512
static struct { uint32_t fn; char name[64]; int seen; } imports[MAX_IMPORTS];
static int nimports;

static void read_imports(void)
{
    uint8_t *base = (uint8_t *)(uintptr_t)0x400000u;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *d;
    if (!dir->VirtualAddress)
        return;
    for (d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress); d->Name && nimports < MAX_IMPORTS; d++) {
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData && nimports < MAX_IMPORTS; names++, iat++) {
            imports[nimports].fn = (uint32_t)iat->u1.Function;
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG32)
                snprintf(imports[nimports].name, sizeof imports[nimports].name, "%s!#%lu",
                         (char *)(base + d->Name), (unsigned long)(names->u1.Ordinal & 0xffff));
            else
                snprintf(imports[nimports].name, sizeof imports[nimports].name, "%s!%s",
                         (char *)(base + d->Name), ((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name);
            nimports++;
        }
    }
}

static void import_seen(uint32_t va)
{
    int i;
    char path[MAX_PATH];
    FILE *f;
    for (i = 0; i < nimports; i++)
        if (imports[i].fn == va) {
            if (imports[i].seen++)
                return;
            if (GetEnvironmentVariableA("SR2H_OUT", path, sizeof path - 20)) {
                strcat(path, "\\imports.txt");
                if ((f = fopen(path, "a"))) {
                    fprintf(f, "%s from 0x%08x\n", imports[i].name, g_cur_func);
                    fclose(f);
                }
            }
            return;
        }
}

recomp_func_t recomp_lookup_import(uint32_t va)
{
    if (va >= EXE_LO && va < EXE_HI)
        fallback_hit(va);
    else
        import_seen(va);
    icall_va = va;                      /* read at once by real_icall: one thread */
    return real_icall;
}

uint32_t g_icall_trace[ICALL_TRACE_SIZE], g_icall_from[ICALL_TRACE_SIZE], g_icall_trace_idx, g_icall_count;

/* an access violation: the trails and the stack to <SR2H_OUT>\\sub_crash.txt,
 * then the normal handling (the game dies as it would) */
static LONG CALLBACK crash_veh(EXCEPTION_POINTERS *e)
{
    char path[MAX_PATH];
    FILE *f;
    unsigned k;
    CONTEXT *c = e->ContextRecord;
    static int written;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || written)
        return EXCEPTION_CONTINUE_SEARCH;
    written = 1;
    if (!GetEnvironmentVariableA("SR2H_OUT", path, sizeof path - 20))
        return EXCEPTION_CONTINUE_SEARCH;
    strcat(path, "\\sub_crash.txt");
    if (!(f = fopen(path, "w")))
        return EXCEPTION_CONTINUE_SEARCH;
    fprintf(f, "access violation at eip %08lx (address %08lx) esp %08lx ebp %08lx g_cur_func %08x g_esp %08x\n",
            c->Eip, (unsigned long)e->ExceptionRecord->ExceptionInformation[1], c->Esp, c->Ebp, g_cur_func, g_esp);
    {
        MEMORY_BASIC_INFORMATION mi;
        char mod[MAX_PATH] = "?";
        HMODULE h = NULL;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)(uintptr_t)c->Eip, &h))
            GetModuleFileNameA(h, mod, sizeof mod);
        VirtualQuery((void *)(uintptr_t)c->Eip, &mi, sizeof mi);
        fprintf(f, "eip in %s, allocation base %p; stubs at %p (%d entries of %d bytes)\n",
                mod, mi.AllocationBase, (void *)stubs, SR2SUB_NROOTS, STUB_BYTES);
        if (mi.State == MEM_COMMIT) {
            fprintf(f, "bytes at eip-16:");
            for (k = 0; k < 32; k++)
                fprintf(f, " %02x", *(uint8_t *)(uintptr_t)(c->Eip - 16 + k));
            fprintf(f, "\n");
        }
    }
    fprintf(f, "stack from esp-0x20:\n");
    for (k = 0; k < 24; k++) {
        MEMORY_BASIC_INFORMATION mi;
        uint32_t a = (uint32_t)c->Esp - 0x20 + 4 * k;
        if (VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi) && mi.State == MEM_COMMIT)
            fprintf(f, "  %08x: %08x\n", a, *(uint32_t *)(uintptr_t)a);
    }
    fprintf(f, "last calls out to real code (target, from lifted function, g_esp), oldest first:\n");
    for (k = out_n > TRAIL ? out_n - TRAIL : 0; k < out_n; k++)
        fprintf(f, "  %08x from %08x esp %08x\n", out_trail[k % TRAIL].target, out_trail[k % TRAIL].from, out_trail[k % TRAIL].esp);
    fprintf(f, "last entries from real code (entry, return address, esp), oldest first:\n");
    for (k = in_n > TRAIL ? in_n - TRAIL : 0; k < in_n; k++)
        fprintf(f, "  %08x ret %08x esp %08x\n", in_trail[k % TRAIL].target, in_trail[k % TRAIL].from, in_trail[k % TRAIL].esp);
    fclose(f);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* the first run of each lifted body: appended to <SR2H_OUT>\\lifted_hits.txt
 * (which functions really ran lifted: level 3 of the progress report) */
void sr2sub_first_hit(int i)
{
    char path[MAX_PATH];
    FILE *f;
    sr2sub_hit[i] = 1;
    if (GetEnvironmentVariableA("SR2H_OUT", path, sizeof path - 24)) {
        strcat(path, "\\lifted_hits.txt");
        if ((f = fopen(path, "a"))) {
            fprintf(f, "0x%08x\n", SR2SUB_ROOTS[i].addr);
            fclose(f);
        }
    }
}

/* SR2SUB_LIST=<file>: one address per line (# comments); without it every
 * entry is wanted (a DLL built for a few addresses) */
static void read_list(void)
{
    char path[MAX_PATH], line[256];
    FILE *f;
    int i;
    if (!GetEnvironmentVariableA("SR2SUB_LIST", path, sizeof path)) {
        for (i = 0; i < SR2SUB_NROOTS; i++)
            wanted[i] = 1;
        return;
    }
    if (!(f = fopen(path, "r")))
        return;
    while (fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#');
        if (hash)
            *hash = 0;
        if (strspn(line, " \t\r\n") == strlen(line))
            continue;
        i = root_index((uint32_t)strtoul(line, NULL, 0));
        if (i >= 0)
            wanted[i] = 1;
    }
    fclose(f);
}

static int init(void)
{
    int i;
    void *stack;
    if (stubs)
        return 1;
    stack = VirtualAlloc(NULL, STACK_BYTES, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    stubs = VirtualAlloc(NULL, (SIZE_T)SR2SUB_NROOTS * STUB_BYTES + 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    calls = calloc((size_t)SR2SUB_NROOTS + 1, sizeof *calls);
    wanted = calloc((size_t)SR2SUB_NROOTS + 1, 1);
    if (!stack || !stubs || !calls || !wanted)
        return 0;
    sr2sub_stack_top = (uint32_t)(uintptr_t)stack + STACK_BYTES - 16;
    for (i = 0; i < SR2SUB_NROOTS; i++) {
        uint8_t *t = stubs + i * STUB_BYTES;
        uint32_t idx_at = (uint32_t)(uintptr_t)&sr2sub_idx, k = (uint32_t)i;
        uint32_t rel = (uint32_t)(uintptr_t)sr2sub_common - (uint32_t)(uintptr_t)(t + 15);
        t[0] = 0xc7; t[1] = 0x05;               /* mov dword [sr2sub_idx], i */
        memcpy(t + 2, &idx_at, 4);
        memcpy(t + 6, &k, 4);
        t[10] = 0xe9;                           /* jmp sr2sub_common */
        memcpy(t + 11, &rel, 4);
        sr2sub_on[i] = (unsigned char)SR2SUB_ROOTS[i].always_on;
    }
    read_list();
    read_imports();
    AddVectoredExceptionHandler(0, crash_veh);
    fault = getenv("SR2SUB_FAULT") && atoi(getenv("SR2SUB_FAULT"));
    if (getenv("SR2SUB_FPUTRACE") && (fputrace = atol(getenv("SR2SUB_FPUTRACE"))) > 0) {
        char path[MAX_PATH];
        if (GetEnvironmentVariableA("SR2H_OUT", path, sizeof path - 20)) {
            strcat(path, "\\sub_fpu.txt");
            fpu_log = fopen(path, "w");
        }
    }
    return 1;
}

/* ---- exports, for the hook ---- */
__declspec(dllexport) int sr2sub_count(void)
{
    return init() ? SR2SUB_NROOTS : 0;
}

__declspec(dllexport) uint32_t sr2sub_addr(int i)
{
    return i >= 0 && i < SR2SUB_NROOTS ? SR2SUB_ROOTS[i].addr : 0;
}

__declspec(dllexport) void *sr2sub_entry(int i)
{
    return init() && i >= 0 && i < SR2SUB_NROOTS ? stubs + i * STUB_BYTES : NULL;
}

/* whether this run substitutes entry i (SR2SUB_LIST) */
__declspec(dllexport) int sr2sub_wanted(int i)
{
    return init() && i >= 0 && i < SR2SUB_NROOTS && wanted[i];
}

/* the hook installed entry i: its switch now runs the lifted body */
__declspec(dllexport) void sr2sub_enable(int i)
{
    if (i >= 0 && i < SR2SUB_NROOTS)
        sr2sub_on[i] = 1;
}

/* calls through all entries, and how many entries are on */
__declspec(dllexport) unsigned long sr2sub_total_calls(int *on)
{
    unsigned long n = 0;
    int i, k = 0;
    for (i = 0; i < SR2SUB_NROOTS; i++) {
        n += calls[i];
        k += sr2sub_on[i];
    }
    *on = k;
    return n;
}

__declspec(dllexport) unsigned long sr2sub_calls(int i)
{
    return i >= 0 && i < SR2SUB_NROOTS ? calls[i] : 0;
}

/* calls made from a thread other than the first caller's: must stay 0 */
__declspec(dllexport) unsigned long sr2sub_other_thread(void)
{
    return other_thread;
}

/* a return address the hook read on the stack: if it is this DLL's (real
 * code called by lifted code), the original one of that call */
__declspec(dllexport) uint32_t sr2sub_logical_ret(uint32_t ret)
{
    MEMORY_BASIC_INFORMATION mi;
    static void *base;
    if (!base && VirtualQuery((void *)sr2sub_logical_ret, &mi, sizeof mi))
        base = mi.AllocationBase;
    if (site_depth <= 0 || site_depth > MAX_DEPTH || !VirtualQuery((void *)(uintptr_t)ret, &mi, sizeof mi) ||
        mi.AllocationBase != base)
        return ret;
    return site_stack[site_depth - 1];
}

/* calls from lifted code into real code */
__declspec(dllexport) unsigned long sr2sub_real_calls(void)
{
    return real_calls;
}

__declspec(dllexport) int sr2sub_fault(void)
{
    return fault;
}
