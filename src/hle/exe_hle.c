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
#include <math.h>
#include "hle_common.h"
#include "gfx_native.h"
#include "work.h"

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

/* exe:0x477700 (out, triangle, point): the triangle's unit normal and the
 * point's height over its plane. The triangle (three vertex pointers A, B, C,
 * x/y/z floats) gives n = (B - A) x (A - C) with two of A - C's components
 * rounded to float in its frame; n stored at out+0xc..0x14, normalised by
 * 0x479bd0 (sqrt of the float |n|²) as 1.0/|n| (the float at 0x495314), turned
 * upwards when its y is below 0x4952f4's float and set to (0, 1, 0) when its y
 * is above 1.0; out+8 = ((A - P).z n.z + (A - P).x n.x) / n.y + (A - P).y.
 * 35 calls a step. ret 0xc. The x87 code goes six deep: st(2)..st(7) zeroed. */
static int hle_477700(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t out = MEM32(sp + 4), tri = MEM32(sp + 8), pt = MEM32(sp + 0xc);
    const uint32_t a = MEM32(tri), b = MEM32(tri + 4), c = MEM32(tri + 8);
    MEM32(sp - 0x14) = g_esi;                   /* sub esp, 0x10; push esi, edi, ecx */
    MEM32(sp - 0x18) = g_edi;
    const double u0 = hle_f(b) - hle_f(a), u1 = hle_f(b + 4) - hle_f(a + 4), u2 = hle_f(b + 8) - hle_f(a + 8);
    const float w0f = (float)(hle_f(a) - hle_f(c)), w1f = (float)(hle_f(a + 4) - hle_f(c + 4));
    hle_put_f32(sp - 0x10, w0f);
    hle_put_f32(sp - 0xc, w1f);
    const double w2 = hle_f(a + 8) - hle_f(c + 8);
    float nx = (float)(u2 * (double)w1f - u1 * w2);
    float ny = (float)(w2 * u0 - u2 * (double)w0f);
    float nz = (float)(u1 * (double)w0f - (double)w1f * u0);
    const double dnx = nx, dny = ny, dnz = nz;
    const float s = (float)((dnz * dnz + dny * dny) + dnx * dnx);
    hle_put_f32(sp - 0x1c, s);                  /* the pushed slot: 0x479bd0's argument */
    MEM32(sp - 0x20) = RECOMP_RETADDR;          /* call 0x479bd0: push ebp, ret 4 */
    MEM32(sp - 0x24) = g_ebp;
    const double inv = hle_f(0x495314) / sqrt((double)s);
    nx = (float)(inv * (double)nx);
    ny = (float)(inv * (double)ny);
    nz = (float)(inv * (double)nz);
    if ((double)ny < hle_f(0x4952F4) || ny != ny || hle_f32(0x4952F4) != hle_f32(0x4952F4))
        nx = -nx, ny = -ny, nz = -nz;           /* fld; fchs; fstp: the sign flipped */
    hle_touch(out + 8, 16);
    hle_put_f32(out + 0xc, nx);
    hle_put_f32(out + 0x10, ny);
    hle_put_f32(out + 0x14, nz);
    if ((double)ny > hle_f(0x495314)) {         /* neither below, equal nor unordered */
        MEM32(out + 0xc) = 0;
        MEM32(out + 0x10) = 0x3f800000u;
        MEM32(out + 0x14) = 0;
    }
    const double h = ((hle_f(a + 8) - hle_f(pt + 8)) * hle_f(out + 0x14) + (hle_f(a) - hle_f(pt)) * hle_f(out + 0xc)) /
                     hle_f(out + 0x10);
    hle_put_f32(out + 8, (float)(h + (hle_f(a + 4) - hle_f(pt + 4))));
    hle_x87_clear_from(2);
    g_eax = pt, g_ecx = c;                      /* esi, edi popped back; ebp restored by 0x479bd0 */
    g_flag_k = FK_ADD, g_flag_a = sp - 0x10, g_flag_b = 0x10, g_flag_cf = (uint32_t)((sp - 0x10 + 0x10) < (sp - 0x10));
    g_esp = sp + 0x10;
    return 1;
}

/* the three edge tests of a triangle (A, B, C) against a point, as 0x478390
 * and 0x4785a0 both do them: 1 inside (or on an edge) */
static inline uint32_t tri_holds(uint32_t a, uint32_t b, uint32_t c, double px, double pz)
{
    const double ax = hle_f(a), az = hle_f(a + 8), bx = hle_f(b), bz = hle_f(b + 8), cx = hle_f(c), cz = hle_f(c + 8);
    if ((bz - az) * (ax - px) > (bx - ax) * (az - pz))
        return 0;
    if (!((ax - px) * (cz - az) >= (az - pz) * (cx - ax)))
        return 0;
    if (!((bz - pz) * (cx - bx) >= (bx - px) * (cz - bz)))
        return 0;
    return 1;
}

/* exe:0x4785a0 (object, to, from) -> the triangle holding `to`, found by
 * walking from the object's current triangle (+0x30; none, or +4 zero: 0) if
 * it holds `from`: at most 16 triangles, each left by the edge (0-2, 2-1,
 * 1-0, neighbours at +0x10, +0xc, +0x8) the segment from -> to crosses with a
 * parameter in [0x4952f4's float, 1.0]; 0 when the walk ends without it.
 * Plain ret. Its frame: ebp-0x18 the triangles left, -0x14/-0x10 the
 * segment's dz/dx as floats, -0xc/-8/-4 and the first argument's slot the
 * vertices, verdicts and the edges left, as the lifted code leaves them. */
static int hle_4785a0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t fp = sp - 4, obj = MEM32(sp + 4), to = MEM32(sp + 8), from = MEM32(sp + 0xc);
    MEM32(fp) = g_ebp;                          /* push ebp; sub esp, 0x18; push ebx, esi, edi */
    MEM32(fp - 0x1c) = g_ebx;
    MEM32(fp - 0x20) = g_esi;
    MEM32(fp - 0x24) = g_edi;
    uint32_t ecx = g_ecx, edx = g_edx, eax;
    if (!MEM32(obj + 4))
        goto none;
    ecx = MEM32(obj + 0x30);
    if (!ecx)
        goto none;
    hle_x87_clear_from(3);                      /* the edge tests go five deep */
    {
        const uint32_t idx = MEM32(ecx + 4), base = MEM32(ecx);
        const uint32_t a = ((uint32_t)MEM16(idx) << 5) + base, b = ((uint32_t)MEM16(idx + 2) << 5) + base,
                       c = ((uint32_t)MEM16(idx + 4) << 5) + base;
        MEM32(fp - 8) = a, MEM32(fp - 4) = b, MEM32(fp + 8) = c;
        ecx = c, edx = from;
        const uint32_t in = tri_holds(a, b, c, hle_f(from), hle_f(from + 8));
        MEM32(fp - 0xc) = in;
        if (!in)
            goto none;
    }
    const float dxf = (float)(hle_f(to) - hle_f(from)), dzf = (float)(hle_f(to + 8) - hle_f(from + 8));
    hle_put_f32(fp - 0x10, dxf);
    hle_put_f32(fp - 0x14, dzf);
    const double dx = dxf, dz = dzf, k0 = hle_f(0x4952F4), k1 = hle_f(0x495314);
    uint32_t tri = MEM32(obj + 0x30);
    MEM32(fp - 0x18) = 0x10;
    for (;;) {
        const uint32_t idx = MEM32(tri + 4), base = MEM32(tri);
        const uint32_t a = ((uint32_t)MEM16(idx) << 5) + base, b = ((uint32_t)MEM16(idx + 2) << 5) + base,
                       c = ((uint32_t)MEM16(idx + 4) << 5) + base;
        MEM32(fp - 8) = a, MEM32(fp - 0xc) = b, MEM32(fp + 8) = c;
        ecx = c, edx = to;
        const uint32_t in = tri_holds(a, b, c, hle_f(to), hle_f(to + 8));
        MEM32(fp - 4) = in;
        if (in) {
            g_eax = tri, g_ecx = ecx, g_edx = edx;
            hle_flags_test(1);                  /* test eax, eax */
            g_esp = sp + 4;
            return 1;
        }
        /* the edges: prev -> cur, cur from the index pointer going down */
        uint32_t nb = tri + 0x10, ip = idx + 4, next = 0;
        uint32_t prev = ((uint32_t)MEM16(idx) << 5) + base;
        MEM32(fp + 8) = 3;
        for (;;) {
            const uint32_t cur = ((uint32_t)MEM16(ip) << 5) + base;
            ecx = cur;
            eax = prev;
            const double den = (hle_f(prev) - hle_f(cur)) * dz - (hle_f(prev + 8) - hle_f(cur + 8)) * dx;
            if (den > k0) {                     /* fcom; test ah, 0x41; jne: on below, equal or unordered */
                eax = from;
                const double num = (hle_f(cur + 8) - hle_f(from + 8)) * dx - (hle_f(cur) - hle_f(from)) * dz;
                const double t = num / den;
                if (!(t < k0 || t != t || k0 != k0) && !(t > k1) && MEM32(nb)) {
                    next = MEM32(nb);
                    break;
                }
            }
            eax = cur;                          /* 0x4787f6 */
            ecx = MEM32(fp + 8) - 1;
            nb -= 4, ip -= 2;
            MEM32(fp + 8) = ecx;
            prev = cur;
            if (!ecx)
                break;
        }
        edx = ip;
        if (next)
            tri = next;
        const uint32_t n = MEM32(fp - 0x18) - 1;
        MEM32(fp - 0x18) = n;
        if (!n)
            goto none;
    }
none:
    (void)eax;
    g_eax = 0, g_ecx = ecx, g_edx = edx;
    hle_flags_test(0);                          /* xor eax, eax */
    g_esp = sp + 4;
    return 1;
}

/* exe:0x479990 (x, y, z, &ox, &oy, &oz): the point through the matrix at
 * [0x54de20] (nine floats by rows of three, then the translation at +0x24),
 * each output a float; the x87 sums in the lifted code's grouping:
 * ox = (z m2 + y m1) + (x m0 + t0), oy = (z m5 + y m4) + (x m3 + t1),
 * oz = (x m6 + t2) + (z m8 + y m7). No flag written. 55 calls a step. Plain
 * ret. The x87 code goes five deep: st(3)..st(7) zeroed. */
static int hle_479990(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t m = MEM32(0x54DE20u), ox = MEM32(sp + 0x10), oy = MEM32(sp + 0x14), oz = MEM32(sp + 0x18);
    MEM32(sp - 4) = g_ebp;                      /* push ebp; push ebx */
    MEM32(sp - 8) = g_ebx;
    const double x = hle_f(sp + 4), y = hle_f(sp + 8), z = hle_f(sp + 0xc);
    const double X = (z * hle_f(m + 8) + y * hle_f(m + 4)) + (x * hle_f(m) + hle_f(m + 0x24));
    const double Y = (z * hle_f(m + 0x14) + y * hle_f(m + 0x10)) + (x * hle_f(m + 0xc) + hle_f(m + 0x28));
    const double Z = (x * hle_f(m + 0x18) + hle_f(m + 0x2c)) + (z * hle_f(m + 0x20) + y * hle_f(m + 0x1c));
    hle_touch(ox, 4), hle_touch(oy, 4), hle_touch(oz, 4);
    hle_put_f32(ox, (float)X);
    hle_put_f32(oy, (float)Y);
    hle_put_f32(oz, (float)Z);
    hle_x87_clear_from(3);
    g_eax = ox, g_ecx = oz, g_edx = m;          /* ebx, ebp popped back */
    g_esp = sp + 4;
    return 1;
}

/* exe:0x4797b0, 0x479850, 0x4798f0 (angle): the matrix at [0x54de20] (three
 * rows of three floats) turned about one axis by -angle (the low 16 bits of
 * the negated argument, an integer, times the float at 0x4cf3b4): cos and sin
 * in double (fsincos as the lift does it: libm), stored as floats in the frame
 * and used so; each row's pair of columns (a, b) replaced by
 *   0x4797b0 (b..c: +4/+8), 0x4798f0 (+0/+4): a cos - b sin, b cos + a sin
 *   0x479850 (+0/+8):                       a cos + b sin, b cos - a sin.
 * The argument's slot keeps the negated value; flags are neg's; 14 calls a
 * step each. Plain ret. Four deep: st(4)..st(7) zeroed. */
static int rot_at(uint32_t ca, uint32_t cb, int add_first)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t arg = MEM32(sp + 4), neg = 0u - arg;
    MEM32(sp - 4) = g_ebp;                      /* push ebp; sub esp, 8 */
    MEM32(sp + 4) = neg;
    const double ang = (double)(int16_t)(uint16_t)neg * hle_f(0x4CF3B4u);
    const float cf = (float)cos(ang), sf = (float)sin(ang);
    hle_put_f32(sp - 0xc, cf);
    hle_put_f32(sp - 8, sf);
    const double c = cf, s = sf;
    const uint32_t m = MEM32(0x54DE20u);
    for (uint32_t r = 0; r < 3; r++) {
        const uint32_t pa = m + 0xc * r + ca, pb = m + 0xc * r + cb;
        const double a = hle_f(pa), b = hle_f(pb);
        hle_touch(pa, 4), hle_touch(pb, 4);
        const double p1 = a * c, p2 = b * s, p3 = a * s, p4 = b * c;
        if (add_first) {
            hle_put_f32(pa, (float)(p1 + p2));
            hle_put_f32(pb, (float)(p4 - p3));
        } else {
            hle_put_f32(pa, (float)(p1 - p2));
            hle_put_f32(pb, (float)(p4 + p3));
        }
    }
    hle_x87_clear_from(4);
    g_eax = m;
    g_flag_k = FK_CMP, g_flag_a = 0, g_flag_b = arg, g_flag_cf = arg != 0;   /* neg eax */
    g_esp = sp + 4;
    return 1;
}

static int hle_4797b0(void) { return rot_at(4, 8, 0); }
static int hle_479850(void) { return rot_at(0, 8, 1); }
static int hle_4798f0(void) { return rot_at(0, 4, 0); }

/* exe:0x452af0 (ecx an entry, [esp+4] its index): the entry's sphere tested
 * by the 3D device (the object at [0x50b114], its method +0x100: MGameGL's
 * 0x10003e30, (sphere, far) with far 75.0); visible, the entry's +0x10 into
 * the table at [0x4d6a40] + 8 at the index, else 0. ret 4. ~1 400 calls a
 * frame. The method is called as the lifted code calls it, with the
 * indirect call's target looked up once and kept while the modules stay
 * as they are (sr2_modules_gen): the lookup was most of the cost. */
extern uint32_t sr2_modules_gen;               /* platform/common/modules.c */
#ifdef SR2_HLE_DIRECT
void (*sr2_hle_e30_lifted)(void);              /* MGameGL's sphere test, published (gfx_native.h) */
int (*sr2_hle_e30_native)(void);
int (*sr2_hle_e30_verdict)(uint32_t p, float far, int *reached);
int (*sr2_hle_e30_batch)(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count);
#endif

static recomp_func_t icall_fn(uint32_t va)     /* RECOMP_ICALL's lookup, kept */
{
    static uint32_t c_va, c_gen;
    static recomp_func_t c_fn;
    if (c_fn && c_va == va && c_gen == sr2_modules_gen)
        return c_fn;
    recomp_func_t f = recomp_lookup_manual(va);
    if (!f)
        f = recomp_lookup(va);
    if (!f)
        return recomp_lookup_import(va);        /* a host function: never kept (win32hle's shim_entry
                                                   is told which by the lookup itself) */
    c_va = va, c_gen = sr2_modules_gen, c_fn = f;
    return f;
}

