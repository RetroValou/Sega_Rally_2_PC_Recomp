/* exe/wheelfx.c — a car's wheel effects in the step (0x449db0): how the car faces the camera, its
 * four wheels' positions, and for each wheel the effects its surface emits (dust, spray, smoke:
 * the car's own methods). Spec: docs/game/hle/exe/wheelfx.md. The shim keeps the guest machine as
 * the lifted code leaves it: its frame (0x110 bytes), the registers the methods it calls receive
 * and the ones it returns, the x87 window (the lift's own push and pop), the xmm registers (the
 * vector helpers run natively, vector.c). It runs the RNG only through the methods it calls.
 * Part of exe_hle.c, included there after vector.c: one translation unit per module, never
 * compiled alone. */

/* the machine's registers while the routine runs: kept here, handed to each call and taken back */
typedef struct {
    uint32_t eax, ecx, edx, ebx, ebp, esi, edi, esp;
} wf_regs;

static inline __attribute__((always_inline)) void wf_out(const wf_regs *r)
{
    g_eax = r->eax, g_ecx = r->ecx, g_edx = r->edx, g_ebx = r->ebx;
    g_ebp = r->ebp, g_esi = r->esi, g_edi = r->edi;
}
static inline __attribute__((always_inline)) void wf_in(wf_regs *r)
{
    r->eax = g_eax, r->ecx = g_ecx, r->edx = g_edx, r->ebx = g_ebx;
    r->ebp = g_ebp, r->esi = g_esi, r->edi = g_edi, r->esp = g_esp;
}
static inline __attribute__((always_inline)) void wf_push(wf_regs *r, uint32_t v)
{
    r->esp -= 4;
    MEM32(r->esp) = v;
}

/* a call from esp as it stands (its arguments pushed), to a lifted function or a method */
static inline __attribute__((always_inline)) void wf_call(wf_regs *r, recomp_func_t fn, uint32_t site)
{
    RECOMP_CALL_SITE(site);
    (void)site;
    wf_out(r);
    call_at(r->esp, fn);
    wf_in(r);
}
/* a call to the address va (a method read from a vtable): its native routine when it is one
 * (exe_shim.h nat_at), else the lifted function */
static inline __attribute__((always_inline)) void wf_callva(wf_regs *r, uint32_t va, uint32_t isite, uint32_t site)
{
    RECOMP_CALL_SITE(site);
    (void)site;
    wf_out(r);
    call_va(r->esp, va, isite);
    wf_in(r);
}
/* a method of the car (ecx the car, the vtable in `vt`: 0 eax, 1 edx), its arguments pushed; since
 * 2026-12-04 through nat_at (a trivial getter or a Game HLE routine natively, else the lifted function) */
static inline __attribute__((always_inline)) void wf_method(wf_regs *r, uint32_t slot, int vt, uint32_t site)
{
    const uint32_t v = MEM32(r->esi);
    if (vt)
        r->edx = v;
    else
        r->eax = v;
    r->ecx = r->esi;
    wf_callva(r, MEM32(v + slot), site, site);  /* natively when it can be (the car's trivial getters, triv_exe) */
}
/* a native vector helper called as the lifted code calls it: its return slot written, it returns
 * to the slot's address + 4 */
static inline __attribute__((always_inline)) void wf_native(wf_regs *r, int (*fn)(void))
{
    MEM32(r->esp - 4) = RECOMP_RETADDR;
    wf_out(r);
    g_esp = r->esp - 4;
    fn();
    wf_in(r);
}
/* three pointer arguments pushed (c first), then the helper */
static inline __attribute__((always_inline)) void wf_native3(wf_regs *r, int (*fn)(void), uint32_t a, uint32_t b, uint32_t c)
{
    wf_push(r, c), wf_push(r, b), wf_push(r, a);
    wf_native(r, fn);
}

static inline void wf_fld(double v)
{
    fp_push_impl(g_st, &g_fp_top, v);
}
static inline void wf_fstp(uint32_t a)
{
    hle_put_f32(a, (float)fp_pop_impl(g_st, &g_fp_top));
}

