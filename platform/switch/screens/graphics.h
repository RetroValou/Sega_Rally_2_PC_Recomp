/* graphics.h — the graphics chosen at start (graphics.c, ui.cpp's start screen; the Switch's copy of
 * platform/vita/screens/graphics.h) */
#ifndef SR2_NX_GRAPHICS_H
#define SR2_NX_GRAPHICS_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *key, *label;
    int def, lo, hi, step;
    const char *unit;
} sr2_gfx_opt;

#define SR2_GFX_N 9                     /* the entries of sr2_gfx_opts (graphics.c checks it) */
extern const sr2_gfx_opt sr2_gfx_opts[];
extern int sr2_gfx_enhanced;
extern int sr2_gfx_val[SR2_GFX_N];

void sr2_gfx_defaults(void);
void sr2_gfx_load(void);
void sr2_gfx_save(void);
int sr2_gfx_option(const char *name, int *out);

/* ui.cpp: the start screen; returns once a choice is made (written to graphics.txt) */
void sr2_ui_start_menu(void);
/* ui.cpp: « Loading shaders... » and its bar (gfxgl_compile_all's progress); the screens' resources freed */
void sr2_ui_progress(int done, int total);
void sr2_ui_done(void);

#ifdef __cplusplus
}
#endif
#endif
