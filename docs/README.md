# Documentation

| Page | Content |
|---|---|
| [prior-art.md](prior-art.md) | what LEGO Island's decompilation and other projects do, and what we take from it |
| [design.md](design.md) | **binding**: goal, decisions, study/recompilation split, tree, milestones |
| [issues.md](issues.md) | bugs of the original, behaviour that matters for tests, Wine vs Windows |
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
| **Testing** | |
| [testing/oracle.md](testing/oracle.md) | setup, running, the hook, measured properties, the recompiled side's contract |
| [testing/trace-format.md](testing/trace-format.md) | `trace.txt`, `events.txt`, `fp_<name>.bin` |
| [testing/ddraw-record.md](testing/ddraw-record.md) | the DirectDraw / Direct3D call recorder (`run.py --ddrec`), the corpus `src/dx6` is tested against |
| [testing/before-you-start.md](testing/before-you-start.md) | **binding**: the questions to answer before working on a function or subsystem |
| [testing/recomp-tests.md](testing/recomp-tests.md) | **binding**: the five test levels of the recompilation and their order |
| [../tests/oracle/scenarios/README.md](../tests/oracle/scenarios/README.md) | scenario syntax |

Open questions: [../study/questions.md](../study/questions.md). Session
logs: [../study/log/](../study/log/).
