/* SPDX-License-Identifier: GPL-3.0-or-later */
/* VI-Radio Block Mapper (R1): maps our own 256 KB RWX block without ptrace.
 * Re-implements the Radio 305 mechanism (GPL-3.0-or-later, ZackBeal/radio305-ps5). */
#pragma once
#include <stdint.h>
#include <sys/types.h>
#include <time.h>
#include <sys/mman.h>

/* Our own block tag: "VRBLOCK1" + the block's own address (at block+0x3F000).
 * This replaces the old page-walk presence check with a verifiable marker. */
#define BM_TAG       "VRBLOCK1"
#define BM_TAG_OFF   0x3F000u

/* Block size and slot bases (Radio 305 style: alignUp(bssEnd,0x40000)+0x80000+i*0x40000).
 * For bss_end 0xE7C54E8 -> 0xE880000, 0xE8C0000, 0xE900000, 0xE940000. */
#define BM_SLOT_SZ   0x40000u
#define BM_NUM_SLOTS 4
#define BM_BASE_0    0xE880000u
#define BM_BASE_1    0xE8C0000u
#define BM_BASE_2    0xE900000u
#define BM_BASE_3    0xE940000u

/* Candidate bootstrap windows (256 B each, must be all-zero before use).
 * Order per Radio 305 native_sink.hpp gapFor/resolve:
 *   1) 6 shared bss-tail windows at offsets from alignUp(bssEnd,0x100) (bss_end=0xE7C54E8 -> alignUp=0xE7C5500):
 *      {0x800,0x600,0xA00,0x300,0x1B00,0x1D00} -> 0xE7C5D00, 0xE7C5B00, 0xE7C5F00, 0xE7C5800, 0xE7D0000, 0xE7D0200
 *      These are shared (sharedGaps=6): once one is seen taken, remaining shared are tried LAST.
 *   2) 8 RELRO fallback windows (enabled ONLY for audited image bss_end=0xE7C54E8 AND
 *      GOT mprotect=0xA3EA9A8 / __error=0xA3EA5F0 match):
 *      0xA3EDC40, 0xA3EDE80, 0xA3EE450, 0xA3EE5C0, 0xA3EEC00, 0xA3EEEC0, 0xA3EF240, 0xA3EE040
 *   3) Remaining shared bss-tail windows (those not tried in step 1). */

/* bss_end for the audited 01.002.001 image. */
#define BM_BSS_END   0xE7C54E8u  // caves:ignore

/* GOT addresses that must match for RELRO fallbacks to be enabled. */
#define BM_GOT_MPROTECT 0xA3EA9A8u
#define BM_GOT_ERROR    0xA3EA5F0u

/* Bootstrap window size. */
#define BM_WINDOW_SZ 256

/* Bootstrap data layout inside the window (at +0xC0, like Radio 305 boot.s):
 *   +0xC0: u32 flag       (0=free, 1=running, 2=done)
 *   +0xC4: u32 err        (errno from mmap)
 *   +0xC8: u64 result     (mmap return value)
 *   +0xD0: u64 old        (original vtable slot 0 / entry point)
 *   +0xD8: u64 fn_mmap    (libkernel mmap)
 *   +0xE0: u64 fn_error   (libkernel __error)
 *   +0xE8: u64 blk        (target block base)
 *   +0xF0: u64 size       (target block size = 0x40000) */
#define BM_OFF_FLAG     0xC0
#define BM_OFF_ERR      0xC4
#define BM_OFF_RESULT   0xC8
#define BM_OFF_OLD      0xD0
#define BM_OFF_FN_MMAP  0xD8
#define BM_OFF_FN_ERROR 0xE0
#define BM_OFF_BLK      0xE8
#define BM_OFF_SIZE     0xF0

/* Per-slot candidate bootstrap windows. */
struct bm_gap {
    uint64_t addr;      /* window address (256 B) */
    int      shared;    /* 1 = shared bss-tail window */
};

/* Block specification: candidate slots + bootstrap windows + verification data. */
struct BlockSpec {
    uint64_t base;                 /* eboot base (0x400000 for 01.002.001) */
    uint64_t slots[BM_NUM_SLOTS];
    int      nslots;

    /* Bootstrap window candidates (filled by bm_init_spec). */
    struct bm_gap gaps[6 + 8 + 6]; /* 6 shared + 8 RELRO + 6 remaining shared = 20 max */
    int      ngaps;
    int      shared_seen_taken;    /* set when a shared window is found non-zero */

    /* Audited-image gate for RELRO windows (absolute addresses). */
    uint64_t bss_end;
    uint64_t got_mprotect;
    uint64_t got_error;

    /* Game process handle + libkernel handles (resolved at map time). */
    pid_t    pid;
    uint64_t mmap_fn;
    uint64_t mprotect_fn;
    uint64_t error_fn;
};

/* Initialise a BlockSpec for the audited 01.002.001 image.
 * Resolves libkernel mmap/mprotect/__error and verifies GOT cross-check. */
int bm_init_spec(struct BlockSpec *spec, pid_t pid, uint64_t base);

/* Check if a mapped block at 'blk' is ours (tag + address at block+0x3F000). */
int bm_is_ours(uint64_t blk);

/* Map our block: find a free bootstrap window, write bootstrap + data, do the
 * live slot-0 swap, wait for completion, read result. Returns 0 on success,
 * sets spec->slots[0] to the mapped block base (also spec->slots[1..3] for
 * the other candidates), and returns the block base via *out_blk. */
int bm_map(struct BlockSpec *spec, uint64_t *out_blk);

/* Map at a specific slot base (used when reusing an existing block). */
int bm_map_at(struct BlockSpec *spec, uint64_t blk, uint64_t *out_blk);

/* Clean up a bootstrap window after use (zero it, restore protection). */
void bm_cleanup_window(uint64_t window);

/* Set a region RWX, retrying with a short doubling backoff (LEE's own_protect recipe).
   Returns 0 on success, -1 if it never took. */
int bm_protect_rwx(pid_t pid, uint64_t addr, uint64_t len);
