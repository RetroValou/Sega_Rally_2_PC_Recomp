#include <time.h>
/* hal_sdl3.c — src/hal on SDL3 (design D11): the window and the input.
 * Keys are translated to DirectInput scancodes (DIK_*, what the game's
 * MGInput reads); game pads are SDL gamepads, mapped to a DirectInput
 * joystick's axes and buttons. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>
#include <SDL3/SDL.h>
#include "hal.h"
#include "gl_host.h"

/* harness.c: in a test run (a scenario) the game sees the scenario's keys
 * and no pad, as under the oracle */
const uint8_t *sr2_harness_keys(void);
void sr2_harness_play_keys(const uint8_t *keys);
void sr2_harness_live_keys(const uint8_t *keys);    /* harness.c: the recorder's real keys */

static SDL_Window *window;
static void (*audio_mix)(int16_t *out, int frames);

/* SDL asks for bytes; src/dx6's mixer makes them a block at a time */
static void SDLCALL audio_more(void *ud, SDL_AudioStream *s, int additional, int total)
{
    int16_t block[2 * 1024];
    (void)ud, (void)total;
    while (additional > 0) {
        int frames = additional / 4 < 1024 ? additional / 4 : 1024;
        if (frames <= 0)
            break;
        audio_mix(block, frames);
        SDL_PutAudioStreamData(s, block, frames * 4);
        additional -= frames * 4;
    }
}

void gl_host_wait(int who, unsigned us)
{
    (void)who;
    usleep(us);
}

void gl_host_wake(int who)
{
    (void)who;
}

/* the auxiliary worker's wake-up (platform/common/aux_worker.c) */
static sem_t aux_sema;
static pthread_once_t aux_once = PTHREAD_ONCE_INIT;
static void aux_sema_init(void)
{
    sem_init(&aux_sema, 0, 0);
}

void aux_host_wait(void)
{
    pthread_once(&aux_once, aux_sema_init);
    while (sem_wait(&aux_sema) != 0)
        ;
}

void aux_host_wake(void)
{
    pthread_once(&aux_once, aux_sema_init);
    sem_post(&aux_sema);
}

int hal_option(const char *name, int def)
{
    char key[64] = "SR2_OPT_";
    size_t k = strlen(key);
    for (; *name && k + 1 < sizeof key; name++)
        key[k++] = (char)(*name >= 'a' && *name <= 'z' ? *name - 32 : *name);
    key[k] = 0;
    const char *v = getenv(key);
    return v && *v ? atoi(v) : def;
}


int hal_audio_open(void (*mix)(int16_t *out, int frames))
{
    static const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, HAL_AUDIO_RATE };
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "[hal] audio: %s\n", SDL_GetError());
        return -1;
    }
    audio_mix = mix;
    SDL_AudioStream *s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_more, NULL);
    if (!s) {
        fprintf(stderr, "[hal] audio: %s\n", SDL_GetError());
        return -1;
    }
    SDL_ResumeAudioStreamDevice(s);
    fprintf(stderr, "[hal] audio: %s, %d Hz\n", SDL_GetCurrentAudioDriver(), HAL_AUDIO_RATE);
    return 0;
}
static int quit, headless;
static uint8_t keys[256];

#define MAX_PADS 4
static SDL_Gamepad *pads[MAX_PADS];

