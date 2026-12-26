/* SPDX-License-Identifier: GPL-3.0-or-later
 * VI-Radio per-game-version bindings: 01.002.001.
 *
 * Every GAME-VERSION-SPECIFIC constant (RVA, address, vtable, site, cave,
 * block offset, hash, magic) used by the payload core is defined here,
 * exactly once, verbatim from the audited 01.002.001 image. Feature code
 * never holds a raw address; it references these named bindings instead.
 *
 * A later version (01.003.001) gets its own bindings.h in
 * src/game/01.003.001/ with the same symbol names.
 *
 * Include guard: BINDINGS_H_01_002_001
 */

#ifndef BINDINGS_H_01_002_001
#define BINDINGS_H_01_002_001

/* ------------------------------------------------------------------ viradio.c */
/* Own memory block: 256 KB RWX at RVA 0xE880000, mapped into the game. */
#define OWN_RVA    0xE880000u
#define OWN_SZ     0x40000u

/* Pad 0 held bits: eboot + 0xE063630, held u32 at +0x30. */
#define PAD0_HELD  0xE063660u

/* UI time flags / wheel-open bit 0x04 at RVA 0xADB71AC. */
#define RVA_TIMEFLAGS 0xADB71ACu

/* Game clock (u32 ms) read by the ri_tick diag for the rate calc. */
#define RVA_GAME_MS 0xAD9857Cu

/* Game-ready gate (u16 timecycle count, must be stable and > 0): own_tick reads it
 * before making the own memory block. */
#define RVA_GAME_READY 0xD797178u

/* Radio object base (0xDCEC6C0), player ped (0xDCDBCB0) and the object's fields. */
#define RADIO_OBJECT 0xDCEC6C0u       /* radio manager base */
#define PLAYER_PED   0xDCDBCB0u       /* player ped base */
#define RO_CALLBACKS 0xD88u           /* radio object: station callback list */
#define RW_CB_VT     0xA2EE5A8u       /* vtable of a callback entry */
#define RW_CB_FN     0x0010A92Eu      /* function ref of the radio wheel's station callback */

/* Script heaps / delegate type descriptor. */
#define SCR_HEAPS    0xABC28B8u       /* the three script heap contexts */
#define SCR_DELEGATE 0xA2AD150u       /* type descriptor of a script delegate */

/* Wheel selection events (queued-script-event manager). */
#define LV_EVENTS  0xE7688E0u
#define LV_LISTEN  0x2C790E9Cull
#define LV_SELECT  0x984750E7u
#define LV_LIST    0x25F3C684u        /* low half of the event's list value */
#define RW_TAB     0x77D5B725u        /* the wheel's own list value for a tab event */

/* Radio inject (wave-player vtable slot-0 hook). */
#define RI_CAVE    0xE882800u         /* own memory block (inject cave) */
#define RI_ST      0xE884140u         /* state struct RS */
#define RI_VT      0xA395598u         /* wave-player vtable RVA (slot 0) */
#define RI_GENF    0x6049F0u          /* GenerateFrame RVA */
#define RI_MAGIC   0x53415249u        /* "IRAS": standalone-only ring marker */
#define RI_HASH    0xFD094486u        /* hidden station hash */
#define RI_ICON_DONOR 0x914C61B6u     /* hidden station whose wheel icon Custom borrows */
#define RI_FX_REF  0x0020283Cu        /* hidden station's effect reference (asset +0x2C) */

/* "No song line" blank cave (v2, blank2.asm). */
#define RI_BLANK   0xE882400u
#define RI_BLANK_ST 0xE8841B8u        /* bss ptr: unlocked station pointer */
#define RI_BLANK_HOP 0xE882438u       /* v2 blank cave's 2nd ptr: live label hop station */
#define NOTRACK_SITE 0x1B482B0u       /* song-line site */

/* Station-stay cave (vehicle emitter vtable slot 0x20). */
#define RI_STAY      0xE882500u
#define RI_STAY_CNT  0xE882538u
#define RI_STAY_SLOT 0xA350FC0u
#define RI_STAY_ORIG 0x1715B40u

/* Wheel label buffers + song staging + label object VA. */
#define RI_STG   0xE884000u           /* song name, written by vi-radio-pl.elf */
#define RI_LBL_A 0xE884400u           /* wheel label double buffer A */
#define RI_LBL_B 0xE884500u           /* wheel label double buffer B */
#define RI_LBL_N 0x100u               /* label buffer size */
#define RI_LBL_OBJ 0x80616726D10ull   /* fixed VA of the wheel label text object */

/* Station bitmap (own block RI_BM). */
#define RI_BM 0xE882C00u

/* Pad 0 RX/RY floats at 0xE063670 (+0x40 RX, +0x44 RY). */
#define LV_PAD_RX 0xE063670u

