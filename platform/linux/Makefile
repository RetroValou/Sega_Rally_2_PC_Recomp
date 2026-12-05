# The native Linux host (README.md, docs/m3-spike.md): the lifted exe
# (generated/pcrecomp/lift) linked with pcrecomp's win32hle (extern/, MIT,
# its SDL2 files left out), src/dx6, src/trace, this folder and SDL3
# (built into build/sdl3); each DLL's lift a .so in build/linux/mods. Linux
# x86-64, the guest's 4 GB based at g_mem_base; -g kept for backtraces.
# Everything built is game-derived or a build product: build/ (git-ignored).
#   make -C platform/linux
ROOT  := ../..
PCR   := $(ROOT)/extern/pcrecomp/runtime
HLE   := $(PCR)/win32hle
GEN   ?= $(ROOT)/generated/pcrecomp
LIFT  := $(GEN)/lift
OUT   := $(ROOT)/build/linux
OBJ   := $(OUT)/obj
RT_H  := $(PCR)/recomp32/recomp_types.h
# what every native host shares (the DLL lifts, the harness, the Win32 shims)
COMMON := $(ROOT)/platform/common
# the exe's lift probes the entries harness.c watches (pcrecomp PCR-17)
WATCH := -DRECOMP_ENTER_WATCH_BASE=0x400000u -DRECOMP_ENTER_WATCH_SIZE=0x240000u
CC    := gcc
# parity build (design D10): the CPU's SSE estimates; no fast-math, no contraction
FP    := -g -ffp-contract=off -fno-fast-math -DRECOMP_SSE_ESTIMATE_HOST
# the guest's memory as a window of the host's heap instead of 4 GB of
# address space (pcrecomp PCR-20), as the PS Vita build has it; a test of it
# here: make OUT=../../build/linux_window GUEST="-DRECOMP_GUEST_WINDOW=0x8000000u"
GUEST ?=
# FAST=1: the fast-inaccuracy build's src/ and platform/gl paths (as the Vita's
# FAST=1: SR2_FAST_INACCURACY), e.g. make OUT=../../build/linux_fast GAMEHLE=1 FAST=1
FAST ?= 0
FAST_DEF := $(if $(filter 1,$(FAST)),-DSR2_FAST_INACCURACY)
override GUEST += $(FAST_DEF)
# CORRECTED=1 (the default; owner, 2026-11-15; build_vita.py --corrected / --no-corrected): the
# fixes of the original game's own bugs and shortcomings (SR2_CORRECTED; the list: docs/issues.md
# « Corrections »), today the smooth catch-up (catchup=2) as the pacing's default; CORRECTED=0 the
# original's behaviour. Lockstep runs (traces, gates, baselines) keep the game's pacing either way
CORRECTED ?= 1
CORR_DEF := $(if $(filter 1,$(CORRECTED)),-DSR2_CORRECTED)
override GUEST += $(CORR_DEF)
# ENHANCED=1 (with FAST=1): the picture's enhancements on by default (SR2_ENH,
# src/hal/hal.h), as the Vita's build_vita.py --enhanced; never for a baseline
# WSET=1 (a study build of its own OUT, with FAST=1 GAMEHLE=1): write sets measured (wset.c,
# SR2_WSET_FRAMES=from:count; exe 0x46cfc0's item chains)
WSET ?= 0
WSET_DEF := $(if $(filter 1,$(WSET)),-DSR2_WSET)
override GUEST += $(WSET_DEF)
# LIGHTPROOF=1 (a study build of its own OUT, with FAST=1 GAMEHLE=1): which scenery item of exe
# 0x46cfc0 wrote the light state each draw reads (lightproof.c, src/hle/MGameGL/lights.c)
# HLESTAT=1 (a study build: copy a GAMEHLE=1 FAST=1 OUT first, only the HLE objects change): each
# Game HLE routine's calls counted, from native or lifted callers ([hlestat] lines; hle_dispatch.h)
HLESTAT ?= 0
HS_DEF := $(if $(filter 1,$(HLESTAT)),-DSR2_HLE_STAT)
# SCENETAG=1 (a study build of its own OUT, with FAST=1 GAMEHLE=1): the freeze's verdict per draw
# counted by the scene's flow (exe 0x46cfc0's items, 0x47b610's buckets): « [stag] » lines
# (src/dx6/d3d/scenetag.c, src/hle/exe/scene.c)
SCENETAG ?= 0
ST_DEF := $(if $(filter 1,$(SCENETAG)),-DSR2_SCENETAG)
override GUEST += $(ST_DEF)
# OCCSTAT=1 (a study build of its own OUT, with FAST=1 GAMEHLE=1; the PC only): the draws that go through the whole
# chain and are not seen, hidden by other geometry, measured with GL occlusion queries at run time (option
# occstat=1, SR2_OPT_OCCSTAT=1; occstat_tri=N the triangles one by one on one frame in N): « [occstat] »,
# « [occpoly] », « [occframe] » lines (platform/gl/gfx_gl/occstat.c; cullstat.c counts the ones outside the view)
OCCSTAT ?= 0
OCC_DEF := $(if $(filter 1,$(OCCSTAT)),-DSR2_OCCSTAT)
LIGHTPROOF ?= 0
LP_DEF := $(if $(filter 1,$(LIGHTPROOF)),-DSR2_LIGHTPROOF)
override GUEST += $(LP_DEF)
ENHANCED ?= 0
ENH_DEF := $(if $(and $(filter 1,$(ENHANCED)),$(filter 1,$(FAST))),-DSR2_ENHANCED)
override GUEST += $(ENH_DEF)
# AUDIT=1 (with FAST=1; build_vita.py --freeze-audit): the freeze's audit, every change the
# per-frame check finds written to the log as « [audit] » lines (src/dx6/d3d/freeze.c)
AUDIT ?= 0
AUDIT_DEF := $(if $(and $(filter 1,$(AUDIT)),$(filter 1,$(FAST))),-DSR2_FREEZE_AUDIT)
override GUEST += $(AUDIT_DEF)
# pcrecomp PCR-42 (lighter calls, exact): the guest's registers and flags in one structure (every
# object), the guest memory's base in a local of each lifted function (with RECOMP_LOCAL_REGS), a
# return to a rewritten address out of line. PCR42=0: without, for a comparison
PCR42 ?= 1
PCR42_DEF := $(if $(filter 1,$(PCR42)),-DRECOMP_CPU_STRUCT -DRECOMP_LOCAL_MEMBASE -DRECOMP_COLD_RET_JUMP)
override GUEST += $(PCR42_DEF)
# WORK=1: per-frame work counters as columns of the bench's bench.csv
# (src/hal/work.h, SR2H_BENCH=1; TODO 4c); the Vita's BENCH=1 has them
WORK ?= 0
WORK_DEF := $(if $(filter 1,$(WORK)),-DSR2_WORK)
override GUEST += $(WORK_DEF)
# DRAWCAP=1 (a study build of its own OUT, with FAST=1 GAMEHLE=1 and the Vita's window,
# GUEST="-DRECOMP_GUEST_WINDOW=0x8000000u"): the draw capture (SR2_DRAWCAP=<file>
# SR2_DRAWCAP_STEPS=<from>:<to>) and its replay (SR2_DRAWBENCH=<dir>): src/dx6/d3d/drawcap.c,
# study/vita_drawbench/README.md
DRAWCAP ?= 0
DC_DEF := $(if $(filter 1,$(DRAWCAP)),-DSR2_DRAWCAP -DSR2_DRAWBENCH)
override GUEST += $(DC_DEF)
# the lift's own options (speed; parity checked by the traces):
#   LIFTOPT (default -O1), LIFTDEF=-DRECOMP_LOCAL_REGS (registers as locals,
#   pcrecomp PCR-23); a build of its own: make OUT=../../build/linux_fast ...
LIFTOPT ?= -O1
# the host's own C: -O1 here (the tests' build); the PS Vita's is -O2
# -fno-strict-aliasing, checked with HOSTOPT='-O2 -fno-strict-aliasing'
HOSTOPT ?= -O1
# SAN: a sanitizer for our own code only (the host, the Game HLE, the GL backend), never the lifts:
# SAN='-fsanitize=address -fno-omit-frame-pointer' (2026-11-20: a heap overwrite on the console)
SAN ?=
override HOSTOPT += $(SAN)
LIFTDEF ?= -DRECOMP_LOOKUP_INLINE   # the dispatch cache read in the lift (pcrecomp PCR-38)
override LIFTDEF += $(PCR42_DEF)
# the per-function probes (platform/common/hotprobe.h; scripts/build_hotprobe.py
# builds them, each in its own OUT): HOTPROBE=1 where the time goes; FX=1 also
# what each function does to the game (GEN= the copy of the lift that
# tools/lifter/probe_effects.py writes)
HOTPROBE ?= 0
FX ?= 0
# EDGES=1 with HOTPROBE=1 (a study build): every call counted by caller and callee (hotprobe.h SR2HP_EDGES)
EDGES ?= 0
PROBE_DEF := $(if $(filter 1,$(HOTPROBE)),-DSR2_HOTPROBE -DRECOMP_PROBE_CTX $(if $(filter 1,$(EDGES)),-DSR2HP_EDGES)) $(if $(filter 1,$(FX)),-DSR2FX)
PROBE_LIFT := $(if $(filter 1,$(HOTPROBE)),$(PROBE_DEF) -I$(COMMON) -include $(COMMON)/hotprobe.h)
# the probe's header is in every lifted function (its record's layout): a
# change rebuilds the lifts (a stale lift's smaller records
# under a new hotprobe.c crashed the console's sampler)
PROBE_H := $(if $(filter 1,$(HOTPROBE)),$(COMMON)/hotprobe.h)
# the game's hot routines run natively (src/hle, rules.md « Game HLE »; a build
# of its own OUT): GAMEHLE=1 the routines, GAMEHLE=check each call run both
# ways and compared (the lifted result kept, "[hle] exe check:" at exit)
GAMEHLE ?= 0
GHLE_DEF := $(if $(filter 1 check,$(GAMEHLE)),-DSR2_GAME_HLE $(if $(filter check,$(GAMEHLE)),-DSR2_GAME_HLE_CHECK))
# the lift includes game_hle.h only; the HLE objects the rest (src/hle README « Files »)
GHLE_LIFT_H := $(ROOT)/src/hle/game_hle.h
GHLE_H := $(ROOT)/src/hle/game_hle.h $(ROOT)/src/hle/hle_common.h $(ROOT)/src/hle/hle_helpers.h $(ROOT)/src/hle/hle_dispatch.h $(ROOT)/src/hal/work.h
GHLE_LIFT = $(if $(GHLE_DEF),$(GHLE_DEF) -DSR2_HLE_MODULE_$(1) -I$(ROOT)/src/hle -include $(ROOT)/src/hle/game_hle.h)
# GATE=1 (the default; owner, 2026-11-13): the frame gate exe 0x4287f0 in C
# (src/hle/exe/gate.c: the game's pacing, and the smooth one of options `catchup=2`),
# hooked into the exe's lift by game_hle.h in every build; GATE=0 leaves it lifted
GATE ?= 1
GATE_DEF := $(if $(filter 1,$(GATE)),-DSR2_GATE)
EXE_HLE_LIFT := $(if $(GHLE_DEF)$(GATE_DEF),$(GHLE_DEF) $(GATE_DEF) $(CORR_DEF) -DSR2_HLE_MODULE_exe -I$(ROOT)/src/hle -include $(ROOT)/src/hle/game_hle.h)
# a DLL gets the HLE only if it has routines: src/hle/<stem>_hle.c (which
# includes src/hle/<stem>/*: one translation unit per module), linked into it
GHLE_MOD = $(if $(GHLE_DEF),$(wildcard $(ROOT)/src/hle/$(1)_hle.c))
# SDL3, built from extern/sdl3 into build/sdl3 (design D11); win32hle's SDL2
# files are left out (hle_omitted.c) and its GDI text has no TrueType
SDL3  := $(ROOT)/build/sdl3/install/lib/pkgconfig
SDL   := $(shell PKG_CONFIG_PATH=$(SDL3) pkg-config --cflags sdl3)
LIBS  := $(shell PKG_CONFIG_PATH=$(SDL3) pkg-config --static --libs sdl3) -lGL -lpthread -lm

