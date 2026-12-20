# The Nintendo Switch host (README.md; docs/design.md D16): the lifted exe and
# the 31 DLL lifts linked into one executable (no dlopen), pcrecomp's win32hle
# with the guest in a 128 MB window of the heap (PCR-20), src/dx6, platform/gl's
# renderer on Mesa through EGL (devkitPro's switch-mesa). Portable float mode
# (design D10): no SSE estimate of the host. Needs devkitPro ($DEVKITPRO,
# default /opt/devkitpro) with devkitA64, libnx, switch-mesa, switch-glad,
# switch-libdrm_nouveau; the lift in generated/ (never committed). Output:
# build/switch/sr2.nro: it holds the lifted game code, game-derived like
# generated/ (rules.md #8): never distributed.
#   make -C platform/switch [-j8]
ROOT    := ../..
DEVKITPRO ?= /opt/devkitpro
PREFIX  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
CC      := $(PREFIX)gcc
CXX     := $(PREFIX)g++
LD      := $(PREFIX)ld
OBJCOPY := $(PREFIX)objcopy
LIBNX   := $(DEVKITPRO)/libnx
PORTLIBS := $(DEVKITPRO)/portlibs/switch
TOOLS   := $(DEVKITPRO)/tools/bin
PCR     := $(ROOT)/extern/pcrecomp/runtime
HLE     := $(PCR)/win32hle
GEN     := $(ROOT)/generated/pcrecomp
LIFT    := $(GEN)/lift
OUT     ?= $(ROOT)/build/switch
OBJ     := $(OUT)/obj
RT_H    := $(PCR)/recomp32/recomp_types.h
COMMON  := $(ROOT)/platform/common
APP_TITLE   ?= SEGA Rally 2$(if $(PROF_DEF)$(BENCH_DEF), (test$(if $(PROF_DEF), diag)$(if $(filter 1,$(ENHANCED)), enhanced)))
APP_AUTHOR  ?= Sega_Rally_2_PC_Recomp
APP_VERSION ?= 0.1
KIND        ?= make
# PROF=1: the probe (src/hal/prof.h, platform/common/prof.c): per-frame figures in sr2.log, vsync and
# the catch-up off by default; BENCH=1: the bench mode (measure/bench.c): the scenario of
# sdmc:/switch/sr2/port/bench/ replayed in lockstep, each frame timed (study/tools/vita_bench.py pack
# makes that folder, report reads a run back). Both: the « diag enhanced » app of the Vita,
#   make -C platform/switch -j4 PROF=1 BENCH=1 OUT=../../build/switch_diag_enh NRO=sr2_diag_enh
PROF     ?= 0
PROF_DEF := $(if $(filter 1,$(PROF)),-DSR2_PROF)
BENCH    ?= 0
BENCH_DEF := $(if $(filter 1,$(BENCH)),-DSR2_BENCH)
WORK_DEF  := $(if $(filter 1,$(BENCH)),-DSR2_WORK)   # src/hal/work.h: per-frame work counters in bench.csv
# the HLE's self-checks in the measuring apps
DIAG_DEF := $(if $(filter 1,$(PROF) $(BENCH)),-DSR2_DIAG)
# the probe and the bench need the entry probe in the exe's lift (harness.c: the gate's steps)
WATCH   := $(if $(PROF_DEF)$(BENCH_DEF),-DRECOMP_ENTER_WATCH_BASE=0x400000u -DRECOMP_ENTER_WATCH_SIZE=0x240000u)
NRO      ?= sr2
# FAST=1 (the default, owner 2026-12-06: « on vise aussi le rapide comme sur vita »): the
# fast-inaccuracy build (SR2_FAST_INACCURACY) with the game HLE (src/hle, rules.md « Game HLE »);
# FAST=0 the exact build, in its own OUT (make FAST=0 ENHANCED=0 OUT=../../build/switch_exact)
FAST     ?= 1
FAST_DEF := $(if $(filter 1,$(FAST)),-DSR2_FAST_INACCURACY)
GHLE_DEF := $(if $(filter 1,$(FAST)),-DSR2_GAME_HLE)
# CORRECTED=1 (the default; owner, 2026-11-15): the original's own bugs fixed (docs/issues.md « Corrections »)
CORRECTED ?= 1
CORR_DEF := $(if $(filter 1,$(CORRECTED)),-DSR2_CORRECTED)
# ENHANCED=1 (the default of the measuring apps, PROF=1 or BENCH=1; with FAST=1): the picture's
# enhancements on by default (SR2_ENH, src/hal/hal.h: mipmaps, anisotropy, the far distances), each
# still set by options.txt; the four distances at 300 % (owner, 2026-12-06, after the console's benches:
# 140/150 % 4.59 ms a frame, 200 % 4.34, 300 % 4.54, p99 9.7 ms, handheld): the default of Enhanced too
ENHANCED ?= $(if $(filter 1,$(PROF) $(BENCH)),1,0)
ENH_DEF  := $(if $(and $(filter 1,$(ENHANCED)),$(filter 1,$(FAST))),-DSR2_ENHANCED) -DSR2_ENH_DIST=300 -DSR2_ENH_DETAIL=300
# the start screen (owner, 2026-12-06 « fais comme sur vita »: screens/ui.cpp, graphics.c): Enhanced,
# Classic or the enhanced options, in the app the player starts (not the measuring ones, which keep
# their build's defaults); that app is built without ENHANCED, as the Vita's release: Classic is
# then the plain picture, Enhanced the values chosen
MENU     ?= $(if $(filter 1,$(PROF) $(BENCH)),0,1)
MENU_DEF := $(if $(filter 1,$(MENU)),-DSR2_START_MENU)
IMGUI    := $(ROOT)/extern/imgui
IMGUI_O  := $(OBJ)/imgui/imgui.o $(OBJ)/imgui/imgui_draw.o $(OBJ)/imgui/imgui_tables.o $(OBJ)/imgui/imgui_widgets.o
UI_CXX    = -std=gnu++17 -O2 $(ARCH) -fno-exceptions -fno-rtti -fno-threadsafe-statics -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
GHLE_LIFT_H := $(ROOT)/src/hle/game_hle.h
GHLE_H := $(ROOT)/src/hle/game_hle.h $(ROOT)/src/hle/hle_common.h $(ROOT)/src/hle/hle_helpers.h $(ROOT)/src/hle/hle_dispatch.h $(ROOT)/src/hal/work.h
GHLE_LIFT = $(if $(GHLE_DEF),$(GHLE_DEF) -DSR2_HLE_MODULE_$(1) -I$(ROOT)/src/hle -include $(ROOT)/src/hle/game_hle.h)
# GATE=1 (the default; owner, 2026-11-13): the frame gate exe 0x4287f0 in C (src/hle/exe/gate.c)
GATE     ?= 1
GATE_DEF := $(if $(filter 1,$(GATE)),-DSR2_GATE)
EXE_HLE_LIFT := $(if $(GHLE_DEF)$(GATE_DEF),$(GHLE_DEF) $(GATE_DEF) $(CORR_DEF) -DSR2_HLE_MODULE_exe -I$(ROOT)/src/hle -include $(ROOT)/src/hle/game_hle.h)
GHLE_MOD = $(if $(GHLE_DEF),$(wildcard $(ROOT)/src/hle/$(1)_hle.c))

