/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * sig_scan - host side of the VI-Radio R0 signature layer.
 *
 * Resolves signature patterns against a decrypted GTA VI eboot (PPSA38500), exports
 * a key=value fact table (src/sigs/<title>-<version>.txt format) and dry-runs the
 * runtime checks with the same code the payload uses (sig_values.c).
 *
 * Why host-side: game .text is execute-only at runtime, so pattern scanning cannot
 * happen on the console. Only data reads (the check.<rva> lines) are live-validated.
 *
 * Usage:
 *   sig_scan --eboot <file> [--base 0x400000] [--sigs <file.sig>] [--out <file.txt>]
 *            [--check-table <file.txt>] [--strict-hint] [--raw]
 *   sig_scan --selftest
 *
 * The decrypted eboot must stay outside the repository.
 */
#include "sig_values.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SEGS     16
#define MAX_PATS     128
#define PAT_MAX      96
#define ALT_MAX      4

typedef struct {
    const uint8_t *data;
    uint64_t va;
    uint64_t size;
} seg_t;

static seg_t g_seg[MAX_SEGS];
static int g_nseg;
static uint64_t g_modbase = 0x400000;
static uint8_t *g_file;
static size_t g_filesz;

typedef struct {
    uint8_t p[PAT_MAX];
    uint8_t m[PAT_MAX];
    int len;
} pat_t;

typedef struct {
    char name[SIG_NAME_MAX];
    uint64_t hint;
    int have_hint;
    pat_t pat[1 + ALT_MAX];
    int npat;                 /* number of defined patterns (0 = not defined yet) */
    int check_kind;           /* 0 none, 1 u32, 2 u64, 3 u32rel, 4 u64rel */
    int resolved;
    uint64_t rva;
} sigpat_t;

static sigpat_t g_pat[MAX_PATS];
static int g_npat;

static uint64_t parse_hex(const char *s, int *ok)
{
    char *end = NULL;
    unsigned long long v;
    *ok = 0;
    if (!s || !*s) return 0;
    v = strtoull(s, &end, 0);
    if (end == s || *end != 0) return 0;
    *ok = 1;
    return (uint64_t)v;
}

/* ---------------------------------------------------------------- image */
typedef struct {
    uint8_t e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} elf64_ehdr_t;

typedef struct {
    uint32_t p_type, p_flags;
    uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
} elf64_phdr_t;

static int load_image(const char *path, uint64_t base, int force_raw)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (!f) { perror(path); return -1; }
    if (fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET)) {
        fclose(f); fprintf(stderr, "sig_scan: cannot size %s\n", path); return -1;
    }
    g_file = (uint8_t *)malloc((size_t)n ? (size_t)n : 1);
    if (!g_file || fread(g_file, 1, (size_t)n, f) != (size_t)n) {
        fclose(f); fprintf(stderr, "sig_scan: cannot read %s\n", path); return -1;
    }
    fclose(f);
    g_filesz = (size_t)n;

    if (!force_raw && g_filesz >= 0x40 && !memcmp(g_file, "\x7f" "ELF", 4)) {
        elf64_ehdr_t eh;
        if (g_filesz < sizeof eh) { fprintf(stderr, "sig_scan: short ELF header\n"); return -1; }
        memcpy(&eh, g_file, sizeof eh);
        if (eh.e_phnum == 0 || eh.e_phnum > 64 || eh.e_phentsize < sizeof(elf64_phdr_t)) {
            fprintf(stderr, "sig_scan: unsupported ELF program headers\n"); return -1;
        }
        g_modbase = UINT64_MAX;
        for (int i = 0; i < eh.e_phnum; i++) {
            elf64_phdr_t ph;
            if (eh.e_phoff + (uint64_t)i * eh.e_phentsize + sizeof ph > g_filesz) continue;
            memcpy(&ph, g_file + eh.e_phoff + (uint64_t)i * eh.e_phentsize, sizeof ph);
            if (ph.p_type != 1 || ph.p_filesz == 0) continue;
            if (ph.p_offset + ph.p_filesz > g_filesz) {
                fprintf(stderr, "sig_scan: segment %d exceeds file size\n", i);
                return -1;
            }
            if (g_nseg >= MAX_SEGS) { fprintf(stderr, "sig_scan: too many segments\n"); return -1; }
            g_seg[g_nseg].data = g_file + ph.p_offset;
            g_seg[g_nseg].va = ph.p_vaddr;
            g_seg[g_nseg].size = ph.p_filesz;
            if (ph.p_vaddr < g_modbase) g_modbase = ph.p_vaddr;
            g_nseg++;
        }
        if (!g_nseg) { fprintf(stderr, "sig_scan: no PT_LOAD segments\n"); return -1; }
        if (g_modbase == UINT64_MAX) g_modbase = base;
        fprintf(stderr, "sig_scan: ELF, %d segment(s), module base 0x%llX\n", g_nseg,
                (unsigned long long)g_modbase);
    } else {
        g_modbase = base;
        g_seg[0].data = g_file;
        g_seg[0].va = base;
        g_seg[0].size = g_filesz;
        g_nseg = 1;
        fprintf(stderr, "sig_scan: raw image, %llu bytes, base 0x%llX\n",
                (unsigned long long)g_filesz, (unsigned long long)base);
    }
    return 0;
}

