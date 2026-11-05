/* gfx_gl.h — the OpenGL renderer's own calls (gfx_gl.c), made by
 * gfx_thread.c only: on the calling thread, or on the render thread that
 * owns the GL context. src/ sees src/hal/hal.h's hal_gfx_* instead. */
#ifndef SR2_GFX_GL_H
#define SR2_GFX_GL_H
#include <stdint.h>
#include "hal.h"

#define GFXGL_MAX_TEX 4096              /* texture ids 1..GFXGL_MAX_TEX-1 */

int gfxgl_ready(void);
void gfxgl_target(uint32_t w, uint32_t h);
void gfxgl_texture(int id, int w, int h, const uint8_t *rgba);
void gfxgl_texture_free(int id);
void gfxgl_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z);
hal_vertex *gfxgl_vertex_space(int nv);
void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni);
void gfxgl_read(uint8_t *rgba);
void gfxgl_write(const uint8_t *rgba);
void gfxgl_present(void);
void gfxgl_prewarm(void);

#endif
