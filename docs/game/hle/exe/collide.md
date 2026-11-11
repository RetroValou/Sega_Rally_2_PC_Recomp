# A point against outlines' edges (exe)

What the routines compute ([how to read these pages](../README.md)).

## `exe:0x477600` — a point and its reach against a list of outlines

Read on the patched exe's lifted code (2026-11-11); its callers are 0x4775b5/0x4775ca
and 0x4792ae/0x4792c3 (inside the terrain's 0x479170, under 0x479040's routine), under the
step. Its role in the game (🔶, from what it computes and where it runs): the car's
collision with the barriers and walls drawn as outlines on the ground plane.

**Computes** ✅ (the check below) — `(out, rec, list, p, r)`, cdecl: for each
entry of `list` (0x18 bytes each, while the entry's +0x10, its point count, is not
zero) `0x4770b0(rec, entry, p, r)`; when its result (x87 st0) is above `out`'s +0x1c
(an ordered compare: `fcomp`, `test ah, 0x41`), `out`'s +0x20, +0x28, +0x1c are set to
`rec`'s, +0x24 to 0 and `out`'s +0 to 0x8000. eax 0 and the flags of `test eax, eax`
at the end; ebx, ebp, esi, edi as at entry.

`0x4770b0(rec, item, p, r)`, cdecl, its x87 arithmetic in `double` (the lift's 53 bits),
stored to float where the code stores:
- `p` a point (x at +0, z at +8), `r` its reach: a direction (x at +0, z at +8) and a
  radius at +4; `item` an outline: its centre (+0, +4), radius (+8), points (count
  +0x10, a pointer +0x14 to (x, z) pairs, edge i from point i to point i + 1).
- Out of reach: `c = item.radius + r.radius`, `d² = (p.z - centre.z)² + (p.x -
  centre.x)²`; `c²` below `d²` or unordered: the result is the float at 0x4952f4 (0.0).
- Else, for each edge: `dx`, `dz` its vector (each stored to float);
  `det = dx·r.z − dz·r.x`; zero or unordered: next edge. `t1 = ((p.x−P.x)·r.z −
  (p.z−P.z)·r.x) / det`, `t2 = ((p.x−P.x)·dz − (p.z−P.z)·dx) / det` (as `· (1/det)`,
  the 1 the float at 0x495314; both stored to float); either below 0 (or unordered)
  or above 1: next edge. The edge's normal `n = (dz, −dx) / √(dz² + dx²)` (the
  squared length stored to float, 0x479bd0's `fsqrt` on it, each component stored to
  float); the distance `|(P.z − p.z)·n.z + (P.x − p.x)·n.x|`; above `rec`'s +0x1c:
  `rec`'s +0x1c = it (float), +0x20 = n.x, +0x28 = n.z.
- The result: `rec`'s +0x1c.

The frame: its arguments' slots are its scratch (t1 in the first, the edge vector
then the normal in the second and third, r.z in the fourth), r.x and t2 below the
return slot, 0x479bd0's argument and frame below that.

**The shim** (src/hle/exe/collide.c): 0x477600 with 0x4770b0 and 0x479bd0 inlined
(not entries of their own: 0x4770b0's only caller is 0x477600). The x87: every call
of 0x4770b0 goes five deep and comes back with its result, which 0x477600's `fcomp`
pops, so the caller's st(3)..st(7) end zero (`hle_x87_clear_from(3)`); nothing else of
the window changes. Registers and flags as the lifted code leaves them, the frames
written the same (the deeper ones too, outside the check's window).

**Calls**: champ10_1's race 1, ~100 a frame, ~2.5 edge tests each (the hot probe's
counts, 2026-11-10).

**Check** ✅: SALU 102 448, champ10_1 650 734 calls, 0 differ (arcade has none); GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*).
