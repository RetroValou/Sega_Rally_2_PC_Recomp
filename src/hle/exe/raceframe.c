/* exe/raceframe.c — the race frame's drawing and its relays down to the scene (exe 0x418b00,
 * 0x41b290, 0x45f1a0, 0x47c280). Part of exe_hle.c, included there after visibility.c
 * (method_at): one translation unit per module, never compiled alone. Spec:
 * docs/game/hle/exe/raceframe.md.
 *
 * Written for reading (owner, 2026-11-13): these routines own almost no time of their own;
 * as C they show the order in which a race frame is drawn. Each keeps the contract of
 * rules.md « Game HLE »: the stack as the lifted code moves it (rf_push/rf_pop follow esp as
 * each callee leaves it, so no callee's way of cleaning its arguments is assumed), the
 * registers at each call as the lifted code sets them, the x87 window by the runtime's own
 * push and pop. */

static inline void rf_push(uint32_t v)
{
    g_esp -= 4;
    MEM32(g_esp) = v;
}

static inline uint32_t rf_pop(void)
{
    const uint32_t v = MEM32(g_esp);
    g_esp += 4;
    return v;
}

/* call dword ptr [method]: its return slot just below esp */
static inline void rf_method(uint32_t va)
{
    method_at(g_esp, va);
}

/* call rel32 */
static inline void rf_call(recomp_func_t fn)
{
    call_at(g_esp, fn);
}

/* a 16-byte argument passed by value: sub esp, 0x10, then [eax]..[eax + 0xc] copied down
 * with edx as the lifted code moves them (ecx the copy, eax the last word) */
static inline void rf_push16_from(uint32_t src)
{
    g_edx = MEM32(src);
    flags_cmp(g_esp, 0x10);
    g_esp -= 0x10;
    g_ecx = g_esp;
    MEM32(g_ecx) = g_edx;
    g_edx = MEM32(src + 4);
    MEM32(g_ecx + 4) = g_edx;
    g_edx = MEM32(src + 8);
    g_eax = MEM32(src + 0xC);
    MEM32(g_ecx + 8) = g_edx;
    MEM32(g_ecx + 0xC) = g_eax;
}

static inline void flags_narrow_test8(uint32_t byte, uint32_t mask)   /* test r8, imm8 */
{
    g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = (byte & 0xFFu) << 24, g_flag_b = (mask & 0xFFu) << 24, g_flag_cf = 0;
}

static inline void flags_inc(uint32_t old)       /* inc: the old value, the carry kept */
{
    g_flag_k = FK_INC, g_flag_a = old, g_flag_b = 1;
}

static inline void flags_dec(uint32_t old)       /* dec: the old value, the carry kept */
{
    g_flag_k = FK_DEC, g_flag_a = old, g_flag_b = 1;
}

/* exe:0x41b290 (ecx a task), plain ret: a task's draw callback. When the task's +0x14 is
 * set, it is called (cdecl) with the task's +0x1c as its one argument, ecx that argument;
 * the argument's slot popped back into ecx after. */
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
void stc_mark(uint32_t tag);                    /* exe/particles.c: strip_probe */
void stc_kick(void);                            /* exe/particles.c: strip_c2's job */
#define RF_MARK(t) stc_mark(t)
#else
#define RF_MARK(t) ((void)0)
#endif

static int hle_41b290(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(g_ecx + 0x14);
    hle_flags_test(g_eax);
    if (g_eax) {
        g_ecx = MEM32(g_ecx + 0x1C);
        rf_push(g_ecx);
        RECOMP_CALL_SITE(0x0041B29Bu);
        RF_MARK(g_eax);
        rf_call(icall_fn4(g_eax));
        g_ecx = rf_pop();
    }
    g_esp += 4;                                 /* ret */
    return 1;
}

/* exe:0x45f1a0 (stack as the caller left it): a relay. ecx = the object at [0x505404], eax its
 * vtable, and a jump to its slot +8 (the callee returns to 0x45f1a0's caller). */
