/* nx_host.h — what the Nintendo Switch host's files share: the game's folder,
 * the screen, and the functions they call in one another. */
#ifndef SR2_NX_HOST_H
#define SR2_NX_HOST_H
#include <stdint.h>

#define GAME_DIR "sdmc:/switch/sr2"     /* the user's copy of games/Raw_Comparison (README.md) */
/* the port's own files, apart from the game's: sr2.log, options.txt;
 * PORT_REL from GAME_DIR, the working directory */
#define PORT_REL "port"
#define PORT_DIR GAME_DIR "/" PORT_REL
#define EXE "SEGA RALLY 2.exe"

/* the screen (owner, 2026-12-06: the console's own resolution, handheld and docked): chosen once at
 * start by resolution.c (sr2_nx_screen_choose) from the operation mode, or options.txt `resolution`:
 * 1280x720 handheld, 1920x1080 docked (the TV's output); the 4:3 size within the same height. The
 * game draws at one of the two (the only two offered) and the window's buffers are made at the
 * 16:9 one; a change of mode during the game keeps them (the game's device is made once), the system
 * scaling the picture, until the next start. */
extern uint32_t nx_screen_w, nx_screen_h, nx_43_w, nx_43_h;
#define NX_SCREEN_W nx_screen_w
#define NX_SCREEN_H nx_screen_h
#define NX_43_W nx_43_w
#define NX_43_H nx_43_h

/* resolution.c */
void sr2_nx_screen_choose(void);
int sr2_nx_docked(void);
void sr2_nx_resolutions_exe(uint32_t base, uint32_t span);
void sr2_nx_module_mapped(const char *stem, uint32_t base, uint32_t span);
void sr2_nx_cfg_resolution(const char *path);

/* cores.c */
void sr2_cores_pin_game(void);
void sr2_cores_pin_render(void);
void sr2_cores_pin_others(void);

/* measure/bench.c (BENCH=1) */
void sr2_bench_setup(void);

/* platform/common */
extern void (*sr2_module_mapped_hook)(const char *stem, uint32_t base, uint32_t span);   /* modules.c */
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

/* hal_switch.c: options.txt's switch `name`, or def */
int sr2_nx_option(const char *name, int def);
#endif
