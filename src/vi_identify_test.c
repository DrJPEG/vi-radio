/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host unit test for the VI-Radio firmware gate and game-code routing
 * (src/identify.h) and the three-outcome ask-first identification
 * (vid_identify_ask, src/version_id.c).
 *
 * Compiles the REAL identify.h (vi_ask_first, vi_game_read) and the REAL
 * version_id.c (vid_identify, vid_identify_ask).  kernel_get_fw_version,
 * mdbg_copyout and phys_rw are recording stubs, so every check can fail:
 *
 *   1. vi_ask_first(): fw < 14.00 -> 0; fw >= 14.00 or unknown -> 1.
 *   2. Route 0 (fw < 14.00): vi_game_read goes through phys_rw; mdbg_copyout
 *      is never called and the ask pid is ignored (direct map takes no pid).
 *   3. Route 1 (fw >= 14.00): vi_game_read calls mdbg_copyout with vi_ask_pid
 *      (the pid patch_game sets), phys_rw is never called; the pid passed is
 *      the current vi_ask_pid, not a fixed value.
 *   4. Unknown firmware: gate says ask-first; route 1 behaves as in 3.
 *   5. Reader error (-1): vid_identify_ask -> VID_UNKNOWN, NOT_DELIVERED.
 *   6. Outcome (i): delivered window matching a table -> VID_01003001, FOUND.
 *   7. Outcome (ii): delivered bytes, no table match -> VID_UNKNOWN, UNSUPPORTED.
 *   8. Outcome (iii): success but nothing written -> VID_UNKNOWN, NOT_DELIVERED.
 *   9. Partial delivery (only the first 8 bytes of a window written): the
 *      probe must NOT accept the window, even when the bytes it got match the
 *      table (NOT_DELIVERED, never a false FOUND / false UNSUPPORTED).
 *  10. Two-read disagreement: the probe must NOT deliver; asking again once
 *      the code stabilises identifies the version.
 *
 * NOTE: patch_game() (src/viradio.c) is NOT compiled here.  This test proves
 * that, once patch_game sets vi_identify_route / vi_ask_pid the way tests 2-4
 * do (route = vi_ask_first() ? 1 : 0, vi_ask_pid = pid), the routing picks the
 * right reader with the right pid and the probe behaves as claimed.  The 30 s
 * retry loop and the notifications in patch_game are not covered.
 *
 * Build (host, Windows PowerShell):
 *   clang -std=c11 -Wall -Wextra -O2 -o vi_identify_test vi_identify_test.c version_id.c
 *   ./vi_identify_test
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

/* ---- stub for the PS5 kernel firmware query (provided by the SDK on target) ---- */
static uint32_t g_fw;
static uint32_t kernel_get_fw_version(void) { return g_fw; }

/* ---- storage for the externs declared in identify.h (defined in viradio.c on target) ---- */
int vi_identify_route = 0;
pid_t vi_ask_pid = 0;

/* ---- the real logic under test ---- */
#include "identify.h"
#include "version_id.h"

/* Base used for every identification call in this test. */
static const uint64_t TEST_BASE = 0x400000u;
static const pid_t TEST_PID = 4242;

/* ---- recording stubs for the two game-memory readers ----
   mdbg_copyout (ask route, SDK <ps5/mdbg.h>) records every pid it is given and
   delegates the copy to the scenario handler g_mdbg_handler.
   phys_rw (direct map, static in viradio.c) just counts calls and delivers 0x90. */
static int (*g_mdbg_handler)(uint64_t va, void *buf, size_t len);
static int mdbg_calls;
static pid_t mdbg_pids[128];
static int mdbg_pid_n;
static int phys_rw_calls;

int mdbg_copyout(pid_t pid, intptr_t addr, void *buf, size_t len) {
    mdbg_calls++;
    if (mdbg_pid_n < (int)(sizeof mdbg_pids / sizeof mdbg_pids[0])) mdbg_pids[mdbg_pid_n++] = pid;
    if (!g_mdbg_handler) return -1;
    return g_mdbg_handler((uint64_t)addr, buf, len);
}
static int phys_rw(uint64_t va, void *buf, size_t len, int wr) {
    (void)va; (void)wr;
    phys_rw_calls++;
    memset(buf, 0x90, len);
    return 0;
}

