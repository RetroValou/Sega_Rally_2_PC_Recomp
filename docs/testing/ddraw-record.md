# DirectDraw / Direct3D record (ddrec, version 3)

What the original game asks of DirectX, call by call: the corpus `src/dx6`
is tested against (recomp-tests.md; design: the platform seam is the ~90
DirectX 6 methods). Written by `tests/oracle/ddrec/ddrec.c`, a proxy
`ddraw.dll` in `MUSASHI\` next to the test hook.

```bash
tests/oracle/run.py tests/oracle/scenarios/probe.txt --ddrec 0:999999     # every step
tests/oracle/run.py tests/oracle/scenarios/replay_salu.txt --ddrec 3000:3010
```

`--ddrec FROM:TO` builds the proxy, puts it in `MUSASHI\`, and sets
`WINEDLLOVERRIDES=dinput,ddraw=n,b` and `SR2D_STEPS`. Every run without
`--ddrec` removes it, so the oracle stays as qualified. The record is
`<run>/ddraw.txt`: game-derived, never committed (rules.md #9); its hash
may be.

The native build writes the same record (`src/dx6/dxrec.c`, from the calls
`src/dx6` receives) with `--target recomp --ddrec FROM:TO`, and
`tests/oracle/ddrec_compare.py <oracle run> <native run>` sets the two side
by side: step by step, the calls that carry content (surfaces made, colour
keys, loads, render states, transforms, viewports, clears, lights, textures
set, the draws with their vertex and index hashes), object ids left out
but null (`#0`) kept, AddRef / Release / QueryInterface left out; Lock /
Unlock by name, by pixel hash with `--pixels` (both records version 2 or
later); draws by `vr=` when both records are version 3, else by `v=`.
It prints the first differing step. ✅ 2026-10-31, probe, every step: the
318 954 content calls of the oracle (`traces/ddrec_a`) and of the native
build equal; a vertex hash changed on purpose is reported (step 2082).

## Lines

```
# ddrec 3 steps=<from>:<to>
<step> <frame> <text>
```

`<step>` is the hook's step counter (the scenario clock), `<frame>` the
hook's drawn-frame counter (`sr2h_now`, exported by the test hook); calls
made between two steps carry the step that last started. Objects are
`#<n>`, numbered in creation order from 1 (`#0` = null, `#-1` = an object
the recorder did not see created); `new #<n> <interface>` names each one.
Results are `-> <HRESULT>` in hex. Floats are written as the hex of their
bits, never in decimal: the record is exact and the recorder runs no FP
instruction.

Every method of the interfaces below is recorded (`<Interface>.<Method>`
alone when it has no typed wrapper). Typed wrappers add the arguments:

| Call | Text |
|---|---|
| `DirectDrawCreate`, `QueryInterface` | result, new object; QI gives the IID's first dword |
| `CreateSurface` | `size flags caps=<caps>,<caps2> <w>x<h> bpp pf=<flags>,<fourcc>,<r>,<g>,<b>,<a> back=<n>` |
| `SetCooperativeLevel`, `SetDisplayMode` | flags; mode |
| `Blt`, `BltFast` | destination rectangle, source object and rectangle, flags, fill colour |
| `Lock` / `Unlock` | whole-surface locks: size and depth; at `Unlock`, a 64-bit FNV-1a of the pixels (row by row, pitch excluded). Version 2: through `IDirectDrawSurface` (v1) too, the game's way to fill textures (version 1 recorded those without arguments) |
| `SetColorKey`, `SetClipper`, `AddAttachedSurface`, `GetAttachedSurface`, `Flip` | arguments as objects and values |
| `CreateDevice`, `CreateViewport`, `CreateLight`, `CreateMaterial` | new object |
| `SetRenderState`, `SetLightState`, `SetTextureStageState` | state number (decimal) and value (hex) |
| `SetTransform` | type and the 16 matrix floats, row-major as given |
| `DrawPrimitive` | primitive type, FVF, vertex count, flags, FNV-1a of the vertices (size from the FVF): `v=` whole, and (version 3) `vr=` without `D3DFVF_RESERVED1`'s dword, which nothing reads and the game leaves as the heap had it |
| `DrawIndexedPrimitive` | same, index count, FNV-1a of the indices |
| `SetTexture` | stage, texture object |
| `SetCurrentViewport`, `AddViewport`, `AddLight`, `Load` | objects |
| `SetViewport2` | position, size, clip volume and depth range (float bits) |
| `Clear2` | first rectangle, flags, colour, depth |
| `SetLight`, `SetMaterial` | the structure as dwords |

Interfaces: `DD`, `DD2`, `DD4` (IDirectDraw 1/2/4), `Surf`, `Surf4`,
`Clip`, `Pal`, `D3D3`, `Dev3` (IDirect3DDevice3), `VP3`, `Light`, `Mat3`,
`Tex2`. Wine shares one vtable per class, so each method is patched once
for all objects; an interface the recorder does not know (a QueryInterface
to another IID) is not followed.

## Object ids and determinism

Ids follow creation order, not addresses: the heap differs between runs
(oracle.md § Noise map), so a freed object's address is reused by a
different later object in different runs. When `Release` returns 0 the
recorder forgets the object **and every interface obtained from it by
QueryInterface** (a group): in Wine the `IDirect3DTexture2` of a surface
shares the surface's reference count and dies with it.

✅ 2026-10-25, probe, every step, two runs in parallel slots: the two
records are identical (345 111 lines, 304 objects), and both runs equal
the probe baseline (the recorder changes nothing the masked trace sees).
Before the groups: two runs diverged at step 1630 (a texture's id
reused), with or without forgetting the released surface alone.
