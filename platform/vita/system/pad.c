/* pad.c — 8 KB of read-only padding, linked in only when the code segment
 * ends too close to the data segment for vita-elf-create (elf_room.sh) */
const unsigned char sr2_elf_pad[8192] = { 1 };
