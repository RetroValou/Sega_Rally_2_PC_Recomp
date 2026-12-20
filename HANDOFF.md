# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md` (the sessions' narrative and every
older state of this file, the last moved 2026-11-29); session detail: `study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, its default patches but the
exclusions of `manifest/raw-comparison.toml`, no diagnostic) for **the same
behaviour** as that game under Wine; portable output; Linux first, then the
PS Vita. The lifted C is not readable; the readable layer (D15) is
hand-written beside it. Decisions (docs/design.md): D1, D8, D9 (pcrecomp,
with our patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` +
libm), D12 (relocated addresses as `BASE_<module> + offset`), D13 (Game
HLE), D14 (graphics that give up authenticity), D15 (the readable layer).
The network waits for M7 (owner, 2026-10-25; rules.md #14).

## The Nintendo Switch (2026-12-06, branch `switch-port`)

- Owner: the next goal is the Switch; the fast build is the target, as on the Vita (design D16).
  `platform/switch` (libnx, Mesa through EGL, glad; devkitPro a prerequisite like VitaSDK) builds
  `build/switch/sr2.nro` with `make -C platform/switch -j4` (FAST=1 ENHANCED=1 by default, the Vita's
  distances). **Never run yet**: no console or emulator here; the owner's first try decides (README:
  game in `sdmc:/switch/sr2/`, the app started as a title, or `nxlink -s` for the log).
