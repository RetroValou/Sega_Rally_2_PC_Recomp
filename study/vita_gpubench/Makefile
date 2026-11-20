# vita_gpubench: vitaGL and the GPU on the PS Vita, apart from the game (README.md).
#   make -C study/vita_gpubench          -> build/vita_gpubench/gpubench.vpk
# Linked with the port's own vitaGL (extern/vitagl/install, the release profile: scripts/setup_vita.py).
VITASDK ?= /usr/local/vitasdk
PREFIX  := $(VITASDK)/bin/arm-vita-eabi-
CC      := $(PREFIX)gcc
OUT     := ../../build/vita_gpubench
VGL     := ../../extern/vitagl/install
CFLAGS  := -O2 -mcpu=cortex-a9 -mfpu=neon -mthumb -Wall -Wextra -I$(VGL)/include
LIBS    := -L$(VGL)/lib -lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -ltaihen_stub -lSceShaccCg_stub \
           -lSceKernelDmacMgr_stub -lSceGxm_stub -lSceDisplay_stub -lSceSysmodule_stub -lSceCommonDialog_stub \
           -lSceCtrl_stub -lSceAppMgr_stub -lSceAppUtil_stub -lSceIofilemgr_stub -lSceProcessmgr_stub \
           -lScePower_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lstdc++ -lpthread -lm

$(OUT)/gpubench.vpk: $(OUT)/eboot.bin $(OUT)/param.sfo
	$(VITASDK)/bin/vita-pack-vpk -s $(OUT)/param.sfo -b $(OUT)/eboot.bin $@

$(OUT)/param.sfo:
	@mkdir -p $(OUT)
	$(VITASDK)/bin/vita-mksfoex -s TITLE_ID=SRCH90010 "SR2 port gpubench" $@

$(OUT)/eboot.bin: $(OUT)/gpubench.velf
	$(VITASDK)/bin/vita-make-fself -c $< $@

$(OUT)/gpubench.velf: $(OUT)/gpubench.elf
	$(VITASDK)/bin/vita-elf-create $< $@

$(OUT)/gpubench.elf: main.c Makefile
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wl,-q main.c -o $@ $(LIBS)

clean:
	rm -rf $(OUT)
