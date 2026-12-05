# The PS Vita host (test build; README.md): the lifted
# exe and the 31 DLL lifts linked into one executable (no dlopen), pcrecomp's
# win32hle with the guest in a 128 MB window of the heap (PCR-20), src/dx6,
# platform/gl's renderer on vitaGL. Portable float mode (design D10): no
# SSE estimate of the host. Needs VitaSDK ($VITASDK, default
# /usr/local/vitasdk) with its vitaGL packages; the lift in generated/
# (never committed). Output: build/vita/sr2.vpk: it holds the lifted game
# code, game-derived like generated/ (rules.md #8): never distributed.
#   make -C platform/vita [-j8]
# With PROF=1 the build carries the performance probe (src/hal/prof.h,
# platform/common/prof.c; README.md "Profiling"); off by default. Switching
# PROF rebuilds the few objects that see it, not the lifts.
#   make -C platform/vita PROF=1 -j8
ROOT    := ../..
VITASDK ?= /usr/local/vitasdk
PREFIX  := $(VITASDK)/bin/arm-vita-eabi-
CC      := $(PREFIX)gcc
CXX     := $(PREFIX)g++
LD      := $(PREFIX)ld
OBJCOPY := $(PREFIX)objcopy
PCR     := $(ROOT)/extern/pcrecomp/runtime
HLE     := $(PCR)/win32hle
GEN     := $(ROOT)/generated/pcrecomp
LIFT    := $(GEN)/lift
OUT     ?= $(ROOT)/build/vita
OBJ     := $(OUT)/obj
RT_H    := $(PCR)/recomp32/recomp_types.h
COMMON  := $(ROOT)/platform/common
TITLE_ID ?= SRCH00002
PROF     ?= 0
PROF_DEF := $(if $(filter 1,$(PROF)),-DSR2_PROF)
# HOTPROBE=1: every lifted function counted and on a shadow stack, sampled
# (platform/common/hotprobe.h; scripts/build_vita.py --hotprobe): its own OUT,
# the lift is recompiled
HOTPROBE ?= 0
PROBE_DEF := $(if $(filter 1,$(HOTPROBE)),-DSR2_HOTPROBE -DRECOMP_PROBE_CTX)
# the diagnostics app (a probe of either kind): src/hle's self-checks on the console
DIAG_DEF := $(if $(filter 1,$(PROF) $(HOTPROBE)),-DSR2_DIAG)
# the diagnostics app (any measuring kind: its own title ID, build_vita.py):
# START+SELECT screenshots (hal_vita.c)
DIAGAPP_DEF := $(if $(filter 1,$(PROF) $(HOTPROBE) $(BENCH) $(GPUPROF)),-DSR2_DIAG_APP)
PROBE_LIFT := $(if $(filter 1,$(HOTPROBE)),$(PROBE_DEF) -I$(COMMON) -include $(COMMON)/hotprobe.h)
# the probe's header is in every lifted function (its record's layout): a
# change rebuilds the lifts (a stale lift's smaller records
# under a new hotprobe.c crashed the console's sampler)
PROBE_H := $(if $(filter 1,$(HOTPROBE)),$(COMMON)/hotprobe.h)
# BENCH=1: the bench mode (platform/vita/measure/bench.c; scripts/build_vita.py
# --bench): a scenario from ux0:data/sr2/bench/ replayed in lockstep, each
# frame timed; it needs the entry probe in the exe's lift (WATCH below)
BENCH    ?= 0
BENCH_DEF := $(if $(filter 1,$(BENCH)),-DSR2_BENCH)
WORK_DEF  := $(if $(filter 1,$(BENCH)),-DSR2_WORK)   # src/hal/work.h: per-frame work counters in bench.csv
# FAST=1: the fast-inaccuracy build (scripts/build_vita.py --fast-inaccuracy):
# SR2_FAST_INACCURACY, for speed paths that give up exactness (today the
# opaque draws sorted by texture, platform/gl/gfx_gl.c); always in its own
# OUT folder (the script's). The exe's lift gets the game HLE with it
# (src/hle, rules.md « Game HLE »: the hot routines run natively)
FAST     ?= 0
FAST_DEF := $(if $(filter 1,$(FAST)),-DSR2_FAST_INACCURACY)
GHLE_DEF := $(if $(filter 1,$(FAST)),-DSR2_GAME_HLE)
# CORRECTED=1 (the default; owner, 2026-11-15; build_vita.py --corrected / --no-corrected): the
# fixes of the original game's own bugs and shortcomings (SR2_CORRECTED; the list: docs/issues.md
# « Corrections »), today the smooth catch-up (catchup=2) as the pacing's default; CORRECTED=0 the
# original's behaviour. Lockstep runs (traces, gates, baselines) keep the game's pacing either way
CORRECTED ?= 1
CORR_DEF := $(if $(filter 1,$(CORRECTED)),-DSR2_CORRECTED)
# ENHANCED=1 (build_vita.py --enhanced, with FAST=1 only): the picture's
# enhancements on by default (SR2_ENH in src/hal/hal.h: mipmaps, msaa, the
# anisotropic filtering, the far distances), each still set by options.txt.
# Not in the lift: the HLE objects and the host's files only
ENHANCED ?= 0
# the four distances' enhanced value on the console: 150 % (owner, 2026-11-27 evening: « 150 %, the
# adaptive detail off, find the slow frames »; 350 % earlier that day; the PC's 500)
ENH_DEF  := $(if $(and $(filter 1,$(ENHANCED)),$(filter 1,$(FAST))),-DSR2_ENHANCED) -DSR2_ENH_DIST=140 -DSR2_ENH_DETAIL=150
# AUDIT=1 (with FAST=1; build_vita.py --freeze-audit): the freeze's audit, every change the
# per-frame check finds written to the log as « [audit] » lines (src/dx6/d3d/freeze.c)
AUDIT ?= 0
AUDIT_DEF := $(if $(and $(filter 1,$(AUDIT)),$(filter 1,$(FAST))),-DSR2_FREEZE_AUDIT)
# DRAWBENCH=1 (build_vita.py --drawbench; owner, 2026-11-27): the draw bench in place of the game
# (src/dx6/d3d/drawcap.c, study/vita_drawbench/README.md): ux0:data/sr2/port/drawbench/cap.bin,
# a PC capture of src/dx6's drawing, replayed and timed call by call. Not in the lift
DRAWBENCH ?= 0
DB_DEF := $(if $(filter 1,$(DRAWBENCH)),-DSR2_DRAWBENCH)
# the lift includes game_hle.h only; the HLE objects the rest (src/hle README « Files »)
GHLE_LIFT_H := $(ROOT)/src/hle/game_hle.h
GHLE_H := $(ROOT)/src/hle/game_hle.h $(ROOT)/src/hle/hle_common.h $(ROOT)/src/hle/hle_helpers.h $(ROOT)/src/hle/hle_dispatch.h $(ROOT)/src/hal/work.h
GHLE_LIFT = $(if $(GHLE_DEF),$(GHLE_DEF) -DSR2_HLE_MODULE_$(1) -I$(ROOT)/src/hle -include $(ROOT)/src/hle/game_hle.h)
# GATE=1 (the default; owner, 2026-11-13): the frame gate exe 0x4287f0 in C
# (src/hle/exe/gate.c: the game's pacing, and the smooth one of options `catchup=2`),
# hooked into the exe's lift by game_hle.h in every build; GATE=0 leaves it lifted
GATE     ?= 1
GATE_DEF := $(if $(filter 1,$(GATE)),-DSR2_GATE)
EXE_HLE_LIFT := $(if $(GHLE_DEF)$(GATE_DEF),$(GHLE_DEF) $(GATE_DEF) $(CORR_DEF) -DSR2_HLE_MODULE_exe -I$(ROOT)/src/hle -include $(ROOT)/src/hle/game_hle.h)
# a DLL gets the HLE only if it has routines: src/hle/<stem>_hle.c (which
# includes src/hle/<stem>/*: one translation unit per module), linked into it
GHLE_MOD = $(if $(GHLE_DEF),$(wildcard $(ROOT)/src/hle/$(1)_hle.c))
TITLE    ?= SEGA Rally 2 (test$(if $(PROF_DEF), prof))
KIND     ?= make

