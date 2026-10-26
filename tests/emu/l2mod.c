/* l2mod.c — the glue of one module's lift in the level-2 host: compiled
 * into build/emu/mods/<module>.so with the lift (tests/emu/Makefile), every
 * symbol hidden but l2mod_init and l2mod_lookup, so the 25 lifts, which
 * all name their functions sub_<preferred address>, live in one process.
 *
 * The lift addresses its module two ways (pcrecomp PCR-13, design D12): a
 * pointer read from memory is where the module is (its base in the
 * capture), a constant of the code (a tail jump, get-EIP's) is at the
 * preferred base; the lookups below take both, as the in-game bridge does
 * (tests/oracle/sub/sub_rt.c). A target in another module goes to the host
 * (l2_lookup_global); one in no lifted module ends the run (l2_stop). */
#include "recomp_types.h"

#define EXPORT __attribute__((visibility("default")))

static uint32_t base, pref, size;
#ifdef L2_RELOCATED
uint32_t l2_module_base;                /* BASE_<module> of the relocated lift (l2base.h) */
#endif

recomp_func_t l2_lookup_global(uint32_t va);        /* tests/emu/l2host.c */
void l2_stop(uint32_t va) __attribute__((noreturn));

EXPORT void l2mod_init(uint32_t b, uint32_t p, uint32_t s)
{
    base = b;
    pref = p;
    size = s;
#ifdef L2_RELOCATED
    l2_module_base = b;
#endif
}

static recomp_func_t own(uint32_t preferred)
{
    uint32_t lo = 0, hi = recomp_dispatch_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (recomp_dispatch_table[mid].address == preferred)
            return recomp_dispatch_table[mid].func;
        if (recomp_dispatch_table[mid].address < preferred)
            lo = mid + 1;
        else
            hi = mid;
    }
    return NULL;
}

/* an address where the module is now */
EXPORT recomp_func_t l2mod_lookup(uint32_t actual)
{
    return actual - base < size ? own(actual - base + pref) : NULL;
}

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    (void)va;
    return NULL;
}

recomp_func_t recomp_lookup(uint32_t va)
{
    return l2mod_lookup(va);
}

recomp_func_t recomp_lookup_import(uint32_t va)
{
    recomp_func_t f;
    if (base != pref && va - pref < size)     /* a constant of the lift: preferred */
        va = va - pref + base;
    if ((f = l2_lookup_global(va)))
        return f;
    l2_stop(va);
}
