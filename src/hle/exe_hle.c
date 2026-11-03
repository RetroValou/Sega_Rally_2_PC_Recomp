/* exe_hle.c — the exe's hot routines run natively (game_hle.h; rules.md
 * « Game HLE »; the list, what each computes and its proofs: README.md).
 * Written from what each routine computes, observed in our analysis; no
 * instruction of the game is copied here, only addresses and offsets.
 *
 * Every routine leaves the machine as its lifted code does: the registers,
 * the flags (pcrecomp's lazy flags as the last instruction left them), the
 * guest memory it writes (its frame, its callees' frames, its arguments'
 * slots) and the x87 window. The x87 arithmetic is the lifted code's: `double`
 * operations in the same order (rules.md « Floating point »), so the results
 * are the same bits.
 *
 * SR2_GAME_HLE_CHECK (a test build): each call runs the routine natively, puts
 * the machine back, runs the lifted code, and compares everything; the lifted
 * result is kept, mismatches are counted and the first ones printed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_types.h"
#include "game_hle.h"

static inline double F(uint32_t a)            /* a guest float, as fld dword loads it */
{
    float f;
    memcpy(&f, (const void *)ADDR(a), 4);
    return (double)f;
}

/* an x87 pop of the lifted code zeroes the slot that becomes st(7): a routine
 * that went `depth` deep and came back balanced left st(8 - depth)..st(7) zero */
static inline void x87_clear_from(int first)
{
    for (int i = first; i < 8; i++)
        g_st[i] = 0.0, g_st_i64[i] = 0;
}

static inline void flags_test(uint32_t v)       /* test r, r / xor r, r */
{
    g_flag_k = FK_TEST, g_flag_a = v, g_flag_b = v, g_flag_cf = 0;
}

/* exe:0x478390 (node, point) -> the node's first triangle holding the point
 * on the x/z plane, or 0. 28.75 % of a race on the console (2026-11-02), 31
 * calls a step. First 0x478350 (node, point): the point within the node's
 * circle (centre +0x40/+0x48, radius +0x4c). Then the node's triangles (count
 * +0x3c, array +0x38 of 32-byte entries: a vertex base, a pointer to three
 * 16-bit indices of 32-byte vertices, x at +0, z at +8), three edge tests
 * each. Its frame: ebp-0x10 the triangles left, -0xc the last verdict, -8/-4
 * and the first argument's slot the last triangle's three vertices. */
static int hle_478390(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)            /* a return address of the guest: the lifted code */
        return 0;
    const uint32_t node = MEM32(sp + 4), p = MEM32(sp + 8), fp = sp - 4;
    MEM32(fp) = g_ebp;                          /* push ebp; sub esp, 0x10; push ebx, esi, edi */
    MEM32(fp - 0x14) = g_ebx;
    MEM32(fp - 0x18) = g_esi;
    MEM32(fp - 0x1c) = g_edi;
    MEM32(fp - 0x20) = p;                       /* 0x478350's arguments and return address */
    MEM32(fp - 0x24) = node;
    MEM32(fp - 0x28) = RECOMP_RETADDR;
    RECOMP_CALL_SITE(0x004783A6u);

    const double px = F(p), pz = F(p + 8);
    uint32_t eax = 0, ecx = p, edx = g_edx;
    x87_clear_from(3);                          /* 0x478350 goes five deep */
    {
        const double dx = F(node + 0x40) - px, dz = F(node + 0x48) - pz, r = F(node + 0x4c);
        const double s = dz * dz + dx * dx, rr = r * r;
        if (rr < s || rr != rr || s != s)       /* fcompp's C0: below, or unordered */
            goto none;
    }
    uint32_t left = MEM32(node + 0x3c);
    MEM32(fp - 0x10) = left;
    if (!left)
        goto none;
    uint32_t tri = MEM32(node + 0x38);
    edx = p;
    for (;;) {
        const uint32_t idx = MEM32(tri + 4), base = MEM32(tri);
        const uint32_t a = ((uint32_t)MEM16(idx) << 5) + base;
        const uint32_t b = ((uint32_t)MEM16(idx + 2) << 5) + base;
        const uint32_t c = ((uint32_t)MEM16(idx + 4) << 5) + base;
        MEM32(fp - 8) = a, MEM32(fp - 4) = b, MEM32(fp + 8) = c;
        ecx = c;
        const double ax = F(a), az = F(a + 8), bx = F(b), bz = F(b + 8), cx = F(c), cz = F(c + 8);
        uint32_t in = 1;
        /* first edge: on, or left of, A->B (also unordered) */
        if ((bz - az) * (ax - px) > (bx - ax) * (az - pz))
            in = 0;
        else if (!((ax - px) * (cz - az) >= (az - pz) * (cx - ax)))
            in = 0;
        else if (!((bz - pz) * (cx - bx) >= (bx - px) * (cz - bz)))
            in = 0;
        MEM32(fp - 0xc) = in;
        if (in) {
            eax = tri;
            flags_test(1);
            goto out;
        }
        tri += 0x20;
        MEM32(fp - 0x10) = --left;
        if (!left)
            break;
    }
