/* exe/writers.c — two of the game's writers of model vertices, told to the freeze before they
 * write (src/dx6/d3d/freeze.c; study/wip.md). Spec: docs/game/hle/exe/writers.md. Both always
 * decline: the lifted function then runs as before; they read what it reads and write nothing.
 * Part of exe_hle.c, included there: one translation unit per module, never compiled alone
 * (src/hle/README.md « Files »). */

/* exe:0x482080 (state), thiscall ret 4: a gate's mesh [[this+0xc0]], when its type (+0x18) is 0xa,
 * gets the texture coordinates of the state's set for its +0xc vertices: those 32-byte vertices at
 * [mesh] taken as new by the freeze */
static int hle_482080(void)
{
#ifdef SR2_FREEZE_SCENERY
    const uint32_t mesh = MEM32(MEM32(g_ecx + 0xC0u));
    if (MEM32(mesh + 0x18) == 0xA)
        d3d_vertices_written(MEM32(mesh), MEM32(mesh + 0xC) * 32u);
#endif
    return 0;
}

/* exe:0x414840 (holder), thiscall ret 4: rewrites the three vertices of the mesh [holder] (at
 * [[holder]]) every step, then draws it: never frozen */
static int hle_414840(void)
{
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(MEM32(MEM32(MEM32(g_esp + 4))), 3u * 32u);
#endif
    return 0;
}

/* exe:0x484a50 (a, b, t), thiscall ret 0xc: a key-framed mesh's vertices [this+0x10] made between
 * two of its frames (a flag's or a banner's wave), every step: never frozen */
static int hle_484a50(void)
{
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(MEM32(g_ecx + 0x10), MEM32(g_ecx) * 32u);
#endif
    return 0;
}

/* exe:0x459610 (mesh, pairs), cdecl: the texture coordinates of the mesh's +0xc vertices (at [mesh])
 * set from the pairs, every step for the animated ones: never frozen */
static int hle_459610(void)
{
#ifdef SR2_FREEZE_SCENERY
    {
        const uint32_t mesh = MEM32(g_esp + 4);
        d3d_vertices_mobile(MEM32(mesh), MEM32(mesh + 0xC) * 32u);
    }
#endif
    return 0;
}

/* exe:0x480460, 0x480790, 0x480c60 (mesh, ...): the sky's and the sea's colours (0x4811e0 under
 * 0x462f50), the mesh's [mesh+0xc] vertices at [mesh] recoloured (+0x10): a frozen mesh stays
 * frozen, its colours sent with its next draw (as exe 0x4810b0's fades) */
static int hle_sky_colours(void)
{
#ifdef SR2_FREEZE_SCENERY
    const uint32_t mesh = MEM32(g_esp + 4);
    if (mesh)
        d3d_fade_hint(MEM32(mesh), MEM32(mesh + 0xC));
#endif
    return 0;
}
