/* exe/objloop.c — the course objects' loops and draws (study/crowd.md, spec
 * docs/game/hle/exe/objects.md): the step's loops over the placed objects (0x47af90) and
 * the category lists (0x47b530), the draw loop (0x47b030), the street lamps' draw
 * (0x459ff0), the billboards' draw (0x45a4e0, with 0x45a580 inline), the crowd's hierarchy
 * walks (0x458780 the people jumping aside, 0x457200 the moving crowd, 0x458db0 the starter).
 * Each is the lifted code's sequence of guest calls with the same registers, stack slots and
 * flags; what changes is how the calls are made: the objects' trivial methods inline (their
 * effect on the machine written out), a Game HLE routine through its native code (nat_at,
 * 2026-11-19), the others through the lifted function, looked up as RECOMP_ICALL does. (MGameGL's matrix methods run natively, 2026-11-14, cost more PC
 * instructions than their lifted SSE code: study/crowd.md.)
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

#define OBJ_DEV 0x50B114u                       /* the 3D device (MGameGL) */
#define OBJ_DEV2 0x50B118u                      /* the state device */
#define OBJ_D3D 0x50B110u

/* an object's first 64 bytes fetched ahead of its turn (reads only: the loops wait on memory,
 * performance-facts.md §4o); a null pointer fetches nothing */
static inline void obj_prefetch(uint32_t obj)
{
    if (obj) {
        __builtin_prefetch((const void *)ADDR(obj));
        __builtin_prefetch((const void *)ADDR(obj + 0x20));
    }
}

/* a method call: the arguments pushed down to sp, the target va, ecx and the other registers
 * as the caller set them. The objects' trivial methods are written out here (each as its
 * lifted function leaves the machine: eax, flags, the memory it writes, the stack after its
 * ret); anything else is the lifted function. Returns
 * esp after the callee's ret. */
static uint32_t ocall(uint32_t sp, uint32_t va)
{
    MEM32(sp - 4) = RECOMP_RETADDR;
    switch (va) {
    case 0x455840u:                             /* the « active » test: [ecx+0x2c] & [0x4a1728] != 0 */
    case 0x456E10u: {                           /* its twin on [ecx+0x28] & [0x49d440] */
        const uint32_t v = va == 0x455840u ? MEM32(g_ecx + 0x2c) & MEM32(0x4A1728u)
                                           : MEM32(g_ecx + 0x28) & MEM32(0x49D440u);
        g_eax = v != 0;                         /* neg; sbb; neg */
        flags_cmp(0, (uint32_t)-(int32_t)g_eax);   /* the last neg: 0 - (sbb's 0 or -1) */
        return sp;
    }
    case 0x459FE0u:
    case 0x47ED20u:                             /* xor eax, eax; ret */
        g_eax = 0;
        hle_flags_test(0);
        return sp;
    case 0x459F00u:
    case 0x483970u:                             /* xor eax, eax; ret 0xc */
        g_eax = 0;
        hle_flags_test(0);
        return sp + 0xc;
    case 0x401380u:                             /* ret */
        return sp;
    case 0x47D810u:                             /* ret 4 */
        return sp + 4;
    case 0x455850u: {                           /* and [ecx+0x2c], 0xffff0000; ret */
        const uint32_t v = MEM32(g_ecx + 0x2c) & 0xFFFF0000u;
        hle_touch(g_ecx + 0x2c, 4);
        MEM32(g_ecx + 0x2c) = v;
        hle_flags_test(v);
        return sp;
    }
    default:
        break;
    }
    if (nat_at(sp - 4, va))                     /* a Game HLE routine: its native code (2026-11-19) */
        return g_esp;
    recomp_func_t fn;                           /* RECOMP_ICALL's own lookup (its inline cache) */
    RECOMP_RESOLVE(va, fn);
    if (!fn) {
        fprintf(stderr, "[hle] exe: the method at 0x%08x not found\n", va);
        abort();                                /* the lifted code's icall would fail here as well */
    }
    g_esp = sp - 4;
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
    return g_esp;
}

/* push v: the slot written, sp moved */
#define OPUSH(v) (sp -= 4, MEM32(sp) = (v))
/* this->method(args pushed): the device in eax, its table in reg (as the lifted code loads them) */

/* exe:0x47b030 (ecx the course manager), plain ret: every placed object (the +0x5c objects
 * listed from +0x60) asked its +4 (« active »); an active one drawn by its +0x38 */
static int hle_47b030(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    MEM32(E - 4) = g_esi;
    uint32_t esi = self + 0x60;
    hle_flags_test(esi);
    MEM32(E - 8) = g_edi;
    const uint32_t sp = E - 8;
    if (esi) {
        uint32_t edi = MEM32(self + 0x5c);
        hle_flags_test(edi);
        g_edi = edi;
        while (edi) {
            if (edi > 2)                        /* the object two on fetched ahead (2026-11-20) */
                obj_prefetch(MEM32(esi + 8));
            g_esi = esi;
            g_ecx = MEM32(esi), g_eax = MEM32(g_ecx);
            ocall(sp, MEM32(g_eax + 4));
            hle_flags_test(g_eax);
            if (g_eax) {
                g_ecx = MEM32(esi), g_edx = MEM32(g_ecx);
                ocall(sp, MEM32(g_edx + 0x38));
            }
            flags_add(esi, 4);
            esi += 4;
            g_esi = esi;
            g_flag_k = FK_DEC, g_flag_a = edi, g_flag_b = 1;
            edi--;
            g_edi = edi;
        }
    }
    g_edi = MEM32(E - 8), g_esi = MEM32(E - 4);
    g_esp = E + 4;
    return 1;
}

/* one object of the step's loops: its +4; active: +0xc, else +0x10 (a1, a2, a3), either one
 * set: +0x28; not active: +8 (a1, a2, a3), set: +0x2c (mgr) and +0x24. sp the loop's esp,
 * a1 at sp + o1 (read there, as the lifted code reloads it), a2/a3 in ebp/ebx (0x47af90) or
 * ebx/edi (0x47b530): the three pushed as given. */
