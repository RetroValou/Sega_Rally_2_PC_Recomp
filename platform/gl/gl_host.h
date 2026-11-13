/* gl_host.h — what platform/gl/gfx_gl.c, the OpenGL renderer shared by the
 * platforms (design D11), asks of the platform it runs on: a context, its
 * entry points, the drawable's size and the swap. Linux: hal_sdl3.c on
 * SDL3; PS Vita: hal_vita.c on vitaGL. */
#ifndef SR2_GL_HOST_H
#define SR2_GL_HOST_H
#include <stddef.h>
#ifdef __vita__
#include <vitaGL.h>
#else
#include <SDL3/SDL_opengl.h>
#endif

/* the context current on the calling thread: 1, or 0 when there is none
 * (headless, or it could not be made). Called before every use. */
int gl_host_current(void);
/* an entry point beyond GL 1.1, by name (NULL if missing) */
void *gl_host_proc(const char *name);
/* the GLSL header of every shader: #version and precision */
const char *gl_host_shader_head(void);
/* the default framebuffer's size in pixels */
void gl_host_size(int *w, int *h);
/* show the default framebuffer */
void gl_host_swap(void);
/* the picture is now w x h (the game's resolution): a window may follow */
void gl_host_picture(uint32_t w, uint32_t h);
/* a wait of at most us microseconds by the game's thread (GL_HOST_GAME) or the
 * render thread (GL_HOST_RENDER), which gl_host_wake(who) may end early; a
 * plain sleep where the platform has nothing better (gfx_thread.c tests its
 * state again after every wait, so an early or late wake-up is harmless) */
enum { GL_HOST_GAME, GL_HOST_RENDER };
void gl_host_wait(int who, unsigned us);
void gl_host_wake(int who);
/* the file where gfx_gl.c keeps the drawing programs made, from one start to
 * the next (the Vita: one per app in the port's folder; Linux: SR2_PROGRAM_LIST
 * or none), or NULL */
const char *gl_host_program_path(void);
/* the file that says every drawing program was made once with these shaders'
 * text (gfxgl_compile_all), or NULL: no such start-up step on this platform */
const char *gl_host_shaders_marker(void);
/* the picture drawn straight on the display (no framebuffer object, so that
 * the display's multisampling applies; the Vita's `msaa` option), when the
 * game's size fits in it: 2 multisampled (not read back), 1 not (a test:
 * Linux's SR2_GL_DIRECT=1, read back from the display); 0: through the
 * framebuffer object, as before */
int gl_host_direct(void);
/* the bound GL_TEXTURE_2D's minification made anisotropic (fast builds, the
 * `aniso` option), called after each change of its GL_TEXTURE_MIN_FILTER
 * (linear ones only). Linux: GL_EXT_texture_filter_anisotropic at its
 * maximum; the Vita: vitaGL takes no anisotropy through GL, so the texture's
 * sceGxm descriptor (vglGetGxmTexture) gets the anisotropic filter. */
void gl_host_tex_aniso(void);
/* `ring` (fast builds, 2026-11-13; options.txt, off by default): a draw's vertices and indices
 * copied once into memory the GPU reads in place, so that vitaGL copies nothing and scans no
 * index. gl_host_ring(n): n bytes (16-aligned) kept until the ring comes back to this frame's
 * slice, 8 frames on (NULL: full or off, the client arrays as before); gl_host_ring_bind(t, p)
 * makes p the contents of the buffer bound at target t and returns 1, or returns 0 and gfx_gl.c
 * gives them to glBufferData; gl_host_ring_frame(): the next frame's slice (at each swap).
 * The Vita: ring=1 a block of the newlib heap (cached; vitaGL maps that heap into sceGxm),
 * ring=2 an uncached block mapped apart; vglBufferData. Linux: a heap block and glBufferData
 * (the same path, so the shots check it). */
void *gl_host_ring(size_t n);
int gl_host_ring_bind(unsigned target, void *p);
void gl_host_ring_frame(void);
/* called first by the render thread (gfx_thread.c), if there is one: the
 * Vita puts it on its own core */
void gl_host_render_thread(void);
/* the render thread seen from outside, for a stall's report (gfx_thread.c) */
void gl_host_thread_report(void);

#endif
