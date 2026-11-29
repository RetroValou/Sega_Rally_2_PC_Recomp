# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md` (the sessions' narrative to
2026-11-14 and the older states of this file there too); session detail: `study/log/`.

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

## State (2026-11-27)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

- **Checks**: the oracle requalified 2026-11-01/02; the exact native build equals every baseline.
  Every change is checked on probe, menus, arcade, arcade_v2, SALU (traces, shots, gate 1) and
  champ10_1, the fast build (`FAST=1 GAMEHLE=1`) against its fast baselines `traces/cn_*`, and the
  routines by `GAMEHLE=check` over arcade, arcade_v2, SALU, champ10_1. Last: 2026-11-18,
  traces/a2f_* (fast) and a2c_* (check).
- **Build flags**: `--fast-inaccuracy` (speed paths, D14), `--corrected` (the original's bug fixes,
  on by default: the smooth catch-up; docs/issues.md « Corrections »), `GAMEHLE=1` / `check`.
- **pcrecomp**: 44 local patches (patches/modification_pc_recomp.md; PCR-43 withdrawn); PCR-45 (fistp and
  rcpss/rsqrtss edges as x86) the last.
- On the card: sr2_diag.vpk 4c16524c (6d4d2a3, probe + bench); its run111 read (performance-facts §4w).
- **2026-11-29, F1 + F2 on the console** (performance-facts §4z15-16): champ10_1 slow frames 6.56 → 4.47 %, race 1's fading frames 21.0 → 2.8 %, 11.69 ms a frame. A release fast package built and copied.
- **2026-11-29, F2: faded course nodes stay native** (TODO « the colour fades on the GPU »): cn_take runs the fade routine 0x4810b0 for the node and the course job sends faded draws as fz_mode 5. PC: everything equal to the step before, gate 1; champ10_1 +8 % nodes native, the cache off 656 frames instead of 2 928 (traces/ff2_*). Console: to measure.
- **2026-11-29, `fade_lit_step`** (fast, 1 by default): a lit faded copy is faded again only every 1/16 of t (or at 0 and 1); PC traces equal, s3000 within 2 levels of F1 (traces/fl_*). Guessed first that the lighting saturates on those words: wrong, it follows t smoothly.
- **2026-11-29, F1: the colour fades on the GPU** (`fade_gpu`, fast builds, 1 by default; TODO « the colour fades on the GPU »): a frozen unlit faded mesh keeps its copy, is converted once with both colour sets (A diffuse, B in the specular's rgb) and the shader blends by t; its later draws carry the last t. PC: every trace equal, gate 1 met, one shot 851 px at 1 level. Lit faded meshes (a third) stay as before: the fade there feeds the lighting's normal. Console: to measure.
- **2026-11-29, lighting idea A measured, dropped** (performance-facts §4z14): a static lit mesh's inputs equal at its next draw for only 22 % of champ10_1's lit vertices (4 % arcade_v2; 32 % / 17 % with the direction rounded): the light direction in the mesh's space follows the camera. Baking would serve < 0.1 ms. D (per-pixel) refused by the owner. Release fast package built (sr2.vpk 5799c75f) and copied to the card.
- **2026-11-29, 4b + 4c on the console** (performance-facts §4z13): champ10_1 11.72 ms a frame (4a 12.09, all off 12.51), slow frames 6.56 % (7.53, 7.91). One stage filled the arena (119 518 draws not put): try `course_kb` larger.
- **2026-11-28 night, 4b and 4c** (fast builds; TODO « 4, the design »). 4b: a pass's native nodes as one
  render-thread job (src/dx6/d3d/skip.c « the course's job », course_run → draw_exec; d3d_kept_send_state
  gone). 4c: `course_vbo` (1), the course's arena (platform/gl/gfx_gl/static.c): the nodes' converted
  vertices appended once into buffers of 65 535 vertices through glMapBufferRange (vitaGL maps in place),
  merged runs of one buffer drawn with rebased indices only. One arena, not a buffer a section: per-section
  buffers would split the merged runs (run_vbo's lesson, performance-facts §4z10). PC: 4b and 4c each
  pixel-identical to the step before on four scenarios (traces/cnf_*, cng_*). Not yet on the console.
- **2026-11-28 night, `scene_cache` and `course_native` on by default** (fast builds; owner, after run126: 12.09 against 12.51 ms on champ10_1). PC: probe, menus, replay_salu, arcade traces and shots equal, gate 1 MET (traces/df_*).
- **2026-11-28 night, 4a on the console** (performance-facts §4z12): 12.51 → 12.14 ms a frame but slow frames 7.9 → 8.2 % (the fades' frames: the cache's bookkeeping for nothing); since, the cache turns itself off when futile (PC exact, traces/cne_*). To measure again.
- **2026-11-28 night, 4a: `course_native`** (with `scene_cache=1`; fast builds, 0 by default; TODO « 4, the design »):
  a course node with a valid unlit opaque compact record is not appended by 0x47c050 but queued (its lamps
  chosen there; lamps in reach: the game's way); sent after 0x46cfc0's loop with its kept state, the pass's
  fog and the world matrix once. PC: traces equal on four scenarios, 31 of 32 shots equal (traces/cnc_*).
  Wrong turns: sending at the loop's start (the fog's range is set by the items' draws: darker walls), the
  lamps skipped (the tunnel's lit walls went dark). Not yet on the console.
- **2026-11-28 night, the plan's 0-2 on the console** (performance-facts §4z11): champ10_1 12.66 → 12.47 ms a frame, slow frames 8.27 → 7.58 %, every race better, traces equal. The card's options back to the defaults (all on).
- **2026-11-28 night, the plan's 1 and 2** (TODO « the plan of 2026-11-28 evening »): `grid_fast` (1): the grid pass
  0x454500's items but the last through the same arithmetic without the lifted protocol (frames, xmm, flags, the
  dropped length, the sphere test's call); exact: six scenarios = cn_*, gate 1 (traces/gf_*). `defer_texgen` (1):
  0x1000cd30's loop (the cars' bodies) handed to the render thread with 0x1000cbe0's coordinates (cbe0_pure: the
  same operations from a snapshot of the matrix's two columns and [B+0x1290c]); exact: arcade, arcade_v2, champ10_1,
  SALU, the special course = before (traces/tg_*). `fz_short` (1): the freeze's shortcut can be turned off. Items 3,
  6, 7 skipped (owner: already native, little left). On the card: sr2_diag_enh.vpk 7d33e7fb (A: defaults; B: fz_short=0
  grid_fast=0 defer_texgen=0 vis_trust=0), champ10_1. Next: 4 (TODO's design, 4a-4d).
- **2026-11-28 evening**: the freeze's shortcut (fz_decide: an unlit frozen unfaded mesh decided frozen under the
  same generation skips the mobile, pages, fade and dirty reads; `fz_short_verify` 0 differ over ~1.3 M draws)
  and `vis_trust` (the scene list's deferred verdicts kept for the same model and x; trusting the model alone
  moved the car's ground marks a frame, ~1 % of 4 shots; with x every shot equal) — PC: probe, menus, SALU =
  cn_*, gate 1, arcade, arcade_v2, champ10_1, the special course = vis_trust 0 (traces/sh_*, shv_*, vt_*).
  champ10_1 on the console with the cache's lit items: 12.45 / 12.51 ms but slow frames 8.2 / 7.6 % (the jungle's
  fades): scene_cache stays off. The plan's order: TODO.md « NEXT — the plan of 2026-11-28 evening ».
- **2026-11-28, the cache's lit items, the fades' fix, the sections' pre-test, the held sort by keys** (PC, all exact:
  traces and shots = cn_* on six scenarios, gate 1, 150 % and 1000 % = without; scene_cache_verify 0 differ over
  ~2.6 M matches on arcade_v2, champ10_1, the special course; traces/pt_*, lt_*, ltv_*, ky_*). champ10_1 on the
  console gained nothing with the first cache (12.66 vs 12.64 ms: fades raised the generation 876 k times, every
  send checked again; performance-facts §4z10): a faded mesh faded again now checks only its own draws (PC
  champ10_1: checks 980 k → 34 k). The special course on the PC: 86 % of items sent (73 % unlit only).
  `sec_pretest` (1): the sphere test's depth made as MGameGL makes it, a section out of the near-far range skips
  both device calls (champ10_1 at 1000 %: 41 % of sections). Next: the console (champ10_1 and the special course,
  scene_cache 1 then 0).
- **2026-11-28, docs/graphics-flow.html** (owner): each graphic element's path from the game's code to the screen and the optimisations on it, one page (also published as a private artifact).
- **2026-11-28, the compact cache: faster on the console** (`scene_cache`, what `course_bake` now means;
  performance-facts §4z10, study/draw-chain-review.md §8): special course 150 %, traces equal, 11.22 against
  11.47 ms a frame, over 16.67 ms 3.8 against 6.2 %, the finish 18.6 against 44.8 %. Why the first form was
  slower (hot probe): scene_skip's own bookkeeping +1.06 ms for −1.26 spared, its tables slowing the rest.
  PC: course_bake=1 six scenarios = cn_*, gate 1, special = without; scene_cache_verify 0 differ (arcade,
  arcade_v2, special, champ10_1). **On the card**: sr2_diag_enh.vpk cc03270d; the bench switched to
  champ10_1 (the special course's bench.txt and files in traces/vita_card_2026-11-28/bench_special_backup),
  options.txt scene_cache=1 for its run 1, then 0.
- **2026-11-28, the analysis package on the card**: sr2_diag_enh.vpk 5e63e115 (--hotprobe --enhanced --bench,
  B and new bench.csv columns: sk_tried, sk_sent, sk_refused, sk_kept; r_run_hits, r_run_made, r_run_made_ns,
  r_run_miss). The runs to make on the special course: run_vbo=1 alone (set), course_bake=1, then neither.
  The bench before it: build/vita_pkg_keep/sr2_diag_enh_bake_4ae52e78.vpk.
- **2026-11-28, course_bake on the console: slower** (performance-facts §4z10; traces/vita_card_2026-11-28):
  the special course's enhanced bench, traces equal, 11.82 ms a frame with it against 11.48 without, over
  16.67 ms 10.1 against 6.7 %. Keep it off. Next on the card: `run_vbo=1` alone (set in options.txt, with
  course_bake=0) to tell which part costs.
- **2026-11-28, B: `draw_far_scan`** (1 by default, fast builds, draw_far not 100 %): 0x47bb00 at the game's
  depth and zones, then secwalk.c sw_scan sends every section it left (wider zones, within draw_far)
  through the walk's body once, buckets 4-6 included (secwalk.md « B »). PC: 100 % = cn_*; 1000 % shots
  equal to the wide walk until the RNG parts (arcade 1829, champ10_1 12552; owner accepts). Not on the
  card (sr2_diag_enh 4ae52e78 was built before it). **On the card (2026-11-28)**: sr2_diag_enh.vpk
  4ae52e78 (09b53a2: 0x485210, course_bake), options.txt `course_bake=1` appended (the old one in
  traces/vita_card_2026-11-28/options_before.txt): bench it, then course_bake=0.
- **2026-11-28, A: `course_bake`** (owner: « exécute ton plan », fast builds only; study/draw-chain-review.md
  §7): scene_skip plus `run_vbo`, the render thread's merged runs of small frozen meshes kept in GPU
  buffers once the same list of (id, version) came 3 frames in a row (platform/gl/gfx_gl/static.c
  run_cached). 0 by default. PC: traces and shots = cn_* on six scenarios, gate 1, the special course at
  150 % = without; arcade_v2 74 % of merged runs from buffers. Not on the console yet. Also: the batches
  counted (SCENETAG « [stag] batches »: ~15 states for the frozen unlit scenery of a heavy frame), the
  race-start textures (SR2_TEX_LOG: 75 new ones, made by the game then: nothing to move).
- **2026-11-28, exe 0x485210 (the zone's mask) as Game HLE** (owner; 170 of 500; course.md « exe:0x485210 »):
  the four course tests natively (0x484d30 circles, 0x484d80, 0x484dd0, 0x484e00 circles, boxes and its
  device test), the device call through the game's method. draw_far's wider mask no longer calls the
  lifted 0x485210 256 times a frame on 0x484e00's courses (14, 15): the native test, which writes nothing.
  Check 0 differ (arcade_v2, SALU, champ10_1, the special course; traces/znc_*), fast traces and shots
  = cn_*, gate 1; at 1000 % = the build before (traces/zn_ch1000, zn_sp1000 against znb_*).
- **2026-11-28, the draw chain and the « loading by parts » reviewed** (owner; study/draw-chain-review.md,
  no code): nothing is read from the disk in a race; what goes by parts is the walk's visibility, and
  the slow frames are the parts where it lets many draws through (~51 µs of core 0 and ~59 of core 1
  an object), not the moments a part appears. Every per-item saving so far gave tenths at most: the
  unit of work is wrong. Proposed: a native retained course (sections baked once, a command a
  section; 🔶 ~2-2.5 ms on today's slow frames), a visible set by section, the start and mid-race
  spikes; the order in TODO.md « NEXT — the draw chain seen from a distance ».
- **2026-11-27, far scenery cut by the sky in Enhanced: done** (owner on the PC at 1000 %: « c'est
  parfait »). The sky is exe 0x462f50's task: three domes about the eye (0x4811e0: 0x4804c0 the dome,
  0x4807b0 the clouds, 0x480d00 the band at the horizon) as far as the game's far distance (160-240
  units), so with draw_far they covered the scenery past them (0x4580a0 is not the sky: raceframe.md
  corrected). The five as Game HLE (src/hle/exe/sky.c, 169 of 500), check 0 differ (arcade_v2, SALU,
  champ10_1, the special course; traces/skc_*), fast traces and shots = cn_*, gate 1 (traces/sk_*).
  0x4811e0's shim marks the layers (d3d_sky_layer); src/dx6 puts them at the far depth, « less or
  equal », no write, when draw_far is not 100 (option `sky_far`, 1). Special course at 1000 %: every
  changed pixel = the run without the sky (37 317 px / 14 shots). Spec docs/game/hle/exe/sky.md.
  Not measured on the Vita. `sky_far=2` (owner's idea): the sky scaled about the eye by draw_far's factor
  now, so the scenery appears from behind it as at 100 % (sky.md); the default (owner, 2026-11-27). **Vita default
  distances 350 %** (owner, 2026-11-27: all four; SR2_ENH_DIST in platform/vita/Makefile, the start
  screen's defaults; the PC's enhanced build keeps 500). Sweep (traces/sw_sp_*): on the special course
  400-500 % within ~25 px a shot of 2000 %; arcade and champ10_1's first courses (shots before the RNG
  parts, traces/sx_*): 400 % within the noise, 300 % close (course.md « The smallest draw_far »).
  **The distances on screen** (owner, 2026-11-27): `log=1` in options.txt (the release: also sr2.log)
  shows top right course_lod, draw_far, lod_far (as the adaptive detail moves them) and view_far, each
  « now % / as set », and the pressure (d3d_detail_now, hal_vita.c detail_overlay, ui.cpp sr2_ui_overlay:
  ImGui on the render thread before the swap). Built (release sr2.vpk b04734ec), not yet run on the console.
  **The adaptive detail's probes, brake and freezes** (owner, 2026-11-27: P1 P2 P5 M1 M4, not M3):
  bench.csv's ad_*/dr_*/fz_held columns and study/tools/adapt_report.py (summary, slow, cost, noise);
  the way back up braked by a budget of draws (`adapt_draws`, `adapt_room`); a late frame that froze
  new meshes left to the window (`adapt_fz_late`); `fz_new_max` (0: off). P5 on run2/run3: the share of
  slow frames repeats (1.44 / 1.40 %), the frames themselves half noise (46 of 72 common). PC: traces
  equal (traces/ad_sp350_off, ad_sp350_fz2). Not yet run on the console (on the card, below);
  the runs to make: performance-facts §4z4.
  **The floor after the GO** (owner: the release fell to 80 % at the GO with room to spare): the gate's
  catch-up steps (real time, in a race only) were counted as the frame's work; now out of it (gate.c,
  d3d_idle_us; « catch-up steps » in the 5 s line). Lockstep benches never showed it. The overlay is top right.
  The owner's race before it (traces/vita_card_2026-11-27/sr2_release_go80.log, sr2.vpk 63773cbe): in the race
  « core 0 » 11.6-16.3 ms a frame for a period of 16.4-16.6 ms (the gate almost never waited), 64-120 µs a
  draw against ~25 on the lockstep bench, the pressure at 1.0: what the catch-up steps would give 🔶; the
  period under 16.67 ms on average is not explained yet (❓ more presents than gate frames?).
  **Pressure held at 1 in the race** (owner: core 0 rarely over 80 % on the console's meter; their log
  traces/vita_card_2026-11-27/sr2_release_p1.log: catch-up 0, « core 0 » 16.35 ms for a period of 16.37):
  the wall clock less the known waits counted the game thread's other blocked waits as work. Now core 0's
  CPU time (hal_thread_cpu_us: runClocks on the Vita 🔶 units checked against the clock at run time,
  CLOCK_THREAD_CPUTIME_ID on Linux) less the gate's busy wait (`adapt_cpu`); the way up only under 90 % of
  a frame (`adapt_up_pct`, 15.0 ms) and stopped when the last 4 frames reach it; on the way up all three
  back to 100 % together (p 1-0.85), then all on to their values, the course the fastest (owner: « a
  priority is some faster, all come back »; adapt_up); the overlay shows core 0's load.
  PC: traces equal (traces/ad_sp350_cpu against ad_sp350_off); CPU ≈ wall when nothing blocks.
  **Its run** (sr2_release_cpu.log, 7af35ce): core 0 11-14 ms a frame in the race at any detail (floor or
  350 %, ~1-2 ms apart): the game's own work, not the draws; the pressure 0.85-1.0 from its spikes, which a
  lower detail does not remove (performance-facts §4z4). Next: lower only when the draws account for the excess.
  **Then (owner, 2026-11-27 evening): the way up left for now.** Done in code, off: a slow frame lowers only
  when its draws pass the calm frames' by 10 % (`adapt_geo`), under 100 % only after 5 frames over 16.67 ms
  in the window (`adapt_below`), the way up on the window's mean (PC: traces/ad_sp350_geo equal). Then
  **the adaptive detail off by default** (`draw_adapt` 0, every build) and **the Vita's distances 150 %**
  (SR2_ENH_DIST); next: the hotprobe enhanced bench (special course) to find where the slow frames are.
  **Its run** (traces/vita_card_2026-11-27/sp_hot8, performance-facts §4z5): 18.6 % of frames over 16.67 ms
  (real, probe off), plateaus not spikes, the finish 100 %; core 0 bound (freeze and core 1 not the cause); the
  draw hook ~15 µs a draw the largest item, MGameGL's sphere test the one that grows (1.1 → 7.7 µs a call).
  probe_cost.py now skips the card's torn lines.
  **The draw bench** (owner, 2026-11-27 night: the d3d_draw work reopened, « de très nombreux tests avant
  de faire quoi que ce soit », a special Vita package): study/vita_drawbench/README.md. A PC capture of
  every call into src/dx6's drawing and the guest bytes they read (src/dx6/d3d/drawcap.c, `DRAWCAP=1`
  build with the 128 MB window, build/linux_drawcap) replayed by the console's release enhanced build
  in place of the game (`build_vita.py --drawbench`, app SRCH90011), each call timed alone. Capture:
  traces/dcap_sp150 (special.txt at 640x480: at 960x544 the PC's race starts 11 steps late and is
  another race; at 640 the RNG equals the console's all along), steps 1250-5665, 4415 frames, 530 MB,
  ~190 draws a frame (300+ in the heavy parts). PC replay: jobs equal to the capture's on 4415 of 4415
  frames (loop 2; loop 1's 12 are the first texture uploads). On the card: sr2_drawbench.vpk 7c3dcc31 (3b038eed sat minutes looking for the textures list through 4.4 M records: now cap.bin.tex; the snapshot streamed into the window, ~15 MB free; no start menu),
  port/drawbench/cap.bin. **Run 1** (performance-facts §4z6): jobs equal on 4415 of 4415 frames; d3d_draw 6.6 µs a draw warm, 15.5 with 256 KB touched between draws (the in-game cost: cache misses); frozen draws 82 % of draws, 74 % of its time. The bench ignores options.txt and graphics.txt (the capture's defaults). **Run 2 prepared** (sr2_drawbench dfd6829f, study/vita_drawbench/drawbench_mid.txt): the 500-frame capture traces/dcap_mid (steps 3300-3800) on the card as cap.bin (the full one kept as cap_full.bin), cold draws sampled one in 8 and warmed back by part (state, freeze slots, vertices) to see what misses. **Run 2** (performance-facts §4z7): a frozen draw 5.5 µs warm, 13.3 cold; warming the state or the freeze slots gives back ~1.6 µs each, both with the vertices 2.8: its footprint is spread over ~100 lines; even 64 KB touched (L1 only) costs it 5 µs. **Run 3 prepared** (sr2_drawbench 5db596bd, study/vita_drawbench/drawbench_variants.txt): d3d.c variants in the bench build only (DB_VAR): 1 the draw's lines prefetched at its start, 2 the state's memo (draw_state and viewport_of skipped when nothing they read changed: 81 % of draws); PC: jobs equal with each. **Run 3** (performance-facts §4z8): V1 +5.5 % a frame, V2 −1.5 %: neither kept. **Run 4 prepared** (sr2_drawbench 651f835e, study/vita_drawbench/drawbench_code.txt): code or data, `icode=1` runs ~100 KB of straight code before the sampled draws (the instruction side emptied, the data hardly touched). **Run 4** (performance-facts §4z9): a cold draw's loss is ~75 % data, ~25 % code; ~6 µs of data misses still unnamed. The next steps: TODO.md « NEXT — the draw bench ».
  On the card: sr2_diag_enh.vpk 2b91d168 (--hotprobe --fast-inaccuracy --enhanced --bench, 150 %, adapt off);
  sr2.vpk 3e41481b (graphics.txt on the card: 120 %, draw_adapt 0, the owner's).
  Before: sr2.vpk 3e41481b and sr2_diag_enh.vpk 8e6f186b (the rise together). Before them 991e9ed9 / ab6e7e0d (7af35ce), de377b77 / 508dab44
  (9f96e19), sr2.vpk 63773cbe (--release --fast-inaccuracy) and sr2_diag_enh.vpk 61bed29d (4d93f34), options.txt log=1. Before them sr2.vpk 17de9666 and sr2_diag_enh.vpk a0b8d8f2 (be89011: a late frame acts at once, the overload remembered; the bench: the special course). Before them 1efadcf2 / 6f7ec1aa (8a4a44f, run6). Before them 69bc53da / 4dec2eea (822a418, run5). Before them cd96f682 / 902f8e43 (962cb8b). Before: 6fb4da77 / d149ec8a (d0baa76, runs sp_run2/3).
  Their bench (performance-facts §4z3, traces/vita_card_2026-11-27/sp_run2, sp_run3): 10.35 ms a frame,
  1.5 % over 16.67 ms (19 of the 82 the loads), traces equal; the adaptive detail holds the scenery at
  125-170 % for most of the race (pressure 0.65-0.8). The sky's own cost not separated (no sky_far=0 run).
  **The adaptive detail's yoyo** (owner): judged on core 0 alone and on the 90th percentile of the frames
  since the last change (30 at most), not frame by frame with core 1 (222 of 348 triggers there were core
  1's absorbed spikes); replayed on run3: 483 → 89 changes, scenery mean 141 → 330 % 🔶 (to measure).
  On the console that was worse (runs 4-5: 1.5 → 5.0 / 6.6 % over 16.67 ms, performance-facts §4z3);
  now a movement every frame (1/32 up, 1/8 down) with the scene list's verdicts a frame late (within 2 %
  of the distance, owner: « one frame late is fine as long as the speed stays »). run6: 7.2 % over 16.67 (the swing stays,
  vis_defer kept); now a late frame (core 0 over 16.67) lowers at once and the level that overloaded is
  remembered 10 s (coming back past it after 120 frames under 13.5 ms). run7 (be89011, on the card): 2.1 % over
  16.67, 9.71 ms, the scenery at its 80 % floor most of the race; its slow frames are the detail coming
  back (360 draws against 184; the freeze in 19 of 81). Stopped there (owner): next steps in TODO
  « owner requests (2026-11-27) » 4. Before that: each change eased in 8 steps over 32 frames (`adapt_ease`; steps, not every frame: a change of the
  distance costs vis_defer one frame), the sky and the scenery together. PC: traces equal, no pressure
  there (traces/se_sp350): the easing seen only on the console. TODO « owner requests (2026-11-27) » 3:
  how many pops the sky hides (noted, not done).
- **2026-11-26, draw_far's section walk by the longest path** (owner, 2026-11-25: at 1000 %
  mountains and trees appear by pieces): 0x47bb00 marks a section visited even when reached with
  depth 0 (drawn nothing); with the depth × draw_far the walks ahead and behind meet on a looping
  course and a gap of one section moves along the far side. The shim (secwalk.c, course.c
  `sw_wide_begin`; fast builds, draw_far not 100, option `draw_far_walk`) leaves a depth-0 arrival
  unmarked and walks again the children of a section reached deeper (secwalk.md « draw_far and the
  visited mark »): champ10_1 at 1000 %, nodes popping within 850 units 106 → 0. At 100 % off: fast
  traces and shots = cn_* (traces/f17_*), gate 1.
- **2026-11-26, the special course's lighting in Enhanced** (owner's recording, study/special.txt): the hidden
  cars' lamps (obj_view's cd_lamps, view_far) over-light the night course; left out on course 16 only
  (`hidden_lamps_off`, owner): Enhanced shots there = without them (traces/sp_enh_fix). TODO « owner requests
  (2026-11-26) » 1. run.py --record now honours --target recomp (it forced the original). The card's bench
  is the special course (champ10_1's saved in traces/vita_card_2026-11-26/bench_champ10_1_backup); the
  card's save is SR2_SAVE_ALL (the earlier one there too).
- **2026-11-26, run116 (enhanced bench, 500 %)**: 11.74 ms, 1.0 % over 16.67 (performance-facts §4z2); the
  adaptive detail's pressure high on isolated spikes: its way back up now a notch per 8 calm frames, 5 apart
  (owner). Simulated on run116: scenery at 100 % or less 13 → 5.4 % of frames 🔶.
- **2026-11-26, the first course's far trees: put aside (owner)**: course.md « What was left on the first
  course at 500 % ». course_lod 1000 removes the swaps below 600 units but the owner still sees trees pop;
  `walk_depth` and the near models' +0xf8 scaling tried and removed (no change). Next: a recorded run.
- **2026-11-26, run115** (027a9b4 + PCR-47, classic bench; performance-facts §4z): traces equal, 10.05 ms,
  0.9 % over 16.67 (run114's +0.2 ms was placement); the 1.7 s screen loads −1 to −3 %: ReadFile's bytes and
  LoadLibraryA are what is left (the prefetch, point 3).
- **2026-11-26, the console's popping: the walk's depth and the zones no longer adapted** (owner: far pieces
  missing after a U-turn at Riviera; graphics.txt draw_adapt=1): course.md « The walk's depth and the zones
  are not adapted ». Equal without pressure (traces/f19_1000 = fog_f17_1000, f19_champ10_1 = cn_*).
  Packages on the card: sr2.vpk c4415c28, sr2_diag d5cd0258, sr2_diag_enh 257b2720 (also PCR-47). The
  card's graphics.txt set to 500 % (owner; the earlier one in traces/vita_card_2026-11-26).
- **2026-11-26, run114** (eeab97d, classic bench; performance-facts §4y): traces equal, work counters equal,
  10.41 → 10.43 ms (draw +0.2 ms, 1.1 → 1.5 % over 16.67): placement 🔶, the changes are off in classic.
- **2026-11-26, faster loads: PCR-47** (owner: points 1 and 2 of study/wip.md « Loading on the Vita »):
  win32hle keeps each directory's listing (a name not kept: the disk as before; every guest create,
  delete, rename, mkdir, rmdir and autosave.c's write forget them) and reads read-only files through a
  64 KB window (large reads straight, other descriptor uses end it, a write renews it). Fast build
  linux_fast18: traces and shots = cn_* on probe, menus, arcade, arcade_v2, champ10_1, SALU, gate 1
  24/24 (traces/f18_*). Not yet: the exact build's run, the console's load times. Off:
  HLE_PATH_CACHE=0, HLE_READ_AHEAD=0. The popping: a 128 MB guest window build on the PC
  (build/linux_fast_win, traces/ww1000) and the render thread (traces/wt1000) show no pop either.
- **2026-11-26, the console's popping and the loads** (owner): on the PC at 1000 % Riviera shows no scenery
  appearing in view, 4:3 or 16:9 (traces/w1000*, n1000o); the owner still sees it with the adaptive detail
  off, « the course built piece by piece »: something console-only (texture uploads, the GPU copies, a
  shader made at first use) 🔶, to find with sr2_diag_enh and a screenshot. Loads: study/wip.md « Loading
  on the Vita » (the path lookups and small reads of win32hle; a cache and whole-file reads proposed).
- **2026-11-26, Enhanced defaults at 500 %** (owner): draw_far, course_lod, lod_far, view_far (SR2_ENH and
  the start screen's table); Riviera on the PC draws the same at 500 and 1000 %. The card's graphics.txt
  keeps the owner's own values (1000 everywhere).
- **2026-11-26, Riviera's popping: the adaptive detail stuck at its floor** (owner): course.md « Riviera's
  far buildings popping ». PC probe: 500 % = 1000 % on Riviera; at the floor (0.8) the scenery pops at
  100-150 units, nearer than the game. The card's log: the start-up's loads put the pressure at 1
  before the first race. A load frame (>200 ms) now resets the pressure to 0; the way back up faster
  (20 frames under 14.5 ms a notch, was 60 under 13.5); floor 80 % kept (owner). Console: to measure.
  Podium HLE paused (study/wip.md « Podium's remaining routines »).
- **2026-11-26, the VPK's images** (owner): platform/vita/logo/ (README.md: icon0 128x128, bg 840x500,
  startup 280x158, pic0 960x544, 8-bit indexed PNG), packaged by the Makefile through tools/logo.sh
  (checks size and format, writes a minimal template.xml); the images git-ignored. Model: the
  daytona-arcade-recomp project's logo_livearea.
- **2026-11-26, TODO.md checked against what was done** (owner): ticked the wide2d path (NEXT 2), the
  Classic / Enhanced start screen and A/B (owner requests 3, Ideas), draw_far's console look, the far
  plane; the fog's end marked not to do. Still open: Champagn 0x10009760, 0x1000fb10, 0x10003c30,
  0x10003010; the release crash's window-mode search; core 1; the lamps' off bits; question #30.
- **2026-11-26, Vita packages of 87bbb45** (the wide walk), on the card (copied, md5 checked): sr2_diag.vpk c13acc8e (probe, bench),
  sr2_diag_enh.vpk ae9efee9 (probe, Enhanced, bench), sr2.vpk a371cd9a (release); build/vita_pkg_keep/*_87bbb45_*.
- **2026-11-26, a global fog colour tested** (owner's question; course.md « A global change of the
  fog's colour »): scaling or offsetting the fog's colour only moves it away from the sky beside the
  fogged scenery (error 7.92 levels unchanged, 10-15 with ×0.95/×1.05 or ±3-6). Not added.
- **2026-11-26, the « soft limit » at 1000 % and the fog's colour** (owner's questions; course.md
  « What still limits the view at 1000 % »): measured, the limit is the game's fog (end 118-186
  units by course), not a cut: at 1000 % the vertices reach 500-1000 units, at 2000 % the same
  (+1 % at most); with the fog off the far rows of trees are all there. Past the fog's end the
  scenery is drawn flat in the fog's colour, which is not the sky's: at 1000 % those shapes show
  on the sky. The fog's colour equals the oracle's within 1 level on every course (exact and fast
  builds). Nothing changed: the fog stays the game's (owner).
- **2026-11-25, run110** (the specular kinds, the clock skip, 0x10018ed0; performance-facts §4v;
  traces/vita_card_2026-11-25): traces equal to run109 over every step. Single-step frames 10.62 →
  **10.36 ms**, over 16.67 ms 384 → **195 (0.82 %)**: Riviera 2.12 → 1.01 %, podium 8.78 → 3.86 %
  (76 of 82 within +10 %). The 2-step frames 138 → 29 ms (two real steps). Over 20 ms: loading only.
- **2026-11-25, wide2d's quad path native** (owner: the podium, part 2): MGameD3D 0x10005120
  (wide2d.c, docs/game/hle/MGameD3D/wide2d.md): the plain draws and the centred or stretched quads;
  declines one edge (extend), HUD frames (anchor), bg pending, trace, the bar. The object's fields read
  on the patched bytes (the asm's own layout counted by hand gave the width table 12 bytes early).
  Check 0 differ over 974 707 calls, 424 524 of them at 1280x720 (scenarios/study/champ10_1_1280x720:
  the scaled path runs only off 640x480). How many podium quads it declines: the console's probe.
- **2026-11-25, sr2-patcher's texture scan native** (owner: point 4 of the mid-race slow frames): the
  lift had a copy of the scan (0x10018d82) inside the texture create 0x10003f90 (a goto: no HLE entry,
  the probe's « 4.49 ms own » of 0x10003f90). analysis/MGameD3D/tail_starts.txt makes the jump a tail
  call (2 lines of the lift changed; exact build = the oracle's baselines, gate 1, traces/ex16_*).
  texscan.c hle_18d82: the walk natively, then the create's rest as the lift's tail. Checked at
  0x10004129 (check builds only: the rest makes surfaces and cannot run twice): 0 differ.
  The rest of 0x10003f90 is DirectDraw calls (timed apart as imports): nothing more to take there.
- **2026-11-25, grid_pass2's fold** (owner: « oui »): exe 0x4547b0's items but the last write only
  their result (grid.md « The fold »); check champ10_1 5 944 calls 0 differ; fast traces = cn_*.
- **2026-11-25, run113** (the bench of 114f1b3, classic; performance-facts §4x): 10.36 → 10.28 ms,
  over 16.67 ms 0.82 → 0.65 %; podium 14.12 → 12.17 ms (3.86 → 2.49 %); Riviera unchanged; the
  finishes of races 1-2 −15/−12 ms and their next frames −9/−23 ms, race 3's unchanged (❓). run112
  was not a measurement (the old probe app still installed, Enhanced graphics chosen).
- **2026-11-25, Enhanced defaults at 200 %** (owner): draw_far, course_lod, lod_far, view_far default
  to 200 % in Enhanced (the start screen's table, platform/vita/screens/graphics.c, and the
  --enhanced builds' SR2_ENH defaults); Classic and every PC test unchanged (100 %). A graphics.txt
  already on the card keeps its values.
- **2026-11-25, the freeze kept at a texture swap** (owner, point 1 after run111): the « texture made
  mid-race » frames are each race's finish (14 textures released, 3 made, 600-1 900 frozen copies
  dropped). fz_reset (src/dx6/d3d/freeze.c) keeps them when the course words are unchanged and
  the frame has had < 32 texture events (option fz_keep_on_swap); stage loads reset as before.
  Traces and shots = f16_* (k16_*), shots after each finish equal with the option 0/1 (fk0/fk1).
  performance-facts §4w. To measure on the console.
- **2026-11-25, scripts/prepare_game.py** (owner: a tool players use on their discs): one file, Python
  3.11+ stdlib: finds the discs, downloads sr2-patcher 0.9.1's two files at the pinned commit (the
  script and net/MGNetWk.dll, which its --install's default patches need) checked by SHA-256,
  installs, rips, patches (all but EXCLUDED), checks the MD5s (README.md « Your game files »).
  patch_game.py now runs its steps with the project's clone and refuses to go on if its constants
  differ from manifest/raw-comparison.toml and builds.toml. The owner's other European dump
  (games/other_ISO, Redump .cue split tracks): the same 3 971 game files but the music's samples
  (aligned differently, same sizes); fast16 traces and shots = f16_* on probe, menus, arcade, SALU
  (traces/oth_*, tests/oracle/common.py SR2_GAME_DIR). Languages: French, German, Italian, Spanish
  install the same game files (HELP/ and README.txt only); SR2_MSG.dll is the same in all; the
  game is in English in every language (menus are pictures). Japanese: sr2-patcher 0.9.1 refuses
  its files (OPTIONS.TXR sheet 4), left out. SR2_LANG (platform/common/shims.c; the Vita's options
  lang 0-4) gives the game's GetUserDefaultLangID (exe 0x4272b0 → [config+0x60]): menus traces and
  shots unchanged in fr, es, de, it (traces/l*_menus).
- **2026-11-25, run111** (performance-facts §4w): the podium's 0x10005120 4.55 → 3.73 ms (33 quads a
  frame left lifted: one edge, extend), podium work 16.21 → 14.56 ms; the grid's fold 0.40 → 0.28 ms
  in Riviera; the scan 6.6 → 0.8 ms in the slow frames. The mid-race spikes: start + 2 (110-150 ms)
  = the render thread uploading the race's textures (render_wait); a texture made (37-63 ms) =
  Surface4::Release → fz_reset (a sync and the whole freeze cleared, the next frame copies all
  again); start + 180 (47-78 ms) = ❓ ~45 ms with no lifted code, MGAudio's CreateThread there. The
  music idea was wrong for the bench: the sound is off there (DirectSoundCreate fails).
- **2026-11-24, MGameD3D 0x10018ed0 native** (owner; sr2-patcher's texture scan, a pixel's channels,
  ~20 000 calls in a slow frame where a texture is made mid-race): texscan.c, 162 of 500. Check 0
  differ over 26.9 M calls, fast = cn_* (traces/tsc_*, tsf_*). NEON: only in its caller 0x10018d82
  (a patcher detour ending in `jmp ebp+0x4129`), gain 🔶 under 1 ms on 45-80 ms frames: not done.
  The check build's champ10_1 diverged once under load, not again (study/questions.md). On PC no
  file is opened during races 1-3: the mid-race spikes are not file opens (traces/fl_champ10_1).
- **2026-11-24, the bench's 2-step frames were the harness's** (owner: « pics de frames lentes »):
  every lockstep frame with a catch-up step waited 166 666 clock reads (~120 ms on the Vita: 91
  frames of champ10_1). Fixed (gate.c asks harness.c's `sr2_harness_clock_skip`; Linux traces =
  cn_*, traces/clk_*). Real numbers without them: run109 10.66 ms, Riviera 12.63 ms 4.05 % over
  16.67 (was read 15.97 ms, 6.64 %). The real slow frames: Riviera's heavy views, the podium,
  loading frames (race starts, mid-race texture and file loads 45-80 ms): performance-facts §4u.
  To rebuild sr2_diag for the console with it before the next bench.
- **2026-11-24, the lighting left lifted made native** (owner): 0x1000cce0 / 0x1000cd30 now take the
  specular kinds 0x1000c890 / c8b0 (c680's colour, +0x30 | 0xffffff, c8b0 then c2d0; lighting.c
  `light_kind_at`, c680_at moved from faces.c), deferred to the render thread's CPU (`c680_pure`).
  Riviera ran 0x1000cce0 lifted once a frame with them (0.14 ms incl, run107). GAMEHLE=check 0
  differ, MGameGL's declined calls 43 006 → 0 in champ10_1; fast traces = cn_* (traces/lkc_*, lkf_*).
- **2026-11-24, scenery missing at 1000 % (owner's night picture)**: two causes. (1) The fog is the
  game's (owner, 2026-11-20): past its end (~120 units in most races) the scenery is drawn in the
  fog's colour. (2) 0x47bdb0's `v` is the depth of 0x47bb00's section walk (5 or 10, not a variant
  as believed): Riviera reached 21-32 of its 59 sections at 1000 %, all at depth ×4 (a temporary
  count). Now the pushed depth is ceil(v × draw_far's factor) (course.c, course.md « The walk's
  depth »). At 100 %: arcade, champ10_1 = cn_* (traces/wd100_*); at 1000 % champ10_1 s15000,
  s19000, s23000 show more far trees than before (traces/wd1000_* against y1000_champ10_1). A
  `fog_far` (the fog moved with draw_far) offered to the owner, not done.
  Release of 4bdb7f8 to copy (the card was unplugged): sr2.vpk 34b97654
  (build/vita_pkg_keep/sr2_depth_34b97654.vpk, --release --fast-inaccuracy).
- **2026-11-24, the lit skip** (owner: « oui fait le », despite the study's 🔶 0.1-0.25 ms): under
  `scene_skip=1` a lit item is sent from its record too (option `scene_skip_lit`, 1 by default). Its
  lighting is made again at each replay by MGameGL/mesh.c `lit_prep` (what 0x1000d440 writes before
  its draw, then the snapshot of the lights of now, cce0_defer, shared with hle_cce0); skip.c checks
  the source as fz_decide does. PC fast build: probe, menus, arcade, arcade_v2, SALU, champ10_1 =
  cn_*, gate 1 24/24 (traces/lsk_*); lit items 12.4 % (arcade_v2) and 20.8 % (champ10_1) of those
  sent. An unlit item is no longer kept when a lighting call came during it. Next: the console's
  bench: runs 108-109 (scene_skip=1, lit on / off): 11.24 / 11.21 ms, no gain (performance-facts §4t).
  options.txt on the card restored.
- **2026-11-23, the lit items studied** (owner: avoid d3d_draw for dynamically lit objects): study
  option `scene_lit_stat` (objects.c, d3d/skip.c, MGameGL/mesh.c timed parts, off by default, no cost
  off). With the render thread on (as the console) a lit frozen item costs core 0 ~0.9-1.05 µs on the
  PC (unlit 0.63-0.70), its lighting already on core 1: a lit skip would give 🔶 0.1-0.25 ms a frame at
  most; not done (scene_skip.md « The lit items »). The tests without the render thread put the
  lighting inside d3d_draw (26-31 µs): read the PC's per-draw times with SR2_GFX_THREAD=1.
- **2026-11-23, the zones exact; the console's probe run107** (sr2_diag f5d0fbc8, classic, hp_mode 3,
  champ10_1; traces/vita_card_2026-11-23b): the real times **11.54 ms a frame, 4.58 % over 16.67 ms**
  (the frames without the probe, measured); the probe 131.9 ns a call measured (calibration 35 hot,
  118 cold: the real cost is the cold one), 1.07 ms a probed frame. Slow frames: Riviera (steps
  18000-21000, 10-19 %) and the podium (22000-24000, 22-47 %). Riviera corrected: MGameD3D's draw path
  2.14 ms, sphere tests 0.52, 0x4547b0 0.40, mesh_draw 0.36 own; the podium: the draw path 2.70,
  sr2-patcher's wide2d (0x10005120, 0x10017c94, 0x10017de9) ~2 ms. exe 0x4287a0 (2 898 calls a frame
  in Riviera) is the gate's clock read in its wait loop: idle time, not work; not to skip. Zones:
  the circle lists read exactly (course.md « The visibility zones »).
  On the card (2f7760d, 2026-11-24): sr2_diag.vpk 4b57c640 (classic bench, the lit skip; options.txt
  `scene_skip=1`, `scene_skip_lit=1` appended, the old file in traces/vita_card_2026-11-24).
  Before (a83b353): sr2.vpk 3f1e3c5e, sr2_diag_enh.vpk 1d70da5a; sr2_diag.vpk f5d0fbc8 (d81ac59).
- **2026-11-23, the course's visibility zones under draw_far; settings to 1000 %; the probe in one run**:
  0x485210's zones (course.md « The visibility zones ») kept the other zones' pieces out whatever
  draw_far: the mask now takes the zones within draw_far's extra distance (champ10_1 400 %: +21 %
  scenery drawn; 100 % = cn_*). Vita Enhanced options up to 1000 % (owner; the far plane ~2 400 m at
  1000 %: depth precision to watch). Probe hp_mode 3 (default): a bench frame on, one off; bench.csv
  hp, hp_calls; `probe_cost.py bench` gives the real times, the cost a call and the corrected profile
  from ONE run (PC arcade: traces and shots = cn_*, 5.8 ns a call, traces/hp3_arcade).
  Packages of d81ac59, to copy (the card was not mounted): sr2_diag.vpk f5d0fbc8 (the probe, not
  enhanced, hp_mode 3), sr2.vpk 66f50f53, sr2_diag_enh.vpk d3aa8016 (build/vita_pkg_keep/*_d81ac59_*).
- **2026-11-23, the adaptive detail measures the work, the GPU apart** (owner: cores nearly idle, the
  detail at its floor): src/dx6/d3d/detail.c far_adapt now takes the busier of core 0 (its frame less
  its wait for the render thread) and core 1 (its lists less the present: hal_gfx_times, gfx_thread.c);
  a frame over 17.5 ms with both under 15.5 ms is a GPU miss, a notch only in 3 of the last 8 frames.
  Floor (draw_min 80) and the way up unchanged (owner). A line every 300 frames: « [d3d] adaptive:
  pressure, factors, core 0, core 1, period, GPU misses ». PC (llvmpipe, slow) at 400 %: misses
  236-291 of 300, the floor: the mechanism shown, not the console's numbers. The release writes no
  sr2.log unless options.txt `log=1` (owner: the players' cards). The console's probe run106
  (classic, hp_mode 1): calibration 36 ns a call (cold 120, off 11), the probe ~0.3-1.0 of 13.3 ms a
  frame (traces/vita_card_2026-11-23). On the card: sr2.vpk e0c89a61, sr2_diag_enh.vpk 3999ee8b
  (0f89a24 + these; build/vita_pkg_keep/*_0f89a24p_*).
- **2026-11-23, draw_far's later cuts** (owner: no difference at 400 % on the console, popping): the
  nodes' tests in 0x47c050, the native quads, the grid pass and the sprites follow draw_far
  (course.md). On the PC 400 % draws +30-65 % scenery, the crowd farther; shots barely change (fog,
  ground). Lead for the console ❓: the adaptive detail (on in Enhanced) climbs at any frame over
  15.5 ms and comes back only after 60 frames under 13.5 ms, down to draw_min 80 % (below the
  game's): its « [d3d] the adaptive detail » lines in sr2.log will say.
- **2026-11-23, platform/vita tidied** (owner): system/, screens/, speed/, measure/, tools/, config/
  (platform/vita/README.md « The folder »); the Makefile by vpath and -Isystem -Iscreens; every path
  in the docs and tools/layout/gen_order.py's NATIVE_SRC updated. The release builds and links
  (build/vita_tidy.log). On the card: sr2_diag.vpk cbc426aa (the probe, not enhanced: hp_mode),
  sr2.vpk c61f377c, sr2_diag_enh.vpk 8951d5d0, all of cf582fa (build/vita_pkg_keep/*_cf582fa_*).
  The paths in the study scenarios' comments and src/hle/hle_helpers.h followed in the next commit.
- **2026-11-23, the probe's own cost** (owner): `hp_mode` 0/1/2 (off in the same binary, on, a window
  each), a calibration line at start, `F` lines per window, study/tools/probe_cost.py (correct, fit,
  windows); platform/vita/README.md « The probe's own cost ». PC: champ10_1 traces and shots = cn_*
  in the three modes (traces/hpm*_champ10_1); the PC's calibration is a few ns, noisy (the console's
  is the one to read).
- **2026-11-23, draw_far for the course's objects** (owner: crowd and animals late at 400 %): the
  objects' wake/draw threshold [[0x50afdc]+0x88] and the near models' distance times draw_far's
  factor, the cars keep the game's (docs/game/hle/exe/view.md « draw_far for the course's objects »).
  Changes the state when draw_far is not 100 %; at 100 % = cn_*. Vita menu: a held direction repeats
  (400 ms, then 80 ms, 30 ms after 1.5 s), a click at once (ui.cpp pressed). The visible level-of-detail
  changes at 400 % on the console: likely the adaptive detail lowering course_lod first (p 0-0.5)
  when frames pass 15.5 ms ❓ (to test with « Adaptive detail » off).
- **2026-11-23, course_lod in the section walk**: 0x47bb00 (arcade's path) ignored course_lod, so the
  Vita's « Course detail distance » did nothing there; fixed (course.md). The skip's PC measure (game
  thread's instructions, lockstep): arcade_v2 −0.12 %, champ10_1 −0.28 % (~21 k / 57 k a frame): small,
  as the frozen draw was already cheap; the console bench will say.
- **2026-11-23, the scenery's skip without d3d_draw** (`scene_skip`, 0 by default; docs/game/hle/exe/
  scene_skip.md « The skip »; src/dx6/d3d/skip.c, objects.c sk_before/sk_after): a frozen unlit item's
  kept draws sent straight to the command list, mesh_draw and d3d_draw not run. Traces and shots = cn_*
  on six scenarios on and off, gate 1. 51-85 % of 0x46cfc0's items skipped (lit and recoloured ones
  refused). Core 1 unchanged by construction. Next: the console bench, then carry the colours (B).
  Vita Enhanced options: draw_far and view_far up to 400 % (owner), as course_lod and lod_far.
- **2026-11-23, what unfreezes the scenery or forbids the skip** (docs/game/hle/exe/scene_skip.md): only
  the writers (A) take a mesh out of the freeze, all told to it; the fades, the sky, the light cap
  (B) never unfreeze: a skipped draw must carry its colours; C (camera, fog, states, lamps, ids) is
  checked per item.
- **2026-11-23, the writers of model vertices rewritten** (owner: for the code's reading, before the
  scenery's short-circuit): exe 0x459610, 0x482080, 0x480460, 0x480790, 0x480c60, 0x4579d0,
  0x484a50, 0x414840 and Champagn 0x10004720, 0x10004cb0, 0x10006f20 now compute natively (kernels
  src/game/mesh.c; mesh_vertex's position and texture named); MGameGL 0x10003fb0 already was.
  GAMEHLE=check over arcade, arcade_v2, SALU, champ10_1: 0 differ each; fast traces and shots = cn_*,
  gate 1 (traces/wrc_*, wrf_*). Not split one routine per commit (readable layer rule 6): one shared
  kernel file, one check run for all.
- **2026-11-23, the check build links again**: GAMEHLE=check without FAST failed to link since
  2026-11-22 (cardraw.c calls obj_view_on, defined only under SR2_NATIVE_QUADS): a stub returning 0.
- **2026-11-23, which flows of the scenery are frozen** (owner: by bucket; study build `SCENETAG=1`,
  29 runs with fz_check=1, traces/stag_*; docs/game/hle/exe/course.md « Which of the scene's flows
  are frozen », study/log/2026-11-23.md). No frozen copy changed in any run. Buckets 1-12 are ~1 draw
  a frame (3, 4, 5, 8, 12 always frozen after probation; 2, 9, 10 never; 1, 6 no draw; 7, 11 empty):
  nothing to gain there. The frozen scenery is 0x46cfc0's items (58 draws a frame, 98.9 % unlit /
  94.1 % lit frozen) and bucket 0 (21 a frame). Each still runs its chain and d3d_draw on core 0.
  Next (owner's question): skip d3d_draw itself for those, not replay it (scene_skip's +2 %).
- **2026-11-22, draw_far for the course's sections and the cars' lamps** (owner: cliffs pop; the
  light of the cars passed pops). draw_far scaled only the objects' sphere test; now also bucket 0
  (170 m), the detail buckets (100 m, inside the fog's 120) and the sections' sphere test (MGameGL's
  far 160-240). Detail buckets 4, 5, 6 draw the RNG (arcade from step 1761): taken anyway, owner's
  choice, so **draw_far not 100 changes the game's state** (enhanced default 130); at 100 traces =
  cn_*, gate 1. The car method +0xcc is its lamps (0x44bf80), not its body: obj_view now adds the
  lamps of a car out of view (`cd_lamps`, the game's « already hidden » calls; the light manager keeps
  a lamp only when its reach meets the view): traces = the obj_view runs', the player's car lit from
  behind in dusk and rain shots. `view_far` adds far cars' lamps only (TODO). Detail:
  docs/game/hle/exe/course.md « draw_far », visibility.md « obj_view », study/log/2026-11-22.md.
- **2026-11-22, `obj_view` « Increase object view »** (owner: popping in 16:9, cars passed gone too
  early with their lamps; detail study/log/2026-11-22.md, docs/game/hle/exe/visibility.md
  « obj_view »). Measured at 1280x720: **the sphere tests' side planes are 2x too wide, not too
  narrow** (rect in pixels, focal in 640 units): not the cause. The causes: the scene list's quads
  dropped when one vertex is nearer than 0.1, and a car hidden when its centre is nearer than 1.2 m.
  Option 0/1 (owner: binary), 1 in enhanced builds, also on the Vita's Enhanced options screen.
  Quads: picture only (six scenarios = cn_*). Cars: not hidden for the logic either (owner's
  choice): the state differs from the game's when on (arcade RNG from step 2753), so .REP demos
  and replays recorded in Classic desync in Enhanced. Off: traces = baselines. A « drawn but hidden »
  variant draws nothing (0x442b30 skips a car marked 2): `view_far` probably draws nothing either
  (❓, TODO). Vita: not built, not measured (run105 to do).
- **2026-11-20 evening** (detail: study/log/2026-11-20.md):
  - **The data between the cores, counted** (PC, fast build, temporary `SR2_TM` instrumentation kept
    as build/tm2_measure.patch; performance-facts.md §4s): draw headers 1/3-1/2 of the command list
    (36-86 KB a frame), their 56 B lightset unused in 99-100 % of draws, viewport never changing;
    core 1 copies the held vertices again (36-88 KB a frame); vitaGL 200-300 KB a frame. Light
    snapshots small on the PC, their lights changing mesh to mesh (no dedup lever); textures no lever.
    Levers (a)-(e) in TODO « owner requests » 4. **(a)+(b) done**: a 32-byte record plus only the
    blocks that changed (d3d.c draw_rec / r_job): headers 321 → 74-96 B a draw (−70 to −77 %, podium
    90 → 21 KB a frame); fast traces and shots = cn_* (six scenarios, and with the render thread),
    exact = baselines and its own shots. Owner's order: a Vita test build of (a)+(b), then (c) and a
    build, (d) decided on those two results. **(c) done**: the light snapshot written into the list
    and read there by core 1 (copied at the list's end only if still current; hal.h
    hal_gfx_job_lives, hal_gfx_on_list_end in gfx_thread.c, the job queue, not the picture): fast
    traces and shots = cn_* (six scenarios, and three with the render thread). **(d) measured and
    dropped**: 55-75 % of the held copies end in merged runs (which must stay contiguous), net
    9-31 KB a frame (Riviera 8.6). Left on core 1: vitaGL's own copy, (e) L1. **(e) done** after
    gpubench cleared static_vbo (§1b, §4g corrected): platform/gl/gfx_gl/static.c, static_min 64
    (the size measured: 60-75 % of the frozen bytes), age 8, ban after 2, no delete while racing;
    PC fast traces and shots = cn_* (nine runs), ASan clean with the render thread; run99 to do.
  - **Release crash** (audio mixer, a host buffer past the guest window overwritten): pcrecomp PCR-46
    guard (4 MB past the window, logged once). ASan clean. Open: the window-mode PC build
    (build/linux_fast_win) on long scenarios to catch a writer past the window.
  - **Hot code placement**: the slim order (gen_order.py --slim, 69 natives + 49 lifted) kept: run92
    156 frames over 16.67 ms, run91 (wide) 418, run89 135 (performance-facts.md §4r2).
  - **Release start screen** (Classic / Enhanced / Enhanced options, platform/vita/README.md);
    enhanced defaults draw_far and view_far 130 %, course_lod and lod_far 150 %; the **adaptive
    detail** (course_lod, then draw_far, then lod_far down to 80 %, fast drop, slow rise): run94
    enhanced 325 frames over (run90 fixed 785, classic run92 156), the podium 235 at the floor (§4r3).
    **The fog is the game's in every mode** (a fade tied to draw_far was tried and removed).
  - **The PS Vita's keyboard for text fields**: exe 0x47ecd0 ([[outside]], declines) +
    platform/vita/screens/ime.c (docs/game/hle/exe/textentry.md). PC menus equal; untested on the console.
  - **Core 1, exact**: the GPU light once per generation (piste 1), 32-byte hal_vertex in fast
    builds (piste 2), normals and uv verdict in the copy pass (piste 3). PC traces and shots equal.
    run95 (pistes 1-2): core 1 8.07 → 7.97 ms, podium 12.43 → 12.28, frames over 515 → 507;
    core 0 within noise (performance-facts.md §4r4). Piste 3: sr2_diag cc12e4ad on the card, run96.
  - **Cleanup**: carparts.c split (cardraws.c, careffects.c), visibility.c (scene.c), MGameGL
    device.c (device2.c), d3d.c (d3d/detail.c): includes only, the same translation units.
  - Open (owner): the « online » entry must do nothing (TODO « owner requests » 1); core 1 next
    pistes (TODO 4); the podium's lifted code (wide2d, Champagn, Record).
- **2026-11-20, the course map and the code's placement**: the map before a race 16.67 → 12.88 ms
  (MGameGL 0x1000cf30's faces in NEON lanes, §4q); the podium's people (Champagn 0x10006e10) native.
  **The placement of the code moves the console's times by 0.1-0.2 ms** (run88: 1.7 KB of padding
  alone); the race's hot code now linked first in a fixed order (platform/vita/layout/order.ld from
  tools/layout/gen_order.py, -ffunction-sections, §4r): **run89 10.84 ms the whole run (best),
  Riviera heavy 15.31, frames over 16.67 ms 113 (Riviera 5, podium 93)**. Regenerate the order
  after a change to the hot set. Earlier « no gain » / « small loss » readings mixed placements:
  to re-measure with the layout fixed. Owner: render-side work for the podium not for now (earlier
  tries failed); the podium's core 1 ~17.7 ms stays the limit there. Next: the wide2d quad path
  (sr2-patcher, menus/map/podium), then re-measure the abandoned rewrites with the layout fixed.
  The release (LTO) placed too since gen_order.py --elf (§4r): `ux0:sr2.vpk` 86308f7b on the card
  for the owner's test in real play. Next owner feature: the Classic / Enhanced choice at start
  (TODO.md « Ideas »: ImGui, remembered, the pad).
- **2026-11-20, the heaviest lifted code in Riviera as Game HLE** (owner): the sprites' chain (exe
  0x46d560 + 0x46c140, MGameGL 0x1000f190, exe 0x485920) and the HUD (exe 0x429d70, 0x42d5d0); the
  cap raised to 500 (owner). run85 (90442bbb) against run80: 11.00 → 10.99 ms, within the noise;
  kept. Learned (performance-facts §4p): the dispatcher's hash must stay at 256 slots (1024 cost
  0.2 ms); x87 shims must compute in locals and set the window once; hle_touch the argument slots
  a routine writes. Checks: traces/p11f_* equal to cn_*, gate 1; p11c_* 0 differ but 0x429d70's
  3-4 a run in [0x5b2454] (its lifted element callbacks run twice by the check). Next in the HUD:
  0x42ac60, 0x42dba0, the list walk 0x4010d0 (sr2-patcher's hook inside). objects.md: 0x46d560 spec.
- **2026-11-20, prefetch along the quads and the objects** (owner: « que 1 et 2 »): sq_loop
  (0x46d240) and objloop.c's three loops (0x47af90, 0x47b030, 0x47b530) fetch ahead. run80:
  frames over 16.67 ms 393 → 245 (Riviera 76 → 32), Riviera heavy −0.23 ms, whole run +0.03
  (the early stages ~+0.1, not separated from drift; run81 quads alone worse). PC: traces/p4f_*
  equal to cn_*, gate 1; GAMEHLE=check traces/p4c_* the same counts as p3c_*. Riviera needs ~0.5 ms
  more; the podium (~280 slow frames) is the larger block (wide2d, owner's decision).
  Owner: a loss on light frames does not matter (slow frames are the target): kept as is.
- **2026-11-20, points 2 and 3 (owner: « fait que 2 et 3 »)**: run78 (probe 07a14513) saw inside
  mesh_draw (no dominant piece: ~1.5-2 µs of glue a routine a mesh, d3d_draw the rest) and
  scene_list_draw (three walks of a 2 000-entry list waiting on memory). Changes, exact by
  construction: 0x452570's scan and e30_defer's walk prefetched, 0x452570's walk of the empty tail
  skipped, strip_build prefetches the next node. **run79 (b729e58d): 11.36 → 11.00 ms a frame,
  Riviera heavy −0.59 ms**, trace equal (performance-facts §4o). PC: fast traces and shots equal
  to cn_* on the six scenarios, gate 1 24/24 (traces/p3f_*); GAMEHLE=check arcade and SALU the
  same counts as d2c_* (452570 and 425170 0 differ); arcade_v2 and champ10_1 check (p3c_*) were
  still running at the commit. Not taken: points 1 (d3d_draw's frozen path) and 4 (batching).
- **Game HLE**: 161 of 500 routines (cap raised from 200 to 500 by the owner, 2026-11-20), fast builds only (`analysis/hle/registry.toml`,
  src/hle/README.md; readable kernels in src/game/). 2026-11-16/17: 56 small hot routines and the
  cars' draws (TODO NEXT 0 steps 1-2), slower on the console at first (run67). 2026-11-18: why
  (each entry cost more than its body) and the fix a2.1-a2.4 (the dispatcher's set-up out of line,
  natives calling natives directly, icall_fn's cache, the memory base read once): src/hle/README.md,
  platform/vita/docs/performance-facts.md §4h.
  a3 lot 1 (2026-11-18 night): MGameGL's matrix methods in NEON lanes when the FPSCR is RunFast
  (fa80, f280, f370, f4f0, f580; f1d0/f160 copies): checked (traces/n1c_*, n1f_*); **run73: 11.37 ms a
  frame (run68 11.66), 854 frames over 16.67 ms (3.5 %, run68 1 036)**, performance-facts.md §4i.
- **How to optimise** (the method, the techniques, a checklist): docs/optimisation-methods.md (general; the Vita as the example)
  (2026-11-19).
- **The PS Vita** (platform/vita/README.md, platform/vita/docs/performance-facts.md,
  study/vita-optimisation.md): release and diagnostics apps (`build_vita.py`). **Bench champ10_1
  run68 (bf2e497's code): 11.66 ms a frame, 4.3 % of frames over 16.67 ms** (run65 12.05, run67 12.36).
  The step (« gate ») is still ~0.15 ms above run65's in the races: some of the 56 still cost there.
  Fast builds keep the FPU in RunFast, exact builds IEEE (docs/issues.md).
- **Heavy frames**: the bench's slowest slices are champ10_1's end screen (Champagn's podium);
  d3d_draw is ~1.2 ms of ~11 (run43), the game's drawing code per object weighs more (TODO NEXT 2, 3).
- **Adaptive detail** lowers twice as fast since 2026-11-21 (`adapt_rate` 2; back up unchanged): run104 (533d22f7): no measurable change against run103 (0.9 % both; Riviera's slow frames 111 → 102). 0x1000b600 never called: dropped.
- **run103 (enhanced, adaptive detail)**: 10.71 ms, 0.9 % over 16.67 ms = classic run102; run94 was 1.8 %.
- **MULTI-PLAYER** goes back to MODE SELECT (2026-11-21, gate.c sr2_no_lobby, every build).
- **mesh_compose 0x10003fb0** native since 2026-11-21 (b50/b90 inlined, NEON; check 0 differ, traces = cn_*); console bench to do.
- **TODO.md** brought up to date 2026-11-20 (NEXT 0 closed, fog closed, « Where it stands » from run98-100).
- **Known problems**: the menu titles cut at 720x540 (4:3) on the console (not the scissor;
  postponed); question #30 (a rare divergence of
  champ10_1 in the fast build on Linux, at step 21018 or 18574; reruns of the same binary equal).
- **Goal (owner, 2026-11-18): no frame over 16.67 ms; never an added frame of latency.** run68: 4.3 %
  over (the podium ~660 frames, Riviera ~285 of which 92 are bench spins). TODO.md top of NEXT.
- **2026-11-19, the per-object chain (not yet on the console)**: the HLE → HLE calls through the
  lifted entry made direct (visibility.c `method_at`, objloop.c `ocall`: nat_at first; mesh.c's
  three MGameD3D/MGameGL calls), MGameGL 0x1000cd30 (the texture-coordinate vertex loop) fused with
  its lighting and 0x1000cbe0, MGameGL +0xdc 0x1000f610 and +0xb8 0x1000f410 in NEON lanes, exe
  0x47e450 (a car's wheels) as Game HLE. Checked: GAMEHLE=check 0 new difference (traces/d1c_*,
  d2c_*), fast traces and shots identical to cn_* on six scenarios, gate 1 (d1f_*, d2f_*). Estimated
  0.2-0.3 ms a frame; **measured run76 (2026-11-20): −0.07 ms a frame (draw −1.0 %), Riviera −0.11 ms,
  podium ~0; over 16.67 ms 3.9 % → 3.7 %; trace equal** (performance-facts §4m). A third of the
  estimate. The probe now sees the natives (`n:<module>` records, options.txt `hp_seconds`, §4l);
  its package sr2_diag 973d4119 (build/vita_pkg_keep/sr2_diag_hotnative_973d4119.vpk) is on the card
  with `hp_seconds=2`. **run77 read (§4n): +51 µs of core 0 an extra draw in Riviera = exe natives ~17,
  d3d_draw ~10-15, mesh_draw ~10, lifted ~9; no single routine to rewrite. Next: d3d_draw's
  frozen short path (exact, ~0.5 ms), mesh_draw's inside on the probe, scene_list_draw's loop.**
  Owner (2026-11-20): points 2 and 3 only. Done first: the probe sees inside mesh_draw, strip_build's
  device calls and scene_list_draw (§4n « Seeing inside »); package sr2_diag 07a14513
  (build/vita_pkg_keep/sr2_diag_hotinner_07a14513.vpk) on the card with hp_seconds=2: run78, then
  rewrite what it shows (windows 207-209 vs 175-176 as in §4n).
- **Hot probe read (2026-11-19, run75, performance-facts.md §4j)**: Riviera's slow frames are twice
  the draws (~15 µs a draw + ~35 µs a lit mesh on core 0), 72 % of core 0 already in HLE routines,
  the lifted rest 3.6 ms over 314 functions; core 1 15.1 ms there. The podium: both cores ~17 ms,
  half its core 0 still lifted (MGameD3D 0x10005120 and the patcher's 0x10017xxx code, Champagn, Record).
  The MGameD3D part is sr2-patcher's wide2d (2D copied and scaled when the buffer is not 640x480:
  always on the console, never under the oracle): 1.77 ms a podium frame (§4j).
  Lights are already sent only when they change (the 1.7 KB a lit draw was the vertex copies).
  Slow frames are close to the line: Riviera all within +10 % (median +0.81 ms), podium 92 % within
  +10 %. grid_pass2 (double precision) and sprites (core 0 cull already native) are not NEON levers.
  Draws by origin and the HLE's lifted calls (§4k, probes `[hdb]` and `--edges`, PC): Riviera's heavy
  view +36 scenery draws (91 % frozen) and +13 opponents' car draws; 610 lifted calls a frame from HLE
  routines (~0.75 ms, spread), 919 HLE → HLE through the lifted entry (~0.1 ms).
- **Next** (TODO.md, top of NEXT): the per-draw path inside the HLE (d3d_draw, mesh_draw's lit path,
  0x418b00/0x47bed0's native parts) measured by laps then trimmed; the podium's lifted heads as
  Game HLE; then (d) Riviera's candidates, NEXT 2 the podium,
  NEXT 3 (course 2's step, the heavy frames' candidates), NEXT 4 (the lamps' inherited off bits,
  `--corrected`).
- **History**: each session's detail in study/log/; the narrative up to 2026-11-14 and every
  finished item in study/findings.md (« Moved from HANDOFF.md » there for the older states).

## On the card

- **On the card (032f8de, copied 2026-11-23)**: `ux0:sr2_diag_enh.vpk` bdfe2679 (enhanced bench:
  build/vita_pkg_keep/sr2_diag_enh_skip_bdfe2679.vpk) and `ux0:sr2.vpk` 7930db84 (release:
  sr2_skip_7930db84.vpk): the writers native, course_lod in the section walk, draw_far and view_far up
  to 400 % in Enhanced options, the scenery's skip compiled in but off. The skip's bench: two runs of
  champ10_1, options.txt `scene_skip=0` then `scene_skip=1` (traces must be equal).
- **On the card (84a849b, copied 2026-11-22)**: `ux0:sr2_diag_enh.vpk` 0572f9c9
  (enhanced bench: build/vita_pkg_keep/sr2_diag_enh_df_0572f9c9.vpk), `ux0:sr2.vpk` e4c06c39 (release:
  sr2_df_e4c06c39.vpk). They replace 1e924acc and b831124c below. run105 with 0572f9c9: more scenery
  drawn (the sections at draw_far), so a cost to watch; the trace differs from run104's by design.
- obj_view built (febbf78), replaced by the line above: `ux0:sr2_diag_enh.vpk` 1e924acc
  (enhanced diagnostics bench, obj_view on: build/vita_pkg_keep/sr2_diag_enh_ov_1e924acc.vpk), run105
  against run104 (533d22f7); `ux0:sr2.vpk` b831124c (release, obj_view on under Enhanced:
  build/vita_pkg_keep/sr2_ov_b831124c.vpk). The bench's trace will differ from run104's (the cars
  passed are no longer hidden for the logic).
- `ux0:sr2.vpk` 0f4237ec (0c481b5: adapt_rate 2, MULTI-PLAYER guard): the release, build/vita_pkg_keep/sr2_0f4237ec.vpk.
- `ux0:sr2.vpk` bbc6a60f: the release (start screen, adaptive detail, the keyboard, pistes 1-2).
  Release 027210c8 (replaced on the card by 96522cd4) (48aa6b0,
  build/vita_pkg/sr2.vpk = build/vita_pkg_keep/sr2_vbo_027210c8.vpk) with (a)+(b)+(c)+(e): the draw
  records, the light snapshot in place, the frozen meshes in GPU buffers (`static_vbo=0` turns the
  last off). bbc6a60f kept as build/vita_pkg_keep/sr2_p12_bbc6a60f.vpk.
- **On the card** `ux0:sr2_diag.vpk` = build/vita_pkg_keep/sr2_diag_mc_3ce49543.vpk
  (d0ee3a6, classic diagnostics bench, mesh_compose native): run102 done: trace equal to run101; total
  10.68 → 10.77 ms (noise/placement), over 16.67 ms 1.0 → 0.9 %; podium core 0 13.84 → 13.77 ms, its
  frames over 16.67 ms 71 → 40; core 1's slow frames 309 → 269.
- e1fca30a (2bec473, the ban on two give-ups within 60 frames): run100 done, trace equal to run98,
  core 0 +0.22 ms against run99 (placement 🔶), core 1 equal. Release 96522cd4 of that commit.
- `ux0:sr2_diag.vpk` f3e2c1a0 (b334a04): classic bench, HAL_LIGHTS_MAX 32 (§4s2): **run101 done**:
  trace equal to run100; 10.68 ms a frame, **1.0 % over 16.67 ms** (run100 1.9, run99 1.1); Riviera's
  core 1 −0.33 ms, core 0 −0.32 everywhere (placement 🔶), core 1's slow frames 250 → 309.
  traces/vita_card_2026-11-20/champ_run101.
- dd72f873 (build/vita_pkg_keep/sr2_diag_vbo_dd72f873.vpk): classic bench, (a)+(b)+(c)+(e) the frozen meshes in GPU buffers
  (static.c, static_min 64): run99 done: **core 1 −0.44 ms a frame, its slow frames 273 → 175, core 0
  −0.16**, no GPU wait added; the trace diverged at step 18569, the RNG first: question #30 (the fast
  builds' timing dependence) now seen on the console too (performance-facts §4s (e)). Riviera
  gained nothing: its meshes switch layout as its lights come and go and were banned at the second
  give-up; now banned only on two give-ups within 60 frames (PC: Riviera's draws from buffers +31 %).
- e2658d80 (kept in build/vita_pkg_keep/sr2_diag_recc_e2658d80.vpk): run98 done, trace
  equal to run97; core 0 −0.12 ms (Riviera 11.47 → 11.35, slow frames 65 → 36), core 1 −0.08,
  vita_bench 1.6 → 1.2 % over 16.67 ms (traces/vita_card_2026-11-20/champ_run98). run97 (1a8d9d36, (a)+(b)) done: trace equal, list −22 % (podium −39 %), slow frames core 0
  388 → 274, core 1 382 → 322, vita_bench 2.1 → 1.6 % over 16.67 ms (traces/vita_card_2026-11-20/
  champ_run97). Kept in build/vita_pkg_keep/ (sr2_diag_recab_1a8d9d36, sr2_diag_recc_e2658d80,
  cc12e4ad, b68bcc2b).
- `ux0:gpubench.vpk` (study/vita_gpubench, SRCH90010): run 1 read (performance-facts §1b): vitaGL's
  client-array copy ~3.5 µs a KB on core 1 (a buffer draw ~4 µs flat: the port's ~0.8-1.2 ms a frame
  🔶); every lifetime pattern, static_vbo's included, 0 of 600 frames wrong: static_vbo's cause is
  elsewhere (lit 48-byte stride, layout cache, VRAM full, thread). **Run 2 on the card** (part C:
  static_vbo with the fog attribute, lit 48-byte draws, textures, VRAM nearly full, a heavy frame,
  drawn on a thread of core 1; seven variants × reference / as it was / the plan): read, 0 frames
  wrong everywhere (performance-facts §1b): static_vbo cleared (« What not to re-propose »).
- `ux0:sr2_diag_enh.vpk` 1fefb5f5: enhanced bench, adaptive detail (run94).
- The bench's results: traces/vita_card_2026-11-20 (run83-94); on the card
  port/bench/out_champ10_1/runNN.

## What not to re-propose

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
