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

/* ---- ask-first route (fw >= 14.00 or unknown): double-fill probe ----
 *
 * mdbg_copyout returns 0 (success) with zero bytes delivered when the console
 * keeps the game's code to itself, leaving the destination buffer untouched
 * (SDK crt/mdbg.c; LEE game_build.h window_ask).  So a window is read twice,
 * into two buffers pre-filled with different bytes:
 *   - either read returns an error        -> not delivered;  (the reader returns
 *     0 only when it copied all len bytes; mdbg_copyout and phys_rw both do)
 *   - a byte still shows BOTH fills       -> neither read wrote it: not delivered
 *     (this also catches a PARTIALLY delivered window: the bytes the console
 *     did not hand out are still at the two different prefills);
 *   - the two reads disagree              -> not stable yet: not delivered (ask again);
 * otherwise every byte was written by both reads and they agree: the window
 * was really handed out and `out` holds its 16 bytes. */
static int win_probe(uint64_t va, int (*rd)(uint64_t va, void *buf, size_t len), uint8_t out[16])
{
    uint8_t a[16], b[16];
    memset(a, 0x5A, sizeof a);
    memset(b, 0xA5, sizeof b);
    if (rd(va, a, sizeof a)) return 0;
    if (rd(va, b, sizeof b)) return 0;
    for (int i = 0; i < 16; i++)
        if (a[i] == 0x5A && b[i] == 0xA5) return 0;   /* left at both fills: locked / not handed out */
    if (memcmp(a, b, sizeof a)) return 0;             /* changed between the two reads: ask again */
    memcpy(out, a, sizeof a);
    return 1;
}

/* Probe every window of one table.  1 = every window was delivered (*match says
   whether they equal the table's bytes); 0 = some window was not delivered
   (p->outcome = NOT_DELIVERED, *match untouched). */
static int ask_table(const struct vwin *w, size_t n, uint64_t base,
                     int (*rd)(uint64_t va, void *buf, size_t len),
                     struct vid_probe *p, int *match)
{
    int same = 1;
    for (size_t i = 0; i < n; i++) {
        uint8_t got[16];
        if (!win_probe(base + w[i].rva, rd, got)) {
            p->outcome = VID_OUTCOME_NOT_DELIVERED;
            return 0;
        }
        if (p->nread < VID_MAX_WINDOWS) p->rva[p->nread] = w[i].rva;
        p->nread++;
        if (memcmp(got, w[i].bytes, sizeof got)) same = 0;
    }
    *match = same;
    return 1;
}

int vid_identify_ask(uint64_t base, int (*rd)(uint64_t va, void *buf, size_t len), struct vid_probe *p)
{
    struct vid_probe local;
    if (!p) p = &local;
    memset(p, 0, sizeof *p);
    p->outcome = VID_OUTCOME_NOT_DELIVERED;
    p->ntotal = (int)(sizeof WIN_01003001 / sizeof WIN_01003001[0] +
                      sizeof WIN_01002001 / sizeof WIN_01002001[0]);
    int match = 0;
    if (!ask_table(WIN_01003001, sizeof WIN_01003001 / sizeof WIN_01003001[0], base, rd, p, &match))
        return VID_UNKNOWN;                       /* not delivered: retry */
    if (match) { p->outcome = VID_OUTCOME_FOUND; return VID_01003001; }
    if (!ask_table(WIN_01002001, sizeof WIN_01002001 / sizeof WIN_01002001[0], base, rd, p, &match))
        return VID_UNKNOWN;                       /* not delivered: retry */
    if (match) { p->outcome = VID_OUTCOME_FOUND; return VID_01002001; }
    p->outcome = VID_OUTCOME_UNSUPPORTED;         /* code WAS handed out, no supported table matched */
    return VID_UNKNOWN;
}
