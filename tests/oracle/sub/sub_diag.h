/* sub_diag.h — what the bridge (sub_rt.c) tells the diagnostics (sub_diag.c).
 * Every diagnostic writes to <SR2H_OUT>\<file> without the C heap: the
 * attract's demo 4 reads memory that follows the heap layout (docs/issues.md),
 * so nothing measuring the game may allocate on a heap while it runs. */
#ifndef SUB_DIAG_H
#define SUB_DIAG_H
#include <stdint.h>

/* the environment and the exe's import table read, the crash handler set */
void diag_init(const uint8_t *stubs, int stub_bytes);
/* an entry from real code (index, return address, esp) */
void diag_enter(int i, uint32_t ret, uint32_t esp);
/* a call out to real code */
void diag_out(uint32_t target);
/* the x87 stack at a point of the hand-over (SR2SUB_FPUTRACE) */
void diag_fpu(const char *what, uint32_t at);
/* the module's base is known (a DLL loaded by the game): its imports re-read */
void diag_set_base(uint32_t base);
/* a call through a pointer with no lifted body: a fallback hit or an import */
void diag_unlifted(uint32_t va);

/* appends one formatted line to <SR2H_OUT>\<file> (CreateFile, WriteFile,
 * a stack buffer: no heap); `truncate` starts the file anew */
void diag_append(const char *file, int truncate, const char *fmt, ...);

/* VirtualAlloc'd zeroed memory (never the C heap, see above) */
void *diag_zalloc(uint32_t bytes);

#endif
