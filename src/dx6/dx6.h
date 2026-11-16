/* dx6.h — what dx6.c (the COM objects), d3d.c (the rendering semantics)
 * and dxrec.c (the record) share. Objects live in guest memory, made by
 * win32hle's hle_com_new: +0 vtable, +4 references, +8 kind, then the
 * fields below by kind, and the record's id at O_ID. */
#ifndef SR2_DX6_H
#define SR2_DX6_H
#include <stdint.h>

enum { K_DD = 1, K_SURF, K_CLIP, K_D3D, K_DEV, K_VP, K_LIGHT, K_MAT, K_TEX };
#define OBJ_SIZE 0x80u
#define O_KIND 8u
#define O_ID 0x7cu

/* surface */
#define S_W 12u
#define S_H 16u
#define S_PITCH 20u
#define S_BPP 24u               /* bytes per pixel */
#define S_MEM 28u
#define S_CAPS 32u
#define S_BACK 36u              /* the attached back buffer */
#define S_TEX 40u               /* its IDirect3DTexture2 */
#define S_RMASK 48u             /* R, G, B, A masks: +48 +52 +56 +60 */
#define S_HAL 64u               /* the platform's texture id */
#define S_CK_LO 68u
#define S_CK_HI 72u
#define S_CK 76u                /* a source colour key is set */
#define S_DIRTY 80u             /* written since its last upload */
#define S_HANDLE 84u            /* its texture handle (GetHandle) */
/* texture: its surface */
#define T_SURF 12u
/* viewport: D3DVIEWPORT2's fields */
#define V_X 12u
#define V_Y 16u
#define V_W 20u
#define V_H 24u
#define V_CLIP 28u              /* clip x, y, width, height (floats) */
#define V_MINZ 44u
#define V_MAXZ 48u
/* material, light: a handle */
#define M_HANDLE 44u

#define DDSCAPS_PRIMARYSURFACE 0x200u
#define DDSCAPS_TEXTURE 0x1000u
#define DDSCAPS_3DDEVICE 0x2000u

/* d3d.c */
void d3d_render_state(uint32_t state, uint32_t value);
uint32_t d3d_get_render_state(uint32_t state);
void d3d_transform(uint32_t type, const float *m);
void d3d_get_transform(uint32_t type, float *m);
void d3d_multiply_transform(uint32_t type, const float *m);
void d3d_viewport(uint32_t vp);
void d3d_target_resized(void);       /* the render target made again: its pixels unknown */
/* Direct3D 3's lighting (the start-line marshal of arcade is the game's one
 * model with normals, FVF 0x112): materials by handle, lights by object, a
 * viewport's lights, the light states (1 material, 2 ambient) */
void d3d_material(uint32_t mat, const uint32_t *d3dmaterial);   /* D3DMATERIAL, 0x50 bytes */
void d3d_material_handle(uint32_t handle, uint32_t mat);
void d3d_light(uint32_t light, const uint32_t *d3dlight2);      /* D3DLIGHT2, 0x50 bytes */
void d3d_viewport_light(uint32_t vp, uint32_t light, int add);
void d3d_light_state(uint32_t state, uint32_t value);
void d3d_texture(uint32_t surface);
void d3d_texture_handle(uint32_t handle, uint32_t surface);
void d3d_draw(uint32_t prim, uint32_t fvf, uint32_t verts, uint32_t nv, uint32_t idx, uint32_t ni);
typedef void (*d3d_vgen)(const void *payload, uint8_t *out, uint32_t nv);   /* d3d_draw_gen's vertex maker */
/* fast builds: a stretch of draws captured (d3d.c « The capture »): the headers of the draws
 * sent as a frozen header alone, each preceded by its size (4 bytes), and the count of draws
 * (calls), of those headers (heads) and of the state, transform, texture or viewport changes
 * (changes) made in the stretch; the offsets of the header's camera-dependent fields */
#define D3D_CAPTURE_BYTES 65536
#define D3D_CAPTURE_DRAWS 256
typedef struct {
    uint32_t prim, fvf, verts, nv, idx, ni;     /* a d3d_draw's arguments */
    uint32_t hint[4];                           /* d3d_static_hint at that draw (the freeze needs it) */
} d3d_draw_args;
typedef struct {
    uint32_t calls, heads, changes, bytes;
    uint32_t world_at, epoch_at, lights_at;
    uint32_t lit, nargs;                        /* the lit draws; the draws' arguments kept (args) */
    uint32_t first;                             /* the first change: a render state, 256 the texture, 257 the viewport, 30x a transform */
    uint32_t xforms;                            /* the transforms set, changed or not (not in the state's digest) */
    uint64_t dig;                               /* d3d_state_digest at the stretch's start */
    const d3d_draw_args *args;
} d3d_capture_info;
uint64_t d3d_state_digest(void);
void d3d_capture_begin(void);
const uint8_t *d3d_capture_end(d3d_capture_info *ci);
const char *d3d_capture_field(uint32_t off);
void d3d_draw_gen(uint32_t prim, uint32_t fvf, uint32_t nv, d3d_vgen gen, const void *payload, uint32_t bytes);
/* the same with ni 16-bit indices after the vertices gen makes, XYZRHW or XYZ vertices */
void d3d_draw_gen_indexed(uint32_t prim, uint32_t fvf, uint32_t nv, uint32_t ni, d3d_vgen gen, const void *payload, uint32_t bytes);
void d3d_clear(uint32_t vp, uint32_t n, uint32_t rects, uint32_t flags, uint32_t color, float z);
void d3d_surface_locked(uint32_t surface);
void d3d_surface_written(uint32_t surface);
struct hal_light;                       /* src/hal/hal.h */
/* graphics drawn natively (src/hle/gfx_native.h; fast-inaccuracy builds only call them) */
void d3d_native_bg(uint32_t src, uint32_t w, uint32_t h, uint32_t stride, int blurred);
void d3d_static_hint(uint32_t v0, uint32_t v1, uint32_t i0, uint32_t i1);
int d3d_defer_light(uint32_t lo, uint32_t hi, uint32_t src, void (*fn)(const void *snap, uint8_t *vertex),
                    int (*to_gpu)(const void *snap, struct hal_light *out), const void *snap, uint32_t n, int direct);
void d3d_surface_gone(uint32_t surface);
void d3d_present(void);
uint32_t fvf_size(uint32_t fvf);

/* dxrec.c */
extern void (*dx6_now)(uint32_t *step, uint32_t *frame);
int dxrec_on(void);
void dxrec_line_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* the record's line, its arguments evaluated only while it records: without
 * SR2D_STEPS a hot method (SetTransform: 16 matrix words) reads nothing for it */
extern int dxrec_off;                           /* 1 once known not to record (dxrec.c) */
#define dxrec_line(...) do { if (!dxrec_off && dxrec_on()) dxrec_line_(__VA_ARGS__); } while (0)
uint64_t dxrec_fnv(const void *p, uint32_t len, uint64_t h);
uint64_t dxrec_fnv_vertices(const void *v, uint32_t n, uint32_t fvf);
void dxrec_flush(void);

#endif
