/* MGameGL/writers.c — MGameGL's writers of model vertices, told to the freeze before they write.
 * Spec: docs/game/hle/MGameGL/writers.md. Always declines: the lifted function then runs as
 * before; it reads what the lifted code reads and writes nothing.
 * Part of MGameGL_hle.c, included there: one translation unit per module, never compiled alone
 * (src/hle/README.md « Files »). */

/* MGameGL:0x10003fb0 (_, parts, n), cdecl: each of the n 16-byte parts writes one vertex of a
 * mesh, [[part+0]] + [part+4] x 32, from the transformed vertex [part+8] of the array at
 * [[B+0x12c14]] (the starter's figure, made every step): those vertices' pages never frozen */
static int hle_3fb0(void)
{
#ifdef SR2_FREEZE_SCENERY
    const uint32_t parts = MEM32(g_esp + 8), n = MEM32(g_esp + 0xC);
    if (n && n < 65536)
        for (uint32_t k = 0; k < n; k++) {
            const uint32_t e = parts + 16u * k, holder = MEM32(e);
            if (holder)
                d3d_vertices_mobile(MEM32(holder) + MEM32(e + 4) * 32u, 32u);
        }
#endif
    return 0;
}