static int hle_45f1a0(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    g_ecx = MEM32(0x505404u);
    g_eax = MEM32(g_ecx);
    const recomp_func_t fn = icall_fn4(MEM32(g_eax + 8));
    if (!fn) {
        fprintf(stderr, "[hle] exe: 0x45f1a0's target 0x%08x not found\n", MEM32(g_eax + 8));
        abort();                                /* the lifted jump would fail as well */
    }
    const uint32_t caller = g_cur_func;
    fn();                                       /* jmp: the return slot already at esp */
    g_cur_func = caller;
    return 1;
}

/* exe:0x47c280 (ecx the scene's owner), plain ret: the scene drawn between the device
 * [0x50b114]'s +0x90 (begin) and +0x98 (end). Nothing when [[this+0x2c]] is 0 (no view).
 * Else the device's +0x50 (0); the view [[this+0x2c]]: its +0x14 gives a value handed to its
 * +0x10, whose result goes with [[this+0x30]] to this's +0x40 (the scene drawn: 0x47bed0
 * for the race's scene, its vtable's slot); then this's +0x3c. The view's first word is
 * kept in the pushed ecx's slot. */
static int hle_47c280(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    rf_push(g_ecx);
    rf_push(g_esi);
    g_esi = g_ecx;
    g_eax = MEM32(g_esi + 0x2C);
    flags_cmp(MEM32(g_eax), 0);
    if (!MEM32(g_eax)) {                        /* 0x47c2ea: pop esi; pop ecx; ret */
        g_esi = rf_pop();
        g_ecx = rf_pop();
        g_esp += 4;
        return 1;
    }
    g_eax = MEM32(0x50B114u);
    g_ecx = MEM32(g_eax);
    rf_push(g_ebx);
    rf_push(g_edi);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x90));               /* the device: begin */
    g_eax = MEM32(0x50B114u);
    g_edx = MEM32(g_eax);
    rf_push(0);
    rf_push(g_eax);
    rf_method(MEM32(g_edx + 0x50));
    g_eax = MEM32(g_esi + 0x2C);
    g_ecx = MEM32(g_eax);
    g_ebx = MEM32(g_esi);                       /* this's vtable */
    g_edx = g_eax;
    g_edi = MEM32(g_edx);                       /* the view */
    g_eax = MEM32(g_edi);
    MEM32(g_esp + 0xC) = g_ecx;                 /* over the pushed ecx */
    g_ecx = g_edi;
    rf_method(MEM32(g_eax + 0x14));
    g_edx = MEM32(g_edi);
    rf_push(g_eax);
    g_ecx = g_edi;
    rf_method(MEM32(g_edx + 0x10));
    rf_push(g_eax);
    g_eax = MEM32(g_esi + 0x30);
    g_ecx = MEM32(g_eax);
    rf_push(g_ecx);
    g_ecx = g_esi;
    rf_method(MEM32(g_ebx + 0x40));               /* the scene drawn */
    g_edx = MEM32(g_esi);
    g_ecx = g_esi;
    rf_method(MEM32(g_edx + 0x3C));
    g_eax = MEM32(0x50B114u);
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x98));               /* the device: end */
    g_edi = rf_pop();
    g_ebx = rf_pop();
    g_esi = rf_pop();
    g_ecx = rf_pop();
    g_esp += 4;                                 /* ret */
    return 1;
}

#define CARS 0x4D64BCu                          /* the cars' objects, [race + 0xfc] players then [race + 0xf8] others */
#define RACE 0x50B108u                          /* the race block */

