#!/usr/bin/env python3
"""cpu_runner.py — the real CPU as the reference of level 1
(docs/testing/recomp-tests.md): runs pcrecomp difftest cases natively, in a
32-bit process, and returns what Unicorn's run_unicorn() returns (regs,
eflags, mem, fp_depth), so pcrecomp's diff() compares the lifted C with the
hardware. Unicorn does not reproduce the x87 transcendentals' microcode nor
the SSE estimates; this does, on this machine's CPU.

    from cpu_runner import run_cpu          # list[Case] -> list[dict]

The runner is a freestanding i386 program (gcc -m32 -nostdlib -static, no
32-bit libc needed): it maps the test window at difftest's BASE with
MAP_FIXED, and for every case copies the code, sets the memory, the
registers, EFLAGS, the x87 control word (0x027F, 53-bit as under Wine) and
MXCSR (0x1F80), runs the code, comes back through a jump appended to it,
and writes the registers, EFLAGS, the x87 stack depth and every byte of the
window that changed. Each case runs in a forked child: a case the CPU
faults on comes back as {"fault": signal}. Cases that write esp are not
supported.
"""
from __future__ import annotations

import os
import struct
import subprocess
import tempfile

RUNNER = r"""
typedef unsigned int u32; typedef unsigned char u8; typedef unsigned short u16;
#define BASE %(base)uu
#define SIZE %(size)uu
#define NCASES %(n)u

struct mm { u32 addr, len, prot, flags, fd, off; };
static long sys1(long n, long a) { long r; __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "b"(a) : "memory"); return r; }
static long sys3(long n, long a, long b, long c) { long r; __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "b"(a), "c"(b), "d"(c) : "memory"); return r; }

static void out(const void *p, u32 n) { sys3(4, 1, (long)p, n); }
static long sys0(long n) { long r; __asm__ volatile("int $0x80" : "=a"(r) : "a"(n) : "memory"); return r; }

struct st { u32 eax, ecx, edx, ebx, esp, ebp, esi, edi; };
/* globals, not static: the asm below names them */
struct st in_r, out_r;
u32 out_flags; u16 out_sw;
u32 host_esp, ret_slot;

/* code at BASE, then `jmp dword ptr [ret_slot]` (FF 25 abs32) back here */
__attribute__((naked, used)) static void enter(void) {
    __asm__ volatile(
        "pushal\n\t"
        "mov %%esp, host_esp\n\t"
        "fninit\n\t"
        "pushl $0x027f\n\t" "fldcw (%%esp)\n\t" "addl $4, %%esp\n\t"
        "pushl $0x1f80\n\t" "ldmxcsr (%%esp)\n\t" "addl $4, %%esp\n\t"
        "pushl $0x202\n\t" "popfl\n\t"
        "mov in_r+0, %%eax\n\t" "mov in_r+4, %%ecx\n\t" "mov in_r+8, %%edx\n\t" "mov in_r+12, %%ebx\n\t"
        "mov in_r+20, %%ebp\n\t" "mov in_r+24, %%esi\n\t" "mov in_r+28, %%edi\n\t"
        "mov in_r+16, %%esp\n\t"
        "jmp *BASE_ADDR\n\t"
        ".globl back\n"
        "back:\n\t"
        "mov %%eax, out_r+0\n\t" "mov %%ecx, out_r+4\n\t" "mov %%edx, out_r+8\n\t" "mov %%ebx, out_r+12\n\t"
        "mov %%esp, out_r+16\n\t" "mov %%ebp, out_r+20\n\t" "mov %%esi, out_r+24\n\t" "mov %%edi, out_r+28\n\t"
        "mov host_esp, %%esp\n\t"          /* back on the host stack first (mov keeps the flags) */
        "pushfl\n\t" "popl out_flags\n\t"
        "fnstsw out_sw\n\t"
        "popal\n\t"
        "ret\n\t");          /* basic asm (no operands): the doubled percent signs of the template reach gcc single */
}
u32 BASE_ADDR = BASE;
extern void back(void);

%(cases)s

static u8 before[SIZE];

void _start(void) {
    struct mm m = { BASE, SIZE, 7, 0x32, (u32)-1, 0 };   /* old_mmap: RWX, MAP_PRIVATE|MAP_FIXED|MAP_ANONYMOUS */
    u32 i, k;
    if ((u32)sys1(90, (long)&m) != BASE) { out("MMAP", 4); sys1(1, 2); }
    ret_slot = (u32)back;
    for (i = 0; i < NCASES; i++) {
        const struct kase *c = &CASES[i];
        u8 *w = (u8 *)BASE;
        for (k = 0; k < SIZE; k++) w[k] = 0;
        for (k = 0; k < c->ncode; k++) w[k] = c->code[k];
        w[c->ncode] = 0xff; w[c->ncode + 1] = 0x25;
        *(u32 *)(w + c->ncode + 2) = (u32)&ret_slot;
        for (k = 0; k < c->nmem; k++) w[c->mem[k].va - BASE] = c->mem[k].b;
        for (k = 0; k < SIZE; k++) before[k] = w[k];
        in_r = c->r;
        /* each case in a child: an exception (#DE, #UD...) kills the child,
           and the parent reports the case as faulted */
        if (sys0(2) == 0) {                                   /* fork */
            enter();
            out(&out_r, sizeof out_r); out(&out_flags, 4); out(&out_sw, 2);
            for (k = c->ncode + 6; k < SIZE; k++)
                if (w[k] != before[k]) { u32 a = BASE + k; out(&a, 4); out(&w[k], 1); }
            { u32 end = 0; out(&end, 4); }
            sys1(1, 0);
        } else {
            int status = 0;
            sys3(7, -1, (long)&status, 0);                    /* waitpid */
            if (status & 0x7f) {                              /* killed by a signal */
                static const u32 fault[8] = {0xFA017EDu, 0xFA017EDu, 0xFA017EDu, 0xFA017EDu,
                                             0xFA017EDu, 0xFA017EDu, 0xFA017EDu, 0xFA017EDu};
                u32 sig = status & 0x7f, end = 0; u16 z = 0;
                out(fault, sizeof fault); out(&sig, 4); out(&z, 2); out(&end, 4);
            }
        }
    }
    sys1(1, 0);
}
"""


