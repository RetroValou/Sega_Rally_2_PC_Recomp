/* d3d/lighting.c — Direct3D 3's fixed-function lighting (diffuse part): materials,
 * lights, the vertex colour.
 * Part of d3d.c, included there in its place (one translation unit: d3d.c's
 * static state is shared); never compiled alone. */

/* ---- lighting (Direct3D 3, the fixed function's diffuse part) ----
 * Kept as the game sets it: D3DMATERIAL by handle (SetLightState 1 picks
 * one), D3DLIGHT2 by light object, each viewport's lights (AddLight), the
 * ambient colour (SetLightState 2). Only vertices with a normal and no
 * colour of their own are lit (the arcade's start-line marshal, FVF 0x112). */
/* the materials and the lights kept (globals, owner 2026-11-14: 256 and 16 until then, never
 * reached; read once, at the first use, which allocates the tables): space only, the searches
 * stop at the first match or free slot */
uint32_t sr2_d3d_materials_max = 512, sr2_d3d_lights_max = 32;
static uint32_t mats_n, lights_n;
#define MAX_MATS ((int)mats_n)
#define MAX_LIGHTS ((int)lights_n)
static struct d3d_mat { uint32_t obj; float diffuse[4], ambient[4], emissive[4]; } *mats;   /* by object */
static uint32_t *handle_mat;            /* material handle -> object */
static struct d3d_lt { uint32_t obj, type, active; float color[3], dir[3]; } *lights;
static void lighting_alloc(void)
{
    if (mats)
        return;
    mats_n = sr2_d3d_materials_max ? sr2_d3d_materials_max : 1, lights_n = sr2_d3d_lights_max ? sr2_d3d_lights_max : 1;
    mats = calloc(mats_n, sizeof *mats), handle_mat = calloc(mats_n, sizeof *handle_mat), lights = calloc(lights_n, sizeof *lights);
    if (!mats || !handle_mat || !lights) {
        fprintf(stderr, "[d3d] out of memory for the lighting's tables\n");
        abort();
    }
}
static struct { uint32_t vp, light[8]; } vp_lights[8];
static uint32_t material_handle, ambient_rgb;

