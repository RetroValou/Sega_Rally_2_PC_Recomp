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
    {0x1000CF30u, hle_cf30, sub_1000CF30},
    {0x1000D440u, hle_d440, sub_1000D440},
    {0x1000DB40u, hle_db40, sub_1000DB40},
    {0x10003FB0u, hle_3fb0, sub_10003FB0},
    {0x1000B330u, hle_b330, sub_1000B330},
    {0x1000B520u, hle_b520, sub_1000B520},
    {0x1000B690u, hle_b690, sub_1000B690},
    {0x1000B6B0u, hle_b6b0, sub_1000B6B0},
    {0x1000B6E0u, hle_b6e0, sub_1000B6E0},
};

HLE_DISPATCH(sr2_hle_MGameGL, "MGameGL")
