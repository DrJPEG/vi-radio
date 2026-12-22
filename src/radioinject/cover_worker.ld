CW = 0xE880010;
CW_REQ = 0xE885000;
ENTRY(cw_worker_entry)
SECTIONS {
  /* Cover worker cave at 0xE880010 (own memory block, after block mapper base 0xE880000..0xE880010)
   * Layout:
   *   0xE880010..0xE880038: spawn control block (struct CW, 40 B)
   *   0xE880038..0xE880218: worker entry code (max 480 B) */
  . = 0xE880010;
  .data : { *(.cw_control) }   /* spawn control block at cave base */
  ASSERT(SIZEOF(.data) == 0x28, "cover worker spawn control block must be 40 bytes")
  .text : { *(.text*) }        /* worker entry code after control block */
  ASSERT(. <= 0xE880218, "cover worker cave too big (max 512 B)")

  /* Cover build request block at 0xE885000 (own memory block)
   * Layout:
   *   0xE885000..0xE885040: request control (struct CW_REQ header, 64 B)
   *   0xE885040..0xE895040: pixel buffer (128x128 RGBA = 65536 B) */
  . = 0xE885000;
  .cw_req_data : { *(.cw_req) }  /* request block at CW_REQ_BASE */
  ASSERT(SIZEOF(.cw_req_data) == 0x30 + 128 * 128 * 4, "cover worker request block size mismatch")
  ASSERT(. <= 0xE895040, "cover worker request block too big (max 65600 B)")

  . = 0xE895040; /* caves:ignore */
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
