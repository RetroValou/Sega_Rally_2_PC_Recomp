/* MGameD3D_hle.c — MGameD3D's draw path and world matrix run natively (game_hle.h; rules.md
 * « Game HLE »; README.md). Linked into the module's own object. Written from
 * what the code computes, observed in our analysis; no instruction of the
 * game or of the patcher is copied here, only addresses and offsets. */
/* its routines by address for the other modules' native code (gfx_native.h), once its slots are made */
#define HLE_ON_MADE() (sr2_hle_d3d_method_at = d3d_any_at)
#include "hle_common.h"
#include "gfx_native.h"

#include "MGameD3D/draw.c"     /* the routines (src/hle/README.md « Files ») */
#include "MGameD3D/state.c"
#include "MGameD3D/texscan.c"   /* sr2-patcher's texture scan (.sr2 section) */
#include "MGameD3D/wide2d.c"    /* the quad draw with sr2-patcher's 2D scaling (.sr2 section) */

static const hle_entry hle_table[] = {
    {0x10005170u, hle_5170, sub_10005170},
    {0x10005DD0u, hle_5dd0, sub_10005DD0},
    {0x10005030u, hle_5030, sub_10005030},
    {0x10005360u, hle_5360, sub_10005360},
    {0x100054E0u, hle_54e0, sub_100054E0},
    {0x10005490u, hle_5490, sub_10005490},
    {0x10005760u, hle_5760, sub_10005760},
    {0x10005A40u, hle_5a40, sub_10005A40},
    {0x10005530u, hle_5530, sub_10005530},
    {0x10005D90u, hle_5d90, sub_10005D90},
    {0x10004F00u, hle_4f00, sub_10004F00},
    {0x10005580u, hle_5580, sub_10005580},
    {0x10018ED0u, hle_18ed0, sub_10018ED0},
    {0x10005120u, hle_5120, sub_10005120},
    {0x10018D82u, hle_18d82, sub_10018D82},
#ifdef SR2_GAME_HLE_CHECK
    {0x10004129u, ts_rest_check, sub_10004129},   /* the scan's check point, check builds only */
#endif
};

HLE_MOD_AT(d3d_any_at, sr2_hle_MGameD3D)
HLE_DISPATCH(sr2_hle_MGameD3D, "MGameD3D")
