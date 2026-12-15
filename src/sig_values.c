/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * sig_values - runtime side of the R0 signature layer.
 * See sig_values.h for the file format and the gate contract.
 */
#include "sig_values.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_u64(const char *s, uint64_t *out)
{
    char *end = NULL;
    unsigned long long v;
    if (!s || !*s) return -1;
    v = strtoull(s, &end, 0);
    if (end == s || *end != 0) return -1;
    *out = (uint64_t)v;
    return 0;
}

static void logf(sig_log_fn log, const char *fmt, ...)
{
    char b[192];
    va_list ap;
    if (!log) return;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    log(b);
}

void sig_table_init(sig_table *t)
{
    memset(t, 0, sizeof *t);
    t->gate_num = 3;
    t->gate_den = 4;
}

static char *trim(char *s)
{
    char *e;
    while (*s == ' ' || *s == '\t') s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

static int hex_bytes(const char *s, uint8_t *out, int max)
{
    int n = 0;
    while (*s && n < max) {
        unsigned v;
        if (s[0] == ' ' || s[0] == '\t') { s++; continue; }
        if (!s[1] || sscanf(s, "%2x", &v) != 1) return -1;
        out[n++] = (uint8_t)v;
        s += 2;
    }
    return (*s || n == 0) ? -1 : n;
}

int sig_values_parse(const char *text, sig_table *t, sig_log_fn log)
{
    const char *p = text;
    int lineno = 0;

    if (!t) return -1;
    sig_table_init(t);
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char line[512];
        char *s, *eq, *key, *val;
        lineno++;
        if (n >= sizeof line) {
            logf(log, "sig: table line %d is too long", lineno);
            return -1;
        }
        memcpy(line, p, n);
        line[n] = 0;
        p = nl ? nl + 1 : p + n;
        s = trim(line);
        if (!*s || *s == '#' || *s == '[') continue;
        eq = strchr(s, '=');
        if (!eq) {
            logf(log, "sig: table line %d: missing '='", lineno);
            return -1;
        }
        *eq = 0;
        key = trim(s);
        val = trim(eq + 1);
        if (!strcmp(key, "title") || !strcmp(key, "version") || !strcmp(key, "module_base"))
            continue;   /* [meta]: informational; the caller supplies the live base */
        if (!strcmp(key, "gate")) {
            int a = 0, b = 0;
            if (sscanf(val, "%d/%d", &a, &b) != 2 || a <= 0 || b <= 0 || a > b) {
                logf(log, "sig: table line %d: bad gate '%s'", lineno, val);
                return -1;
            }
            t->gate_num = a;
            t->gate_den = b;
            continue;
        }
        if (!strncmp(key, "check8.", 7)) {
            sig_check *c;
            uint64_t rva;
            char *alt;
            if (t->nchecks >= SIG_MAX_CHECKS) {
                logf(log, "sig: too many checks");
                return -1;
            }
            c = &t->checks[t->nchecks];
            memset(c, 0, sizeof *c);
            if (parse_u64(key + 7, &rva) || rva > 0xFFFFFFFFu) {
                logf(log, "sig: table line %d: bad check8 rva", lineno);
                return -1;
            }
            c->rva = (uint32_t)rva;
            c->is_bytes = 1;
            alt = val;
            for (;;) {
                char *bar = strchr(alt, '|');
                char *piece = alt;
                int got;
                if (bar) *bar = 0;
                if (c->nvals >= SIG_MAX_ALTS) {
                    logf(log, "sig: table line %d: too many alternatives", lineno);
                    return -1;
                }
                got = hex_bytes(trim(piece), c->bytes[c->nvals], 8);
                if (got < 1) {
                    logf(log, "sig: table line %d: check8 needs 2..16 hex digits", lineno);
                    return -1;
                }
                c->blen[c->nvals] = got;
                c->nvals++;
                if (!bar) break;
                alt = bar + 1;
            }
            t->nchecks++;
            continue;
        }
        if (!strncmp(key, "checkq.", 7) || !strncmp(key, "check.", 6)) {
            sig_check *c;
            const char *rva_s = key + (key[5] == 'q' ? 7 : 6);
            char *alt;
            uint64_t v;
            if (t->nchecks >= SIG_MAX_CHECKS) {
                logf(log, "sig: too many checks");
                return -1;
            }
            c = &t->checks[t->nchecks];
            memset(c, 0, sizeof *c);
            c->is64 = key[5] == 'q';
            if (!strncmp(rva_s, "rel.", 4)) {
                c->is_rel = 1;
                rva_s += 4;
            }
            if (parse_u64(rva_s, &v) || v > 0xFFFFFFFFu) {
                logf(log, "sig: table line %d: bad check rva", lineno);
                return -1;
            }
            c->rva = (uint32_t)v;
            alt = val;
            for (;;) {
                char *bar = strchr(alt, '|');
                char *piece = alt;
                if (bar) *bar = 0;
                if (parse_u64(trim(piece), &v)) {
                    logf(log, "sig: table line %d: bad check value '%s'", lineno, piece);
                    return -1;
                }
                if (!c->is64 && v > 0xFFFFFFFFu) {
                    logf(log, "sig: table line %d: 32-bit check value too large", lineno);
                    return -1;
                }
                if (c->nvals >= SIG_MAX_ALTS) {
                    logf(log, "sig: table line %d: too many alternatives", lineno);
                    return -1;
                }
                c->vals[c->nvals++] = v;
                if (!bar) break;
                alt = bar + 1;
            }
            t->nchecks++;
            continue;
        }
        {   /* fact */
            unsigned i;
            uint64_t v;
            if (!*key) {
                logf(log, "sig: table line %d: empty name", lineno);
                return -1;
            }
            if (strlen(key) >= SIG_NAME_MAX) {
                logf(log, "sig: table line %d: name too long", lineno);
                return -1;
            }
            if (parse_u64(val, &v) || v > 0xFFFFFFFFu) {
                logf(log, "sig: table line %d: fact value not a 32-bit hex address", lineno);
                return -1;
            }
            for (i = 0; i < (unsigned)t->nfacts; i++)
                if (!strcmp(t->facts[i].name, key)) {
                    logf(log, "sig: duplicate fact '%s' ignored", key);
                    break;
                }
            if (i < (unsigned)t->nfacts) continue;
            if (t->nfacts >= SIG_MAX_FACTS) {
                logf(log, "sig: too many facts");
                return -1;
            }
            strcpy(t->facts[t->nfacts].name, key);
            t->facts[t->nfacts].rva = (uint32_t)v;
            t->nfacts++;
        }
    }
    return 0;
}

