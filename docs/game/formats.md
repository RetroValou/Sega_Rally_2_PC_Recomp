# File formats

Marks as in [overview.md](overview.md). All 🔶 unless marked: taken from the
sr2-patcher notes, not re-checked by us yet. Full detail:
`study/reference/sr2-patcher-digest.fr.md` §12.

| Format | What we know | Status |
|---|---|---|
| `data1.cab` | InstallShield 5, signature `0x28635349`; version `0x01000004` (eu: raw deflate per file) or `0x01005100` (blocks of u16 length + deflate, 10240 bytes out). 25 groups; the four `BINDATA` groups form one asset set split by size. Reader: `Cabinet` class of sr2-patcher | used ✅ (install works) |
| Play disc `bindata\<dir>.cab` | MSZIP, read by `cabinet.dll` FDI; `diskid.2` says "Please enjoy SEGA RALLY 2." | 🔶 |
| `.mdl` | one block of file offsets turned into pointers at load (`0x474e80`); DWORD 0 size, root node at `size − 0x80`. Node `0x80` bytes (mesh, flags, index, type, bounding sphere, position/rotation/scale, child/next). Mesh `0x20` bytes, vertices 32 bytes (pos, normal, u, v). Per car: `s_/m_/l_/r_<car>.mdl` LODs, lighting kits, glow quads | 🔶 |
| `.TXR` | `RTEX`, count, 16-byte entries `(format, width, bytes, 0)`, pixels from `0x1000`. Format 0 = 565, 2 = 1555, 8 = 4444; height = bytes/(width·2). UV tables live in the screen DLLs' `.data` | 🔶 |
| `.bg` | full-screen 16-bit 565 pictures; loaded `0x415110`, 565→555 `0x415180`, copied to the locked back buffer `0x415210` | 🔶 |
| `.SKY` / `.SEA` | per-course sky and sea, loaded `0x462b80` | ❓ layout |
| Course and collision data (`BINDATA 3`) | | ❓ |
| `SR2.CFG`, `SR2.DSP` | [runtime.md](runtime.md#configuration-and-saves-) | 🔶 |
| `SR2_SAVE.DAT` | obfuscated, routine `0x44f710`; layout beyond the record table ❓ | 🔶 |
| `MPDATA.DAT` | `0x80`-byte header (connection type, COM settings, IP, modem) + `0x44`-byte driver profiles | 🔶 |
| `.SR2`, `.REP` | [replays.md](replays.md) | ✅ decoded |
| Music | play disc audio tracks 2–14 → `music\track02.wav` … `track14.wav` (13 files) | ✅ ripped by `scripts/patch_game.py` |

Pitfall worth remembering for the recompiled build 🔶: with the desert
lighting kit, `0x4cd2cc[car]` is added to the root z of `de_light.mdl`
(`0x46a609`) at each car creation; models stay loaded between races of the
same car, so the glow moves forward one step per race. Reloading models
cleanly would "fix" this bug unintentionally (rules: bugs reproduced until
parity).
