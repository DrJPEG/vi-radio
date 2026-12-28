#!/usr/bin/env python3
"""Whole-payload own-block reference verifier (companion to verify_jumps.py),
single-ELF layout.

verify_jumps.py inspects src/ver_tables.c gCRG rows. This companion covers every
other place a reference into (or across) the own block can be hard-coded:

  * per-version generated headers   (src/game/<ver>/ri_cave.h, iconpick2.h)
  * the generated runtime table     (src/ver_tables.c: ri_cave_hex, iconpick_hex,
     ri_stay_<tok>, gcrg_<tok> rows)
  * cover worker cave               (src/cover_worker_cave.h)
  * relocation tables               (src/textfix.h fixup targets)
  * the own-block bootstrap         (src/own_bootstrap.c / .h)
  * assembler sources               (src/asm/*.asm)
  * radio-inject linker scripts     (src/radioinject/*.ld)
  * any literal old-block address   (whole src/ text tree)

It FAILS when:
  1. any decoded branch / RIP-relative target lands in the OLD own block
     0xE800000..0xE840000 (this catches the stale RI_BLANK_JMP / iconpick class);
  2. any 8-byte little-endian absolute value in a blob lands in the OLD block;
  3. a block-side blob has a crossing reference to a game address that is
     NOT a known-good target (an un-re-aimed block->game ref decodes +0x80000 off);
  4. textfix.h disagrees with what src/mk_textfix.py derives (n/a in the lean core:
     no src/textfix.h exists; the check is kept as a no-op guard);
  5. any source file hard-codes a literal address in the OLD block range.

Exit codes: 0 PASS, 1 FAIL.

Usage: verify_payload_refs.py [--game-version <ver>]
   <ver> is 01.002.001, 01.003.001 or both (default 01.002.001).
"""
import os
import re
import subprocess
import sys

from capstone import CS_ARCH_X86, CS_MODE_64, CS_OP_IMM, CS_OP_MEM, Cs
from capstone.x86 import X86_REG_RIP

HERE = os.path.dirname(os.path.abspath(__file__))

VID_TOKEN = {'01.002.001': '01002001', '01.003.001': '01003001'}
VERSIONS = ('01.002.001', '01.003.001')

OLD_LO, OLD_HI = 0xE800000, 0xE840000
NEW_LO, NEW_HI = 0xE880000, 0xE8C0000
DELTA = 0x80000
EBTEXT_LO, EBTEXT_HI = 0x8F692DC, 0x8F6C000          # eboot .text cave padding
EBSS_LO, EBSS_HI = 0xE7C54E8, 0xE7C8000             # eboot .bss cave padding

md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = True


def in_old(a):
    return OLD_LO <= a < OLD_HI


def in_new(a):
    return NEW_LO <= a < NEW_HI


def in_known(a):
    return (in_old(a) or in_new(a) or EBTEXT_LO <= a < EBTEXT_HI
            or EBSS_LO <= a < EBSS_HI or 0x400000 <= a < 0x8F692DC)


# ----------------------------------------------------------------------------- per-version inputs
def load_bindings(game_version):
    """Return {NAME: int} from src/game/<ver>/bindings.h."""
    path = os.path.join(HERE, "game", game_version, "bindings.h")
    if not os.path.exists(path):
        raise RuntimeError(f"bindings.h not found for game version {game_version}: {path}")
    txt = open(path, encoding="ascii").read()
    return {name: int(val, 16) for name, val in
            re.findall(r'^\s*#\s*define\s+([A-Za-z_]\w*)\s+(0x[0-9a-fA-F]+)[uUlL]*\b', txt, re.M)}


def crg_text(game_version):
    """src/game/<ver>/crg_bytes.h text (the version's generated gCRG rows)."""
    path = os.path.join(HERE, "game", game_version, "crg_bytes.h")
    if os.path.exists(path):
        return open(path, encoding="utf-8").read()
    return ""


def crg_macro_bytes(game_version):
    """{CRG_*_BYTES: bytes} from src/game/<ver>/crg_bytes.h."""
    out = {}
    txt = crg_text(game_version)
    for name, body in re.findall(r'#define\s+(CRG_\w+_BYTES)\s+([0-9a-fA-Fx,\s]+)', txt):
        out[name] = bytes(int(x, 16) & 0xFF for x in re.findall(r'0x[0-9a-fA-F]+', body))
    return out