/* fld [a]; fcomp [k]; fnstsw ax: ah's C0 and C3 */
static inline __attribute__((always_inline)) uint32_t wf_fcomp(wf_regs *r, uint32_t a, uint32_t k)
{
    wf_fld(hle_f(a));
    const double s = g_st[0];
    fp_pop_impl(g_st, &g_fp_top);
    r->eax = fnstsw_ax(r->eax, s, hle_f(k));
    return (r->eax >> 8) & 0xFFu;
}

/* the count of puffs: 1 when the car's facing [F+0x10] is above the limit at 0x495694, else half
 * the count (rounded toward zero, eax and edx as cdq/sub/sar leave them); the check is made only
 * when the race block's byte +0x44 has bit 2 */
static inline __attribute__((always_inline)) void wf_halve(wf_regs *r, uint32_t F)
{
    if (!(MEM8(MEM32(0x50B108u) + 0x44) & 4)) {
        r->edx = MEM32(0x50B108u);
        return;
    }
    r->edx = MEM32(0x50B108u);
    if (!(wf_fcomp(r, F + 0x10, 0x495694u) & 0x41)) {
        r->ebp = 1;
        return;
    }
    r->eax = r->ebp;
    r->edx = (int32_t)r->eax < 0 ? 0xFFFFFFFFu : 0;
    r->eax -= r->edx;
    r->eax = (uint32_t)((int32_t)r->eax >> 1);
    r->ebp = r->eax;
}

/* the puffs along the wheel's way: ebp times, the point F+0x3c moved by the step F+0x4c (0x46b6f0),
 * then the car's +0xd4 (wheel, point, w) */
static inline __attribute__((always_inline)) void wf_puffs(wf_regs *r, uint32_t F, int w_from_frame)
{
    do {
        wf_native3(r, hle_46b6f0, F + 0x3C, F + 0x3C, F + 0x4C);
        uint32_t w = 0;
        if (w_from_frame)
            r->ecx = w = MEM32(r->esp + 0x24);
        r->eax = MEM32(r->esi);
        r->esp += 0xC;
        wf_push(r, w);
        const uint32_t p = F + 0x3C;
        if (w_from_frame)
            r->edx = p;
        else
            r->ecx = p;
        wf_push(r, p);
        wf_push(r, r->edi);
        r->ecx = r->esi;
        wf_callva(r, MEM32(r->eax + 0xD4), 0x44A3E8u, w_from_frame ? 0x44A3E8u : 0x44A4A0u);
        r->ebp--;
    } while (r->ebp);
}

