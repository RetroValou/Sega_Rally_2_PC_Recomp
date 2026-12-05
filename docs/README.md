# Documentation

| Page | Content |
|---|---|
| [building.md](building.md) | **building**: from a fresh clone to the Linux game and the PS Vita package |
| [../platform/vita/playing.md](../platform/vita/playing.md) | **playing on the PS Vita**: from your discs to the console, for players |
| [prior-art.md](prior-art.md) | what LEGO Island's decompilation and other projects do, and what we take from it |
| [design.md](design.md) | **binding**: goal, decisions, study/recompilation split, tree, milestones |
| [issues.md](issues.md) | bugs of the original, behaviour that matters for tests, Wine vs Windows |
| [readable-layer.md](readable-layer.md) | **binding** (D15): the hot routines as readable, typed C beside the lifted code: kernels, shims, proofs |
| [optimisation-methods.md](optimisation-methods.md) | how to choose and carry out a speed change on any platform: the loop, the techniques (calls, fusion, NEON, HLE, batching, other cores, the shared cache), a checklist |
| [m3-spike.md](m3-spike.md) | the M3 spike's report (2026-10-26): the lifted game natively on Linux, what was built and measured |
| **The game** — current knowledge, marked ✅ verified / 🔶 second-hand or deduced / ❓ open | |
| [game/overview.md](game/overview.md) | architecture, screens, builds, files and hashes, modules and exports |
| [game/runtime.md](game/runtime.md) | start-up, config, file loader, **frame loop and pacing**, RNG, threads, floats |
| [game/musashi.md](game/musashi.md) | the COM servers, DirectX calls, rendering, input, audio, network |
| [game/replays.md](game/replays.md) | replay formats, SALU.SR2, use as the oracle |
| [game/formats.md](game/formats.md) | file formats |
| [game/address-map.md](game/address-map.md) | addresses: verified table, then second-hand map, other builds |
| [game/code-layout.md](game/code-layout.md) | game code vs statically linked MSVC library vs C++ exception funclets, per module |
| [game/x87.md](game/x87.md) | floating point: inventory, precision in force, C vs x87 per site (in progress) |
| [game/patcher.md](game/patcher.md) | sr2-patcher, and the patches allowed in `games/Raw_Comparison` |
| [game/sources.md](game/sources.md) | where each kind of fact comes from, verification log, corrections |
| [game/hle/README.md](game/hle/README.md) | what each Game HLE routine computes, one page per subsystem, and its role in the game |
| **Testing** | |
| [testing/oracle.md](testing/oracle.md) | setup, running, the hook, measured properties, the recompiled side's contract |
| [testing/trace-format.md](testing/trace-format.md) | `trace.txt`, `events.txt`, `fp_<name>.bin` |
| [testing/ddraw-record.md](testing/ddraw-record.md) | the DirectDraw / Direct3D call recorder (`run.py --ddrec`), the corpus `src/dx6` is tested against |
| [testing/before-you-start.md](testing/before-you-start.md) | **binding**: the questions to answer before working on a function or subsystem |
| [testing/recomp-tests.md](testing/recomp-tests.md) | **binding**: the five test levels of the recompilation and their order |
| [../tests/oracle/scenarios/README.md](../tests/oracle/scenarios/README.md) | scenario syntax |
| **Platforms and speed** | |
| [../src/dx6/README.md](../src/dx6/README.md) | DirectX 6 reimplemented over the platform layer |
| [../src/hle/README.md](../src/hle/README.md) | the Game HLE routines: files, how they are called and checked, the generated list |
| [../platform/linux/README.md](../platform/linux/README.md) | the native Linux host |
| [../platform/vita/README.md](../platform/vita/README.md) | the PS Vita build: packages, options, the bench |
| [../platform/vita/docs/performance-facts.md](../platform/vita/docs/performance-facts.md) | **read before any Vita optimisation**: the console's measured costs, what each change gave, the traps |
| [../platform/vita/docs/pipeline.html](../platform/vita/docs/pipeline.html) | how the game runs on the Vita: cores, a draw's path, latency, sound (French) |

Open questions: [../study/questions.md](../study/questions.md). Session
logs: [../study/log/](../study/log/).