# LTO=1: link-time optimisation (scripts/build_vita.py --release): the exe's
# lift, win32hle, src/ and the link; a longer link and more host memory. Not
# the DLL lifts: each is made one object by `ld -r` and its symbols made local
# by objcopy, which needs machine code, not LTO's intermediate code
LTO     ?= 0
LTO_FLAG := $(if $(filter 1,$(LTO)),-flto=auto)
# every function in a section of its own (2026-11-20): the link orders the race's hot code first
# (LAYOUT below; platform/vita/docs/performance-facts.md §4r: 1.7 KB of code moved alone cost
# 0.1-0.2 ms a frame, run88), and --gc-sections drops what nothing calls
MODARCH := -mcpu=cortex-a9 -mfpu=neon -mthumb -ffunction-sections
ARCH    := $(MODARCH) $(LTO_FLAG)
FP      := -g -ffp-contract=off -fno-fast-math
GUEST   := -DRECOMP_GUEST_WINDOW=0x8000000u $(DB_DEF)
# pcrecomp PCR-42 (lighter calls, exact): the guest's registers and flags in one structure (every
# object that includes recomp_types.h), the guest memory's base in a local of each lifted
# function, a return to a rewritten address out of line. PCR42=0: without, for a comparison
PCR42 ?= 1
PCR42_DEF := $(if $(filter 1,$(PCR42)),-DRECOMP_CPU_STRUCT -DRECOMP_LOCAL_MEMBASE -DRECOMP_COLD_RET_JUMP)
GUEST   += $(PCR42_DEF)
# the lift only: no errno from sqrt & co (same results, no check-and-call around vsqrt)
LIFTFP  := $(FP) -fno-math-errno
# A/B builds side by side, each in its own output folder (the lift is recompiled):
#   make -C platform/vita -j8 LIFTOPT=-O2 OUT=../../build/vita_O2
LIFTOPT ?= -O2
# the host's own C (src/dx6, platform, win32hle, the DLLs' glue): -O2;
# no strict aliasing, as it reads guest memory through
# casts. Same results: no floating-point option changes with it.
HOSTOPT ?= -O2 -fno-strict-aliasing
# registers as locals and plain memory accesses in the lift (pcrecomp PCR-23,
# PCR-24): parity checked on Linux with -O2 (probe, SALU with
# gate 1, menus equal to their baselines, build/linux_fast)
LIFTDEF ?= -DRECOMP_LOCAL_REGS -DRECOMP_MEM_PLAIN -DRECOMP_NO_ICALL_TRACE -DRECOMP_LOOKUP_INLINE
override LIFTDEF += $(PCR42_DEF)
# PROF=1 also builds the entry probe into the exe's lift (harness.c: the gate's
# steps, the "[prof] gate:" line); the first PROF build recompiles the exe's files.
WATCH   := $(if $(PROF_DEF)$(BENCH_DEF)$(AUDIT_DEF),-DRECOMP_ENTER_WATCH_BASE=0x400000u -DRECOMP_ENTER_WATCH_SIZE=0x240000u)
# libgcc's emulated TLS (every __thread of win32hle) is per thread only when
# __gthread_active_p() sees pthread_cancel, a weak reference that pulls
# nothing from libpthread.a by itself: without --undefined=pthread_cancel all
# threads shared one copy (win32hle's machine lock included: the guest's
# threads ran at once on one register file; the console).
# vitaGL and its libraries from scripts/setup_vita.py (pinned commits, this
# project's flags) when installed; else VitaSDK's packages
# GPUPROF=1: the vitaGL of setup_vita.py --profile gpuprof (HAVE_PROFILING,
# LOG_ERRORS, installed apart) with its messages in sr2.log (vgl_log.c)
GPUPROF ?= 0
VGL     ?= $(ROOT)/extern/vitagl/$(if $(filter 1,$(GPUPROF)),install-gpuprof,install)
VGL_INC := $(if $(wildcard $(VGL)/lib/libvitaGL.a),-I$(VGL)/include)
VGL_LIB := $(if $(wildcard $(VGL)/lib/libvitaGL.a),-L$(VGL)/lib)
LIBS    := $(VGL_LIB) -lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -ltaihen_stub -lSceShaccCg_stub \
           -lSceKernelDmacMgr_stub -lSceKernelModulemgr_stub -lSceGxm_stub -lSceDisplay_stub \
           -lSceSysmodule_stub -lSceCommonDialog_stub -lSceCtrl_stub -lSceAppMgr_stub -lSceAppUtil_stub \
           -lSceAudio_stub -lSceIofilemgr_stub -lSceProcessmgr_stub -lScePower_stub -lSceTouch_stub -lSceLibKernel_stub \
           -lstdc++ -lpthread -lm

