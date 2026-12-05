/* sr2hook — proxy dinput.dll for the ORIGINAL game under Wine (study and
 * test only, never part of the recompiled build).
 *
 * Placed in games/Raw_Comparison/MUSASHI\ (COM loads MGInput with its own
 * folder as search path) and enabled with WINEDLLOVERRIDES="dinput=n,b".
 * Without SR2H_OUT in the environment it is a plain pass-through.
 *
 * What it does, all at run time and in memory only (no file of the game is
 * modified):
 *   - counts simulation steps: an int3 on the step function (0x470fd0) and a
 *     vectored handler; the displaced byte is read from memory, put back for
 *     one single-stepped instruction, then re-armed;
 *   - drives src/trace/sr2trace.c at every step: scenario commands keyed on
 *     the step number, state trace, memory dumps;
 *   - injects keys: OR-ed into the keyboard buffer of
 *     IDirectInputDevice::GetDeviceState (what MGInput reads), and posted as
 *     WM_KEYDOWN/WM_KEYUP (what the exe's own text and lobby screens read);
 *   - screenshots: writes <out>/shot.req and waits until the runner deletes
 *     it, so the picture is taken with the game stopped on a known step;
 *   - the exe's clock (QueryPerformanceCounter, timeGetTime through its IAT):
 *       clock lockstep (default): a virtual clock that advances by exactly one
 *         frame budget per drawn frame (0x4280a0) and one tick per read, so the
 *         frame gate never catches up: one step per drawn frame, as on an ideal
 *         60 Hz machine, as fast as the host draws and independent of its load.
 *         Needed because the original's state depends on pacing: the particle
 *         update (0x424e90) draws from the shared RNG per drawn frame;
 *         GetTickCount has a virtual clock of its own: a fixed start, one
 *         millisecond per read, so what follows it (the co-driver's blinking
 *         sign, question #22) is the same every run without moving the
 *         gate's clock (GTC_LOCKSTEP_BASE, also in the native harness);
 *       clock real + speed N: wall clock, N times faster (catch-up steps);
 *   - logs screen DLL loads (LoadLibraryA/FreeLibrary of the exe);
 *   - "cover <addr>": a one-shot int3 per address of the exe; the first
 *     execution logs "cover <addr>" and puts the byte back for good (which
 *     candidate functions run, without slowing the game after);
 *   - "<step> alloc|palloc|valloc <bytes>": allocates and leaks a block at
 *     that step, with the exe's own malloc, from the process heap, or as
 *     fresh pages, so later allocations of that allocator move (noise map:
 *     which fields are pointers);
 *   - floating-point study (scenario "fpu", "fpcw", "fpsite", "fpsse"): the
 *     x87 control word and MXCSR of the main thread at every step (other
 *     threads sampled every 1000 steps), a forced control word, and int3
 *     sites on single FP instructions of the exe or a DLL (armed when the
 *     module is loaded, disarmed before it is freed) whose inputs and
 *     outputs go to <out>/fp_<name>.bin and whose result can be replaced
 *     (rounded to double or float, perturbed by ulps or a relative error,
 *     or an SSE estimate replaced by the exact value). The hook's own FP
 *     work runs between fxsave/fxrstor, so the game's FPU state is only
 *     changed where a mode asks for it. That part is in sr2hook_fp.c;
 *     sr2hook.h holds what the two files share.
 *
 * Environment: SR2H_OUT (Windows path of the output folder), SR2H_SCENARIO
 * (Windows path), SR2H_WMKEYS=0 to stop posting window messages,
 * SR2H_RECORD (Windows path) to record a player's keys (run.py --record):
 * at each step the real keyboard is sampled once and the game sees that
 * sample for the whole step, so the changes written as "<step> down|up
 * 0x<scancode>" make a scenario that replays the run exactly; the steps are
 * paced at 60 per second of real time (the game still sees the virtual
 * clock).
 */
#include "sr2hook.h"
#include <tlhelp32.h>
#include <winternl.h>

#include <string.h>

/* eu-p3 exe (MD5 51b3da97c3c73611d3516b65bb684cb5); see analysis/exe/. */
#define EXE_TIMESTAMP 0x380e75fbu
#define STEP_ADDR 0x470fd0u     /* scene-tree update = one simulation step */
/* Only the calls made by the frame gate 0x4287f0 are steps (1 + up to 4
 * catch-up per drawn frame). The race manager also calls 0x470fd0 on its own
 * subtrees (0x417da2, 0x417dd5): nested calls, counted apart as "substep". */
#define GATE_LO 0x4287f0u
#define GATE_HI 0x428912u
#define HWND_ADDR 0x5088acu     /* the game window */
#define FRAME_ADDR 0x4280a0u    /* one drawn frame: input, gate (steps, Present, spin), draw */
#define BUDGET_MUL 0x4b2354u    /* the gate's budget multiplier n (1 or 2) */
#define GAME_MALLOC 0x489245u   /* the exe's statically linked CRT malloc (cdecl, size) */

sr2t T;
static int active, wmkeys = 1;
static HMODULE real_dinput, self_module;
site sites[2 + SR2T_MAX_COUNTERS + 4 + SR2T_MAX_FPSITES];
/* the gate's four calls of the step (0x428805, 0x428820, 0x428888, 0x4288ca: 5-byte
 * calls, verify_facts); their return addresses end a step (FP phase tagging) */
static const uint32_t STEP_RETURNS[4] = {0x42880a, 0x428825, 0x42888d, 0x4288cf};
volatile int in_step;
DWORD main_tid;
int nsites, nfixed;

pending pend[64];
static volatile LONG pend_lock;
static uint32_t n_substeps, n_frames;
static LONGLONG vclock, qpf;            /* lockstep: virtual QPC value, its frequency */
static void on_frame(void);
static uint8_t prev_keys[256];
/* recording (SR2H_RECORD): the last real keyboard read, the sample the game
 * sees during this step */
