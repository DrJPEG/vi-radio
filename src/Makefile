include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
CFLAGS := -Wall -Wextra -O2
# Custom radio wheel icon: the one 128x128 RGBA file (swap it here and rebuild)
ICON ?= icon/custom-icon-flat.rgba
# Read version from version.h
VI_RADIO_VERSION := $(shell grep -oP '#define\s+VI_RADIO_VERSION\s+"\K[^"]+' version.h)
VERSIONED_ELF := vi-radio-v$(VI_RADIO_VERSION).elf
all: caves
	python3 sigs/mk_sig_h.py sigs/PPSA38500-01.002.001.txt sig_table.h
	python3 gen_vi_radio_elf_h.py radio/vi-radio-pl.elf vi_radio_elf vi_radio_elf.h
	python3 mk_icon_h.py $(ICON) ri_icon.h
	python3 fnv.py ../radio/vi-radio-pl.elf
	$(CC) $(CFLAGS) -o $(VERSIONED_ELF) vipatch.c sig_values.c text_store.c
	$(CC) $(CFLAGS) -DPRIVATE -o vi-radio-private.elf vipatch.c sig_values.c text_store.c

# caves.map: every eboot cave / bss address must be reserved there (check_caves.py --report shows free gaps)
caves:
	python3 -B check_caves.py

.PHONY: all caves
