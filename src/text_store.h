/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * text_store - Swiss-table text object lookup for GTA VI radio.
 * Reads a pool of hash tables (Swiss-table probe sequence) to find a
 * text object by 32-bit key. Portable C11: same file compiled for
 * PS5 payload and host tests.
 */

#ifndef TEXT_STORE_H
#define TEXT_STORE_H

#include <stdint.h>
#include <stddef.h>

/* Read callback: 0 = ok, nonzero = failure. */
typedef int (*ts_read_fn)(void *ctx, uint64_t va, void *buf, size_t len);

typedef struct {
    ts_read_fn read;
    void *ctx;
    uint64_t base;        /* module base; read VA = base + rva */
} ts_ctx;

/* Find a text object by 32-bit key. Returns the object pointer, or 0 if not found / error. */
uint64_t ts_find_text_object(const ts_ctx *c, uint32_t key);

/* Validate a text object: obj != 0 && *obj == base + 0xA3B7D20 (vtable guard). */
int ts_object_ok(const ts_ctx *c, uint64_t obj);

#endif