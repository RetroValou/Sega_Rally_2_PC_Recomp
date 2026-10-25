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
CFLAGS := -std=gnu11 -O2 -msse2 -mfpmath=sse -ffp-contract=off $(INC)
GEN    := $(sort $(wildcard $(DIR)/sub_gen_*.c)) $(DIR)/sub_roots.c
OBJS   := $(GEN:.c=.o) $(DIR)/sub_rt.o

$(DIR)/sr2sub.dll: $(OBJS)
	$(CC) -shared -o $@ $(OBJS) -Wl,--kill-at -static-libgcc -lm

$(DIR)/%.o: $(DIR)/%.c $(DIR)/sub_decl.h sr2sub.h Makefile
	$(CC) $(CFLAGS) -w -c -o $@ $<

$(DIR)/sub_rt.o: sub_rt.c sr2sub.h Makefile
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

clean:
	rm -rf $(DIR)
.PHONY: clean