static int hle_452af0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t obj = MEM32(0x50B114u), vt = MEM32(obj), entry = g_ecx;
    const recomp_func_t fn = icall_fn(MEM32(vt + 0x100));
    if (!fn)
        return 0;
    const uint32_t esi0 = g_esi, idx = MEM32(sp + 4);
    MEM32(sp - 4) = esi0;                       /* push esi; push 75.0; push the entry; push the object */
    MEM32(sp - 8) = 0x42960000u;
    MEM32(sp - 0xc) = entry;
    MEM32(sp - 0x10) = obj;
    MEM32(sp - 0x14) = RECOMP_RETADDR;          /* the call */
    g_eax = obj, g_ecx = vt, g_esi = entry, g_esp = sp - 0x14;
    const uint32_t caller = g_cur_func;
#ifdef SR2_HLE_DIRECT
    if (!(fn == sr2_hle_e30_lifted && sr2_hle_e30_native()))   /* its routine straight away, or the call */
#endif
        fn();
    g_cur_func = caller;
    const uint32_t r = g_eax, tab = MEM32(0x4D6A40u);
    hle_flags_test(r);                          /* test eax, eax */
    if (r) {
        const uint32_t v = MEM32(g_esi + 0x10);   /* esi as the method left it */
        hle_touch(tab + idx * 4 + 8, 4);
        MEM32(tab + idx * 4 + 8) = v;
        g_edx = v, g_eax = idx, g_ecx = tab;
    } else {
        hle_touch(tab + idx * 4 + 8, 4);
        MEM32(tab + idx * 4 + 8) = 0;
        g_edx = idx, g_eax = tab;
    }
    g_esi = esi0;                               /* pop esi; ret 4 */
    g_esp = sp + 8;
    return 1;
}

/* a call from a routine to a guest function (lifted or through the module
 * table), its arguments already on the stack below sp, as RECOMP_CALL makes it */
static void call_at(uint32_t sp, recomp_func_t fn)
{
    MEM32(sp - 4) = RECOMP_RETADDR;
    g_esp = sp - 4;
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
}

/* exe:0x452570 (ecx the scene's list, [esp+4] a mode), once a frame: each of
 * the [0x505208] entries (24 bytes from [ecx+4]) with a model (+0x14) through
 * 0x452af0 (above: the sphere test, its verdict into the table), counted;
 * none visible, or the list off ([0x5051f8] zero), nothing more. Else the
 * draw's settings (a float, 0.8, or 0.62 where edi is 3, which the loop's
 * edi, a multiple of 24, never is; flags from [0x50b108]'s +0x38 and +0x44),
 * the 3D device's method +0x28 (0), 0x46d240 (thiscall [0x50b110]: the
 * list's +8, the float, [0x505200], the flags, the count), the method +0x28
 * again ([[0x50b108]+0x14]). ret 4; the pushed ecx slot holds the float. The
 * loop's calls of 0x452af0 go straight to its routine (the dispatch was most
 * of this one's own time, hot probe run7: 0.84 ms a frame, 1 420 calls). */
static int hle_452570(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    if (!icall_fn(MEM32(MEM32(MEM32(0x50B114u)) + 0x28)))
        return 0;                               /* before anything is written */
    const uint32_t ecx0 = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi, arg = MEM32(sp + 4);
    const uint32_t fp = sp - 0x14;              /* esp after the five pushes */
    MEM32(sp - 4) = ecx0, MEM32(sp - 8) = ebx0, MEM32(sp - 0xc) = ebp0, MEM32(sp - 0x10) = esi0, MEM32(sp - 0x14) = edi0;
    const uint32_t list = ecx0;
    uint32_t eax = MEM32(0x5051F8u), ebx = ebx0, esi = esi0, edi = edi0, ecx = ecx0, edx = g_edx;
    if (!eax) {
        hle_flags_test(0);
        goto out;
    }
    eax = MEM32(0x505208u), ebx = 0, esi = 0;
    WORK_ADD(WK_VIS_ENTRIES, (int32_t)eax > 0 ? eax : 0);
    if ((int32_t)eax <= 0) {
        hle_flags_test(eax);
        goto out;
    }
    edi = 0;
#ifdef SR2_HLE_DIRECT
    /* The loop in one go (2026-11-05): every entry tested but the last with
     * a model gets only its verdict (MGameGL's test without its state,
     * gfx_native.h) and its table slot; the last runs the whole way below,
     * leaving the registers, flags, xmm, frames and scratch as the lifted
     * loop does (each call wrote the same places). The one slot only some
     * calls write, 0x10003bf0's return address, is written when an earlier
     * test got that far. Only when the device's +0x100 is MGameGL's lifted
     * test and the table cannot overlap what the loop reads; else as before. */
    uint32_t last = 0xFFFFFFFFu;
    int batch = 0, reached_any = 0;
    {
        const uint32_t n = MEM32(0x505208u), ents = MEM32(list + 4), tab = MEM32(0x4D6A40u);
        const uint32_t t0 = tab + 8, t1 = t0 + 4u * n, e1 = ents + 0x18u * n;
        const uint32_t obj = MEM32(0x50B114u);
#define SR2_OUTSIDE(a, n_) ((a) + (n_) <= t0 || (a) >= t1)
        if (sr2_hle_e30_verdict && n < 0x10000u && t1 > t0 && (e1 <= t0 || ents >= t1) &&
            SR2_OUTSIDE(0x505208u, 4) && SR2_OUTSIDE(list + 4, 4) && SR2_OUTSIDE(0x4D6A40u, 4) &&
            SR2_OUTSIDE(0x50B114u, 4) && SR2_OUTSIDE(obj, 4) && SR2_OUTSIDE(MEM32(obj), 0x104) &&
            icall_fn(MEM32(MEM32(obj) + 0x100)) == sr2_hle_e30_lifted) {
            for (uint32_t i = 0; i < n; i++)
                if (MEM32(ents + 0x18u * i + 0x14))
                    last = i;
            batch = last != 0xFFFFFFFFu ? (sr2_hle_e30_batch ? 2 : 1) : 0;
            if (batch) {
                static int told;
                if (!told++)
                    fprintf(stderr, "[hle] exe 0x452570: the visibility loop in one go (all but its last test as verdicts)\n");
                hle_touch(t0, 4u * n);
            }
        }
#undef SR2_OUTSIDE
    }
#endif
    do {
        ecx = MEM32(list + 4) + edi;
        eax = MEM32(ecx + 0x14);
#ifdef SR2_HLE_DIRECT
        if (batch == 2 && esi == 0) {         /* every entry before the last in one call (MGameGL's e30_batch) */
            uint32_t cnt;
            int reached;
            if (sr2_hle_e30_batch(MEM32(list + 4), last, MEM32(0x4D6A40u), 75.0f, &reached, &cnt) == 0) {
                reached_any = reached, ebx = cnt;
                esi = last, edi = 0x18u * last;
                ecx = MEM32(list + 4) + edi;
                eax = MEM32(ecx + 0x14);
            }
        }
        if (eax && batch && esi != last) {
            int reached;
            const int v = sr2_hle_e30_verdict(ecx, 75.0f, &reached);
            if (v >= 0) {
                const uint32_t tab = MEM32(0x4D6A40u);
                MEM32(tab + esi * 4 + 8) = v ? MEM32(ecx + 0x10) : 0;
                reached_any |= reached;
                ebx++;
                eax = MEM32(0x505208u);
                esi++, edi += 0x18;
                continue;
            }
        }
        if (eax && batch && esi == last && reached_any)
            MEM32(fp - 0x20) = RECOMP_RETADDR;      /* an earlier test's call of 0x10003bf0 */
#endif
        if (eax) {
            MEM32(fp - 4) = esi;                /* push esi; call 0x452af0 */
            MEM32(fp - 8) = RECOMP_RETADDR;
            g_esp = fp - 8, g_ecx = ecx, g_eax = eax, g_ebx = ebx, g_esi = esi, g_edi = edi, g_ebp = list, g_edx = edx;
            if (!hle_452af0()) {
                g_esp = fp - 4;
                call_at(fp - 4, sub_00452AF0);
            }
            ecx = g_ecx, edx = g_edx;
            ebx++;
        }
        eax = MEM32(0x505208u);
        esi++, edi += 0x18;
    } while ((int32_t)esi < (int32_t)eax);
    if (!ebx) {
        hle_flags_test(0);
        goto out;
    }
    {
        edx = MEM32(0x4E67E4u);
        eax = arg;
        ecx = MEM32(edx + 0x14);
        MEM32(fp + 0x10) = 0x3F4CCCCDu;
        if (edi == 3) {
            ecx = MEM32(edx + 0x20);
            esi = MEM32(ecx + 0x84);
            if ((int32_t)esi <= 0)
                MEM32(fp + 0x10) = 0x3F1EB852u;
        }
        ecx = MEM32(0x50B108u);
        ebx = MEM32(ecx + 0x38);
        esi = 0;
        if (ebx == 5 && eax == 1)
            esi = 3;
        if (MEM8(ecx + 0x44) & 0x84) {
            if (edi == 3) {
                edx = MEM32(edx + 0x20);
                if ((int32_t)MEM32(eax + 0x84) <= 1)
                    esi = 0;
                else
                    esi |= 1;
            } else
                esi |= 1;
        }
        const uint32_t dev = MEM32(0x50B114u), vt = MEM32(dev);
        recomp_func_t m28 = icall_fn(MEM32(vt + 0x28));
        if (!m28) {
            fprintf(stderr, "[hle] exe 0x452570: the device's +0x28 not found\n");
            abort();                            /* the lifted code's icall would fail here as well */
        }
        MEM32(fp - 4) = 0, MEM32(fp - 8) = dev; /* push 0; push eax; call [ecx+0x28] */
        g_eax = dev, g_ecx = vt, g_edx = edx, g_ebx = ebx, g_esi = esi, g_edi = edi, g_ebp = list;
        RECOMP_CALL_SITE(0x0045263Du);
        call_at(fp - 8, m28);
        edx = MEM32(0x505208u), eax = MEM32(0x505200u), ecx = MEM32(g_esp + 0x10);
        const uint32_t s2 = g_esp;
        MEM32(s2 - 4) = edx, MEM32(s2 - 8) = g_esi, MEM32(s2 - 0xc) = eax, MEM32(s2 - 0x10) = ecx;
        g_ebp = list + 8;
        MEM32(s2 - 0x14) = g_ebp;
        g_ecx = MEM32(0x50B110u), g_eax = eax, g_edx = edx;
        RECOMP_CALL_SITE(0x0045265Fu);
        call_at(s2 - 0x14, sub_0046D240);
        const uint32_t dev2 = MEM32(0x50B114u), vt2 = MEM32(dev2);
        recomp_func_t m28b = icall_fn(MEM32(vt2 + 0x28));
        if (!m28b) {
            fprintf(stderr, "[hle] exe 0x452570: the device's +0x28 not found after 0x46d240\n");
            abort();                            /* the lifted code would crash here as well */
        }
        const uint32_t s3 = g_esp, arg2 = MEM32(MEM32(0x50B108u) + 0x14);
        MEM32(s3 - 4) = arg2, MEM32(s3 - 8) = dev2;
        g_ecx = arg2, g_eax = dev2, g_edx = vt2;
        RECOMP_CALL_SITE(0x00452674u);
        call_at(s3 - 8, m28b);
        eax = g_eax, ecx = g_ecx, edx = g_edx;
    }
    {                                           /* pop edi, esi, ebp, ebx, ecx; ret 4 */
        const uint32_t e = g_esp;
        g_edi = MEM32(e), g_esi = MEM32(e + 4), g_ebp = MEM32(e + 8), g_ebx = MEM32(e + 0xc), g_ecx = MEM32(e + 0x10);
        g_eax = eax, g_edx = edx;
        g_esp = e + 0x14 + 8;
    }
    return 1;
out:
    g_eax = eax, g_edx = edx;
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0, g_ecx = MEM32(fp + 0x10);
    g_esp = sp + 8;
    (void)ebx, (void)esi, (void)edi, (void)ecx;
    return 1;
}

#ifdef SR2_NATIVE_BG
/* exe:0x63b030, sr2-patcher's bgrow (MIT; its asm/README.md « bgrow.asm »),
 * called for each row of a .bg picture (loading, game over, the course
 * cards) by the copy loop at 0x415271: eax a row's bytes, ebx the source
 * row, edx the locked row; the lock's description at 0x4e6878 (its surface
 * at +0x24), the loop's object at [esp+0x1c] (its picture at +4: width +4,
 * height +8). Native (gfx_native.h): the first row hands the whole picture
 * to src/dx6, the others do nothing; nothing is written to the lock. The
 * registers the loop keeps (eax, ebx, edx) as they came; the rest is scratch
 * there (the patcher's notes), the flags too (the loop reloads before its
 * test). */
static int bg_63b030(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR || !GFX_NATIVE_ON("native_bg"))
        return 0;
    if (g_edx == MEM32(0x004E689Cu)) {
        const uint32_t pic = MEM32(MEM32(sp + 0x1c) + 4);
        d3d_native_bg(g_ebx, g_eax >> 1, MEM32(pic + 8), g_eax, 0);
    }
    g_esp = sp + 4;
    return 1;
}
#endif

/* x87 rounding of a double to an integral value under the control word's
 * rounding (fp_round_cw's answer), and fistp's chop to 64 bits
 * (fp_st0_to_i64's): the same results, without libm's floor/trunc and the
 * 64-bit conversion (library calls on the Cortex-A9) when |v| < 2^31: the
 * hardware's conversion to 32 bits chops, the rest follows from it. -0.0 and
 * the other cases go to the general helpers. */
static inline double hle_round_cw(double v, uint16_t cw)
{
    const int rc = (cw >> 10) & 3;
    if (rc != 0 && v > -2147483648.0 && v < 2147483647.0 && v != 0.0) {
        const double t = (double)(int32_t)v;        /* toward zero */
        if (rc == 3 || t == v)
            return t == 0.0 ? (v < 0 ? -0.0 : 0.0) : t;
        if (rc == 1)                                /* down */
            return v < 0 ? t - 1.0 : (t == 0.0 ? 0.0 : t);
        return v > 0 ? t + 1.0 : (t == 0.0 ? -0.0 : t);   /* up */
    }
    return fp_round_cw(v, cw);
}

static inline int64_t hle_st0_to_i64(double v0, int64_t shadow, uint16_t cw)
{
    if (v0 == (double)shadow)
        return shadow;
    if (((cw >> 10) & 3) == 3 && v0 > -2147483648.0 && v0 < 2147483647.0)
        return (int64_t)(int32_t)v0;                /* chop */
    return fp_st0_to_i64(v0, shadow, cw);
}

/* exe:0x488a77, the library's floor (cdecl, a double at [esp+4], the result
 * in st0): the control word set from [0x4d0430] (0x173f, round down) by
 * _ctrlfp 0x48bca8 (mask 0xffff), the value rounded by __frnd 0x48bb35
 * (frndint), compared with the argument, the control word put back by
 * _ctrlfp. The common path only: a NaN or infinity (the exponent all ones)
 * and an inexact result with the precision exception unmasked in the old
 * control word (bit 0x20 of it clear: _except1) are declined. Everything as
 * the lifted code leaves it, in its order: the three frames' stack slots,
 * the x87 pushes and pops (the window's slots), eax the control word the
 * second _ctrlfp found, ecx the last word it wrote, the flags of its `or`.
 * ~220 calls a race frame (console hot probe run15: 0.61 ms with its callees). */
