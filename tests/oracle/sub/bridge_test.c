/* bridge_test.c — the sr2sub bridge without the game (recomp-tests.md: a
 * bug class seen at level 3 gets a test at the lowest level that sees it).
 * Built with sub_rt.c into bridge_test.exe and run under Wine:
 *
 *     make -C tests/oracle/sub test
 *
 * A real caller (asm) leaves values on the x87 stack and calls a "lifted"
 * function through its bridge entry, as the game calls a substituted one.
 * The lifted function (written here the way pcrecomp writes them) pushes
 * a value and calls a real function (asm), which records the x87 stack it
 * receives and returns a float in st0. Checked: what the real callee sees,
 * and what the caller finds on its stack when the call returns. */
#define RECOMP_GENERATED_CODE
#define RECOMP_TRACK_CALL_SITES
#include "recomp_types.h"
#include "sr2sub.h"
#include <stdio.h>
#include <windows.h>

double seen[8];                         /* the stack the real callee received, st0 first */
int seen_depth;
double back[8];                         /* the caller's stack after the call */
int back_depth;
const float SEVEN = 7.0f;            /* read by the asm (a global symbol) */
uint32_t entry_addr;                    /* the bridge entry of the lifted function */

/* real callee: stores its x87 stack (depth from the tag word), returns 7.0 in st0 */
void real_callee(void);
/* real caller: st = [2.0, 1.0], calls the bridge entry, stores what it finds */
void real_caller(void);
__asm__(
    ".text\n"
    ".globl _real_callee\n"
    "_real_callee:\n"
    "    subl $112, %esp\n"
    "    fnsave (%esp)\n"               /* its own state, read below in C */
    "    pushl %esp\n"
    "    call _record_seen\n"
    "    addl $4, %esp\n"
    "    frstor (%esp)\n"
    "    addl $112, %esp\n"
    "    flds _SEVEN\n"
    "    ret\n"
    ".globl _real_caller\n"
    "_real_caller:\n"
    "    fld1\n"
    "    fld1\n"
    "    fadd %st(0), %st(0)\n"         /* st = [2.0, 1.0] */
    "    call *_entry_addr\n"
    "    subl $112, %esp\n"
    "    fnsave (%esp)\n"
    "    pushl %esp\n"
    "    call _record_back\n"
    "    addl $116, %esp\n"             /* the stack is left empty by fnsave */
    "    ret\n");

static int fsave_stack(const uint8_t *img, double *out)
{
    uint16_t sw = (uint16_t)(img[4] | img[5] << 8), tw = (uint16_t)(img[8] | img[9] << 8);
    int top = sw >> 11 & 7, i;
    for (i = 0; i < 8 && (tw >> 2 * ((top + i) & 7) & 3) != 3; i++) {
        long double v;
        memcpy(&v, img + 28 + 10 * i, 10);
        out[i] = (double)v;
    }
    return i;
}

void record_seen(const uint8_t *img) { seen_depth = fsave_stack(img, seen); }
void record_back(const uint8_t *img) { back_depth = fsave_stack(img, back); }

/* the lifted function: push 3.0, call the real callee, store its result
 * (pop), return with 3.0 on top, as pcrecomp's code does it */
void sub_00010000(void);
void sub_REAL(void) { sr2sub_call_real((uint32_t)(uintptr_t)real_callee); }
float stored;
void sub_00010000(void)
{
    uint32_t _cf = 0, _flag_a = 0, _flag_b = 0, _flag_k = FK_NONE;
    RECOMP_ENTER(0x00010000u);
    fp_push(3.0);
    RECOMP_CALL_SITE(0x00010005u);
    RECOMP_CALL(sub_REAL);
    RECOMP_FLAGS_IN();
    { float _v = (float)fp_pop(); stored = _v; }
    RECOMP_FLAGS_OUT(); esp += 4; return;
}

/* threads: f(x) = (x + 1) * 2, the + 1 made by real code that yields
 * (Sleep(0)) so the threads interleave inside the bridge */
int __cdecl slow_add1(int x)
{
    Sleep(0);
    return x + 1;
}
void sub_REAL2(void) { sr2sub_call_real((uint32_t)(uintptr_t)slow_add1); }
void sub_00020000(void)
{
    uint32_t _cf = 0, _flag_a = 0, _flag_b = 0, _flag_k = FK_NONE;
    RECOMP_ENTER(0x00020000u);
    eax = MEM32(esp + 4);
    PUSH32(esp, eax);
    RECOMP_CALL_SITE(0x00020005u);
    RECOMP_CALL(sub_REAL2);
    RECOMP_FLAGS_IN();
    esp = esp + 4;
    eax = eax * 2;
    RECOMP_FLAGS_OUT(); esp += 4; return;
}

/* nested entry from another return address: h(x) = (twice(x) + 1) * 2,
 * the inner twice entered from real code inside h's call out; the outer
 * entry must still return to its own caller */
static int (__cdecl *twice)(int);
int __cdecl nest_add1(int x)
{
    return twice(x) + 1;
}
void sub_REAL3(void) { sr2sub_call_real((uint32_t)(uintptr_t)nest_add1); }
void sub_00030000(void)
{
    uint32_t _cf = 0, _flag_a = 0, _flag_b = 0, _flag_k = FK_NONE;
    RECOMP_ENTER(0x00030000u);
    eax = MEM32(esp + 4);
    PUSH32(esp, eax);
    RECOMP_CALL_SITE(0x00030005u);
    RECOMP_CALL(sub_REAL3);
    RECOMP_FLAGS_IN();
    esp = esp + 4;
    eax = eax * 2;
    RECOMP_FLAGS_OUT(); esp += 4; return;
}