static void step_object(uint32_t sp, uint32_t obj, uint32_t p1, uint32_t p2, uint32_t p3, uint32_t mgr, int b530)
{
    g_ecx = obj, g_eax = MEM32(obj);
    ocall(sp, MEM32(g_eax + 4));
    hle_flags_test(g_eax);
    if (g_eax) {
        g_edx = MEM32(obj), g_ecx = obj;
        ocall(sp, MEM32(g_edx + 0xc));
        hle_flags_test(g_eax);
        if (!g_eax) {
            if (!b530)
                g_ecx = p1;                     /* mov ecx, [esp+0x14] */
            g_eax = MEM32(obj);
            MEM32(sp - 4) = p3, MEM32(sp - 8) = p2, MEM32(sp - 0xc) = p1;
            g_ecx = obj;
            ocall(sp - 0xc, MEM32(g_eax + 0x10));
            hle_flags_test(g_eax);
            if (!g_eax)
                return;
        }
        g_edx = MEM32(obj), g_ecx = obj;
        ocall(sp, MEM32(g_edx + 0x28));
        return;
    }
    if (!b530)
        g_ecx = p1;
    g_eax = MEM32(obj);
    MEM32(sp - 4) = p3, MEM32(sp - 8) = p2, MEM32(sp - 0xc) = p1;
    g_ecx = obj;
    ocall(sp - 0xc, MEM32(g_eax + 8));
    hle_flags_test(g_eax);
    if (!g_eax)
        return;
    if (b530) {
        g_eax = mgr;                            /* mov eax, [esp+0x14]; mov edx, [esi]; push eax */
        g_edx = MEM32(obj);
    } else
        g_edx = MEM32(obj);                     /* mov edx, [esi]; push edi */
    MEM32(sp - 4) = mgr;
    g_ecx = obj;
    ocall(sp - 4, MEM32(g_edx + 0x2c));
    if (b530)
        g_edx = MEM32(obj);                     /* mov edx, [esi] */
    else
        g_eax = MEM32(obj);                     /* mov eax, [esi] */
    g_ecx = obj;
    ocall(sp, MEM32((b530 ? g_edx : g_eax) + 0x24));
}

/* exe:0x47b530 (ecx the course manager; a1, a2, a3), thiscall ret 0xc: nothing when the race
 * block's +0x38 is 4 with bit 0x20 of its +0x44; else the 12 category lists from
 * [+0x22d8] + 0x10 (12 bytes apart), each a chain of groups (+8) holding a chain of objects
 * (from +4, then +8), each object through step_object */
static int hle_47b530(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    uint32_t eax = MEM32(0x50B108u);
    const uint32_t mode = MEM32(eax + 0x38);
    flags_cmp(mode, 4);
    MEM32(E - 4) = self;                        /* [esp+4], esp = E - 8 */
    g_eax = eax;
    if (mode == 4) {
        const uint32_t b = MEM32(eax + 0x44) & 0x20u;
        hle_flags_test(b);
        if (b) {
            flags_add(E - 8, 8);
            g_esp = E + 4 + 0xc;
            return 1;
        }
    }
    eax = MEM32(self + 0x22D8u);
    MEM32(E - 0xc) = ebx0;
    const uint32_t a2 = MEM32(E + 8);
    MEM32(E - 0x10) = ebp0;
    const uint32_t a1 = MEM32(E + 4);
    MEM32(E - 0x14) = esi0;
    flags_add(eax, 0xc);
    eax += 0xc;
    MEM32(E - 0x18) = edi0;
    const uint32_t sp = E - 0x18;
    const uint32_t a3 = MEM32(E + 0xc);
    g_ebx = a2, g_ebp = a1, g_edi = a3;
    uint32_t ecx = eax + 4;
    MEM32(E - 8) = 0xc;
    for (;;) {
        eax = MEM32(ecx);
        ecx += 0xc;
        hle_flags_test(eax);
        MEM32(E + 0xc) = eax, MEM32(E + 8) = ecx;
        while (eax) {
            uint32_t esi = MEM32(eax + 4);
            hle_flags_test(esi);
            while (esi) {
                obj_prefetch(MEM32(esi + 8));   /* the next node fetched while this one steps (2026-11-20) */
                g_esi = esi;
                step_object(sp, esi, a1, a2, a3, self, 1);
                esi = MEM32(esi + 8);
                hle_flags_test(esi);
                g_esi = esi;
            }
            eax = MEM32(E + 0xc);
            eax = MEM32(eax + 8);
            hle_flags_test(eax);
            MEM32(E + 0xc) = eax;
            g_eax = eax;
            if (!eax)
                ecx = MEM32(E + 8);
        }
        g_eax = eax, g_ecx = ecx;
        const uint32_t n = MEM32(E - 8);
        MEM32(E - 8) = n - 1;
        g_flag_k = FK_DEC, g_flag_a = n, g_flag_b = 1;
        if (n == 1)
            break;
    }
    g_edi = MEM32(E - 0x18), g_esi = MEM32(E - 0x14), g_ebp = MEM32(E - 0x10), g_ebx = MEM32(E - 0xc);
    flags_add(E - 8, 8);
    g_esp = E + 4 + 0xc;
    return 1;
}

/* exe:0x47af90 (ecx the course manager; a1, a2, a3), thiscall ret 0xc: the placed objects
 * (the +0x5c listed from +0x60) each through step_object (the manager for +0x2c), the
 * argument slots a2 and a3 used as the list's cursor and count; then 0x47b530 (a1, a2, a3) */
