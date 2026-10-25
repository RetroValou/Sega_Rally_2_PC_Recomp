# Unit tests (rules.md #27: no game needed). `make -C tests/unit` builds them
# into build/unit/ and runs them; exit status non-zero on a failure.
ROOT   := ../..
OUT    := $(ROOT)/build/unit
CC     ?= cc
CFLAGS := -std=c99 -O1 -Wall -Wextra -Werror -I$(ROOT)/src/trace

run: $(OUT)/test_sr2trace
	cd $(OUT) && ./test_sr2trace

$(OUT)/test_sr2trace: test_sr2trace.c $(ROOT)/src/trace/sr2trace.c $(ROOT)/src/trace/sr2trace.h Makefile
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_sr2trace.c $(ROOT)/src/trace/sr2trace.c

.PHONY: run