- Found: GCC 16.1 for AArch64 crashes on arithmetic on pcrecomp's aligned(1) values as a call's argument
  (src/hle/hle_common.h works around it for our HLE code); `hle_neon_exact` is 1 on AArch64; PCR-48
  (the Vita's win32hle exceptions also for the Switch, `UTIME_OMIT`); `pread`/`futimens` in
  platform/switch/system/posix.c. Detail: study/log/2026-12-06.md. Next: TODO.md « M6 » Switch list.
- Later (owner): the « diag enhanced » bench app (`PROF=1 BENCH=1`, `build/switch_diag_enh/sr2_diag_enh.nro`, the
  Vita's bench pack champ10_1 in `sdmc:/switch/sr2/port/bench/`) and the console's resolution chosen at start
  (1920x1080 docked, 1280x720 handheld: platform/switch/system/resolution.c). Both apps and the game folder
  (`prepare_game.py` into build/switch_game) copied to the console's SD over MTP.
- Later (owner, after a first run on the console): A confirms (right), B back; R/ZR accelerate, L/ZL
  brake; the Vita's start screen (screens/ui.cpp) and every drawing program made at each start with its
  bar: devkitPro's Mesa has no shader cache (the slow loadings, 🔶 not measured yet); msaa by EGL.
- The system's keyboard for a replay's name (platform/switch/screens/swkbd.c, the Vita's ime.c on libnx's swkbd).
- First run on the console (diag, champ10_1 handheld): plays to the end, 4.6 ms a frame mean, p99 8.7 ms. The lit
  programs took 1.1-1.3 s to link and stalled 4-10 s each (Mesa unrolled the 32-light loop): loop bounded by the
  count on the Switch, every program drawn once at start (study/log/2026-12-06.md).
- The shaders' bar reads « Compiling shaders, please wait... » only (owner).
- Second console bench, distances at 200 %: no stall left (lit programs 56-71 ms), 4.3 ms a frame mean, p99 9.4 ms:
  it holds, handheld.
- Distances 300 % by default on the Switch (bench: 4.54 ms a frame, p99 9.7). The picture follows the dock live:
  the game at 1280x720, drawn at 1920x1080 docked (platform/gl render size, weak gl_host_render_size; the window
  remade on the render thread). Not seen on the console yet.
- Docked on the console (started docked): the picture small in the bottom-left corner, though every size logged
  1920x1080. 🔶 Taken for EGL's surface size staying 1280x720 over 1920x1080 buffers: gl_host_size now gives
  the window's size as made, and sr2.log's `[hal] ... EGL surface WxH, nwindow WxH` line says. Mesa has no 4x
  multisampled window: the start no longer remakes the context for it each time. Not seen on the console yet.
- Owner: are the enhancements all in on the Switch? Read through: the nine of the start screen reach the game
  (sr2_nx_option → graphics.txt), and sr2.log shows each one at work (distances 300 %, cars, course, mipmaps,
  bias -1.5, anisotropy 16x, obj_view, smooth catch-up, navi_hold) but the antialiasing: it was asked of the
  window and Mesa has none, so none at all. Now a multisampled framebuffer object in platform/gl
  (gl_host_fbo_samples, weak 0 elsewhere: Linux and the Vita compile and draw as before), resolved before the
  present's blit and the read back. Not seen on the console yet; its cost not measured (docked 1080p 4x).
- Two players on the Switch (owner): pads No1 (+ handheld) and No2 read apart, Xbox pads 0 and 1; one Joy-Con
  sideways detected (its style, or JoyDual with one half connected) and its buttons turned; no controller
  screen in the game (owner chose the system's HOME → Controllers). Log off in the release once the console
  tests are done (owner; TODO 4e). Not seen on the console yet.
- Owner, on the console: the sideways Joy-Con's stick was not turned (HID gives it as held upright): turned here by
  default now (`joy_rotate`, default 1).
- Console log of that run (handheld): `EGL surface 0x0` (eglQuerySurface gives nothing on devkitPro's Mesa), so
  gl_host_size had fallen back to 1280x720 always: the docked corner explained; the window's size as made is
  used since 5c3ad52. msaa 4x through the framebuffer object made; players 1 and 2 each a Joy-Con sideways,
  the game's XInput saw 2 pads.
- Owner: msaa 4x (the multisampled object) made the game slow. FXAA now (platform/gl FXAA_FS, a pass of the
  present on the race's frames, gl_host_post_aa), `msaa=1`, the Switch's default; Off, FXAA, MSAA 2x, 4x on
  the start screen. Shader compiled on the PC's Mesa (GLSL 1.20); not seen on the console. Why the Vita holds
  4x: its GPU resolves the samples on chip, tile by tile; here they go through memory (4x the colour and
  depth, then a resolve), at up to 4x the pixels.
- Owner: « tu es sûr que le filtre anisotrope marche ? et mipmap ? ». In the console's logs: mipmaps trilinear,
  bias -1.5, the extension found (16x) and set on; the same code as Linux, whose shots showed both. Not shown
  yet that textures get levels on the Switch: sr2.log now counts them (« after 1800 pictures: N textures given
  mipmaps (GL error), anisotropy set M times ») and the first GL error after each.
- Owner: « prépare la doc pour la switch » in HOW_TO_PLAY.md: the guide now covers both consoles (step 1 shared;
  the Switch's copy, start through a game held R, the start screen, the dock, controls with the sideways
  Joy-Con, two players through HOME → Controllers, the keyboard, the save, options.txt). README.md and the
  Switch README point to it. What it says of the split screen, resolution=1080 and FXAA is not seen on the
  console yet.
- Owner: does the Vita still build? `build_vita.py --release --fast-inaccuracy --no-setup` on switch-port
  (2026-12-06): built, build/vita_pkg/sr2.vpk 18 781 964 bytes; only the 4 LTO memmove warnings of the lifted
  code that the earlier release logs have too. Not run on the Vita.
- Owner: the NRO's icon from an uncommitted folder, as the Vita's logo/: `platform/switch/logo/` (only its
  `.gitkeep` tracked), `icon.jpg|jpeg|png` made a 256x256 baseline JPEG by ImageMagick and given to elf2nro;
  none: libnx's default. Checked on the host (a 300x200 PNG → 256x256 non-interlaced JPEG; no image → the
  default in `make -n`); not seen in the Homebrew Menu yet.
- Owner: a sideways Joy-Con did nothing on the start screen: it reads both players through sr2_nx_pad_read
  now, the game's own reading (hal_switch.c).
- Every change to shared code is under `__SWITCH__` or `__aarch64__` (but gfx_gl.c's render size, the game's own elsewhere) (Linux and the Vita compile as
  before), but `stamp.sh`, moved to platform/common (the Vita's Makefile reads it there).

## State (2026-11-30)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita), its speed in the fast build. Other platforms and the portable mode not started |
| M7 | network: not before M6 |

- **Checks**: the exact native build equals every baseline. A fast-build change is checked on probe,
  menus, arcade, arcade_v2, SALU (traces, shots, gate 1) and champ10_1 against the fast baselines
  `traces/cn_*` (or the step before, named in its commit), the special course
  (tests/oracle/scenarios/study/special_shots.txt) for the scenery; Game HLE routines by `GAMEHLE=check`.
  Last: 2026-11-30 night, traces/rmx_* (fast, vis_box / vis_occ / draw_limit and the comparison path removed:
  all six traces and shots equal to vdx_*). Before: traces/vdx_* (fast, build/linux_vd, `vis_direct`: all six traces and shots equal to
  bx_* with wx_c2=0, gate 1 met by SALU's trace; vis_defer_verify 0 missed, traces/vdx_ver_*). Before:
  2026-11-30, traces/bx_* (vis_box; with wx_c2=1 the RNG parts where it snows or rains).
- **Build flags**: `--fast-inaccuracy` (speed paths, D14; may change the RNG's draws, rules.md, owner 2026-11-30), `--corrected` (the original's bug fixes, on by
  default), `GAMEHLE=1` / `check`; on the Vita `scripts/build_vita.py --release|--diagnostics
  [--enhanced] [--bench] [--fast-inaccuracy]`.
- **pcrecomp**: 44 local patches (patches/modification_pc_recomp.md; PCR-43 withdrawn), PCR-45 the last.
- **The fast build's draw chain today** (docs/graphics-flow.html, study/draw-chain-review.md; every
  option in options.txt, 1 by default unless said):
  - the scenery's compact cache `scene_cache` (src/hle/exe/objects.c sc_*: an item's frozen draws sent
    from a ~100-byte record, checked once a freeze generation; off by itself for 16 frames when futile);
  - the course drawn natively `course_native` (4a: a cached node is not appended by 0x47c050, its lamps
    chosen and, a fade on, its fade routine run at the take), sent as one render-thread job a pass (4b,
    src/dx6/d3d/skip.c « the course's job »), its vertices in one GPU arena `course_vbo`, `course_kb`
    16384 (4c, platform/gl/gfx_gl/static.c);
  - the colour fades blended by the GPU `fade_gpu` (F1: both colour sets in the vertex, t in the state),
    the lit faded copies refaded every 1/16 of t `fade_lit_step`, the faded course nodes native (F2);
  - the snow and rain's update on core 2 `wx_c2` (its own RNG; neutral on the console). `vis_box`,
    `vis_occ` and the draw limit (`draw_limit`, `draw_max`) were removed on 2026-11-30 night (owner: the
    console measured them slower, run141-142; their code: git history before this change, the files
    src/dx6/d3d/cull.c and occ.c; performance-facts §4z17-§4z18);
  - the scene list (the cars' wheel marks) read by core 2 itself (`vis_direct`, 2026-11-30, no option): core 0 copies
    its verdicts and tests only the entries the list gained or exe 0x4527c0 rewrote (its [[outside]]
    notice), no per-entry compare (MGameGL/cull.md, performance-facts §4z18; console run144: −0.43 ms a
    frame, over 16.67 ms 3.8 → 2.1 %);
  - before them (still on): the freeze and its shortcut `fz_short`, `vis_defer`,
    `grid_fast`, `defer_texgen`, `sec_pretest`, `draw_far_scan`, the held sort by 8-byte keys,
    `static_vbo`, the lighting deferred and made by the GPU (`defer_light`, `light_shader=1`).
- **The console now** (champ10_1 bench, enhanced diagnostics, performance-facts §4z18, run144, vis_box /
  vis_occ / draw_limit / wx_c2 off): **11.04 ms a frame, 2.1 % of frames over 16.67 ms**, 0.70 % over 20 ms
  (run130: 11.69 ms, 4.47 %; before the course work, run125: 12.51 ms, 7.91 %). Left heavy: Riviera's fading frames (17.4 % slow), the podium (Champagn, 50 % in
  its fades, 8 % else). Frames without a fade in snow, Riviera and the podium were +0.1 to +0.5 ms since
  4a: placement 🔶 (the layout not regenerated: memory « Vita code layout »).
- **Next** (TODO.md, in order): item 0 closed (the sphere tests; what gained and what not:
  performance-facts §4z18); then the code layout regenerated (1), the plan's rest (2: 4d the lit course
  nodes, the effects' own RNG on core 2, the trails in NEON), the code simplified (3). A step back on the
  slow frames (performance-facts §4z19): ~90 % are in race 4, mostly its game step (~6 ms instead of 3,
  then two steps a frame while it catches up), then its heaviest draws. Hot probe run145 + the PC's
  per-flow count: race 4's heavy frames are 278 « other » draws of 364 (outside the scene's pass), a
  quarter wholly outside the view (§4z19). No lifted routine left worth a Game HLE in race 4 (the heaviest
  0.7 %). **Corrected 2026-12-03**: those heavy frames were the podium (Champagn); in Riviera the « other »
  draws are ~49 a frame, ~8 outside the view (~0.12 ms): not the lever (§4z19 « Correction », traces/hoc_r4).
  The weather grid's placement now runs in wx_c2's core-2 job (`grid_c2`, traces/gc*_: traces and shots
  equal, gate 1). Race 4's « heavy step » stretches are in fact ~300-draw views (draw 12-13 ms on core 0,
  core 1 14-18 ms) that push the game into two steps a frame (30 Hz): §4z19. Next: those views' draw
  cost (TODO 1b: d3d_draw's per-draw cost, the owner's yes first), the sprites' cull off core 0.
  The draw bench now captures the course's job and kept draws (format 2) and reports core 1's time;
  race 4's capture traces/dcap_r4. Console run 1 (traces/vita_card_2026-12-03/drawbench_r4): core 0 in
  src/dx6 2.7-3.9 ms a frame (d3d_draw 10-16 us a draw): ~30 % of the draw phase, ~1 ms to gain at best;
  core 1 the wall (its figure held the swap: fixed). Run 2 (traces/vita_card_2026-12-03/drawbench_r4b):
  core 1 12.7 ms a frame (p90 16.1) with core 0 game-like, draw_run ~64 µs a draw (§4z20). Next session:
  TODO 1b, a third bench run splitting draw_exec.
  **2026-12-04**: the split is in (`c1split=2`, study/vita_drawbench/README.md: our draw_exec, the backend's
  batching, vitaGL's state calls, the draw call by client arrays or GPU buffers, uploads; exclusive times
  by a stack of regions, platform/gl/gfx_thread.c sr2_ds_push/pop, SR2_DRAWBENCH builds only). PC replay of
  traces/dcap_r4 (Mesa, not the console's figures): jobs equal on 137 of 157 frames as before, the split
  adds ~1.5 % to draw_run; there the draw call is ~70 % of core 1's draws. Package
  build/vita_pkg/sr2_drawbench.vpk c16f3f3c (the 64-bit clock too) with the plan
  traces/dcap_r4/card_drawbench3.txt, for the owner to run.
- **2026-12-04, folding and the effects on core 2** (owner: « fini toutes ces tâches », no
  staggered updates for now; performance-facts §4z21):
  - Edges probe (traces/ed2_champ10_1): ~560 calls a frame from native routines into lifted code,
    0.58 ms of callees on the console. Folded:
    - 22 trivial exe functions (`triv_exe`, docs/game/hle/exe/trivial.md);
    - the sort 0x47b810 into 0x47b610;
    - MGInput's source loop (0x10008630) and the patcher's other codes (0x100056c0). Before, nearly
      all of these calls were declined. The check now gives 0 declined and 0 differ (SALU 962 470 +
      1 925 021 calls).
  - `strip_c2` (particles.md): the particles' strips built on core 2 for the whole pass, core 0
    takes each result. Exact by construction: with fx_rng=0, arcade, SALU and champ10_1 traces and
    shots are identical to gc0 (traces/vb_*, 0 calls left on core 0).
  - `fx_rng`: the particles' own generator. The RNG parts from the target at step ~1600 (arcade 1605,
    champ10_1 1624, SALU 2053). Gate 1 24/24, the same last frames (traces/vc_*). With fx_rng,
    `f8_force=1` leaves the trace identical (traces/vd_arcade), so the particles' state no longer
    reaches the logic.
  - All folds with fx_rng=0 strip_c2=0: probe, menus, arcade, arcade_v2, SALU and champ10_1 traces and
    shots identical to gc0 (traces/va_*).
  - **Found wrong on the way**: 0x41f050 was first folded as `eax = i`; it is in fact
    `[ecx + 4 i + 0x280]`. Its caller 0x449db0 is trace-only in the check, so only the shots showed it
    (the tyre marks in the snow).
  - Options for runs go through `run.py --env SR2_OPT_X=v`. The shell's environment does not reach
    the game (run.py fixes it), so a first independence run with SR2_OPT_F8_FORCE in the shell tested
    nothing.
  - Console gain: TODO 1.e.
- **Closed by the owner (2026-12-04)**: the popping at 500 %, draw_far's whole-course value and the sky's
  pops (resolved); the release crash and question #30 (not seen again). Their text: study/findings.md
  « Finished TODO items (2026-12-04) ».


- **Correction: the co-driver's turn sign held** (2026-12-05, owner): exe 0x431860 hooked under
  `--corrected` (src/hle/exe/navi.c, docs/game/hle/exe/navi.md); the sign kept `navi_hold` draws (40; 60 at first, the owner found it a little long)
  after its word. Lockstep traces and shots equal (traces/navi2_on, navi2_off, arcade to 9000); real time,
  a shot every 6 steps over 1 800: 54 shots with the sign against 5 (traces/navi4_real, navi5_real_off).
  On the card (navi_hold 40, distances 140/150; graphics.txt set to them): ux0:sr2.vpk 3cbea325, and the analysis package
  ux0:sr2_diag_enh.vpk f82782bf (`--diagnostics --enhanced --bench`, champ10_1) to measure fz_lit_early.
  The player's save on the card is the owner's own again (dc969ad2, 2026-12-05); the complete one as played: build/vita_save_before_personal_2026-12-05.DAT.

- **`fz_lit_early`** (2026-12-05, course 1's heavy frames): lit meshes frozen at their 3rd draw and
  watched until their 30th; PC champ10_1 core 0 copies 54.8 → 52.0 KB a frame, course 1's heavy stretch
  62.8 → 56.8 (performance-facts « fz_lit_early »). Not yet measured on the console. Checks: traces/fld1_*
  equal to szk_* / rmx_* but probe, whose RNG parts from rmx_probe at step 2287 with the change off too
  (traces/fld0_probe; the co-driver correction off, fldn_probe, the same): an older fast-build change.

- **The Vita's enhanced distances (owner, 2026-12-05)**: draw_far and view_far 140 %, course_lod and lod_far
  150 % (SR2_ENH_DIST 140, SR2_ENH_DETAIL 150, platform/vita/Makefile); the PC keeps 500.

- **Cleanup (owner, 2026-12-05: « retire toutes les options de code non nécessaires »)**. Scope chosen by
  the owner: the abandoned experiments and the study statistics go; the verifiers (`*_verify`, `fz_check`),
  the console's measurement (PROF, WORK, the bench, the hot probe), the enhancements, the corrections,
  `GAMEHLE=check` and the speed paths on by default stay. Removed (their code: git history before this
  commit; their findings stay in docs/game and performance-facts, marked « removed 2026-12-05 »):
  - experiments: `run_vbo` (static.c runs), the scene skip study (skip.c's record/replay, `scene_lit_stat`),
    the freeze audit build (`AUDIT=1`, `--freeze-audit`, platform/vita/measure/record.c, `record_keys`),
    `draw_guard`, `fz_new_max`, `e30_force`, `f8_force`, `autosave_copy`, `quads_nocount`, `strip_probe`;
    the environment switches SR2_FZ_HIDE, SR2_FZ_LOG, SR2_TEX_LOG, SR2_LOCKLOG, SR2_GATE_SPIN, SR2_VSTAT (vstat.c);
  - study builds: SCENETAG (scenetag.c), OCCSTAT (occstat.c), cullstat (cullstat.c, the hot probe's
    « other draws »), WSET (wset.c), LIGHTPROOF (lightproof.c), HLESTAT, the hot probe's EDGES and FX
    (`build_hotprobe.py --edges/--fx`, tools/lifter/probe_effects.py); `cullframe_all.txt`, a run log
    committed by mistake at the root (copy in build/).
  - Kept on purpose: DRAWCAP and the draw bench (rule « d3d_draw work »: any d3d_draw change is tried
    there first), `c1split` and `work_laps` (the bench's own measures).
  - Checks (fast build FAST=1 GAMEHLE=1 ENHANCED=1 WORK=1): traces/cln_* probe, menus, arcade, arcade_v2,
    SALU, champ10_1 equal to fld1_* (traces and shots); gate 1 on cln_replay_salu. Exact build: traces/clx_*
    probe, menus, arcade, SALU match the committed baselines, gate 1 met by both builds. Unit tests, gen_registry, gen_types, check_paths pass.
- **Before going public (owner, 2026-12-05)**: THIRD_PARTY.md says what each built game links and whose
  notice goes with it (pcrecomp's runtime, SDL3; on the Vita vitaGL, vitaShaRK, SceShaccCgExt, math-neon,
  ImGui), the pcrecomp patch count (46), vulture, the Python packages unpinned. rules.md's « among the 200 »
  of the frame gate → 500; the two experiment patches in study/patches/; CMakeLists.txt says it builds the
  unit tests only. The owner judged the rest of the review (game-derived lines, disclaimer, branches)
  acceptable as it is.
- **Lights flickering at the barriers at a start** (owner, 2026-12-05): seen in Classic too, taken as the base
  game's; nothing done. PC lockstep showed nothing (study/log/2026-12-05.md).
- **README (owner, 2026-12-05)**: says under its opening paragraph that the project was vibecoded with
  Claude Code (agents directed and tested by the owner, under rules.md).
- **Players' and builders' guides (owner, 2026-12-05)**: docs/building.md (fresh clone to the Linux game
  and the .vpk), HOW_TO_PLAY.md at the root (from the discs to the console, for players: prepare_game.py,
  ux0:data/sr2/, libshacccg.suprx with SharkF00D, VitaShell). The Vita app now says on screen when the
  game's files or the shader compiler are missing (platform/vita/screens/notice.c: the frame buffer
  written directly, our own 5x7 font) instead of closing silently. `lang` added to the options template.
  **Fresh install checked (2026-12-05)**: a new clone in the scratchpad, `setup.py --yes --only
  system,venv,sr2-patcher,sdl3,pcrecomp,game` (10 s), `build.py -j 6`: it failed, platform/linux/Makefile
  read SDL3's pkg-config flags before building SDL3 (`:=`), so hal_sdl3.c found no SDL3/SDL.h. Fixed
  (`=` and the SDL3 build an order-only prerequisite); then lift + build 5 min, probe matches its
  baseline (traces/frsh_probe); `build_vita.py --release --enhanced` there, vitaGL fetched and built too: 15 min,
  sr2.vpk made. prepare_game.py copied alone: 4.5 s, every check ok.
  **Open, the owner's decision**: the .vpk holds the lifted game code (rules.md #8; platform/vita/README
  « never published »): handing it to players is not done and no package is made for it.

## On the card (2026-11-30 night)

- **To install (2026-12-05, second)**: `build/vita_pkg/sr2.vpk` c0585c1b copied over ux0:sr2.vpk (install it
  with VitaShell); then (owner) options.txt removed: the release on its defaults, the start writing the commented
  template (the file before: build/vita_options_before_clear.txt, run M's options).
  The player's files put back (owner): run M's bench had left its own SR2_SAVE.DAT, SR2.CFG, SR2.DSP, MPDATA
  in place (port/bench/swapped.txt still there: not restored at its end), so the release played on the
  bench's save; the `.play` copies renamed back, the bench's set kept in build/vita_card_bench_files_2026-12-05/.
- Course 1's slow frames (owner's question, 2026-12-05; performance-facts « Course 1's heavy frames »): 29 of
  4 161 in run M, 24 in the jungle's fade stretch (steps 2 220-2 260), core 0's draw with ~300 fades a frame. Adds to 6b007505: options.txt's values checked (a value that is not a number
  gives the default; the options that size memory or index a table brought inside their bounds, said in
  sr2.log: hal_vita.c opt_bounds) and the start screen held to 60 frames a second whatever vsync says.
  The owner saw the release's frame rate wander 59-61: the card's options.txt is run M's, with `vsync=0`
  (the release reads the same file); the `#` before it brings the vsync back.
- **To install (2026-12-05)**: `ux0:sr2.vpk` 6b007505 (the release, `--release --fast-inaccuracy`, the fix
  below on a3ed5e4's code) over db6586d7, which crashed at start: since dab5995 `SR2_GFX_N` was 11 for a
  table of 9, and `sr2_gfx_load` did `strcmp` on a NULL key (four core dumps, all `strcmp` called from
  graphics.c:57; study/log/2026-12-05.md). 8bd14e36 had it too. Not yet started on the console.
- **To install (2026-12-04, second)**: `build/vita_pkg/sr2_diag_enh.vpk` ef5fa207 (07fe012, `--diagnostics
  --enhanced --bench --fast-inaccuracy`) over ux0:sr2_diag_enh.vpk. Three champ10_1 benches, A/B/C, each with
  its options file from traces/vita_card_2026-12-04/plan/ (README.txt there). A is the folds alone (run144's
  options), B adds strip_c2 and fx_rng, C adds wx_c2 and grid_c2 (TODO 1.e).
  Done: A = run146 (the folds −0.20 ms, trace equal to run144), B = run147 (strip_c2 +0.32 ms: core 0
  waits for the job it has just posted; strip_c2 now 0 by default). On the card now: plan/options_C2.txt
  (C without strip_c2), against A. C2 = run148: 10.78 ms, 1.4 % over 16.67 (wx_c2, grid_c2 kept).
- **To install (2026-12-04, third)**: `build/vita_pkg/sr2_diag_enh.vpk` bd041884 (strip_c2 rewritten: the
  job posted from race_frame_draw; order.ld regenerated from traces/lay2_* and a SALU perf profile). Two
  runs on it: D0 = plan/options_D0.txt (strip_c2=0) against C2 (the package: code and layout), then D1 =
  options_D1.txt (strip_c2=1) against D0. Done: D0 = run149, +0.10 ms against C2 (placement; order.ld
  back to b2398b4's). D1 not run.
- **To install (2026-12-04, fourth)**: `build/vita_pkg/sr2_diag_enh.vpk` 628121e0 (strip_c2 second version,
  b2398b4's order.ld) with plan/options_E1.txt (C2's options + strip_c2=1), against C2 (run148). Done: E1 =
  run150 and run151, 10.86 and 10.82 ms against 10.78 (0 waits; race 4's particle stretch −0.06). On the card
  now: plan/options_E0.txt (strip_c2=0 on the same package), the clean A for E1; it decides strip_c2.
  Done: E0 = run152, 10.88 ms: strip_c2 −0.02 to −0.06 over the run, −0.20 in race 4's particle stretch,
  so **strip_c2=1 by default**. D0 = E0: the regenerated layout was neutral (the +0.10 against C2 is
  7ab7a53's code placement 🔶, performance-facts §4z21).
  G1 = run153 (static_min=32): core 1 −0.08 to −0.10 ms, its frames over 16.67 ms 1 080 → 1 035; core 0
  10.80; **static_min=32 by default**. G2 (static_min=16) not run, replaced by H.
- **To install (2026-12-04, fifth)**: `build/vita_pkg/sr2_diag_enh.vpk` 19e09e77 (core 1 split by part in
  the game itself: options.txt `c1split=N` times one list in N, bench.csv r_ds_* columns: our draw code,
  batching, vitaGL state, vitaGL draw calls by client arrays / buffers, uploads, swap, jobs; read with
  study/tools/vita_c1split.py). On the card with plan/options_H.txt (G1's + c1split=2). Run H answers « core
  1: vitaGL or our code? » on every stretch, the podium included. The draw bench c16f3f3c stays optional.
  Done: H = run154: core 1 not GPU-bound (swap 0.2 ms); our draw code ~45 %, vitaGL ~29 % (its client-array
  draws the most), other ~17 %; the split costs 3.2 ms a timed frame (performance-facts §4z21).
- **To install (2026-12-04, sixth)**: `build/vita_pkg/sr2_diag_enh.vpk` 5578e061: draw_exec split into its own
  parts too (generated vertices, fades, frozen check, CPU lighting, matrix products, state set-up and kept
  conversion lookup, vertex conversion), raw times with region counts (r_dn_*) so vita_c1split.py takes the
  clock's in-place cost off. On the card with plan/options_H2.txt (G1's + c1split=4). Done: H2 = run155
  (performance-facts §4z21): course 4's CPU lighting 2.2 ms; the probe's own clock reads ~1.6 ms of core 1.
- **To install (2026-12-04, seventh)**: `build/vita_pkg/sr2_diag_enh.vpk` a70000de, `--release --bench --enhanced
  --fast-inaccuracy` (no probe, LTO; build_vita.py now lets fast_release take --bench), with plan/options_I.txt
  (G1's + vsync=0). Run I: core 0 and core 1 (r_busy_ns) as the player has them, against G1 / H2. Done: I =
  run156: core 0 10.36 ms, core 1 7.46; frames over 16.67 ms on either core 2.1 % (G1 diag 4.7 %).
- **To install (2026-12-04, eighth): runs J**, diag enhanced bench on cd5d361. Package A 53ef4468
  (build/vita_pkg_keep/sr2_diag_enh_A.vpk: b2398b4's order.ld) and B 2d6878d9 (sr2_diag_enh_B.vpk: order.ld
  with the core-1 block, the committed one). J1 = A + plan/options_J1.txt (light_tg=1), J2 = B + options_J2
  (light_tg=1): the core-1 placement; J3 = B + options_J3 (light_tg=0): the texture coordinates in the
  shader. On the card now: A and options_J1. If J2 is slower than J1, order.ld goes back (scratchpad
  order_A.ld = b2398b4's).
- **Runs J done (2026-12-04)**: J2 = run158 (package B, the core-1 order block): core 1 9.67 → **9.47 ms**,
  core 1 over 16.67 ms 1 089 → 943, trace equal to J1's (performance-facts §4z21). order.ld kept. J3 not run.
- **To install (2026-12-04, ninth): runs K**, after J: package C 9c0d96be (build/vita_pkg_keep/sr2_diag_enh_C.vpk,
  core-1 order + copy counters + static_min_lit). K1 = C + plan/options_K1.txt (static_min_lit=32, today's),
  K2 = C + options_K2 (static_min_lit=4: the small GPU-lit frozen meshes in buffers; PC: vitaGL's copies
  168 → 117 KB a frame, shots identical). If K2 wins on core 1 without a swap wait, default 4.
  Done: K1 = run159, K2 = run160: core 1 9.65 → **9.42 ms**, core 1 over 16.67 ms 1 017 → 911, course 3
  9.43 → 9.01, no swap wait; **static_min_lit default 4** (performance-facts §4z21). The card's options.txt
  is K2's.
- **To install (2026-12-04, tenth): runs L** (owner: pistes 1-3). Package E 9afca029
  (build/vita_pkg_keep/sr2_diag_enh_E.vpk; D 85f8259a before it, never run): `light_cull` (the >32-light draws
  lit by the GPU once the lights out of reach are left out, exact), `light_spec` (kinds 6-7 in the shader),
  `fz_src_sizes` (lit sources keyed by size: PC core 0's copies 69 → 55 KB, core 1's 116 → 98 KB a frame),
  the nf_* columns. **On the card now: package E, options.txt = L1 (all three on), options_L0.txt beside it
  (all three off).** Done: L1 = run161, L0 = run162, traces equal: core 1 9.49 → **8.78 ms**, course 4
  11.46 → **9.30**, frames over 16.67 ms on either core 1 016 → **739** (4.2 → 3.1 %); core 0 unchanged
  (performance-facts §4z21). Course 4's heavy frames are now core 0's (168 of 241), the podium's core 1's.
- **To install (2026-12-04, eleventh): run M**, the release bench with today's gains: `--release --bench
  --enhanced --fast-inaccuracy` 547c94b1 (a3ed5e4, build/vita_pkg_keep/sr2_diag_enh_M_547c94b1.vpk) over
  ux0:sr2_diag_enh.vpk, options.txt = plan/options_M.txt (run I's, vsync=0; options_L0/K2 removed from the
  card). Against run I (run156: core 0 10.36, core 1 7.46, 2.1 % over 16.67), per stretch. Player release
  ux0:sr2.vpk = db6586d7 (a3ed5e4); the one before, 8bd14e36 (f40e0e1), kept as
  build/vita_pkg_keep/sr2_f40e0e1_8bd14e36.vpk.
  Done: M = run163, trace equal to I's: core 1 7.46 → **6.29 ms** (course 4 9.70 → 7.04), core 0 10.36 →
  10.27; frames over 16.67 ms on either core 391 → **296** (1.6 → 1.2 %, counted with the double-list frames
  split: a release run's core-1 frame may hold two lists, 20 then 0 ms; performance-facts §4z21). The
  heavy frames left are core 0's in course 4 (131 of 140): the next target is core 0, not core 1.
- `ux0:sr2.vpk` 8bd14e36 (2026-12-04, f40e0e1): the release, `--release --fast-inaccuracy` (strip_c2=1,
  static_min=32 by default). The one before (ca0b59dc) in build/vita_pkg_keep/sr2_ca0b59dc.vpk.
- **To install (2026-12-04)**: `build/vita_pkg/sr2_drawbench.vpk` c16f3f3c over the card's draw bench (2e7e2fab),
  and `traces/dcap_r4/card_drawbench3.txt` as `ux0:data/sr2/port/drawbench/drawbench.txt` (cap.bin and
  cap.bin.tex already there). Results: drawbench_out.txt, drawbench_frames.csv, sr2.log in the same folder.
- `ux0:sr2_diag_enh.vpk` 1f284376 (af8d6f4; 2026-11-30 22:06): the analysis package, `--hotprobe --fast-inaccuracy
  --enhanced --bench` (copy: build/vita_pkg_keep/sr2_diag_enh_hp_1f284376.vpk), to run once on champ10_1 for race
  4's slow frames (TODO item 1; hotprobe.txt is appended to, hotframes.txt the frames over hp_dump_ms 30).
  options.txt cleaned of the removed keys (before: build/vita_options_before_hp.txt).
- Before it, `ux0:sr2_diag_enh.vpk` d261a08d (11cda78): the enhanced diagnostics bench, champ10_1 in
  `ux0:data/sr2/port/bench/`; its last runs run143 (A4) and run144 (V4), copied to traces/vita_card_2026-11-30
  with every run of that day (runs 133-144: performance-facts §4z17-§4z18).
- Built, not on the card: build/vita_pkg/sr2_diag_enh.vpk 883850e2 (dab5995, the removal: a compile check).
- Older packages: build/vita_pkg_keep/; the card's earlier states: study/findings.md « HANDOFF's « On the
  card », 2026-11-30 ».

## What not to re-propose

- **Freezing lit meshes early without a way back** (2026-12-05): frozen at the 3rd draw, meshes lit
  into the shared array 0x118a0600 fail light_still and their sources were banned (+47 KB a frame);
  `fz_lit_retry` puts them back on the 30-draw probation.
- **Checking the co-driver's sign in lockstep** (2026-12-05): with the sound off the sign queue pops
  every 500 ms of GetTickCount, and in lockstep GetTickCount moves 1 ms a read: the head stays 0 and
  no sign is ever drawn (navi_hold 0 and 60 gave the same 2 500 shots). Check it in real time:
  tests/oracle/scenarios/study/arcade_navi.txt.
- **Trusting the Vita Makefile to rebuild after a header change** (2026-12-05): it does not track
  headers; the first rebuild of the graphics fix linked a `ui.o` with the old `SR2_GFX_N`
  (`-Wlto-type-mismatch` warned). Touch the includers.
- **`lit_wide`** (2026-12-04: a frozen mesh lit by the GPU kept in the 48-byte layout in its unlit draws, one
  conversion and buffer for both): with static_min_lit=4 it gains nothing (PC champ10_1 118 against 117 KB a
  frame, course 4 176 against 162) and changes the podium's picture (draw order). Patch in
  study/patches/lit_wide_study.patch; performance-facts §4z21.
- **The adaptive detail** (the distances moved with core 0's load, 2026-11-20 to 11-27, performance-facts
  §4z3-§4z4): removed 2026-11-30 by the owner's choice, replaced by a fixed draw limit (draw_limit,
  draw_max), itself removed that night as slower (§4z17). Its clocks (hal_now_us, hal_thread_cpu_us,
  hal_gfx_times) went with it.
- **Culling at d3d_draw** (vis_box exact on core 0, then vis_box / vis_occ / the limit judged on core 2 and
  read per draw, 2026-11-30, runs 133-142): core 0's per-draw lookup and note cost +0.3 ms a frame for ~7
  draws left out; removed.
- **A trace folder name already used**: `rm -rf traces/<name>` before a run erased 2026-11-28's
  traces/cl_arcade (cited by performance-facts §4z10) on 2026-11-30; redone the same day (same
  command, build/linux_fast_cache2, equal to cn_arcade). Check `ls traces/<prefix>*` first.
- **The draw chain, 2026-11-28/29** (performance-facts §4z10-§4z16, study/draw-chain-review.md):
  - scene_skip's first replay with two large hashed tables (~11 MB) and per-draw checks: +3 % on the
    console, its bookkeeping (+1.06 ms) above what it spared; the compact cache replaced it.
  - `run_vbo` (merged runs of small frozen meshes kept in GPU buffers): no gain, the runs change too
    often; per-section GPU buffers for the course: they would split the merged runs (one arena instead).
  - Raising the freeze's generation at every re-fade of a faded mesh: the cache checked everything
    again every frame (876 k times); only a mesh newly faded raises it now.
  - `vis_trust` keyed by the model alone: the car's ground marks moved a frame (keyed by model and x).
  - (2026-11-30) leaving out objects whose sphere covers under 1 px: the callers of 0x10003e30 pass radii far
    smaller than their models (posts, people vanished: traces/px1_*); the course's spheres are never that small.
  - (2026-11-30) a hidden test at the course's sections (vis_occ's 80 x 60 depth): 0.02-0.13 sections a
    frame hidden (traces/so_*); not worth core 2's work.
  - (2026-11-30) core 2 finding the scene list's changes itself (an entry whose x it saw change kept
    visible a while): the marks are rewritten in place by exe 0x4527c0, seen a job late, 10 404 verdicts
    missed on champ10_1. The writer's notice catches each one the frame it happens.
  - The native course queue sent at the item loop's start (the fog's range is set by the items' own
    draws: darker walls), or without each node's lamp choice (the tunnel's lit walls went dark).
  - Baking the static lit meshes' colours (lighting idea A): their inputs equal at the next draw for
    22 % of champ10_1's lit vertices (the light direction follows the camera), < 0.1 ms to gain.
    Per-pixel lighting (`light_shader=2`): refused by the owner, the GPU binds.
  - A lit faded mesh blended by the GPU as colours: the fade writes those words as its normal's y and
    z (a bit pattern relit, not a colour); stepped instead (`fade_lit_step`). Its lighting is not
    saturated by them (guessed, then measured wrong): it follows t smoothly.

- Drawing a car the game keeps hidden (+0x174 = 2) from 0x44c430 (2026-11-22): its +0xcc is its
  lamps, not its body; the body is drawn later by 0x442b30, which skips it; nothing shows (11 shots
  equal to the plain run's). A car is shown only by not hiding it (obj_view), which changes the state.
- Reading g_mem_base in native code through a const noinline function (2026-11-18): the compiler
  calls it again on every branch (0x46b670: 6 calls where it had 3 loads). A one-instruction asm
  with no memory input does it (hle_helpers.h). And converting the large shims' guest registers to
  locals: counted, 10-70 µs a frame at most (performance-facts.md §4h).
- A Game HLE routine whose native code writes memory outside the stack without `hle_touch` before
  each write: the check's lifted run starts from the native run's writes. exe 0x47bb00 (2026-11-16,
  no touch) appended its draw-chain entries twice, a chain looped, the check build left at step 1418
  while the fast build's traces were equal (one run only). Every new routine's writes: touched.
- Checking a routine whose lifted callees write state the check cannot name (particles, the RNG,
  the wheels): touching the callees' objects whole does not settle it (exe 0x449db0: 96 % of SALU's
  calls different, then 40 %); such a routine is trace-only (`HLE_TRACE_ONLY_VAS`), proved by the fast
  traces, shots and gate 1.
- Skipping an unlit scenery item's mesh_draw (exe 0x46cfc0's item chain) by replaying its d3d_draw
  calls (`scene_skip`, 2026-11-16, removed): exact (traces equal on eight scenarios and the console)
  but +2 % a frame on the console (run64 against run61/62): mesh_draw is already native, d3d_draw is
  paid anyway. Traps met on the way, for any replay of draws: the freeze needs MGameGL's static hint
  around each draw (without it the scenery is copied: run63 +7 %, seen only in the [freeze] lines and
  the work counters, not in traces or shots); mesh_draw sets the world matrix first (+0x148) at every
  call; MGameD3D's draw path writes BASE+0x11fc4, +0x12764, +0x12d64 (docs/game/hle/exe/scene_rec.md).
- Skipping or caching 0x1000b520 (the lamps chosen per item) in the scenery's short-circuit: the
  off bits it leaves are read by later draws outside the scenery pass (30 883 lit draws in
  champ10_1, traces/lp_*), and its choice can change by rounding as the lights are re-added
  through the current matrix (2026-11-16, docs/game/hle/MGameGL/lights.md).
- ~~Frozen meshes in GPU buffers of their own (plan 2b, `static_vbo`)~~ **lifted 2026-11-20**: it was
  removed on 2026-11-15 for one-frame nonsense polygons, but it had been turned off together with
  merge_draws and vis_defer without the bisect, the polygons stayed after its removal, and they
  were solved that evening by the crowd's native batch (study/wip.md « Solved »); vita_gpubench
  runs 1-2 reproduced static_vbo's buffer handling in 14 settings (the port's formats, lit draws,
  textures, VRAM full, a heavy frame, a thread on core 1): 0 of 600 frames wrong each
  (performance-facts §1b, §4g). GPU buffers for frozen meshes may be proposed again (§4s (e)).
- Keying the frozen lit sources by address and size (the « two sizes » ban relaxed): the sources
  are buffers the game refills, they change in probation; +2 frozen draws a frame, removed
  (2026-11-15, performance-facts.md §4f).
- A slow round-robin re-check of the frozen copies once the per-frame check is gone: the owner
  wants none (2026-11-15); a missed writer is looked into with fz_check=1 or the audit build.
- The freeze lookup by the draw's place (the entry found at the same place a frame before tried
  first): 70-82 % of lookups on the PC, no gain on the console (run57); withdrawn by the owner
  (2026-11-14) for the course's scenery frozen as a whole (performance-facts.md §4c).
- PCR-43, host calls resolved first (the lifted indirect calls' shim range sent to the import lookup):
  PC −1.6 % instructions, no gain on the console (run57 +1.0 % against run53, noise 0.5 %); withdrawn
  by the owner (2026-11-14) as complex for a small gain (performance-facts.md §4d).
- Skipping 0x47bed0's material sort (« the depth buffer orders the picture »): the trackside banners are
  layers in one plane (background, then text), the material order draws them right; unsorted, arcade's
  s11000 differs in 16 633 pixels (the banners, a magenta patch), for ~0.17 ms (2026-11-13, traces/nos_*).
- vitaGL's per-draw copy as the target: removing it (vscratch: vertices unfolded into its uncached
  data pool, slower; ring: our own cached ring, no core-1 gain and core 0 4 % slower through the
  shared L2) bought nothing (2026-11-13, runs 35, 37). Large cached writes on core 1 cost core 0.
- static_mem (the frozen meshes' buffers in RAM): the swap wait stayed (run30); the cause was the
  unmerged draws (static_min).
- Reading `[prof] cpu waits on the gpu` / « GPU-bound likely » as the GPU's time under vsync: the
  swap holds the display's wait too (2026-11-13, run27).
- A `__thread` read or written from a profiler path (prof.c, prof_wrap.c) on the PS Vita: emulated
  TLS takes a mutex the probe itself wraps; deadlock at start (2026-11-13).
- **0x46d240's depth tests on the render thread too** (`quads_depth`, 2026-11-11, removed
  2026-11-12): exact, but core 0 slower (every entry's vertices copied for the render thread,
  the refused ones too: a copy costs more than the test). docs/game/hle/exe/visibility.md.

- **The draws' preparation on core 2 with the render thread issuing them** (c94c211, reverted
  2026-11-11): on the console core 1 waited 10-11 ms a frame for core 2 (run21) and the owner saw
  big synchronisation problems in play. Before another split of the render's work across cores,
  a design that keeps each thread's state its own and a plan to test it in play, not only in the
  bench.

- **Removing the game's draw sorts in fast builds** (2026-11-10): there are two, exe 0x418b00
  (the ≤ 8 cars back to front: blended parts need it, the depth buffer does not replace it) and
  0x47b610/0x47b810 (a pass's groups by state key: fewer state changes); together < 0.02 ms a frame
  on the console. Nothing sorts meshes by depth (study/graphics-vs-logic.md, last section).

- **The patcher's return addresses from the patched bytes alone** (2026-11-02):
  its code also returns by `lea r, [ebx + rva]; jmp r` from code reached through
  pointers, with no patched byte near the target (Options → Device Settings crashed).
  patch_sites.py's base_relative() sweeps for those; a screen no scenario visits can
  still hide one of another form: read the fallback-miss lines of a log first.
- **One scenario per ADV demo for gate 3** (2026-11-02): `attract` covers all 12 files,
  in the order the game plays them, against one baseline (docs/game/replays.md).

- **vitaGL's `INDICES_DRAW_SPEEDHACK`, `DRAW_SPEEDHACK`, `READBACKS_SPEEDHACK`** (2026-11-03):
  the first two hand the GPU our command list's malloc'd vertices and indices, reused
  next frame; the third reads a Lock before the scene is drawn.
- **`pthread_cond` between the game and the render thread on the Vita** (2026-11-02):
  wake-ups get lost (VitaSDK's pthread-embedded, cause unknown).
- **Gate 1 as the proof of a drop test** (2026-11-02). It stays met when the
  particle update is dropped and the RNG diverges at step 2053: compare the trace.
- **Guest memory addressed directly on the Vita** (owner's question, 2026-11-02): the
  kernel places an app's memory, so the guest cannot have its own addresses; and the
  ARM code reads `g_mem_base` once per function and folds it into `[base, index]`
  addressing (`arm_static.py`, `0x478390`): at most a register to win.
- **Comparing Vita builds by frame rate in a hand-played race** (2026-11-02): other
  steps every time, and the catch-up bends the figure; the bench (`--bench`) instead.
- **Ranking the Vita's work from the PC's profile** (2026-11-02): `0x478390` is 0.3 %
  on the PC, 28.75 % on the console. Under llvmpipe the present is 64 % of the samples.
- **A drop test on SALU alone** (2026-11-02): one car. `0x47bed0` passes there and
  diverges on `arcade` at step 1483.
- **Moving `0x478390` to another core**: every caller reads its answer. Rewrite it.

- **Running the oracle with the host's pads visible** (2026-11-01). Wine's winebus
  reads hidraw/evdev/SDL pads on any display; the target's xinput patch then sees
  the owner's pad and a press pauses every running scenario. setup.py keeps them
  off in the prefix.
- **Seeding the patcher's `call $+5` targets, or the address after a
  `jmp` in .sr2** (2026-11-01). The first breaks get-EIP (the lift knows
  the idiom only while the target is no function); the second splits a
  function at its own next block (the exe crashed). study/tools/patch_sites.py
  seeds after `ret` only.

- **Reading made_with.hook_md5 as a behaviour change.** The hook DLL is
  not byte-reproducible (the same source gave c975… then c48d…, 2026-10-31);
  qualify.py is the test (passed then with the current hook).

- **Copying wined3d's draw set-up to close question #21** (2026-10-31).
  Both its paths were reproduced to the expression (matrices, shader,
  ddraw's clip-space fold of Viewport2's clip volume, viewport): with clip
  control 6/27 shots within tolerance (against 13 now), RECORDS and the
  gallery no longer exact, races doubled; without it the races at 37 193
  px. The oracle fits 63/128 px in 2D and 1/2 in 3D, which d3d_math.h
  already does. Numbers: study/questions.md #21.

- **Vita: blaming thread stack sizes for MGAudio's corruption.** It was
  the shared emulated TLS (`pthread_cancel` not linked); check `nm` for
  `w pthread_cancel` first when threads misbehave on the Vita.

- **Colour key: discarding every texel with alpha < 0.5** (the owner's
  "black edges" lead, 2026-10-31). Measured worse: probe f2100 514 →
  1 523 px, SALU end 1 691 → 3 656, attract snwss3 4 650 → 10 486, nothing
  better. The oracle draws the dim, half-transparent edge texels too
  (the key is tested on the filtered colour); the shader keeps
  `a < 0.5 && rgb ≈ 0`. The gaps left are one-pixel shifts (darker and
  brighter pixels in equal numbers on every shot): question #21.

- Recompiling the unpatched `.bak` originals (D1).
- Reimplementing the Musashi COM servers natively (D2).
- A readable decompilation **of the whole game, or replacing the lifted code**
  (not the goal). Reversed in part on 2026-11-07 (owner): a readable layer of
  kernels beside the lifted code, for the hot and the multi-core routines
  (D15, docs/readable-layer.md). What stays out: readable code for cold code,
  and any kernel not checked against its lifted function.
- A second patched copy of the game (rule 31); a run slot links to the
  files, it copies none but the mutable ones.
- One run at a time: slots exist (run.py --slots).
- System Wine, or comparing runs on the wall clock (D6).
- Counting every call of `0x470fd0` as a step.
- Diagnostic patches in the target (rules.md #18).
- The HUD lap timer `0x5b227c` as a lap time.
- 24-bit (`float`-only) arithmetic in the recompiled game (D10).
- Holding the portable mode to bit-exactness, or a tolerance in the
  parity mode (D10, 2026-10-26: parity bit-exact on the reference
  machine, portable "close", measured).
- Writing our own lifter (D9: pcrecomp kept, owner 2026-10-25).
- Setting XMM registers from the hook's exception handler under Wine.
- Exact `1/x`, `1/sqrtf` for the SSE estimates in a parity build (D10).
- Comparing x87 registers below the live stack (an fp probe's `st1` on a
  depth-0 stack is garbage).
- Inheriting the shell's environment in an oracle run.
- Execution (`ran`) as proof that an address is a function entry: a jump
  target inside a function runs too.
- Substituting the hook's own instruments (int3 sites, the frame gate).
- Exact SSE estimates in a parity run (`subst.py --estimate exact`): the
  probe diverges at step 1854; parity is `host` (the default).
- One set of TLS slots per substitution DLL (25 DLLs × 3 > the TEB's 64),
  or an allocation by the bridge once the game runs.
- Running an indirect jump to real code as a call (the bridge's return
  address lands one slot below the real return slot): PCR-14.
- Checking pcrecomp patches one by one in reverse (a later patch on the
  same lines makes it fail): setup.py compares the whole series.
- Trusting an old lift after a lifter patch: relift every module
  (`tools/lifter/lift.py`, `--module`) when patches/pcrecomp changes.
- Testing an instruction form through its first instance only: the first
  `add r32, i32` of the exe is `add esp, 4`, so the whole form was skipped
  as an esp writer and never tested (fixed 2026-10-25: a non-esp instance
  is chosen).
- Hand-written lists of pointer fields to leave out of traces: the noise
  map finds them (`tests/oracle/noise.py`); rerun it for a new region.
- `wineserver -k` (or any Wine command) in a slot's prefix by hand: a
  run may hold that slot and its game dies (2026-10-26).
- Capturing in level 2 without a lock (concurrent captures from other
  threads mix their maps), or arming a DLL site twice for one load.
- Finding SSE estimate sites from the catalog (3 of MGameGL's 14): the
  lift names every one; or temporary files shared between level-2 checks.
- Calling anything that takes the loader lock inside a capture
  (CreateToolhelp32Snapshot): a capture on another thread waited for it
  while the loader's thread waited for the capture lock (champ10_1 hung
  at step 1615); the module list comes from the load notifications.
- A "known" category broader than the documented difference: the
  deliberate fault must fail every pure function.
- A map larger than `SR2T_MAX_MASKS`: the hook keeps the game running
  without a trace (only `out/hook_error.txt` says so); noise.py checks.
- Long oracle runs with the laptop free to sleep: a suspend kills every
  running game as stalled; inhibit idle sleep and keep the lid open.

- **Vita speed, measured and dropped** (study/vita-optimisation.md « Where it stands »):
  an exact vertex cache for the draw's copy (no exact cache saves core 0 that copy; the
  inexact one too risky, owner); `buffers` 2 (nothing in lockstep); the link order of the
  hot functions and not drawing objects wholly in the fog (taken out, owner, 2026-11-05);
  vitaGL's core-1-only flags while the render wait is near 0; a folder thread or a
  made-ahead list for vitaGL's shader cache (slowed the start; vitaGL is not patched,
  owner).
- **`freeze_lit` without the ban of refilled sources** (2026-11-05): models and the
  crowd flickered on the console.
- **« The sampler charges the last lifted function entered »** (written 2026-11-07,
  wrong): calls put g_cur_func back at return (pcrecomp's RECOMP_CALL and RECOMP_ICALL,
  and every HLE routine's call). Why MGameD3D 0x10005dd0 shows 1.64 ms a frame in run6's
  sampler and 0.20 ms own in run3's hot probe is open ❓ (TODO.md « NEXT SESSION » 2).
- **bench.csv's `mesh_lit` before 2c365ce**: each lit mesh counted twice.
- **A routine removed for lack of a measured gain** (owner, 2026-11-06): only when it
  makes the game slower (rules.md « Game HLE »).
- **The render thread or TerminateThread as the release's crash cause** (2026-11-04):
  it was the guest window running out (thread stacks, a whole music track in one buffer).