static int hle_488a77(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t xlo = MEM32(E + 4), xhi = MEM32(E + 8);
    const uint16_t cw0 = g_fpu_cw;
    if ((xhi & 0x7FF00000u) == 0x7FF00000u || !(cw0 & 0x20))
        return 0;
    double x;
    memcpy(&x, (const void *)ADDR(E + 4), 8);
    const uint32_t C = MEM32(0x4D0430u), ecx0 = g_ecx;
    /* push ebp, ecx, ecx, ebx, esi; push 0xffff, [0x4d0430]; call _ctrlfp */
    MEM32(E - 4) = g_ebp, MEM32(E - 8) = ecx0, MEM32(E - 0xc) = ecx0;
    MEM32(E - 0x10) = g_ebx, MEM32(E - 0x14) = g_esi;
    MEM32(E - 0x18) = 0xFFFFu, MEM32(E - 0x1c) = C, MEM32(E - 0x20) = RECOMP_RETADDR;
    MEM32(E - 0x24) = E - 4;
    MEM32(E - 0x28) = (ecx0 & 0xFFFF0000u) | cw0;           /* push ecx; fnstcw [ebp-4] */
    const uint32_t w1 = (ecx0 & 0xFFFF0000u) | (C & 0xFFFFu);
    MEM32(E - 0x18) = w1;                                    /* the mask's slot: the new word */
    g_fpu_cw = (uint16_t)w1;
    const uint32_t old = (uint32_t)(int32_t)(int16_t)cw0;   /* eax, then ebx */
    /* fld x; pop ecx; mov ebx, eax; ...; pop ecx; push ecx; push ecx; fstp [esp] */
    fp_push_impl(g_st, &g_fp_top, x);
    (void)fp_pop_impl(g_st, &g_fp_top);
    memcpy((void *)ADDR(E - 0x1c), &x, 8);
    /* call __frnd: push ebp, ecx, ecx; fld; frndint; fstp [ebp-8]; fld */
    MEM32(E - 0x20) = RECOMP_RETADDR, MEM32(E - 0x24) = E - 4, MEM32(E - 0x28) = w1, MEM32(E - 0x2c) = w1;
    fp_push_impl(g_st, &g_fp_top, x);
    g_st[0] = hle_round_cw(g_st[0], g_fpu_cw);
    const double r = fp_pop_impl(g_st, &g_fp_top);
    memcpy((void *)ADDR(E - 0x2c), &r, 8);
    fp_push_impl(g_st, &g_fp_top, r);
    /* fstp [ebp-8]; fld [ebp-8]; fcomp x; pop ecx, ecx: x's two words */
    (void)fp_pop_impl(g_st, &g_fp_top);
    memcpy((void *)ADDR(E - 0xc), &r, 8);
    fp_push_impl(g_st, &g_fp_top, r);
    (void)fp_pop_impl(g_st, &g_fp_top);
    /* equal, or inexact with PM masked: push esi, ebx; call _ctrlfp */
    MEM32(E - 0x18) = 0xFFFFu, MEM32(E - 0x1c) = old, MEM32(E - 0x20) = RECOMP_RETADDR;
    MEM32(E - 0x24) = E - 4;
    MEM32(E - 0x28) = (xhi & 0xFFFF0000u) | g_fpu_cw;       /* push ecx (x's high word); fnstcw */
    const uint32_t w2 = (xhi & 0xFFFF0000u) | cw0;
    MEM32(E - 0x18) = w2;
    const uint32_t found = (uint32_t)(int32_t)(int16_t)g_fpu_cw;
    g_fpu_cw = cw0;
    hle_flags_test(w2);                                      /* or ecx, eax */
    /* fld [ebp-8]; pop ecx, ecx; pop esi, ebx; leave; ret */
    fp_push_impl(g_st, &g_fp_top, r);
    (void)xlo;
    g_eax = found, g_ecx = w2;
    g_esp = E + 4;
    return 1;
}

/* exe:0x46b6f0 / 0x46b730 (out, a, b): out = a + b / a - b, three floats in
 * SSE (movss, addss/subss), all three computed before any store; xmm0-2 the
 * results (upper lanes zero), eax/ecx/edx the three pointers. `sp` holds the
 * return address. Not routines of their own: called by 0x454360's below. */
static void vec3_at(uint32_t sp, int sub)
{
    const uint32_t o = MEM32(sp + 4), a = MEM32(sp + 8), b = MEM32(sp + 0xc);
    for (int k = 0; k < 3; k++) {
        xmm_t x;
        memset(&x, 0, sizeof x);
        const float u = sse_f32(MEM32(a + 4u * (uint32_t)k)), v = sse_f32(MEM32(b + 4u * (uint32_t)k));
        x.f32[0] = sub ? (float)(u - v) : (float)(u + v);
        g_xmm[k] = x;
    }
    MEM32(o) = g_xmm[0].u32[0], MEM32(o + 4) = g_xmm[1].u32[0], MEM32(o + 8) = g_xmm[2].u32[0];
    g_eax = o, g_ecx = a, g_edx = b;
}

/* exe:0x488630, the library's __ftol (`sp` holds the return address): st0
 * popped into a 64-bit integer with the control word's rounding set to
 * chop for the store, the word put back; eax:edx the integer. Its frame: ebp
 * at sp-4, the word at sp-6, the chopping word at sp-8, the integer at
 * sp-0x10; the flags of `or ah, 0xc`. */
static void ftol_at(uint32_t sp)
{
    const uint16_t cw = g_fpu_cw, chop = (uint16_t)(cw | 0x0C00u);
    MEM32(sp - 4) = g_ebp;
    MEM16(sp - 6) = cw;
    MEM16(sp - 8) = chop;
    const int64_t q = hle_st0_to_i64(g_st[0], g_st_i64[0], chop);
    (void)fp_pop_impl(g_st, &g_fp_top);
    MEM64(sp - 0x10) = (uint64_t)q;
    g_flag_a = g_flag_b = (uint32_t)((cw >> 8) | 0xCu) << 24, g_flag_cf = 0, g_flag_k = FK_NARROW(FK_TEST, 24);
    g_eax = (uint32_t)(uint64_t)q, g_edx = (uint32_t)((uint64_t)q >> 32);
}

/* a call of the floor (0x488a77) whose return address goes at sp: its
 * routine, or the lifted function when the routine declines */
static void floor_at(uint32_t sp)
{
    MEM32(sp) = RECOMP_RETADDR;
    g_esp = sp;
    if (!hle_488a77()) {
        g_esp = sp + 4;
        call_at(sp + 4, sub_00488A77);
    }
}

/* exe:0x454360 (out, q, p; stdcall, ret 0xc): a point of the pass 0x454500
 * draws (~230 a call, 0.3 calls a frame: the slow frames' first cause in the
 * console's run20) put on an 8-unit grid. d = q - p (0x46b730), v = d +
 * (80000, 80000, 80000) (0x46b6f0, the floats at its frame's bottom); per
 * axis: f = v - floor(v) (the library floor, x87 double), i = __ftol(v + c)
 * & 7 with c the float at 0x49acd0, out = (float)((i - c) + f). Every stack
 * slot the function and its four callees write, in their order; the x87
 * pushes and pops; eax the last `& 7`, edx the last __ftol's high word, ecx
 * the last floor's, xmm0-2 the add's; the flags of the final add esp, 0x30.
 * The floor's routine runs where it would be called (or its lifted code). */
static int hle_454360(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t S = E - 0x30, esi0 = g_esi, p = MEM32(E + 0xc), q = MEM32(E + 8);
    const float c = sse_f32(MEM32(0x49ACD0u));
    /* the point's four words at S+0x10, the pushes, the constant vector at S */
    const uint32_t p0 = MEM32(p), p1 = MEM32(p + 4);        /* the reads between the writes, in their order */
    MEM32(S + 0x10) = p0;
    const uint32_t p2 = MEM32(p + 8);
    MEM32(S + 0x14) = p1;
    const uint32_t p3 = MEM32(p + 0xc);
    MEM32(S - 4) = esi0;
    MEM32(S + 0x18) = p2;
    MEM32(S - 8) = S + 0x10;
    MEM32(S + 0x1c) = p3;
    MEM32(S - 0xc) = q;
    MEM32(S - 0x10) = S + 0x10;
    MEM32(S) = MEM32(S + 4) = MEM32(S + 8) = 0x479C4000u;
    MEM32(S - 0x14) = RECOMP_RETADDR;                        /* call 0x46b730: d = q - p at S+0x10 */
    vec3_at(S - 0x14, 1);
    MEM32(S + 0x20) = MEM32(S + 0x10), MEM32(S + 0x24) = MEM32(S + 0x14), MEM32(S + 0x28) = MEM32(S + 0x18);
    MEM32(S - 0x14) = S + 0x20;
    MEM32(S + 0x2c) = MEM32(S + 0x1c);
    MEM32(S - 0x18) = S, MEM32(S - 0x1c) = S;
    MEM32(S - 0x20) = RECOMP_RETADDR;                        /* call 0x46b6f0: v = k + d at S */
    vec3_at(S - 0x20, 0);
    /* x: fld v0; fstp qword [S-0xc]; v0's bits over the third argument's slot */
    const uint32_t v0b = MEM32(S);
    fp_push_impl(g_st, &g_fp_top, (double)sse_f32(v0b));
    {
        const double t = fp_pop_impl(g_st, &g_fp_top);
        memcpy((void *)ADDR(S - 0xc), &t, 8);
    }
    MEM32(S + 0x3c) = v0b;
    g_ecx = v0b;
    hle_touch(MEM32(E + 4), 12);
    uint32_t out = 0;
    for (int k = 0; k < 3; k++) {
        const uint32_t sp = k < 2 ? S - 0xc : S - 4;          /* esp at the axis's ftol: after add esp, 8 for z */
        if (k > 0) {                                         /* fld v_k; fstp qword [S-0xc] */
            fp_push_impl(g_st, &g_fp_top, (double)sse_f32(MEM32(S + 4u * (uint32_t)k)));
            const double t = fp_pop_impl(g_st, &g_fp_top);
            memcpy((void *)ADDR(S - 0xc), &t, 8);
        }
        floor_at(S - 0x10);                                  /* floor(v_k) */
        g_st[0] = (double)sse_f32(MEM32(S + 0x3c)) - g_st[0]; /* fsubr: v_k - floor */
        fp_push_impl(g_st, &g_fp_top, (double)sse_f32(MEM32(S + 4u * (uint32_t)k)));
        g_st[0] += (double)c;
        MEM32(sp - 4) = RECOMP_RETADDR;                      /* call __ftol */
        ftol_at(sp - 4);
        if (k == 0) {
            out = MEM32(S + 0x34);                           /* mov esi, [esp+0x40] */
            g_esi = out;
            g_edx = MEM32(S + 4);
        }
        g_eax &= 7;
        hle_flags_test(g_eax);
        MEM32(S + 0x3c) = g_eax;
        fp_push_impl(g_st, &g_fp_top, (double)(int32_t)g_eax);
        if (k == 0)
            MEM32(S + 0x3c) = g_edx;
        else if (k == 1) {
            g_eax = MEM32(S + 8);
            MEM32(S + 0x3c) = g_eax;
        }
        g_st[0] -= (double)c;
        g_st[0] += g_st[1];
        const float r = (float)fp_pop_impl(g_st, &g_fp_top);
        memcpy((void *)ADDR(out + 4u * (uint32_t)k), &r, 4);
        if (k == 2)
            g_esi = esi0;                                    /* pop esi before the last fstp st(0) */
        (void)fp_pop_impl(g_st, &g_fp_top);                  /* fstp st(0) */
    }
    g_flag_a = S, g_flag_b = 0x30, g_flag_cf = (uint32_t)(S + 0x30u < S), g_flag_k = FK_ADD;
    g_esp = E + 0x10;
    return 1;
}


/* a few indirect-call targets kept (RECOMP_ICALL's lookup), while the modules
 * stay as they are (sr2_modules_gen): 0x454500 calls ten methods */
static recomp_func_t icall_fn4(uint32_t va)
{
    static uint32_t c_va[16], c_gen[16];
    static recomp_func_t c_fn[16];
    const unsigned k = (va >> 2) & 15;
    if (c_fn[k] && c_va[k] == va && c_gen[k] == sr2_modules_gen)
        return c_fn[k];
    recomp_func_t f = recomp_lookup_manual(va);
    if (!f)
        f = recomp_lookup(va);
    if (!f)
        return recomp_lookup_import(va);        /* a host function: never kept (as icall_fn) */
    c_va[k] = va, c_gen[k] = sr2_modules_gen, c_fn[k] = f;
    return f;
}

static inline void flags_add(uint32_t a, uint32_t b)
{
    g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = b, g_flag_cf = (uint32_t)(a + b < a);
}

static inline void flags_cmp(uint32_t a, uint32_t b)
{
    g_flag_k = FK_CMP, g_flag_a = a, g_flag_b = b, g_flag_cf = (uint32_t)(a < b);
}

/* a guest call through a method's address whose arguments are on the stack
 * down to sp (its return slot at sp - 4), looked up right before it (a host
 * function is named to win32hle's shim_entry by its lookup); the registers set
 * by the caller */
static inline void gcall(uint32_t sp, uint32_t va)
{
    call_at(sp, icall_fn4(va));
}

/* 0x454360's result alone (out's three floats), for every item of the pass
 * but its last: the same operations as hle_454360 (the float subtraction and
 * addition, the floor, the chop to an integer, its low three bits, the double
 * sums rounded to float), none of its stack slots or x87 pushes, which the
 * last item's whole run leaves as the lifted code does (every item writes the
 * same slots and goes as deep on the x87 stack). 0 when a case the routine
 * handles otherwise could arise: the floor not rounding down, the precision
 * exception unmasked, a value not finite or not within 2^31. */
static int place_fast(uint32_t out, uint32_t q, uint32_t p)
{
    const uint16_t cw = g_fpu_cw;
    if (!(cw & 0x20) || ((MEM32(0x4D0430u) >> 10) & 3) != 1)
        return 0;
    const float c = sse_f32(MEM32(0x49ACD0u));
    float r[3];
    for (int k = 0; k < 3; k++) {
        const float d = (float)(sse_f32(MEM32(q + 4u * (uint32_t)k)) - sse_f32(MEM32(p + 4u * (uint32_t)k)));
        const float v = (float)(80000.0f + d);
        const double dv = v;
        if (!(dv > -2147483000.0 && dv < 2147483000.0) || dv == 0.0)
            return 0;                                   /* (a zero: floor keeps its sign) */
        double fl = (double)(int32_t)dv;                /* floor */
        if (fl > dv)
            fl -= 1.0;
        const double f = dv - fl, t = dv + (double)c;
        if (!(t > -2147483648.0 && t < 2147483647.0))
            return 0;
        const int32_t i = (int32_t)t & 7;               /* chop, as __ftol */
        r[k] = (float)(((double)i - (double)c) + f);
    }
    for (int k = 0; k < 3; k++)
        hle_put_f32(out + 4u * (uint32_t)k, r[k]);
    return 1;
}

/* exe:0x454500 (ecx the pass's object, count, index), thiscall ret 8: a pass
 * that draws `count` items (32 bytes each from [obj+0x20]) of the model
 * [[obj+0x18]+0xc] through the 3D device ([0x50b114]) as one batch (+0x68,
 * +0x70 per item, +0x6c), each item put on an 8-unit grid around a point
 * (0x454360, routine above) and tested by the device's +0x100 (radius 0.03,
 * far 10000). Before it: the 2D device ([0x50b118]) +0xac/+0xe8/+0xf0/+0xfc/
 * +0xe4, the texture (+0x54), the origin (0x411690 or [obj+0x14], then
 * 0x4544c0, then plus [obj+0x38+16 index]); after it +0xfc again. Every step
 * as the lifted code makes it: the same calls with the same registers, the
 * frame's slots, the vector helpers 0x46b6f0/0x46b730 and the length 0x46b7a0
 * (its x87 pushes) inline, the sphere test by MGameGL's routine when it is the
 * device's method. The arcade's second course: ~220 items a frame, 3.1 ms on
 * the console with the per-item calls (run23). */