LIFT_C   := $(wildcard $(LIFT)/recomp_*.c)
HLE_OMIT := screen.c present.c ddraw.c dsound.c bink.c
HLE_C    := $(filter-out %_selftest.c $(HLE_OMIT:%=$(HLE)/%),$(wildcard $(HLE)/*.c))
DLLS     := $(patsubst $(GEN)/%/lift,%,$(wildcard $(GEN)/*/lift))
INC      := $(PCR42_DEF) $(VGL_INC) -I$(PCR)/recomp32 -I$(HLE) -I$(ROOT)/src/hal -I$(ROOT)/src/trace -I$(ROOT)/platform/gl $(PROF_DEF) $(FAST_DEF) $(ENH_DEF) $(CORR_DEF) $(AUDIT_DEF) $(PROBE_DEF) $(BENCH_DEF) $(WORK_DEF)
OBJS     := $(LIFT_C:$(LIFT)/%.c=$(OBJ)/lift/%.o) $(HLE_C:$(HLE)/%.c=$(OBJ)/hle/%.o) \
            $(OBJ)/main.o $(OBJ)/graphics.o $(OBJ)/ime.o $(OBJ)/fastdiv.o $(OBJ)/fastmem.o $(OBJ)/resolution.o $(OBJ)/hal_vita.o $(OBJ)/gfx_gl.o $(OBJ)/gfx_thread.o $(OBJ)/sched.o $(OBJ)/cores.o $(OBJ)/log.o \
            $(OBJ)/modules.o $(OBJ)/shims.o $(OBJ)/harness.o $(OBJ)/autosave.o $(OBJ)/sampler.o $(OBJ)/aux_worker.o $(OBJ)/hle_omitted.o \
            $(OBJ)/dinput.o $(OBJ)/xinput.o $(OBJ)/dsound.o $(OBJ)/dx6.o $(OBJ)/d3d.o $(OBJ)/dxrec.o $(OBJ)/sr2trace.o \
            $(OBJ)/static_mods.o $(DLLS:%=$(OBJ)/mods/%.o)
