# The readable layer (D15, owner 2026-11-07)

Binding with rules.md « Readable layer ». Goal: the routines that decide the
PS Vita's speed exist as readable, typed, testable C, and the ones that can
leave core 0 are movable, without losing the parity the lifted code gives.

## 1. Three tiers

| Tier | Where | What | Readable | Reference |
|---|---|---|---|---|
| Lifted | `generated/` (ignored) | every function, pcrecomp's output | no, never | the target |
| Shim | `src/hle/<module>_hle.c` | D13's contract: args from the guest stack/registers, frame slots, flags, x87 window, registers as the lifted code leaves them; calls the kernel | no (ABI by design) | the lifted function (`GAMEHLE=check`) |
| Kernel | `src/game/*.c` | what the routine computes, on typed structs | yes | its shim's check |

A routine without a kernel is a shim only (today's 33): it stays as it is until
it is worth a kernel. A kernel is never reached except through its shim.

## 2. What a kernel looks like

- Signature in the game's terms: `const tri_t *terrain_find_tri(const node_t *node, const vec3 *p)`, not `(void)` reading `g_esp`.
- Types from `types.h`. Guest pointers inside a struct are `u32` guest addresses
  (the guest has 32-bit addresses; the host may be 64-bit and the Vita's guest
  memory is not at the guest's addresses): read them with `GP(T, addr)` (one
  macro, `ADDR()` underneath). A kernel never stores a host pointer in guest memory.
- No `g_*` machine variable, no `MEM32`, no `RECOMP_*`, no x87 helper. Floating
  point as the shim's contract needs it (`double` rounded at each store where the
  lifted code does: rules.md « Floating point »); if the kernel must do the
  x87's operations in a given order to get the same bits, it says so in a comment,
  once, at that line.
- Pure when it can be: inputs by value or `const`, one output struct. Writes to
  the guest only through the pointers it is given. A kernel that cannot be pure
  says what it reads and writes in its header (this is the read/write set of
  rules.md « Readable layer » 7a).
- Header comment: entry address and module, one line of what it computes, the
  spec page (`docs/game/hle/`), registry key.

## 3. What a shim looks like after

```c
/* exe:0x478390 — registry exe_478390 */
static int hle_478390(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR) return 0;
    const node_t *node = GP(node_t, MEM32(sp + 4));
    const vec3   *p    = GP(vec3,   MEM32(sp + 8));
    const tri_t  *hit  = terrain_find_tri(node, p);     /* the kernel */
    hle_abi_478390(sp, hit);   /* frame slots, flags, x87 zeroing: kept as today */
    return 1;
}
```

The ABI part stays ugly and is isolated in `hle_abi_*`: what the lifted code
leaves in its frame and flags for the caller to (possibly) read. When the
`GAMEHLE=check` build shows a given slot is never read, dropping it is a
fast-inaccuracy decision (rules.md), not a cleanup.

## 4. Names and types (rule 13 applies)

- `analysis/<module>/structs.toml`: `[[struct]] name, size, proof` and
  `[[field]] offset, type, name, proof`. ✅ only, each with its proof (the xref,
  the trace, the check). 🔶 and ❓ stay in `study/`.
- `analysis/<module>/symbols.toml` holds function names (17 for the exe on
  2026-11-07, of 3 442 functions; the 33 Game HLE routines named 2026-11-09,
  owner): a kernel's function gets its name there first.
