/* exe/weather.c — the falling particles' step update (exe 0x453d20): two drifting sets that
 * draw the RNG (snow and rain by their shapes 🔶). Part of exe_hle.c, included there: one
 * translation unit per module, never compiled alone. Spec: docs/game/hle/exe/weather.md.
 * The two sets' loops are the kernels of src/game/weather.c. */
#include "../../game/weather.c"

static inline void wx_push(uint32_t v)
{
    g_esp -= 4;
    MEM32(g_esp) = v;
}

/* rep movsd of 13 dwords, forward: esi and edi past them, ecx 0 */
static inline void wx_movsd13(void)
{
    memmove((void *)ADDR(g_edi), (const void *)ADDR(g_esi), 13 * 4);
    g_esi += 13 * 4, g_edi += 13 * 4, g_ecx = 0;
}

/* 0x46b6f0's results left in xmm0-2 (lane 0, the others zero): the item's position after the move */
static inline void wx_lanes(const float moved[3])
{
    for (int i = 0; i < 3; i++) {
        memcpy(&g_xmm[i].u32[0], &moved[i], 4);
        g_xmm[i].u32[1] = g_xmm[i].u32[2] = g_xmm[i].u32[3] = 0;
    }
}

#ifndef SR2_GAME_HLE_CHECK
/* The update on core 2 (owner, 2026-11-30; option `wx_c2`, 1 by default, fast builds only, never in
 * check builds; rules.md « Game HLE off core 0 »). The two sets' kernels (sections 2 and 3) run on the
 * auxiliary worker, the drifting set with the weather's own generator (wx_rng) instead of the game's:
 * the game's RNG (0x4cdc20) is no longer drawn by the snow, so the logic's later draws differ from the
 * target's (the owner accepts it in fast builds; `wx_c2=0` gives the target's draws back). Core 0 keeps
 * section 1 (lifted calls), the device's +0x90 / +0x98 and the registers; it waits for the job (wx_join)
 * where the items are read next: the next update (here), the draw exe 0x454310 and the object's
 * destructor exe 0x453c20 (exe/weather.c's two [[outside]] notices). What the target leaves of the
 * last item (its registers, xmm0-2, the stack below esp, [0x5085dc]) is not made: nothing reads it
 * (the callers' code after the call, read on the patched exe 2026-11-30: 0x470ff0's task loop takes
 * the next task's this and calls it). */
typedef struct {                                /* exe 0x4547b0's items but the last (exe/grid.c) */
    uint32_t items, slots, n, changed, w3c, ow;
    float origin[3];
} wx_place;
static struct {
    weather_consts k;
    uint32_t drift, nd, fall, nf, w;
    wx_place pl[2];
    uint32_t npl;
    float c;                                    /* the float at 0x49acd0 (grid_snap_point's) */
    int open;                                   /* 1 in hle_453d20's section 1 with wx_c2: 0x4547b0 may defer */
    int busy;                                   /* 1 from the post to the job's end (release) */
} wx;
static uint32_t wx_rng = 0x2F6B1D3u;            /* the weather's own generator's state: core 2's alone */
static unsigned long wx_jobs, wx_waits, wx_inline, wx_placed;

static int wx_on(void)
{
    static int v = -1;
    if (v < 0) {
        v = hal_option("wx_c2", 1) != 0;
        if (v)
            fprintf(stderr, "[hle] exe 0x453d20: the snow and rain updated on the auxiliary worker, their own RNG (wx_c2)\n");
    }
    return v;
}

/* 0x4547b0's fold (grid.md « The fold ») for one view: each item's former point kept 0x20 further
 * (100000.0 three times and the frame's word esp+0x3c when the table entry changed), its new one
 * = the grid's point (place_any) plus the origin, the origin's fourth word */
