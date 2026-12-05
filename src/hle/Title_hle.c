/* Title_hle.c — Title.dll's hot routine as C (rules.md « Game HLE », README.md).
 * Linked into the Title module's object, with its addresses (0x1000xxxx).
 *
 * The routine is not the game's: it is sr2-patcher's (MIT) `.bg` row copy, in
 * Title.dll's `.sr2` section since the patcher replaced the title screen's row
 * loop with it; what it computes is in the patcher's own notes (asm/README.md,
 * « bgrow.asm »). The C below is written from that description and the lift. */
#include "hle_common.h"
#include "gfx_native.h"

#include "Title/bgrow.c"     /* the routine (src/hle/README.md « Files ») */

static const hle_entry hle_table[] = {
    {0x10131000u, hle_10131000, sub_10131000},
};

HLE_DISPATCH(sr2_hle_Title, "Title")