static HANDLE rec_file;                 /* CreateFile/WriteFile: no C heap (a FILE's buffer moved the cars) */
static uint8_t rec_real[256], rec_cur[256];
static LARGE_INTEGER rec_next, rec_freq;
char outdir[MAX_PATH];
static unsigned speed = 1;
static unsigned long n_getstate, n_getdata;
uint8_t cover_byte[SR2T_MAX_COVER];      /* what each cover site displaces (sr2hook_capture.c reads it) */
static volatile LONG cover_lock;

/* a cover site at addr: put its byte back, log the first hit; 0 if none */
static int cover_hit(uint32_t addr, CONTEXT *ctx)
{
    int lo = 0, hi = T.ncovers - 1, found = 0;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (T.covers[mid] == addr) {
            int mine = 0;
            while (InterlockedCompareExchange(&cover_lock, 1, 0))
                ;
            if (*(volatile uint8_t *)(uintptr_t)addr == 0xcc) {     /* another thread may have restored it */
                poke((volatile uint8_t *)(uintptr_t)addr, cover_byte[mid]);
                mine = 1;
            }
            InterlockedExchange(&cover_lock, 0);
            if (mine && T.cover_capture) {      /* "capture @<file>": its first entry, for level 2;
                                                   after the lock (capture_dll_hit) */
                char name[16];
                snprintf(name, sizeof name, "f%08x", addr);
                capture_at(name, 0, ctx);
            } else if (mine)
                sr2t_event(&T, "cover 0x%08x", addr);
            found = 1;
            break;
        }
        if (T.covers[mid] < addr)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return found;
}

/* ------------------------------------------------------------ memory */
int read_mem(uint32_t addr, void *dst, uint32_t len, void *user)
{
    uintptr_t p = addr, end = (uintptr_t)addr + len;
    (void)user;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery((void *)p, &mi, sizeof mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            return -1;
        p = (uintptr_t)mi.BaseAddress + mi.RegionSize;
    }
    memcpy(dst, (void *)(uintptr_t)addr, len);
    return 0;
}

void poke(volatile uint8_t *at, uint8_t v)
{
    DWORD old;
    VirtualProtect((void *)at, 1, PAGE_EXECUTE_READWRITE, &old);
    *at = v;
    VirtualProtect((void *)at, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, 1);
}

/* ------------------------------------------------------------ substitute */
/* "substitute <addr>" / "substitute @<file>" (v6, v7; recomp-tests.md level
 * 3): functions run lifted by pcrecomp. A substitution DLL per module, built
 * by run.py next to this DLL in MUSASHI\\: sr2sub.dll for the exe (loaded at
 * install), sr2sub_<name>.dll for a DLL of the game (loaded when the game
 * loads that module, told its base, D12). Each gives an entry per function;
 * a jmp rel32 over the first 5 bytes of the original sends every call there.
 * At quit, the totals of each. */
typedef struct {
    HMODULE h;
    char name[64];                      /* the module it substitutes, "" = the exe */
    int (*count)(void);
    uint32_t (*addr)(int);
    void *(*entry)(int);
    unsigned long (*calls)(int);
    int (*fault)(void);
    unsigned long (*other_thread)(void);
    int (*wanted)(int);
    void (*enable)(int);
    unsigned long (*total)(int *);
    unsigned long (*real)(void);
    uint32_t (*logical_ret)(uint32_t);
    void (*set_base)(uint32_t);
    void (*set_slots)(DWORD, DWORD, DWORD, int);
    uint32_t installed_base;            /* where its entries are patched now, 0 = nowhere */
} subdll;
#define MAX_SUBDLL 40
static subdll subs[MAX_SUBDLL];
static int nsubs;

static int near_site(uint32_t a);

/* the jmp rel32 at a; 0 when the hook's own instruments need the original
 * there: a breakpoint site in the first 5 bytes, or the frame gate, whose
 * return addresses are how a step is recognised (rules.md #21) */
static int subst_patch(uint32_t a, void *entry)
{
    uint8_t jmp[5];
    int32_t rel = (int32_t)((uint32_t)(uintptr_t)entry - (a + 5));
    DWORD old;
    if (near_site(a) || a == GATE_LO)
        return 0;
    jmp[0] = 0xe9;
    memcpy(jmp + 1, &rel, 4);
    VirtualProtect((void *)(uintptr_t)a, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)(uintptr_t)a, jmp, 5);
    VirtualProtect((void *)(uintptr_t)a, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)(uintptr_t)a, 5);
    return 1;
}

/* loads MUSASHI\<file> (the folder of this DLL) as the substitution DLL of
 * module `name` ("" = the exe); NULL if there is none or it is incomplete */
static DWORD sub_tls[3] = {TLS_OUT_OF_INDEXES, TLS_OUT_OF_INDEXES, TLS_OUT_OF_INDEXES};

