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
 * M1 limits, checked or stated: one thread at a time (one private stack);
 * no call back into real code (extract.py refuses indirect calls); EFLAGS are
 * not handed back (the game's callers are C and do not read flags after a
 * call).
 *
 * SR2SUB_FAULT=1 in the environment adds 1 to eax after every substituted
 * call: the deliberate fault that must make a comparison fail
 * (before-you-start.md §5). */
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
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

/* ---- the bridge ---- */
#define MAX_ROOTS 64
#define STACK_BYTES (1u << 20)
uint32_t sr2sub_idx, sr2sub_ret, sr2sub_stack_top;
uint8_t sr2sub_fpu[108] __attribute__((aligned(16)));    /* FSAVE image, 32-bit layout */
static unsigned long calls[MAX_ROOTS], other_thread;
static DWORD first_tid;
static uint8_t *stubs;                  /* MAX_ROOTS stubs of STUB_BYTES bytes, executable */
#define STUB_BYTES 15
static int fault;

void sr2sub_common(void);
__asm__(
    ".text\n"
    ".globl _sr2sub_common\n"
    "_sr2sub_common:\n"
    "    movl %eax, _g_eax\n"
    "    movl %ecx, _g_ecx\n"
    "    movl %edx, _g_edx\n"
    "    movl %ebx, _g_ebx\n"
    "    movl %esi, _g_esi\n"
    "    movl %edi, _g_edi\n"
    "    movl %ebp, _g_ebp\n"
    "    movl %esp, _g_esp\n"
    "    movl _sr2sub_stack_top, %esp\n"
    "    fnsave _sr2sub_fpu\n"
    "    movups %xmm0, _g_xmm\n"
    "    movups %xmm1, _g_xmm+16\n"
    "    movups %xmm2, _g_xmm+32\n"
    "    movups %xmm3, _g_xmm+48\n"
    "    movups %xmm4, _g_xmm+64\n"
    "    movups %xmm5, _g_xmm+80\n"
    "    movups %xmm6, _g_xmm+96\n"
    "    movups %xmm7, _g_xmm+112\n"
    "    stmxcsr _g_mxcsr\n"
    "    call _sr2sub_run\n"
    "    ldmxcsr _g_mxcsr\n"
    "    movups _g_xmm, %xmm0\n"
    "    movups _g_xmm+16, %xmm1\n"
    "    movups _g_xmm+32, %xmm2\n"
    "    movups _g_xmm+48, %xmm3\n"
    "    movups _g_xmm+64, %xmm4\n"
    "    movups _g_xmm+80, %xmm5\n"
    "    movups _g_xmm+96, %xmm6\n"
    "    movups _g_xmm+112, %xmm7\n"
    "    frstor _sr2sub_fpu\n"
    "    movl _g_eax, %eax\n"
    "    movl _g_ecx, %ecx\n"
    "    movl _g_edx, %edx\n"
    "    movl _g_ebx, %ebx\n"
    "    movl _g_esi, %esi\n"
    "    movl _g_edi, %edi\n"
    "    movl _g_ebp, %ebp\n"
    "    movl _g_esp, %esp\n"
    "    jmp *_sr2sub_ret\n");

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

static int depth_in;

static void fpu_in(void)
{
    uint16_t sw = (uint16_t)(sr2sub_fpu[4] | sr2sub_fpu[5] << 8), tw = (uint16_t)(sr2sub_fpu[8] | sr2sub_fpu[9] << 8);
    int top = sw >> 11 & 7, i;
    g_fpu_cw = (uint16_t)(sr2sub_fpu[0] | sr2sub_fpu[1] << 8);
    for (i = 0; i < 8 && (tw >> 2 * ((top + i) & 7) & 3) != 3; i++)
        g_st[i] = ext_to_double(sr2sub_fpu + 28 + 10 * i);
    depth_in = g_fp_top = i;
    for (; i < 8; i++)
        g_st[i] = 0.0;
    __asm__ volatile("fldcw %0" : : "m"(g_fpu_cw));
}

static void fpu_out(void)
{
    uint16_t sw = (uint16_t)(sr2sub_fpu[4] | sr2sub_fpu[5] << 8), tw = 0xffff;
    int depth = g_fp_top < 0 ? 0 : g_fp_top > 8 ? 8 : g_fp_top;
    int top = ((sw >> 11 & 7) + depth_in - depth) & 7, i;
    for (i = 0; i < depth; i++) {
        int phys = (top + i) & 7, tag = double_to_ext(g_st[i], sr2sub_fpu + 28 + 10 * i);
        tw = (uint16_t)((tw & ~(3u << 2 * phys)) | (unsigned)tag << 2 * phys);
    }
    sw = (uint16_t)((sw & ~0x3800) | top << 11);
    sr2sub_fpu[4] = (uint8_t)sw; sr2sub_fpu[5] = (uint8_t)(sw >> 8);
    sr2sub_fpu[8] = (uint8_t)tw; sr2sub_fpu[9] = (uint8_t)(tw >> 8);
    /* the control word: the lifted code's (fldcw is lifted into g_fpu_cw) */
    sr2sub_fpu[0] = (uint8_t)g_fpu_cw; sr2sub_fpu[1] = (uint8_t)(g_fpu_cw >> 8);
}

void sr2sub_run(void)
{
    uint32_t i = sr2sub_idx;
    DWORD tid = GetCurrentThreadId();
    sr2sub_ret = *(volatile uint32_t *)(uintptr_t)g_esp;
    calls[i]++;
    if (!first_tid)
        first_tid = tid;
    else if (tid != first_tid)
        other_thread++;                 /* the one-thread limit broken: reported */
    fpu_in();
    SR2SUB_ROOTS[i].fn();
    if (fault)
        g_eax += 1;
    fpu_out();
}

static int init(void)
{
    int i;
    void *stack;
    if (stubs)
        return 1;
    if (SR2SUB_NROOTS > MAX_ROOTS)
        return 0;
    stack = VirtualAlloc(NULL, STACK_BYTES, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    stubs = VirtualAlloc(NULL, MAX_ROOTS * STUB_BYTES, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stack || !stubs)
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
    }
    fault = getenv("SR2SUB_FAULT") && atoi(getenv("SR2SUB_FAULT"));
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

__declspec(dllexport) unsigned long sr2sub_calls(int i)
{
    return i >= 0 && i < SR2SUB_NROOTS ? calls[i] : 0;
}

/* calls made from a thread other than the first caller's: must stay 0 */
__declspec(dllexport) unsigned long sr2sub_other_thread(void)
{
    return other_thread;
}

__declspec(dllexport) int sr2sub_fault(void)
{
    return fault;
}