/* The real 01.003.001 windows, copied from version_id.c (WIN_01003001). */
static const struct { uint32_t rva; uint8_t bytes[16]; } TEST_WIN_01003001[] = {
    {0x421AF88, {0xe8, 0x53, 0xb5, 0xca, 0x04, 0xe8, 0x7e, 0x50, 0xde, 0xfb, 0x44, 0x89, 0xf7, 0x4c, 0x89, 0xfe}},
    {0x14CA532, {0x80, 0x3d, 0xe7, 0xb8, 0x1e, 0x0d, 0x00, 0x75, 0x16, 0x80, 0x3d, 0x70, 0xa8, 0x1a, 0x0d, 0x00}},
    {0x5D32E7A, {0x48, 0x8b, 0x05, 0xaf, 0xfc, 0x54, 0x06, 0x48, 0x85, 0xc0, 0x0f, 0x84, 0x35, 0x0a, 0x00, 0x00}},
};

/* Writes the matching 01.003.001 bytes for a window of that table, 0x90 otherwise. */
static void put_match(uint64_t va, void *buf, size_t len) {
    for (size_t i = 0; i < sizeof TEST_WIN_01003001 / sizeof TEST_WIN_01003001[0]; i++) {
        if (va == TEST_BASE + TEST_WIN_01003001[i].rva && len == sizeof TEST_WIN_01003001[i].bytes) {
            memcpy(buf, TEST_WIN_01003001[i].bytes, sizeof TEST_WIN_01003001[i].bytes);
            return;
        }
    }
    memset(buf, 0x90, len);
}

/* Scenario handlers (what the console's mdbg_copyout does on target). */
static int h_deliver_90(uint64_t va, void *buf, size_t len) {   /* delivered, matches no table */
    (void)va;
    memset(buf, 0x90, len);
    return 0;
}
static int h_match(uint64_t va, void *buf, size_t len) {        /* delivered 01.003.001 windows */
    put_match(va, buf, len);
    return 0;
}
static int h_empty(uint64_t va, void *buf, size_t len) {        /* "success", nothing written: locked */
    (void)va; (void)buf; (void)len;
    return 0;
}
static int h_refused(uint64_t va, void *buf, size_t len) {      /* console refuses the read */
    (void)va; (void)buf; (void)len;
    return -1;
}
/* Partial delivery: only the first 8 bytes of the 16-byte window are written
   (with the REAL table bytes when it is a table window); the tail stays at
   the probe's prefill.  A probe that accepted "at least one byte changed"
   would count this as delivered and then misread the missing tail. */
static int h_partial(uint64_t va, void *buf, size_t len) {
    uint8_t want[16];
    put_match(va, want, sizeof want);
    memcpy(buf, want, len < 8 ? len : 8);
    return 0;
}
/* First table window fully delivered, the second window only partially. */
static int h_partial_second(uint64_t va, void *buf, size_t len) {
    if (va == TEST_BASE + TEST_WIN_01003001[1].rva) return h_partial(va, buf, len);
    put_match(va, buf, len);
    return 0;
}
/* Two-read disagreement: the first read of each pair returns pattern X, the
   second returns pattern Y (both fully written, never equal). */
static int g_flap_calls;
static int h_disagree(uint64_t va, void *buf, size_t len) {
    (void)va;
    g_flap_calls++;
    memset(buf, (g_flap_calls & 1) ? 0x11 : 0x22, len);
    return 0;
}
/* Flaps for the first two looks (4 reads), then delivers the real windows. */
static int h_flap_then_match(uint64_t va, void *buf, size_t len) {
    g_flap_calls++;
    if (g_flap_calls <= 4) {
        memset(buf, (g_flap_calls & 1) ? 0x11 : 0x22, len);
        return 0;
    }
    return h_match(va, buf, len);
}

