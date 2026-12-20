/* swkbd.h — the Nintendo Switch's keyboard for the game's text fields (swkbd.c) */
#ifndef SR2_NX_SWKBD_H
#define SR2_NX_SWKBD_H
#include <stdint.h>

void sr2_kbd_tick(uint64_t buttons_down);       /* game thread, each hal_pump */
uint8_t sr2_kbd_key(void);                      /* game thread, each keyboard read: a key down, or 0 */
int sr2_kbd_blocks_pad(void);                   /* the pad hidden from the game */

#endif