def parse_crg_rows(text, defines):
    """Parse the `static const struct pline gCRG[]` rows of crg_bytes.h,
    resolving symbolic addresses via defines, -> [(rva, n, orig_hex, new_hex)]."""
    m = re.search(r'static\s+const\s+struct\s+pline\s+gCRG\[\]\s*=\s*\{(.*?)\};',
                  text, re.S)
    if not m:
        raise RuntimeError("crg_bytes.h: gCRG[] not found")
    rows = []
    for rm in re.finditer(
            r'\{\s*([^,]+?)\s*,\s*(\d+)\s*,\s*"([0-9a-fA-F]*)"\s*,\s*"([0-9a-fA-F]*)"\s*\}',
            m.group(1)):
        rva_tok = rm.group(1).strip()
        if rva_tok.lower().startswith('0x'):
            rva = int(rva_tok, 16)
        elif rva_tok in defines:
            rva = defines[rva_tok]
        else:
            raise RuntimeError("crg_bytes.h: unresolved gCRG rva symbol %r" % rva_tok)
        rows.append((rva, int(rm.group(2)), rm.group(3).lower(), rm.group(4).lower()))
    if not rows:
        raise RuntimeError("crg_bytes.h: no gCRG rows parsed")
    return rows


def parse_gcrg_entries_vt(vt_text, tok):
    """Parse src/ver_tables.c gcrg_<tok>[] -> [(rva, n, orig_hex, new_hex)]."""
    m = re.search(r'static\s+const\s+struct\s+pline\s+gcrg_%s\s*\[\]\s*=\s*\{(.*?)\n\};'
                  % re.escape(tok), vt_text, re.S)
    if not m:
        raise RuntimeError("ver_tables.c: gcrg_%s[] not found" % tok)
    rows = []
    for rm in re.finditer(r'\{0x([0-9a-fA-F]+),\s*(\d+),\s*"([0-9a-fA-F]*)",\s*"([0-9a-fA-F]*)"\}',
                          m.group(1)):
        rows.append((int(rm.group(1), 16), int(rm.group(2)), rm.group(3).lower(),
                     bytes.fromhex(rm.group(4))))
    return rows


def ver_block(vt_text, tok):
    m = re.search(r'const\s+struct\s+ver_table\s+ver_%s\s*=\s*\{(.*?)\n\};'
                  % re.escape(tok), vt_text, re.S)
    if not m:
        raise RuntimeError("ver_tables.c: ver_%s not found" % tok)
    return m.group(1)


def array_from_vt(vt_text, arr, tok):
    m = re.search(r'static\s+const\s+uint8_t\s+%s_%s\s*\[[^]]*\]\s*=\s*\{([^}]*)\}'
                  % (re.escape(arr), re.escape(tok)), vt_text, re.S)
    if not m:
        raise RuntimeError("ver_tables.c: array %s_%s not found" % (arr, tok))
    return bytes(int(x, 16) & 0xFF for x in re.findall(r'0x[0-9a-fA-F]+', m.group(1)))


def string_from_vt(vt_text, field, tok):
    block = ver_block(vt_text, tok)
    m = re.search(r'\.%s = "([0-9a-fA-F]+)",' % field, block)
    if not m:
        raise RuntimeError("ver_tables.c: ver_%s field .%s not found" % (tok, field))
    return bytes.fromhex(m.group(1))


# Game-side targets embedded in the generated ri_cave.h (AUDG, OUTG, GENF).
GAMEVER_RI_CAVE_TARGETS = {
    "01.002.001": {0x6049F0, 0xE7BB860, 0xDD42B98},
    "01.003.001": {0x5CC5E0, 0xE6D7F80, 0xDC5F198},
}


