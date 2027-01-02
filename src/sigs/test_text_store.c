/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host unit test for text_store (src/text_store.c).
 * Build/run: src/sigs/test.ps1  (or clang -std=c11 -o test_text_store test_text_store.c
 * ../text_store.c ../ver_tables.c && ./test_text_store)
 *
 * Layout mirrors the game's real walk (disassembly of the lookup fn at
 * RVA 0x8BE9B30): pool[idx*stride] -> set -> table{groupCount, groups},
 * where `groups` is an INLINE array of 0x110-byte group structs
 * Empty ctrl byte = 0x80 (empty sentinel per game vpsignb/vpmovmskb); the walk probes the home group
 * (gidx = (key>>7) & (groupCount-1)) and stops at the first group with
 * a 0x80 ctrl byte.  The bitmap is informational only (walk ignores it).
 */

#include "../text_store.h"
#include "../ver_table.h"   /* g_ver: text_store.c reads the per-version RVAs through it */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Layout (absolute offsets, base = 0): */
#define POOL_PTR      0xE76B238u  /* u64 -> POOL */
#define STRIDE_U32    0xE76B240u  /* u32 = 8 */
#define COUNT_U32     0xE76B244u  /* u32 = 3 */
#define BITMAP_PTR    0xE76B258u  /* u64 -> BITMAP (informational; walk ignores it) */

#define POOL          0xE80000u   /* 3 u64 store ptrs (to SET0, SET1, SET2), stride 8 */
#define SET0          0xE80020u   /* u64 -> TABLE0 */
#define SET1          0xE80028u   /* u64 -> TABLE1 */
#define SET2          0xE80030u   /* u64 -> TABLE2 */

#define TABLE0        0xE80040u   /* groupCount=8, groups=G0 (all groups zeroed) */
#define TABLE1        0xE80058u   /* groupCount=4, groups=G1 (group0 touched, no KEY) */
#define TABLE2        0xE80070u   /* groupCount=4, groups=G2 (group1 holds KEY) */

#define BITMAP        0xE80090u   /* one byte 0x05 => bits 0 and 2 set (unused by the walk) */

#define GROUP_BYTES   0x110u      /* inline group struct size (game: imul rdi,rcx,0x110) */
#define G0            0xE80100u   /* 8 inline groups = 0x880 bytes, all zero */
#define G1            0xE80A00u   /* 4 inline groups = 0x440 bytes; group0 filled 0x80 */
#define G2            0xE80F00u   /* 4 inline groups = 0x440 bytes; group1 planted with KEY */

#define OBJ           0xE81400u   /* vtable=0xA3B7D20, string ptr at +8 */

#define KEY           0xFD094486u /* planted in G2 group 1 ((KEY>>7)&3 == 1) */
#define KEY2          0x12345678u /* nowhere: every probed group has no matching ctrl */
#define KEY3          0x0BADF00Du /* nowhere */

/* Highest address accessed: the globals at 0x0E76B238..0x0E76B25F (242 MB
   range) dominate; the synthetic pool/set/group data sits at 0xE80000..0xE81410,
   far below them. */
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

    /* Bitmap: one byte 0x05 => bits 0 and 2 set (informational only) */
    write_u8(BITMAP, 0x05);

    /* Pool: 3 pointers to SET0, SET1, SET2 (stride 8) */
    write_u64(POOL + 0 * 8, SET0);
    write_u64(POOL + 1 * 8, SET1);
    write_u64(POOL + 2 * 8, SET2);

    /* SETn -> TABLEn */
    write_u64(SET0, TABLE0);
    write_u64(SET1, TABLE1);
    write_u64(SET2, TABLE2);

    /* TABLE0: groupCount=8, groups=G0 (all groups zeroed by calloc) */
    write_u32(TABLE0, 8);
    write_u64(TABLE0 + 8, G0);

    /* TABLE1: groupCount=4, groups=G1 */
    write_u32(TABLE1, 4);
    write_u64(TABLE1 + 8, G1);

    /* TABLE2: groupCount=4, groups=G2 */
    write_u32(TABLE2, 4);
    write_u64(TABLE2 + 8, G2);

    /* G1 group0: touched (all ctrl 0x80), no slot for any test key */
    memset(mem + G1, 0x80, 16);

    /* G2: all four groups touched (ctrl 0x80), then plant KEY in group 1
       (gidx = (KEY>>7) & (4-1) == 1), slot i=5 */
    memset(mem + G2, 0x80, 4 * GROUP_BYTES);
    {
        uint64_t grp1 = G2 + 1 * GROUP_BYTES;
        write_u8(grp1 + 5, (uint8_t)(KEY & 0x7F));      /* ctrl = 0x06 */
        write_u32(grp1 + 0x10 + 5 * 16, KEY);           /* slot hash */
        write_u64(grp1 + 0x10 + 5 * 16 + 8, OBJ);       /* slot object */
    }

    /* OBJ: vtable at +0 = 0xA3B7D20 (base is 0), string ptr at +8 */
    write_u64(OBJ + 0, 0xA3B7D20);
    write_u64(OBJ + 8, 0xDEADBEEF);  /* dummy string pointer */
}

int main(void)
{
    ts_ctx c = { .read = rd, .ctx = NULL, .base = 0 };
    uint64_t result;

    g_ver = &ver_01002001;   /* the memory layout below is the 01.002.001 one */
    setup_mem();

    printf("test: ts_find_text_object with valid key (KEY in set 2, inline group 1)\n");
    result = ts_find_text_object(&c, KEY);
    check(result == OBJ, "KEY found -> OBJ");

    printf("test: ts_find_text_object with KEY2 (nowhere; bitmap is ignored by the walk)\n");
    result = ts_find_text_object(&c, KEY2);
    check(result == 0, "KEY2 not found (no matching ctrl in any probed group)");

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

