/* native_bg.h — the `.bg` pictures drawn natively (rules.md « Graphics that
 * give up authenticity », docs/design.md D14): the fast-inaccuracy builds
 * skip sr2-patcher's bgrow (the exe's 0x63b030 and Title.dll's 0x10131000,
 * both reached at each row of the picture's copy into the locked back
 * buffer) and hand the picture to src/dx6, which draws it as one textured
 * quad at the next Unlock of the target, at any picture size. Not in check
 * builds (SR2_GAME_HLE_CHECK): there Title's routine is the exact one. */
#ifndef SR2_NATIVE_BG_H
#define SR2_NATIVE_BG_H
#include <stdint.h>
#if defined(SR2_GAME_HLE) && !defined(SR2_GAME_HLE_CHECK)
#define SR2_NATIVE_BG 1
#endif
/* src/dx6/d3d.c: the picture at guest address src (565 rows of `stride`
 * bytes, w x h), drawn at the next Unlock of the render target in place of
 * what the lock's memory holds; blurred: the side bars carry the picture
 * blurred and dimmed (Title.dll's screens), else its corner pixel (the
 * exe's). */
void d3d_native_bg(uint32_t src, uint32_t w, uint32_t h, uint32_t stride, int blurred);
#endif
