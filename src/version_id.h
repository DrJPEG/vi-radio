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
   (va, buf, len) -> 0 on success. */
int vid_identify(uint64_t base, int (*rd)(uint64_t va, void *buf, size_t len));
