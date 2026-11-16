/* lightproof.c — which item wrote the light state a draw reads (Linux, LIGHTPROOF=1 builds only;
 * a study tool, never in a shipped build; TODO.md NEXT 1, step (1)).
 *
 * The light manager's state (MGameGL [B+0x12958] the count lit, each light's +0x1c bit 31) is
 * rewritten by its methods (src/hle/MGameGL/lights.c: sr2_lp_write) and read by the draws
 * (mesh_draw, the type-0xa draw, the vertex loop, the point lights, the faces: sr2_lp_read).
 * exe 0x46cfc0 names the scenery item whose chain runs (sr2_lp_item: a number, 0 outside any).
 * A read is classed by who made the state it sees: written outside any item, by the item
 * reading it, or by another item (the case that forbids skipping an item's chain: its writes
 * would be missing for that reader). Two states, classed apart: the lit count (every method
 * writes it) and the lights' off bits (only the choice b520, the add b330 and the clear b6e0
 * make them anew; all_on / all_set leave them, and the point lights skip an off light). Each
 * class counted by reader and by writer (the off bits only when the reader sees lights lit, by
 * the method that set that count), the first cross-item reads printed with the writer's and reader's numbers; the totals printed at each
 * power of two of the reads from 2^16 (the game ends in _exit) as « [lightproof] » lines. */
#include <stdint.h>
#include <stdio.h>

#define KINDS 8
static const char *const wname[KINDS] = { "-", "choose(b520)", "all_on(b690)", "all_set(b6b0)", "clear(b6e0)", "add(b330)", "-", "-" };
static const char *const rname[KINDS] = { "-", "mesh_draw(db40)", "draw_a(d440)", "vertex_loop(cce0)", "points(c2d0)", "faces(cf30)", "-", "-" };

static uint32_t cur_item, w_item, f_item;
static int w_kind, f_kind;
static unsigned long writes[KINDS][2];          /* [kind][inside an item] */
static unsigned long reads[KINDS][3];           /* [reader][0 written outside, 1 by itself, 2 by another item] */
static unsigned long cross[KINDS][KINDS][2];    /* [writer][reader][reader inside an item] */
static unsigned long freads[KINDS][3], fcross[KINDS][KINDS][2];   /* the same for the off bits */
static unsigned long total, shown;

void sr2_lp_item(uint32_t item)
{
    cur_item = item;
}

void sr2_lp_write(int kind)
{
    w_item = cur_item, w_kind = kind;
    if (kind == 1 || kind == 4 || kind == 5)
        f_item = cur_item, f_kind = kind;
    writes[kind & 7][cur_item != 0]++;
}

static void report(void)
{
    fprintf(stderr, "[lightproof] %lu reads\n", total);
    for (int k = 1; k < KINDS; k++)
        if (writes[k][0] + writes[k][1])
            fprintf(stderr, "[lightproof] write %-14s outside items %lu, inside %lu\n", wname[k], writes[k][0], writes[k][1]);
    for (int k = 1; k < KINDS; k++)
        if (reads[k][0] + reads[k][1] + reads[k][2])
            fprintf(stderr, "[lightproof] read  %-18s state from outside %lu, from its own item %lu, from another item %lu\n",
                    rname[k], reads[k][0], reads[k][1], reads[k][2]);
    for (int w = 1; w < KINDS; w++)
        for (int r = 1; r < KINDS; r++)
            if (cross[w][r][0] + cross[w][r][1])
                fprintf(stderr, "[lightproof] cross %s -> %s: reader outside items %lu, in another item %lu\n",
                        wname[w], rname[r], cross[w][r][0], cross[w][r][1]);
    for (int k = 1; k < KINDS; k++)
        if (freads[k][0] + freads[k][1] + freads[k][2])
            fprintf(stderr, "[lightproof] bits (lit) %-13s from outside %lu, from its own item %lu, from another item %lu\n",
                    rname[k], freads[k][0], freads[k][1], freads[k][2]);
    for (int w = 1; w < KINDS; w++)
        for (int r = 1; r < KINDS; r++)
            if (fcross[w][r][0] + fcross[w][r][1])
                fprintf(stderr, "[lightproof] bits cross, count set by %s -> %s: reader outside items %lu, in another item %lu\n",
                        wname[w], rname[r], fcross[w][r][0], fcross[w][r][1]);
    fflush(stderr);
}

void sr2_lp_read(int kind, uint32_t lit)
{
    const int c = !w_item ? 0 : w_item == cur_item ? 1 : 2;
    reads[kind & 7][c]++;
    if (c == 2) {
        cross[w_kind & 7][kind & 7][cur_item != 0]++;
        if (shown < 20) {
            shown++;
            fprintf(stderr, "[lightproof] cross read: %s in item %u reads the state %s wrote in item %u\n",
                    rname[kind & 7], cur_item, wname[w_kind & 7], w_item);
        }
    }
    const int f = !lit ? -1 : !f_item ? 0 : f_item == cur_item ? 1 : 2;
    if (f >= 0)
        freads[kind & 7][f]++;
    if (f == 2) {
        fcross[w_kind & 7][kind & 7][cur_item != 0]++;
        if (shown < 40) {
            shown++;
            fprintf(stderr, "[lightproof] bits cross read: %s in item %u, %u lit by %s in item %u, reads the off bits %s wrote in item %u\n",
                    rname[kind & 7], cur_item, lit, wname[w_kind & 7], w_item, wname[f_kind & 7], f_item);
        }
    }
    total++;
    if (total >= 65536 && !(total & (total - 1)))
        report();
}
