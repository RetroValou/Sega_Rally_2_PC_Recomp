/* sr2sub.h — the substitution DLL (recomp-tests.md level 3): lifted
 * functions run in place of the original ones inside the game under Wine. */
#ifndef SR2SUB_H
#define SR2SUB_H
#include <stdint.h>

typedef struct {
    uint32_t addr;          /* original entry */
    void (*fn)(void);       /* its switch: the lifted body when on, the real code when off */
    int always_on;          /* a --closure callee: lifted whenever called */
} sr2sub_root;

extern const sr2sub_root SR2SUB_ROOTS[];      /* sorted by address */
extern const int SR2SUB_NROOTS;
extern unsigned char sr2sub_on[];
extern unsigned char sr2sub_hit[];      /* the lifted body ran at least once */

/* the module this DLL substitutes (sub_roots.c, extract.py): "" for the exe;
 * SR2SUB_ROOTS hold preferred addresses, the module is at *SR2SUB_BASE */
extern const char SR2SUB_MODULE[];
extern const uint32_t SR2SUB_PREFERRED, SR2SUB_SIZE;
extern uint32_t *const SR2SUB_BASE;
#define SR2SUB_AT(preferred) ((preferred) - SR2SUB_PREFERRED + *SR2SUB_BASE)
void sr2sub_first_hit(int i);

void sr2sub_call_real(uint32_t target);

#endif