/* a jump out (PCR-14), the form of sr2-patcher's position-independent
 * code in MGameD3D: the lifted function pushes esi, then jumps to real code
 * that pops it and returns with `ret 4`. j(x) = x + 100, stdcall; k(x) =
 * j(x) * 2 calls j from lifted code (the dummy return address in j's slot) */
int __stdcall tail_real(int x);
__asm__(".text\n"
        "_tail_real@4:\n"
        "    popl %esi\n"
        "    movl 4(%esp), %eax\n"
        "    addl $100, %eax\n"
        "    ret $4\n");
void sub_00040000(void)
{
    uint32_t _cf = 0, _flag_a = 0, _flag_b = 0, _flag_k = FK_NONE;
    RECOMP_ENTER(0x00040000u);
    uint32_t _ret_slot = esp; (void)_ret_slot;
    PUSH32(esp, esi);
    esi = 0x5151u;                      /* clobbered here, restored by the real pop */
    RECOMP_FLAGS_OUT();
    RECOMP_ITAIL((uint32_t)(uintptr_t)tail_real); return;
}
void sub_00050000(void)
{
    uint32_t _cf = 0, _flag_a = 0, _flag_b = 0, _flag_k = FK_NONE;
    RECOMP_ENTER(0x00050000u);
    eax = MEM32(esp + 4);
    PUSH32(esp, eax);
    RECOMP_CALL_SITE(0x00050005u);
    RECOMP_CALL(sub_00040000);
    RECOMP_FLAGS_IN();
    eax = eax * 2;
    RECOMP_FLAGS_OUT(); esp += 8; return;     /* ret 4 */
}

const sr2sub_root SR2SUB_ROOTS[] = {{0x00010000u, sub_00010000, 0}, {0x00020000u, sub_00020000, 0},
                                    {0x00030000u, sub_00030000, 0}, {0x00040000u, sub_00040000, 0},
                                    {0x00050000u, sub_00050000, 0}};
const int SR2SUB_NROOTS = 5;
unsigned char sr2sub_on[5];
unsigned char sr2sub_hit[5];
const char SR2SUB_MODULE[] = "";
const uint32_t SR2SUB_PREFERRED = 0x00400000u, SR2SUB_SIZE = 0x00100000u;
uint32_t BASE_exe = 0x00400000u;
uint32_t *const SR2SUB_BASE = &BASE_exe;

void *sr2sub_entry(int i);
int sr2sub_count(void);
void sr2sub_set_slots(DWORD tab, DWORD scr, DWORD idx, int k);
#define MODULE_K 5                      /* as if the hook's sixth substitution DLL */

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static volatile LONG thread_errors;

static DWORD WINAPI worker(void *arg)
{
    int base = (int)(uintptr_t)arg * 100000, i;
    for (i = 0; i < 2000; i++)
        if (twice(base + i) != (base + i + 1) * 2)
            InterlockedIncrement(&thread_errors);
    return 0;
}

int main(void)
{
    /* the slots the hook would share, handed over before init */
    DWORD tab = TlsAlloc(), scr = TlsAlloc(), idx = TlsAlloc();
    sr2sub_set_slots(tab, scr, idx, MODULE_K);
    sr2sub_count();                     /* init: stubs, private stack */
    entry_addr = (uint32_t)(uintptr_t)sr2sub_entry(0);
    real_caller();
    printf("real callee saw depth %d:", seen_depth);
    for (int i = 0; i < seen_depth; i++)
        printf(" %g", seen[i]);
    printf("\ncaller found depth %d:", back_depth);
    for (int i = 0; i < back_depth; i++)
        printf(" %g", back[i]);
    printf("\n");
    CHECK(seen_depth == 3 && seen[0] == 3.0 && seen[1] == 2.0 && seen[2] == 1.0);
    CHECK(stored == 7.0f);
    CHECK(back_depth == 3 && back[0] == 3.0 && back[1] == 2.0 && back[2] == 1.0);
    twice = (int (__cdecl *)(int))sr2sub_entry(1);
    {
        int (__cdecl *h)(int) = (int (__cdecl *)(int))sr2sub_entry(2);
        int r = h(5);
        printf("nested entry from another return address: h(5) = %d\n", r);
        CHECK(r == 26);
    }
    {
        int (__stdcall *j)(int) = (int (__stdcall *)(int))sr2sub_entry(3);
        int (__stdcall *k)(int) = (int (__stdcall *)(int))sr2sub_entry(4);
        int rj, rk;
        uint32_t esi_before, esi_after;
        __asm__ volatile("movl %%esi, %0" : "=r"(esi_before));
        rj = j(5);
        rk = k(5);
        __asm__ volatile("movl %%esi, %0" : "=r"(esi_after));
        printf("jump out to real code: j(5) = %d (from real), k(5) = %d (from lifted), esi %s\n",
               rj, rk, esi_before == esi_after ? "kept" : "LOST");
        CHECK(rj == 105 && rk == 210 && esi_before == esi_after);
    }
    /* four threads through the same lifted function at once */
    {
        HANDLE th[4];
        int k;
        for (k = 0; k < 4; k++)
            th[k] = CreateThread(NULL, 0, worker, (void *)(uintptr_t)k, 0, NULL);
        WaitForMultipleObjects(4, th, TRUE, INFINITE);
        printf("4 threads x 2000 calls: %ld wrong results\n", (long)thread_errors);
        CHECK(thread_errors == 0);
    }
    {
        uint32_t *t = TlsGetValue(tab);
        printf("this thread's table: entry %d %s\n", MODULE_K, t && t[MODULE_K] ? "set" : "missing");
        CHECK(t && t[MODULE_K] && !t[0]);
    }
    printf("%s (%d failure(s))\n", failures ? "FAILED" : "ok", failures);
    return failures != 0;
}