static void wx_place_run(const wx_place *pl)
{
    uint32_t q = pl->items, b = pl->slots;
    for (uint32_t i = 0; i < pl->n; i++, q += 0x60u, b += 0x60u) {
        const uint32_t f = b + 0x20u;
        if (pl->changed) {
            MEM32(f) = MEM32(f + 4) = MEM32(f + 8) = 0x47C35000u;
            MEM32(f + 0xc) = pl->w3c;
        } else {
            MEM32(f) = MEM32(b), MEM32(f + 4) = MEM32(b + 4), MEM32(f + 8) = MEM32(b + 8);
            MEM32(f + 0xc) = MEM32(b + 0xc);
        }
        float qf[3], r[3], v[3];
        memcpy(qf, (const void *)ADDR(q), 12);
        place_any(qf, pl->origin, wx.c, r);
        for (int k = 0; k < 3; k++)
            v[k] = (float)(r[k] + pl->origin[k]);
        memcpy((void *)ADDR(b), v, 12);
        MEM32(b + 0xc) = pl->ow;
    }
}

static int wx_place_defer(uint32_t items, uint32_t slots, uint32_t n, uint32_t changed, uint32_t w3c, uint32_t origin)
{
    static int on = -1;
    if (on < 0) {
        on = hal_option("grid_c2", 1) != 0;
        if (on)
            fprintf(stderr, "[hle] exe 0x4547b0: the grid's items but the last placed in wx_c2's job (grid_c2)\n");
    }
    if (!on || !wx.open || wx.npl >= 2)
        return 0;
    wx_place *pl = &wx.pl[wx.npl++];
    pl->items = items, pl->slots = slots, pl->n = n, pl->changed = changed, pl->w3c = w3c;
    wx_placed += n;
    memcpy(pl->origin, (const void *)ADDR(origin), 12);
    pl->ow = MEM32(origin + 0xc);
    wx.c = sse_f32(MEM32(0x49ACD0u));
    return 1;
}

static void wx_run(void *unused)
{
    (void)unused;
    for (uint32_t i = 0; i < wx.npl; i++)
        wx_place_run(&wx.pl[i]);
    if (wx.nd)
        (void)weather_drift(GUEST_W(drift_particle, wx.drift), wx.nd, &wx.k, (guest_u32 *)&wx_rng, wx.drift);
    if (wx.nf)
        (void)weather_fall(GUEST_W(falling_particle, wx.fall), wx.nf, &wx.k, wx.w, wx.fall);
    __atomic_store_n(&wx.busy, 0, __ATOMIC_RELEASE);
}

/* the last update finished (core 0 waits for it: ~10-100 us of work posted a step or more before) */
static void wx_join(void)
{
    if (!__atomic_load_n(&wx.busy, __ATOMIC_ACQUIRE))
        return;
    wx_waits++;
    while (__atomic_load_n(&wx.busy, __ATOMIC_ACQUIRE))
        __asm__ __volatile__("" ::: "memory");
}

static void wx_post(void)
{
    wx_jobs++;
    if (!(wx_jobs & (wx_jobs - 1)))
        fprintf(stderr, "[hle] wx_c2: %lu updates, %lu waited for at a read, %lu run on core 0 (the worker's ring full), "
                "%lu grid items placed there\n", wx_jobs, wx_waits, wx_inline, wx_placed);
    __atomic_store_n(&wx.busy, 1, __ATOMIC_RELEASE);
    if (hal_aux_post(wx_run, NULL) != 0)
        wx_inline++, wx_run(NULL);
}

/* exe:0x454310 (the sets' draw) and exe:0x453c20 (the object's destructor), [[outside]] notices: the
 * update finished, then declined (the lifted code runs) */
static int wx_join_454310(void)
{
    wx_join();
    return 0;
}
static int wx_join_453c20(void)
{
    wx_join();
    return 0;
}
#endif

