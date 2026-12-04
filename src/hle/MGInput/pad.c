/* MGInput/pad.c — an input action's update (0x10008630), with the analog
 * response curve `pad_curve`.
 * Part of MGInput_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* the analog value (-10000..10000, 0 inside the dead zone) reshaped by the
 * options: pad_curve (percent, 100 linear: the game's; above 100 finer near
 * the centre), applied between the dead zone's edge and full travel */
static int32_t pad_shape(int32_t v)
{
    static int curve = -1;
    if (curve < 0) {
        curve = hal_option("pad_curve", 100);
        if (curve < 25 || curve > 400)
            curve = 100;
    }
    if (curve == 100 || v == 0 || v == 10000 || v == -10000)
        return v;
    const double t = (v < 0 ? -v : v) / 10000.0;
    int32_t m = (int32_t)(10000.0 * pow(t, curve / 100.0) + 0.5);
    if (m < 1)
        m = 1;                                  /* still pressed: the game's counters see it */
    return v < 0 ? -m : m;
}

/* MGInput:0x10008630 (rec, src), stdcall ret 8. With a source (src != 0) it
 * polls it for each of the record's sources (the lifted code: declined here).
 * Without one: when every source answered (+0x134 equals the mask of +0x138
 * bits) the value +0x12c over its range +0x130 is scaled to -10000..10000
 * (at or past the range: ±10000), else 0; then, on its magnitude, the dead
 * zone +0x110 (0 at or below it) and the saturation +0x114, compared with the
 * raw value (at or past it: ±10000), else (|v| - dz) 10000 / (sat - dz) with
 * v's sign: the action's value +0x120. The press counter +0x124 (frames held,
 * or minus the frames held at the release), and the event +0x128: 1 at the
 * press and at each repeat (first after +0x118 frames, then every +0x11c), -1
 * at the release, else 0; +0x134 cleared. eax 0; ecx, edx as each path leaves
 * them; the four pushes in the frame. Declined: a division the CPU would
 * fault on (a zero divisor, or -2^31 / -1). */
static int hle_56c0(void);                      /* xinput.c, included after this file */
static inline void flags_cmp_8630(uint32_t a, uint32_t b)   /* cmp a, b */
{
    g_flag_k = FK_CMP, g_flag_a = a, g_flag_b = b, g_flag_cf = (uint32_t)(a < b);
}

/* the source's query method (+0x58) called from sp (its four arguments below sp, the return slot
 * at sp - 4): sr2-patcher's query (MGInput 0x100056c0, this module) natively, as a direct call
 * would reach it (not in the check builds, where each routine is checked alone: there, and when
 * it declines or is another function, the lifted function) */
static void pad_query(uint32_t sp, uint32_t va)
{
    MEM32(sp - 4) = RECOMP_RETADDR;
    g_esp = sp - 4;
    const uint32_t caller = g_cur_func;
#ifndef SR2_GAME_HLE_CHECK
    if (va - mod_base + mod_pref == 0x100056C0u && hle_56c0()) {
        g_cur_func = caller;
        return;
    }
#endif
    recomp_func_t fn = 0;
    RECOMP_RESOLVE(va, fn);
    if (!fn) {
        fprintf(stderr, "[hle] MGInput: the method at 0x%08x not found\n", va);
        abort();                                /* the lifted code's call would fail as well */
    }
    fn();
    g_cur_func = caller;
}

/* MGInput:0x10008630 with a source (2026-12-04, performance-facts §4z21: ~80 queries a frame, the
 * routine declined there before): for each of the record's sources i (+0x138 of them), the
 * source's +0x58 asked (src, the code +0x13c + 4 i, the value and the range written over the
 * routine's own two argument slots); an answer (eax not negative) with a non-zero value: the
 * first source's value and range kept in +0x12c and +0x130, and bit i set in +0x134. eax the
 * last value (the first argument's slot); ecx and edx as the last source leaves them; the four
 * pushes in the frame and the call's four arguments below them; the flags of the loop's last
 * compare (of `test` when there is no source). */
static int pad_8630_src(uint32_t sp)
{
    const uint32_t rec = MEM32(sp + 4), src = MEM32(sp + 8);
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_ebp, MEM32(sp - 0xC) = g_esi, MEM32(sp - 0x10) = g_edi;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    uint32_t n = MEM32(rec + 0x138);
    if (!n)
        hle_flags_test(0);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t vt = MEM32(src), code = MEM32(rec + 0x13C + 4 * i);
        MEM32(sp - 0x14) = sp + 8;              /* range out: the source's slot */
        MEM32(sp - 0x18) = sp + 4;              /* value out: the record's slot */
        MEM32(sp - 0x1C) = code;
        MEM32(sp - 0x20) = src;
        g_eax = vt, g_ecx = code, g_edx = sp + 4;
        g_ebx = src, g_ebp = 1, g_esi = rec, g_edi = i;
        pad_query(sp - 0x20, MEM32(vt + 0x58));
        g_ebx = src, g_ebp = 1, g_esi = rec, g_edi = i;   /* (callee-saved: as the callee leaves them) */
        if ((int32_t)g_eax >= 0) {
            const uint32_t value = MEM32(sp + 4);
            if (value) {
                if (!i) {
                    g_edx = MEM32(sp + 8);
                    hle_touch(rec + 0x12C, 8);
                    MEM32(rec + 0x12C) = value, MEM32(rec + 0x130) = g_edx;
                }
                g_ecx = i;
                hle_touch(rec + 0x134, 4);
                MEM32(rec + 0x134) |= 1u << (i & 31);
            }
        }
        n = MEM32(rec + 0x138);
        flags_cmp_8630(i + 1, n);
    }
    g_eax = MEM32(sp + 4);
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    g_esp = sp + 0xC;
    return 1;
}

