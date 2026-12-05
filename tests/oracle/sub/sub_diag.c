/* sub_diag.c — diagnostics of sr2sub.dll, written to the run's folder
 * (<SR2H_OUT>, files moved to the run's --out by run.py):
 *
 *   sub_crash.txt    on an access violation or an illegal instruction (a
 *                    sanitizer trap): where, the stack, the last calls
 *                    out to real code and entries from it (trails, not "last":
 *                    pcrecomp's HYBRID.md)
 *   sub_fpu.txt      SR2SUB_FPUTRACE=<n>: the x87 stack at the entry, around
 *                    every call out and at the exit of the first n entries
 *   fallbacks.txt    each distinct call through a pointer to exe code with no
 *                    lifted body (rules.md: every fallback hit logged), "call"
 *                    or "jump" (a call sets PCR-10's g_call_site, a jump not)
 *   imports.txt      the first call of each import from lifted code (TODO M2a,
 *                    the import census)
 *   lifted_hits.txt  the first run of each lifted body (progress level 3)
 *
 * A DLL's substitution writes <name>_<module stem>.txt instead. The game ends
 * by TerminateProcess, so lines are appended as they happen.
 * No C heap (sub_diag.h). */
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#define RECOMP_TRACK_CALL_SITES
#include "recomp_types.h"
#include "sr2sub.h"
#include "sub_diag.h"

static char outdir[MAX_PATH];

void diag_append(const char *file, int truncate, const char *fmt, ...)
{
    char path[MAX_PATH + 32], line[1024];
    va_list ap;
    int n;
    HANDLE h;
    DWORD done;
    if (!outdir[0])
        return;
    va_start(ap, fmt);
    n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n >= (int)sizeof line)
        n = sizeof line - 1;
    if (SR2SUB_MODULE[0]) {             /* a DLL's substitution: its own files, <file>_<module stem>.txt */
        char stem[64], *dot;
        const char *ext = strrchr(file, '.');
        lstrcpynA(stem, SR2SUB_MODULE, sizeof stem);
        if ((dot = strrchr(stem, '.')))
            *dot = 0;
        snprintf(path, sizeof path, "%s\\%.*s_%s%s", outdir, (int)(ext ? ext - file : (long)strlen(file)), file, stem,
                 ext ? ext : "");
    } else
        snprintf(path, sizeof path, "%s\\%s", outdir, file);
    h = CreateFileA(path, truncate ? GENERIC_WRITE : FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                    truncate ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    WriteFile(h, line, (DWORD)n, &done, NULL);
    CloseHandle(h);
}

void *diag_zalloc(uint32_t bytes)
{
    return VirtualAlloc(NULL, bytes ? bytes : 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

/* ---- trails, and the crash report ---- */
#define TRAIL 32
static struct { uint32_t target, from, esp; } out_trail[TRAIL], in_trail[TRAIL];
static unsigned out_n, in_n;
static const uint8_t *stub_area;
static int stub_size;

void diag_enter(int i, uint32_t ret, uint32_t esp)
{
    in_trail[in_n % TRAIL].target = SR2SUB_ROOTS[i].addr;
    in_trail[in_n % TRAIL].from = ret;
    in_trail[in_n++ % TRAIL].esp = esp;
}

void diag_out(uint32_t target)
{
    out_trail[out_n % TRAIL].target = target;
    out_trail[out_n % TRAIL].from = g_cur_func;
    out_trail[out_n++ % TRAIL].esp = g_esp;
}

static LONG CALLBACK crash_veh(EXCEPTION_POINTERS *e)
{
    static int written;
    const char *F = "sub_crash.txt";
    CONTEXT *c = e->ContextRecord;
    MEMORY_BASIC_INFORMATION mi;
    char mod[MAX_PATH] = "?", bytes[32 * 3 + 1] = "";
    HMODULE h = NULL;
    unsigned k;
    DWORD code = e->ExceptionRecord->ExceptionCode;
    /* an illegal instruction is how a -fsanitize-undefined-trap-on-error check
     * fires (ud2): the first one is the place of the undefined behaviour */
    if ((code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION) || written)
        return EXCEPTION_CONTINUE_SEARCH;
    written = 1;
    diag_append(F, 1, "%s at eip %08lx (address %08lx) esp %08lx ebp %08lx g_cur_func %08x g_esp %08x\n",
                code == EXCEPTION_ACCESS_VIOLATION ? "access violation" : "illegal instruction (a sanitizer trap?)",
                c->Eip, (unsigned long)e->ExceptionRecord->ExceptionInformation[1], c->Esp, c->Ebp, g_cur_func, g_esp);
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)(uintptr_t)c->Eip, &h))
        GetModuleFileNameA(h, mod, sizeof mod);
    VirtualQuery((void *)(uintptr_t)c->Eip, &mi, sizeof mi);
    diag_append(F, 0, "eip in %s, allocation base %p; stubs at %p (%d entries of %d bytes)\n",
                mod, mi.AllocationBase, (const void *)stub_area, SR2SUB_NROOTS, stub_size);
    if (mi.State == MEM_COMMIT) {
        for (k = 0; k < 32; k++)
            snprintf(bytes + 3 * k, 4, " %02x", *(uint8_t *)(uintptr_t)(c->Eip - 16 + k));
        diag_append(F, 0, "bytes at eip-16:%s\n", bytes);
    }
    diag_append(F, 0, "stack from esp-0x20:\n");
    for (k = 0; k < 24; k++) {
        uint32_t a = (uint32_t)c->Esp - 0x20 + 4 * k;
        if (VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi) && mi.State == MEM_COMMIT)
            diag_append(F, 0, "  %08x: %08x\n", a, *(uint32_t *)(uintptr_t)a);
    }
    diag_append(F, 0, "last calls out to real code (target, from lifted function, g_esp), oldest first:\n");
    for (k = out_n > TRAIL ? out_n - TRAIL : 0; k < out_n; k++)
        diag_append(F, 0, "  %08x from %08x esp %08x\n", out_trail[k % TRAIL].target, out_trail[k % TRAIL].from,
                    out_trail[k % TRAIL].esp);
    diag_append(F, 0, "last entries from real code (entry, return address, esp), oldest first:\n");
    for (k = in_n > TRAIL ? in_n - TRAIL : 0; k < in_n; k++)
        diag_append(F, 0, "  %08x ret %08x esp %08x\n", in_trail[k % TRAIL].target, in_trail[k % TRAIL].from,
                    in_trail[k % TRAIL].esp);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ---- the x87 hand-over, made visible ---- */