none:
    eax = 0;
    flags_test(0);
out:
    g_eax = eax, g_ecx = ecx, g_edx = edx;      /* ebx, esi, edi, ebp popped back unchanged */
    g_esp = sp + 4;
    return 1;
}

#ifndef SR2_GAME_HLE_CHECK
int sr2_hle_exe(uint32_t va)
{
    switch (va) {
    case 0x00478390u: return hle_478390();
    }
    return 0;
}
#else
/* ---- the check build: the routine natively, then its lifted code, compared ---- */
#include "recomp_funcs.h"

typedef struct {
    uint32_t r[8], fk, fa, fb, fcf;
    int top;
    double st[8];
    int64_t si[8];
    uint8_t mem[0x40];                          /* [esp - 0x30, esp + 0x10): the frames and arguments */
} machine;

static void save(machine *m, uint32_t sp)
{
    uint32_t r[8] = {g_eax, g_ecx, g_edx, g_ebx, g_esp, g_esi, g_edi, g_ebp};
    memcpy(m->r, r, sizeof r);
    m->fk = g_flag_k, m->fa = g_flag_a, m->fb = g_flag_b, m->fcf = g_flag_cf;
    m->top = g_fp_top;
    for (int i = 0; i < 8; i++)
        m->st[i] = g_st[i], m->si[i] = g_st_i64[i];
    memcpy(m->mem, (const void *)ADDR(sp - 0x30), sizeof m->mem);
}

static void load(const machine *m, uint32_t sp)
{
    g_eax = m->r[0], g_ecx = m->r[1], g_edx = m->r[2], g_ebx = m->r[3];
    g_esp = m->r[4], g_esi = m->r[5], g_edi = m->r[6], g_ebp = m->r[7];
    g_flag_k = m->fk, g_flag_a = m->fa, g_flag_b = m->fb, g_flag_cf = m->fcf;
    g_fp_top = m->top;
    for (int i = 0; i < 8; i++)
        g_st[i] = m->st[i], g_st_i64[i] = m->si[i];
    memcpy((void *)ADDR(sp - 0x30), m->mem, sizeof m->mem);
}

static int busy;
static uint64_t n_calls, n_declined, n_bad;

static void report(void)
{
    fprintf(stderr, "[hle] exe check: %llu calls, %llu declined, %llu differ\n", (unsigned long long)n_calls,
            (unsigned long long)n_declined, (unsigned long long)n_bad);
}

static void differ(uint32_t va, const machine *h, const machine *l)
{
    if (++n_bad > 10)
        return;
    static const char *rn[8] = {"eax", "ecx", "edx", "ebx", "esp", "esi", "edi", "ebp"};
    fprintf(stderr, "[hle] 0x%08x differs:", va);
    for (int i = 0; i < 8; i++)
        if (h->r[i] != l->r[i])
            fprintf(stderr, " %s %08x/%08x", rn[i], h->r[i], l->r[i]);
    if (h->fk != l->fk || h->fa != l->fa || h->fb != l->fb || h->fcf != l->fcf)
        fprintf(stderr, " flags %x,%x,%x,%x/%x,%x,%x,%x", h->fk, h->fa, h->fb, h->fcf, l->fk, l->fa, l->fb, l->fcf);
    if (h->top != l->top)
        fprintf(stderr, " top %d/%d", h->top, l->top);
    for (int i = 0; i < 8; i++)
        if (memcmp(&h->st[i], &l->st[i], 8) || h->si[i] != l->si[i])
            fprintf(stderr, " st%d", i);
    for (int i = 0; i < (int)sizeof h->mem; i += 4)
        if (memcmp(h->mem + i, l->mem + i, 4))
            fprintf(stderr, " [esp%+d]", i - 0x30);
    fprintf(stderr, "\n");
}

int sr2_hle_exe(uint32_t va)
{
    if (busy)
        return 0;
    void (*lifted)(void) = 0;
    int (*native)(void) = 0;
    switch (va) {
    case 0x00478390u: lifted = sub_00478390, native = hle_478390; break;
    default: return 0;
    }
    ++n_calls;
    if (!(n_calls & (n_calls - 1)) || !(n_calls & 0xfffff))   /* the game ends in _exit: no atexit */
        report();
    const uint32_t sp = g_esp;
    machine in, h, l;
    save(&in, sp);
    if (!native()) {
        n_declined++;
        load(&in, sp);
        return 0;
    }
    save(&h, sp);
    load(&in, sp);
    busy = 1;
    lifted();
    busy = 0;
    save(&l, sp);
    if (memcmp(h.r, l.r, sizeof h.r) || h.fk != l.fk || h.fa != l.fa || h.fb != l.fb || h.fcf != l.fcf ||
        h.top != l.top || memcmp(h.st, l.st, sizeof h.st) || memcmp(h.si, l.si, sizeof h.si) ||
        memcmp(h.mem, l.mem, sizeof h.mem))
        differ(va, &h, &l), report();
    return 1;                                   /* the lifted code's state is kept */
}
#endif