static int hle_454500(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t count = MEM32(E + 4), index = MEM32(E + 8), obj = g_ecx;
    const uint32_t ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    const uint32_t L = E - 0x70;                    /* esp after sub esp, 0x70 */
    if ((int32_t)count <= 0 || !MEM32(0x4E67E4u)) {
        if ((int32_t)count > 0)
            hle_flags_test(0);                      /* test eax, eax on [0x4e67e4] */
        else
            hle_flags_test(count);                  /* test ebx, ebx */
        MEM32(L - 4) = ebx0, MEM32(L - 8) = esi0;
        g_ebx = ebx0, g_esi = esi0;
        if ((int32_t)count > 0)
            g_eax = 0;                              /* mov eax, [0x4e67e4] */
        flags_add(L, 0x70);                         /* pop esi; pop ebx; add esp, 0x70 */
        g_esp = E + 0xc;
        return 1;
    }
    /* every method, looked up before anything is written */
    const uint32_t d2 = MEM32(0x50B118u), v2 = MEM32(d2), d3 = MEM32(0x50B114u), v3 = MEM32(d3);
    const uint32_t m_ac = MEM32(v2 + 0xac), m_e8 = MEM32(v2 + 0xe8), m_f0 = MEM32(v2 + 0xf0), m_fc = MEM32(v2 + 0xfc);
    const uint32_t m_e4 = MEM32(v2 + 0xe4), m_54 = MEM32(v3 + 0x54), m_68 = MEM32(v3 + 0x68), m_70 = MEM32(v3 + 0x70);
    const uint32_t m_6c = MEM32(v3 + 0x6c), m_100 = MEM32(v3 + 0x100);
    if (!icall_fn4(m_ac) || !icall_fn4(m_e8) || !icall_fn4(m_f0) || !icall_fn4(m_fc) || !icall_fn4(m_e4) ||
        !icall_fn4(m_54) || !icall_fn4(m_68) || !icall_fn4(m_70) || !icall_fn4(m_6c) || !icall_fn4(m_100))
        return 0;
    MEM32(L - 4) = ebx0, MEM32(L - 8) = esi0, MEM32(L - 0xc) = edi0;  /* push ebx, esi, edi */
    const uint32_t S = L - 0xc;
    g_ebx = count, g_esi = obj, g_edi = edi0;
    hle_flags_test(MEM32(0x4E67E4u));               /* test eax, eax */
    /* the 2D device's state: (dev, [obj+0x58]) +0xac; (dev, 0) +0xe8; (dev, 1) +0xf0; (dev, 0) +0xfc; (dev, 0) +0xe4 */
    MEM32(S - 4) = MEM32(obj + 0x58), MEM32(S - 8) = d2;
    g_eax = d2, g_ecx = v2, g_edx = MEM32(obj + 0x58);
    gcall(S - 8, m_ac);
    MEM32(S - 4) = 0, MEM32(S - 8) = d2, g_eax = d2, g_ecx = v2;
    gcall(S - 8, m_e8);
    MEM32(S - 4) = 1, MEM32(S - 8) = d2, g_eax = d2, g_edx = v2;
    gcall(S - 8, m_f0);
    MEM32(S - 4) = 0, MEM32(S - 8) = d2, g_eax = d2, g_ecx = v2;
    gcall(S - 8, m_fc);
    MEM32(S - 4) = 0, MEM32(S - 8) = d2, g_eax = d2, g_edx = v2;
    gcall(S - 8, m_e4);
    const uint32_t tex = MEM32(MEM32(obj + 0x18) + 0x10);
    MEM32(S - 4) = tex, MEM32(S - 8) = d3, g_eax = d3, g_ecx = v3, g_edx = tex;
    gcall(S - 8, m_54);
    /* the origin */
    MEM32(S + 0xc) = 0, MEM32(S + 0x10) = 0, MEM32(S + 0x14) = 0x40A00000u;
    g_edi = index;
    const uint32_t mode = MEM32(MEM32(0x50B108u) + 0x38);
    uint32_t org;
    if (mode == 5 || mode == 6) {
        flags_cmp(mode, mode == 5 ? 5 : 6);
        MEM32(S - 4) = mode == 5 ? index : MEM32(0x4D6E08u);
        g_eax = mode, g_ecx = MEM32(0x4E67E4u);
        call_at(S - 4, sub_00411690);
        org = g_eax;
    } else {
        flags_cmp(mode, 6);
        g_edx = MEM32(obj + 0x14);
        org = MEM32(g_edx);
    }
    MEM32(S - 4) = org, MEM32(S - 8) = S + 0xc;
    g_eax = S + 0xc, g_ecx = obj;
    call_at(S - 8, sub_004544C0);
    /* plus the index's offset (0x46b6f0 inline) */
    g_edi = index << 4;
    const uint32_t off = g_edi + obj + 0x38;
    for (int k = 0; k < 4; k++)
        MEM32(S + 0x3c + 4u * (uint32_t)k) = MEM32(off + 4u * (uint32_t)k);
    MEM32(S - 4) = S + 0x3c, MEM32(S - 8) = S + 0xc, MEM32(S - 0xc) = S + 0xc, MEM32(S - 0x10) = RECOMP_RETADDR;
    vec3_at(S - 0x10, 0);
    for (uint32_t a = 0x58; a <= 0x74; a += 4)
        if (a != 0x68)
            MEM32(S + a) = 0;
    g_eax = d3, g_ecx = v3;
    flags_add(S - 0xc, 0xc);
    MEM32(S - 4) = d3;
    gcall(S - 4, m_68);                             /* the batch opened */
    const uint32_t items = MEM32(obj + 0x20), model = MEM32(MEM32(obj + 0x18) + 0xc);
    WORK_ADD(WK_GRID_ITEMS, count);
    const int e30_native_ok = icall_fn4(m_100) == sr2_hle_e30_lifted;
    uint32_t ebx = count, edi = 0;
    for (;;) {
        /* 0x454360 (out S+0x6c, the item, the origin S+0xc) */
        MEM32(S - 4) = S + 0xc, MEM32(S - 8) = items + edi, MEM32(S - 0xc) = S + 0x6c, MEM32(S - 0x10) = RECOMP_RETADDR;
        g_eax = items + edi, g_ecx = obj, g_edx = items, g_ebx = ebx, g_edi = edi, g_esp = S - 0x10;
        flags_add(edi, items);
        if (!(ebx > 1 && place_fast(S + 0x6c, items + edi, S + 0xc)) && !hle_454360()) {
            g_esp = S - 0xc;
            call_at(S - 0xc, sub_00454360);
        }
        g_esp = S;
        /* the point plus the origin (0x46b6f0 inline) into S+0x1c */
        MEM32(S + 0x1c) = MEM32(S + 0xc), MEM32(S + 0x20) = MEM32(S + 0x10), MEM32(S + 0x24) = MEM32(S + 0x14);
        MEM32(S + 0x28) = MEM32(S + 0x18);
        MEM32(S - 4) = S + 0x1c, MEM32(S - 8) = S + 0x6c, MEM32(S - 0xc) = S + 0x1c, MEM32(S - 0x10) = RECOMP_RETADDR;
        vec3_at(S - 0x10, 0);
        /* the sphere (x, y, z, 0.03) at S+0x4c, tested with far 10000 */
        const uint32_t sx = MEM32(S + 0x1c), sy = MEM32(S + 0x20), sz = MEM32(S + 0x24);
        flags_add(S - 0xc, 0xc);
        MEM32(S + 0x4c) = sx, MEM32(S + 0x54) = sz, MEM32(S + 0x58) = MEM32(S + 0x28);
        MEM32(S - 4) = 0x461C4000u, MEM32(S - 8) = S + 0x4c;
        MEM32(S + 0x50) = sy, MEM32(S + 0x58) = 0x3CF5C28Fu;
        MEM32(S - 0xc) = d3, MEM32(S - 0x10) = RECOMP_RETADDR;
        g_eax = d3, g_ecx = v3, g_edx = S + 0x4c, g_esp = S - 0x10;
        {
            const uint32_t caller = g_cur_func;
#ifdef SR2_HLE_DIRECT
            if (!(e30_native_ok && sr2_hle_e30_native()))
#endif
                icall_fn4(m_100)();
            g_cur_func = caller;
        }
        if (g_eax) {
            /* the sphere minus the offset (0x46b730 inline) into S+0x2c, its copy at S+0x5c, its length (0x46b7a0) */
            const uint32_t o0 = MEM32(S + 0x3c), o1 = MEM32(S + 0x40), o2 = MEM32(S + 0x44), o3 = MEM32(S + 0x48);
            MEM32(S + 0x2c) = o0, MEM32(S + 0x30) = o1, MEM32(S + 0x34) = o2;
            MEM32(S - 4) = S + 0x2c, MEM32(S + 0x38) = o3, MEM32(S - 8) = S + 0x4c, MEM32(S - 0xc) = S + 0x2c;
            MEM32(S - 0x10) = RECOMP_RETADDR;
            vec3_at(S - 0x10, 1);
            const uint32_t w0 = MEM32(S + 0x2c), w1 = MEM32(S + 0x30), w2 = MEM32(S + 0x34), w3 = MEM32(S + 0x38);
            MEM32(S + 0x60) = w1, MEM32(S + 0x5c) = w0;
            MEM32(S - 0x10) = S + 0x5c;
            MEM32(S + 0x64) = w2, MEM32(S + 0x68) = w3;
            MEM32(S - 0x14) = RECOMP_RETADDR;
            {                                       /* 0x46b7a0: fld, fmul st0 x3, fxch st2, faddp, faddp, fsqrt */
                const double x = sse_f32(w0), y = sse_f32(w1), z = sse_f32(w2);
                fp_push_impl(g_st, &g_fp_top, x);
                g_st[0] = g_st[0] * g_st[0];
                fp_push_impl(g_st, &g_fp_top, y);
                g_st[0] = g_st[0] * g_st[0];
                fp_push_impl(g_st, &g_fp_top, z);
                g_st[0] = g_st[0] * g_st[0];
                double t = g_st[0];
                g_st[0] = g_st[2], g_st[2] = t;
                int64_t ti = g_st_i64[0];
                g_st_i64[0] = g_st_i64[2], g_st_i64[2] = ti;
                g_st[1] = g_st[1] + g_st[0];
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_st[1] = g_st[1] + g_st[0];
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_st[0] = sqrt(g_st[0]);
                (void)fp_pop_impl(g_st, &g_fp_top);  /* the caller's fstp st(0) */
            }
            g_eax = d3, g_ecx = v3;
            flags_add(S - 0x10, 0x10);
            MEM32(S - 4) = S + 0x4c, MEM32(S - 8) = model, MEM32(S - 0xc) = d3;
            g_edx = model;
            gcall(S - 0xc, m_70);
        }
        const uint32_t cf = (uint32_t)(edi + 0x20u < edi);
        edi += 0x20;
        g_flag_k = FK_DEC, g_flag_a = ebx, g_flag_b = 1, g_flag_cf = cf;   /* dec ebx */
        if (!--ebx)
            break;
    }
    g_ebx = 0, g_edi = edi;
    g_eax = d3, g_ecx = v3;
    MEM32(S - 4) = d3;
    gcall(S - 4, m_6c);                             /* the batch drawn */
    MEM32(S - 4) = 1, MEM32(S - 8) = d2, g_eax = d2, g_edx = v2;
    gcall(S - 8, m_fc);
    g_edi = edi0, g_esi = esi0, g_ebx = ebx0;        /* pop edi, esi, ebx */
    flags_add(L, 0x70);
    g_esp = E + 0xc;
    return 1;
}

/* the vector helpers 0x454cf0 and 0x45d4a0 call, inline: each as its lifted
 * code leaves the machine (the return slot below esp, eax, the xmm lanes,
 * the x87 pushes and pops with the popped slots' contents, the globals the
 * square root and the reciprocal go through); esp is the caller's at the call */
static inline void inl_46b730(void)              /* out = a - b (SSE) */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    vec3_at(g_esp - 4, 1);
}
static inline void inl_len2(int root)            /* 0x46b7c0 (x² + y² + z², x87), 0x46b7a0 its square root */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    const uint32_t a = MEM32(g_esp);
    g_eax = a;
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a));
    g_st[0] *= g_st[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a + 4));
    g_st[0] *= g_st[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a + 8));
    g_st[0] *= g_st[0];
    {
        const double t = g_st[0];
        g_st[0] = g_st[2], g_st[2] = t;
        const int64_t ti = g_st_i64[0];
        g_st_i64[0] = g_st_i64[2], g_st_i64[2] = ti;
    }
    double v = fp_pop_impl(g_st, &g_fp_top);
    g_st[0] += v;
    v = fp_pop_impl(g_st, &g_fp_top);
    g_st[0] += v;
    if (root)
        g_st[0] = sqrt(g_st[0]);
}
static inline void inl_46b660(void)              /* cvtss2si */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    g_eax = (uint32_t)hle_cvt_i32((double)hle_f32(g_esp));
}
static inline void inl_46b580(void)              /* sqrtss through [0x5085c4], then fld */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    g_xmm[0].f32[0] = (float)sqrtf(hle_f32(g_esp));
    hle_touch(0x5085C4u, 4);
    MEM32(0x5085C4u) = g_xmm[0].u32[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5085C4u));
}
static inline void inl_46b5a0(void)              /* rcpss through [0x5085cc], then fld */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    g_xmm[0].f32[0] = (float)sse_rcpf(hle_f32(g_esp));
    hle_touch(0x5085CCu, 4);
    MEM32(0x5085CCu) = g_xmm[0].u32[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5085CCu));
}

/* exe:0x4547b0 (ecx the pass's object, scale, index, an object), thiscall
 * ret 0xc: the second grid pass (0x454500's sibling), once a frame where the
 * championship's longest course draws: the 3D device's +0x94, the fourth
 * argument's method +0xc, the index's 64-byte block copied (+0x12c to +0x1ac)
 * and given to the device's +0x8c; [obj+0x23c+4i] = 1, the table entry
 * [0x505218+4i] taken and cleared; by the low four bits of
 * [obj+0x5c+52i]: 8 or 9, [obj+0x22c+4i] = 1 and 0x453c00, then when it
 * answers 0x454c20 (the index's point obj+0x38+16i) into the table, with its
 * +4 into +0x23c and +0x22c cleared; otherwise +0x22c cleared, 0x4544c0 (an
 * origin at esp+0x10 from (0, 0, 6.0)) plus the index's point. Then the
 * device's +0x98; with +0x22c set, nothing more. Else n = min(+0x23c times the
 * scale, 0x12b) items of 0x60 bytes from [obj+0x24] (+0x30 or, index 0,
 * +0x20 being the slot used); `changed` the table entry against the one taken.
 * A table entry: each item's slot keeps its former point (or 100000.0 three
 * times when changed) 0x20 further, takes the entry's 8-byte pairs and a
 * height from the x87 sum of +4, the entry's [0x505218/0x50521c]+0xc and the
 * float at 0x49acd0. None: each item put on the 8-unit grid by 0x454360
 * (out esp+0x40, the item, the origin) plus the origin (0x46b6f0), into the
 * slot after the former point is kept. Every step as the lifted code makes it;
 * the items but the last get only 0x454360's result (place_fast), the last its
 * whole run (2026-11-06: ~250 items a frame, 1.2 ms on the console). */