/* UI HAL / texture-manager / UI-texture vtables. */
#define RI_HAL_A 0xAF8D9F0u           /* bss pointers to the two UI HALs */
#define RI_HAL_B 0xAF8D9F8u
#define RI_TM_VT  0xA3E59A8u          /* texture manager vtable (RVA) */
#define RI_TEX_VT 0xA3E5C50u          /* UI texture vtable (RVA; VA 0xA7E5C50) */

/* Iconpick v2 cave + entry offsets (own block at IP_CAVE). */
#define IP_CAVE   0xE882D00u
#define IP_KEY    (IP_CAVE + 0x80)    /* u64 Custom's icon key (donor) */
#define IP_CUR    (IP_CAVE + 0x88)    /* u64 address of the entry handed out */
#define IP_SEEN   (IP_CAVE + 0x90)    /* u32 seen | used | calls | refused */
#define IP_LAST   (IP_CAVE + 0xA0)    /* u64 last key */
#define IP_PINNED (IP_CAVE + 0xA8)    /* u64 folder 0 grc after its pin */
#define IP_ENT(k) (IP_CAVE + 0xC0 + (k) * 0x18)  /* {u64 grc, u64 img, u64 uitex} */
#define IP_SIZE   0x240               /* iconpick cave size */
#define IP_SITE   0x2402FB0u          /* iconpick hook site (game code) */

/* Station +0x64C: per-station playable float (1.0 = playable). */
#define ST_PLAYABLE 0x64Cu

/* Cover worker control block (own block 0xE880010) + request block (0xE885000). */
#define CW_BASE             0xE880010u
#define CW_WORKER_ENTRY_OFF 0x28u
#define CW_REQ_BASE         0xE885000u
#define CW_REQ_PIXELS_OFF   0x30u
#define CW_REQ_SIZE         (0x30 + 128 * 128 * 4)

/* RawImage::Create / GetTexture RVAs. */
#define FACTORY_RVA 0x8EE1900u
#define GETTEX_RVA  0x8EF1290u

/* ------------------------------------------------------------------ text_store.c */
/* Text-object Swiss-table lookup RVAs (module-relative; VA = base + rva). */
#define TS_RVA_POOL     0xE76B238u   /* u64 ptr */
#define TS_RVA_STRIDE   0xE76B240u   /* u32 */
#define TS_RVA_COUNT    0xE76B244u   /* u32 */
#define TS_RVA_BITMAP   0xE76B258u   /* u64 ptr */
#define TS_RVA_VTABLE   0xA3B7D20u   /* text-object vtable RVA */

/* Raw text-vtable VA adjust used by viradio.c: g_base + (0xA7B7D20u - 0x400000u)
 * == g_base + TS_RVA_VTABLE. Kept as a separate binding for the viradio.c
 * call sites that use the raw expression verbatim. */
#define TEXT_VTABLE_RVA (0xA7B7D20u - 0x400000u)

#define TS_DIAG_ALT_VTABLE 0xA7B7D20u /* raw constant: TS_RVA_VTABLE = this - 0x400000 */

/* ------------------------------------------------------------------ viradio.c (icon index / text lookup) */
/* Icon index: buckets / counts / pages / slots (per key&0xFFF bucket). */
#define ICON_FAST   0xE377BF8u        /* "fast" flag byte */
#define ICON_BUCKETS 0xE379C10u       /* bucket array ptr */
#define ICON_COUNTS  0xE377C00u       /* per-bucket count u16 */
#define ICON_PAGES   0xE376C00u       /* page array ptr */
#define ICON_SLOTS   0xE76F230u       /* slot table ptr */

/* ------------------------------------------------------------------ block_mapper.h / block_mapper.c */
/* Block size and slot bases (Radio 305 style:
 * alignUp(bss_end,0x40000)+0x80000+i*0x40000 for bss_end 0xE7C54E8). */
#define BM_BASE_0    0xE880000u
#define BM_BASE_1    0xE8C0000u
#define BM_BASE_2    0xE900000u
#define BM_BASE_3    0xE940000u
#define BM_NUM_SLOTS 4
#define BM_SLOT_SZ   0x40000u

/* Audited-image bss tail + GOT addresses for RELRO fallback windows. */
#define BM_BSS_END   0xE7C54E8u  // caves:ignore
#define BM_GOT_MPROTECT 0xA3EA9A8u
#define BM_GOT_ERROR   0xA3EA5F0u

/* Block tag offset (tag + own-block address at block+0x3F000). */
#define BM_TAG_OFF   0x3F000u

/* Wave-player vtable RVA used by bm_map() (slot 0 entry point): == RI_VT. */
#define BM_VT_RVA    0xA395598u

#endif /* BINDINGS_H_01_002_001 */
