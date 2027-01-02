/* VI-Radio: GTA VI version identification (additive).
 *
 * Detects the running game version by reading unpatched 16-byte text windows
 * at fixed RVAs from the live game (base + rva) and comparing them against the
 * per-version signatures shipped by LEE v3.0.0 (game_signatures[]).
 *
 *   01.003.001 -> recognised and LEFT ALONE (nothing is patched).
 *   01.002.001 -> falls through to today's behavior, unchanged.
 *   unknown    -> falls through to today's behavior, unchanged.
 *
 * Nothing is ever written here; this is read-only detection.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

struct vwin {
    uint32_t rva;
    uint8_t bytes[16];
};

#define VID_01002001 0x01002001u
#define VID_01003001 0x01003001u
#define VID_UNKNOWN  0

/* Returns VID_01003001 / VID_01002001 / VID_UNKNOWN. `rd` is the read callback
   (va, buf, len) -> 0 on success.  Direct-map route (fw < 14.00), unchanged. */
int vid_identify(uint64_t base, int (*rd)(uint64_t va, void *buf, size_t len));

/* Ask-first route (fw >= 14.00 or unknown): the console may keep the game's
   code to itself (Store/disc copy).  mdbg_copyout then returns 0 (success) and
   leaves the destination buffer untouched, so a read cannot be trusted from the
   return value alone: every window is read with the double-fill probe (two reads
   into two buffers pre-filled with different bytes).  vid_identify_ask() reports
   which of three things happened: */
enum vid_outcome {
    VID_OUTCOME_FOUND = 0,          /* supported version identified: VID_01003001 / VID_01002001 */
    VID_OUTCOME_UNSUPPORTED = 1,    /* every window delivered, none matched a supported table (definitive) */
    VID_OUTCOME_NOT_DELIVERED = 2,  /* at least one window was not handed out (locked code / mdbg unavailable) */
};

#define VID_MAX_WINDOWS 8

struct vid_probe {
    enum vid_outcome outcome;
    int nread;                        /* windows delivered and compared */
    int ntotal;                       /* windows in the candidate tables (6) */
    uint32_t rva[VID_MAX_WINDOWS];    /* RVAs of the windows that were delivered */
};

/* Same tables as vid_identify(), but only used on the mdbg route.  Returns
   VID_01003001 / VID_01002001 / VID_UNKNOWN and fills *p (may be NULL) with the
   outcome and the windows that were delivered.  A window counts as delivered
   only when both probe reads wrote it (no byte still shows both fills and the
   two reads agree); otherwise the outcome is NOT_DELIVERED and the caller keeps
   asking (never take a missing window for another version).  When every window
   of both tables is delivered and none matches, the outcome is UNSUPPORTED and
   the caller can stop asking at once. */
int vid_identify_ask(uint64_t base, int (*rd)(uint64_t va, void *buf, size_t len), struct vid_probe *p);
