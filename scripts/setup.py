#!/usr/bin/env python3
"""setup.py — installs the project's external tools into extern/ (Linux only).

Everything that is not a system package goes under extern/ (git-ignored):
    extern/jdk/            Temurin JDK 25 (Ghidra 12.2 requires Java 25:
                           application.java.min in its application.properties)
    extern/ghidra/         Ghidra 12.2, headless decompilation
    extern/venv/           Python venv made with uv: unicorn, capstone, pefile, Pillow, pyflakes, vulture
    extern/sr2-patcher/    pairomaniac/sr2-patcher (MIT), via scripts/download_patch.py
    extern/sdl3/           SDL3 sources (built later by CMake)
    extern/psp2-gpucrash-parse/  shoui520/psp2_gpucrash_parse (MIT, pure Python):
                           reads the PS Vita's GPUCRASH core dumps (a development
                           tool, never shipped; THIRD_PARTY.md)
    extern/wine/           Wine 10.0, portable wow64 build (Kron4ek/Wine-Builds):
                           runs the original game, no system Wine needed
    extern/wine-prefix/    the disposable Wine prefix of the oracle (audio off)
    games/Raw_Comparison/  the game, extracted from games/ISO and minimally
                           patched by scripts/patch_game.py (component "game")
    extern/env.sh          source it: JAVA_HOME, GHIDRA_HOME, GHIDRA_PROJ, PATH
    extern/installed.json  what was installed, from where, which version

Prerequisites: Python 3 and uv (https://docs.astral.sh/uv/). Nothing else is
needed to run this script; pip and python3-venv are not used.

System packages (Xvfb, xdotool, mingw-w64...) cannot live in extern/:
they are detected, and installed with sudo after confirmation (or --yes).

Usage:
    ./setup.py                  everything
    ./setup.py --list           list components
    ./setup.py --check          verify what is installed, change nothing
    ./setup.py --only ghidra    one or several components (comma separated;
                                ghidra implies jdk)
    ./setup.py --skip sdl3,system
    ./setup.py --dry-run        print what would be done, download nothing
    ./setup.py --only wine-prefix --force   recreate a clean Wine prefix

Downloads are pinned (URL + SHA-256). The first download of a file records its
hash in manifest/deps.sha256 (commit that file); later runs refuse a mismatch.
Override a URL with SR2_JDK_URL / SR2_GHIDRA_URL if a mirror is needed.
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXTERN = ROOT / "extern"
CACHE = EXTERN / ".cache"
PINS = ROOT / "manifest" / "deps.sha256"
STATE = EXTERN / "installed.json"
GHIDRA_PROJ = ROOT / "generated" / "ghidra-projects"
JDK_DIR = EXTERN / "jdk"

# ----------------------------------------------------------------- versions
JDK_VERSION = "25.0.5+8"
JDK_MAJOR = "25"
_JDK_ARCH = {"x86_64": "x64", "aarch64": "aarch64"}
JDK_URL = (
    "https://github.com/adoptium/temurin25-binaries/releases/download/"
    "jdk-25.0.5%2B8/OpenJDK25U-jdk_{arch}_linux_hotspot_25.0.5_8.tar.gz"
)
GHIDRA_VERSION = "12.2"
GHIDRA_URL = (
    "https://github.com/NationalSecurityAgency/ghidra/releases/download/"
    "Ghidra_12.2_build/ghidra_12.2_PUBLIC_20261016.zip"
)
SDL3_URL = "https://github.com/libsdl-org/SDL"
SDL3_TAG = "release-3.2.0"
# pcrecomp (MIT): x86-32 static recompilation toolbox, under evaluation as
# the lifter (docs/prior-art.md, design D9). No tags upstream: a commit pin.
PCRECOMP_URL = "https://github.com/sp00nznet/pcrecomp"
PCRECOMP_COMMIT = "944e296fbcd7f7b71ccf2a0549c2d620c5719456"
# psp2_gpucrash_parse (MIT): the PS Vita's psp2core-GPUCRASH-*.psp2dmp read
# (SGX543 registers, the firmware's pipeline state, threads, modules); its
# code read before the pin (2026-11-12: Python's standard library only, no
# network; subprocess only for VitaSDK's objdump/addr2line). Version 0.8.0.
GPUCRASH_URL = "https://github.com/shoui520/psp2_gpucrash_parse"
GPUCRASH_COMMIT = "ac2a213bdaa5d17f12e8723c4a3728a401356f22"
PIP_PACKAGES = ["unicorn", "capstone", "pefile", "Pillow", "pyflakes", "vulture"]
# The wow64 build runs 32-bit programs without any i386 system library.
WINE_VERSION = "10.0"
WINE_URL = ("https://github.com/Kron4ek/Wine-Builds/releases/download/"
            "10.0/wine-10.0-amd64-wow64.tar.xz")
WINE_PREFIX = EXTERN / "wine-prefix"

# command -> package name per package manager
SYSTEM = {
    "git":                 {"apt": "git", "dnf": "git", "pacman": "git"},
    "cmake":               {"apt": "cmake", "dnf": "cmake", "pacman": "cmake"},
    "ninja":               {"apt": "ninja-build", "dnf": "ninja-build", "pacman": "ninja"},
    "gcc":                 {"apt": "build-essential", "dnf": "gcc-c++", "pacman": "base-devel"},
    "Xvfb":                {"apt": "xvfb", "dnf": "xorg-x11-server-Xvfb", "pacman": "xorg-server-xvfb"},
    "xdotool":             {"apt": "xdotool", "dnf": "xdotool", "pacman": "xdotool"},
    "import":              {"apt": "imagemagick", "dnf": "ImageMagick", "pacman": "imagemagick"},
    "ffmpeg":              {"apt": "ffmpeg", "dnf": "ffmpeg-free", "pacman": "ffmpeg"},
    "xdpyinfo":            {"apt": "x11-utils", "dnf": "xorg-x11-utils", "pacman": "xorg-xdpyinfo"},
    "glxinfo":             {"apt": "mesa-utils", "dnf": "mesa-demos", "pacman": "mesa-utils"},
    "i686-w64-mingw32-gcc": {"apt": "mingw-w64", "dnf": "mingw32-gcc", "pacman": "mingw-w64-gcc"},
}

COMPONENTS = ["system", "jdk", "ghidra", "venv", "sr2-patcher", "sdl3", "pcrecomp", "gpucrash", "wine", "wine-prefix",
              "game"]
DEPENDS = {"ghidra": ["jdk"], "wine-prefix": ["wine"], "game": ["sr2-patcher", "venv"]}

ARGS: argparse.Namespace


# ------------------------------------------------------------------ helpers
def log(msg: str) -> None:
    print(f"[setup] {msg}", flush=True)


def warn(msg: str) -> None:
    print(f"[setup] ATTENTION: {msg}", file=sys.stderr, flush=True)


class SetupError(Exception):
    pass


def run(cmd, check=True, **kw):
    log("$ " + " ".join(shlex.quote(str(c)) for c in cmd))
    if ARGS.dry_run:
        return subprocess.CompletedProcess(cmd, 0, "", "")
    return subprocess.run([str(c) for c in cmd], check=check, **kw)


def load_state() -> dict:
    try:
        return json.loads(STATE.read_text())
    except (OSError, ValueError):
        return {}


def save_state(state: dict) -> None:
    if ARGS.dry_run:
        return
    EXTERN.mkdir(parents=True, exist_ok=True)
    STATE.write_text(json.dumps(state, indent=2, sort_keys=True) + "\n")


def record(name: str, **info) -> None:
    state = load_state()
    info["date"] = datetime.date.today().isoformat()
    state[name] = info
    save_state(state)


def is_installed(name: str, path: Path) -> bool:
    return (not ARGS.force) and path.exists() and name in load_state()


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def check_pin(path: Path, expected: str | None = None) -> None:
    """Verify against the publisher's hash when we have one, else trust on
    first use; then enforce. Pins live in manifest/deps.sha256."""
    pins = {}
    if PINS.exists():
        for line in PINS.read_text().splitlines():
            parts = line.split()
            if len(parts) == 2 and not line.startswith("#"):
                pins[parts[1]] = parts[0]
    digest = sha256(path)
    if expected:
        if digest != expected.lower():
            path.unlink()
            raise SetupError(
                f"SHA-256 mismatch for {path.name}: publisher says {expected}, "
                f"got {digest}. File deleted; do not use it."
            )
        log(f"SHA-256 matches the publisher's ({path.name})")
    if path.name in pins:
        if pins[path.name] != digest:
            path.unlink()
            raise SetupError(
                f"SHA-256 mismatch for {path.name}: expected {pins[path.name]}, "
                f"got {digest}. File deleted; do not use it."
            )
        log(f"SHA-256 verified ({path.name})")
    else:
        PINS.parent.mkdir(parents=True, exist_ok=True)
        with open(PINS, "a") as f:
            f.write(f"{digest}  {path.name}\n")
        log(f"new pin recorded in {PINS.relative_to(ROOT)} — commit it ({digest[:16]}...)")


def download(url: str, dest: Path) -> Path:
    if dest.exists() and not ARGS.force:
        log(f"cached: {dest.name}")
        return dest
    log(f"download {url}")
    if ARGS.dry_run:
        return dest
    CACHE.mkdir(parents=True, exist_ok=True)
    part = dest.with_suffix(dest.suffix + ".part")
    req = urllib.request.Request(url, headers={"User-Agent": "sr2-recomp-setup"})
    try:
        with urllib.request.urlopen(req, timeout=60) as resp, open(part, "wb") as out:
            total = int(resp.headers.get("Content-Length") or 0)
            done, last = 0, -1
            while True:
                chunk = resp.read(1 << 20)
                if not chunk:
                    break
                out.write(chunk)
                done += len(chunk)
                if total:
                    pct = done * 100 // total
                    if pct // 10 != last // 10:
                        log(f"  {pct}% ({done >> 20} / {total >> 20} MiB)")
                        last = pct
    except Exception as exc:  # network, 404...
        part.unlink(missing_ok=True)
        raise SetupError(f"download failed: {url} ({exc})") from exc
    part.rename(dest)
    return dest


def _inside(base: Path, target: Path) -> bool:
    return str(target.resolve()).startswith(str(base.resolve()) + os.sep)


def extract(archive: Path, dest: Path) -> None:
    """Extract into dest, refusing paths that escape it; keep exec bits."""
    dest.mkdir(parents=True, exist_ok=True)
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as zf:
            for info in zf.infolist():
                target = dest / info.filename
                if not _inside(dest, target):
                    raise SetupError(f"unsafe path in archive: {info.filename}")
                zf.extract(info, dest)
                mode = info.external_attr >> 16
                if mode and not info.is_dir():
                    os.chmod(target, mode & 0o777 | 0o200)
    else:
        with tarfile.open(archive) as tf:
            for member in tf.getmembers():
                if not _inside(dest, dest / member.name):
                    raise SetupError(f"unsafe path in archive: {member.name}")
            if hasattr(tarfile, "data_filter"):
                tf.extractall(dest, filter="data")
            else:
                tf.extractall(dest)


def fetch_text(url: str) -> str:
    req = urllib.request.Request(url, headers={"User-Agent": "sr2-recomp-setup"})
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            return resp.read().decode()
    except Exception as exc:
        raise SetupError(f"cannot fetch {url} ({exc})") from exc


def install_archive(url: str, final: Path, sha_url: str | None = None) -> None:
    archive = download(url, CACHE / url.rsplit("/", 1)[-1])
    if ARGS.dry_run:
        log(f"would extract to {final}")
        return
    expected = fetch_text(sha_url).split()[0] if sha_url else None
    check_pin(archive, expected)
    tmp = EXTERN / f".tmp-{final.name}"
    shutil.rmtree(tmp, ignore_errors=True)
    extract(archive, tmp)
    tops = [p for p in tmp.iterdir()]
    src = tops[0] if len(tops) == 1 and tops[0].is_dir() else tmp
    shutil.rmtree(final, ignore_errors=True)
    shutil.move(str(src), str(final))
    shutil.rmtree(tmp, ignore_errors=True)


def git_clone(url: str, dest: Path, ref: str | None, name: str) -> str:
    if dest.exists() and not ARGS.force and (dest / ".git").exists():
        log(f"{name} already cloned")
        return git_head(dest)
    if dest.exists():
        shutil.rmtree(dest)
    cmd = ["git", "clone", "--depth", "1"]
    if ref:
        cmd += ["--branch", ref]
    run(cmd + [url, str(dest)])
    return git_head(dest)


def git_head(repo: Path) -> str:
    if ARGS.dry_run or not repo.exists():
        return "(dry-run)"
    out = subprocess.run(["git", "-C", str(repo), "rev-parse", "HEAD"],
                         capture_output=True, text=True)
    return out.stdout.strip() or "?"


def ensure_git_ignored(path: Path) -> None:
    """rules.md #6: VS Code must not pick up the repositories cloned in extern/.
    Done with portable settings (no absolute path in the tracked file):
    repositories are found by scanning sub-folders only, never by opening a
    file, and the scan skips extern/. git.ignoredRepositories, which needs
    absolute paths, is not used; entries an older setup.py wrote are removed."""
    if ARGS.dry_run:
        return
    settings = ROOT / ".vscode" / "settings.json"
    settings.parent.mkdir(exist_ok=True)
    try:
        data = json.loads(settings.read_text()) if settings.exists() else {}
    except ValueError:
        warn(f"{settings} is not plain JSON (comments?). Set git.autoRepositoryDetection "
             f"to \"subFolders\" and add \"{path.parent.name}\" to git.repositoryScanIgnoredFolders yourself.")
        return
    before = json.dumps(data, sort_keys=True)
    data["git.autoRepositoryDetection"] = "subFolders"
    folders = data.setdefault("git.repositoryScanIgnoredFolders", ["node_modules"])
    if path.parent.name not in folders:
        folders.append(path.parent.name)
    repos = [r for r in data.get("git.ignoredRepositories", []) if not r.startswith(str(ROOT))]
    if repos:
        data["git.ignoredRepositories"] = repos
    else:
        data.pop("git.ignoredRepositories", None)
    if json.dumps(data, sort_keys=True) != before:
        settings.write_text(json.dumps(data, indent=4) + "\n")
        log(f"VS Code: {path.parent.name}/ left out of the repository scan")


def ensure_gitignore() -> None:
    if ARGS.dry_run:
        return
    gi = ROOT / ".gitignore"
    text = gi.read_text() if gi.exists() else ""
    if not re.search(r"^/?extern/?$", text, re.M):
        gi.write_text(text + ("" if text.endswith("\n") or not text else "\n") + "extern/\n")
        log("extern/ added to .gitignore")


# --------------------------------------------------------------- components
def step_system() -> None:
    pm = next((p for p, exe in (("apt", "apt-get"), ("dnf", "dnf"), ("pacman", "pacman"))
               if shutil.which(exe)), None)
    missing = [c for c in SYSTEM if not shutil.which(c)]
    if not missing:
        log("system tools: all present")
        return
    if pm is None:
        warn("unknown package manager; install by hand: " + ", ".join(missing))
        return
    pkgs = sorted({SYSTEM[c][pm] for c in missing})
    log(f"missing commands: {', '.join(missing)}")
    log(f"packages ({pm}): {' '.join(pkgs)}")
    if not ARGS.yes:
        if not sys.stdin.isatty():
            warn("non-interactive: skipping system packages (use --yes).")
            return
        if input("Install them with sudo? [y/N] ").strip().lower() not in ("y", "yes", "o", "oui"):
            warn("system packages skipped.")
            return
    sudo = [] if os.geteuid() == 0 else ["sudo"]
    base = {"apt": ["apt-get", "install", "-y"],
            "dnf": ["dnf", "install", "-y"],
            "pacman": ["pacman", "-S", "--needed", "--noconfirm"]}[pm]
    if run(sudo + base + pkgs, check=False).returncode != 0:
        warn("bulk install failed; retrying package by package.")
        failed = [p for p in pkgs if run(sudo + base + [p], check=False).returncode != 0]
        if failed:
            warn("not installed: " + ", ".join(failed))


def step_jdk() -> None:
    final = JDK_DIR
    if is_installed("jdk", final):
        log(f"jdk {JDK_VERSION} already installed")
        return
    arch = _JDK_ARCH.get(platform.machine())
    if not arch:
        raise SetupError(f"no JDK {JDK_MAJOR} build for {platform.machine()}")
    url = os.environ.get("SR2_JDK_URL") or JDK_URL.format(arch=arch)
    # Adoptium publishes <archive>.sha256.txt next to every archive.
    install_archive(url, final, sha_url=url + ".sha256.txt")
    record("jdk", version=JDK_VERSION, url=url, path=str(final))


def install_jython(final: Path) -> None:
    """Ghidra 12 ships Jython as an optional extension (study/ghidra/*.py need it):
    unpacked from Ghidra's own archive into Ghidra/Extensions, nothing downloaded."""
    dest = final / "Ghidra" / "Extensions" / "Jython"
    if dest.exists():
        return
    zips = sorted((final / "Extensions" / "Ghidra").glob("*_Jython.zip"))
    if not zips:
        warn("Ghidra's Jython extension not found: study/ghidra/*.py will not run")
        return
    if ARGS.dry_run:
        log(f"would unpack {zips[0].name}")
        return
    with zipfile.ZipFile(zips[0]) as z:
        z.extractall(final / "Ghidra" / "Extensions")
    log("Jython extension installed into Ghidra")


def step_ghidra() -> None:
    final = EXTERN / "ghidra"
    if is_installed("ghidra", final):
        install_jython(final)
        log("ghidra already installed")
        return
    if platform.machine() != "x86_64":
        warn(f"Ghidra {GHIDRA_VERSION} ships its native decompiler for x86_64 Linux only.")
    url = os.environ.get("SR2_GHIDRA_URL") or GHIDRA_URL
    install_archive(url, final)
    if not ARGS.dry_run:
        for rel in ("ghidraRun", "support/analyzeHeadless", "support/launch.sh"):
            f = final / rel
            if f.exists():
                f.chmod(f.stat().st_mode | 0o111)
        for f in final.glob("Ghidra/Features/Decompiler/os/*/decompile"):
            f.chmod(f.stat().st_mode | 0o111)
        GHIDRA_PROJ.mkdir(parents=True, exist_ok=True)
        install_jython(final)
    record("ghidra", version=GHIDRA_VERSION, url=url, path=str(final))


def uv_path() -> str:
    uv = shutil.which("uv")
    if uv:
        return uv
    msg = ("uv not found. Install it with `curl -LsSf https://astral.sh/uv/install.sh | sh` "
           "(or `pipx install uv`), then re-run.")
    if ARGS.dry_run:
        warn(msg)
        return "uv"
    raise SetupError(msg)


def step_venv() -> None:
    venv = EXTERN / "venv"
    py = venv / "bin" / "python"
    if is_installed("venv", py):
        log("venv already installed")
        return
    uv = uv_path()
    if venv.exists() and not ARGS.dry_run:
        shutil.rmtree(venv)
    # Reuse the interpreter running this script: no Python download.
    run([uv, "venv", "--python", sys.executable, venv])
    run([uv, "pip", "install", "--python", py] + PIP_PACKAGES)
    frozen = ""
    if not ARGS.dry_run:
        frozen = subprocess.run([uv, "pip", "freeze", "--python", str(py)],
                                capture_output=True, text=True).stdout
    record("venv", tool="uv", packages=frozen.split(), path=str(venv))


def step_patcher() -> None:
    """sr2-patcher has its own script, also used by scripts/patch_game.py."""
    script = ROOT / "scripts" / "download_patch.py"
    if not script.exists():
        raise SetupError(f"{script} is missing")
    cmd = [sys.executable, str(script)]
    if ARGS.force:
        cmd.append("--force")
    if ARGS.dry_run:
        cmd.append("--dry-run")
    log("$ " + " ".join(shlex.quote(c) for c in cmd))
    if subprocess.run(cmd).returncode != 0:
        raise SetupError("scripts/download_patch.py failed")


def step_sdl3() -> None:
    dest = EXTERN / "sdl3"
    commit = git_clone(SDL3_URL, dest, SDL3_TAG, "sdl3")
    ensure_git_ignored(dest)
    record("sdl3", url=SDL3_URL, ref=SDL3_TAG, commit=commit, license="zlib", path=str(dest))


PCRECOMP_PATCHES = ROOT / "patches" / "pcrecomp"


def pcrecomp_patches() -> list[Path]:
    return sorted(PCRECOMP_PATCHES.glob("*.patch"))


def patch_series_state(repo: Path) -> str:
    """"applied" when the working tree is the pinned commit plus the whole
    series of patches/pcrecomp/, "clean" when it is the commit alone, else
    "other". The series is applied in a temporary copy of the commit and the
    trees compared: a patch alone cannot be checked in reverse once a later
    one changed the same lines."""
    changed = subprocess.run(["git", "-C", str(repo), "diff", "--name-only", "HEAD"],
                             capture_output=True, text=True).stdout.split()
    if not changed:
        return "clean"
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(f"git -C {shlex.quote(str(repo))} archive HEAD | tar -x -C {shlex.quote(tmp)}",
                       shell=True, check=True)
        for p in pcrecomp_patches():
            if subprocess.run(["git", "apply", str(p)], cwd=tmp, capture_output=True).returncode:
                return "other"
        files = set(changed) | {f for p in pcrecomp_patches() for f in re.findall(r"^\+\+\+ b/(\S+)", p.read_text(), re.M)}
        same = all((repo / f).exists() == (Path(tmp) / f).exists() and
                   (not (repo / f).exists() or (repo / f).read_bytes() == (Path(tmp) / f).read_bytes())
                   for f in files)
        return "applied" if same else "other"


def step_pcrecomp() -> None:
    """The pinned commit, then our fixes from patches/pcrecomp/ (rules.md #16;
    the bugs they fix: patches/modification_pc_recomp.md)."""
    dest = EXTERN / "pcrecomp"
    if (dest / ".git").exists() and git_head(dest) == PCRECOMP_COMMIT and not ARGS.force:
        log("pcrecomp already at the pinned commit")
    else:
        if dest.exists() and not ARGS.dry_run:
            shutil.rmtree(dest)
        run(["git", "clone", "--quiet", PCRECOMP_URL, str(dest)])
        run(["git", "-C", str(dest), "checkout", "--quiet", PCRECOMP_COMMIT])
    state = "applied" if ARGS.dry_run else patch_series_state(dest)
    if state == "other":
        raise SystemExit(f"{dest}: changes that are not the series of {PCRECOMP_PATCHES} (rules.md #16): "
                         "--force --only pcrecomp clones it again")
    if state == "clean":
        for p in pcrecomp_patches():
            run(["git", "-C", str(dest), "apply", str(p)])
            log(f"pcrecomp: applied {p.name}")
    ensure_git_ignored(dest)
    record("pcrecomp", url=PCRECOMP_URL, commit=git_head(dest), license="MIT", path=str(dest),
           patches=[p.name for p in pcrecomp_patches()])


def step_gpucrash() -> None:
    """The PS Vita's GPU crash dump reader at its pinned commit, run with the
    venv's Python: extern/venv/bin/python extern/psp2-gpucrash-parse/psp2-gpucrash-parse
    analyze <dump> (platform/vita/README.md « A crash on the console »)."""
    dest = EXTERN / "psp2-gpucrash-parse"
    if (dest / ".git").exists() and git_head(dest) == GPUCRASH_COMMIT and not ARGS.force:
        log("psp2-gpucrash-parse already at the pinned commit")
    else:
        if dest.exists() and not ARGS.dry_run:
            shutil.rmtree(dest)
        run(["git", "clone", "--quiet", GPUCRASH_URL, str(dest)])
        run(["git", "-C", str(dest), "checkout", "--quiet", GPUCRASH_COMMIT])
    ensure_git_ignored(dest)
    record("gpucrash", url=GPUCRASH_URL, commit=git_head(dest), license="MIT", path=str(dest))


def wine_bin(name: str = "wine") -> Path:
    return EXTERN / "wine" / "bin" / name


def wine_version() -> str:
    if not wine_bin().exists():
        return "?"
    return subprocess.run([str(wine_bin()), "--version"], capture_output=True,
                          text=True).stdout.strip() or "?"


def step_wine() -> None:
    final = EXTERN / "wine"
    if is_installed("wine", wine_bin()):
        log(f"wine already installed ({wine_version()})")
        return
    url = os.environ.get("SR2_WINE_URL") or WINE_URL
    install_archive(url, final)
    if not ARGS.dry_run and not wine_bin().exists():
        raise SetupError(f"{wine_bin()} missing after extraction")
    record("wine", version=WINE_VERSION, reported=wine_version(), url=url,
           license="LGPL-2.1+", path=str(final))


# winebus (Wine's HID bus) finds the host's game pads through hidraw, evdev
# and SDL whatever the X display: a pad touched on the desktop reaches every
# oracle run, and the target's xinput patch reads it (2026-11-01: the
# owner's pad test paused CAR demos and champ10_1 under the oracle, their
# traces then differed run to run). All three off: the oracle has no pad,
# as the native harness.
WINEBUS_OFF = (("DisableHidraw", "1"), ("DisableInput", "1"), ("Enable SDL", "0"))


def wine_prefix_no_pads(env: dict) -> None:
    for name, value in WINEBUS_OFF:
        run([wine_bin(), "reg", "add", r"HKLM\System\CurrentControlSet\Services\winebus", "/v", name,
             "/t", "REG_DWORD", "/d", value, "/f"], env=env)


def step_wine_prefix() -> None:
    """The oracle's prefix (rules.md #17): disposable, recreated with --force.
    Audio is off so that headless runs make no sound and depend on no device;
    the host's game pads are hidden from it (WINEBUS_OFF)."""
    env = dict(os.environ, WINEPREFIX=str(WINE_PREFIX), WINEDEBUG="-all")
    env.pop("DISPLAY", None)            # wineboot needs no display; keep it off the desktop
    if is_installed("wine-prefix", WINE_PREFIX / "system.reg"):
        if load_state()["wine-prefix"].get("pads") != "off":   # a prefix made before 2026-11-01
            wine_prefix_no_pads(env)
            run([wine_bin("wineserver"), "-w"], check=False, env=env)
            record("wine-prefix", **dict(load_state()["wine-prefix"], pads="off"))
            log(f"{WINE_PREFIX}: the host's pads hidden")
        else:
            log(f"{WINE_PREFIX} already exists")
        return
    if not ARGS.dry_run:
        shutil.rmtree(WINE_PREFIX, ignore_errors=True)
    run([wine_bin("wineboot"), "-i"], env=env)
    run([wine_bin(), "reg", "add", r"HKCU\Software\Wine\Drivers", "/v", "Audio",
         "/d", "", "/f"], env=env)
    wine_prefix_no_pads(env)
    run([wine_bin("wineserver"), "-w"], check=False, env=env)
    record("wine-prefix", wine=wine_version(), audio="off", pads="off", path=str(WINE_PREFIX))


def step_game() -> None:
    """games/ISO -> games/Raw_Comparison (scripts/patch_game.py). Skipped with
    a warning when no disc image is there yet: the tools still install."""
    iso = ROOT / "games" / "ISO"
    if not iso.is_dir() or not any(p for p in iso.iterdir() if not p.name.startswith(".")):
        warn("games/ISO is empty: put the two disc images there, then run "
             "./scripts/setup.py --only game")
        return
    cmd = [sys.executable, str(ROOT / "scripts" / "patch_game.py")]
    if ARGS.force:
        cmd.append("--force")
    if ARGS.dry_run:
        cmd.append("--dry-run")
    log("$ " + " ".join(shlex.quote(c) for c in cmd))
    if subprocess.run(cmd).returncode != 0:
        raise SetupError("scripts/patch_game.py failed")


STEPS = {"pcrecomp": step_pcrecomp, "system": step_system, "jdk": step_jdk, "ghidra": step_ghidra,
         "venv": step_venv, "sr2-patcher": step_patcher, "sdl3": step_sdl3, "gpucrash": step_gpucrash,
         "wine": step_wine, "wine-prefix": step_wine_prefix, "game": step_game}


# ------------------------------------------------------------ env + checks
def write_env() -> None:
    if ARGS.dry_run:
        return
    lines = ["# generated by setup.py — source this file", f"export SR2_EXTERN={shlex.quote(str(EXTERN))}"]
    paths = []
    if JDK_DIR.exists():
        lines.append(f"export JAVA_HOME={shlex.quote(str(JDK_DIR))}")
        paths.append('"$JAVA_HOME/bin"')
    if (EXTERN / "ghidra").exists():
        lines.append(f"export GHIDRA_HOME={shlex.quote(str(EXTERN / 'ghidra'))}")
        lines.append(f"export GHIDRA_PROJ={shlex.quote(str(GHIDRA_PROJ))}")
        paths.append('"$GHIDRA_HOME/support"')
    if (EXTERN / "venv").exists():
        lines.append(f"export VIRTUAL_ENV={shlex.quote(str(EXTERN / 'venv'))}")
        paths.append('"$VIRTUAL_ENV/bin"')
    if wine_bin().exists():
        # Not WINEPREFIX itself: sourcing env.sh must not redirect another Wine.
        lines.append(f"export SR2_WINE={shlex.quote(str(EXTERN / 'wine'))}")
        lines.append(f"export SR2_WINEPREFIX={shlex.quote(str(WINE_PREFIX))}")
    if paths:
        lines.append("export PATH=" + ":".join(paths) + ':"$PATH"')
    (EXTERN / "env.sh").write_text("\n".join(lines) + "\n")
    log("extern/env.sh written  ->  source extern/env.sh")


def java_major(java: Path) -> str:
    out = subprocess.run([str(java), "-version"], capture_output=True, text=True)
    m = re.search(r'version "(\d+)', out.stderr + out.stdout)
    return m.group(1) if m else "?"


def check() -> int:
    bad = 0

    def report(ok, label, detail=""):
        nonlocal bad
        bad += 0 if ok else 1
        print(f"  [{'ok' if ok else '--'}] {label} {detail}")

    print("System commands:")
    for cmd in SYSTEM:
        report(bool(shutil.which(cmd)), cmd)
    print("Prerequisites:")
    report(bool(shutil.which("uv")), "uv")
    print("extern/:")
    java = JDK_DIR / "bin" / "java"
    report(java.exists() and java_major(java) == JDK_MAJOR, f"jdk {JDK_MAJOR}",
           f"(java {java_major(java)})" if java.exists() else "")
    analyze = EXTERN / "ghidra" / "support" / "analyzeHeadless"
    report(analyze.exists(), f"ghidra {GHIDRA_VERSION}")
    report((EXTERN / "ghidra" / "Ghidra" / "Extensions" / "Jython").is_dir(), "ghidra Jython extension (study/ghidra/*.py)")
    if analyze.exists() and java.exists():
        env = dict(os.environ, JAVA_HOME=str(JDK_DIR))
        try:
            out = subprocess.run([str(analyze)], capture_output=True, text=True,
                                 env=env, timeout=180)
            report("sage" in (out.stdout + out.stderr), "analyzeHeadless starts")
        except Exception as exc:
            report(False, "analyzeHeadless starts", f"({exc})")
    report((EXTERN / "venv" / "bin" / "python").exists(), "venv via uv (unicorn, capstone, pefile, Pillow, pyflakes, vulture)")
    report((EXTERN / "sr2-patcher" / ".git").exists(), "sr2-patcher")
    report((EXTERN / "sdl3" / ".git").exists(), "sdl3")
    pc = EXTERN / "pcrecomp"
    report((pc / ".git").exists() and git_head(pc) == PCRECOMP_COMMIT, "pcrecomp (pinned commit)")
    if (pc / ".git").exists():
        state = patch_series_state(pc)
        report(state == "applied", f"pcrecomp patches applied ({len(pcrecomp_patches())})",
               "" if state == "applied" else f"(working tree: {state})")
    gc = EXTERN / "psp2-gpucrash-parse"
    report((gc / ".git").exists() and git_head(gc) == GPUCRASH_COMMIT, "psp2-gpucrash-parse (pinned commit)")
    report(wine_bin().exists(), f"wine {WINE_VERSION}", f"({wine_version()})" if wine_bin().exists() else "")
    report((WINE_PREFIX / "system.reg").exists(), "wine-prefix")
    print("games/:")
    report((ROOT / "games" / "Raw_Comparison" / ".pristine" / "build.json").exists(),
           "Raw_Comparison (scripts/patch_game.py)")
    return 1 if bad else 0


# --------------------------------------------------------------------- main
def parse() -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Install external tools into extern/.")
    ap.add_argument("--only", help="comma-separated components")
    ap.add_argument("--skip", help="comma-separated components to skip")
    ap.add_argument("--list", action="store_true", help="list components")
    ap.add_argument("--check", action="store_true", help="verify, change nothing")
    ap.add_argument("--yes", "-y", action="store_true", help="no confirmation prompts")
    ap.add_argument("--force", action="store_true", help="reinstall even if present")
    ap.add_argument("--dry-run", action="store_true", help="show actions, do nothing")
    return ap.parse_args()


def main() -> int:
    global ARGS
    ARGS = parse()
    if not sys.platform.startswith("linux"):
        print("setup.py supports Linux only (see rules.md).", file=sys.stderr)
        return 2
    if ARGS.list:
        print("\n".join(COMPONENTS))
        return 0
    if ARGS.check:
        return check()

    wanted = [c.strip() for c in (ARGS.only or ",".join(COMPONENTS)).split(",") if c.strip()]
    unknown = [c for c in wanted + (ARGS.skip or "").split(",") if c and c not in COMPONENTS]
    if unknown:
        print(f"unknown component(s): {', '.join(unknown)}", file=sys.stderr)
        return 2
    for c in list(wanted):
        for dep in DEPENDS.get(c, []):
            if dep not in wanted:
                wanted.append(dep)
    skip = {c.strip() for c in (ARGS.skip or "").split(",")}
    todo = [c for c in COMPONENTS if c in wanted and c not in skip]

    free_gb = shutil.disk_usage(ROOT).free / 2**30
    if free_gb < 3:
        warn(f"only {free_gb:.1f} GiB free; Ghidra and the JDK need about 3 GiB.")
    if not shutil.which("git") and any(c in todo for c in ("sr2-patcher", "sdl3", "pcrecomp")):
        warn("git is missing; the system step must install it first.")

    if not ARGS.dry_run:
        EXTERN.mkdir(exist_ok=True)
    ensure_gitignore()

    failures = []
    for name in todo:
        log(f"=== {name} ===")
        try:
            STEPS[name]()
        except (SetupError, subprocess.CalledProcessError, OSError) as exc:
            warn(f"{name} failed: {exc}")
            failures.append(name)
    write_env()
    log("Reminder: record every new dependency (URL, commit, licence) in THIRD_PARTY.md "
        "(rules.md #11) and commit manifest/deps.sha256.")
    if failures:
        warn("failed: " + ", ".join(failures))
        return 1
    log("done.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
