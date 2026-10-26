/* hal.h — what src/ asks of the platform (docs/design.md §5): src/ makes no
 * platform call, platform/<name>/ implements this. M3: the window and the
 * input; the picture comes with src/dx6 on OpenGL. */
#ifndef SR2_HAL_H
#define SR2_HAL_H
#include <stdint.h>

/* the window (640x480 logical) and the input devices; 0 on success. With no
 * display (SR2_HEADLESS=1, or none available) it still succeeds, headless */
int hal_init(const char *title);

/* the host's pending events: keys, pads plugged or unplugged, the window
 * closed. Called once per step and per presented frame. */
void hal_pump(void);

/* the player closed the window */
int hal_quit_requested(void);

/* the keyboard as DirectInput reads it: 256 bytes indexed by DIK_* scancode
 * (set 1, extended keys | 0x80), 0x80 when the key is down */
const uint8_t *hal_keyboard(void);

/* game pads, as DirectInput 5 joysticks: axes -32768..32767 (X, Y, Z, RX,
 * RY, RZ: left stick, triggers, right stick), buttons 0/1, the hat in
 * hundredths of a degree clockwise from up, or -1 when centred */
#define HAL_PAD_AXES 6
#define HAL_PAD_BUTTONS 16
typedef struct {
    int16_t axis[HAL_PAD_AXES];
    uint8_t button[HAL_PAD_BUTTONS];
    int32_t hat;
} hal_pad;
int hal_pad_count(void);
int hal_pad_state(int i, hal_pad *out);       /* 0 if pad i is gone */
const char *hal_pad_name(int i);

#endif
