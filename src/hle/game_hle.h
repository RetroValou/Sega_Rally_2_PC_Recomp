/* game_hle.h — the game's hot routines run natively (HLE), forced into the
 * lift of the exe and of each DLL (-include) by the fast-inaccuracy builds
 * only (rules.md « Game HLE »: at most 80 routines, each checked against its
 * lifted code, kept only with a measured gain; the list and the proofs:
 * src/hle/README.md). The build names the module: -DSR2_HLE_MODULE_<stem>.
 *
 * Each lifted function starts with RECOMP_ENTER(va); for a routine of its
 * module's list this hook hands the machine state to the module's
 * dispatcher, which either runs the routine natively, leaving registers,
 * flags, memory, the x87 window and the xmm registers as the lifted code
 * leaves them, and the function returns at once; or declines (returns 0),
 * and the lifted code runs. `va` is a constant in every lifted function, so
 * the test folds away in all the others. A DLL's addresses are its own
 * (0x10000000 and up, as its lift writes them): the module flag keeps them
 * apart. */
#ifndef SR2_GAME_HLE_H
#define SR2_GAME_HLE_H
#ifdef SR2_GAME_HLE
#include <stdint.h>

#ifdef RECOMP_ENTER_EXTRA
#ifndef SR2HP_ENTER
#error "RECOMP_ENTER_EXTRA set by something other than the hot probe (hotprobe.h)"
#endif
#undef RECOMP_ENTER_EXTRA               /* the probe first, then the routine (below) */
#define SR2_HLE_AFTER_PROBE 1
#endif

/* sr2-patcher's bgrow in the exe: the native .bg picture (gfx_native.h, not
 * a Game HLE routine and not in check builds: gfx_native.h) */
#ifndef SR2_GAME_HLE_CHECK
#define SR2_HLE_BG_EXE(va) ((va) == 0x0063B030u)
#else
#define SR2_HLE_BG_EXE(va) 0
#endif

#if defined(SR2_HLE_MODULE_exe)
int sr2_hle_exe(uint32_t va);                  /* src/hle/exe_hle.c */
#define SR2_HLE_HAS(va)                                                              \
    ((va) == 0x00452570u || (va) == 0x00452AF0u || (va) == 0x00454360u || (va) == 0x00454500u || (va) == 0x004547B0u || (va) == 0x0045D4A0u || (va) == 0x00478390u || (va) == 0x00477700u || (va) == 0x004785A0u || (va) == 0x004797B0u || \
     (va) == 0x00479850u || (va) == 0x004798F0u || (va) == 0x00479990u || (va) == 0x00488A77u || (va) == 0x0046CFC0u || \
     (va) == 0x0045E2F0u || (va) == 0x00491670u || (va) == 0x004810B0u || \
     (va) == 0x00454CF0u || SR2_HLE_BG_EXE(va))
#define SR2_HLE_RUN(va) sr2_hle_exe(va)
#elif defined(SR2_HLE_MODULE_MGameGL)
int sr2_hle_MGameGL(uint32_t va);              /* src/hle/MGameGL_hle.c, linked into the module */
#define SR2_HLE_HAS(va)                                                                          \
    ((va) == 0x1000C5F0u || (va) == 0x1000C850u || (va) == 0x10003BF0u || (va) == 0x10003E30u || \
     (va) == 0x1000C2D0u || (va) == 0x1000C870u || (va) == 0x1000CCE0u || (va) == 0x1000D440u || \
     (va) == 0x1000DB40u || (va) == 0x1000C700u || (va) == 0x10003A80u)
#define SR2_HLE_RUN(va) sr2_hle_MGameGL(va)
#elif defined(SR2_HLE_MODULE_MGameD3D)
int sr2_hle_MGameD3D(uint32_t va);             /* src/hle/MGameD3D_hle.c, linked into the module */
#define SR2_HLE_HAS(va) ((va) == 0x10005170u)
#define SR2_HLE_RUN(va) sr2_hle_MGameD3D(va)
#elif defined(SR2_HLE_MODULE_MGInput)
int sr2_hle_MGInput(uint32_t va);              /* src/hle/MGInput_hle.c, linked into the module */
#define SR2_HLE_HAS(va) ((va) == 0x10008630u)
#define SR2_HLE_RUN(va) sr2_hle_MGInput(va)
#elif defined(SR2_HLE_MODULE_Title)
int sr2_hle_Title(uint32_t va);                /* src/hle/Title_hle.c, linked into the module */
#define SR2_HLE_HAS(va) ((va) == 0x10131000u)
#define SR2_HLE_RUN(va) sr2_hle_Title(va)
#else
#define SR2_HLE_HAS(va) 0
#define SR2_HLE_RUN(va) 0
#endif

#ifdef SR2_HLE_AFTER_PROBE
#define RECOMP_ENTER_EXTRA(va) SR2HP_ENTER(va); SR2_HLE_ENTER(va)
#else
#define RECOMP_ENTER_EXTRA(va) SR2_HLE_ENTER(va)
#endif
#define SR2_HLE_ENTER(va)                              \
    if (SR2_HLE_HAS(va)) {                             \
        RECOMP_FLAGS_OUT();                            \
        RECOMP_REGS_OUT();                             \
        if (SR2_HLE_RUN(va))                           \
            return;                                    \
        RECOMP_REGS_IN();                              \
        RECOMP_FLAGS_IN();                             \
    }

#endif
#endif