OBJS     += $(if $(PROF_DEF),$(OBJ)/prof.o $(OBJ)/prof_wrap.o)
OBJS     += $(if $(PROBE_DEF),$(OBJ)/hotprobe.o)
OBJS     += $(if $(BENCH_DEF),$(OBJ)/bench.o)
OBJS     += $(if $(AUDIT_DEF),$(OBJ)/record.o)
OBJS     += $(if $(GHLE_DEF),$(OBJ)/exe_hle.o)
OBJS     += $(if $(GATE_DEF),$(OBJ)/gate.o)
OBJS     += $(if $(GATE_DEF),$(if $(CORR_DEF),$(OBJ)/navi.o))   # the co-driver's sign held (src/hle/exe/navi.c)
OBJS     += $(if $(filter 1,$(GPUPROF)),$(OBJ)/vgl_log.o)
# the Vita's own screens (ui.cpp) on Dear ImGui (extern/imgui, scripts/setup_vita.py)
IMGUI    := $(ROOT)/extern/imgui
IMGUI_O  := $(OBJ)/imgui/imgui.o $(OBJ)/imgui/imgui_draw.o $(OBJ)/imgui/imgui_tables.o $(OBJ)/imgui/imgui_widgets.o
OBJS     += $(OBJ)/ui.o $(IMGUI_O)
UI_CXX   := -std=gnu++17 $(HOSTOPT) $(ARCH) -fno-exceptions -fno-rtti -fno-threadsafe-statics -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
WRAPS    := -Wl,--wrap=sched_yield -Wl,--wrap=usleep -Wl,--wrap=pthread_mutex_lock
# every build: the 32-bit divisions through the VFP (fastdiv.c; docs/performance-facts.md)
DIVWRAP  := -Wl,--wrap=__aeabi_uidiv -Wl,--wrap=__aeabi_idiv -Wl,--wrap=__aeabi_uidivmod -Wl,--wrap=__aeabi_idivmod \
            -Wl,--wrap=memcpy -Wl,--wrap=memmove -Wl,--wrap=memcmp   # fastmem.c