static int hle_47af90(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    MEM32(E - 4) = g_ebx;
    const uint32_t a3 = MEM32(E + 0xc), a2 = MEM32(E + 8);
    MEM32(E - 8) = g_ebp;
    MEM32(E - 0xc) = g_edi;
    g_ebx = a3, g_ebp = a2, g_edi = self;
    uint32_t eax = self + 0x60;
    hle_flags_test(eax);
    g_eax = eax;
    if (eax) {
        const uint32_t n = MEM32(self + 0x5c);
        g_ecx = n;
        hle_flags_test(n);
        MEM32(E + 0xc) = n;
        if (n) {
            MEM32(E - 0x10) = g_esi;
            const uint32_t sp = E - 0x10;
            for (;;) {
                if (MEM32(E + 0xc) > 2)         /* the object two on fetched ahead (2026-11-20) */
                    obj_prefetch(MEM32(eax + 8));
                const uint32_t obj = MEM32(eax);
                eax += 4;
                MEM32(E + 8) = eax;
                g_esi = obj;
                step_object(sp, obj, MEM32(E + 4), a2, a3, self, 0);
                const uint32_t c = MEM32(E + 0xc);
                MEM32(E + 0xc) = c - 1;
                g_flag_k = FK_DEC, g_flag_a = c, g_flag_b = 1;
                if (c == 1)
                    break;
                eax = MEM32(E + 8);
                g_eax = eax;
            }
            g_esi = MEM32(E - 0x10);
        }
    }
    const uint32_t sp = E - 0xc;
    g_ecx = MEM32(E + 4);
    MEM32(sp - 4) = a3, MEM32(sp - 8) = a2, MEM32(sp - 0xc) = g_ecx;
    g_ecx = self;
    RECOMP_CALL_SITE(0x0047B026u);
    call_atn(sp - 0xc, 0x0047B530u, sub_0047B530);
    g_edi = MEM32(E - 0xc), g_ebp = MEM32(E - 8), g_ebx = MEM32(E - 4);
    g_esp = E + 4 + 0xc;
    return 1;
}

/* the 3D device's method at off, the device pushed last (this), the other arguments already
 * pushed down to sp; eax the device, reg its table (as the lifted code loads them) */
static uint32_t dcall(uint32_t sp, uint32_t devp, uint32_t off, uint32_t *tabreg)
{
    const uint32_t d = MEM32(devp), t = MEM32(d);
    g_eax = d, *tabreg = t;
    MEM32(sp - 4) = d;
    return ocall(sp - 4, MEM32(t + off));
}

/* as dcall, the device pushed from ecx (eax left as the caller has it) */
static uint32_t ccall(uint32_t sp, uint32_t devp, uint32_t off, uint32_t *tabreg)
{
    const uint32_t d = MEM32(devp), t = MEM32(d);
    g_ecx = d, *tabreg = t;
    MEM32(sp - 4) = d;
    return ocall(sp - 4, MEM32(t + off));
}

/* exe:0x459ff0 (ecx a street lamp), plain ret: its centre (+0x30) against the sphere test
 * (the device's +0x100, radius 150); visible: the state device's texture (+0xac, the
 * model's +0xc), +0xe8 (1), +0xf0 (1), +0xe4 (0); [[0x50b110]+0xf688] 0 and the D3D
 * object's +0x18 (0); the device's push, translate (+0x30..+0x38), material (+0x54, the
 * model's +4), draw (+0x64, the model's first word), pop; then 1 and +0x18 (1) */
static int hle_459ff0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    uint32_t sp = E;
    OPUSH(g_esi);
    OPUSH(g_edi);
    const uint32_t frame = sp;
    g_esi = self;
    const uint32_t ctr = self + 0x30;
    g_edi = ctr;
    MEM32(sp - 4) = 0x43160000u, MEM32(sp - 8) = ctr;
    sp = dcall(sp - 8, OBJ_DEV, 0x100, &g_ecx);
    hle_flags_test(g_eax);
    if (g_eax) {
        const uint32_t mdl = MEM32(self + 0x28);
        g_ecx = MEM32(mdl + 0xc);
        MEM32(sp - 4) = g_ecx;
        sp = dcall(sp - 4, OBJ_DEV2, 0xac, &g_edx);
        MEM32(sp - 4) = 1;
        sp = dcall(sp - 4, OBJ_DEV2, 0xe8, &g_edx);
        MEM32(sp - 4) = 1;
        sp = dcall(sp - 4, OBJ_DEV2, 0xf0, &g_ecx);
        MEM32(sp - 4) = 0;
        sp = dcall(sp - 4, OBJ_DEV2, 0xe4, &g_edx);
        uint32_t o = MEM32(OBJ_D3D);
        hle_touch(o + 0xF688u, 4);
        MEM32(o + 0xF688u) = 0;
        g_eax = MEM32(o + 8), g_ecx = MEM32(g_eax);
        MEM32(sp - 4) = 0, MEM32(sp - 8) = g_eax;
        sp = ocall(sp - 8, MEM32(g_ecx + 0x18));
        sp = dcall(sp, OBJ_DEV, 0x90, &g_edx);
        g_edx = MEM32(self + 0x38);
        MEM32(sp - 4) = g_edx;
        g_edx = MEM32(self + 0x34);
        MEM32(sp - 8) = g_edx;
        g_edx = MEM32(ctr);
        MEM32(sp - 0xc) = g_edx;
        sp = dcall(sp - 0xc, OBJ_DEV, 0xa8, &g_ecx);
        g_edx = MEM32(MEM32(self + 0x28) + 4);
        MEM32(sp - 4) = g_edx;
        sp = dcall(sp - 4, OBJ_DEV, 0x54, &g_ecx);
        g_edx = MEM32(MEM32(self + 0x28));
        MEM32(sp - 4) = g_edx;
        sp = dcall(sp - 4, OBJ_DEV, 0x64, &g_ecx);
        sp = dcall(sp, OBJ_DEV, 0x98, &g_ecx);
        o = MEM32(OBJ_D3D);
        hle_touch(o + 0xF688u, 4);
        MEM32(o + 0xF688u) = 1;
        g_eax = MEM32(o + 8), g_edx = MEM32(g_eax);
        MEM32(sp - 4) = 1, MEM32(sp - 8) = g_eax;
        sp = ocall(sp - 8, MEM32(g_edx + 0x18));
    }
    g_edi = MEM32(frame), g_esi = MEM32(frame + 4);
    g_esp = E + 4;
    return 1;
}