# the Switch's Cortex-A57; -fPIE as libnx's switch.specs links; a section per
# function so that --gc-sections drops what nothing calls
MODARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -ffunction-sections -D__SWITCH__
ARCH    := $(MODARCH)
# no contraction: AArch64's GCC fuses a*b+c into one FMA by default (another rounding than x86)
FP      := -g -ffp-contract=off -fno-fast-math
GUEST   := -DRECOMP_GUEST_WINDOW=0x8000000u
# pcrecomp PCR-42 (lighter calls, exact), as the PS Vita's
PCR42 ?= 1
PCR42_DEF := $(if $(filter 1,$(PCR42)),-DRECOMP_CPU_STRUCT -DRECOMP_LOCAL_MEMBASE -DRECOMP_COLD_RET_JUMP)
GUEST   += $(PCR42_DEF)
LIFTFP  := $(FP) -fno-math-errno
LIFTOPT ?= -O2
HOSTOPT ?= -O2 -fno-strict-aliasing
LIFTDEF ?= -DRECOMP_LOCAL_REGS -DRECOMP_MEM_PLAIN -DRECOMP_NO_ICALL_TRACE -DRECOMP_LOOKUP_INLINE
override LIFTDEF += $(PCR42_DEF)
SYS_INC := -isystem $(LIBNX)/include -isystem $(PORTLIBS)/include
LIBS    := -L$(PORTLIBS)/lib -L$(LIBNX)/lib -lglad -lEGL -lglapi -ldrm_nouveau -lnx -lstdc++ -lm

