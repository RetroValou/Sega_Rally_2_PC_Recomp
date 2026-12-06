/* gfx_gl/programs.c — a program per case the scene uses, compiled ahead and cached
 * (fast builds); one program for every case otherwise.
 * Part of gfx_gl.c, included there in its place (one translation unit: its
 * static GL state is shared); never compiled alone. */

#ifdef SR2_FAST_INACCURACY
/* Programs made for each case the scene uses (fast builds): the main program's
 * tests on its uniforms (texture or not, colour key, texture alpha, the
 * texture blend, specular, fog, the positions' transform) decided when the
 * program is compiled, so the GPU runs only the case's operations, the same
 * ones: the same picture with fewer instructions per fragment and vertex.
 * Made the first time a case is drawn; one that does not compile falls back
 * to the main program (as does `shader_variants=0`, hal_option). */
/* MGameGL's vertex lighting (LIGHT 1 per vertex, 2 the point lights per
 * pixel; hal.h hal_light says what each uniform holds), in both stages */
#define LIGHT_STR2(x) #x
#define LIGHT_STR(x) LIGHT_STR2(x)
#define LIGHT_N LIGHT_STR(HAL_LIGHTS_MAX)       /* the arrays' size and the loop's bound: hal.h's */
static const char *LIGHT_FN =
    "#if LIGHT\n"
    "uniform vec4 u_llo, u_lhi, u_lk;\n"
    "uniform vec4 u_lp[" LIGHT_N "], u_ld[" LIGHT_N "], u_lc[" LIGHT_N "], u_lr[" LIGHT_N "], u_lf[" LIGHT_N "];\n"
    "float points(vec3 p, vec3 nb, inout vec3 c0, inout vec3 c1) {\n"
    "  vec3 s0 = vec3(0.0), s1 = vec3(0.0); float a0 = 0.0, a1 = 0.0;\n"
    /* SR2_LIGHT_LOOP_UNIFORM (the Switch's head, hal_switch.c): the loop bounded by the lights' count, not
     * by the arrays' size: Mesa's compiler unrolled the 32 iterations and nouveau then took ~1.2 s to link
     * and ~3 s at the first draw for each lit case (2026-12-06, sr2.log of the console). The same
     * iterations: float(i) >= w first holds at i = ceil(w), capped by the arrays' size. */
    "#ifdef SR2_LIGHT_LOOP_UNIFORM\n"
    "  int ln = int(min(ceil(max(u_lk.w, 0.0)), float(" LIGHT_N ")));\n"
    "  for (int i = 0; i < ln; i++) {\n"
    "#else\n"
    "  for (int i = 0; i < " LIGHT_N "; i++) {\n"
    "    if (float(i) >= u_lk.w) break;\n"
    "#endif\n"
    "    {\n"
    "      vec3 d = p - u_lp[i].xyz; float d2 = dot(d, d); float w = 0.0;\n"
    "      if (d2 < u_lr[i].x && (u_lf[i].x < 0.5 || dot(d, u_ld[i].xyz) > u_lk.x)) {\n"
    "        w = u_lk.y - u_lr[i].y * d2;\n"
    "        if (u_lf[i].y > 0.5) { float e = dot(d, nb); w = e < u_lk.x ? w * (u_lk.x - e * inversesqrt(max(d2, 1e-20))) : 0.0; }\n"
    "      }\n"
    "      if (w != 0.0) {\n"
    "        s0 += w * u_lc[i].rgb * u_lf[i].z; a0 = max(a0, u_lf[i].z);\n"
    "        s1 += w * u_lr[i].z * u_lc[i].rgb * u_lf[i].w; a1 = max(a1, u_lf[i].w);\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  if (a0 > 0.5) c0 = clamp(c0 + s0, u_llo.rgb, u_lhi.rgb);\n"
    "  if (a1 > 0.5) c1 = clamp(c1 + s1, u_llo.rgb, u_lhi.rgb);\n"
    "  return a1;\n"
    "}\n"
    "#endif\n"
    "#if LIGHT == 2\n"
    "varying vec3 v_lp; varying vec3 v_ln;\n"
    "#endif\n";
