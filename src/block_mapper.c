/* SPDX-License-Identifier: GPL-3.0-or-later */
/* VI-Radio Block Mapper (R1): maps our own 256 KB RWX block without ptrace.
 * Re-implements the Radio 305 mechanism (GPL-3.0-or-later, ZackBeal/radio305-ps5). */
#include "block_mapper.h"
#include "common.h"
#include "own_bootstrap.h"
#include "ver_table.h"   /* g_ver: per-version values via accessors (BM_BSS_END, BM_VT_RVA, got_crosscheck) */
#include "bindings_common.h" /* BM_BASE_*, BM_NUM_SLOTS, BM_SLOT_SZ, BM_GOT_MPROTECT, BM_GOT_ERROR, BM_TAG_OFF: identical across versions */
#include <ps5/kernel.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <time.h>

/* Set a region RWX, retrying with a short doubling backoff (Leonida Enhanced Edition's own_protect
   recipe: 20/40/80/160/320 ms). Returns 0 on success, -1 if it never took. */
int bm_protect_rwx(pid_t pid, uint64_t addr, uint64_t len) {
    for (int i = 0, wait = 20; i < 5; i++, wait *= 2) {
        if (!kernel_mprotect(pid, (intptr_t)addr, len, PROT_READ | PROT_WRITE | PROT_EXEC)) return 0;
        blg("Block mapper: mprotect RWX at %llx rc!=0 (try %d)", (unsigned long long)addr, i + 1);
        if (i < 4) usleep((useconds_t)wait * 1000);
    }
    return -1;
}

/* Check if a 256-byte window is all zeros. */
static int bm_window_free(uint64_t window) {
    unsigned char buf[BM_WINDOW_SZ];
    if (phys_rw(window, buf, BM_WINDOW_SZ, 0)) return 0;
    for (int i = 0; i < BM_WINDOW_SZ; i++) if (buf[i]) return 0;
    return 1;
}

/* Write the bootstrap image and its in-window data. */
static int bm_write_bootstrap(uint64_t window, uint64_t blk, uint64_t mmap_fn, uint64_t error_fn, uint64_t old) {
    unsigned char buf[BM_WINDOW_SZ];
    memset(buf, 0, BM_WINDOW_SZ);

    /* Copy the bootstrap code (first 0xC0 bytes). */
    unsigned int code_len = BM_BOOTSTRAP_LEN < 0xC0 ? BM_BOOTSTRAP_LEN : 0xC0;
    memcpy(buf, BM_BOOTSTRAP, code_len);

    /* Write in-window data at +0xC0. */
    uint32_t flag = 0;
    uint32_t err = 0;
    uint64_t result = 0;
    uint64_t size = BM_SLOT_SZ;

    memcpy(buf + BM_OFF_FLAG,     &flag,       4);
    memcpy(buf + BM_OFF_ERR,      &err,        4);
    memcpy(buf + BM_OFF_RESULT,   &result,     8);
    memcpy(buf + BM_OFF_OLD,      &old,        8);
    memcpy(buf + BM_OFF_FN_MMAP,  &mmap_fn,    8);
    memcpy(buf + BM_OFF_FN_ERROR, &error_fn,   8);
    memcpy(buf + BM_OFF_BLK,      &blk,        8);
    memcpy(buf + BM_OFF_SIZE,     &size,       8);

    /* Verify the bootstrap fits (must be <= 256 B and 0x100-clean). */
    if (BM_BOOTSTRAP_LEN > BM_WINDOW_SZ) {
        blg("Block mapper: bootstrap %u B exceeds window %u B", BM_BOOTSTRAP_LEN, BM_WINDOW_SZ);
        return -1;
    }

    if (phys_rw(window, buf, BM_WINDOW_SZ, 1)) {
        blg("Block mapper: failed to write bootstrap window at %llx", (unsigned long long)window);
        return -1;
    }
    return 0;
}

/* Read result from a completed bootstrap window. */
static int bm_read_result(uint64_t window, uint64_t *result, uint32_t *err) {
    uint32_t flag = 0;
    if (phys_rw(window + BM_OFF_FLAG, &flag, 4, 0)) return -1;
    if (flag != 2) return -1; /* not done */
    if (phys_rw(window + BM_OFF_RESULT, result, 8, 0)) return -1;
    if (phys_rw(window + BM_OFF_ERR, err, 4, 0)) return -1;
    return 0;
}