static subdll *sub_load(const char *file, const char *name)
{
    char path[MAX_PATH], *slash;
    subdll *s;
    int i;
    for (i = 0; i < nsubs; i++)
        if (!lstrcmpiA(subs[i].name, name))
            return &subs[i];
    if (nsubs == MAX_SUBDLL)
        return NULL;
    GetModuleFileNameA(self_module, path, sizeof path);
    slash = strrchr(path, '\\');
    lstrcpyA(slash ? slash + 1 : path, file);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
        return NULL;
    s = &subs[nsubs];
    memset(s, 0, sizeof *s);
    if (!(s->h = LoadLibraryA(path))) {
        sr2t_event(&T, "ERROR substitute: %s not loaded (%lu)", path, GetLastError());
        return NULL;
    }
    lstrcpynA(s->name, name, sizeof s->name);
#define SUB_FN(field, sym) (*(void **)&s->field = (void *)GetProcAddress(s->h, sym))
    SUB_FN(count, "sr2sub_count");
    SUB_FN(addr, "sr2sub_addr");
    SUB_FN(entry, "sr2sub_entry");
    SUB_FN(calls, "sr2sub_calls");
    SUB_FN(fault, "sr2sub_fault");
    SUB_FN(other_thread, "sr2sub_other_thread");
    SUB_FN(wanted, "sr2sub_wanted");
    SUB_FN(enable, "sr2sub_enable");
    SUB_FN(total, "sr2sub_total_calls");
    SUB_FN(real, "sr2sub_real_calls");
    SUB_FN(logical_ret, "sr2sub_logical_ret");
    SUB_FN(set_base, "sr2sub_set_base");
    SUB_FN(set_slots, "sr2sub_set_slots");
#undef SUB_FN
    if (!s->count || !s->addr || !s->entry || !s->calls || !s->fault || !s->other_thread || !s->wanted ||
        !s->enable || !s->total || !s->real || !s->logical_ret || !s->set_base || !s->set_slots) {
        sr2t_event(&T, "ERROR substitute: %s lacks its exports", path);
        return NULL;
    }
    /* the TLS slots of the bridges, shared by every substitution DLL (one
     * set each would run past the TEB's 64 slots), and its number in them */
    if (sub_tls[0] == TLS_OUT_OF_INDEXES)
        for (i = 0; i < 3; i++)
            sub_tls[i] = TlsAlloc();
    if (sub_tls[0] >= 64 || sub_tls[1] >= 64 || sub_tls[2] >= 64) {
        sr2t_event(&T, "ERROR substitute: TLS slots %lu %lu %lu past the TEB's 64", sub_tls[0], sub_tls[1], sub_tls[2]);
        return NULL;
    }
    s->set_slots(sub_tls[0], sub_tls[1], sub_tls[2], nsubs);
    nsubs++;
    return s;
}

/* every wanted entry of s at the addresses the module now has */
static void sub_install_wanted(subdll *s, int *done, int *blocked)
{
    int k, n = s->count();
    *done = *blocked = 0;
    for (k = 0; k < n; k++)
        if (s->wanted(k)) {
            if (subst_patch(s->addr(k), s->entry(k))) {
                s->enable(k);
                ++*done;
            } else
                ++*blocked;
        }
}

/* the exe's substitution DLL, at install */
static void subst_install(void)
{
    subdll *s;
    int i, k, n, done, blocked;
    if (!T.nsubsts && !T.subst_list)
        return;
    if (!(s = sub_load("sr2sub.dll", ""))) {
        if (T.nsubsts)
            sr2t_event(&T, "ERROR substitute: no sr2sub.dll");
        return;                         /* a list may substitute DLLs only */
    }
    n = s->count();
    if (T.subst_list) {
        /* every entry SR2SUB_LIST asks for; one under a breakpoint site stays real */
        sub_install_wanted(s, &done, &blocked);
        sr2t_event(&T, "substitute list: %d installed, %d left real (the hook's instruments: breakpoint sites, the frame gate), "
                   "%d in sr2sub.dll%s", done, blocked, n, s->fault() ? " (deliberate fault)" : "");
    }
    for (i = 0; i < T.nsubsts; i++) {
        uint32_t a = T.substs[i];
        for (k = 0; k < n && s->addr(k) != a; k++)
            ;
        if (k == n) {
            sr2t_event(&T, "ERROR substitute 0x%08x: not in sr2sub.dll", a);
            continue;
        }
        if (!subst_patch(a, s->entry(k))) {
            sr2t_event(&T, "ERROR substitute 0x%08x: the hook's instruments need the original (a breakpoint site, the frame gate)", a);
            continue;
        }
        s->enable(k);
        sr2t_event(&T, "substitute 0x%08x -> %p%s", a, s->entry(k), s->fault() ? " (deliberate fault)" : "");
    }
}

/* the game loaded module `name` at h: its substitution DLL, if run.py built
 * one (sr2sub_<stem>.dll), gets the base and its wanted entries are patched
 * (again at every load: the base may change, the code is fresh) */
static void subst_module_loaded(const char *name, HMODULE h)
{
    char file[96], stem[64], *dot;
    const char *base = strrchr(name, '\\');
    subdll *s;
    int done, blocked;
    if (!T.subst_list || !h || h == GetModuleHandleA(NULL) || h == self_module)
        return;
    base = base ? base + 1 : name;
    lstrcpynA(stem, base, sizeof stem);
    if ((dot = strrchr(stem, '.')))
        *dot = 0;
    snprintf(file, sizeof file, "sr2sub_%s.dll", stem);
    if (!(s = sub_load(file, base)) || s->installed_base == (uint32_t)(uintptr_t)h)
        return;                         /* none, or already patched at this load */
    s->installed_base = (uint32_t)(uintptr_t)h;
    s->set_base((uint32_t)(uintptr_t)h);
    sub_install_wanted(s, &done, &blocked);
    sr2t_event(&T, "substitute module %s at %p: %d installed, %d left real, %d in %s", base, (void *)h, done, blocked,
               s->count(), file);
}

/* the module is gone: its patches went with it */
static void subst_module_unloaded(HMODULE h)
{
    int i;
    for (i = 0; i < nsubs; i++)
        if (subs[i].installed_base == (uint32_t)(uintptr_t)h)
            subs[i].installed_base = 0;
}

/* every load and unload, whoever asks for it (the MUSASHI DLLs come through
 * COM, not the exe's LoadLibraryA): ntdll's DLL notifications, sent once a
 * module is mapped and relocated, before its DllMain */