/* exe:0x46d560 (ecx the renderer [0x50b110]; model, item, key) thiscall ret 0xc: an item drawn
 * now, or, when its pass (+0x14, -1 none) is marked deferred (bit 3 of the renderer's table +0x18
 * at it), queued for the flush (0x46c210) by 0x46c140, inline here: entry +0x238 (at most 256) of
 * the list at +0x23c, 0x54 bytes each, gets the 3D device [renderer]'s current matrix through its
 * +0x8c (MGameGL 0x1000f190: the stack's top, 64 bytes), then the model, the item, the key's bits
 * & 0x7fff80 (its sort key) and the key as a float (fld / fstp), and the count + 1. Spec:
 * docs/game/hle/exe/objects.md. Declines (nothing written) on the drawn-now path and on a full
 * list. Registers, flags (the inc, CF 0 from the and), the x87 slot the fld / fstp pair leaves,
 * the stack below esp as the lifted pair leaves them; the method natively when it is a routine
 * (method_at). Reads only, NEON brings nothing: one 64-byte copy (MGameGL's routine, NEON already). */
static int hle_46d560(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, a1 = MEM32(sp + 4), obj = MEM32(sp + 8), a3 = MEM32(sp + 0xc);
    const uint32_t pass = MEM32(obj + 0x14);
    if (pass == 0xFFFFFFFFu || !(MEM8(MEM32(self + 0x18) + pass * 4u) & 8))
        return 0;                               /* drawn now: the lifted code */
    const uint32_t n = MEM32(self + 0x238);
    if (n >= 0x100u)
        return 0;                               /* the list full */
    const uint32_t esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 4) = esi0, MEM32(sp - 8) = edi0; /* push esi; push edi */
    MEM32(sp - 0xc) = a3, MEM32(sp - 0x10) = obj, MEM32(sp - 0x14) = a1;
    const uint32_t S = sp - 0x18;               /* call 0x46c140: its return slot */
    MEM32(S) = RECOMP_RETADDR;
    const uint32_t dev = MEM32(self), vt = MEM32(dev), item = self + 0x23Cu + 0x54u * n;
    MEM32(S - 4) = self, MEM32(S - 8) = obj;    /* push esi; push edi */
    MEM32(S - 0xc) = item, MEM32(S - 0x10) = dev;
    g_eax = 21u * n, g_ecx = dev, g_edx = item, g_esi = self, g_edi = vt;
    g_flag_k = FK_CMP, g_flag_a = 8u * n, g_flag_b = n, g_flag_cf = (uint32_t)(8u * n < n);   /* sub eax, edx */
    RECOMP_CALL_SITE(0x0046C16Fu);
    method_at(S - 0x10, MEM32(vt + 0x8C));      /* the matrix into the item; ret 8 */
    const uint32_t c = MEM32(self + 0x238), it = self + 0x23Cu + 0x54u * c;
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(S + 0xc));   /* fld [esp+0x14]: the key */
    hle_touch(it + 0x40, 0x10);
    MEM32(it + 0x40) = a1, MEM32(it + 0x44) = obj, MEM32(it + 0x48) = a3 & 0x7FFF80u;
    hle_put_f32(it + 0x4c, (float)g_st[0]);   /* fstp */
    fp_pop_impl(g_st, &g_fp_top);
    hle_touch(self + 0x238, 4);
    MEM32(self + 0x238) = c + 1;
    g_eax = c + 1, g_ecx = 21u * c, g_edx = a3 & 0x7FFF80u;
    g_flag_k = FK_INC, g_flag_a = c, g_flag_b = 1, g_flag_cf = 0;
    g_esi = esi0, g_edi = edi0;
    g_esp = sp + 0x10;
    return 1;
}

/* exe:0x45a580 inline (ecx a billboard, its model at the argument slot E2 + 4), its return
 * slot at E2: the device's +0xe8 (the matrix's origin, the zero point at F, into F + 0x10);
 * +0x68 = +0x74, +0x70 = the model's +0xc; 0x46d560 (thiscall [0x50b110]; +0x54, +0x5c, the
 * origin's depth); ret 4 */
static uint32_t billboard_draw_at(uint32_t E2)
{
    const uint32_t F = E2 - 0x20, obj = g_ecx;
    MEM32(F - 4) = g_esi;
    MEM32(F - 8) = F;
    MEM32(F - 0xc) = F + 0x10;
    g_edx = F + 0x10;
    g_esi = obj;
    MEM32(F) = 0, MEM32(F + 4) = 0, MEM32(F + 8) = 0, MEM32(F + 0xc) = 0;
    uint32_t sp = dcall(F - 0xc, OBJ_DEV, 0xe8, &g_ecx);
    g_eax = MEM32(obj + 0x74);
    g_ecx = MEM32(sp + 0x28);
    hle_touch(obj + 0x68, 4);
    MEM32(obj + 0x68) = g_eax;
    g_edx = MEM32(g_ecx + 0xc);
    g_eax = MEM32(sp + 0x1c);
    MEM32(sp - 4) = g_eax;
    hle_touch(obj + 0x70, 4);
    MEM32(obj + 0x70) = g_edx;
    g_edx = MEM32(obj + 0x54);
    g_ecx = obj + 0x5c;
    MEM32(sp - 8) = g_ecx;
    g_ecx = MEM32(OBJ_D3D);
    MEM32(sp - 0xc) = g_edx;
    RECOMP_CALL_SITE(0x0045A5E6u);
    call_atn(sp - 0xc, 0x0046D560u, sub_0046D560);
    sp = g_esp;
    g_esi = MEM32(sp);
    sp += 4;
    flags_add(sp, 0x20);
    return sp + 0x20 + 4 + 4;                   /* add esp, 0x20; ret 4 */
}

