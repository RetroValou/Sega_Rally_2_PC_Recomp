# Proxy dinput.dll for the original game under Wine (i686, mingw-w64).
# Output in build/hook/ (git-ignored). Called by scripts/patch_game.py and tests/oracle/run.py.
ROOT   := ../../..
OUT    := $(ROOT)/build/hook
CC     := i686-w64-mingw32-gcc
CFLAGS := -std=c99 -O2 -msse2 -mfpmath=sse -Wall -Wextra -Wno-cast-function-type -I$(ROOT)/src/trace
SRC    := sr2hook.c sr2hook_fp.c sr2hook_capture.c $(ROOT)/src/trace/sr2trace.c

$(OUT)/dinput.dll: $(SRC) sr2hook.h $(ROOT)/src/trace/sr2trace.h Makefile
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -shared -o $@ $(SRC) -Wl,--kill-at -static-libgcc -luser32

clean:
	rm -f $(OUT)/dinput.dll
.PHONY: clean