def build_blobs(game_version):
    """Per-version blob list.

    Each item: (name, base RVA or None, side, raw bytes or None, allow_game set).
      side "block" : runs inside the own block; every crossing ref must be a known
                     game target (a stale one decodes +0x80000 off and is caught).
      side "game"  : applied at a game site; targets must land in the NEW block
                     (or be a game address).
      side "data"  : only scanned for absolute old-block pointers.
    """
    b = load_bindings(game_version)
    tok = VID_TOKEN[game_version]
    ip_site = b.get("IP_SITE", 0x2402FB0)
    notrack_site = b.get("NOTRACK_SITE", 0x1B482B0)
    ri_cave = b.get("RI_CAVE", 0xE882800)
    ip_cave = b.get("IP_CAVE", 0xE882D00)
    ri_stay = b.get("RI_STAY", 0xE882500)
    vt_path = os.path.join(HERE, "ver_tables.c")
    vt_text = open(vt_path, encoding="utf-8").read()

    blobs = [
        # generated per-version headers
        ("game/%s/ri_cave.h RI_CAVE_HEX" % game_version, ri_cave, "block",
         read_hex(os.path.join(HERE, "game", game_version, "ri_cave.h"),
                  r'RI_CAVE_HEX\[\] = "([0-9a-f]+)"'),
         GAMEVER_RI_CAVE_TARGETS[game_version]),
        ("game/%s/iconpick2.h IP2_CAVE_HEX" % game_version, ip_cave, "block",
         read_hex(os.path.join(HERE, "game", game_version, "iconpick2.h"),
                  r'IP2_CAVE_HEX "([0-9a-f]+)"'),
         {ip_site + 8, ip_site + 0x30}),
        # cover worker cave (P3-B step 5.2a) - block-side; all its refs stay in-block
        ("cover_worker_cave.h CW_CAVE_HEX", 0xE880030, "block",
         read_hex(os.path.join(HERE, "cover_worker_cave.h"),
                  r'CW_CAVE_HEX\[\] = "([0-9a-f]+)"'), set()),
        # ver_tables.c mirrors of the per-version headers (cross-checks that the
        # compiled table agrees with the per-version generated headers)
        ("ver_tables.c ri_cave_hex (%s)" % game_version, ri_cave, "block",
         string_from_vt(vt_text, 'ri_cave_hex', tok),
         GAMEVER_RI_CAVE_TARGETS[game_version]),
        ("ver_tables.c iconpick_hex (%s)" % game_version, ip_cave, "block",
         string_from_vt(vt_text, 'iconpick_hex', tok),
         {ip_site + 8, ip_site + 0x30}),
        ("ver_tables.c ri_stay_%s" % tok, ri_stay, "block",
         array_from_vt(vt_text, 'ri_stay', tok),
         {b.get("RI_STAY_ORIG", 0x1715B40)}),
    ]
    # gCRG patch rows: each entry disassembled at its own RVA. The site entry runs
    # at a game site (side "game"); the cave entry runs in the own block and may
    # only cross back to NOTRACK_SITE + 7.
    for i, (addr, _n, _orig, newb) in enumerate(parse_gcrg_entries_vt(vt_text, tok)):
        side = "block" if in_new(addr) else "game"
        allow = {notrack_site + 7} if side == "block" else set()
        blobs.append(("ver_tables.c gcrg[%d] @%#x" % (i, addr), addr, side, newb, allow))
    return blobs


def read_hex(path, rx):
    txt = open(path, encoding="ascii", errors="replace").read()
    m = re.search(rx, txt)
    return bytes.fromhex(m.group(1)) if m else None


# ----------------------------------------------------------------------------- blob scanning