LIFT_C   := $(wildcard $(LIFT)/recomp_*.c)
HLE_OMIT := screen.c present.c ddraw.c dsound.c bink.c
HLE_C    := $(filter-out %_selftest.c $(HLE_OMIT:%=$(HLE)/%),$(wildcard $(HLE)/*.c))
DLLS     := $(patsubst $(GEN)/%/lift,%,$(wildcard $(GEN)/*/lift))
INC      := $(PCR42_DEF) $(SYS_INC) -I$(PCR)/recomp32 -I$(HLE) -I$(ROOT)/src/hal -I$(ROOT)/src/trace -I$(ROOT)/platform/gl $(FAST_DEF) $(ENH_DEF) $(MENU_DEF) $(CORR_DEF) $(PROF_DEF) $(BENCH_DEF) $(WORK_DEF)
OBJS     := $(LIFT_C:$(LIFT)/%.c=$(OBJ)/lift/%.o) $(HLE_C:$(HLE)/%.c=$(OBJ)/hle/%.o) \
            $(OBJ)/main.o $(OBJ)/hal_switch.o $(OBJ)/cores.o $(OBJ)/posix.o $(OBJ)/resolution.o $(OBJ)/gfx_gl.o $(OBJ)/gfx_thread.o \
            $(OBJ)/modules.o $(OBJ)/shims.o $(OBJ)/harness.o $(OBJ)/autosave.o $(OBJ)/sampler.o $(OBJ)/aux_worker.o $(OBJ)/hle_omitted.o \
            $(OBJ)/dinput.o $(OBJ)/xinput.o $(OBJ)/dsound.o $(OBJ)/dx6.o $(OBJ)/d3d.o $(OBJ)/dxrec.o $(OBJ)/sr2trace.o \
            $(OBJ)/static_mods.o $(DLLS:%=$(OBJ)/mods/%.o)
OBJS     += $(OBJ)/graphics.o $(OBJ)/swkbd.o $(OBJ)/ui.o $(IMGUI_O)
OBJS     += $(if $(PROF_DEF),$(OBJ)/prof.o $(OBJ)/prof_wrap.o)
OBJS     += $(if $(BENCH_DEF),$(OBJ)/bench.o)
OBJS     += $(if $(GHLE_DEF),$(OBJ)/exe_hle.o)
OBJS     += $(if $(GATE_DEF),$(OBJ)/gate.o)
OBJS     += $(if $(GATE_DEF),$(if $(CORR_DEF),$(OBJ)/navi.o))

all: $(OUT)/$(NRO).nro

comma := ,
PROFLD := $(if $(PROF_DEF),-Wl$(comma)--wrap=sched_yield -Wl$(comma)--wrap=usleep -Wl$(comma)--wrap=pthread_mutex_lock)
LINK := $(CXX) -specs=$(LIBNX)/switch.specs -Wl,--gc-sections -Wl,--wrap=pthread_create $(PROFLD) $(ARCH) -O2 -g -Wl,-Map,$(OUT)/sr2.map
$(OUT)/sr2.elf: $(OBJS)
	sh $(COMMON)/stamp.sh $(ROOT) > $(OBJ)/stamp.c
	$(CC) -c $(ARCH) $(OBJ)/stamp.c -o $(OBJ)/stamp.o
	$(LINK) -o $@ $(OBJS) $(OBJ)/stamp.o $(LIBS)
$(OUT)/sr2.nacp: Makefile
	@mkdir -p $(OUT)
	$(TOOLS)/nacptool --create "$(APP_TITLE)" "$(APP_AUTHOR)" "$(APP_VERSION)" $@
# the icon (README.md « The NRO's icon »): the owner's own image in logo/ (never committed:
# .gitignore), icon.jpg, icon.jpeg or icon.png, any size, made a 256x256 baseline JPEG by
# ImageMagick; none: libnx's default
LOGO_SRC := $(firstword $(wildcard logo/icon.jpg logo/icon.jpeg logo/icon.png))
ICON     := $(if $(LOGO_SRC),$(OUT)/icon.jpg,$(LIBNX)/default_icon.jpg)
$(OUT)/icon.jpg: $(LOGO_SRC)
	@mkdir -p $(OUT)
	convert '$<' -resize '256x256!' -strip -interlace none -sampling-factor 4:2:0 -quality 95 $@
	@echo '[switch] NRO icon: $<'
$(OUT)/$(NRO).nro: $(OUT)/sr2.elf $(OUT)/sr2.nacp $(if $(LOGO_SRC),$(ICON))
	$(TOOLS)/elf2nro $< $@ --nacp=$(OUT)/sr2.nacp --icon=$(ICON)

