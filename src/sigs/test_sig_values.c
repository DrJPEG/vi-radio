/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host unit test for the runtime signature layer (src/sig_values.c).
 * Build/run: src/sigs/test.ps1  (or clang -std=c11 -o test_sig_values test_sig_values.c
 * ../sig_values.c && ./test_sig_values)
 */
#include "../sig_values.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t mem[0x1000];
static const uint64_t BASE = 0x400000;
static int fails;

static int rd(void *ctx, uint64_t va, void *buf, size_t len)
{
    (void)ctx;
    if (va < BASE || va - BASE + len > sizeof mem) return -1;
    memcpy(buf, mem + (va - BASE), len);
    return 0;
}

static void check(int cond, const char *what)
{
    if (!cond) { printf("FAIL: %s\n", what); fails++; }
}

int main(void)
{
    sig_table t;
    sig_result r;
    int i;

    /* 0x00: 0x11223344, 0x08: base-relative pointer to +0x20,
       0x10: bytes de ad be ef ca fe, 0x20: 0x0102030405060708 */
    memcpy(mem + 0x00, "\x44\x33\x22\x11", 4);
    {
        uint64_t p = BASE + 0x20;
        memcpy(mem + 0x08, &p, 8);
    }
    memcpy(mem + 0x10, "\xde\xad\xbe\xef\xca\xfe", 6);
    memcpy(mem + 0x20, "\x08\x07\x06\x05\x04\x03\x02\x01", 8);

    printf("test: facts + fallback\n");
    sig_table_init(&t);
    check(sig_values_parse("[meta]\ntitle=PPSA38500\nversion=01.002.001\nmodule_base=0x400000\n"
                           "[facts]\nfoo=0x11\nbar.baz=0x22\n", &t, NULL) == 0, "parse facts");
    check(t.nfacts == 2, "fact count");
    check(sig_values_get(&t, "foo", 0xFFFF) == 0x11, "get foo");
    check(sig_values_get(&t, "bar.baz", 0xFFFF) == 0x22, "get dotted");
    check(sig_values_get(&t, "missing", 0xABCD) == 0xABCD, "fallback");

    printf("test: none + gate\n");
    sig_table_init(&t);
    check(sig_values_parse("foo=0x1\n", &t, NULL) == 0, "no checks parses");
    sig_values_eval(&t, BASE, rd, NULL, &r, NULL);
    check(r.state == SIG_STATE_NONE, "no checks -> NONE");

    sig_table_init(&t);
    check(sig_values_parse("gate=3/4\n"
                           "check.0x0=0x11223344\n"
                           "checkq.rel.0x8=0x20\n"
                           "check8.0x10=deadbeefcafe\n"
                           "check.0x0=0x0\n", &t, NULL) == 0, "3/4 table parses");
    sig_values_eval(&t, BASE, rd, NULL, &r, NULL);
    check(r.checks == 4 && r.passed == 3, "3/4 passed");
    check(r.state == SIG_STATE_OK, "3/4 -> OK");

    sig_table_init(&t);
    check(sig_values_parse("gate=4/4\n"
                           "check.0x0=0x11223344\n"
                           "checkq.rel.0x8=0x20\n"
                           "check8.0x10=deadbeefcafe\n"
                           "check.0x0=0x0\n", &t, NULL) == 0, "4/4 parses");
    sig_values_eval(&t, BASE, rd, NULL, &r, NULL);
    check(r.passed == 3 && r.state == SIG_STATE_DRIFT, "4/4 gate drifts on 3");

    printf("test: alternatives\n");
    sig_table_init(&t);
    check(sig_values_parse("gate=1/1\n"
                           "check.0x0=0x0|0x11223344\n"
                           "check8.0x10=0000000000000000|deadbeefcafe\n"
                           "checkq.rel.0x8=0x999|0x20\n", &t, NULL) == 0, "alts parse");
    sig_values_eval(&t, BASE, rd, NULL, &r, NULL);
    check(r.passed == 3 && r.state == SIG_STATE_OK, "alts pass");

    printf("test: byte lengths\n");
    sig_table_init(&t);
    check(sig_values_parse("gate=1/1\ncheck8.0x20=08070605\n", &t, NULL) == 0, "4-byte check8");
    sig_values_eval(&t, BASE, rd, NULL, &r, NULL);
    check(r.passed == 1, "4-byte check8 pass");

    printf("test: CRLF + duplicate + malformed\n");
    sig_table_init(&t);
    check(sig_values_parse("gate=1/1\r\nfoo=0x1\r\nfoo=0x2\r\n", &t, NULL) == 0, "CRLF");
    check(t.nfacts == 1 && t.facts[0].rva == 1, "duplicate keeps first");

    sig_table_init(&t);
    check(sig_values_parse("gate=1/1\nbroken\n", &t, NULL) != 0, "missing = rejected");
    sig_table_init(&t);
    check(sig_values_parse("gate=1/1\ncheck.0xZ=0x1\n", &t, NULL) != 0, "bad rva rejected");
    sig_table_init(&t);
    check(sig_values_parse("gate=0/1\ncheck.0x0=0x1\n", &t, NULL) != 0, "bad gate rejected");
    sig_table_init(&t);
    check(sig_values_parse("gate=5/4\ncheck.0x0=0x1\n", &t, NULL) != 0, "gate > 1 rejected");
    sig_table_init(&t);
    check(sig_values_parse("gate=1/1\n"
                           "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa=0x1\n",
                           &t, NULL) != 0, "long name rejected");

    printf("test: unreadable\n");
    sig_table_init(&t);
    check(sig_values_parse("gate=1/1\ncheck.0x800000=0x1\n", &t, NULL) == 0, "unreadable parses");
    sig_values_eval(&t, BASE, rd, NULL, &r, NULL);
    check(r.passed == 0 && r.state == SIG_STATE_DRIFT, "unreadable drifts");

    /* keep the loop variable used under -Wall */
    for (i = 0; i < 0; i++) (void)i;

    printf("%s (%d failure%s)\n", fails ? "FAIL" : "PASS", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