static int hle_4547b0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t obj = g_ecx, scale = MEM32(E + 4), idx = MEM32(E + 8), a3 = MEM32(E + 0xc);
    const uint32_t d3 = MEM32(0x50B114u), v3 = MEM32(d3);
    const uint32_t m94 = MEM32(v3 + 0x94), m8c = MEM32(v3 + 0x8c), m98 = MEM32(v3 + 0x98), mc = MEM32(MEM32(a3) + 0xc);
    if (!icall_fn4(m94) || !icall_fn4(m8c) || !icall_fn4(m98) || !icall_fn4(mc))
        return 0;                               /* before anything is written */
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t L = E - 0x50;
    MEM32(E - 0x44) = ebx0, MEM32(E - 0x48) = ebp0, MEM32(E - 0x4c) = esi0, MEM32(E - 0x50) = edi0;
    g_ebp = obj;
    MEM32(L - 4) = d3;                          /* (d3) +0x94 */
    g_eax = d3, g_ecx = v3;
    gcall(L - 4, m94);
    g_ecx = a3, g_edx = MEM32(a3);              /* the argument's +0xc */
    gcall(L, mc);
    /* the index's block */
    const uint32_t blk = (idx << 6) + obj;
    const uint32_t src = blk + 0x12c, dst = blk + 0x1ac;
    hle_touch(src, 0x40);                       /* the device's +0x8c rewrites it: the check puts it back */
    hle_touch(dst, 0x40);
    for (uint32_t k = 0; k < 0x40; k += 4)
        MEM32(dst + k) = MEM32(src + k);
    g_ebx = idx, g_eax = d3, g_ecx = v3, g_edx = src, g_esi = src + 0x40, g_edi = dst + 0x40;
    MEM32(L - 4) = src, MEM32(L - 8) = d3;      /* (d3, block) +0x8c */
    gcall(L - 8, m8c);
    const uint32_t a23c = obj + idx * 4u + 0x23c, a22c = obj + idx * 4u + 0x22c, tab = 0x505218u + idx * 4u;
    hle_touch(a23c, 4), hle_touch(a22c, 4), hle_touch(tab, 4), hle_touch(obj + idx * 4u + 0x30, 4);
    MEM32(a23c) = 1;
    const uint32_t old = MEM32(tab);
    MEM32(tab) = 0;
    const uint32_t mode = MEM32(obj + idx * 52u + 0x5c) & 0xF;
    MEM32(L + 0x10) = 0, MEM32(L + 0x14) = 0, MEM32(L + 0x18) = 0x40C00000u;
    g_esi = old, g_edi = 0, g_edx = idx * 3u, g_ecx = 1, g_eax = mode;
    if (mode == 8 || mode == 9) {
        MEM32(a22c) = 1;
        call_at(L, sub_00453C00);
        if (g_eax) {
            const uint32_t pt = (idx << 4) + obj + 0x38;
            g_ecx = idx << 4, g_edx = pt;
            MEM32(L - 4) = pt;
            call_at(L - 4, sub_00454C20);
            g_esp = L;
            MEM32(tab) = g_eax;
            if (g_eax) {
                g_eax = MEM32(g_eax + 4);
                MEM32(a23c) = g_eax;
                MEM32(a22c) = 0;
            }
        }
    } else {
        MEM32(L - 4) = a3, MEM32(L - 8) = L + 0x10;
        g_ecx = obj, g_edx = L + 0x10;
        MEM32(a22c) = 0;
        call_at(L - 8, sub_004544C0);
        const uint32_t pt = (idx << 4) + obj + 0x38;
        MEM32(L - 4) = pt, MEM32(L - 8) = L + 0x10, MEM32(L - 0xc) = L + 0x10, MEM32(L - 0x10) = RECOMP_RETADDR;
        vec3_at(L - 0x10, 0);                   /* the origin plus the index's point (0x46b6f0) */
    }
    g_eax = d3, g_ecx = v3;
    MEM32(L - 4) = d3;
    gcall(L - 4, m98);                          /* (d3) +0x98 */
    g_esp = L;
    if (MEM32(a22c) != 0) {
        goto out;
    }
    {
        const uint32_t now = MEM32(tab);
        const uint32_t changed = now != old;
        const uint32_t prod = MEM32(a23c) * scale;
        uint32_t n = (int32_t)prod >= 0x12c ? 0x12bu : prod;
        MEM32(L + 0x5c) = changed;
        MEM32(obj + idx * 4u + 0x30) = n;
        WORK_ADD(WK_GRID_ITEMS, n);
        uint32_t esi = MEM32(obj + 0x24);
        g_edx = changed;
        hle_touch(esi, 0x60u * (n & 0xFFFFu));
        if (now) {                              /* the table's entry */
            uint32_t ecx = MEM32(now + 0x18);
            const uint32_t bo = idx ? 0x30u : 0x20u, hs = idx ? 0x50521Cu : 0x505218u;
            uint32_t eax = esi + bo, ebx = 0, ebp = obj;
            for (;;) {
                const uint32_t q = eax + 0x20;
                if (changed) {
                    MEM32(L + 0x20) = MEM32(L + 0x24) = MEM32(L + 0x28) = 0x47C35000u;
                    MEM32(q) = MEM32(q + 4) = MEM32(q + 8) = 0x47C35000u;
                    ebx = MEM32(L + 0x2c);
                } else {
                    MEM32(q) = MEM32(eax);
                    MEM32(q + 4) = MEM32(eax + 4);
                    ebp = MEM32(eax + 8);
                    ebx = MEM32(eax + 0xc);
                    MEM32(q + 8) = ebp;
                }
                MEM32(q + 0xc) = ebx;
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(eax - bo + 4));
                MEM32(eax) = MEM32(ecx);
                const uint32_t h = MEM32(hs);
                g_st[0] = g_st[0] + (double)hle_f32(h + 0xc);
                ecx += 8, eax += 0x60;
                const uint32_t cnt = n;
                g_st[0] = g_st[0] + (double)hle_f32(0x49ACD0u);
                hle_put_f32(eax - 0x5c, (float)fp_pop_impl(g_st, &g_fp_top));
                MEM32(eax - 0x58) = MEM32(ecx - 4);
                n = cnt - 1;
                if (!n) {
                    g_eax = eax, g_ecx = ecx, g_esi = MEM32(ecx - 4), g_ebx = ebx, g_ebp = ebp;
                    break;
                }
            }
        } else {                                /* each item on the grid */
            MEM32(L + 0x40) = MEM32(L + 0x44) = MEM32(L + 0x48) = 0;
            uint32_t ebx = esi + (idx ? 0x30u : 0x20u);
            for (;;) {
                const uint32_t q = ebx + 0x20;
                uint32_t w3;
                if (changed) {
                    MEM32(L + 0x30) = MEM32(L + 0x34) = MEM32(L + 0x38) = 0x47C35000u;
                    w3 = MEM32(L + 0x3c);
                    MEM32(q) = MEM32(q + 4) = MEM32(q + 8) = 0x47C35000u;
                } else {
                    MEM32(q) = MEM32(ebx), MEM32(q + 4) = MEM32(ebx + 4), MEM32(q + 8) = MEM32(ebx + 8);
                    w3 = MEM32(ebx + 0xc);
                }
                MEM32(q + 0xc) = w3;
                /* 0x454360 (out L+0x40, the item, the origin L+0x10) */
                MEM32(L - 4) = L + 0x10, MEM32(L - 8) = esi, MEM32(L - 0xc) = L + 0x40, MEM32(L - 0x10) = RECOMP_RETADDR;
                g_ecx = obj, g_esi = esi, g_edi = n, g_ebx = ebx;
                if (idx)
                    g_eax = changed ? 0x47C35000u : w3, g_edx = L + 0x40;
                else
                    g_eax = L + 0x10, g_edx = changed ? 0x47C35000u : w3;
                g_esp = L - 0x10;
                if (!(n > 1 && place_fast(L + 0x40, esi, L + 0x10)) && !hle_454360()) {
                    g_esp = L - 0xc;
                    call_at(L - 0xc, sub_00454360);
                }
                g_esp = L;
                /* out plus the origin (0x46b6f0) at L+0x20, then into the slot */
                MEM32(L + 0x20) = MEM32(L + 0x10), MEM32(L + 0x24) = MEM32(L + 0x14);
                MEM32(L + 0x28) = MEM32(L + 0x18), MEM32(L + 0x2c) = MEM32(L + 0x1c);
                MEM32(L - 4) = L + 0x20, MEM32(L - 8) = L + 0x40, MEM32(L - 0xc) = L + 0x20, MEM32(L - 0x10) = RECOMP_RETADDR;
                vec3_at(L - 0x10, 0);
                const uint32_t r0 = MEM32(L + 0x20), r1 = MEM32(L + 0x24), r2 = MEM32(L + 0x28), r3 = MEM32(L + 0x2c);
                MEM32(ebx) = r0, MEM32(ebx + 4) = r1, MEM32(ebx + 8) = r2, MEM32(ebx + 0xc) = r3;
                if (idx)
                    g_ecx = ebx, g_edx = r2, g_eax = r3;
                else
                    g_eax = ebx, g_ecx = r2, g_edx = r3;
                esi += 0x60, ebx += 0x60;
                const uint32_t cnt = n;
                n = cnt - 1;
                if (!n) {
                    g_esi = esi, g_ebx = ebx;
                    break;
                }
            }
        }
    }
out:                                            /* the loops' flags: the add below's */
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;   /* pop edi, esi, ebp, ebx */
    flags_add(L + 0x10, 0x40);                  /* add esp, 0x40 */
    g_esp = E + 0x10;
    return 1;
}

/* exe:0x45d4a0 (ecx an object, a point), thiscall ret 4, ~5 a frame on the
 * championship's longest course: nothing when [[0x50afdc]+0x4c] is zero or
 * the mode's table ([0x50b108]: mode +0x38, +0x54, +0x58; entries of 12
 * bytes at 0x4cf410 for mode 0, else at 0x4cf4dc: by +0x54 times 3 for any
 * mode but 6 and 9, by (+0x54 times 3 plus +0x58) for those) gives no model
 * (its first word set: [0x4cacb8 + 4 (+8 + 4 +4)], else [0x4caca8 + 4 +8]).
 * Else the 3D device ([0x50b114]) +0x90, then for each of the object's 128
 * slots from +0x2068 up to the first empty one: an entry with a model (+0x2c)
 * and +0x28 clear whose x/z distance to the point (0x46b7a0 on (dx, 0, dz),
 * dx, dz rounded to float) is not above the float at 0x4956fc: +0x90, +0xa8
 * (its x, y, z), +0xe8 (into esp+0x20, 0), +0xf8 (the sphere esp+0x20 with
 * +0x1c), visible: [0x50b124]'s +0x1c (the model's first word, +0x1c, +0x20,
 * the model's +0xc | 4, then three zeros), +0x98. At the end +0x98. Every
 * step as the lifted code makes it; the distance's helper inline. */
static int hle_45d4a0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t obj = g_ecx, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi, ebp0 = g_ebp;
    const uint32_t L0 = E - 0x4c;               /* esp after the three pushes */
    uint32_t eax = MEM32(0x50AFDCu), ecx = MEM32(eax + 0x4c), edx = g_edx;
    int go = 0;
    if (ecx) {
        const uint32_t st = MEM32(0x50B108u), mode = MEM32(st + 0x38), a54 = MEM32(st + 0x54);
        const int six = mode == 6 || mode == 9;
        const uint32_t a = !six ? (mode == 0 ? a54 * 12u + 0x4CF410u : a54 * 36u + 0x4CF4DCu)
                                : (a54 * 3u + MEM32(st + 0x58)) * 12u + 0x4CF4DCu;
        if (MEM32(a)) {
            const uint32_t c4 = MEM32(a + 4);
            edx = MEM32(a + 8);
            eax = edx + c4 * 4u;
            ecx = MEM32(eax * 4u + 0x4CACB8u);
            go = ecx != 0;
        } else {
            ecx = MEM32(a + 8);
            eax = MEM32(ecx * 4u + 0x4CACA8u);
            edx = (mode == 0 || six) ? mode : a54 * 9u;
            go = eax != 0;
        }
    }
    uint32_t d3 = 0, v3 = 0, m90 = 0, m98 = 0, ma8 = 0, me8 = 0, mf8 = 0, dr = 0, m1c = 0;
    if (go) {                                   /* every method, looked up before anything is written */
        d3 = MEM32(0x50B114u), v3 = MEM32(d3), dr = MEM32(0x50B124u);
        if (!dr)
            return 0;
        m90 = MEM32(v3 + 0x90), m98 = MEM32(v3 + 0x98), ma8 = MEM32(v3 + 0xa8), me8 = MEM32(v3 + 0xe8);
        mf8 = MEM32(v3 + 0xf8), m1c = MEM32(MEM32(dr) + 0x1c);
        if (!icall_fn4(m90) || !icall_fn4(m98) || !icall_fn4(ma8) || !icall_fn4(me8) || !icall_fn4(mf8) || !icall_fn4(m1c))
            return 0;
    }
    MEM32(E - 0x44) = ebx0, MEM32(E - 0x48) = esi0, MEM32(E - 0x4c) = edi0;
    g_edi = obj;
    if (go) {
        const uint32_t st = MEM32(0x50B108u), mode = MEM32(st + 0x38);
        g_ebx = (mode == 6 || mode == 9) ? MEM32(st + 0x58) : ebx0;
        g_esi = st;
        const uint32_t L = L0 - 4, p = MEM32(E + 4);
        MEM32(L) = ebp0;                        /* push ebp */
        MEM32(L + 0x10) = 0, MEM32(L + 0x14) = 0, MEM32(L + 0x18) = 0;
        MEM32(L - 4) = d3;
        g_eax = d3, g_ecx = ecx, g_edx = v3;
        gcall(L - 4, m90);
        uint32_t ebp = p, esi = obj + 0x2068;
        for (uint32_t ebx = 0; ebx < 0x80; ebx++, esi += 4) {
            g_ebx = ebx, g_esi = esi, g_ebp = ebp;
            const uint32_t it = MEM32(esi);
            g_eax = it;
            if (!it)
                break;
            const uint32_t mdl = MEM32(it + 0x2c);
            g_ecx = mdl;
            if (!mdl)
                continue;
            g_edi = MEM32(mdl);
            g_ecx = MEM32(it + 0x28);
            if (g_ecx)
                continue;
            /* (dx, 0, dz) at L+0x10, its length against the float at 0x4956fc */
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(it));
            g_st[0] -= (double)hle_f32(p);
            g_edx = L + 0x10;
            MEM32(L - 4) = L + 0x10;
            hle_put_f32(L + 0x10, (float)fp_pop_impl(g_st, &g_fp_top));
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(it + 8));
            MEM32(L + 0x14) = 0;
            g_st[0] -= (double)hle_f32(p + 8);
            hle_put_f32(L + 0x18, (float)fp_pop_impl(g_st, &g_fp_top));
            g_esp = L - 4;
            inl_len2(1);
            const int c = FPU_CMP(g_st[0], (double)hle_f32(0x4956FCu));
            (void)fp_pop_impl(g_st, &g_fp_top);
            g_esp = L;
            g_eax = (g_eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
            if (!((g_eax >> 8) & 0x41u))
                continue;
            MEM32(L - 4) = d3, g_eax = d3, g_ecx = v3;
            gcall(L - 4, m90);
            {
                const uint32_t i2 = MEM32(esi);
                MEM32(L - 4) = MEM32(i2 + 8), MEM32(L - 8) = MEM32(i2 + 4), MEM32(L - 0xc) = MEM32(i2), MEM32(L - 0x10) = d3;
                g_ebp = MEM32(i2 + 4), g_eax = MEM32(i2), g_ecx = d3, g_edx = v3;
                gcall(L - 0x10, ma8);
            }
            MEM32(L - 4) = 0, MEM32(L - 8) = L + 0x20, MEM32(L - 0xc) = d3;
            g_eax = d3, g_ecx = v3, g_edx = L + 0x20;
            gcall(L - 0xc, me8);
            MEM32(L + 0x2c) = MEM32(MEM32(esi) + 0x1c);
            MEM32(L - 4) = L + 0x20, MEM32(L - 8) = d3;
            g_eax = d3, g_ecx = L + 0x20, g_edx = v3;
            gcall(L - 8, mf8);
            if (g_eax) {
                const uint32_t m = g_edi, i3 = MEM32(esi);
                MEM32(L + 0x30) = MEM32(m);
                MEM32(L + 0x40) = 0, MEM32(L + 0x44) = 0, MEM32(L + 0x48) = 0;
                MEM32(L + 0x34) = MEM32(i3 + 0x1c);
                MEM32(L + 0x38) = MEM32(i3 + 0x20);
                const uint32_t f = MEM32(m + 0xc) | 4u;
                MEM32(L + 0x3c) = f;
                MEM32(L - 4) = L + 0x30, MEM32(L - 8) = dr;
                g_eax = dr, g_ecx = MEM32(dr), g_edx = L + 0x30;
                gcall(L - 8, m1c);
            }
            MEM32(L - 4) = d3, g_eax = d3, g_ecx = v3;
            gcall(L - 4, m98);
            ebp = MEM32(L + 0x54);
        }
        g_ebp = ebp;
        MEM32(L - 4) = d3, g_eax = d3, g_edx = v3;
        gcall(L - 4, m98);
    } else {
        g_eax = eax, g_ecx = ecx, g_edx = edx;
    }
    g_edi = edi0, g_esi = esi0, g_ebx = ebx0, g_ebp = ebp0;     /* pop (ebp,) edi, esi, ebx */
    flags_add(E - 0x40, 0x40);
    g_esp = E + 8;
    return 1;
}