VGLWRAP  := -Wl,--wrap=sceClibPrintf
PROFLD   := $(if $(PROF_DEF),$(WRAPS)) $(if $(filter 1,$(GPUPROF)),$(VGLWRAP))

all: $(OUT)/sr2.vpk

# linked again with pad.c's 8 KB when the code segment leaves vita-elf-create
# no room at its end (tools/elf_room.sh)
# LAYOUT: the hot functions' order (tools/layout/gen_order.py), when the file is there; LAYOUT= none
LAYOUT  ?= $(wildcard layout/order.ld)
comma := ,
LAYOUTLD := $(if $(LAYOUT),-Wl$(comma)--section-ordering-file=$(abspath $(LAYOUT)))
LINK := $(CC) -Wl,-q -Wl,--gc-sections $(LAYOUTLD) -Wl,--undefined=pthread_cancel -Wl,--wrap=pthread_create $(DIVWRAP) $(PROFLD) $(ARCH) -O2
$(OUT)/sr2.elf: $(OBJS) $(OBJ)/pad.o $(LAYOUT)
	sh tools/stamp.sh $(ROOT) > $(OBJ)/stamp.c
	$(CC) -c $(ARCH) $(OBJ)/stamp.c -o $(OBJ)/stamp.o
	$(LINK) -o $@ $(OBJS) $(OBJ)/stamp.o $(LIBS)
	sh tools/elf_room.sh $@ $(PREFIX)readelf || { echo "[vita] no room after the code segment: linked again with 8 KB of padding"; \
	  $(LINK) -Wl,--undefined=sr2_elf_pad -o $@ $(OBJS) $(OBJ)/stamp.o $(OBJ)/pad.o $(LIBS) && sh tools/elf_room.sh $@ $(PREFIX)readelf; }
$(OUT)/eboot.bin: $(OUT)/sr2.elf
	$(VITASDK)/bin/vita-elf-create $< $(OUT)/sr2.velf
	$(VITASDK)/bin/vita-make-fself -c $(OUT)/sr2.velf $@