static const char *VS_V =
    "attribute vec4 a_pos; attribute vec4 a_diff; attribute vec4 a_spec; attribute vec2 a_uv;" VS_FOG_ATTR "\n"
    "varying vec4 v_diff; varying vec4 v_spec; varying vec2 v_uv; varying float v_fog;\n"
    "uniform vec4 u_xr0, u_xr1, u_xr2, u_xr3, u_xfog, u_xtl;\n"
    "#if FADE\n"
    "uniform float u_fade;\n"
    "#endif\n"
    "#if LIGHT\n"
    "attribute vec3 a_nrm;\n"
    "uniform vec4 u_ldir, u_lq, u_lbase, u_lmin, u_lm0, u_lm1, u_lm2, u_lm3, u_lnfix;\n"
    "uniform vec4 u_ldir2, u_lbase2, u_lmin2, u_ltgu, u_ltgv;\n"
    "#endif\n"
    "void main() {\n"
    "#if XMODE == 2\n"
    "    float w = a_pos.w != 0.0 ? 1.0 / a_pos.w : 1.0;\n"
    "    gl_Position = vec4(vec3(a_pos.x * u_xtl.x + u_xtl.y, a_pos.y * u_xtl.z + u_xtl.w, a_pos.z * 2.0 - 1.0) * w, w);\n"
    "    v_fog = w;\n"
    "#elif XMODE == 1\n"
    "    gl_Position = a_pos.x * u_xr0 + a_pos.y * u_xr1 + a_pos.z * u_xr2 + u_xr3;\n"
    "    v_fog = a_pos.x * u_xfog.x + a_pos.y * u_xfog.y + a_pos.z * u_xfog.z + u_xfog.w;\n"
    "#else\n"
    "    gl_Position = a_pos; v_fog = " VS_FOG_IN ";\n"
    "#endif\n"
    "    v_uv = a_uv;\n"
    "#if LIGHT\n"
    "    if (u_ldir.w > 0.5) v_uv = vec2(dot(u_ltgu, vec4(a_pos.xyz, 1.0)), dot(u_ltgv, vec4(a_pos.xyz, 1.0)));\n"
    "    float x = abs(a_nrm.x * u_ldir.x + a_nrm.y * u_ldir.y + a_nrm.z * u_ldir.z + u_lq.x);\n"
    "    x = (x - u_lq.y) * u_lq.z;\n"
    "    vec3 dc = max(vec3(x) + u_lbase.rgb, u_lmin.rgb), sc = vec3(0.0); float la = u_lq.w, sa = 0.0;\n"
    "    if (u_lmin2.w > 2.5) {\n"   /* kind 3, 0x1000c890 / c8b0: c680's colour as the diffuse (alpha 0), white specular */
    "      float y = (a_nrm.x * u_ldir2.x + a_nrm.y * u_ldir2.y + a_nrm.z * u_ldir2.z + u_ldir2.w) * u_lbase2.w;\n"
    "      dc = max(vec3(y) + u_lbase2.rgb, u_lmin2.rgb); sc = vec3(255.0); la = 0.0; sa = u_lq.w;\n"
    "    } else if (u_lmin2.w > 1.5) { dc = a_diff.bgr * 255.0; sc = a_spec.bgr * 255.0; la = a_diff.a; sa = a_spec.a; }\n"
    "    else if (u_lmin2.w > 0.5) {\n"
    "      float y = (a_nrm.x * u_ldir2.x + a_nrm.y * u_ldir2.y + a_nrm.z * u_ldir2.z + u_ldir2.w) * u_lbase2.w;\n"
    "      sc = max(vec3(y) + u_lbase2.rgb, u_lmin2.rgb);\n"
    "    }\n"
    "    vec3 p = a_pos.x * u_lm0.xyz + a_pos.y * u_lm1.xyz + a_pos.z * u_lm2.xyz + u_lm3.xyz;\n"
    "    vec3 nb = u_lk.z > 0.5 ? a_nrm.x * u_lm0.xyz + a_nrm.y * u_lm1.xyz + a_nrm.z * u_lm2.xyz : u_lnfix.xyz;\n"
    "#if LIGHT == 1\n"
    "    vec3 c1 = sc;\n"
    "    if (u_lk.w > 0.5 && points(p, nb, dc, c1) > 0.5) sa = 0.0;\n"   /* 0x1000c2d0 writes the second colour's word whole (alpha 0) */
    "    v_diff = vec4(clamp(dc / 255.0, 0.0, 1.0), la); v_spec = vec4(clamp(c1 / 255.0, 0.0, 1.0), sa);\n"
    "#else\n"
    "    v_diff = vec4(dc, la); v_spec = vec4(sc, sa); v_lp = p; v_ln = nb;\n"
    "#endif\n"
    "#elif FADE\n"
    "    v_diff = vec4(mix(a_diff.bgr, a_spec.bgr, u_fade), 1.0); v_spec = vec4(0.0, 0.0, 0.0, a_spec.a);\n"
    "#else\n"
    "    v_diff = a_diff.bgra; v_spec = a_spec.bgra;\n"
    "#endif\n"
    "}\n";
