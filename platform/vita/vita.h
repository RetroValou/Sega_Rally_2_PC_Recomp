/* vita.h — what the PS Vita host's files share: the game's folder, the
 * screen, and the functions they call in one another. */
#ifndef SR2_VITA_H
#define SR2_VITA_H
#include <stdint.h>

#define GAME_DIR "ux0:data/sr2"         /* the user's copy of games/Raw_Comparison (README.md) */
/* the port's own files, apart from the game's: sr2.log,
 * options.txt, prof.cfg, hotprobe.txt, trace.on,
 * gfx_thread.off, bench/; PORT_REL from GAME_DIR, the working directory */
#define PORT_REL "port"
#define PORT_DIR GAME_DIR "/" PORT_REL
#define EXE "SEGA RALLY 2.exe"

/* the screen; the game draws at its size, or at 4:3 within its height
 * (resolution.c: the only two sizes offered) */
#define VITA_SCREEN_W 960
#define VITA_SCREEN_H 544
/* the 4:3 size: exactly 4:3. 724x544 (544 * 4 / 3, made even)
 * is a little narrower than 4:3, and the game left things out at it: the
 * countdown's 3, 2, 1 (Linux, the Vita's tables, the exact build) */
#define VITA_43_W 720
#define VITA_43_H 540

/* resolution.c */
void sr2_vita_resolutions_exe(uint32_t base, uint32_t span);
void sr2_vita_module_mapped(const char *stem, uint32_t base, uint32_t span);
void sr2_vita_cfg_resolution(const char *path);

/* cores.c */
void sr2_cores_pin_game(void);
void sr2_cores_pin_render(void);

/* bench.c (BENCH=1) */
void sr2_bench_setup(void);

/* platform/common */
extern void (*sr2_module_mapped_hook)(const char *stem, uint32_t base, uint32_t span);   /* modules.c */
void sr2_record_setup(void);                                                            /* record.c */
void sr2_harness_live_keys(const uint8_t *keys);                                        /* harness.c */
const uint8_t *sr2_harness_keys(void);                                                  /* harness.c */
void sr2_harness_play_keys(const uint8_t *keys);
void sr2_harness_register(void);
void sr2_harness_start(void);
void sr2_sampler_start(void);                                                           /* sampler.c */
void sr2_shims_register(void);                                                          /* shims.c */

/* src/dx6 */
void dinput_register(void);
void xinput_register(void);
void dx6_register(void);
void dsound_register(void);              /* src/dx6/dsound.c */

/* hal_vita.c: options.txt's switch `name`, or def */
int sr2_vita_option(const char *name, int def);
#endif
