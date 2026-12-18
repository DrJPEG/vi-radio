/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * text_store - Swiss-table text object lookup for GTA VI radio.
 * See text_store.h for the public API.
 */

#include "text_store.h"

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>

/* RVAs (module-relative; read VA = base + rva) */
#define TS_RVA_POOL      0xE76B238u  /* u64 ptr */
#define TS_RVA_STRIDE    0xE76B240u  /* u32 */
#define TS_RVA_COUNT     0xE76B244u  /* u32 */
#define TS_RVA_BITMAP    0xE76B258u  /* u64 ptr */
#define TS_RVA_VTABLE    0xA3B7D20u  /* text-object vtable */

#define TS_MAX_COUNT     0x100000u
#define TS_MAX_STRIDE    0x1000u
#define TS_MAX_GROUPS    0x10000u
#define TS_GROUP_SLOTS   16u        /* ctrl bytes per group == slots per group (game: vmovdqu) */
#define TS_GROUP_BYTES   0x110u     /* game: imul rdi, rcx, 0x110 - groups is an INLINE array
                                       of 0x110-byte structs (16 ctrl + 16 * 16 B slots),
                                       NOT an array of pointers to groups */
#define TS_SLOT_BYTES    16u        /* slot record: u32 hash @+0, pad, u64 obj @+8
                                       (game: hash at group+0x10+i*16, obj at group+0x18+i*16) */
#define TS_GROUP_PROBE_MAX 16u      /* bound on the game's unbounded zero-group probe walk */
#define TS_CTRL_EMPTY    0x80u      /* the byte the game's give-up test detects: the sequence
                                      vpsignb xmm1,xmm1,xmm1 / vpmovmskb / test / jne makes
                                      the mask nonzero for EXACTLY 0x80 (sign-negation keeps
                                      bit7 only for 0x80; 0x81..0xFF are cleared to
                                      0x01..0x7F, positives pass through - host-verified
                                      with the same intrinsic sequence), so the walk ends a
                                      set at the first group holding an 0x80 EMPTY sentinel
                                      byte and keeps probing while no group has one */

static int ts_read_u64(const ts_ctx *c, uint64_t rva, uint64_t *out)
{
    return c->read(c->ctx, c->base + rva, out, 8);
}

static int ts_read_u32(const ts_ctx *c, uint64_t rva, uint32_t *out)
{
    return c->read(c->ctx, c->base + rva, out, 4);
}

static int ts_read_u8(const ts_ctx *c, uint64_t rva, uint8_t *out)
{
    return c->read(c->ctx, c->base + rva, out, 1);
}

/* Raw buffer read (game loads a whole group's ctrl bytes with one vmovdqu). */
static int ts_read_buf(const ts_ctx *c, uint64_t rva, void *buf, size_t len)
{
    return c->read(c->ctx, c->base + rva, buf, len);
}

/* Per-set walk, settled from the game's own lookup fn at RVA 0x8BE9B30
 * (in-game VA = base + 0x8BE9B30; the provided ts_dis.py VA 0x8FE9B30 had
 * the 0x400000 base already added and disassembled data instead):
 *
 *   mov eax,edi / and eax,0x3fffff / cmp eax,[count] / jae fail
 *       index = arg1 & 0x3FFFFF must be < count (the dispatcher supplies it;
 *       we cannot replicate its id->idx mapping, so we SCAN every idx).
 *   movzx ecx,byte [rcx+rdx] (rdx=idx>>3) / bt ecx,edi (edi=idx&7) / jae fail
 *       bitmap bit 1 = live, little-endian - matches our old gate, but on
 *       console only ~30/2750 bits read as set and none of those pool slots
 *       was usable (0 sets probed), so the walk no longer filters on it;
 *       the NULL-set check below already rejects dead slots.
 *   imul eax,[stride] / mov rax,[rcx+rax] / test rax,rax / je fail
 *       set = *(pool + idx*stride)
 *   mov rax,[rax] / mov edx,[rax] / test edx,edx / je fail
 *       table = *set; groupCount = *(u32*)table (game only requires != 0,
 *       no power-of-two test - we only keep a sane upper bound)
 *   mov rax,[rax+8] / dec edx / shr ecx,7 / and ecx,edx
 *       groups = *(u64*)(table+8); mask = groupCount-1; gidx = (key>>7)&mask
 *   imul rdi,rcx,0x110 / vmovdqu xmm1,[rax+rdi]
 *       group = groups + gidx*0x110  -- INLINE array of group structs
 *   vpbroadcastb(key&0x7F) / vpcmpeqb / vpmovmskb
 *       ctrl byte == key&0x7F selects candidate slots
 *   tzcnt loop / cmp dword [rdi+r10],esi  (rdi = group+0x10, r10 = i*16)
 *       full 32-bit key compare against the slot hash
 *   mov rax,[r8+rax+0x18] (r8 = i*16, rax = group)
 *       obj = u64 at group+0x18+i*16 (slot + 8)
 *   vpsignb xmm1,xmm1,xmm1 / vpmovmskb / test edi,edi / jne fail / inc ecx / jmp
 *       no accepted slot: the movemask after the sign trick is nonzero for
 *       EXACTLY one byte value - 0x80.  vpsignb negates negatives, so 0x80
 *       stays 0x80 (bit7 kept) while 0x81..0xFF become 0x01..0x7F (bit7
 *       cleared) and positives pass through; vpmovmskb then samples bit7.
 *       Host-verified with the identical intrinsic sequence: only 0x80 sets
 *       any mask bit.  So the game ends the set at the first group holding
 *       an 0x80 byte (the EMPTY sentinel) and walks on while no group has
 *       one - all-zero untouched groups AND groups of live 0x00..0x7F
 *       entries are both probed through.  The "any nonzero ctrl" reading of
 *       this idiom is wrong: it would stop before displaced keys the game
 *       can still find (our probes would become a subset of its walk).
 *   test rax,rax / je fail / ret
 *       non-null obj returned; the game fn has NO vtable test - our
 *       ts_object_ok() guard stays as a fail-safe for the caller. */