/* exe:0x449db0 (ecx a car) plain ret: its wheel effects in the step */
static int hle_449db0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    wf_regs r;
    wf_in(&r);
    const uint32_t self = r.ecx;
    if (!(MEM8(0x4D6A68u) & 1) && !MEM32(self + 0x178))
        return 0;                               /* no camera list: the lifted code faults there */
    r.eax = (r.eax & 0xFFFFFF00u) | MEM8(0x4D6A68u);
    const uint32_t F = sp - 0x110;
    MEM32(sp - 0x104) = r.ebx, MEM32(sp - 0x108) = r.ebp, MEM32(sp - 0x10C) = r.esi, MEM32(sp - 0x110) = r.edi;
    r.esp = F, r.esi = self;
    if (!(MEM8(0x4D6A68u) & 1)) {
        /* the car's position, angles and the zeroed slots */
        for (int k = 0; k < 4; k++)
            MEM32(F + 0x98 + 4u * (uint32_t)k) = MEM32(self + 0x24 + 4u * (uint32_t)k),
            MEM32(F + 0xA8 + 4u * (uint32_t)k) = MEM32(self + 0x40 + 4u * (uint32_t)k);
        for (int k = 0; k < 3; k++)
            MEM32(F + 0xB8 + 4u * (uint32_t)k) = MEM32(self + 0x34 + 4u * (uint32_t)k),
            MEM32(F + 0xC4 + 4u * (uint32_t)k) = 0;
        /* the camera: its position (+0x14) and its angles (+0x10) */
        r.eax = MEM32(self + 0x178);
        r.edi = MEM32(r.eax);
        r.edx = MEM32(r.edi), r.ecx = r.edi;
        wf_callva(&r, MEM32(r.edx + 0x14), 0x449E8Cu, 0x449E8Cu);
        const uint32_t P1 = r.eax;
        r.ebx = MEM32(P1);
        MEM32(r.esp + 0x30) = MEM32(P1 + 4), MEM32(r.esp + 0x34) = MEM32(P1 + 8), MEM32(r.esp + 0x38) = MEM32(P1 + 0xC);
        r.eax = MEM32(P1 + 0xC);
        r.edx = MEM32(r.edi), r.ecx = r.edi;
        wf_callva(&r, MEM32(r.edx + 0x10), 0x449EAAu, 0x449EAAu);
        const uint32_t P2 = r.eax;
        r.ebp = MEM32(P2), r.edi = MEM32(P2 + 4);
        const uint32_t E = r.esp;               /* F, the methods taking no argument */
        /* the car's forward (0, 0, 1) turned by its yaw and pitch, then by the camera's, at F+0x60 */
        MEM32(E + 0x7C) = MEM32(P2 + 8);
        MEM32(E + 0x1C) = 0, MEM32(E + 0x20) = 0, MEM32(E + 0x24) = 0;
        MEM32(E + 0x60) = 0, MEM32(E + 0x64) = 0, MEM32(E + 0x68) = 0x3F800000u;
        wf_native3(&r, hle_46b880, E + 0x60, E + 0x60, MEM32(E + 0xBC));
        wf_native3(&r, hle_46b820, E + 0x60, E + 0x60, MEM32(E + 0xB8));
        r.edi = 0u - r.edi;
        wf_native3(&r, hle_46b880, E + 0x60, E + 0x60, r.edi);
        r.ebp = 0u - r.ebp;
        wf_native3(&r, hle_46b820, E + 0x60, E + 0x60, r.ebp);
        /* the camera to the car, normalized (four lanes), turned by the camera's angles, at F+0x1c */
        MEM32(E + 0x78) = MEM32(E + 0x30), MEM32(E + 0x7C) = MEM32(E + 0x34), MEM32(E + 0x80) = MEM32(E + 0x38);
        MEM32(E + 0x74) = r.ebx;
        wf_native3(&r, hle_46b730, E + 0x74, E + 0x98, E + 0x74);
        wf_fld(hle_f(E + 0x74)), wf_fstp(E + 0x2C);
        wf_fld(hle_f(E + 0x78)), wf_fstp(E + 0x30);
        wf_fld(hle_f(E + 0x7C));
        r.edx = E + 0x2C;
        wf_push(&r, r.edx);
        wf_fstp(E + 0x34);
        wf_native(&r, hle_46b770);
        r.eax = MEM32(E + 0x2C), r.ecx = MEM32(E + 0x30);
        r.esp = E;
        MEM32(E + 0x1C) = r.eax, MEM32(E + 0x20) = r.ecx;
        r.edx = MEM32(E + 0x34), r.eax = MEM32(E + 0x38);
        MEM32(E + 0x24) = r.edx, MEM32(E + 0x28) = r.eax;
        wf_native3(&r, hle_46b880, E + 0x1C, E + 0x1C, r.edi);
        wf_native3(&r, hle_46b820, E + 0x1C, E + 0x1C, r.ebp);
        /* how the car faces the camera: the dot product, to the car's +0xe0, its absolute value
         * kept at F+0x10 (below the limit at 0x4952f4: negated) */
        r.edx = E + 0x60, r.eax = E + 0x1C;
        wf_push(&r, E + 0x60), wf_push(&r, E + 0x1C);
        wf_native(&r, hle_46b670);
        wf_fstp(E + 0x10);
        r.eax = MEM32(E + 0x10);
        r.esp = E;
        wf_push(&r, r.eax);
        wf_method(&r, 0xE0, 1, 0x44A01Cu);
        if (wf_fcomp(&r, r.esp + 0x10, 0x4952F4u) & 1) {
            wf_fld(hle_f(r.esp + 0x10));
            g_st[0] = -g_st[0];
            wf_fstp(r.esp + 0x10);
        }
        /* the four wheels' positions (16 bytes each, the fourth word left) from the car's matrix */
        const uint32_t W = r.esp;               /* the loop's frame: F */
        for (int k = 0; k < 4; k++)
            for (int j = 0; j < 3; j++)
                MEM32(W + 0xD0 + 0x10u * (uint32_t)k + 4u * (uint32_t)j) = 0;
        r.eax = W + 0x118, r.ecx = 0;
        wf_push(&r, W + 0xD0);
        r.edx = self + 0x128;
        wf_push(&r, r.edx);
        r.ecx = self;
        wf_call(&r, sub_004794A0, 0x44A069u);
        /* the replay flag: not the attract mode and the car's +0x174 is 2 */
        r.eax = MEM32(0x50B108u), r.ecx = MEM32(r.eax + 0x38);
        r.edi = 0;
        MEM32(r.esp + 0x70) = (r.ecx != 5 && MEM32(self + 0x174) == 2) ? 1u : 0u;
        wf_method(&r, 0x38, 1, 0x44A094u);
        MEM32(r.esp + 0x18) = r.eax;
        wf_push(&r, 0);
        wf_method(&r, 0x44, 0, 0x44A0A0u);
        MEM32(r.esp + 0x5C) = 0;
        RECOMP_CALL_SITE(0x44A0A9u);            /* 0x455830, trivial (exe_shim.h triv_exe) */
        wf_out(&r);
        call_atn(r.esp, 0x455830u, sub_00455830);
        wf_in(&r);
        if (r.eax == 2) {
            wf_push(&r, 0);
            wf_method(&r, 0x44, 1, 0x44A0B6u);
            r.eax &= 0xF;
            if (r.eax != 8 && r.eax != 9)
                MEM32(r.esp + 0x5C) = 1;
        }
        static const uint8_t zs[9] = { 0x4C, 0x50, 0x54, 0x88, 0x8C, 0x90, 0x3C, 0x40, 0x44 };
        for (int k = 0; k < 9; k++)
            MEM32(r.esp + zs[k]) = 0;
        wf_method(&r, 0x14, 0, 0x44A123u);
        r.edx = MEM32(self + 0x1A4) + 1;
        r.eax = r.eax ? 0u : 2u;                /* neg, sbb, and ~1, add 2: the front wheels with it */
        hle_touch(self + 0x1A4, 4);
        MEM32(self + 0x1A4) = r.edx;
        r.edi = r.eax;
        r.eax <<= 4;
        r.ebp = r.esp + r.eax + 0xD0;
        MEM32(r.esp + 0x14) = r.ebp;
        for (;;) {
            /* the wheel's matrix (0x47dc10, ecx the wheel), with the car's yaw (+ the steering,
             * front wheels: ftol of [0x49bac0] x the steering angle) */
            if ((int32_t)r.edi <= 1) {
                r.ecx = MEM32(self + 0x1C);
                wf_fld(hle_f(0x49BAC0u));
                g_st[0] *= hle_f(r.ecx + 0x18);
                RECOMP_CALL_SITE(0x44A169u);    /* __ftol natively (triv_exe) */
                wf_out(&r);
                call_atn(r.esp, 0x488630u, sub_00488630);
                wf_in(&r);
            } else
                r.eax = 0;
            r.edx = MEM32(self + 0x38) + r.eax;
            r.eax = MEM32(self + 0x18);
            r.ecx = MEM32(r.eax + r.edi * 4);
            wf_push(&r, r.edx), wf_push(&r, r.ebp);
            wf_call(&r, sub_0047DC10, 0x44A17Fu);
            /* the wheel's surface (its +0x44: bits 4-7), the car's +0x30 skipping the wheel */
            wf_push(&r, r.edi);
            wf_method(&r, 0x44, 1, 0x44A187u);
            r.ebx = (r.eax >> 4) & 0xF;
            wf_method(&r, 0x30, 0, 0x44A196u);
            if (r.eax)
                goto next;
            wf_method(&r, 0x14, 1, 0x44A1A5u);
            if (r.eax && MEM32(self + 0x174) == 2) {
                wf_push(&r, r.ebx), wf_push(&r, r.edi);
                wf_method(&r, 0xD8, 0, 0x44A1BEu);
            }
            wf_push(&r, r.edi);
            wf_method(&r, 0x40, 1, 0x44A1C6u);
            if ((int32_t)r.eax > (int32_t)MEM32(0x4BC344u)) {
                const uint32_t q = r.ebp, e = r.esp;
                MEM32(e + 0x3C) = MEM32(q), MEM32(e + 0x40) = MEM32(q + 4);
                MEM32(e + 0x44) = MEM32(q + 8), MEM32(e + 0x48) = MEM32(q + 0xC);
                r.ecx = MEM32(q + 8);
                wf_push(&r, r.ebx), wf_push(&r, r.eax), wf_push(&r, r.edi);
                wf_method(&r, 0xDC, 1, 0x44A1F7u);
            }
            r.eax = MEM32(r.esp + 0x70);
            if (r.eax) {
                if (r.ebx == 0xF) {
                    r.eax = MEM32(r.esp + 0x18);
                    if (!r.eax)
                        goto next;
                }
                wf_push(&r, r.ebx);
                wf_method(&r, 0xE4, 0, 0x44A21Bu);
                goto next;
            }
            if ((int32_t)r.edi < 2 && r.ebx != 7)
                goto next;
            {
                /* the wheel's speed: n = cvtss2si(its +0x90 x [0x49bbd4]); its way since the last
                 * step (its +0x70 - its +0x60, F+0x1c), the step F+0x4c = the way / n (rcpss) */
                r.ecx = MEM32(self + 0x18);
                r.edx = MEM32(r.ecx + r.edi * 4);
                wf_fld(hle_f(r.edx + 0x90));
                wf_push(&r, r.ecx);
                g_st[0] *= hle_f(0x49BBD4u);
                wf_fstp(r.esp);
                wf_native(&r, hle_46b660);
                r.ebp = r.eax;
                r.eax = MEM32(self + 0x18);
                r.ecx = MEM32(r.eax + r.edi * 4) + 0x70;
                r.eax += r.edi * 4;
                const uint32_t A = r.esp;          /* L - 4 */
                for (int k = 0; k < 4; k++)
                    MEM32(A + 0x8C + 4u * (uint32_t)k) = MEM32(r.ecx + 4u * (uint32_t)k);
                r.edx = MEM32(r.eax) + 0x60;
                for (int k = 0; k < 4; k++)
                    MEM32(A + 0x20 + 4u * (uint32_t)k) = MEM32(r.edx + 4u * (uint32_t)k);
                MEM32(A + 0x88) = r.ebp;
                wf_native3(&r, hle_46b730, A + 0x20, A + 0x8C, A + 0x20);
                wf_fld((double)(int32_t)MEM32(r.esp + 0x94));
                r.edx = MEM32(r.esp + 0x2C), r.eax = MEM32(r.esp + 0x30), r.ecx = MEM32(r.esp + 0x34);
                wf_fstp(r.esp + 0xC);
                MEM32(r.esp + 0x5C) = r.edx;
                r.edx = MEM32(r.esp + 0x38);
                r.esp += 0xC;
                MEM32(r.esp + 0x54) = r.eax, MEM32(r.esp + 0x58) = r.ecx, MEM32(r.esp + 0x5C) = r.edx;
                wf_native(&r, hle_46b5a0);
                wf_fld(g_st[0]);
                g_st[0] *= hle_f(r.esp + 0x50);
                r.esp += 4;
                wf_fstp(r.esp + 0x2C);
                wf_fld(hle_f(r.esp + 0x50));
                r.eax = MEM32(r.esp + 0x2C);
                g_st[0] *= g_st[1];
                MEM32(r.esp + 0x4C) = r.eax;
                r.eax = MEM32(r.esp + 0x38);
                MEM32(r.esp + 0x58) = r.eax;
                wf_fstp(r.esp + 0x30);
                wf_fld(hle_f(r.esp + 0x54));
                r.ecx = MEM32(r.esp + 0x30);
                g_st[0] *= g_st[1];
                MEM32(r.esp + 0x50) = r.ecx;
                r.ecx = MEM32(r.esp + 0x14);
                wf_fstp(r.esp + 0x34);
                r.edx = MEM32(r.esp + 0x34);
                MEM32(r.esp + 0x54) = r.edx;
                fp_pop_impl(g_st, &g_fp_top);
                /* the starting point F+0x3c: the wheel's position */
                r.edx = MEM32(r.ecx), r.eax = MEM32(r.ecx + 4);
                MEM32(r.esp + 0x3C) = r.edx;
                r.edx = MEM32(r.ecx + 8);
                MEM32(r.esp + 0x40) = r.eax;
                r.eax = MEM32(r.ecx + 0xC);
                MEM32(r.esp + 0x44) = r.edx, MEM32(r.esp + 0x48) = r.eax;
            }
            r.eax = MEM32(r.esp + 0x18);
            if (r.eax) {
                /* the attract mode's car: from surface 5, the effect (+0xd4 with its kind), the
                 * puffs along the way when the viewer is 1, then the end (+0xe4) */
                if (r.ebx < 5)
                    goto next;
                r.ecx = MEM32(0x50AFDCu);
                if (MEM32(r.ecx + 0x38) == 1) {
                    wf_halve(&r, r.esp);
                    r.ecx = MEM32(r.esp + 0x18), r.edx = MEM32(r.esp + 0x14);
                    r.eax = MEM32(self);
                    wf_push(&r, r.ecx), wf_push(&r, r.edx), wf_push(&r, r.edi);
                    r.ecx = self;
                    wf_callva(&r, MEM32(r.eax + 0xD4), 0x44A3B8u, 0x44A3B8u);
                    if ((int32_t)r.ebp > 0) {
                        wf_puffs(&r, r.esp, 1);
                        wf_push(&r, r.ebx);
                        wf_method(&r, 0xE4, 0, 0x44A3F6u);
                        goto next;
                    }
                } else {
                    r.ecx = MEM32(r.esp + 0x18), r.edx = MEM32(r.esp + 0x14);
                    r.eax = MEM32(self);
                    wf_push(&r, r.ecx), wf_push(&r, r.edx), wf_push(&r, r.edi);
                    r.ecx = self;
                    wf_callva(&r, MEM32(r.eax + 0xD4), 0x44A410u, 0x44A410u);
                }
                wf_push(&r, r.ebx);
                wf_method(&r, 0xE4, 0, 0x44A41Bu);
                goto next;
            }
            if (r.ebx != 0xA && r.ebx != 0xF && r.ebx != 7 && MEM32(r.esp + 0x5C) != 1)
                goto next;
            r.ecx = MEM32(0x50AFDCu);
            if (MEM32(r.ecx + 0x38) == 1) {
                wf_halve(&r, r.esp);
                if ((int32_t)r.ebp > 0)
                    wf_puffs(&r, r.esp, 0);
            } else {
                r.edx = MEM32(self);
                wf_push(&r, 0);
                r.eax = r.esp + 0x40;           /* the point F+0x3c */
                wf_push(&r, r.eax), wf_push(&r, r.edi);
                r.ecx = self;
                wf_callva(&r, MEM32(r.edx + 0xD4), 0x44A4B7u, 0x44A4B7u);
            }
            if (r.ebx == 7) {
                wf_push(&r, r.ebx);
                wf_method(&r, 0xE4, 1, 0x44A4C7u);
            }
        next:
            r.ebp = MEM32(r.esp + 0x14) + 0x10;
            r.edi++;
            MEM32(r.esp + 0x14) = r.ebp;
            if ((int32_t)r.edi > 3)
                break;
        }
    }
    /* pop edi, esi, ebp, ebx; add esp, 0x100; ret */
    r.edi = MEM32(r.esp), r.esi = MEM32(r.esp + 4), r.ebp = MEM32(r.esp + 8), r.ebx = MEM32(r.esp + 0xC);
    const uint32_t a = r.esp + 0x10;
    flags_add(a, 0x100);
    wf_out(&r);
    g_esp = a + 0x100 + 4;
    return 1;
}
