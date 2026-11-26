/* autosave.c — the game's save written while it runs, not only at its exit.
 *
 * The target writes SR2_SAVE.DAT (settings, records, the championship's
 * progress) once, from its shutdown 0x428270, which calls the writer exe
 * 0x44f7c0 first (traced on Linux: the file opened for writing 18 ms before
 * the process ends, never before). On the PS Vita an application closed from
 * the LiveArea is killed: that path never runs and the progress is lost.
 *
 * Here, at each change of screen (a screen is a MUSASHI DLL the game loads,
 * then frees: MSelect, Champagn, Record, MainMode...; modules.c's hook), the
 * next presented frame (src/dx6 d3d_present's hook, on the game's thread,
 * inside the lifted model) runs the game's own writer with its three file calls
 * (its IAT slots CreateFileA 0x4950cc, WriteFile 0x4950d0, CloseHandle
 * 0x4950e4, read by the writer through those slots) pointed at shims that do
 * nothing: it builds the file's image in guest memory (0x4fdd68, 0x7310
 * bytes). When the image differs from the last one written, it is written
 * whole to SR2_SAVE.TMP, then put in place of SR2_SAVE.DAT. The writer's
 * memory (0x4fdd60 to the image's end, all it writes at a fixed address: its
 * scratch word 0x4fdd60, the image and the checksum 0x505074) is put back as
 * it was, and hle_call_guest keeps the registers: the game sees no change.
 * The writer uses no x87 and no random draw (read in the lift, 2026-11-12).
 *
 * The save changes inside a screen (the settings in MSelect, the name entered
 * in Record after a championship: champ10_1 on Linux) and is written as that
 * screen is freed, during the loading of the next: no work between screens.
 *
 * `autosave` (hal_option): on by default on the Vita, off elsewhere (Linux:
 * SR2_OPT_AUTOSAVE=1). The game's own write at its exit stays as it is.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "win32hle.h"
#include "hal.h"

#define WRITER 0x44f7c0u
#define SAVE_PTR 0x50afe4u              /* the writer does nothing while it is 0 */
#define IAT_CREATE 0x4950ccu
#define IAT_WRITE 0x4950d0u
#define IAT_CLOSE 0x4950e4u
#define IMAGE 0x4fdd68u
#define IMAGE_SIZE 0x7310u
#define KEEP_FROM 0x4fdd60u             /* what the writer writes at fixed addresses */
#define KEEP_SIZE (IMAGE + IMAGE_SIZE - KEEP_FROM)
#define FAKE_HANDLE 0x7ffffff0u
#ifdef __vita__
#define AUTOSAVE_DEFAULT 1
#else
#define AUTOSAVE_DEFAULT 0
#endif

static int on = -1;
static void autosave_frame(void);
static uint8_t last[IMAGE_SIZE];
static int have_last;
static uint32_t frames, runs, writes;
static volatile int pending;            /* a screen changed: the writer at the next frame */
static void screen_changed(void) { pending = 1; }

static void s_CreateFileA(void) { RET(FAKE_HANDLE, 7); }
static void s_WriteFile(void)                   /* (h, buf, n, &written, ovl) */
{
    if (A32(3))
        MEM32(A32(3)) = A32(2);
    RET(1, 5);
}
static void s_CloseHandle(void) { RET(1, 1); }

static const win32hle_shim shims[] = {
    { "sr2.autosave.CreateFileA", s_CreateFileA },
    { "sr2.autosave.WriteFile", s_WriteFile },
    { "sr2.autosave.CloseHandle", s_CloseHandle },
    { NULL, NULL },
};

static int write_file(const uint8_t *img)
{
    FILE *f = fopen("SR2_SAVE.TMP", "wb");
    if (!f)
        return 0;
    int ok = fwrite(img, 1, IMAGE_SIZE, f) == IMAGE_SIZE;
    ok = fclose(f) == 0 && ok;
    if (!ok) {
        remove("SR2_SAVE.TMP");
        return 0;
    }
    if (rename("SR2_SAVE.TMP", "SR2_SAVE.DAT")) {      /* the Vita's rename does not replace */
        remove("SR2_SAVE.DAT");
        if (rename("SR2_SAVE.TMP", "SR2_SAVE.DAT"))
            return 0;
    }
    hle_files_changed();                            /* win32hle's kept listings and read windows (PCR-47) */
    return 1;
}

/* before the game runs (the game's folder is the current one): a save left as
 * SR2_SAVE.TMP by a stop between the two steps above is put back */
void sr2_autosave_register(void)
{
    if (on < 0)
        on = hal_option("autosave", AUTOSAVE_DEFAULT) != 0;
    if (!on)
        return;
    win32hle_register(shims);
    extern void (*dx6_frame_hook)(void);        /* src/dx6/d3d.c */
    extern void (*sr2_screen_hook)(void);       /* modules.c */
    dx6_frame_hook = autosave_frame;
    sr2_screen_hook = screen_changed;
    FILE *d = fopen("SR2_SAVE.DAT", "rb");
    if (d) {
        have_last = fread(last, 1, IMAGE_SIZE, d) == IMAGE_SIZE;
        fclose(d);
        remove("SR2_SAVE.TMP");
    } else if (rename("SR2_SAVE.TMP", "SR2_SAVE.DAT") == 0) {
        fprintf(stderr, "[autosave] SR2_SAVE.DAT restored from SR2_SAVE.TMP\n");
    }
    fprintf(stderr, "[autosave] on: the save written when it changed, at each change of screen\n");
}

/* at each presented frame, on the game's thread, inside the lifted model */
static void autosave_frame(void)
{
    frames++;
    if (!pending || !MEM32(SAVE_PTR))
        return;
    pending = 0;
    static uint8_t keep[KEEP_SIZE];
    static uint32_t shim_create, shim_write, shim_close;
    if (!shim_create) {
        shim_create = hle_resolve("sr2.autosave.CreateFileA");
        shim_write = hle_resolve("sr2.autosave.WriteFile");
        shim_close = hle_resolve("sr2.autosave.CloseHandle");
    }
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    memcpy(keep, hle_ptr(KEEP_FROM), KEEP_SIZE);
    const uint32_t c = MEM32(IAT_CREATE), w = MEM32(IAT_WRITE), x = MEM32(IAT_CLOSE);
    MEM32(IAT_CREATE) = shim_create, MEM32(IAT_WRITE) = shim_write, MEM32(IAT_CLOSE) = shim_close;
    hle_call_guest(WRITER, 0, NULL);
    MEM32(IAT_CREATE) = c, MEM32(IAT_WRITE) = w, MEM32(IAT_CLOSE) = x;
    const uint8_t *img = (const uint8_t *)hle_ptr(IMAGE);
    int changed = !have_last || memcmp(img, last, IMAGE_SIZE);
    if (changed && write_file(img)) {
        static int keep_copy = -1;          /* a test's copy, beside the game's own at its exit */
        if (keep_copy < 0)
            keep_copy = hal_option("autosave_copy", 0);
        if (keep_copy) {
            FILE *k = fopen("SR2_SAVE.AUTO", "wb");
            if (k)
                fwrite(img, 1, IMAGE_SIZE, k), fclose(k);
        }
        memcpy(last, img, IMAGE_SIZE);
        have_last = 1;
        writes++;
    }
    memcpy(hle_ptr(KEEP_FROM), keep, KEEP_SIZE);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    runs++;
    fprintf(stderr, "[autosave] frame %u: %s (%ld us; %u runs of the writer, %u writes)\n", frames,
                changed ? "the save changed, written" : "the save unchanged", (long)((t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000),
                runs, writes);
}
