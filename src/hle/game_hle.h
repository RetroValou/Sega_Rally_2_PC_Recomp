/* game_hle.h — the game's hot routines run natively (HLE), forced into the
 * exe's lift (-include) by the fast-inaccuracy builds only (rules.md « Game
 * HLE »: at most 20 routines, each checked against its lifted code, kept only
 * with a measured gain; the list and the proofs: src/hle/README.md).
 *
 * Each lifted function starts with RECOMP_ENTER(va); for a routine of the
 * list this hook hands the machine state to sr2_hle_exe(), which either runs
 * the routine natively, leaving registers, flags, memory and the x87 stack as
 * the lifted code leaves them, and the function returns at once; or declines
 * (returns 0), and the lifted code runs. `va` is a constant in every lifted
 * function, so the test folds away in all the others. */
#ifndef SR2_GAME_HLE_H
#define SR2_GAME_HLE_H
#ifdef SR2_GAME_HLE
#include <stdint.h>

#ifdef RECOMP_ENTER_EXTRA
#error "the game HLE and the hot probe (hotprobe.h) are not built together"
#endif

int sr2_hle_exe(uint32_t va);

/* the exe's routines run natively (src/hle/exe_hle.c) */
#define SR2_HLE_EXE_HAS(va) ((va) == 0x00478390u)

#define RECOMP_ENTER_EXTRA(va)                         \
    if (SR2_HLE_EXE_HAS(va)) {                         \
        RECOMP_FLAGS_OUT();                            \
        RECOMP_REGS_OUT();                             \
        if (sr2_hle_exe(va))                           \
            return;                                    \
        RECOMP_REGS_IN();                              \
        RECOMP_FLAGS_IN();                             \
    }

#endif
#endif
