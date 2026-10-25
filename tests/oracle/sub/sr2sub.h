/* sr2sub.h — the substitution DLL (recomp-tests.md level 3): lifted
 * functions run in place of the original ones inside the game under Wine. */
#ifndef SR2SUB_H
#define SR2SUB_H
#include <stdint.h>

typedef struct {
    uint32_t addr;          /* original entry */
    void (*fn)(void);       /* its lifted body */
} sr2sub_root;

extern const sr2sub_root SR2SUB_ROOTS[];      /* the substituted entries */
extern const int SR2SUB_NROOTS;
extern const sr2sub_root SR2SUB_LIFTED[];     /* every lifted body, sorted: calls through pointers */
extern const int SR2SUB_NLIFTED;

void sr2sub_call_real(uint32_t target);

#endif