static int fails;
static void check(int cond, const char *what) {
    if (!cond) { printf("FAIL: %s\n", what); fails++; }
}
static void reset_counters(void) { mdbg_calls = 0; mdbg_pid_n = 0; phys_rw_calls = 0; }
static int all_mdbg_pids(pid_t p) {
    if (!mdbg_pid_n) return 0;
    for (int i = 0; i < mdbg_pid_n; i++) if (mdbg_pids[i] != p) return 0;
    return 1;
}

int main(void)
{
    /* ---- 1. vi_ask_first(): fw < 14.00 -> 0, fw >= 14.00 or unknown -> 1 ---- */
    g_fw = 0x13200000u; check(!vi_ask_first(), "13.20: no mdbg first");
    g_fw = 0x13600000u; check(!vi_ask_first(), "13.60: no mdbg first");
    g_fw = 0x14000000u; check( vi_ask_first(), "14.00: mdbg first");
    g_fw = 0x14230000u; check( vi_ask_first(), "14.23: mdbg first");
    g_fw = 0x14400000u; check( vi_ask_first(), "14.40: mdbg first");
    g_fw = 0x14420000u; check( vi_ask_first(), "14.42: mdbg first");
    g_fw = 0x00000000u; check( vi_ask_first(), "unknown (0): mdbg first");

    /* ---- 2. Route 0 (fw < 14.00): direct map via phys_rw, mdbg NOT called,
       the ask pid is ignored ---- */
    g_fw = 0x13200000u;
    vi_identify_route = 0;
    vi_ask_pid = TEST_PID;               /* patch_game sets it on every launch */
    g_mdbg_handler = h_deliver_90;
    reset_counters();
    {
        uint8_t b[16];
        int r = vi_game_read(TEST_BASE, b, sizeof b);
        check(r == 0, "route 0: vi_game_read succeeds");
        check(phys_rw_calls == 1, "route 0: vi_game_read used phys_rw");
        check(mdbg_calls == 0, "route 0: mdbg_copyout NOT called");
        check(b[0] == 0x90, "route 0: data came from phys_rw");
    }
    reset_counters();
    {
        int v = vid_identify(TEST_BASE, vi_game_read);
        check(v == VID_UNKNOWN, "route 0: vid_identify via vi_game_read (0x90 bytes) -> VID_UNKNOWN");
        check(phys_rw_calls > 0, "route 0: vid_identify read game code via phys_rw");
        check(mdbg_calls == 0, "route 0: vid_identify never called mdbg_copyout");
    }

    /* ---- 3. Route 1 (fw >= 14.00): mdbg_copyout with vi_ask_pid, phys_rw NOT called ---- */
    g_fw = 0x14000000u;
    check(vi_ask_first(), "14.00 gate: mdbg first");
    vi_identify_route = 1;
    vi_ask_pid = TEST_PID;
    g_mdbg_handler = h_deliver_90;
    reset_counters();
    {
        uint8_t b[16];
        int r = vi_game_read(TEST_BASE, b, sizeof b);
        check(r == 0, "route 1: vi_game_read succeeds");
        check(mdbg_calls == 1, "route 1: vi_game_read used mdbg_copyout");
        check(phys_rw_calls == 0, "route 1: phys_rw NOT called");
        check(mdbg_pid_n == 1 && mdbg_pids[0] == TEST_PID, "route 1: mdbg_copyout got vi_ask_pid");
        check(b[0] == 0x90, "route 1: data came from mdbg_copyout");
    }
    /* The pid passed to mdbg is the CURRENT vi_ask_pid (the one patch_game sets). */
    vi_ask_pid = 777;
    reset_counters();
    {
        uint8_t b[16];
        int r = vi_game_read(TEST_BASE, b, sizeof b);
        check(r == 0 && mdbg_calls == 1 && phys_rw_calls == 0, "route 1: second read via mdbg only");
        check(mdbg_pid_n == 1 && mdbg_pids[0] == 777, "route 1: pid follows vi_ask_pid (777)");
    }

    /* ---- 4. Unknown firmware: gate says ask-first, so patch_game picks route 1 ---- */
    g_fw = 0x00000000u;
    check(vi_ask_first(), "unknown gate: mdbg first");
    vi_identify_route = vi_ask_first() ? 1 : 0;
    vi_ask_pid = TEST_PID;
    g_mdbg_handler = h_deliver_90;
    reset_counters();
    {
        uint8_t b[16];
        int r = vi_game_read(TEST_BASE, b, sizeof b);
        check(r == 0, "unknown fw: vi_game_read succeeds");
        check(mdbg_calls == 1 && phys_rw_calls == 0, "unknown fw: mdbg called, phys_rw NOT called");
        check(all_mdbg_pids(TEST_PID), "unknown fw: mdbg got vi_ask_pid");
    }

    /* ---- 5. Reader error (-1): NOT_DELIVERED, mdbg asked, phys_rw never touched ---- */
    g_fw = 0x14000000u;
    vi_identify_route = 1;
    vi_ask_pid = TEST_PID;
    g_mdbg_handler = h_refused;
    reset_counters();
    {
        struct vid_probe p;
        memset(&p, 0, sizeof p);
        int v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
        check(v == VID_UNKNOWN, "reader error: vid_identify_ask returns VID_UNKNOWN");
        check(p.outcome == VID_OUTCOME_NOT_DELIVERED, "reader error: outcome NOT_DELIVERED");
        check(p.nread == 0, "reader error: no window counted as read");
        check(mdbg_calls > 0, "reader error: mdbg_copyout was asked");
        check(all_mdbg_pids(TEST_PID), "reader error: mdbg got vi_ask_pid");
        check(phys_rw_calls == 0, "reader error: phys_rw never touched game code");
    }

    /* ---- 6. Outcome (i): a delivered window matching a supported table ---- */
    g_mdbg_handler = h_match;
    reset_counters();
    {
        struct vid_probe p;
        memset(&p, 0, sizeof p);
        int v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
        check(v == VID_01003001, "outcome (i): identified as 01.003.001");
        check(p.outcome == VID_OUTCOME_FOUND, "outcome (i): outcome FOUND");
        check(p.nread == 3 && p.ntotal == 6, "outcome (i): 3 windows read, 6 in the candidate tables");
        check(mdbg_calls == 6, "outcome (i): each window asked twice (double-fill probe)");
        check(all_mdbg_pids(TEST_PID), "outcome (i): every mdbg read used vi_ask_pid");
        check(phys_rw_calls == 0, "outcome (i): phys_rw never touched game code");
    }

    /* ---- 7. Outcome (ii): windows delivered (non-matching bytes), no table matches
       -> definitive unsupported version, NOT "locked code" ---- */
    g_mdbg_handler = h_deliver_90;
    reset_counters();
    {
        struct vid_probe p;
        memset(&p, 0, sizeof p);
        int v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
        check(v == VID_UNKNOWN, "outcome (ii): VID_UNKNOWN");
        check(p.outcome == VID_OUTCOME_UNSUPPORTED, "outcome (ii): outcome UNSUPPORTED (definitive)");
        check(p.nread == 6 && p.ntotal == 6, "outcome (ii): all 6 windows of both tables were delivered");
        check(mdbg_calls == 12, "outcome (ii): 6 windows x 2 probe reads");
        check(phys_rw_calls == 0, "outcome (ii): phys_rw never touched game code");
    }
    /* vid_identify (direct-map logic) still collapses this to VID_UNKNOWN, as today */
    reset_counters();
    check(vid_identify(TEST_BASE, vi_game_read) == VID_UNKNOWN, "vid_identify unchanged: mismatch -> VID_UNKNOWN");
    check(phys_rw_calls == 0, "vid_identify on route 1: phys_rw never touched game code");

    /* ---- 8. Outcome (iii): reader returns success but writes nothing (locked code):
       the double-fill probe must notice, since mdbg_copyout's return value cannot ---- */
    g_mdbg_handler = h_empty;
    reset_counters();
    {
        struct vid_probe p;
        memset(&p, 0, sizeof p);
        int v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
        check(v == VID_UNKNOWN, "outcome (iii): VID_UNKNOWN");
        check(p.outcome == VID_OUTCOME_NOT_DELIVERED, "outcome (iii): outcome NOT_DELIVERED");
        check(p.nread == 0, "outcome (iii): no window counted as read");
        check(mdbg_calls > 0, "outcome (iii): the console was asked");
        check(phys_rw_calls == 0, "outcome (iii): phys_rw never touched game code");
    }

    /* ---- 9. Partial delivery: only the first 8 bytes of a 16-byte window are
       written.  The tail stays at the probe's two different prefills, so the
       probe must reject the window: NOT_DELIVERED, never a FOUND from the
       matching prefix and never a false "definitive UNSUPPORTED". ---- */
    g_mdbg_handler = h_partial;
    reset_counters();
    {
        struct vid_probe p;
        memset(&p, 0, sizeof p);
        int v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
        check(v == VID_UNKNOWN, "partial window: VID_UNKNOWN");
        check(p.outcome == VID_OUTCOME_NOT_DELIVERED, "partial window: NOT_DELIVERED (not FOUND/UNSUPPORTED)");
        check(p.nread == 0, "partial window: no window counted as delivered");
        check(mdbg_calls == 2, "partial window: 2 probe reads then rejected");
        check(phys_rw_calls == 0, "partial window: phys_rw never touched game code");
    }
    /* First window fully delivered, second only partially: the full one counts,
       the partial one stops the table with NOT_DELIVERED. */
    g_mdbg_handler = h_partial_second;
    reset_counters();
    {
        struct vid_probe p;
        memset(&p, 0, sizeof p);
        int v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
        check(v == VID_UNKNOWN, "partial 2nd window: VID_UNKNOWN");
        check(p.outcome == VID_OUTCOME_NOT_DELIVERED, "partial 2nd window: NOT_DELIVERED");
        check(p.nread == 1, "partial 2nd window: only the fully delivered window counted");
        check(mdbg_calls == 4, "partial 2nd window: 2 windows x 2 probe reads");
        check(phys_rw_calls == 0, "partial 2nd window: phys_rw never touched game code");
    }

    /* ---- 10. Two-read disagreement: first read returns X, second returns Y.
       The probe must NOT deliver; the caller keeps asking. ---- */
    g_flap_calls = 0;
    g_mdbg_handler = h_disagree;
    reset_counters();
    {
        struct vid_probe p;
        memset(&p, 0, sizeof p);
        int v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
        check(v == VID_UNKNOWN, "disagree: VID_UNKNOWN");
        check(p.outcome == VID_OUTCOME_NOT_DELIVERED, "disagree: NOT_DELIVERED (ask again)");
        check(p.nread == 0, "disagree: no window counted as delivered");
        check(mdbg_calls == 2, "disagree: first window rejected after its two reads");
        check(phys_rw_calls == 0, "disagree: phys_rw never touched game code");
    }
    /* Asking again: the first two looks disagree, the third is stable -> FOUND. */
    g_flap_calls = 0;
    g_mdbg_handler = h_flap_then_match;
    reset_counters();
    {
        struct vid_probe p;
        int looks = 0, v = VID_UNKNOWN;
        do {
            memset(&p, 0, sizeof p);
            v = vid_identify_ask(TEST_BASE, vi_game_read, &p);
            looks++;
        } while (v == VID_UNKNOWN && p.outcome == VID_OUTCOME_NOT_DELIVERED && looks < 10);
        check(looks == 3, "disagree then stable: identified on the 3rd look");
        check(v == VID_01003001, "disagree then stable: VID_01003001");
        check(p.outcome == VID_OUTCOME_FOUND, "disagree then stable: outcome FOUND");
        check(phys_rw_calls == 0, "disagree then stable: phys_rw never touched game code");
    }

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("PASS: vi-radio firmware gate (identify.h) + route/pid + vid_identify_ask outcomes\n");
    return 0;
}
