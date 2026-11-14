#!/usr/bin/env python3
"""hot_report.py — reads the per-function probes (platform/common/hotprobe.h):
which graphics or sound code is hot, and could it leave the game's thread?

    # the candidates for a second effects run: hot code that reaches an import of
    # the domain, plus the controls (code known to act on the game: they must fail)
    extern/venv/bin/python study/tools/hot_report.py roots --fx fx1.txt --hot hot.txt -o roots.txt
    # the verdicts, from the run with SR2FX_ROOTS=roots.txt
    extern/venv/bin/python study/tools/hot_report.py report --fx fx2.txt --hot hot.txt [--windows 3-9]
    # what the time goes to, alone (the console's hotprobe.txt)
    extern/venv/bin/python study/tools/hot_report.py time --hot hot.txt --windows 3-9
    # the same over a part of the scenario (the windows' P lines), and the windows' steps
    extern/venv/bin/python study/tools/hot_report.py time --hot hot.txt --steps 16600-23000
    extern/venv/bin/python study/tools/hot_report.py steps --hot hot.txt

A root's verdict, all of it measured but the eax liveness (static, from the
lift's listing of each call site the run took; 🔶 until a drop run confirms):

  movable    nothing outside it read what it wrote, no write to its caller's
             frame, no use of the RNG, imports of the domain only, callers
             ignore or can be given its return value, stack and x87 balanced.
  blocked    with the reasons: the escapes name who read what it wrote.

movable is a lead (rules.md #12): the test is a drop run, the function skipped
(SR2FX_DROP) and the traces compared. Prints addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import argparse
import collections
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GEN = ROOT / "generated" / "pcrecomp"
CLS = ("gfx", "snd", "input", "file", "time", "sync", "other")
MOD_DOMAIN = {"MGameD3D": "gfx", "MGameGL": "gfx", "MGLBackground": "gfx", "MGAudio": "snd", "MGSound": "snd", "MStream": "snd"}
CONTROLS = [("exe", 0x424e90), ("exe", 0x470fd0)]   # the particle update draws the RNG; the step is the game
MAIN_LOOP = {("exe", 0x470fd0), ("exe", 0x4287f0)}   # the step, the frame gate (rules.md #21)


class Func:
    __slots__ = ("id", "mod", "va", "calls", "reads", "writes", "stack_writes", "rng_r", "rng_w", "threads", "ret_n", "eax0", "ret_var", "pop0", "pop_var",
                 "fp0", "fp_var", "clobbers", "cls", "callers", "callees", "imports", "self_", "incl", "wcalls", "tag")

    def key(self):
        return (self.mod, self.va)


def read_fx(path: Path):
    funcs: dict[int, Func] = {}
    edges, roots, escapes = [], {}, []
    for line in path.read_text().splitlines():
        p = line.split()
        if not p:
            continue
        if p[0] == "F":
            f = Func()
            f.id, f.mod, f.va, f.calls = int(p[1]), p[2], int(p[3], 16), int(p[4])
            f.reads, f.writes, f.stack_writes, f.rng_r, f.rng_w, f.threads, f.ret_n = map(int, p[5:12])
            f.eax0, f.ret_var, f.pop0, f.pop_var, f.fp0, f.fp_var, f.clobbers = int(p[12], 16), int(p[13]), int(p[14]), int(p[15]), int(p[16]), int(p[17]), int(p[18])
            f.cls = {kv.split("=")[0]: int(kv.split("=")[1]) for kv in p[19:]}
            f.callers, f.callees, f.imports = collections.Counter(), collections.Counter(), collections.Counter()
            f.self_ = f.incl = f.wcalls = 0
            f.tag = ""
            funcs[f.id] = f
        elif p[0] == "E":
            edges.append((int(p[1]), int(p[2]), int(p[3], 16), int(p[4])))
        elif p[0] == "I":
            funcs[int(p[1])].imports[" ".join(p[3:])] += int(p[2])
        elif p[0] == "R":
            roots[int(p[1])] = dict(id=int(p[2]), acts=int(p[5]), escapes=int(p[6]), stack_out=int(p[7]), rng=int(p[8]), read=int(p[9]), live=int(p[10]), written=int(p[11]))
        elif p[0] == "X":
            escapes.append((int(p[1]), int(p[2]), int(p[3]), int(p[4])))
    for a, b, site, n in edges:
        funcs[a].callees[b] += n
        funcs[b].callers[a] += n
    return funcs, edges, roots, escapes


def window_steps(path: Path) -> list[tuple[int, int, int] | None]:
    """per W line, in file order: (window, first step, last step) from the P line
    that follows it (hot probes since 2026-11-14), else None"""
    out: list = []
    for line in path.read_text().splitlines():
        p = line.split(" ")
        if p[0] == "W":
            out.append([int(p[1]), None])
        elif p[0] == "P" and out:
            out[-1][1] = (int(p[1]), int(p[2]))
    return [(w, *r) if r else None for w, r in out]


def read_hot(path: Path, windows: str | None, steps: str | None = None):
    """(per function: (self, incl, calls)), per import samples, totals.
    steps A-B: only the windows whose steps lie within A..B (their P lines)"""
    lo, hi = (0, 1 << 30)
    if windows:
        a, _, b = windows.partition("-")
        lo, hi = int(a), int(b or a)
    keep = None
    if steps:
        a, _, b = steps.partition("-")
        slo, shi = int(a), int(b or a)
        keep = [r is not None and slo <= r[1] and r[2] <= shi for r in window_steps(path)]
    per, hosts = collections.defaultdict(lambda: [0, 0, 0]), collections.Counter()
    tot = dict(seconds=0.0, samples=0, idle=0, wait=0, windows=0)
    on = False
    nw = -1
    for line in path.read_text().splitlines():
        p = line.split(" ")
        if p[0] == "W":
            nw += 1
            on = lo <= int(p[1]) <= hi and (keep is None or keep[nw])
            if on:
                tot["windows"] += 1
                tot["seconds"] += float(p[2])
                tot["samples"] += int(p[3])
                tot["idle"] += int(p[4])
                tot["wait"] += int(p[5])
        elif on and p[0] == "T":
            r = per[(p[1], int(p[2], 16))]
            r[0] += int(p[4])
            r[1] += int(p[5])
            r[2] += int(p[3])
        elif on and p[0] == "H":
            hosts[" ".join(p[2:])] += int(p[1])
    return per, hosts, tot


def tag_domains(funcs):
    """mixed: holds the simulation step or the frame gate (the main loop reaches
    everything); gfx/snd: reaches an import of the domain, or lies in its module;
    gfx-sub/snd-sub: every measured caller is of the domain."""
    above = [f for f in funcs.values() if (f.mod, f.va) in MAIN_LOOP]
    while above:
        f = above.pop()
        if f.tag != "mixed":
            f.tag = "mixed"
            above += [funcs[c] for c in f.callers]
    for f in funcs.values():
        if f.tag:
            continue
        if f.cls.get("gfx") or MOD_DOMAIN.get(f.mod) == "gfx":
            f.tag = "gfx"
        elif f.cls.get("snd") or MOD_DOMAIN.get(f.mod) == "snd":
            f.tag = "snd"
    changed = True
    while changed:
        changed = False
        for f in funcs.values():
            if f.tag or not f.callers:
                continue
            tags = {funcs[c].tag.split("-")[0] for c in f.callers}
            if len(tags) == 1 and tags <= {"gfx", "snd"}:
                f.tag = tags.pop() + "-sub"
                changed = True


# ---- the static half: is a register read after this call returns? ----
LINE = re.compile(r"/\* 0x([0-9A-Fa-f]{8}): ([^*]*?)\s*\*/")
LISTINGS: dict[str, dict[int, str]] = {}


def listing(mod: str) -> dict[int, str]:
    if mod not in LISTINGS:
        d = GEN / "lift" if mod == "exe" else GEN / mod / "lift"
        out: dict[int, str] = {}
        for f in sorted(d.glob("recomp_*.c")):
            for m in LINE.finditer(f.read_text(errors="replace")):
                out.setdefault(int(m.group(1), 16), m.group(2))
        LISTINGS[mod] = out
    return LISTINGS[mod]


REGS = {"eax": r"\b(eax|ax|al|ah)\b", "edx": r"\b(edx|dx|dl|dh)\b", "ecx": r"\b(ecx|cx|cl|ch)\b"}
IMPLICIT = {"eax": ("cdq", "cwde", "cbw", "stos", "scas", "mul", "div", "imul", "idiv", "sahf", "cmpxchg", "out", "xlat", "aam", "aad"),
            "edx": ("mul", "div", "imul", "idiv", "in", "out"), "ecx": ("rep", "loop", "jecxz", "jcxz")}


def reg_effect(reg: str, text: str) -> str:
    """"use", "def" or "" for one instruction"""
    parts = text.split(None, 1)
    op, args = parts[0], parts[1] if len(parts) > 1 else ""
    if op == "call":
        return "def"                    # MSVC passes no argument in eax and edx; ecx is `this`, set before
    if op == "rep" or op.startswith("rep"):
        return "use" if reg == "ecx" else ("use" if reg == "eax" and ("stos" in args or "scas" in args) else "")
    if op in ("imul",) and "," in args:
        pass
    elif any(op == i or op.startswith(i) and i in ("stos", "scas") for i in IMPLICIT[reg]):
        return "use"
    if op == "fnstsw" and reg == "eax":
        return "def"
    pat = re.compile(REGS[reg])
    if not pat.search(args):
        return ""
    dst, _, src = args.partition(",")
    full = re.fullmatch(reg, dst.strip()) is not None
    if op == "xor" and full and src.strip() == reg:
        return "def"
    if op in ("mov", "movzx", "movsx", "lea", "pop") and full and not pat.search(src):
        return "def"
    return "use"


def after_call(mod: str, site: int, reg: str, budget: int = 60) -> str:
    """dead (written before any read, on every path followed), live, or returned
    (reaches the function's end: its own caller decides)"""
    code = listing(mod)
    seen, stack = set(), [site]
    result = "dead"
    while stack:
        a = stack.pop()
        while True:
            if a in seen:
                break
            seen.add(a)
            budget -= 1
            if budget < 0:
                return "unknown"
            if a not in code:
                return "unknown"
            text = code[a]
            eff = reg_effect(reg, text)
            if eff == "use":
                return "live"
            if eff == "def":
                break
            op = text.split(None, 1)[0]
            if op.startswith("ret"):
                result = "returned"
                break
            target = re.match(r"j\w+\s+0x([0-9a-fA-F]+)$", text)
            if op == "jmp":
                if not target:
                    return "unknown"
                a = int(target.group(1), 16)
                continue
            if op.startswith("j") and target:
                stack.append(int(target.group(1), 16))
            nexts = [x for x in range(a + 1, a + 16) if x in code]
            if not nexts:
                return "unknown"
            a = nexts[0]
    return result


def return_state(funcs, f, edges):
    """what the callers do with eax, over the call sites the run took"""
    sites = [(funcs[a], site, n) for a, b, site, n in edges if b == f.id]
    out = collections.Counter()
    for caller, site, n in sites:
        if not site:
            out["tail"] += n
            continue
        out[after_call(caller.mod, site, "eax")] += n
    return out


def name(f):
    return f"{f.mod}:0x{f.va:08x}"


def cmd_steps(args):
    for i, r in enumerate(window_steps(args.hot)):
        print(f"W#{i} " + (f"window {r[0]}: steps {r[1]}-{r[2]}" if r else "(no P line)"))


def cmd_time(args):
    per, hosts, tot = read_hot(args.hot, args.windows, args.steps)
    s = tot["samples"] or 1
    print(f"{tot['windows']} windows, {tot['seconds']:.0f} s, {tot['samples']} samples; idle {100 * tot['idle'] / s:.1f}%, waiting for the render thread {100 * tot['wait'] / s:.1f}%\n")
    print("By its own time:\n\n| self % | incl % | calls/s | function |\n|--:|--:|--:|---|")
    for k, (se, inc, calls) in sorted(per.items(), key=lambda kv: -kv[1][0])[:args.n]:
        print(f"| {100 * se / s:.2f} | {100 * inc / s:.2f} | {calls / (tot['seconds'] or 1):.0f} | {k[0]}:0x{k[1]:08x} |")
    print("\nWith its callees:\n\n| incl % | self % | calls/s | function |\n|--:|--:|--:|---|")
    for k, (se, inc, calls) in sorted(per.items(), key=lambda kv: -kv[1][1])[:args.n]:
        print(f"| {100 * inc / s:.2f} | {100 * se / s:.2f} | {calls / (tot['seconds'] or 1):.0f} | {k[0]}:0x{k[1]:08x} |")
    print("\nImports:\n\n| % | import |\n|--:|---|")
    for h, n in hosts.most_common(args.n):
        print(f"| {100 * n / s:.2f} | {h} |")


def cmd_roots(args):
    funcs, *_ = read_fx(args.fx)
    tag_domains(funcs)
    per, _, _ = read_hot(args.hot, args.windows)
    cand = []
    for f in funcs.values():
        if f.tag.split("-")[0] not in ("gfx", "snd"):
            continue
        cand.append((per.get(f.key(), [0, 0, 0])[1], f))
    cand.sort(key=lambda c: -c[0])
    out = [f"{m} 0x{v:08x}" for m, v in CONTROLS]
    out += [f"{f.mod} 0x{f.va:08x}" for inc, f in cand if (f.mod, f.va) not in CONTROLS][:args.n - len(out)]
    args.o.write_text("# hot_report.py roots: the controls, then the hot graphics and sound code\n" + "\n".join(out) + "\n")
    print(f"[hot_report] {len(out)} roots -> {args.o} ({len(cand)} functions in the domains)")


def cmd_report(args):
    funcs, edges, roots, escapes = read_fx(args.fx)
    tag_domains(funcs)
    per, hosts, tot = read_hot(args.hot, args.windows) if args.hot else ({}, collections.Counter(), dict(samples=0))
    s = tot["samples"] or 1
    esc_by_root = collections.defaultdict(list)
    for bit, w, r, n in escapes:
        esc_by_root[bit].append((n, w, r))
    print("| verdict | incl % | self % | root | domain | activations | words read | of which live | words written | eax at return | eax in callers | why |")
    print("|---|--:|--:|---|---|--:|--:|--:|--:|---|---|---|")
    details = []
    rows = []
    for bit, r in roots.items():
        f = funcs[r["id"]]
        why = []
        ctl = (f.mod, f.va) in CONTROLS
        if r["escapes"]:
            why.append(f"{r['escapes']} reads outside")
        if r["stack_out"]:
            why.append(f"{r['stack_out']} writes to its caller's frame")
        if r["rng"]:
            why.append(f"RNG {r['rng']}")
        other = [c for c in ("input", "file", "time", "sync", "other") if f.cls.get(c)]
        if other:
            why.append("imports: " + ",".join(other))
        ret = return_state(funcs, f, edges)
        live = ret.get("live", 0) + ret.get("unknown", 0) + ret.get("returned", 0) + ret.get("tail", 0)
        if f.ret_var and live:
            why.append("varying eax possibly read")
        if f.pop_var:
            why.append("esp varies")
        if f.fp_var or f.fp0:
            why.append(f"x87 stack moves {f.fp0}")
        if f.clobbers:
            why.append(f"saved registers changed {f.clobbers:#x}")
        verdict = "blocked" if why else "movable"
        if ctl:
            verdict = "control: " + verdict
        pv = per.get(f.key(), [0, 0, 0])
        eax = "varies" if f.ret_var else f"always 0x{f.eax0:x}"
        rows.append((pv[1], f"| {verdict} | {100 * pv[1] / s:.2f} | {100 * pv[0] / s:.2f} | {name(f)} | {f.tag} | {r['acts']} | {r['read']} | {r['live']} | {r['written']} | {eax} | {dict(ret)} | {'; '.join(why) or '-'} |"))
        tops = sorted(esc_by_root[bit], reverse=True)[:args.detail]
        if why:
            details.append((pv[1], name(f), tops, f.imports.most_common(8)))
    for _, line in sorted(rows, key=lambda x: -x[0]):
        print(line)
    print("\n## Who reads what they write\n")
    for _, n, tops, imps in sorted(details, key=lambda x: -x[0]):
        print(f"- **{n}**:")
        for c, w, rd in tops:
            print(f"  - {c} reads: written in {name(funcs[w]) if w in funcs else '(before the probe)'}, read by {name(funcs[rd]) if rd in funcs else '(host)'}")
    tagged = collections.Counter(f.tag or "-" for f in funcs.values())
    print(f"\nFunctions run: {len(funcs)}; {dict(tagged)}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    t = sub.add_parser("time")
    t.add_argument("--hot", type=Path, required=True)
    t.add_argument("--windows")
    t.add_argument("--steps", help="A-B: the windows whose steps lie within (P lines, hot probes since 2026-11-14)")
    t.add_argument("-n", type=int, default=40)
    t.set_defaults(fn=cmd_time)
    w = sub.add_parser("steps", help="each window's steps (its P line)")
    w.add_argument("--hot", type=Path, required=True)
    w.set_defaults(fn=cmd_steps)
    r = sub.add_parser("roots")
    r.add_argument("--fx", type=Path, required=True)
    r.add_argument("--hot", type=Path, required=True)
    r.add_argument("--windows")
    r.add_argument("-n", type=int, default=64)
    r.add_argument("-o", type=Path, required=True)
    r.set_defaults(fn=cmd_roots)
    p = sub.add_parser("report")
    p.add_argument("--fx", type=Path, required=True)
    p.add_argument("--hot", type=Path)
    p.add_argument("--windows")
    p.add_argument("--detail", type=int, default=6)
    p.set_defaults(fn=cmd_report)
    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