/* Zero the bootstrap window and restore its protection (best effort). */
void bm_cleanup_window(uint64_t window) {
    unsigned char zeros[BM_WINDOW_SZ];
    memset(zeros, 0, BM_WINDOW_SZ);
    phys_rw(window, zeros, BM_WINDOW_SZ, 1);
    /* Protection restore is best-effort; the window is in bss/RELRO which is RW anyway. */
}

/* Do the live 8-byte slot-0 swap: write our bootstrap address to the wave player vtable,
 * wait for flag==2, then restore the original entry if it still holds our bootstrap. */
static int bm_do_slot_swap(struct BlockSpec *spec, uint64_t window, uint64_t vt_addr, uint64_t old_entry) {
    uint64_t bootstrap_entry = window; /* the bootstrap code starts at window+0 */
    uint32_t flag = 0;
    int64_t t0 = 0;
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    t0 = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;

    /* One live swap: write our bootstrap entry. */
    if (phys_rw(vt_addr, &bootstrap_entry, 8, 1)) {
        blg("Block mapper: failed to write vtable slot 0 at %llx", (unsigned long long)vt_addr);
        return -1;
    }

    /* Wait up to 5 seconds for flag==2. */
    while (1) {
        clock_gettime(CLOCK_MONOTONIC, &ts);
        int64_t now = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
        if (now - t0 > 5000) {
            blg("Block mapper: timeout waiting for bootstrap (flag=%u)", flag);
            /* Restore slot on timeout. */
            phys_rw(vt_addr, &old_entry, 8, 1);
            return -1;
        }
        if (!phys_rw(window + BM_OFF_FLAG, &flag, 4, 0) && flag == 2) break;
        usleep(10000); /* 10 ms */
    }

    /* Bootstrap done. Restore slot ONLY if it still holds our bootstrap. */
    uint64_t current = 0;
    if (!phys_rw(vt_addr, &current, 8, 0) && current == bootstrap_entry) {
        phys_rw(vt_addr, &old_entry, 8, 1);
    }
    return 0;
}

