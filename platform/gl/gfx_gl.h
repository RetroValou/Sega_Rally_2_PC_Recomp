/* gfx_gl.h — the OpenGL renderer's own calls (gfx_gl.c), made by
 * gfx_thread.c only: on the calling thread, or on the render thread that
 * owns the GL context. src/ sees src/hal/hal.h's hal_gfx_* instead. */
#ifndef SR2_GFX_GL_H
#define SR2_GFX_GL_H
#include <stdint.h>
#include "hal.h"

#define GFXGL_MAX_TEX 4096              /* texture ids 1..GFXGL_MAX_TEX-1 */

int gfxgl_ready(void);
int gfxgl_direct(void);
void gfxgl_target(uint32_t w, uint32_t h);
void gfxgl_texture(int id, int w, int h, const uint8_t *rgba);
void gfxgl_texture_free(int id);
void gfxgl_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z);
hal_vertex *gfxgl_vertex_space(int nv);
void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni);
/* the same, the vertices and indices where the caller put them: mapped 1 in the scratch memory
 * (gl_host_scratch: drawn from there), 0 anywhere else (copied as a client array would be) */
void gfxgl_draw_mapped(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni, int mapped);
void gfxgl_read(uint8_t *rgba);
void gfxgl_write(const uint8_t *rgba);
void gfxgl_present(void);
void gfxgl_prewarm(void);
/* at a first start (gl_host_shaders_marker missing, or written for other
 * shaders' text): every known drawing program made now, progress(done, total)
 * after each (a screen of the platform's), then the marker written; 1 when it
 * ran. Later, a program the platform's shader cache had lost (made slowly)
 * removes the marker, so that the next start makes them all again. */
int gfxgl_compile_all(void (*progress)(int done, int total));

#endif
