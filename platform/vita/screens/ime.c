/* ime.c — the PS Vita's keyboard where the game asks for text (owner, 2026-11-20; TODO.md).
 *
 * A game text field (the replay's name in ReplayGallery) asks the input object for the typed
 * character each frame: src/hle/exe/textentry.c calls hal_text_wanted then. While those asks go
 * on, the system's keyboard dialog (sceImeDialog) is opened; its text, once confirmed, is typed
 * into the game as DirectInput keys (hal_keyboard, hal_vita.c): each character a key down for
 * two reads, then up for ten (the field takes one character, then plays its letter's short
 * animation, ~9 frames, without reading), then RETURN, which confirms the name. Only what the
 * field accepts is typed (A-Z, 0-9, « . »: lower case raised, the rest dropped). Cancelled: nothing
 * typed, the game's own controls (circle) still go back. When the field closes while the dialog is
 * open, the dialog is aborted. Once the dialog closed, it opens again only for a field asked anew
 * after a pause (half a second without asks). While the dialog is open and until every button is
 * released after it, the pad is hidden from the game (hal_pad_state).
 *
 * Threads: hal_text_wanted runs on the game's thread (an atomic count); the dialog is driven from
 * the render thread at each swap (sr2_ime_tick, its return says vglSwapBuffers draws the system
 * dialog); the keys are a single-producer, single-consumer ring read by hal_keyboard on the game's
 * thread. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>
#include <psp2/system_param.h>
#include "hal.h"
#include "ime.h"

#define NAME_MAX 20                     /* the dialog's length; the field ignores what is past its own */
#define ASK_GAP 8                       /* swaps without an ask: the field is closed */
#define REOPEN_GAP 30                   /* swaps without an ask before a field opens the dialog again */

static volatile uint32_t asks;          /* game thread: one a frame while a field waits */

void hal_text_wanted(void)
{
    __atomic_add_fetch(&asks, 1u, __ATOMIC_RELAXED);
}

/* ---- the keys to type: render thread writes, game thread reads ---- */
#define RING 64
static uint8_t ring[RING];
static volatile uint32_t ring_w, ring_r;

static void ring_put(uint8_t dik)
{
    const uint32_t w = __atomic_load_n(&ring_w, __ATOMIC_RELAXED);
    if (w - __atomic_load_n(&ring_r, __ATOMIC_ACQUIRE) >= RING)
        return;
    ring[w % RING] = dik;
    __atomic_store_n(&ring_w, w + 1, __ATOMIC_RELEASE);
}

/* hal_keyboard, once per read of the keyboard: the key to hold down now (0: none) */
uint8_t sr2_ime_key(void)
{
    static uint8_t cur;
    static int left;                    /* reads left for cur: down 2, then up 10 */
    if (left > 0) {
        left--;
        return left >= 10 ? cur : 0;
    }
    const uint32_t r = __atomic_load_n(&ring_r, __ATOMIC_RELAXED);
    if (r == __atomic_load_n(&ring_w, __ATOMIC_ACQUIRE))
        return 0;
    cur = ring[r % RING];
    __atomic_store_n(&ring_r, r + 1, __ATOMIC_RELEASE);
    left = 11;
    return cur;
}

/* DirectInput's key (set 1) for a character the field takes, 0 for the others */
static uint8_t dik_of(unsigned c)
{
    static const char row1[] = "QWERTYUIOP", row2[] = "ASDFGHJKL", row3[] = "ZXCVBNM";
    if (c >= 'a' && c <= 'z')
        c -= 'a' - 'A';
    for (int i = 0; row1[i]; i++)
        if (c == (unsigned)row1[i])
            return (uint8_t)(0x10 + i);
    for (int i = 0; row2[i]; i++)
        if (c == (unsigned)row2[i])
            return (uint8_t)(0x1e + i);
    for (int i = 0; row3[i]; i++)
        if (c == (unsigned)row3[i])
            return (uint8_t)(0x2c + i);
    if (c >= '1' && c <= '9')
        return (uint8_t)(0x02 + (c - '1'));
    if (c == '0')
        return 0x0b;
    if (c == '.')
        return 0x34;
    return 0;
}

