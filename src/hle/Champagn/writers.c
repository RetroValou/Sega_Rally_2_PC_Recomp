/* Champagn/writers.c — the podium scene's writers of model vertices, told to the freeze before
 * they write. Spec: docs/game/hle/Champagn/writers.md. Both always decline: the lifted function
 * then runs as before; they read what it reads and write nothing.
 * Part of Champagn_hle.c, included there: one translation unit per module, never compiled alone
 * (src/hle/README.md « Files »). */

/* Champagn:0x10004720 (no arguments): when the object [B+0xa69bc] is set, its mesh's 16 vertices
 * (at [[B+0xa69bc]]'s [0]) are blended by the key-framed object [B+0xa69b8] (its output vertices at
 * +0x10) and get new texture coordinates, every step: both arrays never frozen */
static int hle_10004720(void)
{
#ifdef SR2_FREEZE_SCENERY
    const uint32_t B = BASE_Champagn, o = MEM32(B + 0xA69BCu);
    if (o) {
        d3d_vertices_mobile(MEM32(MEM32(o)), 16u * 32u);
        const uint32_t k = MEM32(B + 0xA69B8u);
        if (k)
            d3d_vertices_mobile(MEM32(k + 0x10), MEM32(k) * 32u);
    }
#endif
    return 0;
}

/* Champagn:0x10006f20 (verts, n), cdecl: the 4 vertices at verts get the texture coordinates of the
 * table's entry n (a podium figure's frame), every step: never frozen */
static int hle_10006f20(void)
{
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(MEM32(g_esp + 4), 4u * 32u);
#endif
    return 0;
}

/* Champagn:0x10004cb0 (item, _), cdecl: one drop of the spray drawn: the shared quad mesh
 * [[B+0xa69c0]]'s vertices all get an alpha from the item's +0x4c (+0x10, the colour word), then
 * it is drawn: a frozen mesh stays frozen, its colours sent with its next draw (as the fades) */
static int hle_10004cb0(void)
{
#ifdef SR2_FREEZE_SCENERY
    const uint32_t h = MEM32(BASE_Champagn + 0xA69C0u);
    const uint32_t m = h ? MEM32(h) : 0;
    if (m)
        d3d_fade_hint(MEM32(m), MEM32(m + 0xC));
#endif
    return 0;
}