/* exe:0x45a4e0 (ecx a billboard), plain ret: nothing when its +0x2c has bit 0x20000 or it has
 * no model (+0x28); else the device's push, translate (+0x30..+0x38), the sphere test (+0x100,
 * the model's +0x10, radius 240); visible: the state device's +0xec (5, 2), its own +0x48 (the
 * model; 0x45a580 inline), +0xec (5, 6); the pop */
static int hle_45a4e0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    uint32_t sp = E;
    OPUSH(g_esi);
    const uint32_t frame = sp;
    g_esi = self;
    const uint32_t f = MEM32(self + 0x2c) & 0x20000u;
    hle_flags_test(f);
    int go = 0;
    if (!f) {
        g_eax = MEM32(self + 0x28);
        hle_flags_test(g_eax);
        go = g_eax != 0;
    }
    if (go) {
        sp = dcall(sp, OBJ_DEV, 0x90, &g_ecx);
        g_ecx = MEM32(self + 0x38);
        MEM32(sp - 4) = g_ecx;
        g_ecx = MEM32(self + 0x34);
        MEM32(sp - 8) = g_ecx;
        g_ecx = MEM32(self + 0x30);
        MEM32(sp - 0xc) = g_ecx;
        sp = dcall(sp - 0xc, OBJ_DEV, 0xa8, &g_edx);
        g_ecx = MEM32(self + 0x28);
        MEM32(sp - 4) = 0x43700000u;
        flags_add(g_ecx, 0x10);
        g_ecx += 0x10;
        MEM32(sp - 8) = g_ecx;
        sp = dcall(sp - 8, OBJ_DEV, 0x100, &g_edx);
        hle_flags_test(g_eax);
        if (g_eax) {
            MEM32(sp - 4) = 2, MEM32(sp - 8) = 5;
            sp = dcall(sp - 8, OBJ_DEV2, 0xec, &g_edx);
            g_ecx = MEM32(self + 0x28);
            g_eax = MEM32(self);
            MEM32(sp - 4) = g_ecx;
            g_ecx = self;
            const uint32_t m48 = MEM32(g_eax + 0x48);
            if (m48 == 0x45A580u) {
                MEM32(sp - 8) = RECOMP_RETADDR;
                sp = billboard_draw_at(sp - 8);
            } else
                sp = ocall(sp - 4, m48);
            MEM32(sp - 4) = 6, MEM32(sp - 8) = 5;
            sp = dcall(sp - 8, OBJ_DEV2, 0xec, &g_edx);
        }
        sp = dcall(sp, OBJ_DEV, 0x98, &g_ecx);
    }
    g_esi = MEM32(frame);
    g_esp = E + 4;
    return 1;
}

/* exe:0x47e450 (ecx a car's wheel set; a1, kind), thiscall ret 8: a car's four wheels
 * (docs/game/hle/exe/cardraw.md « The wheels »). The model of each wheel object ([this+0x18] + 4i)
 * by the kind (0-3, else 2: its +0x24 table, or +0x2c when that entry is 0); the first wheel's
 * texture through the state device (+0xac), its +0xf0 (0) and +0xe8 (0), the D3D object's +0x18
 * (0, with [[0x50b110]+0xf688] = 0) unless the material's flag bit 0, the material (+0x54); then
 * each wheel: push, translate (the model's +0x20, (+0x24 - wheel +0x10) + wheel +0x38 in x87, +0x28),
 * turn +0xdc (+0x38), turn +0xd4 (+0x34, plus for the front two the steering cvtss2si([this+0x1c]
 * +0x18 × the float at 0x4a1498)), turn +0xcc (wheel +0x3c + model +0x30), scale +0xb8 (+0x40,
 * +0x44, +0x48), the light +0x50 (0), the model's mesh drawn by 0x46d050, pop. Each guest call as
 * the lifted code makes it (registers, stack slots, the x87 window); the device's methods reached
 * natively (nat_at), MGameGL's +0xdc and +0xb8 among them (2026-11-19). Registers, flags and frame
 * as the lifted code leaves them. */
static uint32_t wheel_model(uint32_t obj, uint32_t kind)
{
    const uint32_t k = (int32_t)kind >= 4 || (int32_t)kind < 0 ? 2u : kind;
    const uint32_t m = MEM32(obj + k * 4u + 0x24u);
    return m ? m : MEM32(obj + 0x2c);
}

