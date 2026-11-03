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
 * SR2_GAME_HLE_CHECK: each call checked against the lifted code (hle_common.h). */
#include "hle_common.h"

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

    const double px = hle_f(p), pz = hle_f(p + 8);
    uint32_t eax = 0, ecx = p, edx = g_edx;
    hle_x87_clear_from(3);                          /* 0x478350 goes five deep */
    {
        const double dx = hle_f(node + 0x40) - px, dz = hle_f(node + 0x48) - pz, r = hle_f(node + 0x4c);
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
        const double ax = hle_f(a), az = hle_f(a + 8), bx = hle_f(b), bz = hle_f(b + 8), cx = hle_f(c), cz = hle_f(c + 8);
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
            hle_flags_test(1);
            goto out;
        }
        tri += 0x20;
        MEM32(fp - 0x10) = --left;
        if (!left)
            break;
    }
none:
    eax = 0;
    hle_flags_test(0);
out:
    g_eax = eax, g_ecx = ecx, g_edx = edx;      /* ebx, esi, edi, ebp popped back unchanged */
    g_esp = sp + 4;
    return 1;
}

static const hle_entry hle_table[] = {
    {0x00478390u, hle_478390, sub_00478390},
};

HLE_DISPATCH(sr2_hle_exe, "exe")