static const char *FS_V =
    "uniform sampler2D u_tex; uniform vec4 u_fog_color; uniform vec2 u_fog_range;\n"
    "float fog_k(float f) { float r = u_fog_range.y - u_fog_range.x;\n"
    "  return r != 0.0 ? clamp((u_fog_range.y - f) / r, 0.0, 1.0) : (f < u_fog_range.y ? 1.0 : 0.0); }\n"
    "varying vec4 v_diff; varying vec4 v_spec; varying vec2 v_uv; varying float v_fog;\n"
    "void main() {\n"
    "#if LIGHT == 2\n"
    "  vec3 dc = v_diff.rgb, c1 = v_spec.rgb;\n"
    "  if (u_lk.w > 0.5) points(v_lp, v_ln, dc, c1);\n"
    "  vec4 c = vec4(clamp(dc / 255.0, 0.0, 1.0), v_diff.a); vec4 sp = vec4(clamp(c1 / 255.0, 0.0, 1.0), v_spec.a);\n"
    "#else\n"
    "  vec4 c = v_diff; vec4 sp = v_spec;\n"
    "#endif\n"
    "#if HAS_TEX\n"
    "  vec4 t = texture2D(u_tex, v_uv, MIPBIAS);\n"
    "#if CKEY == 1\n"
    "  if (t.a < 0.5 && t.r + t.g + t.b < 0.02) discard;\n"
    "#elif CKEY == 2\n"
    "  if (t.a < 0.5 && t.r + t.g + t.b < 0.02) t.a = 0.0;\n"
    "#elif CKEY == 3\n"
    "  if (t.a < 0.5) discard;\n"
    "  t.rgb /= t.a;\n"
    "#endif\n"
    "#if TALPHA\n"
    "  float ta = t.a;\n"
    "#else\n"
    "  float ta = c.a;\n"
    "#endif\n"
    "#if BCLASS == 0\n"
    "  c = vec4(t.rgb, ta);\n"
    "#elif BCLASS == 1\n"
    "  c = vec4(t.rgb * c.rgb, ta);\n"
    "#elif BCLASS == 2\n"
    "  c = vec4(mix(c.rgb, t.rgb, t.a), c.a);\n"
    "#elif BCLASS == 3\n"
    "  c = t * c;\n"
    "#elif BCLASS == 4\n"
    "  c = vec4(min(t.rgb + c.rgb, 1.0), c.a);\n"
    "#else\n"
    "  c = vec4(t.rgb * c.rgb, ta);\n"
    "#endif\n"
    "#endif\n"
    "#if SPEC\n"
    "  c.rgb = min(c.rgb + sp.rgb, 1.0);\n"
    "#endif\n"
    "#if FOG == 1\n"
    "  c.rgb = mix(u_fog_color.rgb, c.rgb, fog_k(v_fog));\n"
    "#elif FOG == 2\n"
    "  c.rgb = mix(u_fog_color.rgb, c.rgb, sp.a);\n"
    "#endif\n"
    "  gl_FragColor = c;\n"
    "}\n";

