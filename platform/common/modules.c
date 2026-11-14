/* modules.c — the game's DLLs in the native host (M3 spike, docs/design.md
 * §7, D12): each DLL's lift is a shared object (build/linux/mods/<stem>.so,
 * module_glue.c + the lift, every symbol hidden but its init and lookup, so
 * the 31 lifts, which all name their functions sub_<preferred address>,
 * live in one process). win32hle maps the DLL when the game loads it
 * (LoadLibraryA, relocated where there is room); hle_module_loaded below
 * loads its lift, binds its imports and runs its DllMain. CoCreateInstance
 * of a class win32hle does not serve finds its DLL in the patcher's COM
 * manifest (what Wine reads; probing every DLL handed MGInput's object to
 * 16 classes) and asks that DLL's DllGetClassObject. */
#define _GNU_SOURCE
#ifndef SR2_STATIC_MODS
#include <dirent.h>
#include <dlfcn.h>
#endif
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "win32hle.h"
#include "pe_loader.h"

#ifndef REGDB_E_CLASSNOTREG
#define REGDB_E_CLASSNOTREG 0x80040154u
#endif

#define MAXMODS 64
typedef recomp_func_t (*lookup_fn)(uint32_t);
static struct { char stem[64]; uint32_t base, size, pref, entry; lookup_fn lookup; } mods[MAXMODS];
static int nmods;
/* changes at each load and unload: a cached lookup (src/hle) is kept while it holds */
uint32_t sr2_modules_gen;
/* each module's cache of its own lookups (module_glue.c): its slots, rounded up to a power of
 * two (a global, owner 2026-11-14: no limit written in the code; read at each module's first
 * mod_init) */
uint32_t sr2_module_cache_slots = 2048;

/* any lifted function, by the address where it is now: the exe's table,
 * the DLLs', then win32hle's import shims (module_glue.c calls it) */
recomp_func_t sr2_lookup_any(uint32_t va)
{
    recomp_func_t f = recomp_lookup(va);
    return f ? f : recomp_lookup_import(va);
}

/* win32hle's import shim at va (the host's recomp_lookup_import), for the modules: their own
 * recomp_lookup_import is the preferred-address one (module_glue.c) */
recomp_func_t sr2_lookup_shim(uint32_t va)
{
    return recomp_lookup_import(va);
}

/* the modules whose lift has a function entry at preferred address va, by
 * name: "exe" below the DLLs' 0x10000000, else every loaded DLL whose
 * table has it (several when their preferred bases coincide and so do the
 * entries): for the sampler's report (sampler.c) */
void sr2_modules_of(uint32_t va, char *out, size_t n)
{
    size_t k = 0;
    out[0] = 0;
    if (va < 0x10000000u) {
        snprintf(out, n, "exe");
        return;
    }
    for (int i = 0; i < nmods && k + 1 < n; i++)
        if (va - mods[i].pref < mods[i].size && mods[i].lookup(va - mods[i].pref + mods[i].base))
            k += (size_t)snprintf(out + k, n - k, "%s%s", k ? "|" : "", mods[i].stem);
    if (!out[0])
        snprintf(out, n, "?");
}

recomp_func_t hle_lookup_more(uint32_t va)
{
    for (int i = 0; i < nmods; i++)
        if (va - mods[i].base < mods[i].size)
            return mods[i].lookup(va);
    return NULL;
}

static const char *stem_of(const char *path, char *out, size_t n)
{
    const char *s = strrchr(path, '/');
    snprintf(out, n, "%s", s ? s + 1 : path);
    char *dot = strrchr(out, '.');
    if (dot)
        *dot = 0;
    return out;
}

/* a platform's look at a lifted DLL's image once mapped, before its DllMain
 * (the PS Vita's resolution table: platform/vita/resolution.c); NULL: none */
void (*sr2_module_mapped_hook)(const char *stem, uint32_t base, uint32_t span);
/* after a lifted DLL's DllMain, attach or detach (a screen of the game loaded
 * or freed): platform/common/autosave.c; NULL: none */
void (*sr2_screen_hook)(void);

#ifdef SR2_STATIC_MODS
/* the lifts linked in (Makefile `static`, the PS Vita): static_mods.c's
 * table, the stem matched without case */
