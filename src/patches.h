/* generated from VI-Patch/src/PPSA38500.xml + the 01.002.001 dump. RVAs (runtime = eboot base + rva). */
#include "bindings.h"        /* per-game-version bindings (NOTRACK_SITE etc.) */
struct pline { uint32_t rva; uint32_t n; const char *orig; const char *new_; };
struct pgroup { const char *name; int def; int n; const struct pline *l; };

#define OWNTOG_TITLE_10 0x9EC97D0u   /* rowrec title word of toggle row 10 */
#define OWNTOG_VAL_10 0xE7C7D28u

/* Custom radio caves live in the payload's own memory block since the own-block PR (relocate_cave.py, same bytes as 1.9.1):
   song line cave 0x8F6B570 -> 0xE882170. Site 0x1B482B0 blanked under Custom (RADIO-SYSTEM.md sec. 15 option A,
   live-proven): rdi == clone -> return 0, counter 0xE7C6F40. Harmless without a clone.
   P3 Group A: the 5 clone-gated wheel workarounds (gate/quietA/quietB/randpick/next-skip: sites 0xE4397C,0x6D9D0E,
   0x6DACB9,0x6AD1382,0xE4416B + caves 0xE882000/0B0/0E0/120/200) were removed - clone-mode no-ops. */
/* The gCRG patch rows are version-specific (site<->cave rel32) and are generated
   per game version from bindings.h by src/gen_crg_bytes.py into
   src/game/<ver>/crg_bytes.h. Own-block RVAs are fixed across versions. Included
   here so patches.h stays version-neutral while gCRG rows come from the
   generated header (NOTRACK_SITE and struct pline are already in scope above). */
#include "crg_bytes.h"       /* per-version gCRG rows + inline JMP byte defines (generated) */

/* J: the GROUPS table and the "Custom radio" on/off toggle are gone. The one radio patch set (gCRG)
   below is applied unconditionally (viradio.c g_radio); struct pgroup stays for that single group. */