/* SDL scancode -> DIK (set 1; extended keys | 0x80) */
static const struct { SDL_Scancode sdl; uint8_t dik; } KEYMAP[] = {
    { SDL_SCANCODE_ESCAPE, 0x01 }, { SDL_SCANCODE_1, 0x02 }, { SDL_SCANCODE_2, 0x03 }, { SDL_SCANCODE_3, 0x04 },
    { SDL_SCANCODE_4, 0x05 }, { SDL_SCANCODE_5, 0x06 }, { SDL_SCANCODE_6, 0x07 }, { SDL_SCANCODE_7, 0x08 },
    { SDL_SCANCODE_8, 0x09 }, { SDL_SCANCODE_9, 0x0a }, { SDL_SCANCODE_0, 0x0b }, { SDL_SCANCODE_MINUS, 0x0c },
    { SDL_SCANCODE_EQUALS, 0x0d }, { SDL_SCANCODE_BACKSPACE, 0x0e }, { SDL_SCANCODE_TAB, 0x0f },
    { SDL_SCANCODE_Q, 0x10 }, { SDL_SCANCODE_W, 0x11 }, { SDL_SCANCODE_E, 0x12 }, { SDL_SCANCODE_R, 0x13 },
    { SDL_SCANCODE_T, 0x14 }, { SDL_SCANCODE_Y, 0x15 }, { SDL_SCANCODE_U, 0x16 }, { SDL_SCANCODE_I, 0x17 },
    { SDL_SCANCODE_O, 0x18 }, { SDL_SCANCODE_P, 0x19 }, { SDL_SCANCODE_LEFTBRACKET, 0x1a },
    { SDL_SCANCODE_RIGHTBRACKET, 0x1b }, { SDL_SCANCODE_RETURN, 0x1c }, { SDL_SCANCODE_LCTRL, 0x1d },
    { SDL_SCANCODE_A, 0x1e }, { SDL_SCANCODE_S, 0x1f }, { SDL_SCANCODE_D, 0x20 }, { SDL_SCANCODE_F, 0x21 },
    { SDL_SCANCODE_G, 0x22 }, { SDL_SCANCODE_H, 0x23 }, { SDL_SCANCODE_J, 0x24 }, { SDL_SCANCODE_K, 0x25 },
    { SDL_SCANCODE_L, 0x26 }, { SDL_SCANCODE_SEMICOLON, 0x27 }, { SDL_SCANCODE_APOSTROPHE, 0x28 },
    { SDL_SCANCODE_GRAVE, 0x29 }, { SDL_SCANCODE_LSHIFT, 0x2a }, { SDL_SCANCODE_BACKSLASH, 0x2b },
    { SDL_SCANCODE_Z, 0x2c }, { SDL_SCANCODE_X, 0x2d }, { SDL_SCANCODE_C, 0x2e }, { SDL_SCANCODE_V, 0x2f },
    { SDL_SCANCODE_B, 0x30 }, { SDL_SCANCODE_N, 0x31 }, { SDL_SCANCODE_M, 0x32 }, { SDL_SCANCODE_COMMA, 0x33 },
    { SDL_SCANCODE_PERIOD, 0x34 }, { SDL_SCANCODE_SLASH, 0x35 }, { SDL_SCANCODE_RSHIFT, 0x36 },
    { SDL_SCANCODE_KP_MULTIPLY, 0x37 }, { SDL_SCANCODE_LALT, 0x38 }, { SDL_SCANCODE_SPACE, 0x39 },
    { SDL_SCANCODE_CAPSLOCK, 0x3a }, { SDL_SCANCODE_F1, 0x3b }, { SDL_SCANCODE_F2, 0x3c }, { SDL_SCANCODE_F3, 0x3d },
    { SDL_SCANCODE_F4, 0x3e }, { SDL_SCANCODE_F5, 0x3f }, { SDL_SCANCODE_F6, 0x40 }, { SDL_SCANCODE_F7, 0x41 },
    { SDL_SCANCODE_F8, 0x42 }, { SDL_SCANCODE_F9, 0x43 }, { SDL_SCANCODE_F10, 0x44 },
    { SDL_SCANCODE_NUMLOCKCLEAR, 0x45 }, { SDL_SCANCODE_SCROLLLOCK, 0x46 }, { SDL_SCANCODE_KP_7, 0x47 },
    { SDL_SCANCODE_KP_8, 0x48 }, { SDL_SCANCODE_KP_9, 0x49 }, { SDL_SCANCODE_KP_MINUS, 0x4a },
    { SDL_SCANCODE_KP_4, 0x4b }, { SDL_SCANCODE_KP_5, 0x4c }, { SDL_SCANCODE_KP_6, 0x4d },
    { SDL_SCANCODE_KP_PLUS, 0x4e }, { SDL_SCANCODE_KP_1, 0x4f }, { SDL_SCANCODE_KP_2, 0x50 },
    { SDL_SCANCODE_KP_3, 0x51 }, { SDL_SCANCODE_KP_0, 0x52 }, { SDL_SCANCODE_KP_PERIOD, 0x53 },
    { SDL_SCANCODE_F11, 0x57 }, { SDL_SCANCODE_F12, 0x58 },
    { SDL_SCANCODE_KP_ENTER, 0x9c }, { SDL_SCANCODE_RCTRL, 0x9d }, { SDL_SCANCODE_KP_DIVIDE, 0xb5 },
    { SDL_SCANCODE_RALT, 0xb8 }, { SDL_SCANCODE_HOME, 0xc7 }, { SDL_SCANCODE_UP, 0xc8 },
    { SDL_SCANCODE_PAGEUP, 0xc9 }, { SDL_SCANCODE_LEFT, 0xcb }, { SDL_SCANCODE_RIGHT, 0xcd },
    { SDL_SCANCODE_END, 0xcf }, { SDL_SCANCODE_DOWN, 0xd0 }, { SDL_SCANCODE_PAGEDOWN, 0xd1 },
    { SDL_SCANCODE_INSERT, 0xd2 }, { SDL_SCANCODE_DELETE, 0xd3 },
};

