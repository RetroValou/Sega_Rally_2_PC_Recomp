/* exe/depthsort.c — the deferred list's depth sort (0x46c510). Spec:
 * docs/game/hle/exe/depthsort.md.
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* fnstsw ax after `fcomp`, as the lift writes it (FPU_CMP's result) */
static inline uint32_t ds_sw(uint32_t eax, int c)
{
    return (eax & 0xFFFF0000u) | ((c >= 0x10000) ? (uint32_t)(c & 0x4700) : c == 2 ? 0x4500u : c < 0 ? 0x0100u
                                                                            : c == 0 ? 0x4000u : 0x0000u);
}

#define DS_ITEM 0x54u
#define DS_KEY(a, i) ((double)*(float *)ADDR((a) + (uint32_t)(i) * DS_ITEM + 0x4Cu))

/* one call of 0x46c510 entered with esp = S (its return slot), ecx = self; the
 * registers it leaves (eax, ecx, edx; ebx, ebp, esi, edi as at entry) in the
 * globals, esp past `ret 0xc`, the flags of `add esp, 0x60`. `last` gets the
 * last value an x87 load put on the stack (the window is moved once at the end). */
static void ds_sort(uint32_t S, uint32_t self, double *last)
{
    const uint32_t F = S - 0x70u;               /* esp after `sub esp, 0x60` and the four pushes */
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    MEM32(F + 0xC) = ebx0, MEM32(F + 8) = ebp0, MEM32(F + 4) = esi0, MEM32(F) = edi0;
    MEM32(F + 0x18) = self;
    uint32_t eax = g_eax, ecx = self, edx = g_edx, esi = esi0, edi = edi0;
    int32_t ebx, ebp;
    for (;;) {                                  /* 0x46c51b: the partition of [lo, hi] */
        ebx = (int32_t)MEM32(F + 0x78), ebp = (int32_t)MEM32(F + 0x7C);
        int32_t m = ebx + ebp;
        m = (int32_t)((uint32_t)m - (m < 0 ? 0xFFFFFFFFu : 0u)) >> 1;
        edx = MEM32(F + 0x74);
        ecx = (uint32_t)m * 7u;
        eax = ecx * 3u;
        const double piv_ld = (double)*(float *)ADDR(edx + eax * 4u + 0x4Cu);
        *last = piv_ld;
        *(float *)ADDR(F + 0x10) = (float)piv_ld;   /* fld; fstp: the pivot */
        for (;;) {                              /* 0x46c543 */
            eax = (uint32_t)ebx * 7u;
            ecx = eax * 3u;
            {
                const double piv = (double)*(float *)ADDR(F + 0x10);
                double k = DS_KEY(edx, ebx);
                *last = k;
                ecx = edx + ecx * 4u + 0x4Cu;
                int c = FPU_CMP(k, piv);
                eax = ds_sw(eax, c);
                while (!((eax >> 8) & 0x41u)) { /* above the pivot: on */
                    k = (double)*(float *)ADDR(ecx + DS_ITEM);
                    *last = k;
                    ecx += DS_ITEM;
                    c = FPU_CMP(k, piv);
                    ebx++;
                    eax = ds_sw(eax, c);
                }
                k = piv;                        /* 0x46c574: fld the pivot; fcomp the key at ebp */
                *last = k;
                eax = (uint32_t)ebp * 7u;
                eax = eax * 3u;
                c = FPU_CMP(k, (double)*(float *)ADDR(edx + eax * 4u + 0x4Cu));
                ecx = edx + eax * 4u + 0x4Cu;
                eax = ds_sw(eax, c);
                while (!((eax >> 8) & 0x41u)) {
                    *last = piv;
                    ecx -= DS_ITEM;
                    c = FPU_CMP(piv, (double)*(float *)ADDR(ecx));
                    ebp--;
                    eax = ds_sw(eax, c);
                }
            }
            if (ebx > ebp)                      /* 0x46c5a4: jg */
                break;
            /* 0x46c5ac: the two items swapped through the frame */
            const uint32_t a = edx + (uint32_t)ebx * DS_ITEM;
            const double ki = (double)*(float *)ADDR(a + 0x4C);
            *last = ki;
            memmove((void *)ADDR(F + 0x1C), (const void *)ADDR(a), 64);   /* rep movsd */
            *(float *)ADDR(F + 0x68) = (float)ki;                          /* fst */
            MEM32(F + 0x5C) = MEM32(a + 0x40), MEM32(F + 0x60) = MEM32(a + 0x44), MEM32(F + 0x64) = MEM32(a + 0x48);
            const uint32_t b = edx + (uint32_t)ebp * DS_ITEM;
            for (uint32_t k = 0; k < 16; k++)
                MEM32(a + 4 * k) = MEM32(b + 4 * k);
            MEM32(F + 0x14) = 0;                /* the loop's counter, 16 down to 0 */
            MEM32(a + 0x40) = MEM32(b + 0x40), MEM32(a + 0x44) = MEM32(b + 0x44), MEM32(a + 0x48) = MEM32(b + 0x48);
            MEM32(a + 0x4C) = MEM32(b + 0x4C);
            eax = MEM32(F + 0x5C);
            memmove((void *)ADDR(b), (const void *)ADDR(F + 0x1C), 64);   /* rep movsd */
            ecx = MEM32(F + 0x60);
            MEM32(b + 0x40) = eax;
            eax = MEM32(F + 0x64);
            MEM32(b + 0x44) = ecx;
            ebx++;
            MEM32(b + 0x48) = eax;
            ebp--;
            *(float *)ADDR(b + 0x4C) = (float)ki;                          /* fstp */
            esi = F + 0x5C, edi = b + 0x40;     /* where the second rep movsd left them */
            edx = MEM32(F + 0x74);
            if (ebx > ebp)                      /* jle 0x46c543 not taken */
                break;
        }
        eax = MEM32(F + 0x7C);                  /* 0x46c65f */
        if (ebx < (int32_t)eax) {               /* the right part: a call */
            ecx = MEM32(F + 0x18);
            MEM32(F - 4) = eax, MEM32(F - 8) = (uint32_t)ebx, MEM32(F - 0xC) = edx;
            MEM32(F - 0x10) = RECOMP_RETADDR;
            g_eax = eax, g_ecx = ecx, g_edx = edx;
            g_ebx = (uint32_t)ebx, g_ebp = (uint32_t)ebp, g_esi = esi, g_edi = edi;   /* the callee pushes them */
            ds_sort(F - 0x10, ecx, last);
            eax = g_eax, ecx = g_ecx, edx = g_edx;
        }
        if ((int32_t)MEM32(F + 0x78) >= ebp)    /* 0x46c673: the left part, as a loop */
            break;
        MEM32(F + 0x7C) = (uint32_t)ebp;
    }
    g_eax = eax, g_ecx = ecx, g_edx = edx;
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    g_esp = S + 0x10;                           /* ret 0xc */
    g_flag_k = FK_ADD, g_flag_a = F + 0x10, g_flag_b = 0x60, g_flag_cf = (uint32_t)(F + 0x10 + 0x60 < F + 0x10);
}

/* exe:0x46c510 (array, lo, hi), thiscall ret 0xc: [lo, hi] of the array's 0x54-byte items
 * sorted by the float at +0x4c, largest first (a quicksort, the middle item the pivot) */
static int hle_46c510(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const int32_t lo = (int32_t)MEM32(sp + 8), hi = (int32_t)MEM32(sp + 0xC);
    if (hi >= lo)
        hle_touch(MEM32(sp + 4) + (uint32_t)lo * DS_ITEM, (uint32_t)(hi - lo + 1) * DS_ITEM);
    double last = 0;
    ds_sort(sp, g_ecx, &last);
    fp_push_impl(g_st, &g_fp_top, last);        /* every load popped: the window as the last pop left it */
    (void)fp_pop_impl(g_st, &g_fp_top);
    return 1;
}