static long fputrace;                   /* entries left to trace */

void diag_fpu(const char *what, uint32_t at)
{
    char vals[8 * 20 + 1] = "";
    int i, n = 0;
    if (fputrace <= 0)
        return;
    if (!strcmp(what, "exit"))
        fputrace--;
    for (i = 0; i < g_fp_top && i < 8; i++)
        n += snprintf(vals + n, sizeof vals - (size_t)n, " %.9g", g_st[i]);
    diag_append("sub_fpu.txt", 0, "%-6s %08x depth %d:%s\n", what, at, g_fp_top, vals);
}

/* ---- calls through a pointer with no lifted body ---- */
#define MAX_HITS 4096
static uint32_t *hit_set;
static unsigned hit_n;

static void fallback_hit(uint32_t va)
{
    unsigned i;
    for (i = 0; i < hit_n; i++)
        if (hit_set[i] == va)
            return;
    if (!hit_set || hit_n == MAX_HITS)
        return;
    hit_set[hit_n++] = va;
    diag_append("fallbacks.txt", 0, "0x%08x %s from 0x%08x\n", va, g_call_site ? "call" : "jump", g_cur_func);
}

/* the module's import table, read where the module is (at init for the exe,
 * at diag_set_base for a DLL) */
#define MAX_IMPORTS 512
static struct { uint32_t fn; char name[64]; int seen; } imports[MAX_IMPORTS];
static int nimports;

static void read_imports(void)
{
    uint8_t *base = (uint8_t *)(uintptr_t)*SR2SUB_BASE;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *d;
    if (!dir->VirtualAddress)
        return;
    for (d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress); d->Name && nimports < MAX_IMPORTS; d++) {
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData && nimports < MAX_IMPORTS; names++, iat++) {
            imports[nimports].fn = (uint32_t)iat->u1.Function;
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG32)
                snprintf(imports[nimports].name, sizeof imports[nimports].name, "%s!#%lu",
                         (char *)(base + d->Name), (unsigned long)(names->u1.Ordinal & 0xffff));
            else
                snprintf(imports[nimports].name, sizeof imports[nimports].name, "%s!%s",
                         (char *)(base + d->Name), ((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name);
            nimports++;
        }
    }
}

void diag_unlifted(uint32_t va)
{
    int i;
    if (va - *SR2SUB_BASE < SR2SUB_SIZE) {               /* the module's own code, recorded preferred */
        fallback_hit(va - *SR2SUB_BASE + SR2SUB_PREFERRED);
        return;
    }
    for (i = 0; i < nimports; i++)
        if (imports[i].fn == va) {
            if (!imports[i].seen++)
                diag_append("imports.txt", 0, "%s from 0x%08x\n", imports[i].name, g_cur_func);
            return;
        }
}

/* ---- the first run of each lifted body (the switches call it) ---- */
void sr2sub_first_hit(int i)
{
    sr2sub_hit[i] = 1;
    diag_append("lifted_hits.txt", 0, "0x%08x\n", SR2SUB_ROOTS[i].addr);
}

void diag_set_base(uint32_t base)
{
    (void)base;
    nimports = 0;
    read_imports();
}

void diag_init(const uint8_t *stubs, int stub_bytes)
{
    char buf[32];
    stub_area = stubs;
    stub_size = stub_bytes;
    if (!GetEnvironmentVariableA("SR2H_OUT", outdir, sizeof outdir))
        outdir[0] = 0;
    if (GetEnvironmentVariableA("SR2SUB_FPUTRACE", buf, sizeof buf))
        fputrace = atol(buf);
    hit_set = diag_zalloc(MAX_HITS * sizeof *hit_set);
    if (!SR2SUB_MODULE[0])
        read_imports();                 /* the exe is where it prefers; a DLL waits for its base */
    AddVectoredExceptionHandler(0, crash_veh);
}
