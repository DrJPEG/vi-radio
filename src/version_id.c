/* VI-Radio: GTA VI version identification.
 *
 * Read-only detection: reads each 16-byte text window at base + rva from the
 * live game and memcmp's it against the per-version signature windows adopted
 * from LEE v3.0.0 (src/game/01.002.001/build.h and src/game/01.003.001/build.h).
 *
 * Additive: 01.003.001 is detected and left alone; 01.002.001 and unknown fall
 * through to today's behavior. No writes, no patches, no behavior change for
 * 01.002.001.
 */
#include "version_id.h"

#include <string.h>

/* GTA VI 01.003.001: entry path / weather update / profile update windows. */
static const struct vwin WIN_01003001[] = {
    {0x421AF88, {0xe8, 0x53, 0xb5, 0xca, 0x04, 0xe8, 0x7e, 0x50, 0xde, 0xfb, 0x44, 0x89, 0xf7, 0x4c, 0x89, 0xfe}},
    {0x14CA532, {0x80, 0x3d, 0xe7, 0xb8, 0x1e, 0x0d, 0x00, 0x75, 0x16, 0x80, 0x3d, 0x70, 0xa8, 0x1a, 0x0d, 0x00}},
    {0x5D32E7A, {0x48, 0x8b, 0x05, 0xaf, 0xfc, 0x54, 0x06, 0x48, 0x85, 0xc0, 0x0f, 0x84, 0x35, 0x0a, 0x00, 0x00}},
};

/* GTA VI 01.002.001: entry path / weather update / profile update windows. */
static const struct vwin WIN_01002001[] = {
    {0x43667B8, {0xe8, 0x43, 0xfd, 0xbf, 0x04, 0xe8, 0x4e, 0x98, 0xc9, 0xfb, 0x44, 0x89, 0xf7, 0x4c, 0x89, 0xfe}},
    {0x151AF42, {0x80, 0x3d, 0xb7, 0xe7, 0x27, 0x0d, 0x00, 0x75, 0x16, 0x80, 0x3d, 0x60, 0xd7, 0x23, 0x0d, 0x00}},
    {0x5E2983A, {0x48, 0x8b, 0x05, 0xff, 0x5a, 0x4f, 0x06, 0x48, 0x85, 0xc0, 0x74, 0x4e, 0x4c, 0x8b, 0xa8, 0x40}},
};

/* 1 only if EVERY window reads and memcmp equals w[i].bytes (exactly 16 bytes).
   Any read failure -> 0. */
static int win_match(const struct vwin *w, size_t n, uint64_t base,
                     int (*rd)(uint64_t va, void *buf, size_t len))
{
    for (size_t i = 0; i < n; i++) {
        uint8_t got[16];
        if (rd(base + w[i].rva, got, sizeof got)) return 0;
        if (memcmp(got, w[i].bytes, sizeof got)) return 0;
    }
    return 1;
}

int vid_identify(uint64_t base, int (*rd)(uint64_t va, void *buf, size_t len))
{
    if (win_match(WIN_01003001, sizeof WIN_01003001 / sizeof WIN_01003001[0], base, rd))
        return VID_01003001;
    if (win_match(WIN_01002001, sizeof WIN_01002001 / sizeof WIN_01002001[0], base, rd))
        return VID_01002001;
    return VID_UNKNOWN;
}