typedef struct {
    ULONG flags;
    const UNICODE_STRING *full_name, *base_name;
    void *base;
    ULONG size;
} dll_notification;

static VOID CALLBACK on_dll_notification(ULONG reason, const dll_notification *d, void *ctx)
{
    char name[MAX_PATH];
    int n;
    (void)ctx;
    if (reason == 2) {
        subst_module_unloaded((HMODULE)d->base);
        capture_module_unloaded((HMODULE)d->base, d->size);
        return;
    }
    n = WideCharToMultiByte(CP_ACP, 0, d->base_name->Buffer, d->base_name->Length / 2, name, sizeof name - 1, NULL, NULL);
    name[n > 0 ? n : 0] = 0;
    subst_module_loaded(name, (HMODULE)d->base);
    capture_module_loaded(name, (HMODULE)d->base);
}

static int dll_notifications;           /* 1 when registered: the exe's LoadLibraryA path is then not needed */

/* at install: the modules already there, then every later load */
static void subst_watch_modules(void)
{
    typedef LONG (NTAPI *reg_fn)(ULONG, void *, void *, void **);
    reg_fn reg = (reg_fn)(void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "LdrRegisterDllNotification");
    HANDLE snap;
    MODULEENTRY32 me;
    void *cookie;
    int i, capturing = T.cover_capture || T.ndllcaps;
    for (i = 0; i < T.ncounters; i++)
        capturing |= T.counters[i].capture != 0;
    /* substitution, and every capture (the module list of each capture
     * comes from these notifications) */
    if (!T.subst_list && !capturing)
        return;
    if ((snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0)) != INVALID_HANDLE_VALUE) {
        me.dwSize = sizeof me;
        if (Module32First(snap, &me))
            do {
                subst_module_loaded(me.szModule, me.hModule);
                capture_module_loaded(me.szModule, me.hModule);
            } while (Module32Next(snap, &me));
        CloseHandle(snap);
    }
    if (reg && reg(0, (void *)on_dll_notification, NULL, &cookie) == 0)
        dll_notifications = 1;
    else
        sr2t_event(&T, "ERROR substitute: no LdrRegisterDllNotification, only the exe's LoadLibraryA loads are seen");
}

/* a return address the hook read: the original one if a substitution DLL's */
static uint32_t subst_logical_ret(uint32_t ret)
{
    int i;
    for (i = 0; i < nsubs; i++)
        ret = subs[i].logical_ret(ret);
    return ret;
}

static void subst_report(void)
{
    int i, k, j;
    for (j = 0; j < nsubs; j++) {
        subdll *s = &subs[j];
        int on = 0, ran = 0, n = s->count();
        unsigned long total = s->total(&on);
        if (!s->name[0])
            for (i = 0; i < T.nsubsts; i++)
                for (k = 0; k < n; k++)
                    if (s->addr(k) == T.substs[i])
                        sr2t_event(&T, "substitute 0x%08x calls %lu", T.substs[i], s->calls(k));
        for (k = 0; k < n; k++)
            ran += s->calls(k) != 0;
        sr2t_event(&T, "substitute totals%s%s: %d on, %d entered from real code, %lu entries, %lu calls out to real code",
                   s->name[0] ? " " : "", s->name, on, ran, total, s->real());
        if (s->other_thread())          /* information: the bridge gives each thread its block */
            sr2t_event(&T, "substitute threads%s%s: %lu entries from threads other than the first",
                       s->name[0] ? " " : "", s->name, s->other_thread());
    }
}

/* ------------------------------------------------------------ keys */
static UINT dik_to_vk(int dik, int *ext)
{
    *ext = (dik & 0x80) != 0;
    switch (dik) {
    case 0xc8: return VK_UP;
    case 0xd0: return VK_DOWN;
    case 0xcb: return VK_LEFT;
    case 0xcd: return VK_RIGHT;
    case 0x9c: return VK_RETURN;
    case 0x9d: return VK_RCONTROL;
    }
    return MapVirtualKeyA(dik & 0x7f, 1 /* MAPVK_VSC_TO_VK */);
}

static void post_keys(void)
{
    HWND hwnd = *(HWND *)(uintptr_t)HWND_ADDR;
    int k;
    for (k = 0; k < 256; k++) {
        int ext;
        UINT vk;
        LPARAM lp;
        if (T.keys[k] == prev_keys[k])
            continue;
        prev_keys[k] = T.keys[k];
        if (!wmkeys || !hwnd || !(vk = dik_to_vk(k, &ext)))
            continue;
        lp = 1 | ((LPARAM)(k & 0x7f) << 16) | ((LPARAM)ext << 24);
        if (T.keys[k])
            PostMessageA(hwnd, WM_KEYDOWN, vk, lp);
        else
            PostMessageA(hwnd, WM_KEYUP, vk, lp | (1u << 30) | (1u << 31));
    }
}

/* ------------------------------------------------------------ per step */
static void take_shot(const char *name)
{
    char req[MAX_PATH + 16];
    FILE *f;
    int i;
    snprintf(req, sizeof req, "%s\\shot.req", outdir);
    if (!(f = fopen(req, "w")))
        return;
    fprintf(f, "%s %u\n", name, T.frame - 1);
    fclose(f);
    for (i = 0; i < 12000 && GetFileAttributesA(req) != INVALID_FILE_ATTRIBUTES; i++)     /* 60 s */
        Sleep(5);
    sr2t_event(&T, "shot %s%s", name, i == 12000 ? " TIMEOUT" : "");
}

/* recording: this step's keyboard sample, its changes written; then wait
 * for the step's 1/60 s of real time */
