# vita_microbench

A small PS Vita app, apart from the game (owner, 2026-11-14: « a special build to test the
ideas »): measurements that answer the doubts met while optimising the port
(study/arcade-v2-town.md). Nothing of the game is in it; it runs on core 0 (its second threads
on core 1) at the game's clocks, writes `ux0:data/sr2/microbench.txt` and exits (~1 min).

    make -C study/vita_microbench          # build/vita_microbench/microbench.vpk (SRCH90009)

The tests:
1. copies: memcpy (newlib's is a jump to sceClibMemcpy), a NEON copy with and without prefetch,
   sceDmacMemcpy; from warm and cold sources, 32 B to 256 KB (d3d_draw's copies);
2. equal-bytes compares: newlib's memcmp, sceClibMemcmp, NEON (the frozen copies' check);
3. the prefetch distance for that compare (fz_pf);
4. the probation hash: 64-bit multiplies (the former fz_hash) against four NEON 32-bit lanes;
5. a clock read (the bench's laps: sceKernelGetProcessTimeWide and the others);
6. a call: direct, through a pointer, a lookup then a pointer, a shim through memory
   registers (the lift's globals), an import (the lifted code's calls into the host);
7. arithmetic: 32-bit division (no divider on the Cortex-A9), 32/64-bit multiplies,
   double/float operations, sqrt (the emulated x87 is double), unaligned loads;
8. core 1 streaming memory while core 0 walks its data (the shared L2: run37, run4);
9. a core 0 → core 1 → core 0 round trip: semaphores, a pthread condition, a spin.

Read with the game's own measurements: each line says what it is.
