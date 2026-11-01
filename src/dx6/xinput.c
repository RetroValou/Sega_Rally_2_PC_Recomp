/* xinput.c — XInput as sr2-patcher's xinput patch uses it (in the target
 * since 2026-11-01, design D1): MGInput's .sr2 code loads xinput1_4.dll,
 * else xinput1_3.dll, else xinput9_1_0.dll, and takes XInputGetState and
 * XInputSetState by GetProcAddress. Pads come from src/hal, as dinput.c's
 * joysticks: in a test run the platform gives no pad, as the oracle has
 * none (Xvfb), so both answer "not connected" there. The platform has no
 * rumble: XInputSetState only says whether the pad is there.
 *
 * XINPUT_STATE: +0 packet number, +4 buttons (u16), +6 left trigger,
 * +7 right trigger (u8), +8 LX, +10 LY, +12 RX, +14 RY (s16, up positive). */
#include <stdio.h>
#include <string.h>
#include "win32hle.h"
#include "hal.h"

#define ERROR_SUCCESS 0u
#define ERROR_DEVICE_NOT_CONNECTED 1167u
#define XUSER_MAX_COUNT 4

enum {
    DPAD_UP = 0x0001, DPAD_DOWN = 0x0002, DPAD_LEFT = 0x0004, DPAD_RIGHT = 0x0008,
    START = 0x0010, BACK = 0x0020, LTHUMB = 0x0040, RTHUMB = 0x0080,
    LSHOULDER = 0x0100, RSHOULDER = 0x0200, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000,
};

/* hal_pad's buttons 0..9 (south, east, west, north, shoulders, back, start, sticks) */
static const uint16_t BUTTONS[10] = { A, B, X, Y, LSHOULDER, RSHOULDER, BACK, START, LTHUMB, RTHUMB };

static int16_t up_positive(int16_t v)
{
    return (int16_t)(v == -32768 ? 32767 : -v);
}

static uint8_t trigger(int16_t v)
{
    return (uint8_t)(v <= 0 ? 0 : v * 255 / 32767);
}

static void XInputGetState(void)                         /* (user index, XINPUT_STATE*) */
{
    static uint8_t last[XUSER_MAX_COUNT][12];
    static uint32_t packet[XUSER_MAX_COUNT];
    static int told;
    uint32_t user = A32(0), out = A32(1);
    hal_pad p;
    if (!told) {
        told = 1;
        fprintf(stderr, "[xinput] XInputGetState: %d pad(s)\n", hal_pad_count());
    }
    hal_pump();
    if (user >= XUSER_MAX_COUNT || (int)user >= hal_pad_count() || !hal_pad_state((int)user, &p))
        RET(ERROR_DEVICE_NOT_CONNECTED, 2);
    uint16_t buttons = 0;
    for (int b = 0; b < 10; b++)
        if (p.button[b])
            buttons |= BUTTONS[b];
    int32_t h = p.hat;
    if (h >= 0) {
        if (h >= 31500 || h <= 4500)
            buttons |= DPAD_UP;
        if (h >= 4500 && h <= 13500)
            buttons |= DPAD_RIGHT;
        if (h >= 13500 && h <= 22500)
            buttons |= DPAD_DOWN;
        if (h >= 22500 && h <= 31500)
            buttons |= DPAD_LEFT;
    }
    uint8_t now[12];
    memcpy(now, &buttons, 2);
    now[2] = trigger(p.axis[5]);
    now[3] = trigger(p.axis[2]);
    int16_t sticks[4] = { p.axis[0], up_positive(p.axis[1]), p.axis[3], up_positive(p.axis[4]) };
    memcpy(now + 4, sticks, 8);
    if (memcmp(now, last[user], sizeof now)) {
        memcpy(last[user], now, sizeof now);
        packet[user]++;
    }
    if (out) {
        MEM32(out) = packet[user];
        MEM16(out + 4) = buttons;
        MEM8(out + 6) = now[2];
        MEM8(out + 7) = now[3];
        for (int k = 0; k < 4; k++)
            MEM16(out + 8u + 2u * (uint32_t)k) = (uint16_t)sticks[k];
    }
    RET(ERROR_SUCCESS, 2);
}

static void XInputSetState(void)                         /* (user index, XINPUT_VIBRATION*) */
{
    uint32_t user = A32(0);
    if (user >= XUSER_MAX_COUNT || (int)user >= hal_pad_count())
        RET(ERROR_DEVICE_NOT_CONNECTED, 2);
    RET(ERROR_SUCCESS, 2);
}

static const win32hle_shim xinput_exports[] = {
    { "XInputGetState", XInputGetState },
    { "XInputSetState", XInputSetState },
    { NULL, NULL },
};

void xinput_register(void)
{
    win32hle_register(xinput_exports);
}