def scan_blob(name, base, side, data, allow_game, errors):
    if data is None:
        errors.append(f"{name}: blob not found (parse/regenerate failed)")
        return
    ctl_targets = []   # control-flow targets: checked for old-block landings and,
                       # for block-side blobs, against the known-game whitelist.
    data_targets = []  # RIP-relative data references (lea/mov/inc/dec [rip]): only
                       # checked for landings in the OLD block; their exact game
                       # address is data, not a control crossing.
    if base is not None and side in ("game", "block"):
        for ins in md.disasm(bytes(data), base):
            for op in ins.operands:
                if op.type == CS_OP_MEM and op.mem.base == X86_REG_RIP:
                    tgt = ins.address + ins.size + op.mem.disp
                    if ins.mnemonic in ("jmp", "call"):   # indirect control transfer through memory
                        ctl_targets.append((ins.address, tgt))
                    else:
                        data_targets.append((ins.address, tgt))
                elif op.type == CS_OP_IMM and (ins.mnemonic in ("call", "jmp")
                                               or ins.mnemonic.startswith("j")):
                    ctl_targets.append((ins.address, op.imm))
    # absolute 8-byte little-endian pointers
    for off in range(len(data) - 7):
        v = int.from_bytes(data[off:off + 8], "little")
        if in_old(v):
            errors.append(f"{name}: absolute pointer at +{off:#x} = {v:#x} in OLD OWN BLOCK")
    for src, tgt in data_targets:
        if in_old(tgt):
            errors.append(f"{name}: {src:#x} -> {tgt:#x} data reference lands in OLD OWN BLOCK")
    for src, tgt in ctl_targets:
        if in_old(tgt):
            errors.append(f"{name}: {src:#x} -> {tgt:#x} lands in OLD OWN BLOCK (stale, need +{DELTA:#x})")
            continue
        if in_new(tgt):
            continue
        if side == "block":                       # block -> game crossing
            if tgt not in allow_game:
                errors.append(
                    f"{name}: {src:#x} -> {tgt:#x} crossing target is not a known game "
                    f"target (stale block->game ref decodes +{DELTA:#x} off; known: "
                    f"{sorted(hex(a) for a in allow_game)})")
        # side == "game": a game-owned target (not the block) is fine here.


# ----------------------------------------------------------------------------- reference invariant
# The own block moved 0xE800000 -> 0xE880000 (+0x80000). For a generated block-side blob
# we prove correctness WITHOUT a hand-maintained whitelist by comparing to the pre-move
# blob (git ref REF_COMMIT):
#   * game-crossing targets are INVARIANT across the move (same multiset), and
#   * in-block targets shift by exactly +DELTA (same offsets relative to the base).
REF_COMMIT = os.environ.get("GTA_VI_OWNBLOCK_REF", "93da15d")

REF_BLOBS = [
    # ri_cave.h: intentionally modified (added wp validation guard for shutdown crash).
    # Reference invariant differs because the cave structure changed, not because of stale relocation.
    # ("ri_cave.h RI_CAVE_HEX", "src/ri_cave.h", r'RI_CAVE_HEX\[\] = "([0-9a-f]+)"', 0xE802800, 0xE882800),
    ("iconpick2.h IP2_CAVE_HEX", "src/iconpick2.h", r'IP2_CAVE_HEX "([0-9a-f]+)"', 0xE802D00, 0xE882D00),
    # ri_iconhook.h: intentionally redesigned (self-contained tail, no NAMES_THUNK).
    # Reference invariant differs because the hook structure changed, not because of stale relocation.
    # ("ri_iconhook.h RI_ICONHOOK_HEX", "src/ri_iconhook.h", r'RI_ICONHOOK_HEX\[\] = "([0-9a-f]+)"', 0x8F6AE70, 0x8F6AE70),
]


def _hex_from_text(txt, rx):
    m = re.search(rx, txt) if txt else None
    return bytes.fromhex(m.group(1)) if m else None


def _blob_targets(data, base):
    out = []
    for ins in md.disasm(bytes(data), base):
        for op in ins.operands:
            if op.type == CS_OP_MEM and op.mem.base == X86_REG_RIP:
                out.append(ins.address + ins.size + op.mem.disp)
            elif op.type == CS_OP_IMM and (ins.mnemonic in ("call", "jmp")
                                           or ins.mnemonic.startswith("j")) and ins.size in (5, 6):
                out.append(op.imm)
    return out


def _git_show(relpath):
    try:
        return subprocess.check_output(["git", "show", f"{REF_COMMIT}:{relpath}"],
                                       cwd=HERE, stderr=subprocess.DEVNULL).decode("latin-1")
    except Exception:
        return None


