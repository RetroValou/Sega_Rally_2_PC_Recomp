/* graphics.c — the graphics choice made at start (owner, 2026-11-20; the Switch's copy of
 * platform/vita/screens/graphics.c, owner 2026-12-06 « fais comme sur vita »):
 * Classic (the game's picture: the application's own settings, the game's bug fixes only) or
 * Enhanced (the enhancements at the values of « Enhanced options »), remembered in
 * PORT_DIR/graphics.txt. sr2_nx_option (hal_switch.c) asks here for an enhancement's value when
 * options.txt does not name it: Enhanced gives the value set, Classic the caller's default (the
 * release is built without --enhanced: its defaults are the plain ones). The start screen itself:
 * ui.cpp sr2_ui_start_menu (the release only). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nx_host.h"
#include "graphics.h"
#include "hal.h"                                /* SR2_ENH_DIST: the distances' default */

/* the enhancements the screen sets, their default (the Vita's --enhanced build's: platform/vita/README.md
 * « Enhancements »), range and step */
const sr2_gfx_opt sr2_gfx_opts[] = {
    {"draw_far", "Scenery draw distance", SR2_ENH_DIST, 100, 1000, 10, "%"},
    {"course_lod", "Course detail distance", SR2_ENH_DETAIL, 100, 1000, 10, "%"},
    {"lod_far", "Car detail distance", SR2_ENH_DETAIL, 100, 1000, 10, "%"},
    {"view_far", "Far cars shown up to", SR2_ENH_DIST, 100, 1000, 10, "%"},
    {"obj_view", "Increase object view", 1, 0, 1, 1, ""},
    {"msaa", "Antialiasing", 1, 0, 4, 1, "x"},     /* 0 off, 1 FXAA, 2 and 4 MSAA (3 skipped: ui.cpp) */
    {"mipmaps", "Mipmaps", 2, 0, 2, 1, ""},
    {"mip_bias", "Mipmap sharpness", -15, -30, 0, 5, ""},
    {"aniso", "Anisotropic filtering", 1, 0, 1, 1, ""},
};
/* a count larger than the table leaves zeroed entries whose NULL key crashed the release's
 * start (strcmp in sr2_gfx_load, 2026-12-05) */
_Static_assert(sizeof sr2_gfx_opts / sizeof sr2_gfx_opts[0] == SR2_GFX_N, "SR2_GFX_N != the table's entries");

int sr2_gfx_enhanced = 1;               /* the default: Enhanced (owner) */
int sr2_gfx_val[SR2_GFX_N];
static int loaded;

void sr2_gfx_defaults(void)
{
    for (int i = 0; i < SR2_GFX_N; i++)
        sr2_gfx_val[i] = sr2_gfx_opts[i].def;
}

void sr2_gfx_load(void)
{
    if (loaded)
        return;
    loaded = 1;
    sr2_gfx_defaults();
    FILE *f = fopen(PORT_DIR "/graphics.txt", "rb");
    if (!f)
        return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        char key[64];
        int v;
        if (sscanf(line, " %63[^= ] = %d", key, &v) != 2)
            continue;
        if (!strcmp(key, "enhanced"))
            sr2_gfx_enhanced = v != 0;
        for (int i = 0; i < SR2_GFX_N; i++)
            if (!strcmp(key, sr2_gfx_opts[i].key) && v >= sr2_gfx_opts[i].lo && v <= sr2_gfx_opts[i].hi)
                sr2_gfx_val[i] = v;
    }
    fclose(f);
    fprintf(stderr, "[gfx] graphics.txt: %s\n", sr2_gfx_enhanced ? "Enhanced" : "Classic");
}

void sr2_gfx_save(void)
{
    FILE *f = fopen(PORT_DIR "/graphics.txt", "wb");
    if (!f) {
        fprintf(stderr, "[gfx] graphics.txt: not written\n");
        return;
    }
    fprintf(f, "# the graphics chosen at start (the start screen writes this file)\n");
    fprintf(f, "enhanced=%d\n", sr2_gfx_enhanced);
    for (int i = 0; i < SR2_GFX_N; i++)
        fprintf(f, "%s=%d\n", sr2_gfx_opts[i].key, sr2_gfx_val[i]);
    fclose(f);
}

/* an enhancement's value under Enhanced: 1 and *out; 0 under Classic or another option */
int sr2_gfx_option(const char *name, int *out)
{
    sr2_gfx_load();
    if (!sr2_gfx_enhanced)
        return 0;
    for (int i = 0; i < SR2_GFX_N; i++)
        if (!strcmp(name, sr2_gfx_opts[i].key)) {
            *out = sr2_gfx_val[i];
            return 1;
        }
    return 0;
}