static int image_read(void *ctx, uint64_t va, void *buf, size_t len)
{
    (void)ctx;
    for (int i = 0; i < g_nseg; i++) {
        if (va >= g_seg[i].va && va - g_seg[i].va + len <= g_seg[i].size) {
            memcpy(buf, g_seg[i].data + (va - g_seg[i].va), len);
            return 0;
        }
    }
    return -1;
}

/* -------------------------------------------------------------- patterns */
static int hexpat(const char *s, pat_t *out)
{
    int n = 0;
    out->len = 0;
    while (*s) {
        if (*s == ' ') { s++; continue; }
        if (*s == '|') { fprintf(stderr, "sig_scan: '|' belongs between patterns\n"); return -1; }
        if (n >= PAT_MAX) return -1;
        if (s[0] == '?') {
            out->m[n] = 0;
            out->p[n] = 0;
            n++;
            s++;
            if (*s == '?') s++;
            continue;
        }
        {
            unsigned v;
            if (!s[1] || sscanf(s, "%2x", &v) != 1) return -1;
            out->m[n] = 0xFF;
            out->p[n] = (uint8_t)v;
            n++;
            s += 2;
        }
    }
    if (n < 4) return -1;
    out->len = n;
    return 0;
}

static char *trim(char *s)
{
    char *e;
    while (*s == ' ' || *s == '\t') s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}

/* next token; advances *p past it. Returns NULL at end. */
static char *next_tok(char **p, const char *seps)
{
    char *s = *p;
    char *start;
    size_t n;
    s += strspn(s, seps);
    if (!*s) { *p = s; return NULL; }
    n = strcspn(s, seps);
    start = s;
    s += n;
    if (*s) { *s = 0; s++; }
    *p = s;
    return start;
}

static int parse_sigs(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[1024];
    int lineno = 0;
    if (!f) { perror(path); return -1; }
    while (fgets(line, sizeof line, f)) {
        char *s = trim(line);
        char *p, *tok;
        sigpat_t *sp;
        lineno++;
        if (!*s || *s == '#') continue;
        if (*s != '@') { fprintf(stderr, "sig_scan: %s:%d: not an @ entry\n", path, lineno); fclose(f); return -1; }
        if (g_npat >= MAX_PATS) { fprintf(stderr, "sig_scan: too many entries\n"); fclose(f); return -1; }
        sp = &g_pat[g_npat];
        memset(sp, 0, sizeof *sp);
        p = s + 1;
        tok = next_tok(&p, " \t");
        if (!tok || strlen(tok) >= SIG_NAME_MAX) { fprintf(stderr, "sig_scan: %s:%d: bad name\n", path, lineno); fclose(f); return -1; }
        strcpy(sp->name, tok);
        tok = next_tok(&p, " \t");
        if (!tok) { fprintf(stderr, "sig_scan: %s:%d: missing hint\n", path, lineno); fclose(f); return -1; }
        {
            int ok;
            sp->hint = parse_hex(tok, &ok);
            if (!ok) { fprintf(stderr, "sig_scan: %s:%d: bad hint\n", path, lineno); fclose(f); return -1; }
            sp->have_hint = 1;
        }
        {
            char *ck = strstr(p, "check=");
            char *alt;
            if (ck) {
                const char *k;
                *ck = 0;
                k = ck + 6;
                if (!strncmp(k, "u32rel", 6)) sp->check_kind = 3;
                else if (!strncmp(k, "u64rel", 6)) sp->check_kind = 4;
                else if (!strncmp(k, "u32", 3)) sp->check_kind = 1;
                else if (!strncmp(k, "u64", 3)) sp->check_kind = 2;
                else { fprintf(stderr, "sig_scan: %s:%d: bad check kind\n", path, lineno); fclose(f); return -1; }
            }
            alt = p;
            for (;;) {
                char *bar = strchr(alt, '|');
                char *piece = trim(alt);
                if (bar) *bar = 0;
                if (*piece && strcmp(piece, "-")) {
                    if (sp->npat >= 1 + ALT_MAX) { fprintf(stderr, "sig_scan: %s:%d: too many alternatives\n", path, lineno); fclose(f); return -1; }
                    if (hexpat(piece, &sp->pat[sp->npat])) {
                        fprintf(stderr, "sig_scan: %s:%d: bad pattern '%s'\n", path, lineno, piece);
                        fclose(f); return -1;
                    }
                    sp->npat++;
                }
                if (!bar) break;
                alt = bar + 1;
            }
        }
        g_npat++;
    }
    fclose(f);
    return 0;
}

