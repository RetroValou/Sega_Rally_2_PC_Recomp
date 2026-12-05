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

A routine without a kernel is a shim only; it stays so until it is worth a
kernel. A kernel is never reached except through its shim.

## 2. What a kernel looks like

- Signature in the game's terms: `vec3f matrix_transform_point(const
  affine_matrix *M, float x, float y, float z)`, not `(void)` reading `g_esp`.
- Types from `types.h` (generated) and `game.h`. A guest pointer inside a struct
  is a 32-bit guest address (`gaddr`); the shim turns an address into a typed
  pointer with `GP(T, addr)`. A kernel never stores a host pointer in guest memory.
- No `g_*` machine variable, no `MEM32`, no `RECOMP_*`, no x87 helper. Floating
  point in `double`, rounded to float where the target stores (rules.md
  « Floating point »); where the order of operations decides the last bit, one
  comment says so.
- Pure when it can be; otherwise its header says what it reads and writes (the
  read/write set of rules.md « Readable layer » 7a).
- Header comment: module and address, its name, the registry key.

## 3. What a shim looks like after

`src/hle/exe/matrix.c`: the shim reads the arguments, calls the kernel and
leaves registers, flags, frame slots and the x87 window as the lifted code
does. That part stays as it is: dropping a slot no caller reads is a
fast-inaccuracy decision, not a cleanup.

## 4. Names and types (rule 13 applies)

- `analysis/<module>/structs.toml`: `[[struct]] name, size, proof` and
  `[[field]] offset, type, name, proof`. ✅ only, each with its proof (the xref,
  the trace, the check). 🔶 and ❓ stay in `study/`.
- `analysis/<module>/symbols.toml` holds function names: a kernel's function
  gets its name there first.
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

`tools/structs/gen_types.py` writes `src/game/types.h` from the structs, with
`offsetof` and `sizeof` asserts (`--check` in CI, compiled by the unit test `types`).
It also writes `src/game/globals.h`: a constant per named data address of
`symbols.toml` (`G_SCENE_LIST_COUNT`...), which the shims use instead of the
number. An address, not a variable: the value stays in guest memory, where the
lifted code reads and writes it (a host copy would go stale); `MEM32` of a
constant is one load, as a C global would be.

## 5. Order of work

1. Registry and generator (§6). Done 2026-11-09.
2. Structs of the objects the shims touch. Started 2026-11-09 (the ground's
   vertex, triangle and node, the matrix); the car and the scene list when a
   kernel needs them.
3. Kernels, leaves first: the matrix (`0x479990` and the rotations, started
   2026-11-09), `0x477700` (normal), then `0x478390` and `0x4785a0` (the
   triangle walk), then their callers.
4. The AI: first identified (`study/questions.md` #4: `0x404e1c`, `0x4063b0`,
   `0x414963` are 🔶, RNG consumers), measured (hot probe: own time per step
   with opponents; the console is the judge, not the PC), and only then
   written. If it is small in the console's profile, it stays as it is.

## 6. The registry

`analysis/hle/registry.toml`, one `[[routine]]` per shim; its header says each
field. Only measured or checked values go in `check`, `weight` and `gain` (rule
13). `tools/hle/gen_registry.py` generates `game_hle.h`'s address lists and the
tables of `src/hle/README.md`, and checks each module's `hle_table` against the
registry (`--check` in CI).

## 7. Done means

A kernel is done when: its shim passes `GAMEHLE=check` with 0 differ on the
scenarios its routine runs in (`arcade`, `SALU`; `champ10_1` for the
championship's code); `GAMEHLE=1` traces and shots equal the exact build's on
probe, menus, arcade, SALU; gate 1 24/24; its registry line is updated; the
Vita is measured when the routine is on the console's hot list (a kernel that
makes the game slower is reverted, as a shim is: rules.md « Game HLE »).