static int hle_47e450(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    uint32_t sp = E;
    OPUSH(ebx0);
    OPUSH(ebp0);
    OPUSH(esi0);
    uint32_t esi = MEM32(E + 8);
    g_ebx = self;
    OPUSH(edi0);
    const uint32_t frame = sp;
    uint32_t edi = wheel_model(MEM32(MEM32(self + 0x18)), esi);
    g_esi = esi, g_edi = edi;
    g_ecx = MEM32(edi + 0xc);                   /* the texture */
    MEM32(sp - 4) = g_ecx;
    sp = dcall(sp - 4, OBJ_DEV2, 0xac, &g_edx);
    MEM32(sp - 4) = 0;
    sp = dcall(sp - 4, OBJ_DEV2, 0xf0, &g_edx);
    MEM32(sp - 4) = 0;
    sp = dcall(sp - 4, OBJ_DEV2, 0xe8, &g_ecx);
    g_edx = MEM32(edi + 4);
    if (!(MEM8(g_edx) & 1)) {
        const uint32_t o = MEM32(OBJ_D3D);
        hle_touch(o + 0xF688u, 4);
        MEM32(o + 0xF688u) = 0;
        g_eax = MEM32(o + 8), g_ecx = MEM32(g_eax);
        MEM32(sp - 4) = 0, MEM32(sp - 8) = g_eax;
        sp = ocall(sp - 8, MEM32(g_ecx + 0x18));
    }
    g_ecx = MEM32(edi + 4);                     /* the material */
    MEM32(sp - 4) = g_ecx;
    sp = dcall(sp - 4, OBJ_DEV, 0x54, &g_edx);
    for (edi = 0;; edi += 4) {
        if (edi)
            esi = MEM32(sp + 0x18);             /* the kind again */
        g_edi = edi, g_esi = esi;
        sp = dcall(sp, OBJ_DEV, 0x90, &g_edx);  /* push */
        const uint32_t wheel = MEM32(edi + MEM32(self + 0x18));
        g_eax = wheel;
        esi = wheel_model(wheel, esi);
        g_esi = esi;
        /* translate (x, (y0 - wheel +0x10) + wheel +0x38, z): x87 */
        const uint32_t dev = MEM32(OBJ_DEV), vt = MEM32(dev);
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(esi + 0x24));
        g_st[0] = g_st[0] - (double)hle_f32(wheel + 0x10);
        g_ebp = MEM32(esi + 0x28);
        g_st[0] = g_st[0] + (double)hle_f32(wheel + 0x38);
        g_eax = MEM32(esi + 0x20);
        MEM32(sp - 4) = g_ebp;
        hle_put_f32(sp - 8, (float)fp_pop_impl(g_st, &g_fp_top));
        MEM32(sp - 0xc) = g_eax, MEM32(sp - 0x10) = dev;
        g_ecx = dev, g_edx = vt;
        sp = ocall(sp - 0x10, MEM32(vt + 0xa8));
        g_edx = MEM32(esi + 0x38);              /* turn +0xdc */
        MEM32(sp - 4) = g_edx;
        sp = dcall(sp - 4, OBJ_DEV, 0xdc, &g_ecx);
        if ((int32_t)edi > 4) {                 /* the rear wheels: turn +0xd4 by the model's +0x34 */
            g_eax = MEM32(OBJ_DEV);
            g_edx = MEM32(esi + 0x34);
            MEM32(sp - 4) = g_edx;
            sp = dcall(sp - 4, OBJ_DEV, 0xd4, &g_ecx);
        } else {                                /* the front: plus the steering */
            const uint32_t d2 = MEM32(OBJ_DEV), v2 = MEM32(d2), st = MEM32(self + 0x1c);
            g_eax = d2, g_ecx = st;
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x4A1498u));
            g_st[0] = g_st[0] * (double)hle_f32(st + 0x18);
            g_ebp = v2;
            hle_put_f32(sp - 4, (float)fp_pop_impl(g_st, &g_fp_top));
            g_esp = sp - 4;
            inl_46b660();                       /* cvtss2si: eax */
            g_edx = MEM32(esi + 0x34);
            flags_add(sp - 4, 4);               /* add esp, 4 */
            const uint32_t a = g_eax;
            g_eax = a + g_edx;
            flags_add(a, g_edx);                /* add eax, edx */
            g_edx = MEM32(OBJ_DEV);
            MEM32(sp - 4) = g_eax, MEM32(sp - 8) = g_edx;
            sp = ocall(sp - 8, MEM32(v2 + 0xd4));
        }
        {                                       /* turn +0xcc by the wheel's +0x3c plus the model's +0x30 */
            const uint32_t w = MEM32(MEM32(self + 0x18) + edi), b = MEM32(esi + 0x30), c = MEM32(w + 0x3c);
            g_ebp = b;
            g_edx = c + b;
            flags_add(c, b);
            MEM32(sp - 4) = g_edx;
            sp = dcall(sp - 4, OBJ_DEV, 0xcc, &g_ecx);
        }
        MEM32(sp - 4) = MEM32(esi + 0x48);      /* scale +0xb8 */
        MEM32(sp - 8) = MEM32(esi + 0x44);
        g_edx = MEM32(esi + 0x40);
        MEM32(sp - 0xc) = g_edx;
        sp = dcall(sp - 0xc, OBJ_DEV, 0xb8, &g_ecx);
        MEM32(sp - 4) = 0;                      /* the light +0x50 */
        sp = dcall(sp - 4, OBJ_DEV, 0x50, &g_ecx);
        g_edx = MEM32(esi);                     /* the mesh drawn: 0x46d050 (thiscall [0x50b110]) */
        g_ecx = MEM32(OBJ_D3D);
        MEM32(sp - 4) = g_edx;
        RECOMP_CALL_SITE(0x0047E5E6u);
        call_atn(sp - 4, 0x0046D050u, sub_0046D050);
        sp = g_esp;
        sp = dcall(sp, OBJ_DEV, 0x98, &g_ecx);  /* pop */
        if (edi + 4 > 0xC)
            break;
    }
    flags_cmp(edi + 4, 0xC);                    /* add edi, 4; cmp edi, 0xc */
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;
    (void)frame;
    g_esp = E + 0xC;                            /* pop edi, esi, ebp, ebx; ret 8 */
    return 1;
}

/* exe:0x458780 (ecx a person jumping aside; a node, a second argument), thiscall ret 8: for
 * each node of the chain (+0x14): the device's push; translate by the node's position for
 * the object's frame (+0x50: the node's +4 array, 12 bytes a frame; none: its model's +0x20);
 * its turns for that frame (the node's +8 array, else the model's +0x30): +0xdc (z), +0xd4
 * (y), +0xcc (x), each when not zero; the model drawn (+0x64, its first word); the children
 * (+0x10) through the object's +0x48 (children, 0); the pop */