static int match_at(const uint8_t *d, const pat_t *p)
{
    for (int i = 0; i < p->len; i++)
        if (p->m[i] && d[i] != p->p[i]) return 0;
    return 1;
}

/* exactly-once match across all segments; returns count (capped at 2) and the VA */
static int find_pat(const pat_t *p, uint64_t *va)
{
    int count = 0;
    for (int s = 0; s < g_nseg && count < 2; s++) {
        const seg_t *sg = &g_seg[s];
        if (sg->size < (uint64_t)p->len) continue;
        for (uint64_t i = 0; i + (uint64_t)p->len <= sg->size; i++) {
            if (match_at(sg->data + i, p)) {
                count++;
                if (count == 1) *va = sg->va + i;
                if (count == 2) break;
            }
        }
    }
    return count;
}

static int resolve_all(int strict_hint)
{
    int bad = 0, undefined = 0, resolved = 0;
    for (int i = 0; i < g_npat; i++) {
        sigpat_t *sp = &g_pat[i];
        int chosen = -1, count = 0;
        uint64_t va = 0;
        if (sp->npat == 0) { undefined++; printf("  %-28s undefined (no pattern yet)\n", sp->name); continue; }
        for (int k = 0; k < sp->npat; k++) {
            count = find_pat(&sp->pat[k], &va);
            if (count == 1) { chosen = k; break; }
        }
        if (chosen < 0) {
            printf("  %-28s FAIL (%s)\n", sp->name, count == 0 ? "no match" : "ambiguous");
            bad++;
            continue;
        }
        sp->resolved = 1;
        sp->rva = va - g_modbase;
        resolved++;
        printf("  %-28s 0x%08llX%s%s\n", sp->name, (unsigned long long)sp->rva,
               chosen ? " (alternative)" : "",
               (sp->have_hint && sp->rva != sp->hint) ? " HINT MISMATCH" : "");
        if (sp->have_hint && sp->rva != sp->hint && strict_hint) bad++;
    }
    printf("sig_scan: %d resolved, %d undefined, %d failed\n", resolved, undefined, bad);
    return bad ? -1 : 0;
}

static const char *check_name(int kind)
{
    switch (kind) {
    case 1: return "check";
    case 2: return "checkq";
    case 3: return "check.rel";
    case 4: return "checkq.rel";
    default: return NULL;
    }
}

static int export_table(const char *out, const char *title, const char *version)
{
    FILE *f = out ? fopen(out, "w") : stdout;
    if (!f) { perror(out); return -1; }
    fprintf(f, "# Generated by sig_scan from the decrypted eboot. Facts are module-relative.\n"
               "# Licence: data CC0-1.0; tools GPL-3.0-or-later.\n\n[meta]\n");
    fprintf(f, "title=%s\nversion=%s\nmodule_base=0x%llX\ngate=3/4\n\n[facts]\n",
            title, version, (unsigned long long)g_modbase);
    for (int i = 0; i < g_npat; i++)
        if (g_pat[i].resolved)
            fprintf(f, "%s=0x%08llX\n", g_pat[i].name, (unsigned long long)g_pat[i].rva);
    fprintf(f, "\n[checks]\n");
    for (int i = 0; i < g_npat; i++) {
        sigpat_t *sp = &g_pat[i];
        uint64_t v = 0;
        if (!sp->resolved || !sp->check_kind) continue;
        if (image_read(NULL, g_modbase + sp->rva, &v, sp->check_kind == 1 || sp->check_kind == 3 ? 4 : 8)) {
            fprintf(stderr, "sig_scan: check capture failed for %s\n", sp->name);
            if (f != stdout) fclose(f);
            return -1;
        }
        if (sp->check_kind == 1) v &= 0xFFFFFFFFu;
        if (sp->check_kind == 3) v = (v & 0xFFFFFFFFu) - g_modbase;
        if (sp->check_kind == 4) v -= g_modbase;
        fprintf(f, (sp->check_kind == 1 || sp->check_kind == 3) ? "%s.0x%08llX = 0x%08llX\n"
                                                              : "%s.0x%08llX = 0x%016llX\n",
                check_name(sp->check_kind), (unsigned long long)sp->rva,
                (unsigned long long)v);
    }
    if (f != stdout) fclose(f); else fflush(f);
    return 0;
}

