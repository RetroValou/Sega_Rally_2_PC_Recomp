# The level-2 host (tests/emu/l2host.c) and one shared object per lifted
# module (l2mod.c + the module's lift: the exe's in generated/pcrecomp/lift,
# a DLL's in generated/pcrecomp/<module>/lift), built for the host (x86-64
# Linux). Output in build/emu/ (git-ignored).
#   make -C tests/emu            the host, every module, the estimates library
ROOT   := ../..
GEN    := $(ROOT)/generated/pcrecomp
OUT    := $(ROOT)/build/emu
RT     := $(ROOT)/extern/pcrecomp/runtime/recomp32
CC     := gcc
# the lifted code as the parity builds run it: the CPU's SSE estimates
CFLAGS := -std=gnu11 -O1 -w -ffp-contract=off -DRECOMP_SSE_ESTIMATE_HOST -fPIC -fvisibility=hidden -I$(RT)
DLLS   := $(patsubst $(GEN)/%/lift,%,$(wildcard $(GEN)/*/lift))
MODS   := exe $(DLLS)

all: $(OUT)/l2host $(OUT)/sse_est.so $(MODS:%=$(OUT)/mods/%.so)

$(OUT)/l2host: l2host.c ../oracle/sub/x87ext.h Makefile
	@mkdir -p $(OUT)
	$(CC) -std=gnu11 -O1 -w -I$(RT) -rdynamic -o $@ $< -ldl -lm

# the host CPU's SSE estimates for the Unicorn side (tests/emu/l2.py, ctypes)
$(OUT)/sse_est.so: sse_est.c Makefile
	@mkdir -p $(OUT)
	$(CC) -O2 -shared -fPIC -o $@ $<

# one module: its lift's objects and the glue, linked into <module>.so
define MODULE
$(1)_LIFT := $(if $(filter exe,$(1)),$(GEN)/lift,$(GEN)/$(1)/lift)
$(1)_OBJS := $$(patsubst $$($(1)_LIFT)/%.c,$(OUT)/obj/$(1)/%.o,$$(wildcard $$($(1)_LIFT)/recomp_*.c))
$(OUT)/obj/$(1)/%.o: $$($(1)_LIFT)/%.c
	@mkdir -p $$(dir $$@)
	$(CC) $(CFLAGS) $(if $(filter exe,$(1)),,-include l2base.h -DBASE_$(1)=l2_module_base) -I$$($(1)_LIFT) -c $$< -o $$@
$(OUT)/obj/$(1)/l2mod.o: l2mod.c Makefile
	@mkdir -p $$(dir $$@)
	$(CC) $(CFLAGS) $(if $(filter exe,$(1)),,-DL2_RELOCATED) -I$$($(1)_LIFT) -c $$< -o $$@
$(OUT)/mods/$(1).so: $$($(1)_OBJS) $(OUT)/obj/$(1)/l2mod.o
	@mkdir -p $$(dir $$@)
	$(CC) -shared -o $$@ $$^ -lm
endef
$(foreach m,$(MODS),$(eval $(call MODULE,$(m))))

.PHONY: all
