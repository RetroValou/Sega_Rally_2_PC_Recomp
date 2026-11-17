# A car's wheel effects (exe 0x449db0)

What the routine computes ([how to read these pages](../README.md)). Read on the patched exe
(the lift's listing, 2026-11-16). Called once a step for each car (ecx the car, plain ret), from
its step (study/graphics-vs-logic.md: step-side; the methods it calls draw the RNG). Its frame
F is 0x100 bytes under the four saved registers (edi at F, esi, ebp, ebx).

✅ (listing):

1. `[0x4d6a68]` bit 0 set: nothing (al holds that byte).
2. F+0x98 = the car's position (+0x24, 4 words), F+0xa8 = its +0x40 (4 words), F+0xb8 = its angles
   (+0x34, +0x38, +0x3c), F+0xc4..0xcc = 0.
3. The camera C = `[[car+0x178]]`: its +0x14 gives its position P (x in ebx, y z w at F+0x30), its
   +0x10 its angles (a, b, c).
4. F+0x60 = (0, 0, 1) turned about y by the car's +0x38 (0x46b880), about x by its +0x34
   (0x46b820), about y by −b, about x by −a: the car's forward in the camera's axes.
5. F+0x74 = the car's position − P (0x46b730); F+0x2c = its three words and P's w, normalized four
   lanes (0x46b770); F+0x1c = that turned by −b, −a.
6. d = F+0x1c · F+0x60 (0x46b670), stored at F+0x10 and given to the car's +0xe0; F+0x10 then
   holds |d| (negated when below `[0x4952f4]`, x87 compare).
7. The wheels' positions F+0xd0 + 16 k (k 0-3, three words zeroed first): 0x4794a0 (ecx the car;
   car+0x128, F+0xd0).
8. F+0x70 = 1 when the race block's +0x38 is not 5 and the car's +0x174 is 2; F+0x18 = the car's
   +0x38(); its +0x44(0); F+0x5c = 1 when 0x455830() is 2 and the car's +0x44(0) & 0xf is
   neither 8 nor 9; F+0x4c..0x54, F+0x88..0x90, F+0x3c..0x44 zeroed; the car's +0x1a4 counted up.
9. The wheels from 0 (the car's +0x14() false) or 2 (true) to 3, each (w its index, q = F+0xd0 +
   16 w): its matrix (0x47dc10: ecx the wheel `[[car+0x18]+4w]`, q, the car's +0x38 plus, front
   wheels, the steering ftol(`[0x49bac0]` × `[[car+0x1c]+0x18]`)); its surface s = (+0x44(w) >>
   4) & 0xf; skipped when the car's +0x30() is true; +0xd8(w, s) when +0x14() and the car's +0x174
   is 2; +0x40(w) above `[0x4bc344]`: q copied to F+0x3c and +0xdc(w, that, s). With F+0x70:
   +0xe4(s) (but s 15 with F+0x18 zero: nothing). Else, rear wheels or s 7: n = cvtss2si(the
   wheel's +0x90 × `[0x49bbd4]`), the step F+0x4c = (its +0x70 − its +0x60) × rcpss(n) (x87
   products, F+0x58 = P's w), F+0x3c = q; then with F+0x18 (s ≥ 5) or for s 10, 15, 7 or F+0x5c:
   the puffs: the viewer `[0x50afdc]+0x38` 1: n halved (or 1 when |d| is above `[0x495694]`,
   checked only with the race block's +0x44 bit 2), n times F+0x3c += F+0x4c (0x46b6f0) and
   +0xd4(w, F+0x3c, F+0x18 or 0); another viewer: one +0xd4. +0xe4(s) after (s 7 only without
   F+0x18).

The shim (src/hle/exe/wheelfx.c) runs the vector helpers natively, the methods and 0x4794a0,
0x455830, 0x488630, 0x47dc10 through the lifted code, and leaves the frame, the registers each
call receives, the x87 window and the xmm registers as the lifted code does.

**Check**: trace-only (exe_hle.c `HLE_TRACE_ONLY_VAS`): its lifted callees (the wheels' matrices 0x47dc10, the car's effect methods: particles and the RNG) write state the check cannot put back; without, 10 414 of SALU's 10 774 calls differed (traces/m8c_replay_salu); with each wheel's first 256 bytes told to the check, 1 114 of the first 2 789 still did (traces/wfc_replay_salu, stopped there; 2026-11-17). Its proof: `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*).