static void pad_added(SDL_JoystickID id);

/* ---- the OpenGL context of platform/gl/gfx_gl.c (gl_host.h) ----
 * It belongs to the thread that draws; the guest's threads take turns
 * under win32hle's machine lock, so moving it is safe. */
static SDL_GLContext ctx;
static SDL_ThreadID ctx_thread;
static int ctx_state, ctx_es;           /* 0 not tried, 1 made, -1 none; an OpenGL ES context */

int gl_host_current(void)
{
    if (ctx_state == 0) {
        ctx_state = -1;
        if (headless || !window || !(ctx = SDL_GL_CreateContext(window))) {
            fprintf(stderr, "[hal] no OpenGL context (%s)\n", headless || !window ? "no window" : SDL_GetError());
            return 0;
        }
        int profile = 0;
        SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &profile);
        ctx_es = profile == SDL_GL_CONTEXT_PROFILE_ES;
        SDL_GL_SetSwapInterval(0);
        ctx_thread = SDL_GetCurrentThreadID();
        ctx_state = 1;
    }
    if (ctx_state == 1 && SDL_GetCurrentThreadID() != ctx_thread) {
        SDL_GL_MakeCurrent(window, ctx);
        ctx_thread = SDL_GetCurrentThreadID();
    }
    return ctx_state == 1;
}

void *gl_host_proc(const char *name)
{
    return (void *)SDL_GL_GetProcAddress(name);
}

const char *gl_host_program_path(void)        /* gl_host.h: none unless SR2_PROGRAM_LIST */
{
    const char *p = getenv("SR2_PROGRAM_LIST");
    return p && *p ? p : NULL;
}

/* gl_host.h: GL_EXT_texture_filter_anisotropic at the context's maximum, when
 * it has the extension (a missing one leaves the filter as it was) */
void gl_host_tex_aniso(int on)
{
    static float max = -1.0f;
    if (max < 0.0f) {
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        max = 0.0f;
        if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic"))
            glGetFloatv(0x84FF, &max);          /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */
        fprintf(stderr, "[gfx] anisotropic filtering: %s (%.0fx)\n", max > 1.0f ? "the GL extension" : "not available", max);
    }
    if (max > 1.0f)
        glTexParameterf(GL_TEXTURE_2D, 0x84FE, on ? max : 1.0f);   /* GL_TEXTURE_MAX_ANISOTROPY_EXT */
}