def _c_case(i, case, start_regs):
    code = ",".join(str(b) for b in case.code)
    mem = [(va + j, b) for va, data in case.mem.items() for j, b in enumerate(data)]
    mtab = ",".join(f"{{{va}u,{b}}}" for va, b in mem) or "{0,0}"
    r = start_regs
    regs = ",".join(f"{r[n]}u" for n in ("eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"))
    return (f"static const u8 code{i}[] = {{{code}}};\n"
            f"static const struct mb mem{i}[] = {{{mtab}}};\n"), \
        f"{{code{i}, {len(case.code)}, mem{i}, {len(mem)}, {{{regs}}}}}"


def run_cpu(cases, dt) -> list[dict]:
    """cases: difftest Cases; dt: the difftest module (BASE, SIZE, REGS)."""
    decls, items = [], []
    for i, c in enumerate(cases):
        d, it = _c_case(i, c, c.start_regs())
        decls.append(d)
        items.append(it)
    body = ("struct mb { u32 va; u8 b; };\n"
            "struct kase { const u8 *code; u32 ncode; const struct mb *mem; u32 nmem; struct st r; };\n"
            + "".join(decls) + f"static const struct kase CASES[] = {{{','.join(items)}}};\n")
    src = RUNNER % {"base": dt.BASE, "size": dt.SIZE, "n": len(cases), "cases": body}
    with tempfile.TemporaryDirectory() as d:
        c, exe = os.path.join(d, "runner.c"), os.path.join(d, "runner")
        open(c, "w").write(src)
        subprocess.run(["gcc", "-m32", "-O1", "-nostdlib", "-static", "-fno-pie", "-no-pie", "-fno-stack-protector",
                        "-ffreestanding", "-mno-sse", "-w", c, "-o", exe], check=True)
        data = subprocess.run([exe], capture_output=True, check=True).stdout
    res, off = [], 0
    for _ in cases:
        regs = struct.unpack_from("<8I", data, off)
        off += 32
        eflags, sw = struct.unpack_from("<IH", data, off)
        off += 6
        mem = {}
        while True:
            (a,) = struct.unpack_from("<I", data, off)
            off += 4
            if a == 0:
                break
            mem[a] = data[off]
            off += 1
        if regs[0] == 0xFA017ED and regs[7] == 0xFA017ED:
            res.append({"fault": eflags})                     # the signal that killed the case
            continue
        res.append({"regs": dict(zip(dt.REGS, regs)), "eflags": eflags, "mem": mem,
                    "fp_depth": (8 - ((sw >> 11) & 7)) & 7, "st": []})
    return res
