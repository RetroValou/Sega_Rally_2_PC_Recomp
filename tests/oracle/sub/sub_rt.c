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
 * An indirect jump to real code (RECOMP_ITAIL to an address with no lifted
 * body: sr2-patcher's position-independent code jumping back into the
 * function it patched) is not a call: esp stays g_esp, and the bridge's
 * return point is written into the jumping function's return slot (PCR-14),
 * where the real code's own `ret` comes back.
 *
 * Threads: each has its block (private stack, return chain, call sites);
 * one runs lifted code at a time (the bridge's lock, released around calls
 * out). The block is found through TLS, read with fs: (the stubs have no
 * free register): one slot holds the thread's table of blocks, one entry
 * per substitution DLL, two more are scratch slots used for a few
 * instructions at a time. The three are the same in every substitution
 * DLL (the hook allocates them, sr2sub_set_slots): one set per DLL would
 * run past the TEB's 64 slots with the 25 DLLs of the game loaded. EFLAGS are not handed back (the game's callers are C and do not read
 * flags after a call).
 *
 * SR2SUB_FAULT=1 in the environment adds 1 to eax after every substituted
 * call: the deliberate fault that must make a comparison fail
 * (before-you-start.md §5). Diagnostics and censuses: sub_diag.c. Nothing
 * here allocates on the C heap once the game runs (sub_diag.h). */
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RECOMP_TRACK_CALL_SITES
#include "recomp_types.h"
#include "sr2sub.h"
#include "sub_diag.h"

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
uint32_t g_jump_slot;                   /* during an indirect jump's lookups, its return slot (PCR-14) */
uint16_t g_seg_cs, g_seg_ds, g_seg_es, g_seg_fs, g_seg_gs, g_seg_ss;  /* the process's own selectors (init) */

/* ---- the bridge, one block per thread ----
 *
 * The game calls substituted functions from several threads (COM and Wine
 * call the MUSASHI DLLs from theirs). Lifted code works on global registers
 * (g_*), so one thread at a time runs it: `lock` is held while lifted code
 * runs and released around every call out to real code, where another
 * thread may enter. What each thread needs of its own (its private stack,
 * the chain of private stack pointers across calls out, the call sites, its
 * registers between the stub and the lock) is in its block, found through
 * the TLS slots every substitution DLL shares (the hook's, see the header),
 * read and written as fs:[0xE10 + 4 * index] by instructions that use no
 * register (a stub has none to spare). The asm below holds magic offsets
 * init() replaces by those slots and by this DLL's entry in the table. */
#define STACK_BYTES (1u << 20)
#define MAX_DEPTH 256
typedef struct {
    uint32_t eax, ecx, edx, ebx, esi, edi, ebp, esp;   /* 0..28: the game's registers */
    uint32_t idx, ret, target, top, priv;              /* 32..48 */
    uint32_t mxcsr, slot, pad;                         /* 52, 56: a jump out's return slot, 0 for a call */
    uint8_t xmm[8][16];                                /* 64 */
    int site_depth;                                    /* 192 */
    uint32_t site[MAX_DEPTH];                          /* 196: the calls out in progress, innermost last */
} block;
_Static_assert(__builtin_offsetof(block, idx) == 32 && __builtin_offsetof(block, ret) == 36 &&
               __builtin_offsetof(block, target) == 40 && __builtin_offsetof(block, top) == 44 &&
               __builtin_offsetof(block, priv) == 48 && __builtin_offsetof(block, mxcsr) == 52 &&
               __builtin_offsetof(block, slot) == 56 && __builtin_offsetof(block, xmm) == 64,
               "block layout used by the asm");
#define MAGIC_TAB 0x7e7e7e01u           /* fs: offset of the slot of the thread's table of blocks */
#define MAGIC_SCR 0x7e7e7e02u           /* a scratch slot (eax, the return target, a call target) */
#define MAGIC_IDX 0x7e7e7e03u           /* the entry index the stub stores */
#define MAGIC_MOD 0x7e7e7e04u           /* this DLL's entry in the table, in bytes */
#define MODULES 64                      /* entries of a table: substitution DLLs */
static DWORD tls_tab = TLS_OUT_OF_INDEXES, tls_scr, tls_idx;
static uint32_t module_k;               /* this DLL's number (the hook's), 0 without the hook */
static CRITICAL_SECTION lock;
static unsigned long *calls, other_thread, real_calls;
static unsigned char *wanted;           /* SR2SUB_LIST: the entries this run substitutes */
static DWORD first_tid;
static uint8_t *stubs;                  /* one stub of STUB_BYTES bytes per entry, executable */
#define STUB_BYTES 16
static int fault;

