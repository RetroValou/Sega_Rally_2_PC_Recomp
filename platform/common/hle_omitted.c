/* hle_omitted.c — what win32hle's host registers from the files this build
 * leaves out (Makefile: screen.c, present.c, ddraw.c, dsound.c, bink.c: the SDL2
 * ones: the platform layer is SDL3, docs/design.md D9, D11). DirectDraw and
 * DirectSound are answered by src/dx6 and shims.c, registered first. */
#include "win32hle.h"

const win32hle_shim win32hle_ddraw[] = { { NULL, NULL } };
const win32hle_shim win32hle_dsound[] = { { NULL, NULL } };
const win32hle_shim win32hle_bink[] = { { NULL, NULL } };     /* Bink video: the game has none */

void hle_dsound_register_com(void)
{
}