static scene_prog *variants[1 << 15];

/* a draw's case: its bits, the same decisions as the main program's tests */
static int case_of(const hal_draw_state *s, int t)
{
    const int b = s->tex_blend;
    const int bclass = b <= 1 || b == 7 ? 0 : b == 2 ? 1 : b == 3 ? 2 : b == 4 ? 3 : b >= 8 ? 4 : 5;
    const int ckey = t && s->colorkey ? (PROF_ABL(PROF_ABL_NODISCARD) ? 2 : tex_keyonly[t] && ckey_fix() ? 3 : 1) : 0;
    const int fog = PROF_ABL(PROF_ABL_NOFOG) ? 0 : s->fog > 2 ? 2 : s->fog;
    const int xmode = s->xform > 2 ? 2 : s->xform;
    return (t ? 1 : 0) | ckey << 1 | (t && tex_alpha[t] ? 1 : 0) << 3 | (t ? bclass : 0) << 4 |
           (s->specular ? 1 : 0) << 7 | fog << 8 | xmode << 10 | (s->light && xmode == 1 ? s->light->mode & 3 : 0) << 12 |
           (s->fade && !s->light ? 1 : 0) << 14;
}

static GLuint compile_checked(GLenum kind, const char *defs, const char *body)
{
    const char *src[4] = { gl_host_shader_head(), defs, LIGHT_FN, body };
    GLuint sh = p_glCreateShader(kind);
    GLint ok = 0;
    p_glShaderSource(sh, 4, src, NULL);
    p_glCompileShader(sh);
    p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    return ok ? sh : 0;
}

/* the cases made so far, kept from one start to the next in the platform's
 * file (gl_host_program_path): read once, a new one appended */
static uint8_t listed[1 << 15];
static int list_read;
static int cache_expected;                      /* the marker matched: programs should come from the cache */

static int program_list(int *keys, int max)
{
    const char *path = gl_host_program_path();
    FILE *f = path ? fopen(path, "r") : NULL;
    int n = 0;
    unsigned k;
    list_read = 1;
    if (!f)
        return 0;
    static uint8_t seen[1 << 15];
    memset(seen, 0, sizeof seen);
    while (n < max && fscanf(f, "%x", &k) == 1)
        if (k < sizeof listed && !seen[k]) {
            seen[k] = listed[k] = 1;
            keys[n++] = (int)k;
        }
    fclose(f);
    return n;
}

static void program_made(int key)
{
    const char *path = gl_host_program_path();
    if (!path || key < 0 || key >= (int)sizeof listed)
        return;
    if (!list_read) {
        int tmp[256];
        program_list(tmp, 256);
    }
    if (listed[key])
        return;
    listed[key] = 1;
    FILE *f = fopen(path, "a");
    if (f) {
        fprintf(f, "%x\n", key);
        fclose(f);
    }
}

/* the program of one case (its key, case_of), made now and kept: NULL when it
 * does not build. Each made is timed (sr2.log: a program vitaGL had in its
 * shader cache on the card takes a few milliseconds, one compiled hundreds)
 * and noted for the next start (program_made). */