static void record_step(void)
{
    LARGE_INTEGER now;
    int k;
    for (k = 0; k < 256; k++) {
        uint8_t v = (rec_real[k] & 0x80) | T.keys[k];
        v = v ? 0x80 : 0;
        if (v != rec_cur[k]) {
            char line[40];
            DWORD n = (DWORD)snprintf(line, sizeof line, "%u %s 0x%02x\n", T.frame - 1, v ? "down" : "up", k), w;
            WriteFile(rec_file, line, n, &w, NULL);
        }
        rec_cur[k] = v;
    }
    if (!rec_freq.QuadPart)
        return;
    QueryPerformanceCounter(&now);
    if (!rec_next.QuadPart || now.QuadPart > rec_next.QuadPart + rec_freq.QuadPart)
        rec_next = now;                         /* first step, or after a pause: no catching up */
    rec_next.QuadPart += rec_freq.QuadPart / 60;
    while (now.QuadPart < rec_next.QuadPart) {
        Sleep(1);
        QueryPerformanceCounter(&now);
    }
}

static void on_step(void)
{
    char shot[SR2T_NAME];
    int act = sr2t_step(&T, shot, sizeof shot);
    if (act & SR2T_ACT_KEYS)
        post_keys();
    if (rec_file)
        record_step();
    if (act & SR2T_ACT_SHOT)
        take_shot(shot);
    if (act & SR2T_ACT_ALLOC) {
        int i;
        static const char *const KIND[] = {"alloc", "palloc", "valloc"};
        for (i = 0; i < T.nalloc; i++) {
            void *p = T.alloc_kind[i] == SR2T_ALLOC_GAME ? ((void *(__cdecl *)(size_t))(uintptr_t)GAME_MALLOC)(T.alloc[i])
                    : T.alloc_kind[i] == SR2T_ALLOC_PROCESS ? HeapAlloc(GetProcessHeap(), 0, T.alloc[i])
                    : VirtualAlloc(NULL, T.alloc[i], MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            sr2t_event(&T, "%s %u at %p (step %u)", KIND[T.alloc_kind[i]], T.alloc[i], p, T.frame - 1);
        }
    }
    if (act & SR2T_ACT_QUIT) {
        sr2t_event(&T, "getdevicestate %lu getdevicedata %lu substeps %u frames %u", n_getstate, n_getdata, n_substeps, n_frames);
        fp_report();
        subst_report();
        sr2t_close(&T);
        TerminateProcess(GetCurrentProcess(), 0);
    }
}

static pending *pend_get(DWORD tid, int create)
{
    pending *p = NULL;
    int i;
    while (InterlockedCompareExchange(&pend_lock, 1, 0))
        ;
    for (i = 0; i < (int)(sizeof pend / sizeof *pend) && !p; i++)
        if (pend[i].tid == tid)
            p = &pend[i];
    for (i = 0; create && !p && i < (int)(sizeof pend / sizeof *pend); i++)
        if (!pend[i].tid) {
            p = &pend[i];
            p->tid = tid;
        }
    InterlockedExchange(&pend_lock, 0);
    return p;
}

static LONG CALLBACK veh(EXCEPTION_POINTERS *e)
{
    DWORD code = e->ExceptionRecord->ExceptionCode, tid = GetCurrentThreadId();
    CONTEXT *ctx = e->ContextRecord;
    int i;
    if (code == EXCEPTION_BREAKPOINT) {
        site *first = NULL;
        pending *pd;
        uint32_t ret = *(uint32_t *)(uintptr_t)ctx->Esp;
        /* real code called by lifted code returns into sr2sub.dll: report the
         * original call's return address, as the game's own code would show */
        ret = subst_logical_ret(ret);
        /* several sites may share an address (a counter on the frame start):
         * all of them act, the first holds the displaced byte */
        for (i = 0; i < nsites; i++) {
            if (e->ExceptionRecord->ExceptionAddress != (void *)sites[i].at || sites[i].armed != 1)
                continue;
            if (!first)
                first = &sites[i];
            if (i == 0) {
                if (ret >= GATE_LO && ret < GATE_HI) {
                    main_tid = tid;
                    in_step = 1;
                    fp_on_step(ctx);
                    on_step();
                    fp_arm_sites();
                    if (T.force_cw)
                        fp_force_cw(ctx);
                } else
                    n_substeps++;
            } else if (i == 1) {
                on_frame();
            } else if (sites[i].stepend) {
                in_step = 0;
            } else if (sites[i].counter) {
                sr2t_counter *c = sites[i].counter;
                c->n++;
                if (c->n <= c->capture)
                    capture_at(c->name, c->n - 1, ctx);
                if (T.frame >= c->log_from && T.frame <= c->log_to)
                    sr2t_event(&T, "call %s from 0x%08x", c->name, ret);
            }
        }
        if (!first) {
            if (cover_hit((uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress, ctx) ||
                capture_dll_hit((uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress, ctx)) {
                ctx->Eip = (DWORD)(uintptr_t)e->ExceptionRecord->ExceptionAddress;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            return EXCEPTION_CONTINUE_SEARCH;
        }
        if (!(pd = pend_get(tid, 1))) {
            /* no slot left to re-arm it: put the byte back for good rather than
             * let the int3 reach the game (which would crash it) */
            first->armed = 0;
            poke(first->at, first->byte);
            sr2t_event(&T, "ERROR site 0x%08x disarmed: no pending slot", (uint32_t)(uintptr_t)first->at);
            ctx->Eip = (DWORD)(uintptr_t)first->at;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        pd->s = first;
        if (first->fp)
            fp_before(ctx, first, pd);
        poke(first->at, first->byte);
        ctx->Eip = (DWORD)(uintptr_t)first->at;
        ctx->EFlags |= 0x100;      /* trap after the displaced instruction */
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code == EXCEPTION_SINGLE_STEP) {
        pending *pd = pend_get(tid, 0);
        site *s;
        if (!pd || !pd->s)
            return EXCEPTION_CONTINUE_SEARCH;
        s = pd->s;
        if (s->fp)
            fp_after(ctx, pd, (int)(pd - pend));
        if (s->armed == 1)
            poke(s->at, 0xcc);
        pd->s = NULL;
        InterlockedExchange((volatile LONG *)&pd->tid, 0);     /* free the slot for any thread */
        ctx->EFlags &= ~0x100u;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void add_site(uint32_t addr, sr2t_counter *counter)
{
    site *s = &sites[nsites++];
    int i;
    s->at = (volatile uint8_t *)(uintptr_t)addr;
    s->byte = *s->at;
    for (i = 0; i < nsites - 1; i++)    /* shared address: the original byte is the first site's */
        if (sites[i].at == s->at)
            s->byte = sites[i].byte;
    s->counter = counter;
    s->armed = 1;
}

/* ------------------------------------------------------------ IAT of the exe */
/* an int3 site (fixed, fp or cover) inside [a, a + 5): a jmp there would break it */
static int near_site(uint32_t a)
{
    int i;
    for (i = 0; i < nsites; i++)
        if (sites[i].at && (uint32_t)(uintptr_t)sites[i].at - a < 5)
            return 1;
    for (i = 0; i < T.ncovers; i++)
        if (T.covers[i] - a < 5)
            return 1;
    return 0;
}

static void **iat_slot(HMODULE mod, const char *dll, const char *func)
{
    uint8_t *base = (uint8_t *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
    for (; dir->VirtualAddress && d->Name; d++) {
        IMAGE_THUNK_DATA *names, *slots;
        if (lstrcmpiA((char *)base + d->Name, dll))
            continue;
        names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        slots = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++)
            if (!(names->u1.Ordinal & IMAGE_ORDINAL_FLAG) &&
                !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, func))
                return (void **)&slots->u1.Function;
    }
    return NULL;
}

static void *iat_hook(const char *dll, const char *func, void *fn)
{
    void **slot = iat_slot(GetModuleHandleA(NULL), dll, func), *old;
    DWORD prot;
    if (!slot)
        return NULL;
    old = *slot;
    VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &prot);
    *slot = fn;
    VirtualProtect(slot, sizeof *slot, prot, &prot);
    return old;
}

static BOOL (WINAPI *real_qpc)(LARGE_INTEGER *);
static DWORD (WINAPI *real_tgt)(void);
static DWORD (WINAPI *real_gtc)(void);
#define GTC_LOCKSTEP_BASE 1000000u      /* GetTickCount's start in lockstep (ms): harness.c too */
static DWORD gtc_reads;
static HMODULE (WINAPI *real_loadlib)(LPCSTR);
static BOOL (WINAPI *real_freelib)(HMODULE);
static LONGLONG qpc_base;
static DWORD tgt_base;

static BOOL WINAPI my_qpc(LARGE_INTEGER *c)
{
    BOOL r;
    if (T.lockstep) {
        c->QuadPart = ++vclock;
        return TRUE;
    }
    r = real_qpc(c);
    if (r)
        c->QuadPart = qpc_base + (c->QuadPart - qpc_base) * speed;
    return r;
}

static DWORD WINAPI my_gtc(void)
{
    if (T.lockstep)
        return GTC_LOCKSTEP_BASE + ++gtc_reads;
    return real_gtc();
}

/* The target's loadhold patch holds a stage's loading screen until
 * GetTickCount has moved 3 s, sleeping 10 ms between looks; it finds Sleep
 * through the exe's GetProcAddress. In lockstep GetTickCount moves a
 * millisecond per read, so a hold was ~3 000 real sleeps (~30 s). On the
 * game's thread that Sleep yields instead: the same reads, the same values,
 * no wait (harness.c does the same natively). */
static FARPROC (WINAPI *real_getproc)(HMODULE, LPCSTR);

static void WINAPI my_sleep(DWORD ms)
{
    Sleep(main_tid && GetCurrentThreadId() == main_tid ? 0 : ms);
}

static FARPROC WINAPI my_getproc(HMODULE m, LPCSTR name)
{
    if (T.lockstep && HIWORD((DWORD)(uintptr_t)name) && !strcmp(name, "Sleep"))
        return (FARPROC)my_sleep;
    return real_getproc(m, name);
}

static DWORD WINAPI my_tgt(void)
{
    if (T.lockstep)
        return (DWORD)(++vclock * 1000 / qpf);
    return tgt_base + (real_tgt() - tgt_base) * speed;
}

/* Each drawn frame starts one budget after the last clock read of the one
 * before: the gate then sees just under a budget gone and its spin ends
 * after a read or two (harness.c does the same natively). Frames used to
 * start at k * budget from the run's start: the gate ends a frame strictly
 * past a budget after its last read, so each frame drifted two ticks later
 * and the spin grew by two reads a frame, quadratic in the run's length
 * (2026-11-01: attract ~500 million hooked reads). */
static void on_frame(void)
{
    uint32_t mul = *(uint32_t *)(uintptr_t)BUDGET_MUL;
    n_frames++;
    vclock += (qpf / 60) * (mul ? mul : 1) - 1;
}

static HMODULE WINAPI my_loadlib(LPCSTR name)
{
    HMODULE h = real_loadlib(name);
    sr2t_event(&T, "load %s %p", name ? name : "(null)", (void *)h);
    if (name && !dll_notifications)
        subst_module_loaded(name, h);   /* the module's substitution DLL, if any (no notifications) */
    return h;
}

static BOOL WINAPI my_freelib(HMODULE h)
{
    char name[MAX_PATH] = "?";
    GetModuleFileNameA(h, name, sizeof name);
    sr2t_event(&T, "free %s", strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name);
    fp_disarm_module(h);
    return real_freelib(h);
}

/* ------------------------------------------------------------ DirectInput wrapping */
/* Wine's vtables are shared by every object of a class: a slot is patched
 * once and the original kept per (vtable, slot). */
typedef struct { void **vtbl; int slot; void *orig; } patch_rec;
static patch_rec patches[64];
static int npatches;

static void *orig_of(void *obj, int slot)
{
    void **vtbl = *(void ***)obj;
    int i;
    for (i = 0; i < npatches; i++)
        if (patches[i].vtbl == vtbl && patches[i].slot == slot)
            return patches[i].orig;
    return vtbl[slot];
}

static void patch_slot(void *obj, int slot, void *fn)
{
    void **vtbl = *(void ***)obj;
    DWORD prot;
    if (vtbl[slot] == fn || npatches >= (int)(sizeof patches / sizeof *patches))
        return;
    patches[npatches].vtbl = vtbl;
    patches[npatches].slot = slot;
    patches[npatches].orig = vtbl[slot];
    npatches++;
    VirtualProtect(&vtbl[slot], sizeof(void *), PAGE_READWRITE, &prot);
    vtbl[slot] = fn;
    VirtualProtect(&vtbl[slot], sizeof(void *), prot, &prot);
}

typedef HRESULT (WINAPI *qi_fn)(void *, REFIID, void **);
typedef HRESULT (WINAPI *create_dev_fn)(void *, REFGUID, void **, void *);
typedef HRESULT (WINAPI *get_state_fn)(void *, DWORD, void *);
typedef HRESULT (WINAPI *get_data_fn)(void *, DWORD, void *, DWORD *, DWORD);

static void wrap_device(void *dev);
static void wrap_dinput(void *di);

static int is_device_iid(REFIID r)
{
    return r->Data1 == 0x5944e680 || r->Data1 == 0x5944e682 || r->Data1 == 0x57d7c6bc;
}

static int is_dinput_iid(REFIID r)
{
    return r->Data1 == 0x89521360 || r->Data1 == 0x5944e662 || r->Data1 == 0x9a4cb684;
}

static HRESULT WINAPI dev_getstate(void *self, DWORD cb, void *data)
{
    HRESULT r = ((get_state_fn)orig_of(self, 9))(self, cb, data);
    n_getstate++;
    if (SUCCEEDED(r) && cb == 256 && active) {
        uint8_t *k = (uint8_t *)data;
        int i;
        if (rec_file) {                         /* the game sees the step's sample */
            memcpy(rec_real, k, 256);
            memcpy(k, rec_cur, 256);
        } else
            for (i = 0; i < 256; i++)
                k[i] |= T.keys[i];
    }
    return r;
}

static HRESULT WINAPI dev_getdata(void *self, DWORD cb, void *data, DWORD *n, DWORD flags)
{
    n_getdata++;
    return ((get_data_fn)orig_of(self, 10))(self, cb, data, n, flags);
}

static HRESULT WINAPI dev_qi(void *self, REFIID riid, void **out)
{
    HRESULT r = ((qi_fn)orig_of(self, 0))(self, riid, out);
    if (SUCCEEDED(r) && out && *out && is_device_iid(riid))
        wrap_device(*out);
    return r;
}

static HRESULT WINAPI di_qi(void *self, REFIID riid, void **out)
{
    HRESULT r = ((qi_fn)orig_of(self, 0))(self, riid, out);
    if (SUCCEEDED(r) && out && *out && is_dinput_iid(riid))
        wrap_dinput(*out);
    return r;
}

static HRESULT WINAPI di_create_device(void *self, REFGUID guid, void **out, void *outer)
{
    HRESULT r = ((create_dev_fn)orig_of(self, 3))(self, guid, out, outer);
    sr2t_event(&T, "dinput CreateDevice {%08lx} -> %08lx", guid ? guid->Data1 : 0, (unsigned long)r);
    if (SUCCEEDED(r) && out && *out)
        wrap_device(*out);
    return r;
}

static void wrap_device(void *dev)
{
    patch_slot(dev, 0, (void *)dev_qi);
    patch_slot(dev, 9, (void *)dev_getstate);
    patch_slot(dev, 10, (void *)dev_getdata);
}

static void wrap_dinput(void *di)
{
    patch_slot(di, 0, (void *)di_qi);
    patch_slot(di, 3, (void *)di_create_device);
}

/* ------------------------------------------------------------ setup */
static void install(void)
{
    char scen[MAX_PATH] = "", err[256] = "", buf[16];
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)dos + dos->e_lfanew);
    LARGE_INTEGER now;
    int i;

    if (!GetEnvironmentVariableA("SR2H_OUT", outdir, sizeof outdir))
        return;
    if (GetEnvironmentVariableA("SR2H_WMKEYS", buf, sizeof buf) && buf[0] == '0')
        wmkeys = 0;
    {
        char rec[MAX_PATH];
        if (GetEnvironmentVariableA("SR2H_RECORD", rec, sizeof rec) &&
            (rec_file = CreateFileA(rec, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                    NULL)) == INVALID_HANDLE_VALUE)
            rec_file = NULL;
        if (rec_file &&
            !GetEnvironmentVariableA("SR2H_RECORD_FAST", buf, sizeof buf))
            QueryPerformanceFrequency(&rec_freq);       /* 0: no pacing */
    }
    if (!GetEnvironmentVariableA("SR2H_SCENARIO", scen, sizeof scen) ||
        sr2t_load(&T, scen, err, sizeof err)) {
        /* no message box: it would hang a headless run; run.py prints the file */
        char path[MAX_PATH + 32];
        FILE *f;
        if (!scen[0])
            snprintf(err, sizeof err, "SR2H_SCENARIO not set");
        snprintf(path, sizeof path, "%s\\hook_error.txt", outdir);
        if ((f = fopen(path, "w"))) {
            fprintf(f, "%s\n", err);
            fclose(f);
        }
        return;
    }
    if (sr2t_open(&T, outdir, "original", read_mem, NULL))
        return;
    if (nt->FileHeader.TimeDateStamp != EXE_TIMESTAMP) {
        sr2t_event(&T, "ERROR exe timestamp %08lx, expected the eu-p3 build %08x: hook disabled",
                   nt->FileHeader.TimeDateStamp, EXE_TIMESTAMP);
        sr2t_close(&T);
        return;
    }
    speed = T.speed;
    real_qpc = iat_hook("KERNEL32.dll", "QueryPerformanceCounter", (void *)my_qpc);
    real_tgt = iat_hook("WINMM.dll", "timeGetTime", (void *)my_tgt);
    real_gtc = iat_hook("KERNEL32.dll", "GetTickCount", (void *)my_gtc);
    real_loadlib = iat_hook("KERNEL32.dll", "LoadLibraryA", (void *)my_loadlib);
    real_freelib = iat_hook("KERNEL32.dll", "FreeLibrary", (void *)my_freelib);
    real_getproc = iat_hook("KERNEL32.dll", "GetProcAddress", (void *)my_getproc);
    QueryPerformanceFrequency(&now);
    qpf = now.QuadPart;
    QueryPerformanceCounter(&now);          /* the exe may have read the real clock already */
    qpc_base = vclock = now.QuadPart;
    if (real_tgt)
        tgt_base = real_tgt();
    add_site(STEP_ADDR, NULL);
    add_site(FRAME_ADDR, NULL);
    for (i = 0; i < T.ncounters; i++)
        add_site(T.counters[i].addr, &T.counters[i]);
    if (T.nfpsites)
        for (i = 0; i < 4; i++) {
            add_site(STEP_RETURNS[i], NULL);
            sites[nsites - 1].stepend = 1;
        }
    nfixed = nsites;
    for (i = 0; i < T.nfpsites; i++) {
        site *s = &sites[nsites++];
        memset(s, 0, sizeof *s);
        s->fp = &T.fpsites[i];
    }
    AddVectoredExceptionHandler(1, veh);
    active = 1;
    for (i = 0; i < nfixed; i++)
        poke(sites[i].at, 0xcc);
    for (i = 0; i < T.ncovers; i++) {
        int k, shared = 0;
        for (k = 0; k < nfixed && !shared; k++)          /* a site of its own wins */
            shared = (uint32_t)(uintptr_t)sites[k].at == T.covers[i];
        cover_byte[i] = *(volatile uint8_t *)(uintptr_t)T.covers[i];
        if (!shared && cover_byte[i] != 0xcc)
            poke((volatile uint8_t *)(uintptr_t)T.covers[i], 0xcc);
    }
    fp_arm_sites();
    subst_install();
    subst_watch_modules();
    sr2t_event(&T, "hook installed: scenario %s, %d commands, %d regions, %d counters, %d fp sites, %d cover, clock %s speed %u, iat qpc=%d tgt=%d load=%d",
               scen, T.ncmds, T.nregions, T.ncounters, T.nfpsites, T.ncovers, T.lockstep ? "lockstep" : "real", speed, real_qpc != NULL, real_tgt != NULL, real_loadlib != NULL);
}

static FARPROC real_proc(const char *name)
{
    if (!real_dinput) {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, sizeof path);
        lstrcatA(path, "\\dinput.dll");
        real_dinput = LoadLibraryA(path);
    }
    return real_dinput ? GetProcAddress(real_dinput, name) : NULL;
}

/* ------------------------------------------------------------ exports */
/* The current step and drawn frame, for the DirectDraw recorder
 * (tests/oracle/ddrec), which labels each call with them. */
__declspec(dllexport) void sr2h_now(uint32_t *step, uint32_t *frame)
{
    *step = T.frame;
    *frame = n_frames;
}

typedef HRESULT (WINAPI *create_fn)(HINSTANCE, DWORD, void **, void *);
typedef HRESULT (WINAPI *create_ex_fn)(HINSTANCE, DWORD, REFIID, void **, void *);

__declspec(dllexport) HRESULT WINAPI DirectInputCreateA(HINSTANCE h, DWORD ver, void **out, void *outer)
{
    create_fn f = (create_fn)real_proc("DirectInputCreateA");
    HRESULT r = f ? f(h, ver, out, outer) : E_FAIL;
    if (active)
        sr2t_event(&T, "dinput DirectInputCreateA ver %lx -> %08lx", ver, (unsigned long)r);
    if (SUCCEEDED(r) && out && *out)
        wrap_dinput(*out);
    return r;
}

__declspec(dllexport) HRESULT WINAPI DirectInputCreateW(HINSTANCE h, DWORD ver, void **out, void *outer)
{
    create_fn f = (create_fn)real_proc("DirectInputCreateW");
    return f ? f(h, ver, out, outer) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DirectInputCreateEx(HINSTANCE h, DWORD ver, REFIID riid, void **out, void *outer)
{
    create_ex_fn f = (create_ex_fn)real_proc("DirectInputCreateEx");
    return f ? f(h, ver, riid, out, outer) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}

__declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID c, REFIID i, void **o)
{
    HRESULT (WINAPI *f)(REFCLSID, REFIID, void **) =
        (HRESULT (WINAPI *)(REFCLSID, REFIID, void **))real_proc("DllGetClassObject");
    return f ? f(c, i, o) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DllRegisterServer(void) { return S_OK; }
__declspec(dllexport) HRESULT WINAPI DllUnregisterServer(void) { return S_OK; }

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        self_module = inst;
        install();
    }
    return TRUE;
}
