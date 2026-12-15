/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * text_store - Swiss-table text object lookup for GTA VI radio.
 * See text_store.h for the public API.
 */

#include "text_store.h"

#include <stdint.h>
#include <stddef.h>

/* RVAs (module-relative; read VA = base + rva) */
#define TS_RVA_POOL      0xE76B238u  /* u64 ptr */
#define TS_RVA_STRIDE    0xE76B240u  /* u32 */
#define TS_RVA_COUNT     0xE76B244u  /* u32 */
#define TS_RVA_BITMAP    0xE76B258u  /* u64 ptr */
#define TS_RVA_VTABLE    0xA3B7D20u  /* text-object vtable */

#define TS_MAX_COUNT     0x100000u
#define TS_MAX_STRIDE    0x1000u
#define TS_MAX_GROUPS    0x10000u
#define TS_GROUP_SLOTS   16u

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

static int ts_is_pow2_u32(uint32_t x)
{
    return x != 0 && (x & (x - 1)) == 0;
}

uint64_t ts_find_text_object(const ts_ctx *c, uint32_t key)
{
    uint64_t pool = 0, bitmap = 0;
    uint32_t stride = 0, count = 0;
    uint32_t idx;

    if (!c || !c->read) return 0;

    /* 1. Read pool, stride, count, bitmap. Validate bounds. */
    if (ts_read_u64(c, TS_RVA_POOL, &pool)) return 0;
    if (ts_read_u32(c, TS_RVA_STRIDE, &stride)) return 0;
    if (ts_read_u32(c, TS_RVA_COUNT, &count)) return 0;
    if (ts_read_u64(c, TS_RVA_BITMAP, &bitmap)) return 0;

    if (count < 1 || count > TS_MAX_COUNT) return 0;
    if (stride < 1 || stride > TS_MAX_STRIDE) return 0;

    /* 2. Iterate slots. */
    for (idx = 0; idx < count; idx++) {
        uint64_t set = 0, table = 0;
        uint32_t groupCount = 0;
        uint64_t groups = 0;
        uint32_t mask;
        uint32_t gidx;
        uint32_t step;

        /* Bitmap check: if bitmap != 0, read bit. Skip if 0. */
        if (bitmap != 0) {
            uint8_t byte = 0;
            uint32_t byte_idx = idx >> 3;
            uint32_t bit_idx = idx & 7;
            if (ts_read_u8(c, bitmap + byte_idx, &byte)) continue;
            if (((byte >> bit_idx) & 1u) == 0) continue;
        }

        /* set = u64 at (pool + idx*stride); skip if 0. */
        if (ts_read_u64(c, pool + (uint64_t)idx * stride, &set)) continue;
        if (set == 0) continue;

        /* table = u64 at set; skip if 0. */
        if (ts_read_u64(c, set, &table)) continue;
        if (table == 0) continue;

        /* groupCount = u32 at table; groups = u64 at table+8. */
        if (ts_read_u32(c, table, &groupCount)) continue;
        if (ts_read_u64(c, table + 8, &groups)) continue;

        /* Require groupCount is a power of two, <= 0x10000, and groups != 0. */
        if (!ts_is_pow2_u32(groupCount)) continue;
        if (groupCount > TS_MAX_GROUPS) continue;
        if (groups == 0) continue;

        mask = groupCount - 1;
        gidx = (key >> 7) & mask;

        /* Probe groups. */
        for (step = 0; step < groupCount; step++) {
            uint32_t gi = (gidx + step) & mask;
            uint64_t group = 0;
            uint32_t i;
            int saw_empty = 0;

            /* group = u64 at (groups + gi*8); if group==0 continue. */
            if (ts_read_u64(c, groups + (uint64_t)gi * 8, &group)) continue;
            if (group == 0) continue;

            /* Scan ALL 16 slots of the group (do NOT abort early). */
            for (i = 0; i < TS_GROUP_SLOTS; i++) {
                uint8_t ctrl = 0;
                if (ts_read_u8(c, group + i, &ctrl)) {
                    /* On read failure, treat as empty for termination logic but continue scanning. */
                    saw_empty = 1;
                    continue;
                }

                if ((ctrl & 0x80u) == 0) {
                    /* Occupied slot. */
                    if (ctrl == (key & 0x7Fu)) {
                        uint32_t slot_hash = 0;
                        uint64_t obj = 0;
                        uint64_t slot = group + 0x10 + (uint64_t)i * 16;
                        if (ts_read_u32(c, slot, &slot_hash)) continue;
                        if (slot_hash == key) {
                            if (ts_read_u64(c, slot + 8, &obj)) continue;
                            if (obj && ts_object_ok(c, obj)) return obj;
                        }
                    }
                } else {
                    /* Empty slot (ctrl has 0x80 bit set). */
                    saw_empty = 1;
                }
            }

            /* After the group: if saw_empty, STOP probing further groups in this set. */
            if (saw_empty) break;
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