static scene_prog *build_case(int key)
{
    scene_prog *P = variants[key];
    if (P)
        return P->p ? P : NULL;
    P = variants[key] = (scene_prog *)calloc(1, sizeof *P);
    if (!P)
        return NULL;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    char defs[288];
    snprintf(defs, sizeof defs, "#define HAS_TEX %d\n#define CKEY %d\n#define TALPHA %d\n#define BCLASS %d\n"
             "#define SPEC %d\n#define FOG %d\n#define XMODE %d\n#define LIGHT %d\n#define FADE %d\n#define MIPBIAS %.1f\n", key & 1,
             key >> 1 & 3, key >> 3 & 1, key >> 4 & 7, key >> 7 & 1, key >> 8 & 3, key >> 10 & 3, key >> 12 & 3, key >> 14 & 1,
             mip_bias());
    GLuint vs = compile_checked(GL_VERTEX_SHADER, defs, VS_V), fs = vs ? compile_checked(GL_FRAGMENT_SHADER, defs, FS_V) : 0;
    GLint ok = 0;
    GLuint pr = 0;
    if (vs && fs) {
        pr = p_glCreateProgram();
        p_glAttachShader(pr, vs);
        p_glAttachShader(pr, fs);
        p_glBindAttribLocation(pr, A_POS, "a_pos");
        p_glBindAttribLocation(pr, A_DIFF, "a_diff");
        p_glBindAttribLocation(pr, A_SPEC, "a_spec");
        p_glBindAttribLocation(pr, A_UV, "a_uv");
        p_glBindAttribLocation(pr, A_FOG, "a_fog");
        p_glBindAttribLocation(pr, A_NRM, "a_nrm");
        p_glLinkProgram(pr);
        p_glGetProgramiv(pr, GL_LINK_STATUS, &ok);
    }
    if (!ok) {
        fprintf(stderr, "[gfx] the program of case 0x%03x did not build: the main program draws it\n", key);
        return NULL;
    }
    uniforms_of(P, pr);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    static int made;
    const long ms = (t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_nsec - t0.tv_nsec) / 1000000L;
    if (++made <= 64)
        fprintf(stderr, "[gfx] program for case 0x%03x made in %ld ms (%d so far)\n", key, ms, made);
    if (cache_expected && ms > 150) {           /* compiled, not loaded: the platform's cache lost it */
        const char *mark = gl_host_shaders_marker();
        if (mark && !remove(mark))
            fprintf(stderr, "[gfx] the shader cache had lost case 0x%03x: every program made again at the next start\n", key);
        cache_expected = 0;
    }
    program_made(key);
    return P;
}

/* the drawing cases of the game's screens and races (fast builds), as the
 * console's runs listed them (programs_<title>.txt): the programs a
 * first start makes (gfxgl_compile_all); any other is made at its first draw */
static const uint16_t KNOWN_CASES[] = { 0x001, 0x24b1, 0x2531, 0x2539, 0x25b1, 0x25bb, 0x431, 0x4b1, 0x4b9, 0x500, 0x531,
                                        0x539, 0x53b, 0x580, 0x5b1, 0x5b9, 0x5bb, 0x800, 0x839, 0x83b, 0x880, 0x8b1,
                                        0x8b9, 0x8bb,
                                        /* the colour-keyed cases with the edges' fix (CKEY 3) */
                                        0x53f, 0x5bf, 0x83f, 0x8bf, 0x25bf };

static uint32_t shaders_hash(void)
{
    const char *parts[] = { gl_host_shader_head(), LIGHT_FN, VS_V, FS_V };
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++)
        for (const char *c = parts[i]; *c; c++)
            h = (h ^ (uint8_t)*c) * 16777619u;
    for (unsigned i = 0; i < sizeof KNOWN_CASES / sizeof KNOWN_CASES[0]; i++)
        h = (h ^ KNOWN_CASES[i]) * 16777619u;
    return h;
}

static int variants_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("shader_variants", 1) != 0;
    return on;
}

static const scene_prog *program_for(const hal_draw_state *s, int t)
{
    if (!variants_on())
        return &mainp;
    const scene_prog *P = build_case(case_of(s, t));
    return P ? P : &mainp;
}