int gl_host_direct(void)                      /* gl_host.h: the framebuffer object, unless SR2_GL_DIRECT=1 (a test) */
{
    static int d = -1;
    if (d < 0) {
        const char *e = getenv("SR2_GL_DIRECT");
        d = e && *e == '1';
    }
    return d;
}

const char *gl_host_shaders_marker(void)      /* gl_host.h: no start-up compilation here */
{
    return NULL;
}

const char *gl_host_shader_head(void)
{
    return ctx_es ? "#version 100\nprecision highp float;\n" : "#version 120\n";
}

void gl_host_size(int *w, int *h)
{
    SDL_GetWindowSizeInPixels(window, w, h);
}

/* pcrecomp PCR-46, in a build with the guest's window (GUEST=-DRECOMP_GUEST_WINDOW=...): the guard
 * past the window, checked once in 600 frames as the PS Vita does (weak: absent otherwise) */
__attribute__((weak)) uint32_t hle_guest_guard_check(uint32_t w[8]);

void hal_text_wanted(void)
{
}

uint64_t hal_now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

uint64_t hal_bench_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

uint64_t hal_thread_cpu_us(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts))
        return 0;
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

void gl_host_swap(void)
{
    SDL_GL_SwapWindow(window);
    glFinish();
    static unsigned swaps;
    static int told;
    if (hle_guest_guard_check && !told && swaps++ % 600 == 0) {
        uint32_t w[8];
        const uint32_t at = hle_guest_guard_check(w);
        if (at) {
            told = 1;
            fprintf(stderr, "[mem] the guest wrote past its window, from guest 0x%08x (frame ~%u): %08x %08x %08x %08x %08x %08x %08x %08x\n",
                    (unsigned)at, swaps, (unsigned)w[0], (unsigned)w[1], (unsigned)w[2], (unsigned)w[3], (unsigned)w[4],
                    (unsigned)w[5], (unsigned)w[6], (unsigned)w[7]);
        }
    }
}

void gl_host_render_thread(void)
{
}

void gl_host_thread_report(void)
{
}

/* the window takes the picture's size, within the desktop's usable area;
 * a test run's stays 640x480 (Xvfb's screen, the oracle's window) */
void gl_host_picture(uint32_t w, uint32_t h)
{
    SDL_Rect r;
    if (headless || sr2_harness_keys() || !window)
        return;
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &r) && (w > (uint32_t)r.w || h > (uint32_t)r.h)) {
        float k = SDL_min((float)r.w / (float)w, (float)r.h / (float)h);
        w = (uint32_t)((float)w * k), h = (uint32_t)((float)h * k);
    }
    SDL_SetWindowSize(window, (int)w, (int)h);
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);   /* not off the desktop's edge */
}

int hal_init(const char *title)
{
    const char *h = getenv("SR2_HEADLESS");
    headless = h && *h == '1';
    if (headless)
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "[hal] SDL_Init: %s: headless\n", SDL_GetError());
        headless = 1;
        return 0;
    }
    /* OpenGL 2.1 (gfx_gl.c keeps to its subset shared with ES 2.0) */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, gl_host_direct() ? 24 : 0);   /* drawn on the window (a test): its own depth */
    window = SDL_CreateWindow(title, 640, 480, SDL_WINDOW_RESIZABLE | (headless ? 0 : SDL_WINDOW_OPENGL));
    const char *fake = getenv("SR2_FAKE_PAD");
    if (fake && *fake == '1') {                         /* a virtual gamepad, to test the joystick path */
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.naxes = SDL_GAMEPAD_AXIS_COUNT;
        d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        d.name = "SR2 virtual pad";
        SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
        fprintf(stderr, "[hal] virtual pad %u: %s\n", (unsigned)id, id ? "attached" : SDL_GetError());
    }
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);         /* the pads present now: the game enumerates at start */
    for (int i = 0; ids && i < n; i++)
        pad_added(ids[i]);
    SDL_free(ids);
    if (!window) {
        fprintf(stderr, "[hal] no window (%s): headless\n", SDL_GetError());
        headless = 1;
    }
    return 0;
}