# the exe's lift
$(OBJ)/lift/%.o: $(LIFT)/%.c $(RT_H) $(OUT)/lift.flag $(if $(GHLE_DEF)$(GATE_DEF),$(GHLE_LIFT_H))
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -w $(ARCH) $(LIFTFP) $(LIFTDEF) $(WATCH) $(EXE_HLE_LIFT) -DSR2HP_MODULE=\"exe\" -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@
$(OBJ)/exe_hle.o: $(ROOT)/src/hle/exe_hle.c $(wildcard $(ROOT)/src/hle/exe/*) $(wildcard $(ROOT)/src/game/*) $(GHLE_H) $(RT_H) $(wildcard $(ROOT)/src/hal/*.h) $(OUT)/lift.flag $(OUT)/enh.flag
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -Wall -Wextra $(ARCH) $(LIFTFP) $(LIFTDEF) $(GUEST) $(FAST_DEF) $(GHLE_DEF) $(ENH_DEF) $(WORK_DEF) -DSR2_HLE_MODULE_exe -I$(PCR)/recomp32 -I$(LIFT) -I$(ROOT)/src/hle -I$(ROOT)/src/hal -c $< -o $@
$(OBJ)/gate.o $(OBJ)/navi.o: $(OBJ)/%.o: $(ROOT)/src/hle/exe/%.c $(RT_H) $(OUT)/lift.flag
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(LIFTOPT) -Wall -Wextra $(ARCH) $(LIFTFP) $(LIFTDEF) $(GUEST) -I$(PCR)/recomp32 -I$(LIFT) -c $< -o $@

# each DLL's lift: one relocatable object, its symbols local but its init and
# lookup (as platform/vita's)
define MODULE
$(1)_OBJS := $$(patsubst $(GEN)/$(1)/lift/%.c,$(OBJ)/mods/$(1)/%.o,$$(wildcard $(GEN)/$(1)/lift/recomp_*.c))
$(OBJ)/mods/$(1)/%.o: $(GEN)/$(1)/lift/%.c $(RT_H) $(COMMON)/module_base.h $(OUT)/mods.flag $(if $(call GHLE_MOD,$(1)),$(GHLE_LIFT_H) $(OUT)/lift.flag)
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(LIFTOPT) -w $(MODARCH) $(LIFTFP) $(LIFTDEF) $(if $(call GHLE_MOD,$(1)),$(call GHLE_LIFT,$(1))) -DSR2HP_MODULE=\"$(1)\" -fvisibility=hidden -include $(COMMON)/module_base.h -DBASE_$(1)=mod_base -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -c $$< -o $$@
$(OBJ)/mods/$(1)/glue.o: $(COMMON)/module_glue.c Makefile $(OUT)/host.flag
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(HOSTOPT) $(MODARCH) $(FP) $(PCR42_DEF) -fvisibility=hidden -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -c $$< -o $$@
$(OBJ)/mods/$(1)/hle.o: $(ROOT)/src/hle/$(1)_hle.c $(wildcard $(ROOT)/src/hle/$(1)/*) $(wildcard $(ROOT)/src/game/*) $(GHLE_H) $(RT_H) $(wildcard $(ROOT)/src/hal/*.h) $(OUT)/lift.flag $(OUT)/enh.flag
	@mkdir -p $$(dir $$@)
	$(CC) -std=gnu11 $(LIFTOPT) -Wall -Wextra $(MODARCH) $(LIFTFP) $(LIFTDEF) $(GHLE_DEF) $(ENH_DEF) $(DIAG_DEF) $(WORK_DEF) -DSR2_HLE_MODULE_$(1) -fvisibility=hidden -include $(COMMON)/module_base.h -DBASE_$(1)=mod_base -I$(PCR)/recomp32 -I$(GEN)/$(1)/lift -I$(ROOT)/src/hle -I$(ROOT)/src/hal -c $$< -o $$@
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
	$(CC) -std=gnu11 $(HOSTOPT) -w $(ARCH) $(FP) $(GUEST) $(SYS_INC) -DHLE_NO_TTF -I$(PCR)/recomp32 -I$(HLE) -c $< -o $@

# switches as files that change only when their flags do (a change of options
# rebuilds what they reach and nothing else)
$(OUT)/prof.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(PROF_DEF) $(BENCH_DEF)' | cmp -s - $@ || echo '$(PROF_DEF) $(BENCH_DEF)' > $@
$(OUT)/enh.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(ENH_DEF) $(MENU_DEF)' | cmp -s - $@ || echo '$(ENH_DEF) $(MENU_DEF)' > $@
$(OUT)/host.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(HOSTOPT)' | cmp -s - $@ || echo '$(HOSTOPT)' > $@
$(OUT)/lift.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(LIFTOPT) $(ARCH) $(LIFTFP) $(LIFTDEF) $(WATCH) $(GHLE_DEF) $(GATE_DEF) $(CORR_DEF) $(DIAG_DEF) $(WORK_DEF)' | cmp -s - $@ || echo '$(LIFTOPT) $(ARCH) $(LIFTFP) $(LIFTDEF) $(WATCH) $(GHLE_DEF) $(GATE_DEF) $(CORR_DEF) $(DIAG_DEF) $(WORK_DEF)' > $@
$(OUT)/mods.flag: FORCE
	@mkdir -p $(OUT)
	@echo '$(LIFTOPT) $(MODARCH) $(LIFTFP) $(LIFTDEF)' | cmp -s - $@ || echo '$(LIFTOPT) $(MODARCH) $(LIFTFP) $(LIFTDEF)' > $@
FORCE:

vpath %.c system measure screens
NX_INC := -Isystem -Iscreens
SRC_H := Makefile $(RT_H) $(wildcard $(HLE)/*.h) $(ROOT)/src/hal/hal.h $(ROOT)/src/hal/prof.h $(ROOT)/src/hal/work.h $(ROOT)/platform/gl/gl_host.h $(OUT)/host.flag $(OUT)/prof.flag $(OUT)/enh.flag system/nx_host.h screens/graphics.h screens/swkbd.h
$(OBJ)/dx6.o $(OBJ)/d3d.o $(OBJ)/dxrec.o $(OBJ)/dinput.o $(OBJ)/xinput.o $(OBJ)/dsound.o: $(OBJ)/%.o: $(ROOT)/src/dx6/%.c $(wildcard $(ROOT)/src/dx6/d3d/* $(ROOT)/src/dx6/com/*) $(ROOT)/src/dx6/dx6.h $(ROOT)/src/dx6/d3d_math.h $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(FP) $(GUEST) $(INC) -c $< -o $@
$(OBJ)/sr2trace.o: $(ROOT)/src/trace/sr2trace.c $(ROOT)/src/trace/sr2trace.h Makefile
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(SYS_INC) -I$(ROOT)/src/trace -c $< -o $@
$(OBJ)/gfx_gl.o: $(ROOT)/platform/gl/gfx_gl.c $(wildcard $(ROOT)/platform/gl/gfx_gl/*) $(ROOT)/platform/gl/gfx_gl.h $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(INC) -c $< -o $@
# the render thread on by default: every GL call on core 1 (cores.c)
$(OBJ)/gfx_thread.o: $(ROOT)/platform/gl/gfx_thread.c $(ROOT)/platform/gl/gfx_gl.h $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(INC) -DSR2_GFX_THREAD_DEFAULT=1 -c $< -o $@
$(OBJ)/modules.o $(OBJ)/shims.o $(OBJ)/harness.o $(OBJ)/autosave.o $(OBJ)/sampler.o $(OBJ)/aux_worker.o $(OBJ)/hle_omitted.o: $(OBJ)/%.o: $(COMMON)/%.c $(SRC_H) $(ROOT)/src/trace/sr2trace.h
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(FP) $(GUEST) -DSR2_STATIC_MODS $(INC) -c $< -o $@
$(OBJ)/main.o $(OBJ)/hal_switch.o $(OBJ)/cores.o $(OBJ)/posix.o $(OBJ)/resolution.o $(OBJ)/graphics.o $(OBJ)/swkbd.o: $(OBJ)/%.o: %.c $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(FP) $(GUEST) $(INC) $(NX_INC) -DSR2_BUILD_KIND='"$(KIND)"' -c $< -o $@

$(OBJ)/prof.o: $(COMMON)/prof.c $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(INC) -c $< -o $@
$(OBJ)/prof_wrap.o $(OBJ)/bench.o: $(OBJ)/%.o: %.c $(SRC_H)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 $(HOSTOPT) -Wall -Wextra $(ARCH) $(FP) $(GUEST) $(INC) $(NX_INC) -c $< -o $@

# the start screen (screens/ui.cpp) on Dear ImGui (extern/imgui, fetched by scripts/setup_vita.py)
$(OBJ)/imgui/%.o: $(IMGUI)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(UI_CXX) -w -I$(IMGUI) -c $< -o $@
$(OBJ)/ui.o: screens/ui.cpp screens/graphics.h $(IMGUI)/imgui.h Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(UI_CXX) -Wall -Wextra $(SYS_INC) -I$(IMGUI) -Iscreens -c $< -o $@

clean:
	rm -rf $(OUT)

.PHONY: all clean FORCE
