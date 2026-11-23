#!/usr/bin/env python3
"""setup_vita.py — prepares the PS Vita build: vitaGL and the libraries it links
with, fetched at pinned commits and built for this project (Linux, VitaSDK).

    python3 scripts/setup_vita.py                 fetch, build, install (once)
    python3 scripts/setup_vita.py --check         say what is installed, change nothing
    python3 scripts/setup_vita.py --force         rebuild even if the stamp matches
    python3 scripts/setup_vita.py --profile debug vitaGL with its error log (LOG_ERRORS)
    python3 scripts/setup_vita.py --vitasdk /opt/vitasdk

Needs: VitaSDK (VITASDK, default /usr/local/vitasdk) with taiHEN, git, make,
cmake. Everything goes under extern/vitagl/ (git-ignored, rules.md #6):

    extern/vitagl/src/<name>/   the pinned checkouts (never edited: patches/vitagl/)
    extern/vitagl/build/        CMake's build of SceShaccCgExt
    extern/vitagl/install/      include/ lib/ licenses/: what platform/vita/Makefile uses
    extern/vitagl/stamp.json    commits, profile and flags of the installed build

The build is skipped when stamp.json already says the same commits, profile and
flags. platform/vita/Makefile takes extern/vitagl/install when it is there, else
VitaSDK's own packages (the build before this script, 2026-11-02).

Licences (THIRD_PARTY.md): vitaGL and vitaShaRK LGPL-3.0, SceShaccCgExt GPL-3.0,
math-neon MIT; linked into the Vita binary only (rules.md #11, the Vita exception).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEST = ROOT / "extern" / "vitagl"
PATCHES = ROOT / "patches" / "vitagl"

# Pinned sources: a commit, never a branch.
PINS = {
    "SceShaccCgExt": ("https://github.com/bythos14/SceShaccCgExt.git",
                      "fb0e9d338525b067f3679ab33571323336493cca"),  # 2026-07-29
    "math-neon": ("https://github.com/Rinnegatamante/math-neon.git",
                  "0faab814782c071ff4015527f1ca955ab1ccc470"),  # 2020-07-05
    "vitaShaRK": ("https://github.com/Rinnegatamante/vitaShaRK.git",
                  "df24065e65098b2d1ac533760109ad4367573f28"),  # 2026-08-22
    "vitaGL": ("https://github.com/Rinnegatamante/vitaGL.git",
               "e1473ffa06246ca283a923cc4b92b0fbc80ec897"),  # 2026-11-08
}

# Dear ImGui (MIT): the PS Vita's own screens (platform/vita/screens/ui.cpp: the shader
# compilation's progress at a first start); sources only, compiled by
# platform/vita/Makefile.
IMGUI = ("https://github.com/ocornut/imgui.git", "f1cc2ae15e53a861a874c3034aae6798fde194ab")  # v1.92.9b
IMGUI_DEST = ROOT / "extern" / "imgui"


# vitaGL's make flags, chosen for platform/gl/gfx_gl.c (what it calls and what it
# never calls). Each one checked against the code; the reason beside it.
PROFILES = {
    "release": {
        "NO_DEBUG": "1",                  # no argument validation in every GL call (our calls are valid)
        "HAVE_VERTEX_LAYOUT_CACHE": "1",  # the vertex program not re-patched at every draw
        "HAVE_SHADER_CACHE": "1",         # the two shaders compiled once, cached on ux0:
        "TEXTURES_SPEEDHACK": "1",        # gfx_gl.c never calls glTexSubImage*
        "INDICES_SPEEDHACK": "1",         # 16-bit indices only (GL_UNSIGNED_SHORT), no instancing
        "HAVE_CUSTOM_HEAP": "1",          # vitaGL's own allocator for its pools (owner, 2026-11-13: to bench)
    },
    # the release flags + vitaGL's profile (every 30 frames: the draws' time,
    # the wait for the display queue) printed through LOG_ERRORS's channel;
    # installed apart (extern/vitagl/install-gpuprof), for build_vita.py
    # --gpu-profile, whose vgl_log.c puts the lines in sr2.log
    "gpuprof": {
        "NO_DEBUG": "1",
        "HAVE_VERTEX_LAYOUT_CACHE": "1",
        "HAVE_SHADER_CACHE": "1",
        "TEXTURES_SPEEDHACK": "1",
        "INDICES_SPEEDHACK": "1",
        "HAVE_PROFILING": "1",
        "LOG_ERRORS": "1",
        "HAVE_CUSTOM_HEAP": "1",
    },
    "debug": {
        "LOG_ERRORS": "1",                # GL errors through sceClibPrintf
        "HAVE_SHARK_LOG": "1",            # the shader compiler's messages
        "HAVE_VERTEX_LAYOUT_CACHE": "1",
        "TEXTURES_SPEEDHACK": "1",
        "INDICES_SPEEDHACK": "1",
    },
}
# Flags left out on purpose:
#   PRIMITIVES_SPEEDHACK  the game can draw points and lines (src/dx6 passes them on)
#   DRAW_SPEEDHACK        glDrawArrays would skip its first vertex; turns the layout cache off
#   HAVE_UNFLIPPED_FBOS   gfx_gl.c's read and blit expect GL's orientation
#   SOFTFP_ABI            VitaSDK and this project are hard-float


class SetupError(RuntimeError):
    pass


def say(msg: str) -> None:
    print(f"[setup_vita] {msg}", flush=True)


def run(cmd, env=None, check=True, capture=False):
    cmd = [str(c) for c in cmd]
    if not capture:
        print("+ " + " ".join(cmd), flush=True)
    return subprocess.run(cmd, env=env, check=check, text=True,
                          stdout=subprocess.PIPE if capture else None,
                          stderr=subprocess.PIPE if capture else None)


def git_head(repo: Path) -> str | None:
    if not (repo / ".git").exists():
        return None
    r = run(["git", "-C", repo, "rev-parse", "HEAD"], check=False, capture=True)
    return r.stdout.strip() if r.returncode == 0 else None


def fetch(name: str, url: str, commit: str, dest: Path) -> None:
    """dest becomes a clean checkout of commit (only that commit downloaded)."""
    if git_head(dest) == commit and not run(["git", "-C", dest, "status", "--porcelain"],
                                            capture=True).stdout.strip():
        return
    if not (dest / ".git").exists():
        shutil.rmtree(dest, ignore_errors=True)
        dest.mkdir(parents=True)
        run(["git", "-C", dest, "init", "-q"])
        run(["git", "-C", dest, "remote", "add", "origin", url])
    if run(["git", "-C", dest, "fetch", "-q", "--depth", "1", "origin", commit], check=False).returncode:
        run(["git", "-C", dest, "fetch", "-q", "origin"])      # a server that refuses fetching by hash
    run(["git", "-C", dest, "checkout", "-q", "--force", "--detach", commit])
    run(["git", "-C", dest, "clean", "-q", "-fdx"])
    if git_head(dest) != commit:
        raise SetupError(f"{name}: checkout is at {git_head(dest)}, expected {commit}")
    for p in sorted(PATCHES.glob(f"{name}-*.patch")) if PATCHES.is_dir() else []:
        say(f"{name}: patch {p.name}")
        run(["git", "-C", dest, "apply", p])


def check_sdk(sdk: Path) -> Path:
    toolchain = sdk / "share" / "vita.toolchain.cmake"
    if not (sdk / "bin" / "arm-vita-eabi-gcc").is_file() or not toolchain.is_file():
        raise SetupError(f"no VitaSDK at {sdk} (set VITASDK or pass --vitasdk): https://vitasdk.org")
    for need in (sdk / "arm-vita-eabi/include/taihen.h", sdk / "arm-vita-eabi/lib/libtaihen_stub.a"):
        if not need.is_file():
            raise SetupError(f"missing {need}: SceShaccCgExt needs taiHEN (vdpm taihen)")
    for tool in ("git", "make", "cmake"):
        if not shutil.which(tool):
            raise SetupError(f"{tool} not found: install it")
    return toolchain


def makefile_flags(makefile: Path) -> set[tuple[str, str]]:
    return set(re.findall(r"^ifeq \(\$\(([A-Z0-9_]+)\),\s*([0-9]+)\)", makefile.read_text(), re.M))


def install(files, dest: Path) -> None:
    dest.mkdir(parents=True, exist_ok=True)
    for f in files:
        if not f.is_file():
            raise SetupError(f"the build ended without {f}")
        shutil.copy2(f, dest / f.name)


def prefix_of(profile: str) -> Path:
    """release and debug share extern/vitagl/install (as before); gpuprof has its own"""
    return DEST / ("install-gpuprof" if profile == "gpuprof" else "install")


def build(sdk: Path, toolchain: Path, flags: dict[str, str], jobs: int, prefix: Path) -> None:
    src, out = DEST / "src", DEST / "build"
    include, lib, licences = prefix / "include", prefix / "lib", prefix / "licenses"
    shutil.rmtree(prefix, ignore_errors=True)
    include.mkdir(parents=True), lib.mkdir(parents=True), licences.mkdir(parents=True)
    env = dict(os.environ, VITASDK=str(sdk), PATH=f"{sdk / 'bin'}{os.pathsep}{os.environ.get('PATH', '')}")
    # what each library installs is found by the next one before VitaSDK's copies
    env["CPATH"] = str(include)
    env["LIBRARY_PATH"] = str(lib)

    known = makefile_flags(src / "vitaGL" / "Makefile")
    for name, value in flags.items():
        if (name, value) not in known:
            raise SetupError(f"vitaGL's Makefile has no {name}={value} (a typo would be ignored by make)")

    say("SceShaccCgExt")
    shutil.rmtree(out / "SceShaccCgExt", ignore_errors=True)
    # C17: GCC 15 defaults to C23, where taihen.h's TAI_CONTINUE cast no longer compiles
    run(["cmake", "-S", src / "SceShaccCgExt", "-B", out / "SceShaccCgExt", f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
         "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_C_STANDARD=17", "-DCMAKE_C_STANDARD_REQUIRED=ON",
         "-DCMAKE_C_EXTENSIONS=ON"], env=env)
    run(["cmake", "--build", out / "SceShaccCgExt", "--parallel", str(jobs)], env=env)
    run(["cmake", "--install", out / "SceShaccCgExt", "--prefix", prefix], env=env)   # never into VitaSDK
    if not (lib / "libSceShaccCgExt.a").is_file():
        found = sorted(prefix.rglob("libSceShaccCgExt.a"))
        if not found:
            raise SetupError("SceShaccCgExt built but libSceShaccCgExt.a not installed")
        shutil.move(str(found[0]), lib / "libSceShaccCgExt.a")

    say("math-neon")
    run(["make", "-C", src / "math-neon", f"-j{jobs}"], env=env)
    install([src / "math-neon/libmathneon.a"], lib)
    install([src / "math-neon/source/math_neon.h"], include)

    say("vitaShaRK")
    run(["make", "-C", src / "vitaShaRK", f"-j{jobs}", "libvitashark.a"], env=env)
    install([src / "vitaShaRK/libvitashark.a"], lib)
    install([src / "vitaShaRK/source/vitashark.h"], include)

    say("vitaGL " + " ".join(f"{k}={v}" for k, v in flags.items()))
    run(["make", "-C", src / "vitaGL", "clean"], env=env)   # objects of another profile's flags
    run(["make", "-C", src / "vitaGL", f"-j{jobs}", "libvitaGL.a", *(f"{k}={v}" for k, v in flags.items())], env=env)
    install([src / "vitaGL/libvitaGL.a"], lib)
    install([src / "vitaGL/source/vitaGL.h"], include)

    for name, licence in (("vitaGL", "COPYING.LESSER"), ("vitaShaRK", "LICENSE"),
                          ("SceShaccCgExt", "LICENSE"), ("math-neon", "README")):
        if (src / name / licence).is_file():
            shutil.copy2(src / name / licence, licences / f"{name}.txt")


def wanted(profile: str) -> dict:
    return {"pins": {n: c for n, (_, c) in PINS.items()}, "profile": profile, "flags": PROFILES[profile],
            "patches": sorted(p.name for p in PATCHES.glob("*.patch")) if PATCHES.is_dir() else []}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--vitasdk", type=Path, default=Path(os.environ.get("VITASDK", "/usr/local/vitasdk")))
    ap.add_argument("--profile", choices=sorted(PROFILES), default="release")
    ap.add_argument("--force", action="store_true", help="fetch and rebuild even if the stamp matches")
    ap.add_argument("--check", action="store_true", help="report only")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    args = ap.parse_args()

    prefix = prefix_of(args.profile)
    stamp_file = prefix.parent / ("stamp.json" if prefix.name == "install" else f"stamp-{prefix.name}.json")
    stamp = json.loads(stamp_file.read_text()) if stamp_file.is_file() else None
    want = wanted(args.profile)
    have = (prefix / "lib" / "libvitaGL.a").is_file()
    if not args.check:
        try:
            if git_head(IMGUI_DEST) != IMGUI[1]:
                say(f"fetch Dear ImGui {IMGUI[1][:8]}")
            fetch("imgui", IMGUI[0], IMGUI[1], IMGUI_DEST)
        except (SetupError, subprocess.CalledProcessError) as e:
            say(f"failed: {e}")
            return 1
    if args.check:
        if have and stamp == want:
            say(f"ok: vitaGL {want['pins']['vitaGL'][:8]}, profile {args.profile}, in {prefix}")
            return 0
        say("not installed" if not have else f"installed but different: {stamp}")
        return 1
    if have and stamp == want and not args.force:
        say(f"up to date: vitaGL {want['pins']['vitaGL'][:8]}, profile {args.profile}")
        return 0
    try:
        toolchain = check_sdk(args.vitasdk)
        for name, (url, commit) in PINS.items():
            say(f"fetch {name} {commit[:8]}")
            fetch(name, url, commit, DEST / "src" / name)
        stamp_file.unlink(missing_ok=True)
        build(args.vitasdk, toolchain, PROFILES[args.profile], args.jobs, prefix)
    except (SetupError, subprocess.CalledProcessError) as e:
        say(f"failed: {e}")
        return 1
    stamp_file.write_text(json.dumps(want, indent=2) + "\n")
    say(f"done: {prefix} (profile {args.profile})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
