/* exe/navi.c — the co-driver's turn sign held on screen (a correction, SR2_CORRECTED; owner,
 * 2026-12-05: « a new call removes the sign too fast »). Spec, from our analysis of the patched
 * exe: docs/game/hle/exe/navi.md. Its own translation unit, in the builds with the frame gate
 * (game_hle.h hooks exe 0x431860 beside the gate; not a Game HLE routine, not in the registry).
 *
 * The game shows the head of the navigator's sign queue (+0x58 its count, +0x5c its entries),
 * and pops that queue each time the next voice of a call starts: a call of three words (« left,
 * easy, maybe ») queues [0, 0, sign], so the sign is up for one word and gone when the last
 * starts. Here, once the sign has left the head, it stays drawn `navi_hold` more draws
 * (options.txt, 40 by default, about two thirds of a second; 0 the game's), unless the queues were emptied
 * (pause, finish: +0x84 back to 0) or a new call filled them. The picture only: the queues, the
 * voices and every other byte the game reads are left as the game sets them. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "recomp_types.h"
#include "recomp_funcs.h"

int hal_option(const char *name, int def);

#define NAVI_SIGNS_N 0x58u              /* the sign queue's count */
#define NAVI_SIGNS 0x5cu                /* its entries, the head first (1 to 0x21 a sign, 0 none) */
#define NAVI_CHANGED 0x84u              /* the clock when a voice last started; 0 once emptied */
#define NAVI_SIGN_MAX 0x21u
#define NAVI_RECTS 0x004B28A8u          /* 16 bytes a sign: its picture's place in NAVI.TXR */

static struct {
    uint32_t obj, cnt, sign, age;
} held[4];                              /* by view (the draw's argument: one navigator a player) */

/* exe 0x431860 (this = ecx, view at [esp+4], ret 4): 0 lets its lifted code run (the head
 * drawn as the game draws it, or nothing); 1 when the held sign was drawn here instead */
int sr2_navi_sign(void)
{
    static int hold = -1;
    if (hold < 0) {
        hold = hal_option("navi_hold", 40);
        hold = hold < 0 ? 0 : hold;
        fprintf(stderr, "[sr2] the co-driver's sign: %s (navi_hold=%d)\n",
                hold ? "held after its word" : "the game's", hold);
    }
    if (!hold || MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    const uint32_t obj = g_ecx, view = MEM32(g_esp + 4);
    if (view >= 4)
        return 0;
    const uint32_t cnt = MEM32(obj + NAVI_SIGNS_N), head = MEM32(obj + NAVI_SIGNS);
    if (held[view].obj != obj) {
        memset(&held[view], 0, sizeof held[view]);
        held[view].obj = obj;
    }
    if (cnt > held[view].cnt || (!cnt && !MEM32(obj + NAVI_CHANGED)))
        held[view].sign = 0;            /* a new call, or the queues emptied */
    held[view].cnt = cnt;
    if (cnt && head >= 1 && head <= NAVI_SIGN_MAX) {
        held[view].sign = head, held[view].age = 0;
        return 0;                       /* the game draws it */
    }
    if (!held[view].sign || held[view].age >= (uint32_t)hold) {
        held[view].sign = 0;
        return 0;
    }
    static unsigned long held_draws;
    if (!held_draws++)
        fprintf(stderr, "[sr2] the co-driver's sign %u held after its word (view %u)\n", held[view].sign, view);
    held[view].age++;
    /* push view, push the sign's rectangle, call 0x431890 (ret 8), then this function's ret 4 */
    const uint32_t sp = g_esp, caller = g_cur_func;
    g_esp -= 4, MEM32(g_esp) = view;
    g_esp -= 4, MEM32(g_esp) = NAVI_RECTS + held[view].sign * 16u;
    g_esp -= 4, MEM32(g_esp) = RECOMP_RETADDR;
    g_ecx = obj;
    sub_00431890();
    g_cur_func = caller;
    g_esp = sp + 8;
    return 1;
}
