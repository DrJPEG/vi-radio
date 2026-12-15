include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
CFLAGS := -Wall -Wextra -O2
# Custom radio wheel icon: the one 128x128 RGBA file (swap it here and rebuild)
ICON ?= icon/custom-icon-flat.rgba
all: caves
	python3 sigs/mk_sig_h.py sigs/PPSA38500-01.002.001.txt sig_table.h
	cd ../radio && xxd -i vi-radio-pl.elf > ../payload/vi_radio_elf.h
	cd ../radio/custom && xxd -i radiocustom.elf > ../../payload/radiocustom_elf.h
	python3 mk_icon_h.py $(ICON) ri_icon.h
	python3 fnv.py ../radio/vi-radio-pl.elf ../radio/custom/radiocustom.elf
	$(CC) $(CFLAGS) -o vi-radio.elf vipatch.c sig_values.c text_store.c
	$(CC) $(CFLAGS) -DPRIVATE -o vi-radio-private.elf vipatch.c sig_values.c text_store.c

# caves.map: every eboot cave / bss address must be reserved there (check_caves.py --report shows free gaps)
caves:
	python3 -B check_caves.py

.PHONY: all caves