/* Resolve libkernel mmap/mprotect/__error and verify GOT cross-check. */
static int bm_resolve_kfuncs(struct BlockSpec *spec) {
    static const char *const kl[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    uint32_t h = 0;

    for (int i = 0; i < 3 && !spec->mmap_fn; i++) {
        if (!kernel_dynlib_handle(spec->pid, kl[i], &h) && h) {
            spec->mmap_fn = (uint64_t)kernel_dynlib_dlsym(spec->pid, h, "mmap");
        }
    }
    for (int i = 0; i < 3 && !spec->mprotect_fn; i++) {
        if (!kernel_dynlib_handle(spec->pid, kl[i], &h) && h) {
            spec->mprotect_fn = (uint64_t)kernel_dynlib_dlsym(spec->pid, h, "mprotect");
        }
    }
    for (int i = 0; i < 3 && !spec->error_fn; i++) {
        if (!kernel_dynlib_handle(spec->pid, kl[i], &h) && h) {
            spec->error_fn = (uint64_t)kernel_dynlib_dlsym(spec->pid, h, "__error");
        }
    }

    if (!spec->mmap_fn || !spec->mprotect_fn || !spec->error_fn) {
        blg("Block mapper: failed to resolve libkernel mmap/mprotect/__error");
        return -1;
    }

    /* GOT cross-check: verify the game's own GOT entries match our resolved addresses.
     * Runtime switch: enabled only when g_ver->got_crosscheck == 1 (01.002.001) and bss_end matches
     * g_ver->bm_bss_end. 01.003.001 (got_crosscheck == 0): its GOT slots are unlocated (stale 01.002
     * placeholders), so the dlsym-resolved libkernel pointers are authoritative and no GOT override happens. */
    if (g_ver && g_ver->got_crosscheck) {
        if (spec->bss_end == spec->base + BM_BSS_END) {
            uint64_t got_mprotect = 0, got_error = 0;
            if (!phys_rw(spec->got_mprotect, &got_mprotect, 8, 0) &&
                !phys_rw(spec->got_error, &got_error, 8, 0)) {
                /* Log all values for diagnostics. */
                blg("Block mapper: GOT cross-check (mprotect dlsym=%llx got=%llx, __error dlsym=%llx got=%llx, mmap dlsym=%llx)",
                   (unsigned long long)spec->mprotect_fn, (unsigned long long)got_mprotect,
                   (unsigned long long)spec->error_fn, (unsigned long long)got_error,
                   (unsigned long long)spec->mmap_fn);

                /* Trust the GOT for mprotect and __error (authoritative). */
                if (got_mprotect != spec->mprotect_fn) {
                    blg("Block mapper: mprotect dlsym/GOT mismatch, using GOT value %llx", (unsigned long long)got_mprotect);
                    spec->mprotect_fn = got_mprotect;
                }
                if (got_error != spec->error_fn) {
                    blg("Block mapper: __error dlsym/GOT mismatch, using GOT value %llx", (unsigned long long)got_error);
                    spec->error_fn = got_error;
                }
                /* __error match is our handle-sanity assertion; if it mismatches we still proceed with GOT value. */
            }
        }
    }
    return 0;
}

/* Initialise BlockSpec with candidate slots and bootstrap windows. */
int bm_init_spec(struct BlockSpec *spec, pid_t pid, uint64_t base) {
    if (base == 0) {
        blg("Block mapper: base is zero (hard error)");
        return -1;
    }
    memset(spec, 0, sizeof(*spec));
    spec->base = base;
    spec->pid = pid;

    /* Candidate slot bases (Radio 305 style) - convert to absolute. */
    spec->slots[0] = base + BM_BASE_0;
    spec->slots[1] = base + BM_BASE_1;
    spec->slots[2] = base + BM_BASE_2;
    spec->slots[3] = base + BM_BASE_3;
    spec->nslots = BM_NUM_SLOTS;

    /* Audited-image gate values - convert to absolute. */
    spec->bss_end = base + BM_BSS_END;
    spec->got_mprotect = base + BM_GOT_MPROTECT;
    spec->got_error = base + BM_GOT_ERROR;

    /* Resolve kernel functions + GOT cross-check. */
    if (bm_resolve_kfuncs(spec)) return -1;

    /* Build bootstrap window candidates (absolute addresses). */
    uint64_t bss_align = (spec->bss_end + 0xFF) & ~0xFFull; /* alignUp(bssEnd, 0x100) */

    /* 6 shared bss-tail windows (offsets from bss_align). */
    static const uint32_t shared_offsets[6] = { 0x800, 0x600, 0xA00, 0x300, 0x1B00, 0x1D00 };
    for (int i = 0; i < 6; i++) {
        spec->gaps[spec->ngaps].addr = bss_align + shared_offsets[i];
        spec->gaps[spec->ngaps].shared = 1;
        spec->ngaps++;
    }

    /* 8 RELRO fallback windows (only for audited image).
     * Runtime switch: added only when g_ver->got_crosscheck == 1 (01.002.001) and bss_end matches
     * g_ver->bm_bss_end. 01.003.001 (got_crosscheck == 0): only the 6 bss-tail shared windows derived
     * from its own BM_BSS_END are valid (these hardcoded RELRO RVAs belong to 01.002). */
    if (g_ver && g_ver->got_crosscheck) {
        static const uint64_t relro_windows[8] = {
            0xA3EDC40, 0xA3EDE80, 0xA3EE450, 0xA3EE5C0,
            0xA3EEC00, 0xA3EEEC0, 0xA3EF240, 0xA3EE040
        };
        if (spec->bss_end == base + BM_BSS_END) {
            for (int i = 0; i < 8; i++) {
                spec->gaps[spec->ngaps].addr = base + relro_windows[i];
                spec->gaps[spec->ngaps].shared = 0; /* RELRO = not shared */
                spec->ngaps++;
            }
        }
    }

    /* Remaining shared windows (tried last) - same as first 6 but marked for late retry.
     * We don't duplicate them; the logic in bm_map handles "shared_seen_taken" to defer. */
    return 0;
}

/* Check if a block at 'blk' is ours via the tag at block+0x3F000. */
int bm_is_ours(uint64_t blk) {
    char tag[16];
    uint64_t addr = 0;
    if (phys_rw(blk + BM_TAG_OFF, tag, 8, 0)) return 0;
    if (memcmp(tag, BM_TAG, 8) != 0) return 0;
    if (phys_rw(blk + BM_TAG_OFF + 8, &addr, 8, 0)) return 0;
    return addr == blk;
}

/* Map at a specific slot base (reuse existing block). */
int bm_map_at(struct BlockSpec *spec, uint64_t blk, uint64_t *out_blk) {
    if (!bm_is_ours(blk)) {
        blg("Block mapper: block at %llx is not ours (tag mismatch)", (unsigned long long)blk);
        return -1;
    }
    blg("Block mapper: reusing existing block at %llx", (unsigned long long)blk);
    /* Ensure block is RWX for our caves. */
    if (bm_protect_rwx(spec->pid, blk, BM_SLOT_SZ)) { blg("Block mapper: block %llx not RWX", (unsigned long long)blk); return -1; }
    blg("Block mapper: block %llx set RWX", (unsigned long long)blk);
    *out_blk = blk;
    return 0;
}

/* Main mapping function: try each slot, find a free bootstrap window, execute bootstrap. */
int bm_map(struct BlockSpec *spec, uint64_t *out_blk) {
    /* Wave player vtable address (RI_VT from viradio.c) - slot 0 entry point. */
    const uint64_t vt_rva = BM_VT_RVA;
    uint64_t vt_abs = 0;
    uint64_t old_entry = 0;

    /* Use the base stored in the spec (set by bm_init_spec). */
    if (spec->base == 0) {
        blg("Block mapper: spec base is zero (hard error)");
        return -1;
    }
    vt_abs = spec->base + vt_rva;

    /* Read original vtable slot 0. */
    if (phys_rw(vt_abs, &old_entry, 8, 0)) {
        blg("Block mapper: failed to read vtable slot 0 at %llx", (unsigned long long)vt_abs);
        return -1;
    }
    blg("Block mapper: original vtable slot 0 = %llx", (unsigned long long)old_entry);

    /* Try each slot base. */
    for (int si = 0; si < spec->nslots; si++) {
        uint64_t blk = spec->slots[si];
        blg("Block mapper: trying slot %d at %llx", si, (unsigned long long)blk);

        /* Check if already ours. */
        if (bm_is_ours(blk)) {
            blg("Block mapper: slot %d already ours at %llx", si, (unsigned long long)blk);
            *out_blk = blk;
            return 0;
        }

        /* Try bootstrap windows in order: shared first, then RELRO, then remaining shared. */
        int shared_deferred[6] = {0};
        int ndeferred = 0;

        for (int gi = 0; gi < spec->ngaps; gi++) {
            struct bm_gap *gap = &spec->gaps[gi];
            uint64_t window = gap->addr;

            /* If this is a shared window and we've seen one taken, defer it. */
            if (gap->shared && spec->shared_seen_taken) {
                if (ndeferred < 6) shared_deferred[ndeferred++] = gi;
                continue;
            }

            /* Check if window is free (all zeros). */
            if (!bm_window_free(window)) {
                blg("Block mapper: window %llx not free (non-zero)", (unsigned long long)window);
                if (gap->shared) spec->shared_seen_taken = 1;
                continue;
            }

            blg("Block mapper: using bootstrap window %llx (shared=%d)", (unsigned long long)window, gap->shared);

            /* Make window RWX (mprotect via kernel). */
            if (kernel_mprotect(spec->pid, (intptr_t)window, BM_WINDOW_SZ, PROT_READ | PROT_WRITE | PROT_EXEC)) {
                blg("Block mapper: mprotect RWX failed on window %llx", (unsigned long long)window);
                if (gap->shared) spec->shared_seen_taken = 1;
                continue;
            }

            /* Write bootstrap image + data. */
            if (bm_write_bootstrap(window, blk, spec->mmap_fn, spec->error_fn, old_entry)) {
                blg("Block mapper: failed to write bootstrap at %llx", (unsigned long long)window);
                if (gap->shared) spec->shared_seen_taken = 1;
                continue;
            }

            /* Do the live slot-0 swap and wait. */
            if (bm_do_slot_swap(spec, window, vt_abs, old_entry)) {
                blg("Block mapper: slot swap failed for window %llx", (unsigned long long)window);
                bm_cleanup_window(window);
                if (gap->shared) spec->shared_seen_taken = 1;
                continue;
            }

            /* Read result. */
            uint64_t result = 0;
            uint32_t err = 0;
            if (bm_read_result(window, &result, &err)) {
                blg("Block mapper: failed to read result from window %llx", (unsigned long long)window);
                bm_cleanup_window(window);
                if (gap->shared) spec->shared_seen_taken = 1;
                continue;
            }

            blg("Block mapper: bootstrap done, mmap result = %llx, errno = %u", (unsigned long long)result, err);

            /* Clean up window. */
            bm_cleanup_window(window);

            if (result != blk) {
                blg("Block mapper: mmap gave %llx, wanted %llx (MAP_EXCL refused)", (unsigned long long)result, (unsigned long long)blk);
                if (gap->shared) spec->shared_seen_taken = 1;
                continue; /* try next slot */
            }

            /* Success! Write our tag at block+0x3F000. */
            char tag[16];
            memcpy(tag, BM_TAG, 8);
            memcpy(tag + 8, &blk, 8);
            if (phys_rw(blk + BM_TAG_OFF, tag, 16, 1)) {
                blg("Block mapper: failed to write tag at block %llx", (unsigned long long)blk);
            }

            /* Touch every page so phys_rw finds them (like own_ensure). */
            static unsigned char page[0x4000];
            memset(page, 0, sizeof page);
            int wr = 0;
            for (uint64_t o = 0; o < BM_SLOT_SZ; o += sizeof page) {
                wr |= kernel_proc_copyin(spec->pid, page, (intptr_t)(blk + o), sizeof page);
            }
            if (wr) {
                blg("Block mapper: page touch failed for block %llx", (unsigned long long)blk);
            }

            /* Set block RWX so our caves can execute (bootstrap mapped RW only). */
            if (bm_protect_rwx(spec->pid, blk, BM_SLOT_SZ)) {
                blg("Block mapper: block %llx could not be made RWX: not usable", (unsigned long long)blk);
                return -1;
            }
            blg("Block mapper: block %llx set RWX", (unsigned long long)blk);

            *out_blk = blk;
            return 0;
        }

        /* Retry deferred shared windows. */
        for (int di = 0; di < ndeferred; di++) {
            int gi = shared_deferred[di];
            struct bm_gap *gap = &spec->gaps[gi];
            uint64_t window = gap->addr;

            if (!bm_window_free(window)) continue;

            blg("Block mapper: retrying deferred shared window %llx", (unsigned long long)window);

            if (kernel_mprotect(spec->pid, (intptr_t)window, BM_WINDOW_SZ, PROT_READ | PROT_WRITE | PROT_EXEC)) continue;
            if (bm_write_bootstrap(window, blk, spec->mmap_fn, spec->error_fn, old_entry)) continue;
            if (bm_do_slot_swap(spec, window, vt_abs, old_entry)) { bm_cleanup_window(window); continue; }

            uint64_t result = 0;
            uint32_t err = 0;
            if (bm_read_result(window, &result, &err)) { bm_cleanup_window(window); continue; }
            bm_cleanup_window(window);

            if (result != blk) continue;

            char tag[16];
            memcpy(tag, BM_TAG, 8);
            memcpy(tag + 8, &blk, 8);
            phys_rw(blk + BM_TAG_OFF, tag, 16, 1);

            static unsigned char page[0x4000];
            memset(page, 0, sizeof page);
            int wr = 0;
            for (uint64_t o = 0; o < BM_SLOT_SZ; o += sizeof page) wr |= kernel_proc_copyin(spec->pid, page, (intptr_t)(blk + o), sizeof page);

            /* Set block RWX so our caves can execute (bootstrap mapped RW only). */
            if (bm_protect_rwx(spec->pid, blk, BM_SLOT_SZ)) {
                blg("Block mapper: block %llx could not be made RWX: not usable", (unsigned long long)blk);
                return -1;
            }
            blg("Block mapper: block %llx set RWX", (unsigned long long)blk);

            *out_blk = blk;
            return 0;
        }
    }

    blg("Block mapper: all slots and windows exhausted");
    return -1;
}
