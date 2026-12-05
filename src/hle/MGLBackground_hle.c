/* MGLBackground_hle.c — the background's vertex loops run natively (game_hle.h; rules.md « Game
 * HLE »; README.md). Linked into the module's own object. Written from what the routines compute,
 * observed in our analysis; no instruction of the game is copied here, only addresses and
 * offsets. */
#include "hle_common.h"

#include "MGLBackground/sky.c"   /* the routines (src/hle/README.md « Files ») */

static const hle_entry hle_table[] = {
    {0x10002F80u, hle_2f80, sub_10002F80},
    {0x10003360u, hle_3360, sub_10003360},
};

HLE_DISPATCH(sr2_hle_MGLBackground, "MGLBackground")