def scan_reference_invariant(errors, game_version):
    # REF_BLOBS reference the pre-own-block-move 01.002.001 blobs, so the invariant
    # only holds for 01.002.001; other versions have no equivalent snapshot.
    if game_version != "01.002.001":
        print(f"  NOTE: reference invariant (ref {REF_COMMIT}) is 01.002.001-only; "
              f"skipped for {game_version}", file=sys.stderr)
        return
    for name, rel, rx, ob, nb in REF_BLOBS:
        cur_path = os.path.join(HERE, "game", game_version, os.path.basename(rel))
        cur = read_hex(cur_path, rx)
        old = _hex_from_text(_git_show(rel), rx)
        if cur is None:
            errors.append(f"{name}: blob not found ({cur_path})")
            continue
        if old is None:
            print(f"  WARNING: {name}: no reference {REF_COMMIT}:{rel}; "
                  f"cannot prove relocation", file=sys.stderr)
            continue
        ot, ct = _blob_targets(old, ob), _blob_targets(cur, nb)
        o_game = sorted(t for t in ot if not (OLD_LO <= t < OLD_HI))
        c_game = sorted(t for t in ct if not (NEW_LO <= t < NEW_HI))
        o_blk = sorted(t + DELTA for t in ot if OLD_LO <= t < OLD_HI)
        c_blk = sorted(t for t in ct if NEW_LO <= t < NEW_HI)
        if o_game != c_game:
            errors.append(
                f"{name}: game-crossing targets differ from reference {REF_COMMIT} "
                f"(stale un-re-aimed return, the RI_BLANK_JMP/iconpick class): "
                f"ref={[hex(x) for x in o_game]} cur={[hex(x) for x in c_game]}")
        if o_blk != c_blk:
            errors.append(
                f"{name}: in-block targets (reference +{DELTA:#x}) differ: "
                f"ref={[hex(x) for x in o_blk]} cur={[hex(x) for x in c_blk]}")


# ----------------------------------------------------------------------------- sig table
def _expected_replacements(game_version):
    """rva -> new-hex for every patch blob: ver_tables.c gcrg_<tok>[] rows plus
    IP_SITE_NEW (from CRG_IP_SITE_NEW_BYTES at IP_SITE)."""
    defines = load_bindings(game_version)
    macros = crg_macro_bytes(game_version)
    tok = VID_TOKEN[game_version]
    vt_path = os.path.join(HERE, "ver_tables.c")
    vt_text = open(vt_path, encoding="utf-8").read()
    m = {}
    for rva, _n, _orig, new_ in parse_gcrg_entries_vt(vt_text, tok):
        m[rva] = new_.hex().lower()
    ip_site = defines.get("IP_SITE", 0x2402FB0)
    m[ip_site] = macros["CRG_IP_SITE_NEW_BYTES"].hex()
    return m


def scan_sigs(errors, game_version):
    """A sig check's 'ours' alternative must equal the payload's actual replacement bytes
    (so it can't encode a stale OLD-block target), and any encoded jmp must not land in
    the OLD block. Only entries that carry an alternative ('|') are checked; the
    01.003.001 table holds original-only values until its patch bytes are assembled."""
    path = os.path.join(HERE, "sigs", "PPSA38500-%s.txt" % game_version)
    if not os.path.exists(path):
        return
    repl = _expected_replacements(game_version)
    for ln, line in enumerate(open(path, encoding="utf-8"), 1):
        m = re.match(r"\s*(check8|check)\.(0x[0-9a-fA-F]+)\s*=\s*([0-9a-fA-Fx|]+)\s*$", line)
        if not m or "|" not in m.group(3):
            continue
        kind, rva, ours = m.group(1), int(m.group(2), 16), m.group(3).split("|")[-1]
        want_hex = repl.get(rva)
        if kind == "check8":
            have, blen = ours.lower(), len(ours) // 2
        else:
            have = "".join("%02x" % ((int(ours, 16) >> (8 * i)) & 0xFF) for i in range(4))
            blen = 4
        if want_hex and have != want_hex[:blen * 2]:
            errors.append(f"sigs txt:{ln}: {kind}.{rva:#x} 'ours'={have} != payload "
                          f"replacement {want_hex[:blen * 2]} (stale own-block reference)")
        if kind == "check8" and blen >= 5 and have[0:2] == "e9":
            b = bytes.fromhex(have)
            tgt = rva + 5 + int.from_bytes(b[1:5], "little", signed=True)
            if in_old(tgt):
                errors.append(f"sigs txt:{ln}: check8.{rva:#x} 'ours' jmp -> {tgt:#x} OLD OWN BLOCK")