/* exe:0x418b00 (ecx the race frame's owner; arg), thiscall ret 4: a race frame drawn.
 * Spec: docs/game/hle/exe/raceframe.md. In order: the device [0x50b114]'s +0x84; 0x418eb0
 * (arg); each player's car (index < [race + 0xfc]) marked drawn or not (+0x174 = 1 drawn,
 * 2 skipped; +0x228 the camera's own car); 0x418f30; the camera's +0x1c into this+0xe0; each
 * other car marked by its sphere against the view (0x47d340); 0x470ff0 (the tasks: the scene
 * and the course are drawn under it); unless [race + 0x44] has 0x90, every car's distance to
 * the camera, the cars sorted far to near (bubble sort on floats, x87) and drawn by their
 * +0x80, then [0x4efee8]'s +8; then 0x4580a0 (the fogless objects; the sky is exe/sky.c's), 0x452570 (the scene list, arg), each
 * car's +0x94, [0x4efee4]'s +8, the state calls of [0x50b118]'s +0x108 around 0x46c210 (a
 * float: 0.4 x [0x4b0e28]... or -0.0651), and [0x50b124]'s +0x14. */
static int hle_418b00(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    hle_touch(E + 4, 4);                        /* the argument's slot: a float stored there at the end */
    RF_MARK(0);
    g_eax = MEM32(0x50B114u);
    flags_cmp(g_esp, 0x44);
    g_esp -= 0x44;
    rf_push(g_ebx);
    rf_push(g_ebp);
    rf_push(g_esi);
    rf_push(g_edi);
    g_ebp = g_ecx;
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x84));
    g_edx = MEM32(g_esp + 0x58);                /* the argument */
    rf_push(g_edx);
    g_ecx = g_ebp;
    RECOMP_CALL_SITE(0x00418B1Eu);
    call_atn(g_esp, 0x00418EB0u, sub_00418EB0);
    RF_MARK(2);
    g_ecx = MEM32(RACE);
    g_eax = MEM32(g_ecx + 0xFC);
    g_esi = 0;
    hle_flags_test(g_eax);
    g_ebx = 2;
    /* the players' cars */
    if (g_eax) {
        do {
            g_eax = MEM32(g_esi * 4 + 0x4E6834u);
            hle_flags_test(g_eax);
            if (g_eax) {                        /* replaced by a ghost or such: skipped */
                hle_touch(g_eax + 0x174, 4);
                MEM32(g_eax + 0x174) = g_ebx;
                goto next_player;
            }
            g_eax = MEM32(g_ecx + 0x38);
            g_edi = 6;
            flags_cmp(g_eax, g_edi);
            if (g_eax != g_edi) {
                g_eax = MEM32(g_ecx + 0x44);
                flags_narrow_test8(g_eax >> 8, 8);
                if ((g_eax >> 8) & 8) {
                    g_ecx = MEM32(g_esi * 4 + CARS);
                    g_eax = MEM32(g_ecx);
                    rf_method(MEM32(g_eax + 0x14));
                    hle_flags_test(g_eax);
                    if (!g_eax)
                        goto skip_player;
                }
            }
            g_edx = MEM32(g_esi * 4 + CARS);    /* 0x418b7c */
            g_ecx = 1;
            hle_touch(g_edx + 0x174, 4);
            MEM32(g_edx + 0x174) = g_ecx;
            g_eax = MEM32(g_esi * 4 + CARS);
            hle_touch(g_eax + 0x228, 4);
            MEM32(g_eax + 0x228) = g_ecx;
            g_edx = MEM32(RACE);
            flags_cmp(MEM32(g_edx + 0x38), g_edi);
            if (MEM32(g_edx + 0x38) == g_edi) {
                g_eax = MEM32(0x4D6E08u) * 3 << 4;
                flags_cmp(MEM32(g_eax + g_edx + 0x12C), g_ecx);
                if (MEM32(g_eax + g_edx + 0x12C) == g_ecx) {
                    g_ecx = MEM32(0x4E67E4u);
                    flags_cmp(MEM32(g_ecx + 0x38), g_esi);
                    if (MEM32(g_ecx + 0x38) != g_esi)
                        goto next_player;
                    goto own_car;
                }
            }
            flags_cmp(g_esi, MEM32(g_esp + 0x58));   /* 0x418bc7 */
            if (g_esi == MEM32(g_esp + 0x58)) {
            own_car:                            /* 0x418bcd */
                g_edx = MEM32(g_esi * 4 + CARS);
                hle_touch(g_edx + 0x228, 4);
                MEM32(g_edx + 0x228) = 0;
                g_eax = MEM32(0x4E67E4u);
                g_ecx = MEM32(g_eax + 0x14);
                flags_cmp(MEM32(g_ecx + g_esi * 4), 3);
                if (MEM32(g_ecx + g_esi * 4) != 3)
                    goto next_player;
                g_edx = MEM32(g_eax + 0x20);
                g_eax = MEM32(g_edx + g_esi * 4);
                g_ecx = MEM32(g_eax + 0x84);
                hle_flags_test(g_ecx);
                if (g_ecx)
                    goto next_player;
                goto skip_player;
            }
            g_ecx = MEM32(g_ebp + 0x60);        /* 0x418bfe: the car's sphere against the view */
            g_edi = MEM32(g_esi * 4 + CARS);
            g_edx = MEM32(g_ecx);
            flags_add(g_edi, 0x24);
            g_edi += 0x24;
            rf_method(MEM32(g_edx + 0x14));
            rf_push16_from(g_eax);
            g_ecx = g_edi;
            RECOMP_CALL_SITE(0x00418C2Du);
            call_atn(g_esp, 0x0047D340u, sub_0047D340);
            hle_flags_test(g_eax);
            if (!g_eax)
                goto next_player;
        skip_player:                            /* 0x418c36 */
            g_ecx = MEM32(g_esi * 4 + CARS);
            hle_touch(g_ecx + 0x174, 4);
            MEM32(g_ecx + 0x174) = g_ebx;
        next_player:                            /* 0x418c43 */
            g_ecx = MEM32(RACE);
            g_eax = MEM32(g_ecx + 0xFC);
            flags_inc(g_esi);
            g_esi++;
            flags_cmp(g_esi, g_eax);
        } while (g_esi < g_eax);
    }
    g_ecx = g_ebp;                              /* 0x418c58 */
    RECOMP_CALL_SITE(0x00418C5Au);
    call_atn(g_esp, 0x00418F30u, sub_00418F30);
    RF_MARK(3);
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    stc_kick();                                 /* the strips' job: the nodes and the view are final from here (strip_probe) */
#endif
    g_ecx = MEM32(g_ebp + 0x60);
    g_edx = MEM32(g_ecx);
    rf_method(MEM32(g_edx + 0x1C));
    hle_touch(g_ebp + 0xE0, 4);
    MEM32(g_ebp + 0xE0) = g_eax;
    g_eax = MEM32(RACE);
    g_ecx = MEM32(g_eax + 0xF8);
    g_edi = 0;
    hle_flags_test(g_ecx);
    /* the other cars */
    if (g_ecx) {
        do {
            g_ecx = MEM32(g_eax + 0xFC);        /* 0x418c7e */
            flags_add(g_ecx, g_edi);
            g_ecx += g_edi;
            g_esi = MEM32(g_ecx * 4 + CARS);
            flags_narrow_test8(MEM8(g_eax + 0x44), g_ebx);
            int skip = (MEM8(g_eax + 0x44) & g_ebx) != 0;
            if (!skip) {
                hle_touch(g_esi + 0x174, 4);
                MEM32(g_esi + 0x174) = 1;
                g_ecx = MEM32(g_ebp + 0x60);
                g_edx = MEM32(g_ecx);
                rf_method(MEM32(g_edx + 0x14));
                rf_push16_from(g_eax);
                g_ecx = g_esi + 0x24;
                RECOMP_CALL_SITE(0x00418CC2u);
                call_atn(g_esp, 0x0047D340u, sub_0047D340);
                hle_flags_test(g_eax);
                skip = g_eax != 0;
            }
            if (skip) {                         /* 0x418ccb */
                hle_touch(g_esi + 0x174, 4);
                MEM32(g_esi + 0x174) = g_ebx;
            }
            hle_touch(g_esi + 0x228, 4);        /* 0x418cd1 */
            MEM32(g_esi + 0x228) = 1;
            g_eax = MEM32(RACE);
            g_ecx = MEM32(g_eax + 0xF8);
            flags_inc(g_edi);
            g_edi++;
            flags_cmp(g_edi, g_ecx);
        } while (g_edi < g_ecx);
    }
    g_ecx = g_ebp;                              /* 0x418ceb: the tasks, the scene under them */
    RECOMP_CALL_SITE(0x00418CEDu);
    RF_MARK(4);
    call_atn(g_esp, 0x00470FF0u, sub_00470FF0);
    RF_MARK(5);
    g_ecx = MEM32(RACE);
    flags_narrow_test8(MEM8(g_ecx + 0x44), 0x90);
    if (!(MEM8(g_ecx + 0x44) & 0x90)) {
        /* the cars by their distance to the camera, far to near */
        g_ecx = MEM32(g_ebp + 0x60);
        g_edx = MEM32(0x50B114u);
        g_eax = MEM32(g_ecx);
        g_esi = MEM32(g_edx);
        rf_method(MEM32(g_eax + 0x14));
        g_ecx = MEM32(g_eax + 8);
        g_edx = MEM32(0x50B114u);
        rf_push(g_ecx);
        rf_push(g_edx);
        rf_method(MEM32(g_esi + 0x40));           /* the camera's distance, in st0 */
        hle_put_f32(g_esp + 0x10, (float)fp_pop_impl(g_st, &g_fp_top));
        g_eax = MEM32(RACE);
        g_edi = MEM32(g_eax + 0xFC);
        flags_add(g_edi, MEM32(g_eax + 0xF8));
        g_edi += MEM32(g_eax + 0xF8);
        g_esi = 0;
        hle_flags_test(g_edi);
        if ((int32_t)g_edi > 0) {
            do {
                g_edx = MEM32(g_esi * 4 + CARS);    /* 0x418d3b */
                g_edx = MEM32(g_edx + 0x2C);
                g_eax = MEM32(0x50B114u);
                g_ecx = MEM32(g_eax);
                rf_push(g_edx);
                rf_push(g_eax);
                rf_method(MEM32(g_ecx + 0x40));
                g_st[0] = (double)hle_f32(g_esp + 0x10) - g_st[0];   /* fsubr */
                g_eax = MEM32(g_esi * 4 + CARS);
                MEM32(g_esp + g_esi * 4 + 0x34) = g_eax;
                hle_put_f32(g_esp + g_esi * 4 + 0x14, (float)fp_pop_impl(g_st, &g_fp_top));
                flags_inc(g_esi);
                g_esi++;
                flags_cmp(g_esi, g_edi);
            } while ((int32_t)g_esi < (int32_t)g_edi);
            hle_flags_test(g_edi);              /* 0x418d69 */
        }
        if (g_edi) {                            /* 0x418d6b */
            g_esi = g_edi - 1;
            do {                                /* 0x418d70: one bubble pass */
                g_edx = 0;
                g_ecx = 0;
                hle_flags_test(g_esi);
                if ((int32_t)g_esi <= 0)
                    break;
                do {
                    const uint32_t a = g_esp + g_ecx * 4 + 0x14;
                    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a));
                    const double x = g_st[0], y = (double)hle_f32(a + 4);
                    (void)fp_pop_impl(g_st, &g_fp_top);
                    g_eax = fnstsw_ax(g_eax, x, y);
                    flags_narrow_test8(g_eax >> 8, 1);
                    if ((g_eax >> 8) & 1) {     /* nearer first: swapped */
                        g_edx = MEM32(g_esp + g_ecx * 4 + 0x38);
                        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a));
                        g_eax = MEM32(g_esp + g_ecx * 4 + 0x34);
                        MEM32(g_esp + g_ecx * 4 + 0x34) = g_edx;
                        MEM32(g_esp + g_ecx * 4 + 0x38) = g_eax;
                        g_eax = MEM32(a + 4);
                        MEM32(a) = g_eax;
                        hle_put_f32(a + 4, (float)fp_pop_impl(g_st, &g_fp_top));
                        g_edx = 1;
                    }
                    flags_inc(g_ecx);
                    g_ecx++;
                    flags_cmp(g_ecx, g_esi);
                } while ((int32_t)g_ecx < (int32_t)g_esi);
                hle_flags_test(g_edx);
            } while (g_edx);
            hle_flags_test(g_edi);              /* 0x418db5 */
            if ((int32_t)g_edi > 0) {
                g_esi = g_esp + 0x34;
                do {                            /* each car drawn, far to near */
                    g_ecx = MEM32(g_esi);
                    g_edx = MEM32(g_ecx);
                    rf_method(MEM32(g_edx + 0x80));
                    flags_add(g_esi, 4);
                    g_esi += 4;
                    flags_dec(g_edi);
                    g_edi--;
                } while (g_edi);
            }
        }
        g_ecx = MEM32(0x4EFEE8u);               /* 0x418dcd */
        hle_flags_test(g_ecx);
        if (g_ecx) {
            g_eax = MEM32(g_ecx);
            rf_method(MEM32(g_eax + 8));
        }
    }
    g_ecx = MEM32(0x4D6900u);                   /* 0x418ddc: the fogless objects (not the sky) */
    RECOMP_CALL_SITE(0x00418DE2u);
    RF_MARK(6);
    call_atn(g_esp, 0x004580A0u, sub_004580A0);
    g_ecx = MEM32(g_esp + 0x58);
    rf_push(g_ecx);
    g_ecx = MEM32(0x4D6A40u);                   /* the scene list */
    RECOMP_CALL_SITE(0x00418DF2u);
    call_atn(g_esp, 0x00452570u, sub_00452570);
    g_ecx = MEM32(RACE);
    g_eax = MEM32(g_ecx + 0xFC);
    flags_add(g_eax, MEM32(g_ecx + 0xF8));
    g_eax += MEM32(g_ecx + 0xF8);
    if (g_eax) {                                /* each car's +0x94 */
        g_esi = CARS;
        g_edi = g_eax;
        do {
            g_ecx = MEM32(g_esi);
            hle_flags_test(g_ecx);
            if (g_ecx) {
                g_edx = MEM32(g_ecx);
                rf_method(MEM32(g_edx + 0x94));
            }
            flags_add(g_esi, 4);
            g_esi += 4;
            flags_dec(g_edi);
            g_edi--;
        } while (g_edi);
    }
    g_ecx = MEM32(0x4EFEE4u);                   /* 0x418e26 */
    hle_flags_test(g_ecx);
    if (g_ecx) {
        g_eax = MEM32(g_ecx);
        rf_method(MEM32(g_eax + 8));
    }
    g_eax = MEM32(0x50B118u);
    g_ecx = MEM32(g_eax);
    rf_push(0);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x108));
    g_edx = MEM32(RACE);
    flags_narrow_test8(MEM8(g_edx + 0x44), 4);
    if (MEM8(g_edx + 0x44) & 4) {
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x4B0E28u));
        g_st[0] *= (double)hle_f32(0x49AE3Cu);
        hle_put_f32(g_esp + 0x58, (float)fp_pop_impl(g_st, &g_fp_top));
    } else
        MEM32(g_esp + 0x58) = 0xBD8557A2u;
    g_eax = MEM32(g_esp + 0x58);
    g_ecx = MEM32(0x50B110u);
    rf_push(g_eax);
    RECOMP_CALL_SITE(0x00418E76u);
    call_atn(g_esp, 0x0046C210u, sub_0046C210);
    g_edx = MEM32(RACE);
    g_edx = MEM32(g_edx + 0x30);
    g_eax = MEM32(0x50B118u);
    g_ecx = MEM32(g_eax);
    rf_push(g_edx);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x108));
    g_eax = MEM32(0x50B124u);
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x14));
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_ebp = rf_pop();
    g_ebx = rf_pop();
    flags_add(g_esp, 0x44);
    g_esp += 0x44;
    g_esp += 8;                                 /* ret 4 */
    return 1;
}
#undef CARS
#undef RACE
