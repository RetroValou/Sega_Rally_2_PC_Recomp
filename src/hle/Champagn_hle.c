/* Champagn_hle.c — Champagn.dll's routines as C (rules.md « Game HLE », README.md): the podium
 * scene's writers of model vertices, told to the freeze before they write (src/dx6/d3d/freeze.c).
 * Linked into the Champagn module's object, with its addresses (0x1000xxxx). */
#include "hle_common.h"
#include "gfx_native.h"

#include "Champagn/people.c"    /* the routines (src/hle/README.md « Files »); its call helpers first */
#include "Champagn/writers.c"

static const hle_entry hle_table[] = {
    {0x10004720u, hle_10004720, sub_10004720},
    {0x10004CB0u, hle_10004cb0, sub_10004CB0},
    {0x10006F20u, hle_10006f20, sub_10006F20},
    {0x10006E10u, hle_10006e10, sub_10006E10},
};

HLE_DISPATCH(sr2_hle_Champagn, "Champagn")
