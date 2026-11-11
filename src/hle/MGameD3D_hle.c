/* MGameD3D_hle.c — MGameD3D's draw path and world matrix run natively (game_hle.h; rules.md
 * « Game HLE »; README.md). Linked into the module's own object. Written from
 * what the code computes, observed in our analysis; no instruction of the
 * game or of the patcher is copied here, only addresses and offsets. */
#include "hle_common.h"
#include "gfx_native.h"

#include "MGameD3D/draw.c"     /* the routine (src/hle/README.md « Files ») */

static const hle_entry hle_table[] = {
    {0x10005170u, hle_5170, sub_10005170},
    {0x10005DD0u, hle_5dd0, sub_10005DD0},
};

HLE_DISPATCH(sr2_hle_MGameD3D, "MGameD3D")
