/* log.c — sr2.log written by a thread of its own (core 2), not by the thread that prints.
 *
 * stderr goes to the memory card (main.c), line-buffered: each line was a
 * write to ux0: done by the printing thread, 7 to 12 ms on the console. In a
 * race the game's thread printed a few dozen lines (the frozen scenery's
 * « found changed », the diagnostics' self-checks), and each was a lone slow
 * frame: champ10_1's first race's isolated peaks (study/vita-optimisation.md
 * « champ10_1's first race »). Here a line is copied into a ring under a
 * mutex; a thread made by pthread_create (on core 2, cores.c) writes the ring
 * to the card through the stream's own write function. The lines and their
 * order are the same; they reach the card a few milliseconds later.
 *
 * Every thread's stderr is the same FILE (newlib's shared __sf[2]), so only
 * its write function is replaced, as funopen sets one. `log_sync=1` in
 * options.txt keeps the direct writes (a crash then loses no line); atexit
 * and sr2_log_flush write what is left. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/kernel/threadmgr.h>

int sr2_vita_option(const char *name, int def);

#define RING (256u * 1024u)
static char ring[RING];
static uint32_t head, tail;                     /* bytes put, bytes written: free-running */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t io = PTHREAD_MUTEX_INITIALIZER;   /* one writer to the card at a time */
static SceUID sema = -1;
static _READ_WRITE_RETURN_TYPE (*card_write)(struct _reent *, void *, const char *, _READ_WRITE_BUFSIZE_TYPE);
static void *card_cookie;

/* what is in the ring, to the card (the writer thread, or a flush) */
static void drain(void)
{
    pthread_mutex_lock(&io);
    for (;;) {
        pthread_mutex_lock(&mu);
        const uint32_t t = tail, h = head;
        pthread_mutex_unlock(&mu);
        if (t == h)
            break;
        const uint32_t at = t % RING, n = h - t < RING - at ? h - t : RING - at;   /* up to the ring's end */
        card_write(_REENT, card_cookie, ring + at, (_READ_WRITE_BUFSIZE_TYPE)n);
        pthread_mutex_lock(&mu);
        tail = t + n;
        pthread_mutex_unlock(&mu);
    }
    pthread_mutex_unlock(&io);
}

static void *writer(void *arg)
{
    (void)arg;
    for (;;) {
        SceUInt timeout = 200000;
        sceKernelWaitSema(sema, 1, &timeout);
        drain();
    }
    return NULL;
}

/* the stream's write: into the ring; a ring too full (more than 256 KB not yet
 * written) waits for the writer rather than lose a line */
static _READ_WRITE_RETURN_TYPE ring_write(struct _reent *r, void *cookie, const char *buf, _READ_WRITE_BUFSIZE_TYPE n)
{
    (void)r, (void)cookie;
    uint32_t left = (uint32_t)n;
    while (left) {
        pthread_mutex_lock(&mu);
        const uint32_t room = RING - (head - tail);
        uint32_t k = left < room ? left : room;
        for (uint32_t i = 0; i < k;) {                  /* in at most two pieces (the ring's end) */
            const uint32_t at = head % RING, piece = k - i < RING - at ? k - i : RING - at;
            memcpy(ring + at, buf, piece);
            head += piece, buf += piece, i += piece;
        }
        pthread_mutex_unlock(&mu);
        left -= k;
        sceKernelSignalSema(sema, 1);
        if (left)
            sceKernelDelayThread(1000);
    }
    return n;
}

void sr2_log_flush(void)
{
    if (card_write)
        drain();
}

/* after stderr is opened on the card: its writes go through the ring from now on */
void sr2_log_async(void)
{
    if (sr2_vita_option("log_sync", 0)) {
        fprintf(stderr, "[sr2] log written directly (options.txt log_sync=1)\n");
        return;
    }
    fflush(stderr);
    sema = sceKernelCreateSema("sr2_log", 0, 0, 1, NULL);
    if (sema < 0)
        return;
    card_write = stderr->_write, card_cookie = stderr->_cookie;
    pthread_t t;
    if (pthread_create(&t, NULL, writer, NULL)) {
        card_write = NULL;
        return;
    }
    stderr->_write = ring_write;
    atexit(sr2_log_flush);
    fprintf(stderr, "[sr2] log written by a thread of its own (options.txt log_sync=1 to write it directly)\n");
}