/* A method of a COM object, through icall_fn: the lifted code's RECOMP_ICALL
 * on an unknown target would fail the same way. */
static recomp_func_t icall_must(uint32_t va, uint32_t site)
{
    recomp_func_t f = icall_fn(va);
    if (!f) {
        fprintf(stderr, "[hle] exe: the indirect call at 0x%08x to 0x%08x has no target\n", site, va);
        abort();
    }
    return f;
}

/* exe:0x46cfc0 (ecx an object, list, count, a third argument), thiscall ret
 * 0xc, once a frame from the scene walk (0x47bff5, 0x47c035): count zero,
 * nothing (eax 0, the flags of test eax, eax). Else [this+0x214] = 0,
 * [this+0x9a80] = -1, then for each 20-byte entry of the list (its first
 * word an item, then 16 bytes at +4): an item whose +0xc is not -1 and whose
 * flag word [[this+0x18] + 4 * that] has bit 8 goes to 0x46d8f0 (thiscall
 * this, item); any other to 0x46cdd0 (thiscall this, item), then the object
 * [this+8]'s method +0x20 (it, the entry's +4), 0x4810b0 (thiscall the third
 * argument, item) and the object [this]'s method +0x64 (it, [item]); the
 * count in its argument slot decremented each time (dec: the carry as the
 * last callee left it). Then 0x46cec0 (thiscall this). Registers at each call
 * as the lifted code has them (the callees' own pushes are compared by the
 * check); after the loop, as 0x46cec0 leaves them, edi, esi, ebp, ebx popped.
 * (2026-11-05: the slow frames' per-object code; rules.md « Game HLE ».) */
static int hle_46cfc0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t cnt = MEM32(sp + 8), edi0 = g_edi, self = g_ecx;
    MEM32(sp - 4) = edi0;                       /* mov eax, [esp+8]; test eax, eax; push edi; mov edi, ecx */
    g_eax = cnt;
    hle_flags_test(cnt);
    if (!cnt) {                                 /* je: pop edi; ret 0xc */
        g_esp = sp + 0x10;
        return 1;
    }
    MEM32(sp - 8) = g_ebx;                      /* push ebx; mov ebx, [esp+0xc]; push ebp; push esi */
    MEM32(sp - 0xc) = g_ebp;
    MEM32(sp - 0x10) = g_esi;
    g_ebx = MEM32(sp + 4);
    g_edi = self, g_esp = sp - 0x10;
    hle_touch(self + 0x214, 4);
    MEM32(self + 0x214) = 0;
    hle_touch(self + 0x9A80, 4);
    MEM32(self + 0x9A80) = 0xFFFFFFFFu;
    for (;;) {
        /* the registers as the callees left them (ebx, esi, edi, ebp: kept by them) */
        const uint32_t edi = g_edi, esi = MEM32(g_ebx), item_c = MEM32(esi + 0xC), ebp = g_ebx + 4;
        g_ebx += 0x14;
        g_esi = esi, g_ebp = ebp, g_eax = item_c;
        int special = 0;
        if (item_c != 0xFFFFFFFFu) {
            const uint32_t tab = MEM32(edi + 0x18);
            g_ecx = tab;
            special = (MEM8(tab + item_c * 4) & 8) != 0;
        }
        uint32_t e = g_esp;
        if (special) {                          /* push esi; mov ecx, edi; call 0x46d8f0 */
            MEM32(e - 4) = esi;
            g_ecx = edi;
            RECOMP_CALL_SITE(0x0046D007u);
            call_at(e - 4, sub_0046D8F0);
        } else {
            MEM32(e - 4) = esi;                 /* push esi; mov ecx, edi; call 0x46cdd0 */
            g_ecx = edi;
            RECOMP_CALL_SITE(0x0046D011u);
            call_at(e - 4, sub_0046CDD0);
            const uint32_t obj = MEM32(g_edi + 8), vt = MEM32(obj);  /* push ebp; push eax; call [edx+0x20] */
            e = g_esp;
            MEM32(e - 4) = g_ebp, MEM32(e - 8) = obj;
            g_eax = obj, g_edx = vt;
            RECOMP_CALL_SITE(0x0046D01Bu);
            call_at(e - 8, icall_must(MEM32(vt + 0x20), 0x0046D018u));
            e = g_esp;                          /* mov ecx, [esp+0x1c]; push esi; call 0x4810b0 */
            g_ecx = MEM32(e + 0x1C);
            MEM32(e - 4) = g_esi;
            RECOMP_CALL_SITE(0x0046D025u);
            call_at(e - 4, sub_004810B0);
            const uint32_t edx = MEM32(g_esi), o2 = MEM32(g_edi), vt2 = MEM32(o2);   /* push edx; push eax; call [ecx+0x64] */
            e = g_esp;
            MEM32(e - 4) = edx, MEM32(e - 8) = o2;
            g_edx = edx, g_eax = o2, g_ecx = vt2;
            RECOMP_CALL_SITE(0x0046D030u);
            call_at(e - 8, icall_must(MEM32(vt2 + 0x64), 0x0046D02Du));
        }
        e = g_esp;                              /* dec dword [esp+0x18]; jne */
        const uint32_t old = MEM32(e + 0x18);
        MEM32(e + 0x18) = old - 1;
        g_flag_k = FK_DEC, g_flag_a = old, g_flag_b = 1;
        if (old == 1)
            break;
    }
    g_ecx = g_edi;                              /* mov ecx, edi; call 0x46cec0 */
    RECOMP_CALL_SITE(0x0046D03Du);
    call_at(g_esp, sub_0046CEC0);
    {                                           /* pop esi, ebp, ebx, edi; ret 0xc */
        const uint32_t e = g_esp;
        g_esi = MEM32(e), g_ebp = MEM32(e + 4), g_ebx = MEM32(e + 8), g_edi = MEM32(e + 0xC);
        g_esp = e + 0x10 + 4 + 0xC;
    }
    return 1;
}

/* exe:0x45e2f0 (ecx an object), thiscall, a method (0x49db90): [this+0x5c] =
 * [[this+0xc]+0x1c]; the 3D device [0x50b114]'s +0x100 on the sphere at
 * this+0x50 with far 10000.0 (MGameGL's 0x10003e30); when visible, the
 * device's +0x90, its +0xa0 (this+0x10), 0x46cef0 (thiscall [0x50b110],
 * [this+0xc]) and its +0x98. The sphere test goes straight to MGameGL's
 * routine as from 0x452af0 (not in check builds). ~30 calls a race frame.
 * (2026-11-05: the slow frames' per-object code.) */
static int hle_45e2f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, dev = MEM32(0x50B114u), vt = MEM32(dev);
    const recomp_func_t m100 = icall_fn(MEM32(vt + 0x100));
    if (!m100)
        return 0;                               /* before anything is written */
    const uint32_t esi0 = g_esi;
    MEM32(sp - 4) = esi0;                       /* push esi; mov esi, ecx */
    const uint32_t ecx = MEM32(MEM32(self + 0xC) + 0x1C);
    hle_touch(self + 0x5C, 4);
    MEM32(self + 0x5C) = ecx;
    MEM32(sp - 8) = 0x461C4000u;                /* push 10000.0; lea ecx, [esi+0x50]; push ecx; push eax */
    MEM32(sp - 0xc) = self + 0x50;
    MEM32(sp - 0x10) = dev;
    g_esi = self, g_eax = dev, g_edx = vt, g_ecx = self + 0x50;
    RECOMP_CALL_SITE(0x0045E313u);
    MEM32(sp - 0x14) = RECOMP_RETADDR;
    g_esp = sp - 0x14;
    {
        const uint32_t caller = g_cur_func;
#ifdef SR2_HLE_DIRECT
        if (!(m100 == sr2_hle_e30_lifted && sr2_hle_e30_native()))
#endif
            m100();
        g_cur_func = caller;
    }
    hle_flags_test(g_eax);                      /* test eax, eax */
    if (g_eax) {
        uint32_t e = g_esp, d = MEM32(0x50B114u), v = MEM32(d);   /* push eax; call [edx+0x90] */
        MEM32(e - 4) = d;
        g_eax = d, g_edx = v;
        RECOMP_CALL_SITE(0x0045E325u);
        call_at(e - 4, icall_must(MEM32(v + 0x90), 0x0045E31Fu));
        e = g_esp, d = MEM32(0x50B114u), v = MEM32(d);            /* lea edx, [esi+0x10]; push edx; push eax; call [ecx+0xa0] */
        MEM32(e - 4) = g_esi + 0x10, MEM32(e - 8) = d;
        g_eax = d, g_ecx = v, g_edx = g_esi + 0x10;
        RECOMP_CALL_SITE(0x0045E337u);
        call_at(e - 8, icall_must(MEM32(v + 0xA0), 0x0045E331u));
        e = g_esp;                                                /* mov eax, [esi+0xc]; mov ecx, [0x50b110]; push eax; call */
        g_eax = MEM32(g_esi + 0xC), g_ecx = MEM32(0x50B110u);
        MEM32(e - 4) = g_eax;
        RECOMP_CALL_SITE(0x0045E346u);
        call_at(e - 4, sub_0046CEF0);
        e = g_esp, d = MEM32(0x50B114u), v = MEM32(d);            /* push eax; call [ecx+0x98] */
        MEM32(e - 4) = d;
        g_eax = d, g_ecx = v;
        RECOMP_CALL_SITE(0x0045E354u);
        call_at(e - 4, icall_must(MEM32(v + 0x98), 0x0045E34Eu));
    }
    g_esi = MEM32(g_esp);                       /* pop esi; ret */
    g_esp = g_esp + 8;
    return 1;
}

/* fnstsw ax after an x87 compare, as the lift writes it: ax's C0/C2/C3 bits
 * (less 0x0100, equal 0x4000, unordered 0x4500), the TOP field left zero */
