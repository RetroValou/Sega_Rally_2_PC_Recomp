/* hle_common.h — what every module's HLE file shares (game_hle.h, README.md):
 * the machine helpers (hle_helpers.h) and the dispatcher with its check
 * (hle_dispatch.h). Included once, by the module's HLE file (static functions). */
#ifndef SR2_HLE_COMMON_H
#define SR2_HLE_COMMON_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_types.h"
#include "recomp_funcs.h"
#include "game_hle.h"
#include "hle_helpers.h"
#include "hle_dispatch.h"
#endif