/* the blocks are allocated once, at init: an allocation in the middle of
 * the run moves what the game allocates after it, and the attract's demo 4
 * follows that layout (docs/issues.md). A thread past the pool gets its
 * own, logged in sub_threads.txt. */
#define POOL 8
#define BLOCK_BYTES ((sizeof(block) + STACK_BYTES + 0xfffu) & ~0xfffu)
#define TABLE_BYTES (MODULES * 4)
static uint8_t *pool, *tables;
static volatile LONG pool_used, tables_used;

static void *from_pool(uint8_t *base, volatile LONG *used, uint32_t bytes, const char *what)
{
    LONG k = InterlockedIncrement(used) - 1;
    if (k < POOL)
        return base + (SIZE_T)k * bytes;
    diag_append("sub_threads.txt", 0, "thread %lu: %s allocated late (pool of %d used up)\n",
                GetCurrentThreadId(), what, POOL);
    return VirtualAlloc(NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

/* a thread's first entry into this DLL: its block, and its table when it
 * is the thread's first entry into any substitution DLL (the asm calls it
 * on the game's stack, all registers saved) */
block *sr2sub_new_block(void)
{
    uint32_t *tab = TlsGetValue(tls_tab);
    uint8_t *mem = from_pool(pool, &pool_used, BLOCK_BYTES, "block");
    block *b = (block *)mem;
    if (!tab) {
        tab = from_pool(tables, &tables_used, TABLE_BYTES, "table");
        TlsSetValue(tls_tab, tab);
    }
    b->top = (uint32_t)(uintptr_t)(mem + BLOCK_BYTES - 16) & ~15u;
    tab[module_k] = (uint32_t)(uintptr_t)b;
    return b;
}

#define LOAD_BLK "    movl %fs:0x7e7e7e01, %eax\n" "    movl 0x7e7e7e04(%eax), %eax\n"
#define BLK_TO_XMM(r) \
    "    ldmxcsr 52(" r ")\n" \
    "    movups 64(" r "), %xmm0\n" "    movups 80(" r "), %xmm1\n" "    movups 96(" r "), %xmm2\n" \
    "    movups 112(" r "), %xmm3\n" "    movups 128(" r "), %xmm4\n" "    movups 144(" r "), %xmm5\n" \
    "    movups 160(" r "), %xmm6\n" "    movups 176(" r "), %xmm7\n"
#define XMM_TO_BLK(r) \
    "    movups %xmm0, 64(" r ")\n" "    movups %xmm1, 80(" r ")\n" "    movups %xmm2, 96(" r ")\n" \
    "    movups %xmm3, 112(" r ")\n" "    movups %xmm4, 128(" r ")\n" "    movups %xmm5, 144(" r ")\n" \
    "    movups %xmm6, 160(" r ")\n" "    movups %xmm7, 176(" r ")\n" "    stmxcsr 52(" r ")\n"
#define REGS_BUT_EAX_TO_BLK \
    "    movl %ecx, 4(%eax)\n" "    movl %edx, 8(%eax)\n" "    movl %ebx, 12(%eax)\n" "    movl %esi, 16(%eax)\n" \
    "    movl %edi, 20(%eax)\n" "    movl %ebp, 24(%eax)\n" "    movl %esp, 28(%eax)\n"
#define BLK_TO_REGS_BUT_EAX_ESP \
    "    movl 4(%eax), %ecx\n" "    movl 8(%eax), %edx\n" "    movl 12(%eax), %ebx\n" "    movl 16(%eax), %esi\n" \
    "    movl 20(%eax), %edi\n" "    movl 24(%eax), %ebp\n"

/* real -> lifted: a stub stored its index in fs:[IDX] and jumps here; the
 * game's return address is at [esp] */
void sr2sub_common(void);
void sr2sub_run(block *b, uint8_t *img);
/* lifted -> real: sr2sub_real_asm(b, img), target in b->target; img holds the
 * FPU image to load, and gets the one the real code left. A call (b->slot 0)
 * runs the target with esp = g_esp + 4, so its return address goes over the
 * dummy one; a jump (b->slot the jumping function's return slot, PCR-14)
 * keeps esp = g_esp and finds sr2sub_out_ret in that slot, where the real
 * code's own `ret` comes back. */
void sr2sub_real_asm(block *b, uint8_t *img);
extern char sr2sub_asm_begin[], sr2sub_asm_end[], sr2sub_out_ret[];
__asm__(
    ".text\n"
    ".globl _sr2sub_asm_begin\n"
    "_sr2sub_asm_begin:\n"
    ".globl _sr2sub_common\n"
    "_sr2sub_common:\n"
    "    movl %eax, %fs:0x7e7e7e02\n"       /* the game's eax, while eax finds the block */
    "    movl %fs:0x7e7e7e01, %eax\n"       /* the thread's table */
    "    testl %eax, %eax\n"
    "    jz 2f\n"
    "    movl 0x7e7e7e04(%eax), %eax\n"     /* this DLL's block */
    "    testl %eax, %eax\n"
    "    jz 2f\n"
    "1:\n"
    REGS_BUT_EAX_TO_BLK
    "    movl %fs:0x7e7e7e02, %ecx\n"
    "    movl %ecx, 0(%eax)\n"
    "    movl %fs:0x7e7e7e03, %ecx\n"
    "    movl %ecx, 32(%eax)\n"
    "    movl 44(%eax), %esp\n"             /* this thread's private stack */
    "    subl $112, %esp\n"                 /* this entry's FSAVE image */
    "    fnsave (%esp)\n"
    XMM_TO_BLK("%eax")
    "    movl %esp, %ecx\n"
    "    pushl %ecx\n"
    "    pushl %eax\n"
    "    call _sr2sub_run\n"
    "    addl $8, %esp\n"
    LOAD_BLK
    BLK_TO_XMM("%eax")
    "    frstor (%esp)\n"
    "    movl 36(%eax), %ecx\n"             /* the return target, through the scratch slot */
    "    movl %ecx, %fs:0x7e7e7e02\n"
    BLK_TO_REGS_BUT_EAX_ESP
    "    movl 28(%eax), %esp\n"
    "    movl 0(%eax), %eax\n"
    "    jmp *%fs:0x7e7e7e02\n"
    "2:\n"                                 /* the thread's first entry: its block */
    "    pushal\n"
    "    call _sr2sub_new_block\n"
    "    popal\n"
    LOAD_BLK
    "    jmp 1b\n"
    "\n"
    ".globl _sr2sub_real_asm\n"
    "_sr2sub_real_asm:\n"
    "    pushl %ebp\n"
    "    pushl %ebx\n"
    "    pushl %esi\n"
    "    pushl %edi\n"
    "    movl 20(%esp), %eax\n"             /* b */
    "    movl 24(%esp), %edx\n"             /* img */
    "    pushl %edx\n"
    "    frstor (%edx)\n"
    BLK_TO_XMM("%eax")
    "    pushl 44(%eax)\n"                  /* a nested entry starts below these frames */
    "    leal -256(%esp), %ecx\n"
    "    andl $-16, %ecx\n"
    "    movl %ecx, 44(%eax)\n"
    "    pushl 48(%eax)\n"
    "    movl %esp, 48(%eax)\n"
    "    movl 40(%eax), %ecx\n"             /* the target, through the scratch slot */
    "    movl %ecx, %fs:0x7e7e7e02\n"
    "    movl 28(%eax), %esp\n"
    "    cmpl $0, 56(%eax)\n"
    "    jne 5f\n"
    "    addl $4, %esp\n"                   /* the call's return address goes over the dummy one */
    BLK_TO_REGS_BUT_EAX_ESP
    "    movl 0(%eax), %eax\n"
    "    call *%fs:0x7e7e7e02\n"
    ".globl _sr2sub_out_ret\n"
    "_sr2sub_out_ret:\n"                   /* a call's return, or a jump's `ret` through its slot */
    "    movl %eax, %fs:0x7e7e7e02\n"
    LOAD_BLK
    REGS_BUT_EAX_TO_BLK
    "    movl %fs:0x7e7e7e02, %ecx\n"
    "    movl %ecx, 0(%eax)\n"
    "    movl 48(%eax), %esp\n"
    "    popl 48(%eax)\n"
    "    popl 44(%eax)\n"
    XMM_TO_BLK("%eax")
    "    popl %edx\n"
    "    fnsave (%edx)\n"
    "    popl %edi\n"
    "    popl %esi\n"
    "    popl %ebx\n"
    "    popl %ebp\n"
    "    ret\n"
    "5:\n"                                 /* a jump: esp as it is, the slot holds _sr2sub_out_ret */
    BLK_TO_REGS_BUT_EAX_ESP
    "    movl 0(%eax), %eax\n"
    "    jmp *%fs:0x7e7e7e02\n"
    ".globl _sr2sub_asm_end\n"
    "_sr2sub_asm_end:\n");

/* the asm's magic fs: offsets -> this DLL's TLS slots (once, at init) */
static int patch_magics(void)
{
    uint8_t *p;
    DWORD old;
    uint32_t want[4] = {MAGIC_TAB, MAGIC_SCR, MAGIC_IDX, MAGIC_MOD}, slot[4];
    DWORD idx[3] = {tls_tab, tls_scr, tls_idx};
    int k, n = 0;
    for (k = 0; k < 3; k++) {
        if (idx[k] >= 64)                               /* only the TEB's own 64 slots are at fs:[0xE10] */
            return 0;
        slot[k] = 0xE10u + 4 * idx[k];
    }
    slot[3] = 4 * module_k;
    VirtualProtect(sr2sub_asm_begin, (SIZE_T)(sr2sub_asm_end - sr2sub_asm_begin), PAGE_EXECUTE_READWRITE, &old);
    for (p = (uint8_t *)sr2sub_asm_begin; p + 4 <= (uint8_t *)sr2sub_asm_end; p++)
        for (k = 0; k < 4; k++)
            if (!memcmp(p, &want[k], 4)) {
                memcpy(p, &slot[k], 4);
                n++;
            }
    VirtualProtect(sr2sub_asm_begin, (SIZE_T)(sr2sub_asm_end - sr2sub_asm_begin), old, &old);
    FlushInstructionCache(GetCurrentProcess(), sr2sub_asm_begin, (SIZE_T)(sr2sub_asm_end - sr2sub_asm_begin));
    return n;
}

static block *cur_block(void)
{
    uint32_t *tab = TlsGetValue(tls_tab);
    return tab ? (block *)(uintptr_t)tab[module_k] : NULL;
}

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

static void regs_to_g(const block *b)
{
    g_eax = b->eax; g_ecx = b->ecx; g_edx = b->edx; g_ebx = b->ebx;
    g_esi = b->esi; g_edi = b->edi; g_ebp = b->ebp; g_esp = b->esp;
    memcpy(g_xmm, b->xmm, sizeof g_xmm);
    g_mxcsr = b->mxcsr;
}

static void g_to_regs(block *b)
{
    b->eax = g_eax; b->ecx = g_ecx; b->edx = g_edx; b->ebx = g_ebx;
    b->esi = g_esi; b->edi = g_edi; b->ebp = g_ebp; b->esp = g_esp;
    memcpy(b->xmm, g_xmm, sizeof b->xmm);
    b->mxcsr = g_mxcsr;
}

/* an entry from real code (the asm saved the registers in b), under the lock */
void sr2sub_run(block *b, uint8_t *img)
{
    uint32_t i = b->idx, ret;
    int depth;
    EnterCriticalSection(&lock);
    regs_to_g(b);
    /* kept here, not in the block, until the exit: a nested entry on this
     * thread (lifted -> real -> lifted) writes the block's own */
    ret = *(volatile uint32_t *)(uintptr_t)g_esp;
    calls[i]++;
    diag_enter((int)i, ret, g_esp);
    if (!first_tid)
        first_tid = GetCurrentThreadId();
    else if (GetCurrentThreadId() != first_tid)
        other_thread++;                 /* information: entries from other threads */
    depth = fpu_in(img);
    __asm__ volatile("movl %%fs:0x18, %0" : "=r"(g_fs_base));    /* this thread's TEB */
    diag_fpu("enter", SR2SUB_ROOTS[i].addr);
    SR2SUB_ROOTS[i].fn();
    if (fault)
        g_eax += 1;
    diag_fpu("exit", SR2SUB_ROOTS[i].addr);
    fpu_out(img, depth);
    g_to_regs(b);
    b->ret = ret;
    LeaveCriticalSection(&lock);
}

/* lifted -> real: the target runs as the machine code it is; the lock is
 * released meanwhile (another thread may run lifted code, or this one again
 * through a nested entry) */
static void out_real(uint32_t target, uint32_t slot)
{
    uint8_t img[108] __attribute__((aligned(16)));
    block *b = cur_block();
    real_calls++;
    diag_out(target);
    __asm__ volatile("fnsave %0" : "=m"(img));  /* an empty FPU of this state: the template */
    diag_fpu("out", target);
    fpu_out(img, 0);
    if (b->site_depth < MAX_DEPTH)
        b->site[b->site_depth] = g_call_site;
    b->site_depth++;
    g_call_site = 0;                    /* set again by the next call: a jump leaves it 0 */
    g_to_regs(b);
    b->target = target;
    b->slot = slot;
    if (slot)                           /* a jump: the real code's `ret` comes back to the bridge */
        *(volatile uint32_t *)(uintptr_t)slot = (uint32_t)(uintptr_t)sr2sub_out_ret;
    LeaveCriticalSection(&lock);
    sr2sub_real_asm(b, img);
    EnterCriticalSection(&lock);
    b->slot = 0;
    regs_to_g(b);
    b->site_depth--;
    fpu_in(img);
    __asm__ volatile("movl %%fs:0x18, %0" : "=r"(g_fs_base));
    diag_fpu("back", target);
}

void sr2sub_call_real(uint32_t target)
{
    out_real(target, 0);
}

/* calls through a pointer: a function of this DLL, else the real code */
static uint32_t icall_va, icall_slot;

/* an indirect call (slot 0), or a jump out of the lifted function whose
 * return slot is icall_slot (PCR-14) */
static void real_icall(void)
{
    out_real(icall_va, icall_slot);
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

/* the switch: lifted when that entry is on, real otherwise. A pointer read
 * from memory into the module is where the module is: back to preferred */
recomp_func_t recomp_lookup(uint32_t va)
{
    int i;
    if (va - *SR2SUB_BASE < SR2SUB_SIZE)
        va = va - *SR2SUB_BASE + SR2SUB_PREFERRED;
    i = root_index(va);
    return i < 0 ? NULL : SR2SUB_ROOTS[i].fn;
}

/* a call through a pointer that no lifted body takes: real code (an import,
 * DLL code, exe code not lifted: the last two logged by sub_diag.c) */
recomp_func_t recomp_lookup_import(uint32_t va)
{
    /* a constant target of the lift (a tail jump, get-EIP's) is a preferred
     * address: where the module is now */
    if (*SR2SUB_BASE != SR2SUB_PREFERRED && va - SR2SUB_PREFERRED < SR2SUB_SIZE)
        va = SR2SUB_AT(va);
    diag_unlifted(va);
    icall_va = va;                      /* read at once by real_icall, the lock still held */
    icall_slot = g_jump_slot;
    return real_icall;
}

uint32_t g_icall_trace[ICALL_TRACE_SIZE], g_icall_from[ICALL_TRACE_SIZE], g_icall_trace_idx, g_icall_count;

/* SR2SUB_LIST=<file>: one entry per line (# comments), the entries this run
 * substitutes: `0x<addr>` for the exe, `<Module.dll> 0x<addr>` for a DLL
 * (preferred address); each substitution DLL takes its module's lines.
 * run.py always sets it. Read with ReadFile into VirtualAlloc'd memory. */
static void read_list(void)
{
    char path[MAX_PATH], *text, *line, *next;
    HANDLE h;
    DWORD size, got;
    int i;
    if (!GetEnvironmentVariableA("SR2SUB_LIST", path, sizeof path)) {
        for (i = 0; i < SR2SUB_NROOTS; i++)
            wanted[i] = 1;
        return;
    }
    h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    size = GetFileSize(h, NULL);
    text = diag_zalloc(size + 1);
    if (text && ReadFile(h, text, size, &got, NULL))
        for (line = text; line && *line; line = next) {
            char *hash;
            next = strchr(line, '\n');
            if (next)
                *next++ = 0;
            if ((hash = strchr(line, '#')))
                *hash = 0;
            if (strspn(line, " \t\r") == strlen(line))
                continue;
            line += strspn(line, " \t");
            if (line[0] != '0' || (line[1] | 0x20) != 'x') {        /* a module's line */
                size_t n = strcspn(line, " \t");
                if (!SR2SUB_MODULE[0] || n != strlen(SR2SUB_MODULE) || _strnicmp(line, SR2SUB_MODULE, n))
                    continue;
                line += n;
            } else if (SR2SUB_MODULE[0])
                continue;                                         /* an exe line, not ours */
            if ((i = root_index((uint32_t)strtoul(line, NULL, 0))) >= 0)
                wanted[i] = 1;
        }
    CloseHandle(h);
    if (text)
        VirtualFree(text, 0, MEM_RELEASE);
}

static int init(void)
{
    int i;
    if (stubs)
        return 1;
    if (tls_tab == TLS_OUT_OF_INDEXES) {        /* no hook (bridge_test): this DLL's own */
        tls_tab = TlsAlloc();
        tls_scr = TlsAlloc();
        tls_idx = TlsAlloc();
    }
    InitializeCriticalSection(&lock);
    if (module_k >= MODULES || !patch_magics())
        return 0;
    pool = VirtualAlloc(NULL, POOL * (BLOCK_BYTES + TABLE_BYTES), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!pool)
        return 0;
    tables = pool + POOL * BLOCK_BYTES;
    stubs = VirtualAlloc(NULL, (SIZE_T)SR2SUB_NROOTS * STUB_BYTES + 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    calls = diag_zalloc((uint32_t)(SR2SUB_NROOTS + 1) * sizeof *calls);
    wanted = diag_zalloc((uint32_t)SR2SUB_NROOTS + 1);
    if (!stubs || !calls || !wanted)
        return 0;
    for (i = 0; i < SR2SUB_NROOTS; i++) {
        uint8_t *t = stubs + i * STUB_BYTES;
        uint32_t idx_slot = 0xE10u + 4 * tls_idx, k = (uint32_t)i;
        uint32_t rel = (uint32_t)(uintptr_t)sr2sub_common - (uint32_t)(uintptr_t)(t + 16);
        t[0] = 0x64; t[1] = 0xc7; t[2] = 0x05;  /* mov dword fs:[idx slot], i */
        memcpy(t + 3, &idx_slot, 4);
        memcpy(t + 7, &k, 4);
        t[11] = 0xe9;                           /* jmp sr2sub_common */
        memcpy(t + 12, &rel, 4);
        sr2sub_on[i] = (unsigned char)SR2SUB_ROOTS[i].always_on;
    }
    read_list();
    __asm__ volatile("movw %%cs, %0; movw %%ds, %1; movw %%es, %2; movw %%fs, %3; movw %%gs, %4; movw %%ss, %5"
                     : "=m"(g_seg_cs), "=m"(g_seg_ds), "=m"(g_seg_es), "=m"(g_seg_fs), "=m"(g_seg_gs), "=m"(g_seg_ss));
    diag_init(stubs, STUB_BYTES);
    {
        char buf[8];
        fault = GetEnvironmentVariableA("SR2SUB_FAULT", buf, sizeof buf) && buf[0] == '1';
    }
    return 1;
}

/* ---- exports, for the hook ---- */
__declspec(dllexport) int sr2sub_count(void)
{
    return init() ? SR2SUB_NROOTS : 0;
}

/* entry i where it is now (the module's base applied) */
__declspec(dllexport) uint32_t sr2sub_addr(int i)
{
    return i >= 0 && i < SR2SUB_NROOTS ? SR2SUB_AT(SR2SUB_ROOTS[i].addr) : 0;
}

/* the module this DLL substitutes ("" = the exe) */
__declspec(dllexport) const char *sr2sub_module(void)
{
    return SR2SUB_MODULE;
}

/* the TLS slots every substitution DLL shares and this DLL's number (the
 * hook, before any other call: the slots are patched into the asm at init) */
__declspec(dllexport) void sr2sub_set_slots(DWORD tab, DWORD scr, DWORD idx, int k)
{
    if (stubs)
        return;
    tls_tab = tab;
    tls_scr = scr;
    tls_idx = idx;
    module_k = (uint32_t)k;
}

/* the game loaded the module at base: its lifted code addresses it there */
__declspec(dllexport) void sr2sub_set_base(uint32_t base)
{
    *SR2SUB_BASE = base;
    diag_set_base(base);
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
    block *b = tls_tab == TLS_OUT_OF_INDEXES ? NULL : cur_block();     /* this thread's calls out */
    if (!b || b->site_depth <= 0 || b->site_depth > MAX_DEPTH || !VirtualQuery((void *)(uintptr_t)ret, &mi, sizeof mi) ||
        mi.AllocationBase != base)
        return ret;
    ret = b->site[b->site_depth - 1];   /* a preferred address of the module: where it is now */
    return ret - SR2SUB_PREFERRED < SR2SUB_SIZE ? SR2SUB_AT(ret) : ret;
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
