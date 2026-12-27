/* SPDX-License-Identifier: GPL-3.0-or-later
 * VI-Radio per-game-version bindings: 01.003.001.
 *
 * Every GAME-VERSION-SPECIFIC constant (RVA, address, vtable, site, cave,
 * block offset, hash, magic) used by the payload core is defined here,
 * exactly once, using the same symbol names as
 * src/game/01.002.001/bindings.h. Values come from
 * docs/VERSION-DELTA-01003001.md sec. 1 (verified column),
 * src/sigs/PPSA38500-01.003.001.txt and LEE v3.0.0 01.003.001 headers.
 * Any value that is not file-verifiable carries a VERIFY note.
 *
 * Include guard: BINDINGS_H_01_003_001
 */

#ifndef BINDINGS_H_01_003_001
#define BINDINGS_H_01_003_001

/* ------------------------------------------------------------------ viradio.c */
/* Own memory block: 256 KB RWX at RVA 0xE880000, mapped into the game.
 * Own-block addresses are unchanged across game versions (doc sec. 1.3). */
#define OWN_RVA    0xE880000u
#define OWN_SZ     0x40000u

/* Pad 0 held bits: eboot + 0xDF7FCB0 (PAD0), held u32 at +0x30. */
#define PAD0_HELD  0xDF7FCE0u

/* UI time flags / wheel-open bit 0x04 at RVA 0xAD0E3DC. */
#define RVA_TIMEFLAGS 0xAD0E3DCu

/* Game clock (u32 ms) read by the ri_tick diag for the rate calc.
 * VERIFY: LEE 01.003 value; bss/zero, 0 code refs in both dumps (not file-verifiable). */
#define RVA_GAME_MS 0xACEF23Cu

/* Game-ready gate (u16 timecycle count, must be stable and > 0): own_tick reads it
 * before making the own memory block.
 * VERIFY: LEE 01.003 CF_MODS_N; bss, 0 refs, not file-verifiable. */
#define RVA_GAME_READY 0xD6B2BC8u

/* Radio object base (0xDC08A10), player ped (0xDBF8000) and the object's fields. */
#define RADIO_OBJECT 0xDC08A10u       /* radio manager base */
#define PLAYER_PED   0xDBF8000u       /* player ped base */
#define RO_CALLBACKS 0xD88u           /* radio object: station callback list */
#define RW_CB_VT     0xA24A5E8u       /* vtable of a callback entry */
#define RW_CB_FN     0x0010A7B8u      /* function ref of the radio wheel's station callback
                                       * VERIFY: LEE 01.003 value; data constant, not file-verifiable */

/* Script heaps / delegate type descriptor. */
#define SCR_HEAPS    0xAB193F8u       /* the three script heap contexts */
#define SCR_DELEGATE 0xA209120u       /* type descriptor of a script delegate */

/* Wheel selection events (queued-script-event manager). */
#define LV_EVENTS  0xE684FF0u
#define LV_LISTEN  0x2C790E9Cull      /* VERIFY: stable code immediate (doc sec. 1.4) */
#define LV_SELECT  0x984750E7u        /* VERIFY: stable code immediate (doc sec. 1.4) */
#define LV_LIST    0x25F3C684u        /* low half of the event's list value; VERIFY: our own id, not file-verifiable */
#define RW_TAB     0x77D5B725u        /* the wheel's own list value for a tab event; VERIFY: our own id, not file-verifiable */

/* Radio inject (wave-player vtable slot-0 hook). */
#define RI_CAVE    0xE882800u         /* own memory block (inject cave) */
#define RI_ST      0xE884140u         /* state struct RS */
#define RI_VT      0xA2F1688u         /* wave-player vtable RVA (slot 0) */
#define RI_GENF    0x5CC5E0u          /* GenerateFrame RVA */
#define RI_MAGIC   0x53415249u        /* "IRAS": standalone-only ring marker */
#define RI_HASH    0xFD094486u        /* hidden station hash; VERIFY: unchanged, not file-verifiable */
#define RI_ICON_DONOR 0x914C61B6u     /* hidden station whose wheel icon Custom borrows; VERIFY: unchanged, not file-verifiable */
#define RI_FX_REF  0x0020283Cu        /* hidden station's effect reference (asset +0x2C); VERIFY: LEE 01.003 same value, not file-verifiable */

/* "No song line" blank cave (v2, blank2.asm). Own block: unchanged. */
#define RI_BLANK   0xE882400u
#define RI_BLANK_ST 0xE8841B8u        /* bss ptr: unlocked station pointer (ours, own block; not LEE RI_BLANK_ST) */
#define RI_BLANK_HOP 0xE882438u       /* v2 blank cave's 2nd ptr: live label hop station */
#define NOTRACK_SITE 0xF9C0B0u        /* song-line site */

/* Station-stay cave (vehicle emitter vtable slot 0x20). */
#define RI_STAY      0xE882500u
#define RI_STAY_CNT  0xE882538u
#define RI_STAY_SLOT 0xA2AD0B0u
#define RI_STAY_ORIG 0x189CA20u

/* Wheel label buffers + song staging + label object VA. */
#define RI_STG   0xE884000u           /* song name, written by vi-radio-pl.elf */
#define RI_LBL_A 0xE884400u           /* wheel label double buffer A */
#define RI_LBL_B 0xE884500u           /* wheel label double buffer B */
#define RI_LBL_N 0x100u               /* label buffer size */
#define RI_LBL_OBJ 0x80616726D10ull   /* fixed VA of the wheel label text object; VERIFY: not file-verifiable */