/* exe:0x453d20 (ecx this) plain ret. Spec: docs/game/hle/exe/weather.md.
 * 1. For each view (2 when [[0x50b108] + 0x38] is 5, else 1), i from 0: the view's object
 *    (no split [0x4e67e4] 0: [[this + 0x14]]; else 0x411690 of [0x4d6e08] in mode 6, of i
 *    otherwise), its +0x14's 16 bytes to this + 0x38 + 16 i, its +0x30's 13 dwords to the
 *    block this + 0x5c + 0x34 i (the block's copy at +0x68 back over it when its first dword
 *    has 0x80008000), 0x4540c0 (object, i), then the block kept at +0x68 unless bit 0x8000.
 * 2. [this + 0x20]'s max([this + 0x28], [this + 0x2c]) items of 0x20 bytes, between the 3D
 *    device [0x50b114]'s +0x90 and +0x98: velocity x (+0x10) += (2 randf - c) k1, then x *=
 *    damp; z (+0x18) = (2 randf - c) k2 + z damp; position += velocity (0x46b6f0); y (+4)
 *    under the floor (less or unordered): y += the wrap.
 * 3. [this + 0x24]'s max([this + 0x30], [this + 0x34]) items of 0x60 bytes: position +=
 *    velocity (+0x10); y under the floor: y += the wrap, +0x40 and +0x50 = (100000, 100000,
 *    100000, w) with w the dword at [esp + 0x2c], a local the routine never writes.
 * Sections 2 and 3 are the kernels weather_drift and weather_fall (src/game/weather.c); the shim
 * keeps section 1, the device's calls and the machine as the lifted code leaves it: the stack
 * words below esp of the last call of each kind, the registers of the last instructions run, the x87 window two deep after section 2
 * (st6, st7 zero) or one after section 3 only (st7), xmm0-2 of the last 0x46b6f0, the flags of
 * the final add esp, 0x20. */
