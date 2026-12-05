# Proxy ddraw.dll recording the original game's DirectDraw / Direct3D calls
# (i686, mingw-w64). Output in build/hook/ (git-ignored). Built by tests/oracle/run.py --ddrec.
ROOT   := ../../..
OUT    := $(ROOT)/build/hook
CC     := i686-w64-mingw32-gcc
CFLAGS := -std=c99 -O2 -Wall -Wextra -Wno-cast-function-type -Wno-unused-parameter

$(OUT)/ddraw.dll: ddrec.c Makefile
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -shared -o $@ ddrec.c -Wl,--kill-at -static-libgcc -luuid -ldxguid

clean:
	rm -f $(OUT)/ddraw.dll
.PHONY: clean
