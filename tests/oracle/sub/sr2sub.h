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
void sr2sub_first_hit(int i);

void sr2sub_call_real(uint32_t target);

#endif
