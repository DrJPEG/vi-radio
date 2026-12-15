/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host unit test for text_store (src/text_store.c).
 * Build/run: src/sigs/test.ps1  (or clang -std=c11 -o test_text_store test_text_store.c
 * ../text_store.c && ./test_text_store)
 */

#include "../text_store.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Layout (absolute offsets, base = 0): */
#define POOL_PTR      0xE76B238u  /* u64 -> POOL */
#define STRIDE_U32    0xE76B240u  /* u32 = 8 */
#define COUNT_U32     0xE76B244u  /* u32 = 3 */
#define BITMAP_PTR    0xE76B258u  /* u64 -> BITMAP */

#define POOL          0xE80000u   /* 3 u64 store ptrs (to SET0, SET1, SET2) */
#define BITMAP        0xE80020u   /* one byte 0x05 => bits 0 and 2 set */

#define SET0          0xE80028u   /* u64 -> TABLE0 */
#define SET1          0xE80030u   /* u64 -> TABLE1 */
#define SET2          0xE80038u   /* u64 -> TABLE2 */

#define TABLE0        0xE80040u   /* groupCount=8, groups=G0=0xE80070, zeroed */
#define TABLE1        0xE80050u   /* groupCount=4, groups=G1=0xE800B0 */
#define TABLE2        0xE80060u   /* groupCount=4, groups=G2=0xE800D0 */

#define GROUP1        0xE80210u   /* 0x110 bytes */
#define GROUP2        0xE80330u   /* 0x110 bytes */

#define OBJ           0xE80450u   /* vtable=0xA3B7D20, string ptr at +8 */

#define KEY           0xFD094486u /* planted in GROUP2 (set 2 live) */
#define KEY2          0x12345678u /* planted in set 1 group, but bitmap clear */
#define KEY3          0x0BADF00Du /* nowhere */

/* Highest address accessed: max(0xE76B258+8, 0xE80450+16) = 0xE76B260 */
#define MEM_SIZE      0xE76B260u
static uint8_t *mem = NULL;
static int fails = 0;

static int rd(void *ctx, uint64_t va, void *buf, size_t len)
{
    (void)ctx;
    if (!mem || va + len > MEM_SIZE) return -1;
    memcpy(buf, mem + va, len);
    return 0;
}

static void check(int cond, const char *what)
{
    if (!cond) {
        printf("FAIL: %s\n", what);
        fails++;
    } else {
        printf("PASS: %s\n", what);
    }
}

static void write_u64(uint64_t addr, uint64_t val)
{
    memcpy(mem + addr, &val, 8);
}

static void write_u32(uint64_t addr, uint32_t val)
{
    memcpy(mem + addr, &val, 4);
}

static void write_u8(uint64_t addr, uint8_t val)
{
    mem[addr] = val;
}

static void setup_mem(void)
{
    mem = calloc(1, MEM_SIZE);
    if (!mem) {
        fprintf(stderr, "Failed to allocate %u bytes\n", MEM_SIZE);
        exit(1);
    }

    /* Globals */
    write_u64(POOL_PTR, POOL);
    write_u32(STRIDE_U32, 8);
    write_u32(COUNT_U32, 3);
    write_u64(BITMAP_PTR, BITMAP);

    /* Bitmap: one byte 0x05 => bits 0 and 2 set (sets 0 and 2 live, set 1 dead) */
    write_u8(BITMAP, 0x05);

    /* Pool: 3 pointers to SET0, SET1, SET2 */
    write_u64(POOL + 0 * 8, SET0);
    write_u64(POOL + 1 * 8, SET1);
    write_u64(POOL + 2 * 8, SET2);

    /* SET0 -> TABLE0 (zeroed groups) */
    write_u64(SET0, TABLE0);
    /* SET1 -> TABLE1 */
    write_u64(SET1, TABLE1);
    /* SET2 -> TABLE2 */
    write_u64(SET2, TABLE2);

    /* TABLE0: groupCount=8, groups=0xE80070 (zeroed) */
    write_u32(TABLE0, 8);
    write_u64(TABLE0 + 8, 0xE80070);

    /* TABLE1: groupCount=4, groups=G1=0xE800B0 */
    write_u32(TABLE1, 4);
    write_u64(TABLE1 + 8, 0xE800B0);

    /* TABLE2: groupCount=4, groups=G2=0xE800D0 */
    write_u32(TABLE2, 4);
    write_u64(TABLE2 + 8, 0xE800D0);

    /* GROUP1 at 0xE800B0: 4 group pointers, all zero (so set 1 never matches) */
    memset(mem + 0xE800B0, 0, 4 * 8);

    /* GROUP2 at 0xE800D0: 4 group pointers, all = GROUP2 (simplest) */
    write_u64(0xE800D0 + 0 * 8, GROUP2);
    write_u64(0xE800D0 + 1 * 8, GROUP2);
    write_u64(0xE800D0 + 2 * 8, GROUP2);
    write_u64(0xE800D0 + 3 * 8, GROUP2);

    /* GROUP1 (0xE80210): fill all 16 control bytes with 0x80 (empty) */
    memset(mem + GROUP1, 0x80, 16);
    /* slots area zeroed by memset */

    /* GROUP2 (0xE80330): fill all 16 control bytes with 0x80, then plant ONE slot at i=5 */
    memset(mem + GROUP2, 0x80, 16);
    /* slot i=5: control = KEY & 0x7F */
    write_u8(GROUP2 + 5, (uint8_t)(KEY & 0x7F));
    /* slot data at GROUP2 + 0x10 + 5*16 = GROUP2 + 0x60 */
    write_u32(GROUP2 + 0x60 + 0, KEY);   /* hash */
    write_u64(GROUP2 + 0x60 + 8, OBJ);    /* object pointer */

    /* OBJ: vtable at +0 = 0xA3B7D20 (base is 0), string ptr at +8 */
    write_u64(OBJ + 0, 0xA3B7D20);
    write_u64(OBJ + 8, 0xDEADBEEF);  /* dummy string pointer */
}

int main(void)
{
    ts_ctx c = { .read = rd, .ctx = NULL, .base = 0 };
    uint64_t result;

    setup_mem();

    printf("test: ts_find_text_object with valid key (KEY in set 2, bitmap bit set)\n");
    result = ts_find_text_object(&c, KEY);
    check(result == OBJ, "KEY found -> OBJ");

    printf("test: ts_find_text_object with KEY2 (set 1, bitmap bit CLEAR)\n");
    result = ts_find_text_object(&c, KEY2);
    check(result == 0, "KEY2 not found (bitmap clear)");

    printf("test: ts_find_text_object with KEY3 (nowhere)\n");
    result = ts_find_text_object(&c, KEY3);
    check(result == 0, "KEY3 not found");

    printf("test: ts_object_ok with valid OBJ\n");
    check(ts_object_ok(&c, OBJ) == 1, "OBJ vtable matches");

    printf("test: ts_object_ok with zero\n");
    check(ts_object_ok(&c, 0) == 0, "zero object rejected");

    printf("test: ts_object_ok with corrupted vtable\n");
    /* Corrupt OBJ's vtable */
    write_u64(OBJ, 0x12345678);
    check(ts_object_ok(&c, OBJ) == 0, "corrupted vtable rejected");
    check(ts_find_text_object(&c, KEY) == 0, "find returns 0 after vtable corruption");

    printf("\n%s (%d failure%s)\n", fails ? "FAIL" : "PASS", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}