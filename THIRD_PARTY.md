# Third-party components

Every component used by the project (rules.md #11). None is committed: all
are fetched and pinned into `extern/` by `scripts/setup.py` (archives by
SHA-256 in `manifest/deps.sha256`, repositories by tag and commit).

What ends up inside a built game, and whose notice goes with a distributed binary:
- **Linux** (`build/linux/sr2`): pcrecomp's runtime (MIT) and SDL3 (zlib).
- **PS Vita** (`sr2.vpk`): pcrecomp's runtime (MIT), vitaGL, vitaShaRK (LGPL-3.0),
  SceShaccCgExt (GPL-3.0), math-neon (MIT) and Dear ImGui (MIT). Because of
  SceShaccCgExt the Vita binary is GPL-3.0 when distributed, its source being this
  repository (the exception to rules.md #11, owner, 2026-10-31). The repository itself
  stays MIT.
- **Nintendo Switch** (`sr2.nro`, design D16): pcrecomp's runtime (MIT), libnx (ISC), Mesa,
  libdrm_nouveau and glad (MIT), devkitA64's newlib and libstdc++ (their runtime exceptions).
  No copyleft library: the Switch binary needs no exception to rules.md #11.

Everything else below is a development tool: it builds, tests or studies the game and is
never linked into it.

| Component | Version / commit | Source | Licence | Use | Changes |
|---|---|---|---|---|---|
| sr2-patcher | tag `v0.9.1`, commit `6a13f59f09661bc5ce1170133c7bba178f389952` | https://github.com/pairomaniac/sr2-patcher | MIT | builds `games/Raw_Comparison` (install, music rip, its default patches but the exclusions of `manifest/raw-comparison.toml`); its documentation is a second-hand source. Its x86 code in the patched modules is part of the recompilation target (rules.md, goal): lifted with them into every native build (in `generated/`, not in this tree), and three of its routines are rewritten as Game HLE shims in `src/hle/` (`MGameGL/widescreen.c` from `asm/wide.asm`, `MGameD3D/draw.c`, `Title/bgrow.c` from `bgrow.asm`; names `patcher_*` in `analysis/*/symbols.toml`), written from what the code computes. MIT allows reading, rewriting and distributing it; its notice ships with the binary (the Vita's vpk: `licenses/sr2-patcher.txt`, since 2026-11-09) | none to the patcher; run as is |
| Wine (Kron4ek build) | 10.0, `wine-10.0-amd64-wow64.tar.xz`, SHA-256 `aeebbbf239e548f0136f1cd72a2e109dd9a572a8f703da3c09fa40d74d5c255f` | https://github.com/Kron4ek/Wine-Builds/releases/tag/10.0 (Wine: https://www.winehq.org) | LGPL-2.1-or-later | runs the original game (the oracle), development only | none |
| pcrecomp | commit `944e296fbcd7f7b71ccf2a0549c2d620c5719456` (2026-10-24) | https://github.com/sp00nznet/pcrecomp | MIT (one zlib-licensed Python port inside, `LICENSES/blast-zlib.txt`) | the lifter (design D9, owner 2026-10-25); since the M3 spike (2026-10-26) also its `runtime/win32hle` and `runtime/recomp32` headers, **compiled into the native binary** `build/linux/sr2` (MIT: its notice ships with any binary we distribute); nothing of it is in this tree | `patches/pcrecomp/*.patch`, 47 patches (PCR-1 … PCR-48, PCR-43 withdrawn): lifter fixes, the translator's `--seed-functions`, `--tail-call-starts`, `--reloc-symbol` and `--computed-ret`, SSE estimates through a helper, and the hooks a hybrid host needs (call sites, jump slots), win32hle's DLL unload, XInput as a system module, .ini files as Windows reads them, guest paths that keep links, a guest memory window for small 32-bit hosts, the PS Vita's and the Switch's newlib, an MCI answer without a CD, speed options for the lift (registers as locals, plain memory, 32-bit divisions, small `rep movs` copies inline); `src/dx6/dsound.c` is derived from its `runtime/win32hle/dsound.c` (MIT, the mixer and the buffer methods, moved onto `src/hal`; the notice ships with the binary as above); each listed in patches/modification_pc_recomp.md, applied by setup.py, kept local (not sent upstream) |
| psp2_gpucrash_parse | 0.8.0, commit `ac2a213bdaa5d17f12e8723c4a3728a401356f22` | https://github.com/shoui520/psp2_gpucrash_parse | MIT | reads the PS Vita's GPUCRASH core dumps (platform/vita/README.md « A crash on the console »); a development tool, run with the venv's Python, never linked or shipped. Its code read before the pin (2026-11-12): Python's standard library only, no network, subprocess only for VitaSDK's objdump/addr2line; its register decoding is described as taken from the console firmware's own diagnostic tables | none |
| Ghidra | 12.2 (`ghidra_12.2_PUBLIC_20261016.zip`), SHA-256 `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67` | https://github.com/NationalSecurityAgency/ghidra | Apache-2.0 | static analysis (study) | none; its bundled Jython extension (`Extensions/Ghidra/*_Jython.zip`, Jython licence: PSF-style, `licenses/Jython_License.txt`) is unpacked into `Ghidra/Extensions/` by `setup.py` for `study/ghidra/*.py` |
| Eclipse Temurin JDK | 25.0.5+8, SHA-256 `68982529869257d0ee6b824ec5aa270ff8b118bb438670da0b97ebdab178d7fb` (matches Adoptium's) | https://adoptium.net | GPL-2.0 with Classpath Exception | runs Ghidra | none |
| SDL3 | tag `release-3.2.0`, commit `535d80badefc83c5c527ec5748f2a20d6a9310fe` | https://github.com/libsdl-org/SDL | zlib | Linux platform layer (`platform/linux`, M3): built statically into `build/sdl3` and **linked into the native binary** (its zlib notice ships with it) | none |
| VitaSDK | release built 2026-08-25 (`/usr/local/vitasdk/version_info.txt`: newlib `64aa7aa3`, pthread-embedded `11d2e572`) | https://vitasdk.org | toolchain GPL with runtime exceptions; newlib BSD-like; stubs MIT | the PS Vita build's compiler, C library and system stubs (`platform/vita`); a system prerequisite, like gcc, not fetched by setup.py | none |
| vitaGL | commit `e1473ffa06246ca283a923cc4b92b0fbc80ec897` (2026-11-08; dca4b9d until 2026-11-13), built by `scripts/setup_vita.py` with NO_DEBUG, HAVE_VERTEX_LAYOUT_CACHE, HAVE_SHADER_CACHE, TEXTURES_SPEEDHACK, INDICES_SPEEDHACK, HAVE_CUSTOM_HEAP (until 2026-11-02: VitaSDK's package, `libvitaGL.a` SHA-256 `3951790500a3d68018653ec31d6a15e1db1610fa7e1fb06a01211c59748c0566`, still the fallback) | https://github.com/Rinnegatamante/vitaGL | **LGPL-3.0** | OpenGL on the Vita's GPU for `platform/gl/gfx_gl.c` (design D11), **linked into the Vita binary** (rules.md #11 exception) | none |
| vitaShaRK | commit `df24065e65098b2d1ac533760109ad4367573f28` (2026-08-22), `scripts/setup_vita.py` (fallback: VitaSDK's package, SHA-256 `07f5170dd75696ce8b399fa3781aecc2a892f29d071a437a4fd608789a0bd49b`) | https://github.com/Rinnegatamante/vitaShaRK | **LGPL-3.0** | vitaGL's shader compiler on the console (it loads the user's `libshacccg.suprx`), linked into the Vita binary | none |
| SceShaccCgExt | commit `fb0e9d338525b067f3679ab33571323336493cca` (2026-07-29), `scripts/setup_vita.py` (fallback: VitaSDK's package, SHA-256 `dce6a5b777eb34fad8f52be9832c70c2c894e42104d4ffe561171cd8a06e1d15`) | https://github.com/bythos14/SceShaccCgExt | **GPL-3.0** | vitaShaRK's extension of the shader compiler, linked into the Vita binary: makes it GPL-3.0 | none |
| math-neon | commit `0faab814782c071ff4015527f1ca955ab1ccc470` (2020-07-05), `scripts/setup_vita.py` (fallback: VitaSDK's package, SHA-256 `82450b6560b2175e19440dbef79bb5f43080e5d9eebad5e5d35f32622d3e00b8`) | https://github.com/Rinnegatamante/math-neon | MIT | vitaGL's maths, linked into the Vita binary | none |
| Dear ImGui | tag `v1.92.9b`, commit `f1cc2ae15e53a861a874c3034aae6798fde194ab`, fetched by `scripts/setup_vita.py` into `extern/imgui` | https://github.com/ocornut/imgui | MIT | the PS Vita's own screens (`platform/vita/screens/ui.cpp`: « Loading shaders... » at a first start) and the Nintendo Switch's (`platform/switch/screens/ui.cpp`), its core files compiled and **linked into the Vita and Switch binaries**; the vpk carries its licence as `licenses/imgui.txt` (the .nro is never distributed: it holds the lifted game) | none; our own renderer for vitaGL (`ui.cpp`) |
| devkitPro: devkitA64, libnx | devkitA64 (gcc 16.1.0), libnx and switch-tools as installed by `dkp-pacman` (`switch-tools 1.13.1-1`) | https://devkitpro.org | toolchain GPL with runtime exceptions; libnx ISC | the Nintendo Switch build's compiler, C library and system library (`platform/switch`); a system prerequisite installed by the user, like VitaSDK, not fetched by setup.py | none |
| Mesa (switch-mesa) | `switch-mesa 20.1.0-5` (dkp-pacman), with `switch-libdrm_nouveau 1.0.1-2` | https://github.com/devkitPro/mesa (upstream https://mesa3d.org) | MIT | OpenGL through EGL on the Switch's GPU (nouveau) for `platform/gl/gfx_gl.c` (design D11, D16), **linked into the Switch binary** | none |
| glad (switch-glad) | `switch-glad 0.1.27-1` (dkp-pacman) | https://github.com/Dav1dde/glad | MIT (its generated loader) | OpenGL's entry points on the Switch, linked into the Switch binary | none |
| FXAA (the algorithm) | « FXAA » by Timothy Lottes, NVIDIA, 2009-2011 (the published description of its console version) | https://developer.nvidia.com (white paper « FXAA », 2011) | the algorithm only: no code copied | `platform/gl/gfx_gl.c` FXAA_FS, the Switch's light antialiasing: our own GLSL after the algorithm (luma of the four diagonal neighbours, an edge direction from their differences, two averages along it) | our own code |
| Unicorn (Python) | 2.1.4 | https://www.unicorn-engine.org | GPL-2.0 | function-level emulation tests (`tests/emu`), development only | none |
| Capstone (Python) | 5.0.9 | https://www.capstone-engine.org | BSD-3-Clause | disassembly in study tools | none |
| pefile | 2024.8.26 | https://github.com/erocarrera/pefile | MIT | PE parsing in study tools and patcher | none |
| Pillow | 13.0.0 | https://python-pillow.org | MIT-CMU (HPND) | image handling (patcher, study) | none |
| pyflakes | 4.0.3 | https://github.com/PyCQA/pyflakes | MIT | lint of the Python tools (development) | none |
| vulture | 2.16 | https://github.com/jendrikseipp/vulture | MIT | dead-code check of the Python tools (development) | none |

The Python packages are installed by `scripts/setup.py` at their latest release (not pinned):
the versions above are those in use on 2026-12-05; a fresh install may get newer ones.

System packages used but not vendored: Xvfb, ImageMagick, ffmpeg,
mingw-w64 (builds the test hook), GCC/Clang, CMake, Ninja, Mesa (llvmpipe
software rendering of the oracle).

Our own code that runs inside the original game (the test hook
`tests/oracle/hook/`) is written from scratch for this project.