static int hle_458780(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    uint32_t sp = E;
    OPUSH(g_ebx);
    OPUSH(g_esi);
    uint32_t node = MEM32(E + 4);
    hle_flags_test(node);
    g_ebx = self;
    if (node) {
        OPUSH(g_edi);
        const uint32_t frame = sp;
        do {
            g_esi = node;
            sp = dcall(frame, OBJ_DEV, 0x90, &g_ecx);
            g_ecx = MEM32(node + 4);
            hle_flags_test(g_ecx);
            uint32_t pos;
            if (g_ecx) {
                const uint32_t fr = MEM32(self + 0x50);
                g_edx = fr * 3u;
                pos = g_ecx + g_edx * 4u;
            } else {
                pos = MEM32(node);
                flags_add(pos, 0x20);
                pos += 0x20;
            }
            MEM32(sp - 4) = MEM32(pos + 8);
            MEM32(sp - 8) = MEM32(pos + 4);
            MEM32(sp - 0xc) = MEM32(pos);
            g_edi = MEM32(pos + 4), g_eax = MEM32(pos);
            sp = ccall(sp - 0xc, OBJ_DEV, 0xa8, &g_edx);
            g_eax = MEM32(node + 8);
            hle_flags_test(g_eax);
            uint32_t rot;
            if (g_eax) {
                g_ecx = MEM32(self + 0x50) * 3u;
                rot = g_eax + g_ecx * 4u;
            } else {
                rot = MEM32(node);
                flags_add(rot, 0x30);
                rot += 0x30;
            }
            g_edi = rot;
            g_eax = MEM32(rot + 8);
            hle_flags_test(g_eax);
            if (g_eax) {
                MEM32(sp - 4) = g_eax;
                sp = ccall(sp - 4, OBJ_DEV, 0xdc, &g_edx);
            }
            g_eax = MEM32(rot + 4);
            hle_flags_test(g_eax);
            if (g_eax) {
                MEM32(sp - 4) = g_eax;
                sp = ccall(sp - 4, OBJ_DEV, 0xd4, &g_edx);
            }
            g_edi = MEM32(rot);
            hle_flags_test(g_edi);
            if (g_edi) {
                MEM32(sp - 4) = g_edi;
                sp = dcall(sp - 4, OBJ_DEV, 0xcc, &g_ecx);
            }
            g_ecx = MEM32(MEM32(node));
            MEM32(sp - 4) = g_ecx;
            sp = dcall(sp - 4, OBJ_DEV, 0x64, &g_edx);
            g_eax = MEM32(node + 0x10);
            hle_flags_test(g_eax);
            if (g_eax) {
                g_edx = MEM32(self);
                MEM32(sp - 4) = 0, MEM32(sp - 8) = g_eax;
                g_ecx = self;
                sp = ocall(sp - 8, MEM32(g_edx + 0x48));
            }
            sp = dcall(sp, OBJ_DEV, 0x98, &g_ecx);
            node = MEM32(node + 0x14);
            hle_flags_test(node);
            g_esi = node;
        } while (node);
        g_edi = MEM32(frame);
    }
    g_esi = MEM32(E - 8), g_ebx = MEM32(E - 4);
    g_esp = E + 4 + 8;
    return 1;
}

/* exe:0x457200 (ecx a person of the moving crowd; a node, a second argument), thiscall ret 8:
 * for each node of the chain (+0x14): the device's push; translate by its model's +0x20..
 * +0x28; with a turn array (+8): +0xdc by its entry for frame (+0x50 >> 1, 12 bytes an entry,
 * the word at +8); the model drawn (+0x64); the children (+0x10) through +0x48 (children,
 * 0); the pop */
static int hle_457200(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    uint32_t sp = E;
    OPUSH(g_esi);
    uint32_t node = MEM32(E + 4);
    hle_flags_test(node);
    OPUSH(g_edi);
    g_edi = self;
    if (node) {
        OPUSH(g_ebx);
        const uint32_t frame = sp;
        do {
            g_esi = node;
            sp = dcall(frame, OBJ_DEV, 0x90, &g_ecx);
            uint32_t m = MEM32(node);
            g_ebx = MEM32(m + 0x28);
            MEM32(sp - 4) = g_ebx;
            flags_add(m, 0x20);
            m += 0x20;
            g_ebx = MEM32(m + 4);
            MEM32(sp - 8) = g_ebx;
            MEM32(sp - 0xc) = MEM32(m);
            {
                const uint32_t d = MEM32(OBJ_DEV), t = MEM32(d);
                g_ecx = d, g_edx = t, g_eax = MEM32(m);
                MEM32(sp - 0x10) = d;
                sp = ocall(sp - 0x10, MEM32(t + 0xa8));
            }
            g_ecx = MEM32(node + 8);
            hle_flags_test(g_ecx);
            if (g_ecx) {
                const int32_t fr = (int32_t)MEM32(self + 0x50) >> 1;
                const uint32_t d = MEM32(OBJ_DEV);
                g_edx = d, g_ebx = MEM32(d);
                g_eax = (uint32_t)fr * 3u;
                g_ecx = MEM32(g_ecx + g_eax * 4u + 8);
                MEM32(sp - 4) = g_ecx, MEM32(sp - 8) = d;
                sp = ocall(sp - 8, MEM32(g_ebx + 0xdc));
            }
            g_ecx = MEM32(MEM32(node));
            MEM32(sp - 4) = g_ecx;
            sp = dcall(sp - 4, OBJ_DEV, 0x64, &g_edx);
            g_eax = MEM32(node + 0x10);
            hle_flags_test(g_eax);
            if (g_eax) {
                g_edx = MEM32(self);
                MEM32(sp - 4) = 0, MEM32(sp - 8) = g_eax;
                g_ecx = self;
                sp = ocall(sp - 8, MEM32(g_edx + 0x48));
            }
            sp = dcall(sp, OBJ_DEV, 0x98, &g_ecx);
            node = MEM32(node + 0x14);
            hle_flags_test(node);
            g_esi = node;
        } while (node);
        g_ebx = MEM32(frame);
    }
    g_edi = MEM32(E - 8), g_esi = MEM32(E - 4);
    g_esp = E + 4 + 8;
    return 1;
}

