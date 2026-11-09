/* MGInput_hle.c — MGInput's input-action update run natively (game_hle.h;
 * rules.md « Game HLE »; README.md). Linked into the module's own object.
 * Written from what the routine computes, observed in our analysis; no
 * instruction of the game is copied here, only addresses and offsets.
 *
 * The point of having it here (owner, 2026-11-05: « the pad can be made
 * better than the game's »): with every option at its default it is the
 * game's own arithmetic, checked against the lifted code; the `pad_*`
 * options (hal_option; off by default, rules.md « Enhancements ») reshape the
 * analog value, which changes the game's input and so its state: never in a
 * parity run. */
#include <math.h>
#include "hle_common.h"
#include "hal.h"

#include "MGInput/pad.c"     /* the routine (src/hle/README.md « Files ») */

static const hle_entry hle_table[] = {
    {0x10008630u, hle_8630, sub_10008630},
};

HLE_DISPATCH(sr2_hle_MGInput, "MGInput")
