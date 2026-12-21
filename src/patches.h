/* generated from VI-Patch/src/PPSA38500.xml + the 01.002.001 dump. RVAs (runtime = eboot base + rva). */
struct pline { uint32_t rva; uint32_t n; const char *orig; const char *new_; };
struct pgroup { const char *name; int def; int n; const struct pline *l; };

#define OWNTOG_TITLE_10 0x9EC97D0u   /* rowrec title word of toggle row 10 */
#define OWNTOG_VAL_10 0xE7C7D28u

/* Custom radio caves live in the payload's own memory block since the own-block PR (relocate_cave.py, same bytes as 1.9.1):
   0x8F6B400.. -> 0xE882000.., 0x8F6B744 -> 0xE882200. The addresses below are the 1.9.1 ones. */
/* Custom radio (RADIO-SYSTEM.md sec. 7 D2): retune gate bypass. Site 0xE4397C (mov r12,[rbp-0x10b8]) -> cave 0x8F6B400
   (runs\radiosys\gate.asm, capstone-checked): target == Custom clone (bss 0xE7C6000) -> commit 0xE43A0C without a physical
   slot, counter 0xE7C6F30; else back to 0xE43983. v3 (sec. 9, console-proven): quiet caves 0x8F6B4B0 / 0x8F6B4E0 at the
   update decisions 0x6D9D0E / 0x6DACB9: station == clone -> listener priority ebx = 0 (virtual = silent), counters
   0xE7C6F34 / 0xE7C6F38. v4 D4: random station pick (site 0x6AD1382 idiv [rcx+0x964]) never lands on Custom when it is
   the last wheel entry (cave 0x8F6B520, randpick.asm, counter 0xE7C6F3C). v5 (sec. 15 option A, live-proven): the
   song line under Custom is blank (cave 0x8F6B570 at site 0x1B482B0: rdi == clone -> return 0, counter 0xE7C6F40).
   Next-skip (sec. 18, live-proven): the vehicle radio picking its next station (0xE4416B, list entry -> asset) skips
   Custom (cave 0x8F6B744, counter 0xE7C6F50); picking Custom in the wheel still works.
   Harmless without a clone. */
static const struct pline gCRG[] = {
  {0xE882000, 44, "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000", "4c8ba548efffff50488d05f13ff4ff4939c4587512ff05154ff4ff448abd97efffffe9e5195cf2e957195cf2"},
  {0xe4397c, 7, "4c8ba548efffff", "e97fe6a30d9090"},
  {0xE8820B0, 34, "00000000000000000000000000000000000000000000000000000000000000000000", "4c8ba560fdffff50488d05413ff4ff4939c458750831dbff05674ef4ffe9437ce5f1"},
  {0xE8820E0, 34, "00000000000000000000000000000000000000000000000000000000000000000000", "4c8ba560fdffff50488d05113ff4ff4939c458750831dbff053b4ef4ffe9be8be5f1"},
  {0x6d9d0e, 7, "4c8ba560fdffff", "e99d831a0e9090"},
  {0x6dacb9, 7, "4c8ba560fdffff", "e922741a0e9090"},
  {0xE882120, 67, "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000", "415041514c6381640900004183f8027c234c8d0dc83ef4ff4e394cc138751541ffc841f7f8ff05f14df4ff41594158e934f224f841594158f7b964090000e925f224f8"},
  {0x6ad1382, 6, "f7b964090000", "e9990ddb0790"},
  {0xE882170, 33, "000000000000000000000000000000000000000000000000000000000000000000", "488d05893ef4ff4839c77509ff05be4df4ff31c0c3554889e5415653e926612cf3"},
  {0x1b482b0, 7, "554889e5415653", "e9bb9ed30c9090"},
  {0xE882200, 40, "00000000000000000000000000000000000000000000000000000000000000000000000000000000", "488b44d7404c8d1df43df4ff4c39d8740c488b9068030000e95a1f5cf2ff052d4df4ffe96f1f5cf2"},
  {0xe4416b, 12, "488b44d740488b9068030000", "e990e0a30d90909090909090"},
};

static const struct pgroup GROUPS[] = {
  {"Custom radio", 0, 12, gCRG},
};
