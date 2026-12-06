/* swkbd.c — the Nintendo Switch's keyboard where the game asks for text (owner, 2026-12-06: « sur
 * psvita, quand on sauvegarde un replay le clavier s'ouvre ... fais de même sur switch »). The
 * Switch's version of platform/vita/screens/ime.c, with libnx's software keyboard applet:
 *
 * A game text field (the replay's name in ReplayGallery) asks the input object for the typed
 * character each frame: src/hle/exe/textentry.c calls hal_text_wanted then. While those asks go
 * on, the system's keyboard (swkbdShow) is opened; its text, once confirmed, is typed into the
 * game as DirectInput keys (hal_keyboard, hal_switch.c): each character a key down for two reads,
 * then up for ten (the field takes one character, then plays its letter's short animation, ~9
 * frames, without reading), then RETURN, which confirms the name. Only what the field accepts is
 * typed (A-Z, 0-9, « . »: lower case raised, the rest dropped). Cancelled: nothing typed, the game's
 * own controls (B) still go back. Once the keyboard closed, it opens again only for a field asked
 * anew after a pause (half a second without asks). While it is open and until every button is
 * released after it, the pad is hidden from the game (hal_pad_state).
 *
 * Threads: hal_text_wanted runs on the game's thread (an atomic count); sr2_kbd_tick runs there too,
 * at each hal_pump. swkbdShow blocks until the keyboard closes, so it runs on a thread of its own
 * (core 2, cores.c), the game and its picture going on meanwhile (the field keeps asking). Unlike
 * the Vita's dialog, the applet cannot be aborted from here: a field that closes while it is open
 * gets nothing typed. The keys are a single-producer, single-consumer ring read by hal_keyboard. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "hal.h"
#include "swkbd.h"

#define NAME_MAX 20                     /* the keyboard's length; the field ignores what is past its own */
#define ASK_GAP_MS 150                  /* without an ask this long: the field is closed */
#define REOPEN_GAP_MS 500               /* without an ask this long before a field opens the keyboard again */

static volatile uint32_t asks;          /* game thread: one a frame while a field waits */

void hal_text_wanted(void)
{
    __atomic_add_fetch(&asks, 1u, __ATOMIC_RELAXED);
}

/* ---- the keys to type: the keyboard's thread writes, the game's thread reads ---- */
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
uint8_t sr2_kbd_key(void)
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

/* ---- the keyboard, on its own thread ---- */
enum { IDLE, OPEN, CLOSED };
static int state = IDLE;
static volatile int block_pad;          /* read by hal_pad_state on the game's thread */
static volatile int shown_done;         /* the keyboard's thread: 1 once swkbdShow returned */
static int shown_ok;                    /* its text confirmed (written before shown_done) */
static char text[NAME_MAX * 4 + 1];     /* UTF-8 */
static pthread_t thread;

int sr2_kbd_blocks_pad(void)
{
    return __atomic_load_n(&block_pad, __ATOMIC_RELAXED);
}

static void *show(void *arg)
{
    (void)arg;
    SwkbdConfig kbd;
    Result rc = swkbdCreate(&kbd, 0);
    shown_ok = 0;
    if (R_SUCCEEDED(rc)) {
        swkbdConfigMakePresetDefault(&kbd);
        swkbdConfigSetHeaderText(&kbd, "Name (A-Z, 0-9)");
        swkbdConfigSetGuideText(&kbd, "Name (A-Z, 0-9)");
        swkbdConfigSetStringLenMax(&kbd, NAME_MAX);
        swkbdConfigSetBlurBackground(&kbd, 1);
        memset(text, 0, sizeof text);
        rc = swkbdShow(&kbd, text, sizeof text);
        shown_ok = R_SUCCEEDED(rc);     /* cancelled: an error result */
        swkbdClose(&kbd);
    } else
        fprintf(stderr, "[kbd] the keyboard did not open: 0x%x\n", (unsigned)rc);
    __atomic_store_n(&shown_done, 1, __ATOMIC_RELEASE);
    return NULL;
}

static uint64_t now_ms(void)
{
    return armTicksToNs(armGetSystemTick()) / 1000000u;
}

/* each hal_pump on the game's thread */
void sr2_kbd_tick(uint64_t buttons_down)
{
    static uint32_t seen_asks;
    static uint64_t last_ask;
    const uint64_t t = now_ms();
    const uint32_t a = __atomic_load_n(&asks, __ATOMIC_RELAXED);
    if (a != seen_asks)
        seen_asks = a, last_ask = t;
    const int asked = last_ask && t - last_ask < ASK_GAP_MS;
    switch (state) {
    case IDLE:
        if (asked) {
            __atomic_store_n(&shown_done, 0, __ATOMIC_RELAXED);
            if (pthread_create(&thread, NULL, show, NULL)) {
                fprintf(stderr, "[kbd] no thread for the keyboard\n");
                state = CLOSED;
                break;
            }
            fprintf(stderr, "[kbd] a text field: the keyboard opened\n");
            state = OPEN;
            __atomic_store_n(&block_pad, 1, __ATOMIC_RELAXED);
        }
        break;
    case OPEN:
        if (__atomic_load_n(&shown_done, __ATOMIC_ACQUIRE)) {
            pthread_join(thread, NULL);
            if (shown_ok && asked) {
                int n = 0;
                for (int i = 0; i < NAME_MAX && text[i]; i++) {
                    const uint8_t k = dik_of((uint8_t)text[i]);
                    if (k)
                        ring_put(k), n++;
                }
                if (n)
                    ring_put(0x1c);     /* RETURN: the field confirms the name */
                fprintf(stderr, "[kbd] %d characters typed\n", n);
            } else
                fprintf(stderr, "[kbd] %s\n", shown_ok ? "the field had closed: nothing typed" : "the keyboard was cancelled");
            state = CLOSED;
        }
        break;
    case CLOSED:
        if (!buttons_down)
            __atomic_store_n(&block_pad, 0, __ATOMIC_RELAXED);
        if (t - last_ask >= REOPEN_GAP_MS && !__atomic_load_n(&block_pad, __ATOMIC_RELAXED))
            state = IDLE;
        break;
    }
}