uint32_t sig_values_get(const sig_table *t, const char *name, uint32_t fallback)
{
    int i;
    if (!t || !name) return fallback;
    for (i = 0; i < t->nfacts; i++)
        if (!strcmp(t->facts[i].name, name)) return t->facts[i].rva;
    return fallback;
}

void sig_values_eval(const sig_table *t, uint64_t base, sig_read_fn rd, void *ctx,
                     sig_result *res, sig_log_fn log)
{
    int i;

    if (!res) return;
    memset(res, 0, sizeof *res);
    if (!t || t->nchecks <= 0) {
        res->state = SIG_STATE_NONE;
        logf(log, "sig: no checks in table (legacy constants, no drift tripwire)");
        return;
    }
    res->checks = t->nchecks;
    for (i = 0; i < t->nchecks; i++) {
        const sig_check *c = &t->checks[i];
        uint64_t got = 0;
        int pass = 0;

        if (!rd) {
            logf(log, "sig: no reader: check 0x%X not evaluated", (unsigned)c->rva);
            continue;
        }
        if (c->is_bytes) {
            int k, shown = 0;
            uint8_t first[8];
            for (k = 0; k < c->nvals && !pass; k++) {
                uint8_t cur[8];
                if (rd(ctx, base + c->rva, cur, (size_t)c->blen[k])) continue;
                if (!shown) { memcpy(first, cur, sizeof cur); shown = 1; }
                if (!memcmp(cur, c->bytes[k], (size_t)c->blen[k])) pass = 1;
            }
            if (!pass) {
                char want[17], have[17];
                int n = c->blen[0];
                for (k = 0; k < n; k++)
                    snprintf(want + 2 * k, 3, "%02x", c->bytes[0][k]);
                want[2 * n] = 0;
                if (shown) {
                    for (k = 0; k < n; k++) snprintf(have + 2 * k, 3, "%02x", first[k]);
                    have[2 * n] = 0;
                } else {
                    strcpy(have, "unreadable");
                }
                logf(log, "sig: check8 0x%X got %s want %s%s", (unsigned)c->rva, have, want,
                     c->nvals > 1 ? " (or a recorded alternative)" : "");
            }
        } else {
            uint64_t cur = 0;
            size_t len = c->is64 ? 8 : 4;
            if (rd(ctx, base + c->rva, &cur, len)) {
                logf(log, "sig: check 0x%X unreadable", (unsigned)c->rva);
                continue;
            }
            if (!c->is64) cur &= 0xFFFFFFFFu;
            if (c->is_rel) cur -= base;
            got = cur;
            pass = 0;
            {
                int k;
                for (k = 0; k < c->nvals; k++)
                    if (got == c->vals[k]) { pass = 1; break; }
            }
            if (!pass)
                logf(log, "sig: check 0x%X got 0x%llX want 0x%llX%s", (unsigned)c->rva,
                     (unsigned long long)got, (unsigned long long)c->vals[0],
                     c->nvals > 1 ? " (or a recorded alternative)" : "");
        }
        if (pass) res->passed++;
    }
    res->state = ((long)res->passed * t->gate_den >= (long)res->checks * t->gate_num)
                 ? SIG_STATE_OK : SIG_STATE_DRIFT;
    logf(log, "sig: checks %d/%d pass (gate %d/%d): %s", res->passed, res->checks,
         t->gate_num, t->gate_den, res->state == SIG_STATE_OK ? "OK" : "DRIFT");
}
