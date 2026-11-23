/* ime.h — the PS Vita's keyboard for the game's text fields (ime.c) */
#ifndef SR2_VITA_IME_H
#define SR2_VITA_IME_H
#include <stdint.h>

int sr2_ime_tick(uint32_t buttons_down);        /* render thread, each swap: 1 while the dialog shows */
uint8_t sr2_ime_key(void);                      /* game thread, each keyboard read: a key down, or 0 */
int sr2_ime_blocks_pad(void);                   /* the pad hidden from the game */

#endif