/* ---- the dialog, on the render thread ---- */
enum { IDLE, OPEN, CLOSED };
static int state = IDLE;
static volatile int block_pad;          /* read by hal_pad_state on the game's thread */
static uint16_t text[NAME_MAX + 1];
static int configured;

int sr2_ime_blocks_pad(void)
{
    return __atomic_load_n(&block_pad, __ATOMIC_RELAXED);
}

static void configure(void)
{
    if (configured)
        return;
    configured = 1;
    SceAppUtilInitParam init;
    SceAppUtilBootParam boot;
    memset(&init, 0, sizeof init);
    memset(&boot, 0, sizeof boot);
    sceAppUtilInit(&init, &boot);       /* may say it is already made: harmless */
    SceCommonDialogConfigParam cfg;
    sceCommonDialogConfigParamInit(&cfg);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, (int *)&cfg.language);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, (int *)&cfg.enterButtonAssign);
    sceCommonDialogSetConfigParam(&cfg);
}

static int open_dialog(void)
{
    static const uint16_t title[] = u"Name (A-Z, 0-9)";
    configure();
    memset(text, 0, sizeof text);
    SceImeDialogParam p;
    sceImeDialogParamInit(&p);
    p.supportedLanguages = SCE_IME_LANGUAGE_ENGLISH;
    p.languagesForced = SCE_TRUE;
    p.type = SCE_IME_TYPE_BASIC_LATIN;
    p.option = SCE_IME_OPTION_NO_ASSISTANCE;
    p.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
    p.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_DEFAULT;
    p.title = (const SceWChar16 *)title;
    p.maxTextLength = NAME_MAX;
    p.initialText = (SceWChar16 *)text;
    p.inputTextBuffer = (SceWChar16 *)text;
    const int r = sceImeDialogInit(&p);
    if (r < 0) {
        fprintf(stderr, "[ime] the keyboard did not open: 0x%08x\n", (unsigned)r);
        return 0;
    }
    fprintf(stderr, "[ime] a text field: the keyboard opened\n");
    return 1;
}

static void finish(void)
{
    SceImeDialogResult res;
    memset(&res, 0, sizeof res);
    sceImeDialogGetResult(&res);
    if (res.button == SCE_IME_DIALOG_BUTTON_ENTER) {
        int n = 0;
        for (int i = 0; i < NAME_MAX && text[i]; i++) {
            const uint8_t k = dik_of(text[i]);
            if (k)
                ring_put(k), n++;
        }
        if (n)
            ring_put(0x1c);             /* RETURN: the field confirms the name */
        fprintf(stderr, "[ime] %d characters typed\n", n);
    } else
        fprintf(stderr, "[ime] the keyboard was cancelled\n");
    sceImeDialogTerm();
}

/* each swap on the render thread: 1 while the system's dialog is to be drawn */
int sr2_ime_tick(uint32_t buttons_down)
{
    static uint32_t frames, seen_asks, last_ask;
    frames++;
    const uint32_t a = __atomic_load_n(&asks, __ATOMIC_RELAXED);
    if (a != seen_asks)
        seen_asks = a, last_ask = frames;
    const int asked = last_ask && frames - last_ask < ASK_GAP;
    switch (state) {
    case IDLE:
        if (asked && open_dialog()) {
            state = OPEN;
            __atomic_store_n(&block_pad, 1, __ATOMIC_RELAXED);
        }
        break;
    case OPEN: {
        const SceCommonDialogStatus st = sceImeDialogGetStatus();
        if (st == SCE_COMMON_DIALOG_STATUS_FINISHED) {
            finish();
            state = CLOSED;
        } else if (!asked && st == SCE_COMMON_DIALOG_STATUS_RUNNING) {
            sceImeDialogAbort();        /* the field closed: the dialog with it */
        }
        break;
    }
    case CLOSED:
        if (!buttons_down)
            __atomic_store_n(&block_pad, 0, __ATOMIC_RELAXED);
        if (frames - last_ask >= REOPEN_GAP && !__atomic_load_n(&block_pad, __ATOMIC_RELAXED))
            state = IDLE;
        break;
    }
    return state == OPEN;
}
