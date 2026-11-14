/* module_glue.c — one DLL's lift as a shared object of the native host
 * (modules.c): compiled with the lift into build/linux/mods/<stem>.so,
 * every symbol hidden but mod_init and mod_lookup.
 *
 * The lift addresses its module two ways (pcrecomp PCR-13, design D12): a
 * pointer read from memory is where the module is, a constant of the code
 * (a tail jump, get-EIP's) is at the preferred base; the lookups take both.
 * A target outside the module goes to the host (sr2_lookup_any). */
#include <stdlib.h>
#include <string.h>
#include "recomp_types.h"

#define EXPORT __attribute__((visibility("default")))

static uint32_t base, pref, size;
uint32_t mod_base;                      /* BASE_<module> of the relocated lift (module_base.h) */

recomp_func_t sr2_lookup_any(uint32_t va);          /* modules.c */

/* The lift's own indirect calls ask recomp_lookup below, the same addresses
 * frame after frame: a direct-mapped cache of this module's answers (the
 * host's recomp_lookup has its own, pcrecomp PCR-37, for the rest). Cleared
 * when the module is placed again (mod_init: a new base); used only by
 * lifted code, under win32hle's machine lock (the sampler calls mod_lookup,
 * not this). */
extern uint32_t sr2_module_cache_slots;        /* modules.c: the cache's slots (a power of two) */
static struct own_ent { uint32_t va; recomp_func_t fn; } *own_cache;
static uint32_t own_mask;

EXPORT void mod_init(uint32_t b, uint32_t p, uint32_t s)
{
    if (!own_cache) {
        uint32_t n = 16;
        while (n < sr2_module_cache_slots && n < (1u << 24))
            n <<= 1;
        own_cache = calloc(n, sizeof *own_cache);
        own_mask = own_cache ? n - 1 : 0;
    } else
        memset(own_cache, 0, (size_t)(own_mask + 1) * sizeof *own_cache);
    base = b;
    pref = p;
    size = s;
    mod_base = b;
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
EXPORT recomp_func_t mod_lookup(uint32_t actual)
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
    const uint32_t slot = (va ^ (va >> 11)) & own_mask;
    if (own_cache && own_cache[slot].va == va && own_cache[slot].fn)
        return own_cache[slot].fn;
    recomp_func_t f = mod_lookup(va);
    if (f) {
        if (own_cache)
            own_cache[slot].va = va, own_cache[slot].fn = f;
        return f;
    }
    return sr2_lookup_any(va);
}

recomp_func_t sr2_lookup_shim(uint32_t va);          /* modules.c: win32hle's import shims */

recomp_func_t recomp_lookup_import(uint32_t va)
{
#ifdef RECOMP_SHIM_BASE
    if (va >= (uint32_t)(RECOMP_SHIM_BASE))   /* an import shim (PCR-43 sends those here first) */
        return sr2_lookup_shim(va);
#endif
    if (base != pref && va - pref < size)     /* a constant of the lift: preferred */
        return mod_lookup(va - pref + base);
    return NULL;
}
