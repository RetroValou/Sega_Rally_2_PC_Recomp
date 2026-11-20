/* MGameGL_hle.c — MGameGL's hot routines run natively (game_hle.h; rules.md
 * « Game HLE »; the list and the proofs: README.md). Linked into the
 * module's own object (its BASE_MGameGL, module_base.h). Written from what each
 * routine computes, observed in our analysis; no instruction of the game is
 * copied here, only addresses and offsets.
 *
 * The SSE arithmetic is the lifted code's: single-precision C operations in
 * the same order and pcrecomp's own helpers (sse_maxf; hle_cvt_i32, sse_cvt_i32's
 * rounding), so the results are the same bits; the xmm registers the routine
 * leaves are written back as the lifted code leaves them. */
#include "hle_common.h"
#include "gfx_native.h"
#include "work.h"

/* the routines, by subsystem (src/hle/README.md « Files »); the order is the
 * order of their dependencies */
#include "MGameGL/gl_shim.h"
#include "MGameGL/lighting.c"
#include "MGameGL/cull.c"
#include "MGameGL/lighting_defer.c"
#include "MGameGL/mesh.c"
#include "MGameGL/faces.c"
#include "MGameGL/widescreen.c"
#include "MGameGL/device.c"
#include "MGameGL/device2.c"
#include "MGameGL/lights.c"
#include "MGameGL/writers.c"

static const hle_entry hle_table[] = {
    {0x10003A80u, hle_3a80, sub_10003A80},
    {0x10003BF0u, hle_bf0, sub_10003BF0},
    {0x10003E30u, hle_e30, sub_10003E30},
    {0x1000C2D0u, hle_c2d0, sub_1000C2D0},
    {0x1000C5F0u, hle_c5f0, sub_1000C5F0},
    {0x1000C700u, hle_c700, sub_1000C700},
    {0x1000C850u, hle_c850, sub_1000C850},
    {0x1000C870u, hle_c870, sub_1000C870},
    {0x1000CCE0u, hle_cce0, sub_1000CCE0},
    {0x1000CD30u, hle_cd30, sub_1000CD30},
    {0x1000F610u, hle_f610, sub_1000F610},
    {0x1000F410u, hle_f410, sub_1000F410},
    {0x1000CF30u, hle_cf30, sub_1000CF30},
    {0x1000D440u, hle_d440, sub_1000D440},
    {0x1000DB40u, hle_db40, sub_1000DB40},
    {0x10003FB0u, hle_3fb0, sub_10003FB0},
    {0x1000F1D0u, hle_f1d0, sub_1000F1D0},
    {0x1000F250u, hle_f250, sub_1000F250},
    {0x1000F160u, hle_f160, sub_1000F160},
    {0x1000F190u, hle_f190, sub_1000F190},
    {0x1000FA80u, hle_fa80, sub_1000FA80},
    {0x10003DA0u, hle_3da0, sub_10003DA0},
    {0x1000F280u, hle_f280, sub_1000F280},
    {0x10002980u, hle_2980, sub_10002980},
    {0x100042D0u, hle_42d0, sub_100042D0},
    {0x1000D6F0u, hle_d6f0, sub_1000D6F0},
    {0x1000D870u, hle_d870, sub_1000D870},
    {0x1000E000u, hle_e000, sub_1000E000},
    {0x1000CBE0u, hle_cbe0, sub_1000CBE0},
    {0x1000C180u, hle_c180, sub_1000C180},
    {0x1000E500u, hle_e500, sub_1000E500},
    {0x1000E710u, hle_e710, sub_1000E710},
    {0x100039C0u, hle_39c0, sub_100039C0},
    {0x1000F370u, hle_f370, sub_1000F370},
    {0x1000F4F0u, hle_f4f0, sub_1000F4F0},
    {0x1000F580u, hle_f580, sub_1000F580},
    {0x1000B330u, hle_b330, sub_1000B330},
    {0x1000B520u, hle_b520, sub_1000B520},
    {0x1000B690u, hle_b690, sub_1000B690},
    {0x1000B6B0u, hle_b6b0, sub_1000B6B0},
    {0x1000B6E0u, hle_b6e0, sub_1000B6E0},
};

HLE_DISPATCH(sr2_hle_MGameGL, "MGameGL")
