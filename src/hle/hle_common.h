/* hle_common.h — what every module's HLE file shares (game_hle.h, README.md):
 * the machine helpers (hle_helpers.h) and the dispatcher with its check
 * (hle_dispatch.h). Included once, by the module's HLE file (static functions). */
#ifndef SR2_HLE_COMMON_H
#define SR2_HLE_COMMON_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_types.h"
/* GCC 16 for AArch64 (the Nintendo Switch's devkitA64) crashes (internal compiler error in
 * aarch64_function_arg_alignment, at -O0 too) when a call's argument is arithmetic on a value of
 * pcrecomp's aligned(1) types: f(MEM32(a) + 1) does, f(MEM32(a)) does not, and a cast does not help.
 * Here the same accesses go through a packed member of plain type: the same unaligned, aliasing
 * load or store (the same machine code, checked on a small case), an lvalue still, and arithmetic on
 * it is plain uint32_t. Our HLE code only; the lifts keep pcrecomp's macros. */
#if defined(RECOMP_MEM_PLAIN) && defined(__aarch64__) && defined(__GNUC__) && !defined(__clang__)
#define HLE_MEM_PACKED(T, addr) (((struct __attribute__((packed, may_alias)) { T v; } *)ADDR(addr))->v)
#undef MEM8
#undef MEM16
#undef MEM32
#undef MEM64
#undef MEMF
#undef MEMD
#define MEM8(addr)  HLE_MEM_PACKED(uint8_t, addr)
#define MEM16(addr) HLE_MEM_PACKED(uint16_t, addr)
#define MEM32(addr) HLE_MEM_PACKED(uint32_t, addr)
#define MEM64(addr) HLE_MEM_PACKED(uint64_t, addr)
#define MEMF(addr)  HLE_MEM_PACKED(float, addr)
#define MEMD(addr)  HLE_MEM_PACKED(double, addr)
#endif
#include "recomp_funcs.h"
#include "game_hle.h"
#include "hle_helpers.h"
#include "hle_dispatch.h"

/* a limit's counter (owner, 2026-11-14: each limit reached is counted): 1 at its first count and
 * at each power of two, when the log line is written */
static inline int pow2_hit(unsigned long *n)
{
    const unsigned long c = ++*n;
    return !(c & (c - 1));
}
#endif