LIFT_C := $(wildcard $(LIFT)/recomp_*.c)
HLE_OMIT := screen.c present.c ddraw.c dsound.c bink.c
HLE_C  := $(filter-out %_selftest.c $(HLE_OMIT:%=$(HLE)/%),$(wildcard $(HLE)/*.c))
OBJS   := $(LIFT_C:$(LIFT)/%.c=$(OBJ)/lift/%.o) $(HLE_C:$(HLE)/%.c=$(OBJ)/hle/%.o) $(OBJ)/main.o $(OBJ)/modules.o $(OBJ)/shims.o $(OBJ)/dinput.o $(OBJ)/xinput.o $(OBJ)/dsound.o $(OBJ)/dx6.o $(OBJ)/d3d.o $(OBJ)/dxrec.o $(OBJ)/hal_sdl3.o $(OBJ)/gfx_gl.o $(OBJ)/gfx_thread.o $(OBJ)/harness.o $(OBJ)/autosave.o $(OBJ)/sampler.o $(OBJ)/aux_worker.o $(OBJ)/sr2trace.o $(OBJ)/hle_omitted.o
OBJS   += $(if $(filter 1,$(HOTPROBE)),$(OBJ)/hotprobe.o)
OBJS   += $(if $(GHLE_DEF),$(OBJ)/exe_hle.o)
OBJS   += $(if $(GATE_DEF),$(OBJ)/gate.o)
OBJS   += $(if $(GATE_DEF),$(if $(CORR_DEF),$(OBJ)/navi.o))   # the co-driver's sign held (src/hle/exe/navi.c)
OBJS   += $(if $(WSET_DEF),$(OBJ)/wset.o)
OBJS   += $(if $(LP_DEF),$(OBJ)/lightproof.o)
# the draw capture plays at the console's sizes (SR2_VITA_SIZES=1): the PS Vita's resolution patch
OBJS   += $(if $(DC_DEF),$(OBJ)/vita_resolution.o)
# the DLLs' lifts: generated/pcrecomp/<stem>/lift, one .so each (modules.c)
DLLS   := $(patsubst $(GEN)/%/lift,%,$(wildcard $(GEN)/*/lift))