static inline uint32_t fnstsw_ax(uint32_t eax, double a, double b)
{
    const int c = FPU_CMP(a, b);
    return (eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
}

/* exe:0x491670 (c0, c1, t), cdecl: the two packed colours' red, green and
 * blue fields (c & 0xff0000, 0xff00, 0xff), c1's minus c0's converted to
 * float (cvtsi2ss: exact, under 2^24), times t, back to integers (cvtss2si),
 * added to c0's fields, masked and packed. ebx, esi, edi pushed and popped;
 * eax the result (the flags of its last or), ecx the blue field, edx the
 * red's scaled difference; xmm0-2's lane 0 the three products (cvtsi2ss and
 * mulss leave lanes 1-3). ~1 000 calls a frame in the 10-year championship's
 * courses (2026-11-05, console: up to 4.8 ms a frame). */
static void cblend_at(uint32_t sp)
{
    const uint32_t a = MEM32(sp + 4), b = MEM32(sp + 8);
    const float t = hle_f32(sp + 0xc);
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_esi, MEM32(sp - 0xc) = g_edi;   /* push ebx, esi, edi */
    const uint32_t r0 = a & 0xFF0000u, g0 = a & 0xFF00u, b0 = a & 0xFFu;
    const int32_t dr = (int32_t)((b & 0xFF0000u) - r0), dg = (int32_t)((b & 0xFF00u) - g0), db = (int32_t)((b & 0xFFu) - b0);
    const float pr = (float)dr * t, pg = (float)dg * t, pb = (float)db * t;
    g_xmm[0].f32[0] = pr, g_xmm[1].f32[0] = pg, g_xmm[2].f32[0] = pb;
    const uint32_t er = (uint32_t)hle_cvt_i32((double)pr), eg = (uint32_t)hle_cvt_i32((double)pg);
    const uint32_t eb = (uint32_t)hle_cvt_i32((double)pb);
    const uint32_t r = ((r0 + er) & 0xFF0000u) | ((g0 + eg) & 0xFF00u) | ((b0 + eb) & 0xFFu);
    g_eax = r, g_ecx = (b0 + eb) & 0xFFu, g_edx = er;
    hle_flags_test(r);                          /* or eax, ecx */
}

/* cvtss2si of a float in MXCSR's default rounding (nearest, ties to even),
 * without the double: the hardware's chop, then the fraction (exact in float
 * when |v| < 2^31) decides; anything else through hle_cvt_i32. All 2^32
 * floats equal to hle_cvt_i32 (2026-11-06, the PC, mode 0). */
static inline int32_t hle_cvtf_rne(float v)
{
    if (v > -2147483648.0f && v < 2147483648.0f) {
        const int32_t t = (int32_t)v;
        const float f = v - (float)t;
        if (f > 0.5f || (f == 0.5f && (t & 1)))
            return t + 1;
        if (f < -0.5f || (f == -0.5f && (t & 1)))
            return t - 1;
        return t;
    }
    return hle_cvt_i32((double)v);
}

/* 0x491670's colour alone (no register, flag or stack slot), MXCSR's
 * rounding mode 0 only */
static inline uint32_t cblend_value(uint32_t a, uint32_t b, float t)
{
    const uint32_t r0 = a & 0xFF0000u, g0 = a & 0xFF00u, b0 = a & 0xFFu;
    const int32_t dr = (int32_t)((b & 0xFF0000u) - r0), dg = (int32_t)((b & 0xFF00u) - g0), db = (int32_t)((b & 0xFFu) - b0);
    const uint32_t er = (uint32_t)hle_cvtf_rne((float)dr * t), eg = (uint32_t)hle_cvtf_rne((float)dg * t);
    const uint32_t eb = (uint32_t)hle_cvtf_rne((float)db * t);
    return ((r0 + er) & 0xFF0000u) | ((g0 + eg) & 0xFF00u) | ((b0 + eb) & 0xFFu);
}

#ifdef SR2_WORK
uint32_t sr2_work_scratch[4096];                 /* 0x4810b0's warm re-run writes here, never guest memory */
#endif

/* the same colour when |t| <= 100 (2026-11-06, the console: 753 ns a vertex,
 * 364 warm): no compare, no branch; each product (a float) rounded to the
 * nearest integer, ties to even, by the double addition of 1.5 x 2^52 (exact
 * below 2^51; |product| <= 0xff0000 x 100 < 2^31). 400 M random cases and
 * the edges equal to cblend_value (scratchpad test, the PC) */
static inline int32_t rne_d(double v)
{
    return (int32_t)((v + 6755399441055744.0) - 6755399441055744.0);
}
static inline uint32_t cblend_fast(uint32_t a, uint32_t b, float t)
{
    const uint32_t r0 = a & 0xFF0000u, g0 = a & 0xFF00u, b0 = a & 0xFFu;
    const int32_t dr = (int32_t)((b & 0xFF0000u) - r0), dg = (int32_t)((b & 0xFF00u) - g0), db = (int32_t)((b & 0xFFu) - b0);
    const uint32_t er = (uint32_t)rne_d((double)((float)dr * t)), eg = (uint32_t)rne_d((double)((float)dg * t));
    const uint32_t eb = (uint32_t)rne_d((double)((float)db * t));
    return ((r0 + er) & 0xFF0000u) | ((g0 + eg) & 0xFF00u) | ((b0 + eb) & 0xFFu);
}

static int hle_491670(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    cblend_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* exe:0x4810b0 (ecx an object, item), thiscall ret 4, per object from
 * 0x46cfc0: an object's vertex colours faded between two colour sets.
 * [0x553510] zero: nothing. Else [this+0xe4] = 0; d = (float)([this+0xd4] -
 * [item+0x70]) into the argument's slot, |d| (0x46b650, x87) against the float
 * at 0x495314: above it, a counter [this+0xd0] below [0x5b9584] with
 * [item+0x74] zero is incremented and the flag set to 1, else nothing more
 * (the x87 value popped). Then [item+0x70] = [this+0xd4], [item+0x74] = the
 * flag; |d| equal to the float at 0x4952f4 (or unordered): done. Else, the
 * mesh [[item]] (its vertices [mesh], count [mesh+0xc]): t = [this+0xd4]
 * equal to 0x495314's float with bit 4 of [[this+0xc4]]: each vertex's +0x14
 * set to 0x505050; otherwise each vertex's colour (+0x10) = 0x491670(the
 * colour set [this+0xd8]'s, [this+0xdc]'s, both rebased by [mesh] - [this],
 * t) | 0xff000000. The pushed ecx slot holds [this+0xd4] (popped into ecx);
 * eax as fnstsw leaves it on the early paths; the x87 two deep. Declines a
 * mesh of no vertex (the lifted loop would run 2^32 times). Writes the
 * object's +0xd0/+0xe4, the item's +0x70/+0x74 and the mesh's vertices. */
static int hle_4810b0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, item = MEM32(sp + 4), on = MEM32(0x553510u);
    WORK_ADD(WK_FADE_CALLS, 1);
    if (on) {                                   /* the mesh's count, checked before anything is written */
        const float d4 = hle_f32(self + 0xD4);
        const float df = (float)((double)d4 - (double)hle_f32(item + 0x70));
        const double ad = fabs((double)df);
        if (!(ad == (double)hle_f32(0x4952F4u)) && ad == ad && MEM32(MEM32(item) + 0xC) == 0)
            return 0;
    }
    const uint32_t ecx0 = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 4) = ecx0, MEM32(sp - 8) = ebx0, MEM32(sp - 0xc) = ebp0, MEM32(sp - 0x10) = esi0, MEM32(sp - 0x14) = edi0;
    g_eax = on;
    if (!on) {                                  /* je: the pops; ret 4 */
        hle_flags_test(0);
        g_esp = sp + 8;
        return 1;
    }
    const uint32_t d4u = MEM32(self + 0xD4);
    const float d4 = hle_f32(self + 0xD4);
    hle_touch(self + 0xE4, 4);
    MEM32(self + 0xE4) = 0;
    MEM32(sp - 4) = d4u;                        /* mov [esp+0x10], eax */
    const float df = (float)((double)d4 - (double)hle_f32(item + 0x70));
    hle_put_f32(sp + 4, df);                    /* fstp [esp+0x18]: the argument's slot */
    uint32_t dfu;
    memcpy(&dfu, &df, 4);
    MEM32(sp - 0x18) = dfu, MEM32(sp - 0x1c) = RECOMP_RETADDR;   /* push ecx; call 0x46b650 (fld; fabs; ret) */
    const double ad = fabs((double)df), c1 = (double)hle_f32(0x495314u);
    uint32_t eax = fnstsw_ax(d4u, c1, ad);     /* fld c1; fcomp st(1); add esp, 4; xor ecx, ecx; fnstsw ax */
    uint32_t ecx = 0;
    if (eax & 0x100u) {                         /* c1 below |d| */
        const uint32_t cnt = MEM32(self + 0xD0), lim = MEM32(0x5B9584u);
        eax = cnt;
        int stop = lim <= cnt;
        if (stop) {
            g_flag_k = FK_CMP, g_flag_a = lim, g_flag_b = cnt, g_flag_cf = (uint32_t)(lim < cnt);
        } else {
            ecx = MEM32(item + 0x74);
            if (ecx) {
                hle_flags_test(ecx);
                stop = 1;
            }
        }
        if (stop) {                             /* fstp st(0); the pops; ret 4 */
            hle_x87_clear_from(6);
            g_eax = eax, g_ecx = MEM32(sp - 4), g_esp = sp + 8;
            return 1;
        }
        g_flag_k = FK_INC, g_flag_a = cnt, g_flag_b = 1, g_flag_cf = (uint32_t)(lim < cnt);   /* inc eax: the cmp's carry */
        eax = cnt + 1, ecx = 1;
        hle_touch(self + 0xD0, 4);
        MEM32(self + 0xD0) = eax;
    } else {
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = ((eax >> 8) & 0xFFu) << 24, g_flag_b = 1u << 24, g_flag_cf = 0;
    }
    const double c2 = (double)hle_f32(0x4952F4u);   /* fcomp [0x4952f4] */
    g_edx = d4u;
    hle_touch(item + 0x70, 8);
    MEM32(item + 0x70) = d4u, MEM32(item + 0x74) = ecx;
    eax = fnstsw_ax(eax, ad, c2);
    hle_x87_clear_from(6);                      /* two deep, balanced */
    if (eax & 0x4000u) {                        /* test ah, 0x40; jne: done */
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = ((eax >> 8) & 0xFFu) << 24, g_flag_b = 0x40u << 24, g_flag_cf = 0;
        g_eax = eax, g_ecx = MEM32(sp - 4), g_esp = sp + 8;
        return 1;
    }
    const uint32_t mesh = MEM32(item), verts = MEM32(mesh), base = MEM32(self);
    MEM32(sp - 4) = d4u;                        /* fld [esi+0xd4]; fst [esp+0x10] (the same bits) */
    const uint32_t delta = verts - base;
    uint32_t cA = MEM32(self + 0xD8) + delta, cB = MEM32(self + 0xDC) + delta;
    uint32_t n = MEM32(mesh + 0xC);
    eax = fnstsw_ax(delta, (double)d4, c1);    /* fcomp [0x495314]; ...; fnstsw ax */
    hle_touch(verts, n * 32u);
    WORK_ADD(WK_FADES, 1);
    WORK_ADD(WK_FADE_VERTS, n);
#ifdef SR2_FREEZE_SCENERY
    d3d_fade_hint(verts, n);                    /* before the writes: the same frame's draws come later */
#endif
    if ((eax & 0x4000u) && (MEM8(MEM32(self + 0xC4)) & 4)) {   /* t equal to c1, the flag bit: +0x14 = 0x505050 */
        uint32_t a = verts + 0x14;
        for (;;) {
            MEM32(a) = 0x505050u;
            const uint32_t cf = (uint32_t)(a + 0x20u < a);
            a += 0x20;
            if (!--n) {
                g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
                break;
            }
        }
        g_eax = a, g_ecx = MEM32(sp - 4), g_edx = MEM32(self + 0xDC) + delta;
        g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
        g_esp = sp + 8;
        return 1;
    }
    uint32_t dst = verts + 0x10;                /* add ebx, 0x10; lea esi, [ecx+0x10]; lea edi, [edx+0x10] */
    cA += 0x10, cB += 0x10;
    const uint32_t s = sp - 0x14;               /* the loop's esp */
    if (!((g_mxcsr >> 13) & 3)) {               /* every vertex but the last: its colour only (2026-11-06) */
        const float t = hle_f32(self + 0xD4);
#ifdef SR2_WORK
        static uint32_t tick;                   /* 1 fade in 16 of 16 vertices or more: timed, then again warm */
        const int samp = n >= 16 && n <= 4097 && !(++tick & 15);
        const uint32_t cA0 = cA, cB0 = cB, n0 = n;
        const uint64_t t0 = samp ? sr2_work_ns() : 0;
#endif
        if (fabsf(t) <= 100.0f) {               /* the same colours, faster; the streams fetched 4 vertices ahead */
            for (; n > 1; n--) {
                __builtin_prefetch((const void *)ADDR(cA + 0x80));
                __builtin_prefetch((const void *)ADDR(cB + 0x80));
                __builtin_prefetch((const void *)ADDR(dst + 0x80), 1);
                MEM32(dst) = cblend_fast(MEM32(cA), MEM32(cB), t) | 0xFF000000u;
                cA += 0x20, cB += 0x20, dst += 0x20;
            }
        } else
            for (; n > 1; n--) {
                MEM32(dst) = cblend_value(MEM32(cA), MEM32(cB), t) | 0xFF000000u;
                cA += 0x20, cB += 0x20, dst += 0x20;
            }
#ifdef SR2_WORK
        if (samp) {
            const uint64_t t1 = sr2_work_ns();
            for (uint32_t k = 0, a = cA0, b = cB0; k + 1 < n0; k++, a += 0x20, b += 0x20)
                sr2_work_scratch[k] = (fabsf(t) <= 100.0f ? cblend_fast(MEM32(a), MEM32(b), t) : cblend_value(MEM32(a), MEM32(b), t)) | 0xFF000000u;
            const uint64_t t2 = sr2_work_ns();
            WORK_ADD(WK_FADE_SVERTS, n0 - 1);
            WORK_ADD(WK_FADE_COLD_NS, t1 - t0);
            WORK_ADD(WK_FADE_HOT_NS, t2 - t1);
        }
#endif
    }
    for (;;) {
        const uint32_t ca = MEM32(cA), cb = MEM32(cB);
        MEM32(s - 4) = d4u, MEM32(s - 8) = cb, MEM32(s - 0xc) = ca, MEM32(s - 0x10) = RECOMP_RETADDR;
        g_ebx = dst, g_esi = cA, g_edi = cB, g_ebp = n;
        cblend_at(s - 0x10);
        const uint32_t col = g_eax | 0xFF000000u;
        MEM32(dst) = col;
        const uint32_t cf = (uint32_t)(dst + 0x20u < dst);
        cA += 0x20, cB += 0x20, dst += 0x20;
        if (!--n) {
            g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
            g_eax = col;
            break;
        }
    }
    g_ecx = MEM32(sp - 4);                      /* pop edi, esi, ebp, ebx, ecx; ret 4 */
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    g_esp = sp + 8;
    return 1;
}

/* exe:0x454cf0 (ecx a pass's object, count, index), thiscall ret 8, from the
 * pass's caller near 0x454357: up to `count` (capped by 0x12b and the item
 * table) items of 0x60 bytes at [obj+0x24] + 16 (index + 4), each a point and
 * a direction: the vector and its length (0x46b730, 0x46b7c0) against the
 * float at 0x49b6bc; the 3D device ([0x50b114]) projects it (+0xe8), its depth
 * against 0x4953b0's float; with the [[0x50b108]+0x44] & 6 bits, its
 * visibility (+0xf8, radius 0.03); its length (0x46b7a0), +0x78; far ones
 * (+0x90, +0x88 the index's colour at obj+0x1ac+64 index, +0xe8, +0x78, +0x98)
 * or near ones (+0xe8, +0x78); a texture by distance ([[obj+0x1c]] +0x3c or
 * the table by 0x46b660); sizes from +0x44 and +0x40; a screen distance through
 * 0x46b580 and 0x46b5a0; three XYZRHW vertices of 0x20 bytes written to
 * [[obj+0x1c]+8]. When some were written: 0x46bd40 (thiscall [0x50b110], -1),
 * the 2D device ([0x50b118]) +0xe8, +0xf0, +0xe4, +0x124, +0x94 (8, 0x1c4) and
 * +0xb8 (the texture, the vertices, their count). Every step as the lifted
 * code makes it: registers at each call, the frame's slots, the x87 pushes and
 * pops through the runtime's own primitives, eax as each fnstsw leaves it;
 * the indirect calls' targets looked up once (icall_fn). The flags of the
 * final add esp, 0x6c. The 10-year championship's longest course: ~1.6 ms of
 * own time a frame on the console (2026-11-05, hot windows 53-75). */