static float lfbits(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

void d3d_material(uint32_t mat, const uint32_t *m)
{
    DCAP(DC_MATERIAL, m, 80, 1, mat);
    lighting_alloc();
    int k = -1;
    for (int i = 0; i < MAX_MATS && k < 0; i++)
        if (mats[i].obj == mat || !mats[i].obj)
            k = i;
    if (k < 0) {
        once("limit reached: more materials than sr2_d3d_materials_max: one ignored");
        return;
    }
    mats[k].obj = mat;
    for (int c = 0; c < 4; c++) {
        mats[k].diffuse[c] = lfbits(m[1 + c]);
        mats[k].ambient[c] = lfbits(m[5 + c]);
        mats[k].emissive[c] = lfbits(m[13 + c]);
    }
}

void d3d_material_handle(uint32_t handle, uint32_t mat)
{
    DCAP(DC_MAT_HANDLE, NULL, 0, 2, handle, mat);
    lighting_alloc();
    if (handle < mats_n)
        handle_mat[handle] = mat;
}

void d3d_light(uint32_t light, const uint32_t *l)
{
    DCAP(DC_LIGHT, l, 80, 1, light);
    lighting_alloc();
    int k = -1;
    for (int i = 0; i < MAX_LIGHTS && k < 0; i++)
        if (lights[i].obj == light || !lights[i].obj)
            k = i;
    if (k < 0) {
        once("limit reached: more lights than sr2_d3d_lights_max: one ignored");
        return;
    }
    lights[k].obj = light;
    lights[k].type = l[1];
    for (int c = 0; c < 3; c++)
        lights[k].color[c] = lfbits(l[2 + c]), lights[k].dir[c] = lfbits(l[9 + c]);
    lights[k].active = (l[19] & 1) != 0;                /* D3DLIGHT_ACTIVE */
    if (l[1] != 3)
        once("a light other than directional: ignored");
}

void d3d_viewport_light(uint32_t vp, uint32_t light, int add)
{
    DCAP(DC_VP_LIGHT, NULL, 0, 3, vp, light, (uint32_t)add);
    int v = -1;
    for (int i = 0; i < 8 && v < 0; i++)
        if (vp_lights[i].vp == vp || (!vp_lights[i].vp && add))
            v = i;
    if (v < 0)
        return;
    vp_lights[v].vp = vp;
    for (int i = 0; i < 8; i++) {
        if (!add && vp_lights[v].light[i] == light)
            vp_lights[v].light[i] = 0;
        else if (add && !vp_lights[v].light[i]) {
            vp_lights[v].light[i] = light;
            return;
        }
    }
}

void d3d_light_state(uint32_t state, uint32_t value)
{
    DCAP(DC_LIGHT_STATE, NULL, 0, 2, state, value);
    if (state == 1)
        material_handle = value;
    else if (state == 2)
        ambient_rgb = value;
}

/* the colour of a vertex with normal n (model space): emissive + ambient x
 * the material's ambient + each active directional light's colour x the
 * material's diffuse x max(0, N.L), N in world space (the world matrix's
 * rotation; not normalised, as Direct3D 3), L the light's direction
 * reversed, normalised; each channel clamped; alpha the material's diffuse */
/* What lighting reads, copied when a draw is recorded (the transform may run
 * later, on the render thread: hal_gfx_job): the material's colours, the
 * ambient light, and the active directional lights of the current viewport
 * in the order they are summed. A light is its colour then its direction,
 * and the lights come last: a job copies only the first n (d3d_draw). */
#define JOB_LIGHTS 64
typedef struct {
    float md[4], ma[4], me[4];
    uint32_t ambient_rgb, n;
    float l[JOB_LIGHTS][6];             /* colour r g b, direction x y z */
} lightset;

static void lights_now(lightset *L)
{
    static const float zero[4];
    const float *md = zero, *ma = zero, *me = zero;
    uint32_t mo = material_handle < mats_n ? handle_mat[material_handle] : 0;
    for (int i = 0; mo && i < MAX_MATS; i++)
        if (mats[i].obj == mo) {
            md = mats[i].diffuse, ma = mats[i].ambient, me = mats[i].emissive;
            break;
        }
    if (!mo)
        once("lit vertices with no material: black");
    memcpy(L->md, md, sizeof L->md);
    memcpy(L->ma, ma, sizeof L->ma);
    memcpy(L->me, me, sizeof L->me);
    L->ambient_rgb = ambient_rgb;
    L->n = 0;
    for (int v = 0; v < 8; v++) {
        if (vp_lights[v].vp != cur_vp)
            continue;
        for (int i = 0; i < 8; i++) {
            uint32_t lo = vp_lights[v].light[i];
            for (int k = 0; lo && k < MAX_LIGHTS; k++) {
                if (lights[k].obj != lo || !lights[k].active || lights[k].type != 3)
                    continue;
                if (L->n == JOB_LIGHTS) {
                    once("limit reached: more than 64 lights on a draw: the rest left out");
                    continue;
                }
                memcpy(L->l[L->n], lights[k].color, 3 * sizeof(float));
                memcpy(L->l[L->n] + 3, lights[k].dir, 3 * sizeof(float));
                L->n++;
            }
        }
    }
}

/* the colour of a vertex with normal n (model space): emissive + ambient x
 * the material's ambient + each active directional light's colour x the
 * material's diffuse x max(0, N.L), clamped; alpha the diffuse's (D3D3) */
static uint32_t lit(const float *n, const float *world, const lightset *L)
{
    float nw[3], c[3];
    for (int j = 0; j < 3; j++)
        nw[j] = n[0] * world[j] + n[1] * world[4 + j] + n[2] * world[8 + j];
    for (int k = 0; k < 3; k++)
        c[k] = L->me[k] + (float)(L->ambient_rgb >> (16 - 8 * k) & 255) / 255.0f * L->ma[k];
    for (uint32_t i = 0; i < L->n; i++) {
        const float *d = L->l[i] + 3;
        float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len <= 0)
            continue;
        float ndotl = -(nw[0] * d[0] + nw[1] * d[1] + nw[2] * d[2]) / len;
        if (ndotl > 0)
            for (int ch = 0; ch < 3; ch++)
                c[ch] += L->l[i][ch] * L->md[ch] * ndotl;
    }
    uint32_t out = 0;
    for (int k = 0; k < 3; k++) {
        float x = !(c[k] > 0) ? 0 : c[k] > 1 ? 1 : c[k];   /* a NaN as 0 (a cast of it differs by CPU) */
        out |= (uint32_t)(x * 255.0f + 0.5f) << (16 - 8 * k);
    }
    float a = !(L->md[3] > 0) ? 0 : L->md[3] > 1 ? 1 : L->md[3];
    return out | (uint32_t)(a * 255.0f + 0.5f) << 24;
}