/* A program drawn once, with nothing to see (three equal vertices): the Switch's Mesa (nouveau) makes
 * a program's GPU code at its first draw, not at its link (2026-12-06, sr2.log of the console: the
 * game's waits lasted three times the link), so gfxgl_compile_all draws each one here. Elsewhere
 * nothing: vitaGL and the PC's drivers make it at the link. */
static void warm(const scene_prog *P)
{
#ifdef __SWITCH__
    if (!P || !P->p)
        return;
    static const float zero[16];
    p_glUseProgram(P->p);
    static const int attrs[] = { A_POS, A_DIFF, A_SPEC, A_UV, A_FOG, A_NRM };
    for (unsigned a = 0; a < sizeof attrs / sizeof attrs[0]; a++) {
        p_glEnableVertexAttribArray((GLuint)attrs[a]);
        p_glVertexAttribPointer((GLuint)attrs[a], 4, GL_FLOAT, GL_FALSE, 0, zero);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
    for (unsigned a = 0; a < sizeof attrs / sizeof attrs[0]; a++)
        p_glDisableVertexAttribArray((GLuint)attrs[a]);
    glFinish();
#else
    (void)P;
#endif
}

/* the programs a former start made (program_list), made now: at the
 * first loading picture (hal_gfx_prewarm), on the thread that draws */
int gfxgl_compile_all(void (*progress)(int done, int total))
{
    const char *mark = gl_host_shaders_marker();
    if (!mark || !current() || !variants_on())
        return 0;
    const uint32_t h = shaders_hash();
    unsigned have = 0;
    FILE *f = fopen(mark, "r");
    if (f) {
        if (fscanf(f, "%x", &have) != 1)
            have = 0;
        fclose(f);
    }
    if (f && have == h) {
        cache_expected = 1;
        return 0;
    }
    int keys[256 + sizeof KNOWN_CASES / sizeof KNOWN_CASES[0]], n = 0;
    for (unsigned i = 0; i < sizeof KNOWN_CASES / sizeof KNOWN_CASES[0]; i++)
        keys[n++] = KNOWN_CASES[i];
    int listed[256];
    const int m = program_list(listed, 256);    /* and the ones a former start drew */
    for (int i = 0; i < m; i++) {
        int dup = 0;
        for (int k = 0; k < n; k++)
            dup |= keys[k] == listed[i];
        if (!dup)
            keys[n++] = listed[i];
    }
    fprintf(stderr, "[gfx] the drawing programs made once (%s): %d\n", f ? "the shaders changed" : "first start", n);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < n; i++) {
        if (progress)
            progress(i, n);
        warm(build_case(keys[i]));
    }
    if (progress)
        progress(n, n);
    forget();
    clock_gettime(CLOCK_MONOTONIC, &t1);
    fprintf(stderr, "[gfx] %d programs made in %ld ms\n", n, (t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_nsec - t0.tv_nsec) / 1000000L);
    if ((f = fopen(mark, "w"))) {
        fprintf(f, "%08x\n", h);
        fclose(f);
    }
    cache_expected = 1;
    return 1;
}

void gfxgl_prewarm(void)
{
    static int done;
    if (done || !current() || !variants_on())
        return;
    done = 1;
    int keys[256];
    const int n = program_list(keys, 256);
    int made = 0;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < n; i++)
        if (keys[i] >= 0 && keys[i] < (int)(sizeof variants / sizeof variants[0]) && !variants[keys[i]]) {
            build_case(keys[i]);
            made++;
        }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (n)
        fprintf(stderr, "[gfx] %d programs made ahead of their first draw (%d listed), %ld ms\n", made, n,
                (t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_nsec - t0.tv_nsec) / 1000000L);
}
#else
static const scene_prog *program_for(const hal_draw_state *s, int t)
{
    (void)s, (void)t;
    return &mainp;
}

void gfxgl_prewarm(void)
{
}

int gfxgl_compile_all(void (*progress)(int done, int total))
{
    (void)progress;
    return 0;
}
#endif
