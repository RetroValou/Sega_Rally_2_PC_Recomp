# sr2sub.dll: lifted functions for the hook's `substitute` (i686, mingw-w64).
# The generated C comes from extract.py into build/sub/$(SET)/ (SET = one for
# a few addresses, all for the whole exe); run.py writes it and calls
#   make -C tests/oracle/sub SET=one|all -j
# Everything in build/sub/ is git-ignored and game-derived.
ROOT   := ../../..
SET    ?= one
DIR    := $(ROOT)/build/sub/$(SET)
CC     := i686-w64-mingw32-gcc
INC    := -I$(ROOT)/extern/pcrecomp/runtime/recomp32 -I. -I$(DIR)
# double arithmetic in SSE (exact double, D10), no -ffast-math, no contraction
# OPT: the lifted code's optimisation and checks (run.py passes SR2SUB_CFLAGS),
# e.g. -O0, or -O2 -fsanitize=undefined -fsanitize-undefined-trap-on-error
OPT    ?= -O2
CFLAGS := -std=gnu11 $(OPT) -msse2 -mfpmath=sse -ffp-contract=off $(INC)
# the runtime (bridge, diagnostics) keeps -O2: OPT is for the lifted code only
RTFLAGS := -std=gnu11 -O2 -msse2 -mfpmath=sse -ffp-contract=off $(INC)
GEN    := $(sort $(wildcard $(DIR)/sub_gen_*.c)) $(DIR)/sub_roots.c
OBJS   := $(GEN:.c=.o) $(DIR)/sub_rt.o $(DIR)/sub_diag.o

$(DIR)/sr2sub.dll: $(OBJS)
	$(CC) $(OPT) -shared -o $@ $(OBJS) -Wl,--kill-at -static-libgcc -lm

$(DIR)/%.o: $(DIR)/%.c $(DIR)/sub_decl.h sr2sub.h Makefile
	$(CC) $(CFLAGS) -w -c -o $@ $<

# the runtime (the bridge, the diagnostics): ours, so warnings on
$(DIR)/sub_rt.o $(DIR)/sub_diag.o: $(DIR)/sub_%.o: sub_%.c sr2sub.h sub_diag.h x87ext.h Makefile
	$(CC) $(RTFLAGS) -Wall -Wextra -c -o $@ $<

clean:
	rm -rf $(DIR)
.PHONY: clean

# the bridge without the game: bridge_test.exe under the pinned Wine, in a
# prefix of its own (a copy of extern/wine-prefix, made once)
TEST   := $(ROOT)/build/sub/test
WINE   := $(ROOT)/extern/wine/bin/wine
test: $(TEST)/bridge_test.exe
	test -d $(TEST)/prefix || cp -a $(ROOT)/extern/wine-prefix $(TEST)/prefix
	WINEPREFIX=$(abspath $(TEST)/prefix) WINEDEBUG=-all $(WINE) $(TEST)/bridge_test.exe

$(TEST)/bridge_test.exe: bridge_test.c sub_rt.c sub_diag.c sr2sub.h sub_diag.h x87ext.h Makefile
	mkdir -p $(TEST)
	$(CC) $(CFLAGS) -Wall -o $@ bridge_test.c sub_rt.c sub_diag.c -static-libgcc -lm
.PHONY: test