/* exe:0x458db0 (ecx the starter; a node), thiscall ret 4: for each node of the chain
 * (+0x14): the state device's texture (+0xac, the model's +0xc) and +0xe8 (that texture
 * differs from [0x4ca530]); a model whose +0x68 is 3: the device's +0x94, its draw (+0x64)
 * and pop, and the walk ends; else push, translate (the node's +4 array for frame +0x50 >> 1,
 * else the model's +0x20), the turns (the node's +8 array: +0xdc, +0xd4, +0xcc, each one
 * made), draw, the model's +0x70 through +0x128 (+0x70, +0x74) when set, the children
 * (+0x10) through +0x68, the pop */
static int hle_458db0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    uint32_t sp = E;
    OPUSH(g_ebx);
    OPUSH(g_esi);
    uint32_t node = MEM32(E + 4);
    hle_flags_test(node);
    OPUSH(g_edi);
    const uint32_t frame = sp;
    g_ebx = self;
    while (node) {
        g_esi = node;
        g_edx = MEM32(MEM32(node) + 0xc);
        MEM32(frame - 4) = g_edx;
        sp = dcall(frame - 4, OBJ_DEV2, 0xac, &g_ecx);
        g_edx = MEM32(MEM32(node) + 0xc);
        {
            const uint32_t d = MEM32(OBJ_DEV2);
            g_eax = d, g_edi = MEM32(d);
            const uint32_t ne = g_edx != MEM32(0x4CA530u);
            flags_cmp(g_edx, MEM32(0x4CA530u));
            g_ecx = ne;
            MEM32(sp - 4) = ne, MEM32(sp - 8) = d;
            sp = ocall(sp - 8, MEM32(g_edi + 0xe8));
        }
        g_eax = MEM32(node);
        const uint32_t k = MEM32(g_eax + 0x68);
        flags_cmp(k, 3);
        g_eax = MEM32(OBJ_DEV);
        if (k == 3) {
            g_edx = MEM32(g_eax);
            MEM32(sp - 4) = g_eax;
            sp = ocall(sp - 4, MEM32(g_edx + 0x94));
            g_edx = MEM32(MEM32(node));
            MEM32(sp - 4) = g_edx;
            sp = dcall(sp - 4, OBJ_DEV, 0x64, &g_ecx);
            sp = dcall(sp, OBJ_DEV, 0x98, &g_ecx);
            break;
        }
        g_ecx = MEM32(g_eax);
        MEM32(sp - 4) = g_eax;
        sp = ocall(sp - 4, MEM32(g_ecx + 0x90));
        g_ecx = MEM32(node + 4);
        hle_flags_test(g_ecx);
        uint32_t pos;
        if (g_ecx) {
            const int32_t fr = (int32_t)MEM32(self + 0x50) >> 1;
            g_eax = (uint32_t)fr;
            g_edx = (uint32_t)fr * 3u;
            pos = g_ecx + g_edx * 4u;
        } else {
            pos = MEM32(node);
            flags_add(pos, 0x20);
            pos += 0x20;
        }
        MEM32(sp - 4) = MEM32(pos + 8);
        MEM32(sp - 8) = MEM32(pos + 4);
        MEM32(sp - 0xc) = MEM32(pos);
        g_edi = MEM32(pos + 4), g_eax = MEM32(pos);
        sp = ccall(sp - 0xc, OBJ_DEV, 0xa8, &g_edx);
        g_ecx = MEM32(node + 8);
        hle_flags_test(g_ecx);
        if (g_ecx) {
            const int32_t fr = (int32_t)MEM32(self + 0x50) >> 1;
            g_eax = (uint32_t)fr;
            g_edx = (uint32_t)fr * 3u;
            const uint32_t rot = g_ecx + g_edx * 4u;
            g_edi = rot;
            g_edx = MEM32(rot + 8);
            MEM32(sp - 4) = g_edx;
            sp = dcall(sp - 4, OBJ_DEV, 0xdc, &g_ecx);
            g_edx = MEM32(rot + 4);
            MEM32(sp - 4) = g_edx;
            sp = dcall(sp - 4, OBJ_DEV, 0xd4, &g_ecx);
            g_edx = MEM32(rot);
            MEM32(sp - 4) = g_edx;
            sp = dcall(sp - 4, OBJ_DEV, 0xcc, &g_ecx);
        }
        g_edx = MEM32(MEM32(node));
        MEM32(sp - 4) = g_edx;
        sp = dcall(sp - 4, OBJ_DEV, 0x64, &g_ecx);
        g_eax = MEM32(node);
        g_ecx = MEM32(g_eax + 0x70);
        hle_flags_test(g_ecx);
        if (g_ecx) {
            g_eax = MEM32(g_eax + 0x74);
            const uint32_t d = MEM32(OBJ_DEV);
            g_edx = d, g_edi = MEM32(d);
            MEM32(sp - 4) = g_eax, MEM32(sp - 8) = g_ecx, MEM32(sp - 0xc) = d;
            sp = ocall(sp - 0xc, MEM32(g_edi + 0x128));
        }
        g_eax = MEM32(node + 0x10);
        hle_flags_test(g_eax);
        if (g_eax) {
            g_edx = MEM32(self);
            MEM32(sp - 4) = g_eax;
            g_ecx = self;
            sp = ocall(sp - 4, MEM32(g_edx + 0x68));
        }
        sp = dcall(sp, OBJ_DEV, 0x98, &g_ecx);
        node = MEM32(node + 0x14);
        hle_flags_test(node);
        g_esi = node;
    }
    g_edi = MEM32(frame), g_esi = MEM32(frame + 4), g_ebx = MEM32(frame + 8);
    g_esp = E + 4 + 4;
    return 1;
}
