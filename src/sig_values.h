/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * sig_values - runtime side of the R0 signature layer.
 *
 * Reads a key=value fact table (src/sigs/<title>-<version>.txt), evaluates its
 * check.<rva> lines against live game memory and gates on a pass share (default
 * 3/4). Addresses are module-relative; the caller supplies the eboot base.
 *
 * Portable C11: the same file is compiled into the PS5 payload and into the
 * host tools/tests (src/sig_scan.c, src/sigs/test_sig_values.c).
 */
#ifndef SIG_VALUES_H
#define SIG_VALUES_H

#include <stdint.h>
#include <stddef.h>

#define SIG_MAX_FACTS   96
#define SIG_MAX_CHECKS  128
#define SIG_NAME_MAX    48
#define SIG_MAX_ALTS    4

enum {
    SIG_STATE_NONE = 0,   /* no table or no checks: legacy constants only */
    SIG_STATE_OK = 1,     /* gate passed: table facts may be used */
    SIG_STATE_DRIFT = 2,  /* gate failed: game changed or table is wrong */
    SIG_STATE_PARSE = 3   /* table could not be parsed */
};

typedef struct {
    char name[SIG_NAME_MAX];
    uint32_t rva;
} sig_fact;

typedef struct {
    uint32_t rva;
    int is64;                    /* qword instead of dword */
    int is_rel;                  /* compare (value - eboot_base) */
    int is_bytes;                /* compare raw hex bytes instead of a number */
    int nvals;
    uint64_t vals[SIG_MAX_ALTS];
    uint8_t bytes[SIG_MAX_ALTS][8];
    int blen[SIG_MAX_ALTS];
} sig_check;

typedef struct {
    sig_fact facts[SIG_MAX_FACTS];
    int nfacts;
    sig_check checks[SIG_MAX_CHECKS];
    int nchecks;
    int gate_num, gate_den;
} sig_table;

typedef struct {
    int state;
    int checks;
    int passed;
    int from_disk;
} sig_result;

/* Returns 0 on success, nonzero if the table cannot be read (read_fn convention
 * matches phys_rw: 0 = ok). */
typedef int (*sig_read_fn)(void *ctx, uint64_t va, void *buf, size_t len);
typedef void (*sig_log_fn)(const char *line);

void sig_table_init(sig_table *t);

/* Parse a table; returns 0 on success, -1 on a malformed line (logged). */
int sig_values_parse(const char *text, sig_table *t, sig_log_fn log);

/* Evaluate every check against base+rva. Fills res->{state,checks,passed}. */
void sig_values_eval(const sig_table *t, uint64_t base, sig_read_fn rd, void *ctx,
                     sig_result *res, sig_log_fn log);

/* Resolved fact by name; fallback when absent (the hardcoded constant). */
uint32_t sig_values_get(const sig_table *t, const char *name, uint32_t fallback);

#endif