#define P_PUSH(v) do { const uint32_t _v = (uint32_t)(v); g_esp -= 4; MEM32(g_esp) = _v; } while (0)
#define P_AT(o) (g_esp + (uint32_t)(o))
#define P_FLD(a) fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a))
#define P_FPOP() fp_pop_impl(g_st, &g_fp_top)
#define P_FSTP(a) do { const uint32_t _a = (a); const float _v = (float)P_FPOP(); hle_put_f32(_a, _v); } while (0)
#define P_FSW(c) (g_eax = (g_eax & 0xFFFF0000u) | ((c) == 2 ? 0x4500u : (c) < 0 ? 0x0100u : (c) == 0 ? 0x4000u : 0u))
#define P_ICALL(off, site) call_at(g_esp, icall_must(MEM32(MEM32(MEM32(0x50B114u)) + (off)), (site)))
static int hle_454cf0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_esp = sp - 0x6C;                           /* sub esp, 0x6c; push ebp; mov ebp, ecx */
    P_PUSH(g_ebp);
    g_ebp = g_ecx;
    g_ecx = MEM32(P_AT(0x74));                   /* count */
    WORK_ADD(WK_SPRITE_ITEMS, (int32_t)g_ecx > 0 ? g_ecx : 0);
    P_PUSH(g_esi);
    P_PUSH(g_edi);
    if ((int32_t)g_ecx > 0) {
        g_edi = MEM32(P_AT(0x80));               /* index */
        g_eax = MEM32(g_ebp + g_edi * 4 + 0x22C);
        if (!g_eax) {
            g_eax = MEM32(g_ebp + g_edi * 4 + 0x23C) * g_ecx;   /* imul eax, ecx */
            MEM32(P_AT(0x7C)) = (int32_t)g_eax >= 0x12C ? 0x12Bu : g_eax;
            g_edx = MEM32(0x50B108u);
            g_eax = MEM32(g_ebp + 0x24);
            g_ecx = MEM32(g_ebp + 0x1C);
            P_PUSH(g_ebx);
            MEM32(P_AT(0x5C)) = 0, MEM32(P_AT(0x60)) = 0, MEM32(P_AT(0x64)) = 0;
            MEM32(P_AT(0x2C)) = 0, MEM32(P_AT(0x30)) = 0, MEM32(P_AT(0x34)) = 0;
            MEM32(P_AT(0x3C)) = 0, MEM32(P_AT(0x40)) = 0, MEM32(P_AT(0x44)) = 0;
            g_ebx = MEM32(g_edx + 0x44) & 6;
            g_esi = MEM32(g_ecx + 8);
            g_edi = ((g_edi + 4) << 4) + g_eax;
            MEM32(P_AT(0x28)) = g_ebx;
            MEM32(P_AT(0x24)) = 0;
            for (;;) {                           /* L_454da9: one item */
                g_eax = g_edi;
                g_ecx = MEM32(g_eax);
                g_edx = MEM32(g_eax + 4);
                MEM32(P_AT(0x4C)) = g_ecx;
                g_ecx = MEM32(g_eax + 8);
                MEM32(P_AT(0x50)) = g_edx;
                g_edx = MEM32(g_eax + 0xC);
                MEM32(P_AT(0x54)) = g_ecx;
                g_ecx = P_AT(0x4C);
                P_PUSH(g_ecx);
                g_eax = g_edi - 0x20;
                MEM32(P_AT(0x5C)) = g_edx;
                P_PUSH(g_eax);
                g_edx = P_AT(0x54);
                P_PUSH(g_edx);
                RECOMP_CALL_SITE(0x00454DD9u);
                inl_46b730();
                g_ecx = MEM32(P_AT(0x5C));
                g_eax = MEM32(P_AT(0x58));
                g_edx = MEM32(P_AT(0x60));
                MEM32(P_AT(0x6C)) = g_ecx;
                MEM32(P_AT(0x68)) = g_eax;
                g_eax = MEM32(P_AT(0x64));
                g_ecx = P_AT(0x68);
                P_PUSH(g_ecx);
                MEM32(P_AT(0x74)) = g_edx;
                MEM32(P_AT(0x78)) = g_eax;
                RECOMP_CALL_SITE(0x00454E03u);
                inl_len2(0);
                int c = FPU_CMP(g_st[0], (double)hle_f32(0x49B6BCu));   /* fcomp [0x49b6bc] */
                P_FPOP();
                g_esp += 0x10;
                P_FSW(c);
                if (!((g_eax >> 8) & 0x41u))     /* test ah, 0x41; je: the next item */
                    goto next;
                g_ecx = MEM32(0x50B114u);
                g_edx = MEM32(g_ecx);
                g_eax = g_edi - 0x20;
                P_PUSH(g_eax);
                g_eax = P_AT(0x30);
                P_PUSH(g_eax);
                P_PUSH(g_ecx);
                RECOMP_CALL_SITE(0x00454E2Fu);
                call_at(g_esp, icall_must(MEM32(g_edx + 0xE8), 0x00454E29u));
                P_FLD(P_AT(0x34));
                c = FPU_CMP(g_st[0], (double)hle_f32(0x4953B0u));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u)           /* test ah, 1; jne: the next item */
                    goto next;
                if (g_ebx) {                     /* the visibility test */
                    g_edx = MEM32(P_AT(0x30));
                    g_eax = MEM32(P_AT(0x34));
                    g_ecx = MEM32(P_AT(0x2C));
                    MEM32(P_AT(0x70)) = g_edx;
                    MEM32(P_AT(0x74)) = g_eax;
                    g_eax = MEM32(0x50B114u);
                    g_edx = P_AT(0x6C);
                    P_PUSH(g_edx);
                    MEM32(P_AT(0x70)) = g_ecx;
                    MEM32(P_AT(0x7C)) = 0x3CF5C28Fu;
                    g_ecx = MEM32(g_eax);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454E7Bu);
                    call_at(g_esp, icall_must(MEM32(g_ecx + 0xF8), 0x00454E75u));
                    if (!g_eax)
                        goto next;
                }
                g_eax = P_AT(0x2C);              /* L_454e83 */
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454E8Du);
                inl_len2(1);
                P_FSTP(P_AT(0x18));
                g_eax = MEM32(0x50B114u);
                g_ecx = MEM32(g_eax);
                g_esp += 4;
                g_edx = P_AT(0x2C);
                P_PUSH(g_edx);
                g_edx = P_AT(0x30);
                P_PUSH(g_edx);
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454EA9u);
                call_at(g_esp, icall_must(MEM32(g_ecx + 0x78), 0x00454EA6u));
                P_FLD(P_AT(0x14));
                c = FPU_CMP(g_st[0], (double)hle_f32(0x49D2B8u));
                P_FPOP();
                P_FSW(c);
                const int far = (g_eax >> 8) & 1u;
                g_eax = MEM32(0x50B114u);
                g_ecx = MEM32(g_eax);
                if (far) {                       /* L_454ec1 */
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454EC8u);
                    call_at(g_esp, icall_must(MEM32(g_ecx + 0x90), 0x00454EC2u));
                    g_ecx = MEM32(P_AT(0x84));
                    g_eax = MEM32(0x50B114u);
                    g_edx = MEM32(g_eax);
                    g_ecx = (g_ecx << 6) + g_ebp + 0x1AC;
                    P_PUSH(g_ecx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454EE8u);
                    call_at(g_esp, icall_must(MEM32(g_edx + 0x88), 0x00454EE2u));
                    g_eax = MEM32(0x50B114u);
                    g_edx = MEM32(g_eax);
                    P_PUSH(g_edi);
                    g_ecx = P_AT(0x40);
                    P_PUSH(g_ecx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454EFCu);
                    call_at(g_esp, icall_must(MEM32(g_edx + 0xE8), 0x00454EF6u));
                    g_eax = MEM32(0x50B114u);
                    g_edx = MEM32(g_eax);
                    g_ecx = P_AT(0x3C);
                    P_PUSH(g_ecx);
                    g_ecx = P_AT(0x40);
                    P_PUSH(g_ecx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F11u);
                    call_at(g_esp, icall_must(MEM32(g_edx + 0x78), 0x00454F0Eu));
                    g_eax = MEM32(0x50B114u);
                    g_edx = MEM32(g_eax);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F1Fu);
                    call_at(g_esp, icall_must(MEM32(g_edx + 0x98), 0x00454F19u));
                } else {                         /* L_454f21 */
                    P_PUSH(g_edi);
                    g_edx = P_AT(0x40);
                    P_PUSH(g_edx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F2Eu);
                    call_at(g_esp, icall_must(MEM32(g_ecx + 0xE8), 0x00454F28u));
                    g_eax = MEM32(0x50B114u);
                    g_ecx = MEM32(g_eax);
                    g_edx = P_AT(0x3C);
                    P_PUSH(g_edx);
                    g_edx = P_AT(0x40);
                    P_PUSH(g_edx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F43u);
                    call_at(g_esp, icall_must(MEM32(g_ecx + 0x78), 0x00454F40u));
                }
                P_FLD(0x495368u);                /* L_454f43 */
                g_ebx = MEM32(g_ebp + 0x1C);
                c = FPU_CMP(g_st[0], (double)hle_f32(P_AT(0x14)));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u) {
                    g_eax = MEM32(g_ebx);
                    g_ebx = MEM32(g_eax + 0x3C);
                } else {
                    g_ecx = MEM32(P_AT(0x14));
                    P_PUSH(g_ecx);
                    RECOMP_CALL_SITE(0x00454F68u);
                    inl_46b660();
                    g_edx = MEM32(g_ebx);
                    g_ebx = MEM32(g_edx + g_eax * 4);
                    g_esp += 4;
                }
                P_FLD(P_AT(0x34));               /* L_454f70 */
                g_st[0] -= (double)hle_f32(0x495314u);
                hle_put_f32(P_AT(0x10), (float)g_st[0]);
                c = FPU_CMP(g_st[0], (double)hle_f32(0x49533Cu));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u)
                    MEM32(P_AT(0x10)) = 0x3DCCCCCDu;
                g_edx = MEM32(P_AT(0x10));
                g_eax = MEM32(0x50B114u);
                g_ecx = MEM32(g_eax);
                P_PUSH(g_edx);
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454FA3u);
                call_at(g_esp, icall_must(MEM32(g_ecx + 0x44), 0x00454FA0u));
                P_FSTP(P_AT(0x20));
                g_edx = MEM32(P_AT(0x10));
                g_eax = MEM32(0x50B114u);
                g_ecx = MEM32(g_eax);
                P_PUSH(g_edx);
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454FB7u);
                call_at(g_esp, icall_must(MEM32(g_ecx + 0x40), 0x00454FB4u));
                P_FSTP(P_AT(0x10));
                P_FLD(P_AT(0x2C));
                P_PUSH(g_ecx);
                g_st[0] -= (double)hle_f32(P_AT(0x40));
                P_FSTP(P_AT(0x20));
                P_FLD(P_AT(0x34));
                g_st[0] -= (double)hle_f32(P_AT(0x44));
                hle_put_f32(P_AT(0x1C), (float)g_st[0]);
                g_st[0] *= (double)hle_f32(P_AT(0x1C));
                P_FLD(P_AT(0x20));
                g_st[0] *= (double)hle_f32(P_AT(0x20));
                {
                    const double v = P_FPOP();   /* faddp st(1) */
                    g_st[0] += v;
                }
                P_FSTP(P_AT(0));
                RECOMP_CALL_SITE(0x00454FEAu);
                inl_46b580();
                P_FSTP(P_AT(0));
                RECOMP_CALL_SITE(0x00454FF2u);
                inl_46b5a0();
                P_FLD(P_AT(0x18));
                g_esp += 4;
                c = FPU_CMP(g_st[0], (double)hle_f32(0x49D2B8u));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u)
                    g_st[0] += g_st[0];          /* fadd st(0), st(0) */
                g_eax = MEM32(P_AT(0x3C));       /* L_455008: the three vertices */
                fp_push_impl(g_st, &g_fp_top, g_st[0]);   /* fld st(0) */
                g_st[0] *= (double)hle_f32(P_AT(0x18));
                hle_touch(g_esi, 0x60);
                g_edx = MEM32(P_AT(0x10));
                MEM32(g_esi) = g_eax;
                g_ecx = MEM32(P_AT(0x40));
                g_eax = MEM32(P_AT(0x20));
                MEM32(g_esi + 0xC) = g_eax;
                g_eax = MEM32(P_AT(0x10));
                MEM32(g_esi + 4) = g_ecx;
                MEM32(g_esi + 8) = g_edx;
                MEM32(g_esi + 0x10) = g_ebx;
                g_ecx = MEM32(P_AT(0x2C));
                MEM32(g_esi + 0x20) = g_ecx;
                g_edx = MEM32(P_AT(0x30));
                g_ecx = MEM32(P_AT(0x20));
                MEM32(g_esi + 0x28) = g_eax;
                MEM32(g_esi + 0x24) = g_edx;
                MEM32(g_esi + 0x30) = g_ebx;
                MEM32(g_esi + 0x2C) = g_ecx;
                g_st[0] += (double)hle_f32(P_AT(0x2C));
                g_edx = g_eax;
                g_eax = g_ecx;
                P_FSTP(g_esi + 0x40);
                g_esi += 0x60;
                g_st[0] *= (double)hle_f32(P_AT(0x1C));
                g_st[0] = (double)hle_f32(P_AT(0x30)) - g_st[0];
                MEM32(g_esi - 0x14) = g_eax;
                g_eax = MEM32(P_AT(0x24));
                MEM32(g_esi - 0x10) = g_ebx;
                P_FSTP(g_esi - 0x1C);
                g_ebx = MEM32(P_AT(0x28));
                MEM32(g_esi - 0x18) = g_edx;
                g_eax += 3;
                MEM32(P_AT(0x24)) = g_eax;
next:                                            /* L_45507c */
                g_eax = MEM32(P_AT(0x80)) - 1;
                g_edi += 0x60;
                MEM32(P_AT(0x80)) = g_eax;
                if (!g_eax)
                    break;
            }
            g_esi = MEM32(P_AT(0x24));           /* the vertices' count */
            g_ebx = MEM32(g_esp);                /* pop ebx */
            g_esp += 4;
            if (g_esi) {
                g_ecx = MEM32(0x50B110u);
                P_PUSH(0xFFFFFFFFu);
                RECOMP_CALL_SITE(0x004550AAu);
                call_at(g_esp, sub_0046BD40);
                static const struct { uint32_t off, n, a1, a2, site; } D2[] = {
                    {0xE8, 1, 1, 0, 0x004550B4u}, {0xF0, 1, 0, 0, 0x004550C4u}, {0xE4, 1, 0, 0, 0x004550D4u},
                    {0x124, 1, 0, 0, 0x004550E4u}};
                for (unsigned k = 0; k < sizeof D2 / sizeof D2[0]; k++) {
                    g_eax = MEM32(0x50B118u);
                    const uint32_t vt = MEM32(g_eax);
                    if (k & 1)
                        g_edx = vt;
                    else
                        g_ecx = vt;
                    P_PUSH(D2[k].a1);
                    P_PUSH(g_eax);
                    call_at(g_esp, icall_must(MEM32(vt + D2[k].off), D2[k].site));
                }
                g_eax = MEM32(0x50B118u);
                g_ecx = MEM32(g_eax);
                P_PUSH(8);
                P_PUSH(0x1C4u);
                P_PUSH(g_eax);
                call_at(g_esp, icall_must(MEM32(g_ecx + 0x94), 0x004550F9u));
                g_ecx = MEM32(MEM32(g_ebp + 0x1C) + 8);
                g_eax = MEM32(0x50B118u);
                g_edx = MEM32(g_eax);
                P_PUSH(g_esi);
                P_PUSH(g_ecx);
                P_PUSH(g_eax);
                call_at(g_esp, icall_must(MEM32(g_edx + 0xB8), 0x0045510Fu));
            }
        }
    }
    {                                            /* L_455115: pop edi, esi, ebp; add esp, 0x6c; ret 8 */
        const uint32_t e = g_esp;
        g_edi = MEM32(e), g_esi = MEM32(e + 4), g_ebp = MEM32(e + 8);
        const uint32_t a = e + 0xC;
        g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 0x6C, g_flag_cf = (uint32_t)(a + 0x6Cu < a);
        g_esp = a + 0x6C + 4 + 8;
    }
    return 1;
}
#undef P_PUSH
#undef P_AT
#undef P_FLD
#undef P_FPOP
#undef P_FSTP
#undef P_FSW
#undef P_ICALL

static const hle_entry hle_table[] = {
#ifdef SR2_NATIVE_BG
    {0x0063B030u, bg_63b030, sub_0063B030},
#endif
    {0x00452570u, hle_452570, sub_00452570},
    {0x00454360u, hle_454360, sub_00454360},
    {0x00454500u, hle_454500, sub_00454500},
    {0x004547B0u, hle_4547b0, sub_004547B0},
    {0x0045D4A0u, hle_45d4a0, sub_0045D4A0},
    {0x00488A77u, hle_488a77, sub_00488A77},
    {0x00452AF0u, hle_452af0, sub_00452AF0},
    {0x00477700u, hle_477700, sub_00477700},
    {0x00478390u, hle_478390, sub_00478390},
    {0x004785A0u, hle_4785a0, sub_004785A0},
    {0x004797B0u, hle_4797b0, sub_004797B0},
    {0x00479850u, hle_479850, sub_00479850},
    {0x004798F0u, hle_4798f0, sub_004798F0},
    {0x00479990u, hle_479990, sub_00479990},
    {0x0046CFC0u, hle_46cfc0, sub_0046CFC0},
    {0x0045E2F0u, hle_45e2f0, sub_0045E2F0},
    {0x00491670u, hle_491670, sub_00491670},
    {0x004810B0u, hle_4810b0, sub_004810B0},
    {0x00454CF0u, hle_454cf0, sub_00454CF0},
};

HLE_DISPATCH(sr2_hle_exe, "exe")
