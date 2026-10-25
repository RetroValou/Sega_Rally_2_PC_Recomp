# sr2sub.dll: lifted functions for the hook's `substitute` (i686, mingw-w64).
# sub_gen.c comes from extract.py (run.py writes it for the scenario's
# substitute lines); everything in build/sub/ (git-ignored, game-derived).
ROOT   := ../../..
OUT    := $(ROOT)/build/sub
CC     := i686-w64-mingw32-gcc
INC    := -I$(ROOT)/extern/pcrecomp/runtime/recomp32 -I.
# double arithmetic in SSE (exact double, D10), no -ffast-math, no contraction
CFLAGS := -std=gnu11 -O2 -msse2 -mfpmath=sse -ffp-contract=off $(INC)

$(OUT)/sr2sub.dll: $(OUT)/sub_gen.c sub_rt.c sr2sub.h Makefile
	$(CC) $(CFLAGS) -w -c -o $(OUT)/sub_gen.o $(OUT)/sub_gen.c
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $(OUT)/sub_rt.o sub_rt.c
	$(CC) -shared -o $@ $(OUT)/sub_gen.o $(OUT)/sub_rt.o -Wl,--kill-at -static-libgcc -lm

clean:
	rm -f $(OUT)/sr2sub.dll $(OUT)/*.o
.PHONY: clean