static void host_log(const char *line)
{
    fprintf(stderr, "%s\n", line);
}

static int run_check_table(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *text;
    sig_table tab;
    sig_result res;
    if (!f) { perror(path); return 1; }
    if (fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return 1; }
    text = (char *)malloc((size_t)n + 1);
    if (!text || fread(text, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(text); return 1; }
    fclose(f);
    text[n] = 0;
    sig_table_init(&tab);
    if (sig_values_parse(text, &tab, host_log)) { free(text); fprintf(stderr, "sig_scan: bad table %s\n", path); return 1; }
    sig_values_eval(&tab, g_modbase, image_read, NULL, &res, host_log);
    printf("sig_scan: table %s: %d/%d checks pass (gate %d/%d): %s\n", path,
           res.passed, res.checks, tab.gate_num, tab.gate_den,
           res.state == SIG_STATE_OK ? "OK" : "DRIFT");
    free(text);
    return res.state == SIG_STATE_OK ? 0 : 2;
}

/* ------------------------------------------------------------- selftest */
static uint8_t g_testimg[0x4000];

static int selftest(void)
{
    int fails = 0;
    pat_t p;
    uint64_t va = 0;
    int ok;
    sig_table t;
    sig_result r;

    g_seg[0].data = g_testimg;
    g_seg[0].va = 0x400000;
    g_seg[0].size = sizeof g_testimg;
    g_nseg = 1;
    g_modbase = 0x400000;

    memcpy(g_testimg + 0x1000, "\xAA\xBB\xCC\xDD\x11\x22\x33\x44", 8);
    memcpy(g_testimg + 0x2000, "\xAA\xBB\xCC\xDD\x11\x22\x33\x44", 8);
    memcpy(g_testimg + 0x3000, "\x12\x34\x56\x78\x9A\xBC\xDE\xF0", 8);
    /* pointer base+0x3000 at 0x3010, for the base-relative check */
    {
        uint64_t ptr = 0x400000 + 0x3000;
        memcpy(g_testimg + 0x3010, &ptr, 8);
    }

    printf("selftest: matching\n");
    ok = !hexpat("aa ?? cc dd", &p);
    if (!ok || find_pat(&p, &va) != 2) { printf("FAIL: wildcard ambiguity\n"); fails++; }
    ok = !hexpat("aa bb cc dd 11 22 33 44", &p);
    if (!ok || find_pat(&p, &va) != 2) { printf("FAIL: full-pattern ambiguity\n"); fails++; }
    ok = !hexpat("12 34 56 78", &p);
    if (!ok || find_pat(&p, &va) != 1 || va != 0x403000) { printf("FAIL: unique match wrong\n"); fails++; }
    ok = !hexpat("12 34 56 78 ??", &p);
    if (!ok || find_pat(&p, &va) != 1) { printf("FAIL: trailing wildcard\n"); fails++; }

    printf("selftest: parse/gate/alternatives\n");
    {
        const char *tab =
            "gate=3/4\n"
            "check.0x3000 = 0x78563412\n"                       /* pass */
            "checkq.rel.0x3010 = 0x3000\n"                      /* pass */
            "check8.0x3008 = 0000000000000000|9abcdef000000000\n" /* pass (alt) */
            "check.0x9000 = 0x1\n";                             /* unreadable: fail */
        sig_table_init(&t);
        if (sig_values_parse(tab, &t, NULL)) { printf("FAIL: parse\n"); fails++; }
        else {
            sig_values_eval(&t, 0x400000, image_read, NULL, &r, NULL);
            printf("  checks %d/%d state %d\n", r.passed, r.checks, r.state);
            if (r.passed != 3 || r.checks != 4 || r.state != SIG_STATE_OK) {
                printf("FAIL: 3/4 must pass the 3/4 gate\n"); fails++;
            }
        }
        sig_table_init(&t);
        {
            const char *tab2 =
                "gate=3/4\n"
                "check.0x3000 = 0xDEADBEEF\n"                       /* fail */
                "checkq.rel.0x3010 = 0x9999\n"                      /* fail */
                "check8.0x3008 = 0000000000000000|9abcdef000000000\n" /* pass */
                "check.0x9000 = 0x1\n";                             /* fail */
            if (sig_values_parse(tab2, &t, NULL)) { printf("FAIL: parse 2\n"); fails++; }
            else {
                sig_values_eval(&t, 0x400000, image_read, NULL, &r, NULL);
                printf("  checks %d/%d state %d\n", r.passed, r.checks, r.state);
                if (r.passed != 1 || r.state != SIG_STATE_DRIFT) { printf("FAIL: 1/4 must drift\n"); fails++; }
            }
        }
        sig_table_init(&t);
        if (!sig_values_parse("gate=3/4\ncheck.0xZZZ = 0x1\n", &t, NULL)) { printf("FAIL: bad rva accepted\n"); fails++; }
    }

    printf("selftest: export\n");
    {
        pat_t q;
        g_npat = 0;
        memset(&g_pat[0], 0, sizeof g_pat[0]);
        strcpy(g_pat[0].name, "unique");
        g_pat[0].hint = 0x403000;
        g_pat[0].have_hint = 1;
        hexpat("12 34 56 78", &q);
        g_pat[0].pat[0] = q;
        g_pat[0].npat = 1;
        g_pat[0].check_kind = 1;
        g_pat[0].resolved = 1;
        g_pat[0].rva = 0x3000;
        g_npat = 1;
        if (export_table("sig_scan_selftest.txt", "PPSA38500", "selftest")) { printf("FAIL: export\n"); fails++; }
        else {
            FILE *r2 = fopen("sig_scan_selftest.txt", "r");
            char b[4096] = {0};
            if (!r2 || fread(b, 1, sizeof b - 1, r2) <= 0 || !strstr(b, "unique=0x00003000") ||
                !strstr(b, "check.0x00003000 = 0x78563412")) {
                printf("FAIL: export content\n"); fails++;
            }
            if (r2) fclose(r2);
            remove("sig_scan_selftest.txt");
        }
    }

    printf("selftest: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

/* ---------------------------------------------------------------- main */
int main(int argc, char **argv)
{
    const char *eboot = NULL, *sigs = NULL, *out = NULL, *table = NULL;
    const char *title = "PPSA38500", *version = "01.002.001";
    uint64_t base = 0x400000;
    int strict = 0, raw = 0, rc = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--eboot") && i + 1 < argc) eboot = argv[++i];
        else if (!strcmp(argv[i], "--sigs") && i + 1 < argc) sigs = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--check-table") && i + 1 < argc) table = argv[++i];
        else if (!strcmp(argv[i], "--title") && i + 1 < argc) title = argv[++i];
        else if (!strcmp(argv[i], "--version") && i + 1 < argc) version = argv[++i];
        else if (!strcmp(argv[i], "--base") && i + 1 < argc) {
            int ok;
            base = parse_hex(argv[++i], &ok);
            if (!ok) { fprintf(stderr, "sig_scan: bad --base\n"); return 1; }
        }
        else if (!strcmp(argv[i], "--strict-hint")) strict = 1;
        else if (!strcmp(argv[i], "--raw")) raw = 1;
        else if (!strcmp(argv[i], "--selftest")) return selftest();
        else {
            fprintf(stderr, "sig_scan: unknown or incomplete option %s\n", argv[i]);
            return 1;
        }
    }
    if (!eboot) {
        fprintf(stderr, "usage: sig_scan --eboot <file> [--base 0x400000] [--sigs <file>] "
                        "[--out <file>] [--check-table <file>] [--strict-hint] [--raw]\n"
                        "       sig_scan --selftest\n");
        return 1;
    }
    if (load_image(eboot, base, raw)) return 1;
    if (sigs) {
        if (parse_sigs(sigs)) return 1;
        if (resolve_all(strict)) rc = 2;
        if (export_table(out, title, version)) return 1;
    }
    if (table) {
        int tr = run_check_table(table);
        if (tr) rc = tr;
    }
    free(g_file);
    return rc;
}