# the optional images of logo/ (logo/README.md; never committed: .gitignore)
LOGO_FILES := $(wildcard logo/*.png logo/template.xml)
$(OUT)/sr2.vpk: $(OUT)/eboot.bin $(LOGO_FILES) logo
	$(VITASDK)/bin/vita-mksfoex -s TITLE_ID=$(TITLE_ID) -d ATTRIBUTE2=12 "$(TITLE)" $(OUT)/param.sfo
	logo_args=$$(sh tools/logo.sh logo $(OUT)) || exit 1; \
	$(VITASDK)/bin/vita-pack-vpk -s $(OUT)/param.sfo -b $< $$logo_args -a $(IMGUI)/LICENSE.txt=licenses/imgui.txt -a $(ROOT)/extern/pcrecomp/LICENSE=licenses/pcrecomp.txt -a $(ROOT)/extern/sr2-patcher/LICENSE=licenses/sr2-patcher.txt $@

# the exe's lift
$(OBJ)/lift/%.o: $(LIFT)/%.c $(RT_H) $(PROBE_H) $(OUT)/lift.flag $(if $(GHLE_DEF)$(GATE_DEF),$(GHLE_LIFT_H))
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -w $(ARCH) $(LIFTFP) $(LIFTDEF) $(WATCH) $(PROBE_LIFT) $(EXE_HLE_LIFT) -DSR2HP_MODULE=\"exe\" -ffunction-sections -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@
# FAST_DEF too, as Linux gives it (its GUEST): course.c's course_lod tests it
$(OBJ)/exe_hle.o: $(ROOT)/src/hle/exe_hle.c $(wildcard $(ROOT)/src/hle/exe/*) $(wildcard $(ROOT)/src/game/*) $(GHLE_H) $(RT_H) $(wildcard $(ROOT)/src/hal/*.h) $(OUT)/lift.flag
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -Wall -Wextra $(ARCH) $(LIFTFP) $(LIFTDEF) $(GUEST) $(FAST_DEF) $(GHLE_DEF) $(ENH_DEF) $(WORK_DEF) $(if $(filter 1,$(HOTPROBE)),-DSR2HP_NATIVE) -DSR2_HLE_MODULE_exe -I$(PCR)/recomp32 -I$(LIFT) -I$(ROOT)/src/hle -I$(ROOT)/src/hal -c $< -o $@

$(OBJ)/gate.o: $(ROOT)/src/hle/exe/gate.c $(RT_H) $(OUT)/lift.flag
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -Wall -Wextra $(ARCH) $(LIFTFP) $(LIFTDEF) $(GUEST) -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@

$(OBJ)/navi.o: $(ROOT)/src/hle/exe/navi.c $(RT_H) $(OUT)/lift.flag
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -Wall -Wextra $(ARCH) $(LIFTFP) $(LIFTDEF) $(GUEST) -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@

# each DLL's lift: one relocatable object, its symbols local but its init and
# lookup (as platform/linux's `make static`)
define MODULE
$(1)_OBJS := $$(patsubst $(GEN)/$(1)/lift/%.c,$(OBJ)/mods/$(1)/%.o,$$(wildcard $(GEN)/$(1)/lift/recomp_*.c))
$(OBJ)/mods/$(1)/%.o: $(GEN)/$(1)/lift/%.c $(RT_H) $(PROBE_H) $(COMMON)/module_base.h $(OUT)/mods.flag $(if $(call GHLE_MOD,$(1)),$(GHLE_LIFT_H) $(OUT)/lift.flag)
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(LIFTOPT) -w $(MODARCH) $(LIFTFP) $(LIFTDEF) $(PROBE_LIFT) $(if $(call GHLE_MOD,$(1)),$(call GHLE_LIFT,$(1))) -DSR2HP_MODULE=\"$(1)\" -fvisibility=hidden -include $(COMMON)/module_base.h -DBASE_$(1)=mod_base -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -c $$< -o $$@
$(OBJ)/mods/$(1)/glue.o: $(COMMON)/module_glue.c Makefile $(OUT)/host.flag
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(HOSTOPT) $(MODARCH) $(FP) $(PCR42_DEF) -fvisibility=hidden -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -c $$< -o $$@
$(OBJ)/mods/$(1)/hle.o: $(ROOT)/src/hle/$(1)_hle.c $(wildcard $(ROOT)/src/hle/$(1)/*) $(wildcard $(ROOT)/src/game/*) $(GHLE_H) $(RT_H) $(wildcard $(ROOT)/src/hal/*.h) $(OUT)/lift.flag
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(LIFTOPT) -Wall -Wextra $(MODARCH) $(LIFTFP) $(LIFTDEF) $(GHLE_DEF) $(ENH_DEF) $(DIAG_DEF) $(WORK_DEF) $(DB_DEF) $(if $(filter 1,$(HOTPROBE)),-DSR2HP_NATIVE) -DSR2_HLE_MODULE_$(1) -fvisibility=hidden -include $(COMMON)/module_base.h -DBASE_$(1)=mod_base -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -I$(ROOT)/src/hle -I$(ROOT)/src/hal -c $$< -o $$@
$(OBJ)/mods/$(1).o: $$($(1)_OBJS) $(OBJ)/mods/$(1)/glue.o $(if $(call GHLE_MOD,$(1)),$(OBJ)/mods/$(1)/hle.o)
	$(LD) -r -o $$@.tmp $$^
	$(OBJCOPY) --localize-hidden --redefine-sym mod_init=mod_init_$(1) --redefine-sym mod_lookup=mod_lookup_$(1) $$@.tmp $$@
	rm -f $$@.tmp
endef
$(foreach m,$(DLLS),$(eval $(call MODULE,$(m))))

$(OBJ)/static_mods.c: Makefile
	@mkdir -p $(dir $@)
	{ echo '#include <stdint.h>'; echo 'typedef void *(*lookup_fn)(uint32_t);'; \
	  for m in $(DLLS); do echo "void mod_init_$$m(uint32_t, uint32_t, uint32_t); void *mod_lookup_$$m(uint32_t);"; done; \
	  echo 'const struct { const char *stem; void (*init)(uint32_t, uint32_t, uint32_t); lookup_fn lookup; } sr2_static_mods[] = {'; \
	  for m in $(DLLS); do echo "    { \"$$m\", mod_init_$$m, mod_lookup_$$m },"; done; \
	  echo '    { 0, 0, 0 } };'; } > $@
$(OBJ)/static_mods.o: $(OBJ)/static_mods.c
	$(CC) -O1 $(ARCH) -c $< -o $@

$(OBJ)/hle/%.o: $(HLE)/%.c $(RT_H) $(wildcard $(HLE)/*.h) $(OUT)/host.flag
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -w $(ARCH) $(FP) $(GUEST) -DHLE_NO_TTF $(PROBE_DEF) -I$(PCR)/recomp32 -I$(HLE) -c $< -o $@

# switches as files that change only when their flags do, so that a change
# of options rebuilds what they reach and nothing else: the probe's (every
# host file), the exe's lift (WATCH follows PROF and BENCH), the DLLs' lifts
$(OUT)/prof.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(PROF_DEF)' | cmp -s - $@ || echo '$(PROF_DEF)' > $@
$(OUT)/host.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(HOSTOPT)' | cmp -s - $@ || echo '$(HOSTOPT)' > $@
$(OUT)/lift.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(LIFTOPT) $(ARCH) $(LIFTFP) $(LIFTDEF) $(WATCH) $(PROBE_LIFT) $(GHLE_DEF) $(GATE_DEF) $(CORR_DEF)' | cmp -s - $@ || echo '$(LIFTOPT) $(ARCH) $(LIFTFP) $(LIFTDEF) $(WATCH) $(PROBE_LIFT) $(GHLE_DEF) $(GATE_DEF) $(CORR_DEF)' > $@
$(OUT)/mods.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(LIFTOPT) $(MODARCH) $(LIFTFP) $(LIFTDEF) $(PROBE_LIFT)' | cmp -s - $@ || echo '$(LIFTOPT) $(MODARCH) $(LIFTFP) $(LIFTDEF) $(PROBE_LIFT)' > $@
FORCE:

# this folder's sources by subfolder (2026-11-23, owner: tidied): system (the host: main, hal, log,
# threads, cores), screens (the Vita's own screens and settings), speed (link-time replacements),
# measure (bench, recording, the probe's wraps), tools (the link's scripts), config (templates)
vpath %.c system screens speed measure
vpath %.cpp screens
VITA_INC := -Isystem -Iscreens
SRC_H := Makefile $(RT_H) $(wildcard $(HLE)/*.h) $(ROOT)/src/hal/hal.h $(ROOT)/src/hal/prof.h $(ROOT)/src/hal/work.h $(ROOT)/platform/gl/gl_host.h $(OUT)/prof.flag $(OUT)/host.flag system/vita.h
$(OBJ)/dx6.o $(OBJ)/d3d.o $(OBJ)/dxrec.o $(OBJ)/dinput.o $(OBJ)/xinput.o $(OBJ)/dsound.o: $(OBJ)/%.o: $(ROOT)/src/dx6/%.c $(wildcard $(ROOT)/src/dx6/d3d/* $(ROOT)/src/dx6/com/*) $(ROOT)/src/dx6/dx6.h $(ROOT)/src/dx6/d3d_math.h $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(FP) $(GUEST) $(if $(filter 1,$(HOTPROBE)),-DSR2_HOTPROBE) $(INC) -c $< -o $@
$(OBJ)/sr2trace.o: $(ROOT)/src/trace/sr2trace.c $(ROOT)/src/trace/sr2trace.h Makefile
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) -I$(ROOT)/src/trace -c $< -o $@
$(OBJ)/gfx_gl.o: $(ROOT)/platform/gl/gfx_gl.c $(wildcard $(ROOT)/platform/gl/gfx_gl/*) $(ROOT)/platform/gl/gfx_gl.h $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(INC) $(DB_DEF) -c $< -o $@
# the render thread on by default: every vitaGL call on core 1 (cores.c)
$(OBJ)/gfx_thread.o: $(ROOT)/platform/gl/gfx_thread.c $(ROOT)/platform/gl/gfx_gl.h $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(INC) $(DB_DEF) -DSR2_GFX_THREAD_DEFAULT=1 -c $< -o $@
$(OBJ)/modules.o $(OBJ)/shims.o $(OBJ)/harness.o $(OBJ)/autosave.o $(OBJ)/sampler.o $(OBJ)/aux_worker.o $(OBJ)/hle_omitted.o $(OBJ)/hotprobe.o: $(OBJ)/%.o: $(COMMON)/%.c $(COMMON)/hotprobe.h $(SRC_H) $(ROOT)/src/trace/sr2trace.h
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(FP) $(GUEST) -DSR2_STATIC_MODS $(INC) -c $< -o $@
$(OBJ)/main.o $(OBJ)/graphics.o $(OBJ)/ime.o $(OBJ)/fastdiv.o $(OBJ)/fastmem.o $(OBJ)/resolution.o $(OBJ)/hal_vita.o $(OBJ)/sched.o $(OBJ)/cores.o $(OBJ)/bench.o $(OBJ)/record.o $(OBJ)/pad.o $(OBJ)/log.o: $(OBJ)/%.o: %.c $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(FP) $(GUEST) $(INC) $(VITA_INC) -DSR2_BUILD_KIND='"$(KIND)"' -DSR2_TITLE_ID='"$(TITLE_ID)"' $(DIAGAPP_DEF) -c $< -o $@

$(OBJ)/imgui/%.o: $(IMGUI)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(UI_CXX) -w -I$(IMGUI) -c $< -o $@
$(OBJ)/ui.o: screens/ui.cpp $(IMGUI)/imgui.h
	@mkdir -p $(dir $@)
	$(CXX) $(UI_CXX) -Wall -Wextra $(VGL_INC) $(VITA_INC) -I$(IMGUI) -c $< -o $@

$(OBJ)/prof.o: $(COMMON)/prof.c $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(INC) -c $< -o $@
$(OBJ)/vgl_log.o: system/vgl_log.c
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) -c $< -o $@
$(OBJ)/prof_wrap.o: measure/prof_wrap.c $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(INC) $(VITA_INC) -c $< -o $@

clean:
	rm -rf $(OUT)

.PHONY: all clean FORCE