/* Station bitmap (own block RI_BM). */
#define RI_BM 0xE882C00u

/* Pad 0 RX/RY floats at 0xDF7FCF0 (+0x40 RX, +0x44 RY). */
#define LV_PAD_RX 0xDF7FCF0u

/* UI HAL / texture-manager / UI-texture vtables. */
#define RI_HAL_A 0xAEE73D0u           /* bss pointers to the two UI HALs */
#define RI_HAL_B 0xAEE73D8u
#define RI_TM_VT  0xA341A98u          /* texture manager vtable (RVA) */
#define RI_TEX_VT 0xA341D40u          /* UI texture vtable (RVA; VA 0xA741D40) */

/* Iconpick v2 cave + entry offsets (own block at IP_CAVE). */
#define IP_CAVE   0xE882D00u
#define IP_KEY    (IP_CAVE + 0x80)    /* u64 Custom's icon key (donor) */
#define IP_CUR    (IP_CAVE + 0x88)    /* u64 address of the entry handed out */
#define IP_SEEN   (IP_CAVE + 0x90)    /* u32 seen | used | calls | refused */
#define IP_LAST   (IP_CAVE + 0xA0)    /* u64 last key */
#define IP_PINNED (IP_CAVE + 0xA8)    /* u64 folder 0 grc after its pin */
#define IP_ENT(k) (IP_CAVE + 0xC0 + (k) * 0x18)  /* {u64 grc, u64 img, u64 uitex} */
#define IP_SIZE   0x240               /* iconpick cave size */
#define IP_SITE   0x37154B0u          /* iconpick hook site (game code) */

/* Station +0x64C: per-station playable float (1.0 = playable). */
#define ST_PLAYABLE 0x64Cu

/* Cover worker control block (own block 0xE880010) + request block (0xE885000). */
#define CW_BASE             0xE880010u
#define CW_WORKER_ENTRY_OFF 0x28u
#define CW_REQ_BASE         0xE885000u
#define CW_REQ_PIXELS_OFF   0x30u
#define CW_REQ_SIZE         (0x30 + 128 * 128 * 4)

/* RawImage::Create / GetTexture RVAs. */
#define FACTORY_RVA 0x8E418B0u
#define GETTEX_RVA  0x8E51250u

/* ------------------------------------------------------------------ text_store.c */
/* Text-object Swiss-table lookup RVAs (module-relative; VA = base + rva). */
#define TS_RVA_POOL     0xE687968u   /* u64 ptr */
#define TS_RVA_STRIDE   0xE687970u   /* u32 */
#define TS_RVA_COUNT    0xE687974u   /* u32 */
#define TS_RVA_BITMAP   0xE687988u   /* u64 ptr */
#define TS_RVA_VTABLE   0xA313E10u   /* text-object vtable RVA */

/* Raw text-vtable VA adjust used by viradio.c: g_base + (0xA713E10u - 0x400000u)
 * == g_base + TS_RVA_VTABLE. Kept as a separate binding for the viradio.c
 * call sites that use the raw expression verbatim. */
#define TEXT_VTABLE_RVA (0xA713E10u - 0x400000u)

#define TS_DIAG_ALT_VTABLE 0xA713E10u /* raw constant: TS_RVA_VTABLE = this - 0x400000 */

/* ------------------------------------------------------------------ viradio.c (icon index / text lookup) */
/* Icon index: buckets / counts / pages / slots (per key&0xFFF bucket). */
#define ICON_FAST   0xE294278u        /* "fast" flag byte */
#define ICON_BUCKETS 0xE296290u       /* bucket array ptr */
#define ICON_COUNTS  0xE294280u       /* per-bucket count u16 */
#define ICON_PAGES   0xE293280u       /* page array ptr */
#define ICON_SLOTS   0xE68B960u       /* slot table ptr */

/* ------------------------------------------------------------------ block_mapper.h / block_mapper.c */
/* Block size and slot bases (Radio 305 style:
 * alignUp(bss_end,0x40000)+0x80000+i*0x40000 for bss_end 0xE6E1DA8). */
#define BM_BASE_0    0xE880000u
#define BM_BASE_1    0xE8C0000u
#define BM_BASE_2    0xE900000u
#define BM_BASE_3    0xE940000u
#define BM_NUM_SLOTS 4
#define BM_SLOT_SZ   0x40000u

/* Audited-image bss tail + GOT addresses for RELRO fallback windows. */
#define BM_BSS_END   0xE6E1DA8u  // caves:ignore
/* NOT USED on 01.003.001: the GOT slots are not located in this dump (doc sec. 1.4/5)
 * and remain stale 01.002 placeholders; the GOT cross-check is gated to 01.002.001 only,
 * so dlsym-resolved libkernel pointers are authoritative here. Values kept for reference. */
#define BM_GOT_MPROTECT 0xA3EA9A8u
#define BM_GOT_ERROR   0xA3EA5F0u

/* Block tag offset (tag + own-block address at block+0x3F000). */
#define BM_TAG_OFF   0x3F000u

/* Wave-player vtable RVA used by bm_map() (slot 0 entry point): == RI_VT. */
#define BM_VT_RVA    0xA2F1688u

#endif /* BINDINGS_H_01_003_001 */
