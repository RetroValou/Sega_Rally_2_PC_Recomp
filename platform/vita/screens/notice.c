/* notice.c — a message on the screen before anything else runs, for the two mistakes a player can
 * make when installing (platform/vita/playing.md): the game's files not in ux0:data/sr2/, or the
 * shader compiler (libshacccg.suprx) not extracted. Without it the application closed at once and,
 * the release writing no log, said nothing (2026-12-05).
 *
 * No vitaGL, no GXM: the display's frame buffer is written directly (sceDisplaySetFrameBuf), so it
 * works when vitaGL cannot start. The font is our own 5x7 capitals, drawn three times larger. */
#include <ctype.h>
#include <string.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include "notice.h"

#define W 960
#define H 544
#define SCALE 3
#define ADV (6 * SCALE)                 /* a glyph 5 wide, one column of space */
#define LINE (10 * SCALE)

/* each glyph: 7 rows of 5 columns, '#' set */
static const struct { char c; const char *rows[7]; } glyphs[] = {
    {'A', {" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
    {'B', {"#### ", "#   #", "#   #", "#### ", "#   #", "#   #", "#### "}},
    {'C', {" ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### "}},
    {'D', {"#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "}},
    {'E', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"}},
    {'F', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#    "}},
    {'G', {" ### ", "#   #", "#    ", "# ###", "#   #", "#   #", " ####"}},
    {'H', {"#   #", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
    {'I', {" ### ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "}},
    {'J', {"  ###", "   # ", "   # ", "   # ", "   # ", "#  # ", " ##  "}},
    {'K', {"#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"}},
    {'L', {"#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####"}},
    {'M', {"#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #"}},
    {'N', {"#   #", "#   #", "##  #", "# # #", "#  ##", "#   #", "#   #"}},
    {'O', {" ### ", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
    {'P', {"#### ", "#   #", "#   #", "#### ", "#    ", "#    ", "#    "}},
    {'Q', {" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"}},
    {'R', {"#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"}},
    {'S', {" ####", "#    ", "#    ", " ### ", "    #", "    #", "#### "}},
    {'T', {"#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "}},
    {'U', {"#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
    {'V', {"#   #", "#   #", "#   #", "#   #", "#   #", " # # ", "  #  "}},
    {'W', {"#   #", "#   #", "#   #", "# # #", "# # #", "# # #", " # # "}},
    {'X', {"#   #", "#   #", " # # ", "  #  ", " # # ", "#   #", "#   #"}},
    {'Y', {"#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  ", "  #  "}},
    {'Z', {"#####", "    #", "   # ", "  #  ", " #   ", "#    ", "#####"}},
    {'0', {" ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### "}},
    {'1', {"  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "}},
    {'2', {" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"}},
    {'3', {"#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "}},
    {'4', {"   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "}},
    {'5', {"#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "}},
    {'6', {"  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "}},
    {'7', {"#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "}},
    {'8', {" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "}},
    {'9', {" ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  "}},
    {'.', {"     ", "     ", "     ", "     ", "     ", " ##  ", " ##  "}},
    {',', {"     ", "     ", "     ", "     ", " ##  ", "  #  ", " #   "}},
    {':', {"     ", " ##  ", " ##  ", "     ", " ##  ", " ##  ", "     "}},
    {'/', {"     ", "    #", "   # ", "  #  ", " #   ", "#    ", "     "}},
    {'-', {"     ", "     ", "     ", "#####", "     ", "     ", "     "}},
    {'_', {"     ", "     ", "     ", "     ", "     ", "     ", "#####"}},
    {'(', {"   # ", "  #  ", " #   ", " #   ", " #   ", "  #  ", "   # "}},
    {')', {" #   ", "  #  ", "   # ", "   # ", "   # ", "  #  ", " #   "}},
    {'\'', {"  #  ", "  #  ", " #   ", "     ", "     ", "     ", "     "}},
    {'!', {"  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "     ", "  #  "}},
};

static uint32_t *fb;

static void put_char(int x, int y, char c, uint32_t colour)
{
    c = (char)toupper((unsigned char)c);
    for (unsigned g = 0; g < sizeof glyphs / sizeof glyphs[0]; g++) {
        if (glyphs[g].c != c)
            continue;
        for (int r = 0; r < 7; r++)
            for (int k = 0; k < 5; k++)
                if (glyphs[g].rows[r][k] == '#')
                    for (int dy = 0; dy < SCALE; dy++)
                        for (int dx = 0; dx < SCALE; dx++)
                            if (x + k * SCALE + dx < W && y + r * SCALE + dy < H)
                                fb[(y + r * SCALE + dy) * W + x + k * SCALE + dx] = colour;
        return;
    }
}

void sr2_notice(const char *const *lines)
{
    SceUID mem = sceKernelAllocMemBlock("sr2_notice", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                        2 * 1024 * 1024, NULL);   /* 960x544x4, rounded to 256 KB */
    if (mem >= 0 && sceKernelGetMemBlockBase(mem, (void **)&fb) >= 0) {
        memset(fb, 0, W * H * 4);
        int n = 0;
        while (lines[n])
            n++;
        for (int i = 0, y = (H - n * LINE) / 2; i < n; i++, y += LINE) {
            const int len = (int)strlen(lines[i]);
            const int x = len * ADV < W ? (W - len * ADV) / 2 : 0;
            const uint32_t colour = i == 0 ? 0xff40c0ffu : 0xffffffffu;   /* A8B8G8R8: the title orange */
            for (int k = 0; k < len; k++)
                put_char(x + k * ADV, y, lines[i][k], colour);
        }
        SceDisplayFrameBuf d = {sizeof d, fb, W, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, W, H};
        sceDisplaySetFrameBuf(&d, SCE_DISPLAY_SETBUF_NEXTFRAME);
        SceCtrlData pad;
        do {                            /* until every button is up, then START or CROSS */
            sceDisplayWaitVblankStart();
            sceCtrlPeekBufferPositive(0, &pad, 1);
        } while (pad.buttons);
        do {
            sceDisplayWaitVblankStart();
            sceCtrlPeekBufferPositive(0, &pad, 1);
        } while (!(pad.buttons & (SCE_CTRL_START | SCE_CTRL_CROSS)));
    }
    sceKernelExitProcess(1);
    __builtin_unreachable();
}