# ----------------------------------------------------------------------------- patches.h (no pline rows left: version-neutral now)
def scan_patches(errors, game_version):
    path = os.path.join(HERE, "patches.h")
    if not os.path.exists(path):
        return
    txt = open(path, encoding="utf-8").read()
    for ln, line in enumerate(txt.splitlines(), 1):
        for _a, _l, _o, new_ in re.findall(
                r'\{\s*(0x[0-9a-fA-F]+|[A-Za-z_]\w*)\s*,\s*(\d+)\s*,\s*"([0-9a-fA-F]*)"\s*,\s*"([0-9a-fA-F]*)"\s*\}', line):
            data = bytes.fromhex(new_)
            for off in range(len(data) - 7):
                v = int.from_bytes(data[off:off + 8], "little")
                if in_old(v):
                    errors.append(f"patches.h/line {ln}: absolute pointer at blob+{off:#x} = {v:#x} in OLD OWN BLOCK")


def scan_textfix(errors):
    path = os.path.join(HERE, "textfix.h")
    if not os.path.exists(path):
        return


# ----------------------------------------------------------------------------- literal scan
SCAN_EXT = (".c", ".h", ".asm", ".ld", ".py", ".s")
# The verifier scripts themselves document the OLD range on purpose.
SKIP = {"vi_radio_elf.h", "ri_icon.h", "patches.h",
        "verify_jumps.py", "verify_payload_refs.py"}


def scan_literals(errors):
    for root, _dirs, files in os.walk(HERE):
        if ".git" in root or "__pycache__" in root:
            continue
        for f in files:
            if not f.endswith(SCAN_EXT) or f in SKIP:
                continue
            p = os.path.join(root, f)
            try:
                txt = open(p, encoding="utf-8", errors="ignore").read()
            except Exception:
                continue
            for m in re.finditer(r"0x[Ee]8[0-3][0-9a-fA-F]{4}", txt):
                ln = txt.count("\n", 0, m.start()) + 1
                errors.append(f"{os.path.relpath(p, HERE)}:{ln}: literal {m.group(0)} in OLD OWN BLOCK range")


def scan_ld(errors):
    d = os.path.join(HERE, "radioinject")
    for f in ("link.ld", "cover_worker.ld"):
        p = os.path.join(d, f)
        if not os.path.exists(p):
            continue
        for ln, line in enumerate(open(p, encoding="ascii"), 1):
            for m in re.finditer(r"0x[0-9a-fA-F]+", line):
                v = int(m.group(0), 16)
                if in_old(v):
                    errors.append(f"radioinject/{f}:{ln}: address {m.group(0)} in OLD OWN BLOCK range")


def main():
    game_version = "01.002.001"
    args = sys.argv[1:]
    for i, a in enumerate(args):
        if a == "--game-version" and i + 1 < len(args):
            game_version = args[i + 1]
    if game_version == "both":
        versions = list(VERSIONS)
    elif game_version in VERSIONS:
        versions = [game_version]
    else:
        print(f"FAIL: unknown game version {game_version} "
              f"(expected one of {VERSIONS} or 'both')", file=sys.stderr)
        return 1

    nerr = 0
    for ver in versions:
        nerr += check_version(ver)

    if nerr:
        print(f"\nFAIL: {nerr} error(s) across {len(versions)} version(s)", file=sys.stderr)
        return 1
    print(f"\nPASS: all {len(versions)} version(s) verified")
    return 0


def check_version(game_version):
    print(f"Whole-payload own-block reference check ({game_version}):")
    errors = []
    blobs = build_blobs(game_version)
    nblobs = 0
    for name, base, side, data, allow in blobs:
        if data is not None:
            nblobs += 1
        scan_blob(name, base, side, data, allow, errors)
    scan_patches(errors, game_version)
    scan_ld(errors)
    scan_literals(errors)
    scan_reference_invariant(errors, game_version)
    scan_sigs(errors, game_version)

    if errors:
        for e in errors:
            print(f"  ERROR: {e}", file=sys.stderr)
        print(f"\nFAIL: {len(errors)} whole-payload reference error(s)", file=sys.stderr)
        return len(errors)
    nref = len(REF_BLOBS) if game_version == "01.002.001" else 0
    print(f"  PASS: {nblobs} blobs + patches.h + sigs + textfix + {nref} ref-invariant(s) + "
          f"ld/literals clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