static int hle_8630(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    if (MEM32(sp + 8))
        return pad_8630_src(sp);
    const uint32_t rec = MEM32(sp + 4);
    const int32_t dz = (int32_t)MEM32(rec + 0x110), sat = (int32_t)MEM32(rec + 0x114);
    const uint32_t count = MEM32(rec + 0x138);
    uint32_t ecx = count, edx = ~(0xFFFFFFFFu << (count & 31));
    int32_t ebx = 0, eax = 0, v;
    int neg = 0;
    if (edx == MEM32(rec + 0x134)) {
        ebx = (int32_t)MEM32(rec + 0x12c), ecx = MEM32(rec + 0x130);
        const int32_t range = (int32_t)ecx;
        if (ebx == 0)
            eax = 0;
        else if (ebx >= range)
            eax = 10000;
        else if (ebx <= (int32_t)(0u - ecx))
            eax = -10000, neg = 1;
        else {
            const int32_t num = (int32_t)((uint32_t)ebx * 10000u);
            if (range == 0 || (num == INT32_MIN && range == -1))
                return 0;
            eax = num / range, edx = (uint32_t)(num % range);
            neg = eax < 0;
        }
    }
    /* the dead zone and the saturation */
    if (neg) {
        const int32_t mag = eax == INT32_MIN ? INT32_MIN : (eax < 0 ? -eax : eax);
        edx = 0xFFFFFFFFu;                      /* cdq of a negative eax */
        if (mag <= dz)
            v = 0;
        else {
            ecx = (uint32_t)sat;
            const int32_t rmag = (int32_t)(((uint32_t)ebx ^ (uint32_t)(ebx >> 31)) - (uint32_t)(ebx >> 31));
            edx = ebx < 0 ? 0xFFFFFFFFu : 0;    /* cdq of the raw value */
            if (rmag >= sat)
                v = -10000;
            else {
                const int32_t num = (int32_t)((uint32_t)(dz - mag) * 10000u), d = sat - dz;
                if (d == 0 || (num == INT32_MIN && d == -1))
                    return 0;
                ecx = (uint32_t)d;
                v = num / d, edx = (uint32_t)(num % d);
            }
        }
    } else {
        edx = (uint32_t)dz;
        if (eax <= dz)
            v = 0;
        else {
            ecx = (uint32_t)sat;
            if (ebx >= sat)
                v = 10000;
            else {
                const int32_t num = (int32_t)((uint32_t)(eax - dz) * 10000u), d = sat - dz;
                if (d == 0 || (num == INT32_MIN && d == -1))
                    return 0;
                ecx = (uint32_t)d;
                v = num / d, edx = (uint32_t)(num % d);
            }
        }
    }
    /* the repeat's division, checked before anything is written */
    const int32_t first = (int32_t)MEM32(rec + 0x118), rep = (int32_t)MEM32(rec + 0x11c);
    int32_t cnt = (int32_t)MEM32(rec + 0x124);
    v = pad_shape(v);
    cnt = v != 0 ? (cnt >= 0 ? (int32_t)((uint32_t)cnt + 1u) : 1) : (cnt > 0 ? -cnt : 0);
    if (cnt > 1 && cnt > first && rep != 0 && (int32_t)((uint32_t)cnt - (uint32_t)first) == INT32_MIN && rep == -1)
        return 0;
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_ebp, MEM32(sp - 0xc) = g_esi, MEM32(sp - 0x10) = g_edi;
    hle_touch(rec + 0x120, 12);
    hle_touch(rec + 0x134, 4);
    MEM32(rec + 0x120) = (uint32_t)v;
    MEM32(rec + 0x124) = (uint32_t)cnt;
    int32_t ev = 0;
    if (cnt == 0)
        ev = 0;
    else if (cnt < 0)
        ev = -1;
    else if (cnt == 1)
        ev = 1;
    else {
        ecx = (uint32_t)first;
        if (cnt < first)
            ev = 0;
        else if (cnt == first)
            ev = 1;
        else if (rep == 0)
            ev = 0;
        else {
            const int32_t d = (int32_t)((uint32_t)cnt - (uint32_t)first);
            edx = (uint32_t)(d % rep);
            ev = edx == 0;
        }
    }
    MEM32(rec + 0x128) = (uint32_t)ev;
    MEM32(rec + 0x134) = 0;
    g_eax = 0, g_ecx = ecx, g_edx = edx;        /* ebx, ebp, esi, edi popped back */
    hle_flags_test(0);                          /* xor eax, eax */
    g_esp = sp + 0xc;
    return 1;
}
