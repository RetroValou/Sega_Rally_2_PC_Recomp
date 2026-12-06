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

/* the screen: the default window's size, handheld; the system scales it
 * when docked. The game draws at its own size (a framebuffer object) and
 * present scales it to this height (platform/gl/gfx_gl.c). */
#define NX_SCREEN_W 1280
#define NX_SCREEN_H 720

/* cores.c */
void sr2_cores_pin_game(void);
void sr2_cores_pin_render(void);
void sr2_cores_pin_others(void);

/* platform/common */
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