all: $(SDL3)/sdl3.pc $(OUT)/sr2 $(DLLS:%=$(OUT)/mods/%.so)

# SDL3 from the pinned sources (scripts/setup.py fetches them), static
$(SDL3)/sdl3.pc:
	cmake -S $(ROOT)/extern/sdl3 -B $(ROOT)/build/sdl3 -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF \
	      -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_EXAMPLES=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
	      -DCMAKE_INSTALL_PREFIX=$(abspath $(ROOT))/build/sdl3/install
	cmake --build $(ROOT)/build/sdl3 && cmake --install $(ROOT)/build/sdl3

$(OUT)/sr2: $(OBJS)
	$(CC) $(SAN) -rdynamic -o $@ $^ $(LIBS) -ldl

define MODULE
$(1)_OBJS := $$(patsubst $(GEN)/$(1)/lift/%.c,$(OBJ)/mods/$(1)/%.o,$$(wildcard $(GEN)/$(1)/lift/recomp_*.c))
$(OBJ)/mods/$(1)/%.o: $(GEN)/$(1)/lift/%.c $(RT_H) $(PROBE_H) $(COMMON)/module_base.h $(if $(call GHLE_MOD,$(1)),$(GHLE_LIFT_H))
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(LIFTOPT) -w $(FP) $(LIFTDEF) $(PROBE_LIFT) $(if $(call GHLE_MOD,$(1)),$(call GHLE_LIFT,$(1))) -DSR2HP_MODULE=\"$(1)\" -fPIC -fvisibility=hidden -include $(COMMON)/module_base.h -DBASE_$(1)=mod_base -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -c $$< -o $$@
$(OBJ)/mods/$(1)/glue.o: $(COMMON)/module_glue.c Makefile
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(HOSTOPT) $(FP) $(PCR42_DEF) -fPIC -fvisibility=hidden -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -c $$< -o $$@
$(OBJ)/mods/$(1)/hle.o: $(ROOT)/src/hle/$(1)_hle.c $(wildcard $(ROOT)/src/hle/$(1)/*) $(wildcard $(ROOT)/src/game/*) $(GHLE_H) $(RT_H) $(wildcard $(ROOT)/src/hal/*.h) Makefile
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 -O2 $(SAN) -Wall -Wextra $(FP) $(LIFTDEF) $(GHLE_DEF) $(ENH_DEF) $(WORK_DEF) $(LP_DEF) $(HS_DEF) $(DC_DEF) $(if $(filter 1,$(HOTPROBE)),-DSR2HP_NATIVE) -DSR2_HLE_MODULE_$(1) -fPIC -fvisibility=hidden -include $(COMMON)/module_base.h -DBASE_$(1)=mod_base -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -I$(ROOT)/src/hle -I$(ROOT)/src/hal -c $$< -o $$@
$(OUT)/mods/$(1).so: $$($(1)_OBJS) $(OBJ)/mods/$(1)/glue.o $(if $(call GHLE_MOD,$(1)),$(OBJ)/mods/$(1)/hle.o)
	@mkdir -p $$(dir $$@)
	$(CC) $(SAN) -shared -o $$@ $$^ -lm
endef
$(foreach m,$(DLLS),$(eval $(call MODULE,$(m))))

# The modules linked into the executable instead (the PS Vita has no
# dlopen; tested here): one relocatable object per DLL, its symbols made
# local but its init and lookup, renamed after it; modules.c finds them in
# static_mods.c's table (SR2_STATIC_MODS).
#   make static OUT=../../build/linux_static [GUEST=...]
OBJCOPY ?= objcopy
define MODULE_O
$(OBJ)/mods/$(1).o: $$($(1)_OBJS) $(OBJ)/mods/$(1)/glue.o
	$(LD) -r -o $$@.tmp $$^
	$(OBJCOPY) --localize-hidden --redefine-sym mod_init=mod_init_$(1) --redefine-sym mod_lookup=mod_lookup_$(1) $$@.tmp $$@
	rm -f $$@.tmp
endef
$(foreach m,$(DLLS),$(eval $(call MODULE_O,$(m))))
$(OBJ)/static_mods.c: Makefile
	@mkdir -p $(dir $@)
	{ echo '#include <stdint.h>'; echo 'typedef void *(*lookup_fn)(uint32_t);'; \
	  for m in $(DLLS); do echo "void mod_init_$$m(uint32_t, uint32_t, uint32_t); void *mod_lookup_$$m(uint32_t);"; done; \
	  echo 'const struct { const char *stem; void (*init)(uint32_t, uint32_t, uint32_t); lookup_fn lookup; } sr2_static_mods[] = {'; \
	  for m in $(DLLS); do echo "    { \"$$m\", mod_init_$$m, mod_lookup_$$m },"; done; \
	  echo '    { 0, 0, 0 } };'; } > $@
$(OBJ)/static_mods.o: $(OBJ)/static_mods.c
	$(CC) $(HOSTOPT) -c $< -o $@
$(OBJ)/modules_static.o: $(COMMON)/modules.c Makefile $(RT_H) $(wildcard $(HLE)/*.h)
	$(CC) $(HOSTOPT) -Wall -Wextra $(FP) $(GUEST) -DSR2_STATIC_MODS -I$(PCR)/recomp32 -I$(HLE) -I$(ROOT)/src/trace -I$(ROOT)/src/hal -c $< -o $@
STATIC_OBJS := $(filter-out $(OBJ)/modules.o,$(OBJS)) $(OBJ)/modules_static.o $(OBJ)/static_mods.o $(DLLS:%=$(OBJ)/mods/%.o)
static: $(SDL3)/sdl3.pc $(OUT)/sr2_static
$(OUT)/sr2_static: $(STATIC_OBJS)
	$(CC) $(SAN) -o $@ $^ $(LIBS)

$(OBJ)/lift/%.o: $(LIFT)/%.c $(RT_H) $(PROBE_H) $(if $(GHLE_DEF)$(GATE_DEF),$(GHLE_LIFT_H))
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -w $(FP) $(LIFTDEF) $(WATCH) $(PROBE_LIFT) $(EXE_HLE_LIFT) -DSR2HP_MODULE=\"exe\" -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@

$(OBJ)/exe_hle.o: $(ROOT)/src/hle/exe_hle.c $(wildcard $(ROOT)/src/hle/exe/*) $(wildcard $(ROOT)/src/game/*) $(GHLE_H) $(RT_H) $(wildcard $(ROOT)/src/hal/*.h) Makefile
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 $(SAN) -Wall -Wextra $(FP) $(LIFTDEF) $(GUEST) $(GHLE_DEF) $(HS_DEF) $(if $(filter 1,$(HOTPROBE)),-DSR2HP_NATIVE) -DSR2_HLE_MODULE_exe -I$(PCR)/recomp32 -I$(LIFT) -I$(ROOT)/src/hle -I$(ROOT)/src/hal -c $< -o $@

$(OBJ)/gate.o: $(ROOT)/src/hle/exe/gate.c $(RT_H) Makefile
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 -Wall -Wextra $(FP) $(LIFTDEF) $(GUEST) -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@

$(OBJ)/navi.o: $(ROOT)/src/hle/exe/navi.c $(RT_H) Makefile
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 -Wall -Wextra $(FP) $(LIFTDEF) $(GUEST) -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@

$(OBJ)/hle/%.o: $(HLE)/%.c $(RT_H) $(wildcard $(HLE)/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -w $(FP) -DHLE_NO_TTF $(GUEST) $(PROBE_DEF) -I$(PCR)/recomp32 -I$(HLE) -c $< -o $@

$(OBJ)/dx6.o $(OBJ)/d3d.o $(OBJ)/dxrec.o $(OBJ)/dinput.o $(OBJ)/xinput.o $(OBJ)/dsound.o: $(OBJ)/%.o: $(ROOT)/src/dx6/%.c $(wildcard $(ROOT)/src/dx6/d3d/* $(ROOT)/src/dx6/com/*) $(ROOT)/src/dx6/dx6.h $(ROOT)/src/dx6/d3d_math.h Makefile $(RT_H) $(wildcard $(HLE)/*.h) $(ROOT)/src/hal/hal.h $(ROOT)/src/hal/work.h $(ROOT)/src/hal/prof.h
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra $(FP) $(GUEST) $(if $(filter 1,$(HOTPROBE)),-DSR2_HOTPROBE) -I$(PCR)/recomp32 -I$(HLE) -I$(ROOT)/src/hal -c $< -o $@

$(OBJ)/gfx_gl.o $(OBJ)/gfx_thread.o: $(OBJ)/%.o: $(ROOT)/platform/gl/%.c $(wildcard $(ROOT)/platform/gl/gfx_gl/*) $(ROOT)/platform/gl/gl_host.h $(ROOT)/platform/gl/gfx_gl.h Makefile $(ROOT)/src/hal/hal.h $(ROOT)/src/hal/work.h
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra $(FAST_DEF) $(ENH_DEF) $(CORR_DEF) $(WORK_DEF) $(OCC_DEF) $(DC_DEF) $(SDL) -I$(ROOT)/src/hal -I$(ROOT)/platform/gl -c $< -o $@
$(OBJ)/hal_sdl3.o: $(OBJ)/%.o: %.c Makefile $(ROOT)/src/hal/hal.h $(ROOT)/platform/gl/gl_host.h
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra $(SDL) -I$(ROOT)/src/hal -I$(ROOT)/platform/gl -c $< -o $@

$(OBJ)/vita_resolution.o: $(ROOT)/platform/vita/screens/resolution.c $(ROOT)/platform/vita/system/vita.h Makefile
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra $(GUEST) -I$(PCR)/recomp32 -I$(HLE) -I$(ROOT)/platform/vita/system -c $< -o $@

$(OBJ)/sr2trace.o: $(ROOT)/src/trace/sr2trace.c $(ROOT)/src/trace/sr2trace.h Makefile
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra -I$(ROOT)/src/trace -c $< -o $@

$(OBJ)/%.o: $(COMMON)/%.c $(COMMON)/hotprobe.h Makefile $(RT_H) $(wildcard $(HLE)/*.h) $(ROOT)/src/trace/sr2trace.h $(ROOT)/src/hal/hal.h $(ROOT)/src/hal/work.h $(ROOT)/src/hal/prof.h
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra $(FP) $(GUEST) $(PROBE_DEF) -I$(PCR)/recomp32 -I$(HLE) -I$(ROOT)/src/trace -I$(ROOT)/src/hal -c $< -o $@
$(OBJ)/%.o: %.c Makefile $(RT_H) $(wildcard $(HLE)/*.h) $(ROOT)/src/trace/sr2trace.h $(ROOT)/src/hal/hal.h
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra $(FP) $(GUEST) -I$(PCR)/recomp32 -I$(HLE) -I$(ROOT)/src/trace -I$(ROOT)/src/hal -c $< -o $@

clean:
	rm -rf $(OBJ) $(OUT)/sr2 $(OUT)/mods

.PHONY: all clean static

$(OBJ)/wset.o: wset.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra -c $< -o $@

$(OBJ)/lightproof.o: lightproof.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(HOSTOPT) -Wall -Wextra -c $< -o $@