uint64_t ts_find_text_object(const ts_ctx *c, uint32_t key)
{
    uint64_t pool = 0;
    uint32_t stride = 0, count = 0;
    uint32_t idx;
    uint8_t want = (uint8_t)(key & 0x7Fu);

    if (!c || !c->read) return 0;

    /* 1. Read pool, stride, count. Validate bounds. (Bitmap read deliberately
          dropped from the walk: see the block comment above.) */
    if (ts_read_u64(c, TS_RVA_POOL, &pool)) return 0;
    if (ts_read_u32(c, TS_RVA_STRIDE, &stride)) return 0;
    if (ts_read_u32(c, TS_RVA_COUNT, &count)) return 0;

    if (pool == 0) return 0;
    if (count < 1 || count > TS_MAX_COUNT) return 0;
    if (stride < 1 || stride > TS_MAX_STRIDE) return 0;

    /* 2. Iterate slots. */
    for (idx = 0; idx < count; idx++) {
        uint64_t set = 0, table = 0, groups = 0;
        uint32_t groupCount = 0;
        uint32_t mask;
        uint32_t gidx;
        uint32_t step;

        /* set = u64 at (pool + idx*stride); skip if 0. */
        if (ts_read_u64(c, pool + (uint64_t)idx * stride, &set)) continue;
        if (set == 0) continue;

        /* table = u64 at set; skip if 0. */
        if (ts_read_u64(c, set, &table)) continue;
        if (table == 0) continue;

        /* groupCount = u32 at table (game: only != 0); groups = u64 at table+8. */
        if (ts_read_u32(c, table, &groupCount)) continue;
        if (groupCount == 0 || groupCount > TS_MAX_GROUPS) continue;
        if (ts_read_u64(c, table + 8, &groups)) continue;
        if (groups == 0) continue;

        mask = groupCount - 1;
        gidx = (key >> 7) & mask;

        /* Probe groups from gidx, wrapping: the set ends at the first group
           that contains an 0x80 (EMPTY) ctrl byte; while no group has one
           (all-zero untouched groups, groups of live entries with no empty
           slot) the walk goes on to the next group - the game does NOT stop
           on "any nonzero" byte, its vpsignb+vpmovmskb give-up test fires on
           0x80 only (see the block comment above).  The game loop is
           unbounded (it would spin on a table with no 0x80 anywhere); we
           bound it - the home group is always probed first (step 0) and real
           probe distances are a handful of groups, so the bound cannot hide
           a hit the game returns for an existing key, while keeping the walk
           safe on degenerate data. */
        for (step = 0; step < groupCount && step < TS_GROUP_PROBE_MAX; step++) {
            uint32_t gi = (gidx + step) & mask;
            uint64_t grp = groups + (uint64_t)gi * TS_GROUP_BYTES;
            uint8_t ctrl[TS_GROUP_SLOTS];
            int has_empty = 0;
            uint32_t i;

            if (ts_read_buf(c, grp, ctrl, sizeof ctrl)) break;   /* cannot evaluate: abandon set */

            /* Game give-up test: some ctrl byte == 0x80 (see block comment). */
            for (i = 0; i < TS_GROUP_SLOTS; i++)
                if (ctrl[i] == TS_CTRL_EMPTY) { has_empty = 1; break; }

            for (i = 0; i < TS_GROUP_SLOTS; i++) {
                uint64_t slot = grp + 0x10 + (uint64_t)i * TS_SLOT_BYTES;
                uint32_t slot_hash = 0;
                uint64_t obj = 0;

                if (ctrl[i] != want) continue;
                if (ts_read_u32(c, slot, &slot_hash)) break;
                if (slot_hash != key) continue;
                if (ts_read_u64(c, slot + 8, &obj)) break;
                if (obj && ts_object_ok(c, obj)) return obj;
                /* obj == 0 / vtable guard failed: the game stops here
                   (returns 0); we keep scanning the remaining sets - a
                   superset of the game's probes, still fully guarded. */
            }

            if (!has_empty) continue;   /* no 0x80 byte: the game probes the next group */
            break;                      /* 0x80 EMPTY present, no accepted slot: give up on set */
        }
    }

    return 0;
}