static int hle_453d20(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
#ifndef SR2_GAME_HLE_CHECK
    const int c2 = wx_on();
    if (c2) {
        wx_join();
        wx.nd = wx.nf = wx.npl = 0;
        wx.open = 1;
    }
#else
    const int c2 = 0;
#endif
    const uint32_t S = E - 0x30;                /* esp in the body */
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t self = g_ecx;
    g_edx = MEM32(0x50B108u);
    MEM32(E - 0x24) = ebx0, MEM32(E - 0x28) = ebp0;
    g_eax = self;
    MEM32(E - 0x2C) = esi0;
    g_esi = MEM32(g_edx + 0x38);
    g_ecx = g_esi == 5;
    MEM32(E - 0x30) = edi0;
    g_esp = S;
    MEM32(S + 0x18) = self;
    MEM32(S + 0x10) = 0;
    g_ebp = self + 0x5C;
    g_ecx++;
    MEM32(S + 0x1C) = g_ecx;
    g_ecx = self + 0x38;
    MEM32(S + 0x14) = g_ecx;
    hle_touch(self + 0x38, 0x5C - 0x38 + 2 * 0x34 + 0x68 + 0x34);
    /* 1. the views */
    for (;;) {
        g_ecx = MEM32(0x4E67E4u);
        if (!g_ecx) {
            g_edx = MEM32(g_eax + 0x14);
            g_ebx = MEM32(g_edx);
        } else {
            g_eax = MEM32(0x50B108u);
            if (MEM32(g_eax + 0x38) == 6) {
                g_edx = MEM32(0x4D6E08u);
                wx_push(g_edx);
            } else {
                g_eax = MEM32(S + 0x10);
                wx_push(g_eax);
            }
            call_atn(g_esp, 0x00411690u, sub_00411690);
            g_ebx = g_eax;
        }
        g_edx = MEM32(g_ebx);
        g_ecx = g_ebx;
        call_va(g_esp, MEM32(g_edx + 0x14), 0x453d90u);
        g_edx = MEM32(g_eax);
        g_ecx = MEM32(S + 0x14);
        MEM32(g_ecx) = g_edx;
        g_edx = MEM32(g_eax + 4);
        MEM32(g_ecx + 4) = g_edx;
        g_edx = MEM32(g_eax + 8);
        MEM32(g_ecx + 8) = g_edx;
        g_eax = MEM32(g_eax + 0xC);
        MEM32(g_ecx + 0xC) = g_eax;
        g_edx = MEM32(g_ebx);
        g_ecx = g_ebx;
        call_va(g_esp, MEM32(g_edx + 0x30), 0x453db1u);
        g_esi = g_eax;
        g_edi = g_ebp;
        wx_movsd13();
        if (MEM32(g_ebp) & 0x80008000u) {
            g_esi = g_ebp + 0x68;
            g_edi = g_ebp;
            wx_movsd13();
        }
        g_eax = MEM32(S + 0x10);
        g_ecx = MEM32(S + 0x18);
        wx_push(g_eax);
        wx_push(g_ebx);
        call_atn(g_esp, 0x004540C0u, sub_004540C0);
        g_eax = MEM32(g_ebp);
        if (!(g_eax & 0x8000u)) {
            g_edi = g_ebp + 0x68;
            g_esi = g_ebp;
            wx_movsd13();
        }
        g_esi = MEM32(S + 0x10) + 1;
        g_edx = MEM32(S + 0x14) + 0x10;
        g_eax = MEM32(S + 0x1C) - 1;
        g_ebp += 0x34;
        MEM32(S + 0x10) = g_esi;
        MEM32(S + 0x14) = g_edx;
        MEM32(S + 0x1C) = g_eax;
        if (!g_eax)
            break;
        g_eax = MEM32(S + 0x18);
    }
#ifndef SR2_GAME_HLE_CHECK
    wx.open = 0;
#endif
    int depth = 0;                              /* the x87 window's deepest point, from 0 */
    const weather_consts k = {hle_f32(0x495314u), hle_f32(0x49580Cu), hle_f32(0x49D2B0u),
                              hle_f32(0x495810u), hle_f32(0x49D2ACu), hle_f32(0x4956F8u)};
    /* 2. the first set, the device locked around it (the kernel weather_drift) */
    g_ebx = MEM32(S + 0x18);
    g_eax = MEM32(g_ebx + 0x20);
    if (g_eax) {
        g_eax = MEM32(g_ebx + 0x28);
        g_ebp = MEM32(g_ebx + 0x2C);
        if (!((int32_t)g_eax < (int32_t)g_ebp))
            g_ebp = g_eax;
        if (g_ebp) {
            g_eax = MEM32(0x50B114u);
            g_ecx = MEM32(g_eax);
            wx_push(g_eax);
            call_va(g_esp, MEM32(g_ecx + 0x90), 0x453e48u);
            const uint32_t items = MEM32(g_ebx + 0x20), n = g_ebp;
#ifndef SR2_GAME_HLE_CHECK
            if (c2) {                           /* the kernel on core 2 (wx_post below) */
                wx.drift = items, wx.nd = n;
                const uint32_t last = items + (n - 1) * 0x20u;
                float at[3];
                for (int i = 0; i < 3; i++)
                    at[i] = hle_f32(last + 4u * (uint32_t)i);
                MEM32(S - 4) = last + 0x10u, MEM32(S - 8) = last, MEM32(S - 0xC) = last;
                MEM32(S - 0x10) = RECOMP_RETADDR;
                wx_lanes(at);
                g_ecx = last, g_edx = last + 0x10u;
                g_edi = items + n * 0x20u, g_esi = g_edi + 0x10u, g_ebp = 0;
                g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1;
                hle_x87_clear_from(6);
                depth = 2;
                g_eax = MEM32(0x50B114u);
                g_edx = MEM32(g_eax);
                wx_push(g_eax);
                call_va(g_esp, MEM32(g_edx + 0x98), 0x453eceu);
                goto set3;
            }
#endif
            hle_touch(0x4CDC20u, 4), hle_touch(0x5085DCu, 4);
            hle_touch(items, n * 0x20u);
            const weather_last L = weather_drift(GUEST_W(drift_particle, items), n, &k,
                                                 GUEST_W(guest_u32, 0x4CDC20u), items);   /* the kernel */
            /* the last item's machine: 0x46b6f0's arguments and return slot (over 0x46b610's), its
             * lanes, the float of its second draw; the registers and flags at the device's call */
            MEM32(0x5085DCu) = L.random_bits;
            MEM32(S - 4) = L.item + 0x10u, MEM32(S - 8) = L.item, MEM32(S - 0xC) = L.item;
            MEM32(S - 0x10) = RECOMP_RETADDR;
            wx_lanes(L.moved);
            g_ecx = L.item, g_edx = L.item + 0x10u;
            g_edi = items + n * 0x20u, g_esi = g_edi + 0x10u, g_ebp = 0;
            g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1;
            hle_x87_clear_from(6);              /* 0x46b610's two pushes */
            depth = 2;
            g_eax = MEM32(0x50B114u);
            g_edx = MEM32(g_eax);
            wx_push(g_eax);
            call_va(g_esp, MEM32(g_edx + 0x98), 0x453eceu);
        }
    }
    /* 3. the second set (the kernel weather_fall) */
#ifndef SR2_GAME_HLE_CHECK
set3:
#endif
    g_esi = MEM32(g_ebx + 0x24);
    if (g_esi) {
        g_eax = MEM32(g_ebx + 0x30);
        g_ebx = MEM32(g_ebx + 0x34);
        if (!((int32_t)g_eax < (int32_t)g_ebx))
            g_ebx = g_eax;
        if (g_ebx) {
            g_edi = MEM32(S + 0x2C);
            const uint32_t items = g_esi, n = g_ebx;
#ifndef SR2_GAME_HLE_CHECK
            if (c2) {                           /* the kernel on core 2; the registers as for an item not raised */
                wx.fall = items, wx.nf = n, wx.w = g_edi;
                const uint32_t last = items + (n - 1) * 0x60u;
                float at[3];
                for (int i = 0; i < 3; i++)
                    at[i] = hle_f32(last + 4u * (uint32_t)i);
                MEM32(S - 4) = last + 0x10u, MEM32(S - 8) = last, MEM32(S - 0xC) = last;
                MEM32(S - 0x10) = RECOMP_RETADDR;
                wx_lanes(at);
                g_eax = last & 0xFFFF0000u, g_ecx = last, g_edx = last + 0x10u;
                if (!depth)
                    depth = 1;
                goto done;
            }
#endif
            hle_touch(items, n * 0x60u);
            const weather_last L = weather_fall(GUEST_W(falling_particle, items), n, &k, g_edi, items);
            MEM32(S - 4) = L.item + 0x10u, MEM32(S - 8) = L.item, MEM32(S - 0xC) = L.item;
            MEM32(S - 0x10) = RECOMP_RETADDR;
            wx_lanes(L.moved);
            if (L.any_raised)
                MEM32(S + 0x20) = MEM32(S + 0x24) = MEM32(S + 0x28) = 0x47C35000u;
            g_eax = (L.item & 0xFFFF0000u) | (L.compare == 2 ? 0x4500u : L.compare < 0 ? 0x0100u : L.compare == 0 ? 0x4000u : 0u);
            if (L.compare < 0 || L.compare == 2)
                g_eax = g_ecx = g_edx = 0x47C35000u;
            else
                g_ecx = L.item, g_edx = L.item + 0x10u;
            if (!depth)
                depth = 1;
        }
    }
#ifndef SR2_GAME_HLE_CHECK
done:
    if (c2 && (wx.nd || wx.nf || wx.npl)) {
        wx.k = k;
        wx_post();
    }
#endif
    if (depth)
        hle_x87_clear_from(8 - depth);
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;
    g_flag_k = FK_ADD, g_flag_a = E - 0x20, g_flag_b = 0x20, g_flag_cf = (uint32_t)(E < E - 0x20);
    g_esp = E + 4;                              /* add esp, 0x20; ret */
    return 1;
}
