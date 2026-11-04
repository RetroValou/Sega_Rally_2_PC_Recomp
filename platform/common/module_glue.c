/* module_glue.c — one DLL's lift as a shared object of the native host
 * (modules.c): compiled with the lift into build/linux/mods/<stem>.so,
 * every symbol hidden but mod_init and mod_lookup.
 *
 * The lift addresses its module two ways (pcrecomp PCR-13, design D12): a
 * pointer read from memory is where the module is, a constant of the code
 * (a tail jump, get-EIP's) is at the preferred base; the lookups take both.
 * A target outside the module goes to the host (sr2_lookup_any). */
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
#define OWN_CACHE 2048u
static struct { uint32_t va; recomp_func_t fn; } own_cache[OWN_CACHE];

EXPORT void mod_init(uint32_t b, uint32_t p, uint32_t s)
{
    memset(own_cache, 0, sizeof own_cache);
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
    uint32_t slot = (va ^ (va >> 11)) & (OWN_CACHE - 1);
    if (own_cache[slot].va == va && own_cache[slot].fn)
        return own_cache[slot].fn;
    recomp_func_t f = mod_lookup(va);
    if (f) {
        own_cache[slot].va = va, own_cache[slot].fn = f;
        return f;
    }
    return sr2_lookup_any(va);
}

recomp_func_t recomp_lookup_import(uint32_t va)
{
    if (base != pref && va - pref < size)     /* a constant of the lift: preferred */
        return mod_lookup(va - pref + base);
    return NULL;
}