int ts_object_ok(const ts_ctx *c, uint64_t obj)
{
    uint64_t vtable = 0;

    if (!c || !c->read || obj == 0) return 0;

    if (ts_read_u64(c, obj, &vtable)) return 0;
    return vtable == (c->base + TS_RVA_VTABLE);
}

/* ------------------------------------------------------- TEMPORARY diagnostics
 * ts_debug_lookup() re-walks exactly the path ts_find_text_object() takes and
 * reports every live value and check as "ts_diag:" lines through the sink
 * installed with ts_diag_set_log().  Diagnostic only: it never writes memory,
 * never changes lookup behaviour and runs at most once per process.
 * Remove together with ts_diag_set_log() once the station key is understood. */

#define TS_DIAG_ALT_VTABLE 0xA7B7D20u  /* raw constant: TS_RVA_VTABLE = this - 0x400000 */
#define TS_DIAG_LOG_CAP   96u          /* max set/group detail lines; counters keep going */

static ts_diag_log_fn ts_diag_sink;

void ts_diag_set_log(ts_diag_log_fn fn)
{
    ts_diag_sink = fn;
}

static void ts_dlog(const char *fmt, ...)
{
    char b[768];
    int n;
    va_list ap;

    if (!ts_diag_sink) return;
    n = snprintf(b, sizeof b, "ts_diag: ");
    if (n < 0 || (size_t)n >= sizeof b) return;
    va_start(ap, fmt);
    vsnprintf(b + (size_t)n, sizeof b - (size_t)n, fmt, ap);
    va_end(ap);
    ts_diag_sink(b);
}

