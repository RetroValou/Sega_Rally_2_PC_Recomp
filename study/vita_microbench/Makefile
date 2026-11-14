# vita_microbench: small measurements on the PS Vita, apart from the game (README.md).
#   make -C study/vita_microbench          -> build/vita_microbench/microbench.vpk
VITASDK ?= /usr/local/vitasdk
PREFIX  := $(VITASDK)/bin/arm-vita-eabi-
CC      := $(PREFIX)gcc
OUT     := ../../build/vita_microbench
CFLAGS  := -O2 -mcpu=cortex-a9 -mfpu=neon -mthumb -Wall -Wextra
LIBS    := -lSceKernelDmacMgr_stub -lScePower_stub -lSceRtc_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lpthread -lm

$(OUT)/microbench.vpk: $(OUT)/eboot.bin $(OUT)/param.sfo
	$(VITASDK)/bin/vita-pack-vpk -s $(OUT)/param.sfo -b $(OUT)/eboot.bin $@

$(OUT)/param.sfo:
	@mkdir -p $(OUT)
	$(VITASDK)/bin/vita-mksfoex -s TITLE_ID=SRCH90009 "SR2 port microbench" $@

$(OUT)/eboot.bin: $(OUT)/microbench.velf
	$(VITASDK)/bin/vita-make-fself -c $< $@

$(OUT)/microbench.velf: $(OUT)/microbench.elf
	$(VITASDK)/bin/vita-elf-create $< $@

$(OUT)/microbench.elf: main.c Makefile
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wl,-q main.c -o $@ $(LIBS)

clean:
	rm -rf $(OUT)
