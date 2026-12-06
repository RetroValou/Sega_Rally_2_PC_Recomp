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

/* The game's size (resolution.c, sr2_nx_screen_choose): 1280x720 (16:9) or 960x720 (4:3), whether
 * docked or not, or 1920x1080 / 1440x1080 with options.txt `resolution=1080`. The picture is drawn at
 * the screen's own size, followed live (owner, 2026-12-06: « il peut pas se faire dès qu'on branche et
 * débranche du dock ? »): 1920x1080 docked, 1280x720 handheld (hal_switch.c gl_host_render_size and
 * the window's buffers, made again at a change of mode; platform/gl scales the game's pixels). */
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