static void pad_added(SDL_JoystickID id)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (pads[i] && SDL_GetGamepadID(pads[i]) == id)
            return;                                     /* opened already (hal_init, then its event) */
    for (int i = 0; i < MAX_PADS; i++)
        if (!pads[i]) {
            pads[i] = SDL_OpenGamepad(id);
            if (pads[i])
                fprintf(stderr, "[hal] gamepad %d: %s\n", i, SDL_GetGamepadName(pads[i]));
            return;
        }
}

static void pad_removed(SDL_JoystickID id)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (pads[i] && SDL_GetGamepadID(pads[i]) == id) {
            SDL_CloseGamepad(pads[i]);
            pads[i] = NULL;
        }
}

void hal_pump(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            quit = 1;                                   /* the window closed, or SIGTERM / SIGINT (SDL's) */
            fprintf(stderr, "[hal] quit\n");
            SDL_Quit();
            exit(0);
        }
        else if (e.type == SDL_EVENT_GAMEPAD_ADDED)
            pad_added(e.gdevice.which);
        else if (e.type == SDL_EVENT_GAMEPAD_REMOVED)
            pad_removed(e.gdevice.which);
    }
    int n = 0;
    const bool *state = SDL_GetKeyboardState(&n);
    memset(keys, 0, sizeof keys);
    for (size_t i = 0; state && i < sizeof KEYMAP / sizeof *KEYMAP; i++)
        if ((int)KEYMAP[i].sdl < n && state[KEYMAP[i].sdl])
            keys[KEYMAP[i].dik] = 0x80;
}

int hal_quit_requested(void)
{
    return quit;
}

const uint8_t *hal_keyboard(void)
{
    sr2_harness_live_keys(keys);
    const uint8_t *scripted = sr2_harness_keys();
    if (scripted)
        return scripted;
    sr2_harness_play_keys(keys);
    return keys;
}

int hal_pad_count(void)
{
    int n = 0;
    if (sr2_harness_keys())
        return 0;
    for (int i = 0; i < MAX_PADS; i++)
        n += pads[i] != NULL;
    return n;
}

static SDL_Gamepad *pad_at(int k)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (pads[i] && k-- == 0)
            return pads[i];
    return NULL;
}

const char *hal_pad_name(int i)
{
    SDL_Gamepad *p = pad_at(i);
    return p ? SDL_GetGamepadName(p) : NULL;
}

int hal_pad_state(int i, hal_pad *out)
{
    static const SDL_GamepadAxis AXES[HAL_PAD_AXES] = {
        SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
        SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
    };
    static const SDL_GamepadButton BUTTONS[HAL_PAD_BUTTONS] = {
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK,
        SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
        SDL_GAMEPAD_BUTTON_GUIDE, SDL_GAMEPAD_BUTTON_MISC1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1,
        SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2, SDL_GAMEPAD_BUTTON_LEFT_PADDLE2,
    };
    SDL_Gamepad *p = pad_at(i);
    if (!p)
        return 0;
    for (int a = 0; a < HAL_PAD_AXES; a++)
        out->axis[a] = SDL_GetGamepadAxis(p, AXES[a]);
    for (int b = 0; b < HAL_PAD_BUTTONS; b++)
        out->button[b] = SDL_GetGamepadButton(p, BUTTONS[b]) ? 1 : 0;
    int up = SDL_GetGamepadButton(p, SDL_GAMEPAD_BUTTON_DPAD_UP), down = SDL_GetGamepadButton(p, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    int left = SDL_GetGamepadButton(p, SDL_GAMEPAD_BUTTON_DPAD_LEFT), right = SDL_GetGamepadButton(p, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    static const int32_t HAT[3][3] = { { 31500, 0, 4500 }, { 27000, -1, 9000 }, { 22500, 18000, 13500 } };
    out->hat = HAT[1 - up + down][1 - left + right];
    return 1;
}