void ts_debug_lookup(const ts_ctx *c, uint32_t key)
{
    static int done;
    uint64_t pool = 0, bitmap = 0;
    uint32_t stride = 0, count = 0;
    uint32_t idx;
    int r_pool, r_stride, r_count, r_bitmap;
    int reached = 0;
    unsigned probed = 0, logged = 0, cap_note = 0;
    unsigned sk_read = 0, sk_set = 0, sk_table = 0;
    unsigned sk_gc = 0, sk_groups = 0, sk_group = 0;
    unsigned g_cont = 0, g_stop = 0;
    unsigned cand = 0, hash_ok = 0, obj_zero = 0, vt_bad = 0, found = 0;
    unsigned bm_set = 0, bm_err = 0;
    uint64_t obj_hit = 0;
    const char *reason = "walk never started";
    uint8_t want = (uint8_t)(key & 0x7Fu);

    if (done) return;
    done = 1;
    if (!c || !c->read) { ts_dlog("key %08x: no ctx/read callback: cannot diagnose", key); return; }

    ts_dlog("key %08x base 0x%llx vtable expect base+0x%X = 0x%llx (raw 0x%X - 0x400000 = 0x%llx)",
            key, (unsigned long long)c->base,
            (unsigned)TS_RVA_VTABLE, (unsigned long long)(c->base + TS_RVA_VTABLE),
            (unsigned)TS_DIAG_ALT_VTABLE, (unsigned long long)(c->base + TS_DIAG_ALT_VTABLE - 0x400000u));

    r_pool   = ts_read_u64(c, TS_RVA_POOL, &pool);
    r_stride = ts_read_u32(c, TS_RVA_STRIDE, &stride);
    r_count  = ts_read_u32(c, TS_RVA_COUNT, &count);
    r_bitmap = ts_read_u64(c, TS_RVA_BITMAP, &bitmap);

    ts_dlog("read pool   rva 0x%08X @0x%llx rc=%d val=0x%llx",
            (unsigned)TS_RVA_POOL, (unsigned long long)(c->base + TS_RVA_POOL), r_pool, (unsigned long long)pool);
    ts_dlog("read stride rva 0x%08X @0x%llx rc=%d val=0x%x",
            (unsigned)TS_RVA_STRIDE, (unsigned long long)(c->base + TS_RVA_STRIDE), r_stride, stride);
    ts_dlog("read count  rva 0x%08X @0x%llx rc=%d val=0x%x",
            (unsigned)TS_RVA_COUNT, (unsigned long long)(c->base + TS_RVA_COUNT), r_count, count);
    ts_dlog("read bitmap rva 0x%08X @0x%llx rc=%d val=0x%llx",
            (unsigned)TS_RVA_BITMAP, (unsigned long long)(c->base + TS_RVA_BITMAP), r_bitmap, (unsigned long long)bitmap);

    ts_dlog("bounds count %u limit 0x%X %s", count, (unsigned)TS_MAX_COUNT,
            (count >= 1 && count <= TS_MAX_COUNT) ? "PASS" : "FAIL");
    ts_dlog("bounds stride %u limit 0x%X %s", stride, (unsigned)TS_MAX_STRIDE,
            (stride >= 1 && stride <= TS_MAX_STRIDE) ? "PASS" : "FAIL");
    ts_dlog("key %08x: key&0x7F=0x%02X key>>7=%u", key, want, (unsigned)(key >> 7));

    if (r_pool || r_stride || r_count) { reason = "header read failed"; goto out; }   /* bitmap read is informational only (the walk ignores it, so its failure must not abort the diag) */
    if (count < 1 || count > TS_MAX_COUNT) { reason = "count out of range"; goto out; }
    if (stride < 1 || stride > TS_MAX_STRIDE) { reason = "stride out of range"; goto out; }
    reached = 1;

    /* Bitmap CONTENTS as information only - the walk does not gate on it
       (game gate is `bt ecx,edi; jae fail`, bit 1 = live; on console that
       left 0 usable sets, so ts_find_text_object ignores the bitmap and
       relies on the NULL-set check instead). */
    if (!r_bitmap && bitmap && count) {
        uint32_t b, nbytes = (count + 7) / 8;
        for (b = 0; b < nbytes; b++) {
            uint8_t v = 0;
            if (ts_read_u8(c, bitmap + b, &v)) { bm_err++; continue; }
            { unsigned bit; for (bit = 0; bit < 8; bit++) if ((v >> bit) & 1u) bm_set++; }
        }
        ts_dlog("bitmap info: %u of %u bits set (%u byte read failures) - informational only, walk ignores it",
                bm_set, count, bm_err);
    }

    /* Same walk as ts_find_text_object(), instrumented. */
    for (idx = 0; idx < count; idx++) {
        uint64_t set = 0, table = 0, groups = 0;
        uint32_t groupCount = 0;
        uint32_t mask;
        uint32_t gidx;
        uint32_t step;

        if (ts_read_u64(c, pool + (uint64_t)idx * stride, &set)) { sk_read++; continue; }
        if (set == 0) { sk_set++; continue; }
        if (ts_read_u64(c, set, &table)) { sk_read++; continue; }
        if (table == 0) { sk_table++; continue; }
        if (ts_read_u32(c, table, &groupCount)) { sk_read++; continue; }
        if (groupCount == 0 || groupCount > TS_MAX_GROUPS) { sk_gc++; continue; }
        if (ts_read_u64(c, table + 8, &groups)) { sk_read++; continue; }
        if (groups == 0) { sk_groups++; continue; }

        mask = groupCount - 1;
        gidx = (key >> 7) & mask;
        probed++;

        if (logged < TS_DIAG_LOG_CAP) {
            ts_dlog("set %u: set=0x%llx table=0x%llx groupCount=%u groups=0x%llx mask=0x%X gidx=%u",
                    idx, (unsigned long long)set, (unsigned long long)table, groupCount,
                    (unsigned long long)groups, mask, gidx);
            logged++;
        } else if (!cap_note) {
            cap_note = 1;
            ts_dlog("detail cap %u reached: set/group lines suppressed (counters continue)", TS_DIAG_LOG_CAP);
        }

        for (step = 0; step < groupCount && step < TS_GROUP_PROBE_MAX; step++) {
            uint32_t gi = (gidx + step) & mask;
            uint64_t grp = groups + (uint64_t)gi * TS_GROUP_BYTES;
            uint8_t ctrl[TS_GROUP_SLOTS];
            int has_empty = 0;
            uint32_t i;

            if (ts_read_buf(c, grp, ctrl, sizeof ctrl)) { sk_read++; sk_group++; break; }

            /* Same give-up test as ts_find_text_object(): some ctrl byte == 0x80. */
            for (i = 0; i < TS_GROUP_SLOTS; i++)
                if (ctrl[i] == TS_CTRL_EMPTY) { has_empty = 1; break; }

            if (logged < TS_DIAG_LOG_CAP) {
                char s[3 * TS_GROUP_SLOTS + 1];
                int p = 0;
                for (i = 0; i < TS_GROUP_SLOTS; i++)
                    p += snprintf(s + p, sizeof s - (size_t)p, i ? " %02X" : "%02X", ctrl[i]);
                s[p] = 0;
                ts_dlog("set %u step %u gi %u group=0x%llx groupCount=%u empty80=%d ctrl[0..15]=%s",
                        idx, step, gi, (unsigned long long)grp, groupCount, has_empty, s);
                logged++;
            } else if (!cap_note) {
                cap_note = 1;
                ts_dlog("detail cap %u reached: set/group lines suppressed (counters continue)", TS_DIAG_LOG_CAP);
            }

            for (i = 0; i < TS_GROUP_SLOTS; i++) {
                uint64_t slot = grp + 0x10 + (uint64_t)i * TS_SLOT_BYTES;
                uint32_t slot_hash = 0;
                uint64_t o = 0;

                if (ctrl[i] != want) continue;

                cand++;
                if (ts_read_u32(c, slot, &slot_hash)) { sk_read++; break; }
                ts_dlog("cand set %u gi %u slot %u: ctrl=0x%02X slot_hash=%08X key=%08X %s",
                        idx, gi, i, (unsigned)ctrl[i], slot_hash, key,
                        slot_hash == key ? "MATCH" : "mismatch");
                if (slot_hash != key) continue;
                hash_ok++;

                if (ts_read_u64(c, slot + 8, &o)) { sk_read++; break; }
                obj_hit = o;
                if (!o) { obj_zero++; continue; }
                {
                    uint64_t vt = 0;
                    int rvt = ts_read_u64(c, o, &vt);
                    if (rvt || vt != c->base + TS_RVA_VTABLE) {
                        vt_bad++;
                        ts_dlog("vtable set %u gi %u slot %u obj=0x%llx read rc=%d vtable=0x%llx expect=0x%llx",
                                idx, gi, i, (unsigned long long)o, rvt, (unsigned long long)vt,
                                (unsigned long long)(c->base + TS_RVA_VTABLE));
                    } else {
                        found++;
                    }
                }
            }

            if (!has_empty) { g_cont++; continue; }   /* no 0x80 byte: the game probes the next group */
            g_stop++;
            break;                                    /* 0x80 EMPTY present, no accepted slot: give up on set */
        }
    }

out:
    ts_dlog("walk: sets_probed=%u logged=%u skips{read=%u set0=%u table0=%u badGroupCount=%u groups0=%u groupRead=%u} groups{noEmpty80=%u empty80=%u} cand{ctrl=%u hash=%u obj0=%u vtBad=%u found=%u}",
            probed, logged, sk_read, sk_set, sk_table, sk_gc, sk_groups, sk_group,
            g_cont, g_stop, cand, hash_ok, obj_zero, vt_bad, found);

    if (found) reason = "diag walk found a valid object (lookup raced?)";
    else if (!reached) { /* reason already set above */ }
    else if (probed == 0) reason = "no set passed the prechecks";
    else if (cand == 0) reason = "no slot with ctrl == key&0x7F in any probed group";
    else if (hash_ok == 0) reason = "ctrl matched but no slot_hash == key";
    else if (obj_zero) reason = "slot_hash matched but obj == 0";
    else if (vt_bad) reason = "obj found but vtable guard failed";
    else reason = "group probes ended without an accepted candidate";

    ts_dlog("result obj=0x%llx cand=%u hash_ok=%u obj0=%u vt_bad=%u found=%u reason=%s",
            (unsigned long long)obj_hit, cand, hash_ok, obj_zero, vt_bad, found, reason);
}