extern const struct { const char *stem; void (*init)(uint32_t, uint32_t, uint32_t); lookup_fn lookup; } sr2_static_mods[];

int hle_module_loaded(const char *host_path, const pe_image *img)
{
    char stem[64];
    void (*init)(uint32_t, uint32_t, uint32_t) = NULL;
    stem_of(host_path, stem, sizeof stem);
    if (nmods == MAXMODS)
        return 0;
    for (int i = 0; sr2_static_mods[i].stem && !init; i++)
        if (!strcasecmp(sr2_static_mods[i].stem, stem)) {
            init = sr2_static_mods[i].init;
            mods[nmods].lookup = sr2_static_mods[i].lookup;
        }
    if (!init)
        return 0;
#else
/* build/linux/mods/<stem>.so, the stem matched without case */
static int find_lift(const char *stem, char *out, size_t n)
{
    char dir[1024];
    ssize_t len = readlink("/proc/self/exe", dir, sizeof dir - 16);
    if (len <= 0)
        return 0;
    dir[len] = 0;
    char *slash = strrchr(dir, '/');
    if (!slash)
        return 0;
    strcpy(slash, "/mods");
    DIR *d = opendir(dir);
    struct dirent *e;
    int found = 0;
    while (d && (e = readdir(d))) {
        char s[256];
        stem_of(e->d_name, s, sizeof s);
        if (!strcasecmp(s, stem) && strstr(e->d_name, ".so")) {
            found = snprintf(out, n, "%s/%s", dir, e->d_name) < (int)n;   /* 0 if the path does not fit */
            break;
        }
    }
    if (d)
        closedir(d);
    return found;
}

int hle_module_loaded(const char *host_path, const pe_image *img)
{
    char stem[64], so[1200];
    void *h;
    void (*init)(uint32_t, uint32_t, uint32_t);
    stem_of(host_path, stem, sizeof stem);
    if (nmods == MAXMODS || !find_lift(stem, so, sizeof so))
        return 0;
    if (!(h = dlopen(so, RTLD_NOW | RTLD_LOCAL))) {
        fprintf(stderr, "[sr2] %s: %s\n", so, dlerror());
        return 0;
    }
    *(void **)&init = dlsym(h, "mod_init");
    *(void **)&mods[nmods].lookup = dlsym(h, "mod_lookup");
    if (!init || !mods[nmods].lookup) {
        fprintf(stderr, "[sr2] %s: not a module lift\n", so);
        return 0;
    }
#endif
    init(img->base, img->image_base, img->span);
    snprintf(mods[nmods].stem, sizeof mods[nmods].stem, "%s", stem);
    mods[nmods].base = img->base;
    mods[nmods].size = img->span;
    mods[nmods].pref = img->image_base;
    mods[nmods].entry = img->entry;
    nmods++;
    sr2_modules_gen++;
    recomp_lookup_flush();              /* pcrecomp PCR-37: the dispatch cache */
    if (sr2_module_mapped_hook)
        sr2_module_mapped_hook(stem, img->base, img->span);
    int unresolved = recomp_pe_bind(img, hle_resolve_or_stub);
    fprintf(stderr, "[sr2] %s lifted at 0x%08X (%d imports stubbed); DllMain\n", stem, img->base, unresolved);
    uint32_t args[3] = { img->base, 1 /* DLL_PROCESS_ATTACH */, 0 };
    uint32_t ok = hle_call_guest(img->entry, 3, args);
    fprintf(stderr, "[sr2] %s DllMain -> %u\n", stem, ok);
    if (sr2_screen_hook)
        sr2_screen_hook();
    return 1;
}

/* the game's last FreeLibrary of a lifted DLL (pcrecomp PCR-19): its
 * DllMain detaches, then its lift is forgotten; win32hle releases the image
 * and a later LoadLibraryA maps it again, as Wine does (MODE SELECT kept
 * MainMode's data from one visit to the next). The .so stays
 * loaded: its next mod_init gives it the new base. */
void hle_module_unloading(uint32_t base)
{
    for (int i = 0; i < nmods; i++)
        if (mods[i].base == base) {
            uint32_t args[3] = { base, 0 /* DLL_PROCESS_DETACH */, 0 };
            uint32_t ok = hle_call_guest(mods[i].entry, 3, args);
            fprintf(stderr, "[sr2] %s DllMain(detach) -> %u; unloaded\n", mods[i].stem, ok);
            mods[i] = mods[--nmods];
            sr2_modules_gen++;
            recomp_lookup_flush();
            if (sr2_screen_hook)
                sr2_screen_hook();
            return;
        }
}

/* ---- COM: the MUSASHI DLLs' classes ---- */
static const uint8_t IID_IClassFactory[16] = { 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                               0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 };

static uint32_t vcall(uint32_t obj, int slot, int nargs, const uint32_t *args)
{
    uint32_t a[8] = { obj };
    for (int i = 0; i < nargs; i++)
        a[1 + i] = args[i];
    return hle_call_guest(MEM32(MEM32(obj) + 4u * (uint32_t)slot), nargs + 1, a);
}

static uint32_t load_library(const char *name)
{
    uint32_t mark = hle_scratch_mark(), s = hle_scratch_copy(name, (uint32_t)strlen(name) + 1);
    uint32_t h = hle_call_guest(hle_resolve("LoadLibraryA"), 1, &s);
    hle_scratch_release(mark);
    return h;
}

/* The classes and their files, from the patcher's COM manifest
 * (MUSASHI\MUSASHI.manifest: <file name="X.dll"> then its <comClass
 * clsid="{...}">), which is what lets Wine find them; read once. */
static struct { char clsid[40], file[64]; } classes[32];
static int nclasses = -1;

static void read_manifest(void)
{
    FILE *f = fopen("MUSASHI/MUSASHI.manifest", "r");
    char line[512], file[64] = "";
    nclasses = 0;
    while (f && fgets(line, sizeof line, f)) {
        char *p;
        if ((p = strstr(line, "<file name=\"")))
            sscanf(p + 12, "%63[^\"]", file);
        if ((p = strstr(line, "clsid=\"")) && file[0] && nclasses < 32) {
            sscanf(p + 7, "%39[^\"]", classes[nclasses].clsid);
            snprintf(classes[nclasses].file, sizeof classes[nclasses].file, "%s", file);
            nclasses++;
        }
    }
    if (f)
        fclose(f);
    fprintf(stderr, "[sr2] COM manifest: %d classes\n", nclasses);
}

uint32_t hle_com_server_create(uint32_t clsid, uint32_t outer, uint32_t iid, uint32_t out)
{
    char s[40], path[100];
    if (nclasses < 0)
        read_manifest();
    hle_guid_string((const uint8_t *)hle_ptr(clsid), s);
    for (int i = 0; i < nclasses; i++) {
        if (strcasecmp(classes[i].clsid, s))
            continue;
        snprintf(path, sizeof path, "MUSASHI\\%s", classes[i].file);
        uint32_t h = load_library(path);
        if (!h)
            return REGDB_E_CLASSNOTREG;
        uint32_t mark = hle_scratch_mark();
        uint32_t fn = hle_module_export(h, hle_scratch_copy("DllGetClassObject", 18));
        uint32_t cf = hle_scratch(4), iidcf = hle_scratch_copy(IID_IClassFactory, 16), hr = REGDB_E_CLASSNOTREG;
        if (fn) {
            uint32_t a[3] = { clsid, iidcf, cf };
            hr = hle_call_guest(fn, 3, a);
            if (hr)
                fprintf(stderr, "[sr2] %s DllGetClassObject -> 0x%08X\n", classes[i].file, hr);
            if (!hr) {
                uint32_t fac = MEM32(cf), ci[3] = { outer, iid, out };
                hr = vcall(fac, 3, 3, ci);              /* IClassFactory::CreateInstance */
                vcall(fac, 2, 0, NULL);                 /* Release */
            }
        }
        hle_scratch_release(mark);
        char si[40] = "";
        if (iid)
            hle_guid_string((const uint8_t *)hle_ptr(iid), si);
        fprintf(stderr, "[sr2] CoCreateInstance(%s, %s): %s -> 0x%08X\n", s, si, classes[i].file, hr);
        return hr;
    }
    return REGDB_E_CLASSNOTREG;                         /* ole32.c logs it */
}
