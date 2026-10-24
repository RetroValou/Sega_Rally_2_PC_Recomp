# lifter

x86 → C translator. Reads `generated/image/` and `analysis/<module>/`
(seeds, jump tables, vtables, overrides); writes `generated/<module>/*.c`.
Two float modes (rules.md, floating point): 24-bit `float` and 53-bit
`double` rounded at stores; parity runs use 53-bit like the oracle.
Tests: `tests/lifter/` (instruction level, CI) and `tests/emu/` (functions
under Unicorn vs lifted). To be written (M1–M2).
