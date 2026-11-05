# Third-party components

Every component used by the project (rules.md #11). None is committed: all
are fetched and pinned into `extern/` by `scripts/setup.py` (archives by
SHA-256 in `manifest/deps.sha256`, repositories by tag and commit). Nothing
below is linked into or shipped with the recompiled game today; SDL3 will be
(zlib). The PS Vita build is the exception to rules.md #11 (owner,
2026-10-31): it links vitaGL, vitaShaRK and SceShaccCgExt, so that binary
is GPL-3.0 when distributed.

| Component | Version / commit | Source | Licence | Use | Changes |
|---|---|---|---|---|---|
| sr2-patcher | tag `v0.9.1`, commit `6a13f59f09661bc5ce1170133c7bba178f389952` | https://github.com/pairomaniac/sr2-patcher | MIT | builds `games/Raw_Comparison` (install, music rip, minimal patches); its documentation is a second-hand source | none; run as is. No code lifted yet |
| Wine (Kron4ek build) | 10.0, `wine-10.0-amd64-wow64.tar.xz`, SHA-256 `aeebbbf239e548f0136f1cd72a2e109dd9a572a8f703da3c09fa40d74d5c255f` | https://github.com/Kron4ek/Wine-Builds/releases/tag/10.0 (Wine: https://www.winehq.org) | LGPL-2.1-or-later | runs the original game (the oracle), development only | none |
| pcrecomp | commit `944e296fbcd7f7b71ccf2a0549c2d620c5719456` (2026-10-24) | https://github.com/sp00nznet/pcrecomp | MIT (one zlib-licensed Python port inside, `LICENSES/blast-zlib.txt`) | the lifter (design D9, owner 2026-10-25); since the M3 spike (2026-10-26) also its `runtime/win32hle` and `runtime/recomp32` headers, **compiled into the native binary** `build/linux/sr2` (MIT: its notice ships with any binary we distribute); nothing of it is in this tree | `patches/pcrecomp/*.patch`, 29 patches (PCR-1 … PCR-29): lifter fixes, the translator's `--seed-functions`, `--tail-call-starts`, `--reloc-symbol` and `--computed-ret`, SSE estimates through a helper, and the hooks a hybrid host needs (call sites, jump slots), win32hle's DLL unload, XInput as a system module, .ini files as Windows reads them, guest paths that keep links, a guest memory window for small 32-bit hosts, the PS Vita's newlib, an MCI answer without a CD, speed options for the lift (registers as locals, plain memory, 32-bit divisions); `src/dx6/dsound.c` is derived from its `runtime/win32hle/dsound.c` (MIT, the mixer and the buffer methods, moved onto `src/hal`; the notice ships with the binary as above); each listed in patches/modification_pc_recomp.md, applied by setup.py, kept local (not sent upstream) |
| Ghidra | 12.2 (`ghidra_12.2_PUBLIC_20261016.zip`), SHA-256 `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67` | https://github.com/NationalSecurityAgency/ghidra | Apache-2.0 | static analysis (study) | none; its bundled Jython extension (`Extensions/Ghidra/*_Jython.zip`, Jython licence: PSF-style, `licenses/Jython_License.txt`) is unpacked into `Ghidra/Extensions/` by `setup.py` for `study/ghidra/*.py` |
| Eclipse Temurin JDK | 25.0.5+8, SHA-256 `68982529869257d0ee6b824ec5aa270ff8b118bb438670da0b97ebdab178d7fb` (matches Adoptium's) | https://adoptium.net | GPL-2.0 with Classpath Exception | runs Ghidra | none |
| SDL3 | tag `release-3.2.0`, commit `535d80badefc83c5c527ec5748f2a20d6a9310fe` | https://github.com/libsdl-org/SDL | zlib | Linux platform layer (`platform/linux`, M3): built statically into `build/sdl3` and **linked into the native binary** (its zlib notice ships with it) | none |
| VitaSDK | release built 2026-08-25 (`/usr/local/vitasdk/version_info.txt`: newlib `64aa7aa3`, pthread-embedded `11d2e572`) | https://vitasdk.org | toolchain GPL with runtime exceptions; newlib BSD-like; stubs MIT | the PS Vita build's compiler, C library and system stubs (`platform/vita`); a system prerequisite, like gcc, not fetched by setup.py | none |
| vitaGL | commit `dca4b9d143290d78ec043131a19be36c78cdc7b5` (2026-10-07), built by `scripts/setup_vita.py` with NO_DEBUG, HAVE_VERTEX_LAYOUT_CACHE, HAVE_SHADER_CACHE, TEXTURES_SPEEDHACK, INDICES_SPEEDHACK (until 2026-11-02: VitaSDK's package, `libvitaGL.a` SHA-256 `3951790500a3d68018653ec31d6a15e1db1610fa7e1fb06a01211c59748c0566`, still the fallback) | https://github.com/Rinnegatamante/vitaGL | **LGPL-3.0** | OpenGL on the Vita's GPU for `platform/gl/gfx_gl.c` (design D11), **linked into the Vita binary** (rules.md #11 exception) | none |
| vitaShaRK | commit `df24065e65098b2d1ac533760109ad4367573f28` (2026-08-22), `scripts/setup_vita.py` (fallback: VitaSDK's package, SHA-256 `07f5170dd75696ce8b399fa3781aecc2a892f29d071a437a4fd608789a0bd49b`) | https://github.com/Rinnegatamante/vitaShaRK | **LGPL-3.0** | vitaGL's shader compiler on the console (it loads the user's `libshacccg.suprx`), linked into the Vita binary | none |
| SceShaccCgExt | commit `fb0e9d338525b067f3679ab33571323336493cca` (2026-07-29), `scripts/setup_vita.py` (fallback: VitaSDK's package, SHA-256 `dce6a5b777eb34fad8f52be9832c70c2c894e42104d4ffe561171cd8a06e1d15`) | https://github.com/bythos14/SceShaccCgExt | **GPL-3.0** | vitaShaRK's extension of the shader compiler, linked into the Vita binary: makes it GPL-3.0 | none |
| math-neon | commit `0faab814782c071ff4015527f1ca955ab1ccc470` (2020-07-05), `scripts/setup_vita.py` (fallback: VitaSDK's package, SHA-256 `82450b6560b2175e19440dbef79bb5f43080e5d9eebad5e5d35f32622d3e00b8`) | https://github.com/Rinnegatamante/math-neon | MIT | vitaGL's maths, linked into the Vita binary | none |
| Dear ImGui | tag `v1.92.9b`, commit `f1cc2ae15e53a861a874c3034aae6798fde194ab` (the same as daytona-arcade-recomp's menu), fetched by `scripts/setup_vita.py` into `extern/imgui` | https://github.com/ocornut/imgui | MIT | the PS Vita's own screens (`platform/vita/ui.cpp`: « Loading shaders... » at a first start), its core files compiled and **linked into the Vita binary**; the vpk carries its licence as `licenses/imgui.txt` | none; our own renderer for vitaGL (`ui.cpp`) |
| Unicorn (Python) | 2.1.4 | https://www.unicorn-engine.org | GPL-2.0 | function-level emulation tests (`tests/emu`), development only | none |
| Capstone (Python) | 5.0.9 | https://www.capstone-engine.org | BSD-3-Clause | disassembly in study tools | none |
| pefile | 2024.8.26 | https://github.com/erocarrera/pefile | MIT | PE parsing in study tools and patcher | none |
| Pillow | 13.0.0 | https://python-pillow.org | MIT-CMU (HPND) | image handling (patcher, study) | none |
| pyflakes | 4.0.3 | https://github.com/PyCQA/pyflakes | MIT | lint of the Python tools (development) | none |

System packages used but not vendored: Xvfb, ImageMagick, ffmpeg,
mingw-w64 (builds the test hook), GCC/Clang, CMake, Ninja, Mesa (llvmpipe
software rendering of the oracle).

Our own code that runs inside the original game (the test hook
`tests/oracle/hook/`) is written from scratch for this project.
