RIST = 0xE804140;
AUDG = 0xE7BB860;
OUTG = 0xDD42B98;
GENF = 0x6049F0;
RIBM = 0xE802C00;
RIOW = 0xE802C80;
ENTRY(ri_gen)
SECTIONS {
  /* the payload's own memory block (src/caves.map zone "own"); up to 1.9.1 at 0x8F6B9A0 in the eboot text cave */
  . = 0xE802800;
  .text : { *(.text*) }
  ASSERT(. <= 0xE802C00, "radio inject cave too big (0xE802C00 = station bitmap RIBM)")
  . = 0xE804240;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
