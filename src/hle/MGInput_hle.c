/* MGInput_hle.c — MGInput's input-action update run natively (game_hle.h;
 * rules.md « Game HLE »; README.md). Linked into the module's own object.
 * Written from what the routine computes, observed in our analysis; no
 * instruction of the game is copied here, only addresses and offsets.
 *
 * The point of having it here (owner, 2026-11-05: « the pad can be made
 * better than the game's »): with every option at its default it is the
 * game's own arithmetic, checked against the lifted code; the `pad_*`
 * options (hal_option; off by default, rules.md « Enhancements ») reshape the
 * analog value, which changes the game's input and so its state: never in a
 * parity run. */
#include <math.h>
#include "hle_common.h"
#include "hal.h"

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
static int hle_8630(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR || MEM32(sp + 8))
        return 0;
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

static const hle_entry hle_table[] = {
    {0x10008630u, hle_8630, sub_10008630},
};

HLE_DISPATCH(sr2_hle_MGInput, "MGInput")