- Names are ours, for what the code does (symbols.toml's header); words in full
  (`triangle`, `matrix`, not `tri`, `mtx`; owner 2026-11-09). sr2-patcher's code
  in the target is named `patcher_*` (owner 2026-11-09).

### 4a. Naming data from proof (owner, 2026-11-09: « the variable a is the speed »)

A field of a guest struct or a global gets a name in `analysis/` only with a
proof of what it is, of one of these kinds, written in its `proof`:

1. **By computation.** It is written by a routine whose spec is proved by its
   check (§7), and the spec says what the value is: 0x477700's output is a unit
   normal because that is what the checked computation produces. The name says
   no more than the spec.
2. **By correlation in a trace.** A trace of the target under the oracle (or of
   the exact build, which equals it) over a replay shows a relation that holds
   at every step, stated as a formula with its tolerance: the field equals
   |Δ position| × 60 within 1e-4 over SALU's 10 335 steps; it equals the
   speedometer's digits; it is the lap time where the header's times are.
   Sweep past the expected case (rules.md « Sweep test parameters »): other
   cars, other courses, a standing start.
3. **By intervention.** The test hook writes the field under the oracle and the
   predicted effect follows (0 stops the car; a value shows on the HUD), with
   the run named. The strongest proof; it changes the run, so it is never part
   of a baseline.
4. **Second-hand** (sr2-patcher's notes, study/reference/): a lead (🔶) until
   one of 1-3 confirms it on the target.

The name carries only what is proved: `speed` while the unit is open, `speed_kmh`
once the unit is shown (kind 2 against the speedometer, say); an open part is a
❓ in `study/questions.md`, not a word in the name. A kernel's own locals and
arguments are our code and are named from the spec freely; a field read from
guest memory takes its `analysis/` name, or stays an offset (`f_1c`) until it
has one. Kind 2 wants a small tool that checks a relation over a trace (to
write when the first field needs it, rules.md « Working practice »).
- `tools/structs/gen_types.py` → `src/game/types.h` with
  `_Static_assert(offsetof(T, f) == 0x..)` for every field. CI regenerates and diffs.

## 5. Order of work

1. Registry and generator (§6): makes the existing 33 visible, changes no behaviour.
   **Done 2026-11-09** (with `src/hle/` split by subsystem and the specs in
   `docs/game/hle/`).
2. Structs of the objects the shims already touch (the node, triangle, vertex,
   matrix at `0x54de20`, the car, the scene list): the offsets are already in
   `src/hle/` comments and `docs/game/`.
   **Started 2026-11-09**: `analysis/exe/structs.toml` holds ground_vertex,
   ground_triangle, ground_node and affine_matrix (proofs by computation from
   the terrain and matrix shims); `types.h` generated, compiled by the unit test
   `types`. Next: the car, the scene list, when a kernel needs them.
3. Kernels, leaves first: `0x479990` (point through the matrix), `0x4797b0`,
   `0x479850`, `0x4798f0` (rotations), `0x477700` (normal), then `0x478390`
   and `0x4785a0` (the triangle walk), then their callers.
4. The AI: first identified (`study/questions.md` #4: `0x404e1c`, `0x4063b0`,
   `0x414963` are 🔶, RNG consumers), measured (hot probe: own time per step
   with opponents; the console is the judge, not the PC), and only then
   written. If it is small in the console's profile, it stays as it is.

## 6. The registry

`analysis/hle/registry.toml`, one `[[routine]]` per shim (its header says
each field; filled 2026-11-09, 33 routines):

```toml
[[routine]]
key      = "exe_478390"
va       = 0x478390
module   = "exe"
origin   = "game"                       # or "patcher": sr2-patcher's code, counted too
file     = "exe/terrain.c"              # the shim, under src/hle/
spec     = "exe/terrain.md"             # what it computes, under docs/game/hle/
name     = ""                           # its symbols.toml name once promoted
what     = "the node's first triangle holding a point on the x/z plane, or 0"
inlines  = [0x478350]                   # callees folded in, not counted
kernel   = ""                           # src/game file:function, "" = shim only
core     = 0
core_why = "eax the triangle found, read by the caller at once"
declines = "first stack word is not a guest return address"
check    = "probe 8 192, arcade >262 144, SALU >131 072 calls: 0 declined, 0 differ (2026-11-03)"
weight   = "28.75 % of a race (2026-11-02, before PCR-32)"   # measured cost, console
gain     = "ARM static: 1 878 instructions ... -> 256"         # measured gain
```

Only measured or checked values go in `check`, `weight` and `gain` (rule 13);
estimates stay in the spec pages. `[[outside]]` lists a module table's entries
that are not Game HLE (D14's `bg_63b030`).

`tools/hle/gen_registry.py` writes `SR2_HLE_LIST(va)` in `game_hle.h` (each
module's addresses), the routines' table of `src/hle/README.md` (one short line
per routine with its shim and spec) with the « N of 80 » count, and the « Which
core » table, between generated markers; it checks every module's `hle_table`
against the registry (each entry a routine or `[[outside]]`, each routine's
function defined in its `file`). `--check` in CI (`.github/workflows/ci.yml`).

## 7. Done means

A kernel is done when: its shim passes `GAMEHLE=check` with 0 differ on the
scenarios its routine runs in (`arcade`, `SALU`; `champ10_1` for the
championship's code); `GAMEHLE=1` traces and shots equal the exact build's on
probe, menus, arcade, SALU; gate 1 24/24; its registry line is updated; the
Vita is measured when the routine is on the console's hot list (a kernel that
makes the game slower is reverted, as a shim is: rules.md « Game HLE »).
