# The level-2 host (tests/emu/l2host.c) linked with a module's lift, built
# for the host (x86-64 Linux). Objects in build/emu/<module>/ (git-ignored).
#   make -C tests/emu                 the exe's lift
ROOT   := ../..
LIFT   ?= $(ROOT)/generated/pcrecomp/lift
NAME   ?= exe
OUT    := $(ROOT)/build/emu/$(NAME)
RT     := $(ROOT)/extern/pcrecomp/runtime/recomp32
CC     := gcc
CFLAGS := -std=gnu11 -O1 -w -ffp-contract=off -DRECOMP_SSE_ESTIMATE_HOST -I$(RT) -I$(LIFT)
SRCS   := $(wildcard $(LIFT)/recomp_*.c)
OBJS   := $(patsubst $(LIFT)/%.c,$(OUT)/%.o,$(SRCS))

$(OUT)/l2host: $(OUT)/l2host.o $(OBJS) $(ROOT)/build/emu/sse_est.so
	$(CC) -o $@ $(OUT)/l2host.o $(OBJS) -lm

$(OUT)/l2host.o: l2host.c ../oracle/sub/x87ext.h Makefile
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/%.o: $(LIFT)/%.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -c $< -o $@

# the host CPU's SSE estimates for the Unicorn side (tests/emu/l2.py, ctypes)
$(ROOT)/build/emu/sse_est.so: sse_est.c Makefile
	@mkdir -p $(ROOT)/build/emu
	$(CC) -O2 -shared -fPIC -o $@ $<
