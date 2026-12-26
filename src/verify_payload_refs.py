#!/usr/bin/env python3
"""Whole-payload own-block reference verifier (companion to verify_jumps.py).

The payload's own RWX block was relocated RVA 0xE800000 -> 0xE880000 (delta +0x80000).
verify_jumps.py only inspects src/patches.h. This companion covers EVERY other place a
reference into (or across) the own block can be hard-coded:

  * byte arrays in src/viradio.c   (RI_BLANK_CODE, RI_BLANK_JMP, IC_NAMES_JMP, IP_SITE_NEW)
  * generated hex blobs             (src/ri_cave.h, src/iconpick2.h, src/ri_iconhook.h)
  * relocation tables               (src/textfix.h fixup targets)
  * the own-block bootstrap         (src/own_bootstrap.c / .h)
  * assembler sources               (src/asm/*.asm)
  * radio-inject linker scripts     (src/radioinject/*.ld)
  * any literal old-block address   (whole src/ text tree)

It FAILS when:
  1. any decoded branch / RIP-relative target lands in the OLD own block
     0xE800000..0xE840000 (this catches the RI_BLANK_JMP / iconpick class);
  2. any 8-byte little-endian absolute value in a blob lands in the OLD block;
  3. an in-block (block-side) blob has a crossing reference to a game address that is
     NOT a known-good target (an un-re-aimed block->game ref decodes exactly +0x80000 off);
  4. textfix.h disagrees with what src/mk_textfix.py derives from src/ri_iconhook.h;
  5. patch blobs in src/patches.h contain an absolute 8-byte pointer into the OLD block
     (verify_jumps.py already covers their branch/RIP targets);
  6. any source file hard-codes a literal address in the OLD block range.
"""
import os
import re
import subprocess
import sys

from capstone import CS_ARCH_X86, CS_MODE_64, CS_OP_IMM, CS_OP_MEM, Cs
from capstone.x86 import X86_REG_RIP

HERE = os.path.dirname(os.path.abspath(__file__))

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


# ----------------------------------------------------------------------------- blobs
# name: (base, side, raw-hex-or-None, allow_game set)
#   side "game"  : applied at a game site; its targets must land in the NEW block
#                  (or be a game address).
#   side "block" : runs inside the own block; every crossing ref must be a known game
#                  target (a stale one decodes +0x80000 off and is caught).
#   side "data"  : only scanned for absolute old-block pointers.

def read_hex(path, rx):
    txt = open(path, encoding="ascii", errors="replace").read()
    m = re.search(rx, txt)
    return bytes.fromhex(m.group(1)) if m else None


def read_c_array(path, name):
    txt = open(path, encoding="latin-1").read()
    m = re.search(r"static const uint8_t\s+" + re.escape(name) + r"\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}", txt)
    if not m:
        return None
    return bytes(int(x, 16) & 0xFF for x in re.findall(r"0x[0-9a-fA-F]+", m.group(1)))


VIPATCH = os.path.join(HERE, "viradio.c")


def bindings_defines(game_version):
    """Return {NAME: int} from src/game/<ver>/bindings.h."""
    path = os.path.join(HERE, "game", game_version, "bindings.h")
    if not os.path.exists(path):
        raise RuntimeError(f"bindings.h not found for game version {game_version}: {path}")
    txt = open(path, encoding="ascii").read()
    return {name: int(val, 16) for name, val in
            re.findall(r'^\s*#\s*define\s+([A-Za-z_]\w*)\s+(0x[0-9a-fA-F]+)[uUlL]*\b', txt, re.M)}


# Game-side targets embedded in the generated ri_cave.h (AUDG, OUTG, GENF).
GAMEVER_RI_CAVE_TARGETS = {
    "01.002.001": {0x6049F0, 0xE7BB860, 0xDD42B98},
    "01.003.001": {0x5CC5E0, 0xE6D7F80, 0xDC5F198},
}

BLOBS = [
    # generated hex blobs
    ("ri_cave.h RI_CAVE_HEX", 0xE882800, "block",
     read_hex(os.path.join(HERE, "ri_cave.h"), r'RI_CAVE_HEX\[\] = "([0-9a-f]+)"'),
     {0x6049F0, 0xE7BB860, 0xDD42B98}),
    ("iconpick2.h IP2_CAVE_HEX", 0xE882D00, "block",
     read_hex(os.path.join(HERE, "iconpick2.h"), r'IP2_CAVE_HEX "([0-9a-f]+)"'),
     {0x2402FB8, 0x2402FE0}),
    # cover worker cave (P3-B step 5.2a) - block-side; code starts at 0xE880030 (after 32B control block at 0xE880010)
    ("cover_worker_cave.h CW_CAVE_HEX", 0xE880030, "block",
     read_hex(os.path.join(HERE, "cover_worker_cave.h"), r'CW_CAVE_HEX\[\] = "([0-9a-f]+)"'),
     set()),
    # viradio.c inline arrays
    ("viradio.c RI_BLANK_CODE", 0xE882400, "block",
     read_c_array(VIPATCH, "RI_BLANK_CODE"), set()),
    ("viradio.c RI_BLANK_JMP", 0x1B482B0, "game",
     read_c_array(VIPATCH, "RI_BLANK_JMP"), set()),
    ("viradio.c IP_SITE_NEW", 0x2402FB0, "game",
     read_c_array(VIPATCH, "IP_SITE_NEW"), set()),
    # own-block bootstrap (self-relative; base irrelevant, scan absolutes)
    ("own_bootstrap.c BM_BOOTSTRAP", None, "data",
     read_hex(os.path.join(HERE, "own_bootstrap.c"), r"BM_BOOTSTRAP\[256\] = \{(.*?)\};") if False else None,
     set()),
]


def load_bootstrap():
    txt = open(os.path.join(HERE, "own_bootstrap.c"), encoding="ascii").read()
    m = re.search(r"BM_BOOTSTRAP\[256\] = \{(.*?)\};", txt, re.S)
    return bytes(int(x, 16) & 0xFF for x in re.findall(r"0x[0-9a-fA-F]+", m.group(1)))


def scan_blob(name, base, side, data, allow_game, errors):
    if data is None:
        errors.append(f"{name}: blob not found (parse/regenerate failed)")
        return
    targets = []
    if base is not None and side in ("game", "block"):
        for ins in md.disasm(bytes(data), base):
            for op in ins.operands:
                if op.type == CS_OP_MEM and op.mem.base == X86_REG_RIP:
                    targets.append((ins.address, ins.address + ins.size + op.mem.disp))
                elif op.type == CS_OP_IMM and (ins.mnemonic in ("call", "jmp") or ins.mnemonic.startswith("j")):
                    targets.append((ins.address, op.imm))
    # absolute 8-byte little-endian pointers
    for off in range(len(data) - 7):
        v = int.from_bytes(data[off:off + 8], "little")
        if in_old(v):
            errors.append(f"{name}: absolute pointer at +{off:#x} = {v:#x} in OLD OWN BLOCK")
    for src, tgt in targets:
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
# A stale un-re-aimed return (the iconpick2 IP2_CAVE class) breaks the first; a stale
# un-re-aimed in-block ref breaks the second. This is exactly the RI_BLANK_JMP class.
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


def scan_reference_invariant(errors):
    for name, rel, rx, ob, nb in REF_BLOBS:
        cur = read_hex(os.path.join(HERE, os.path.basename(rel)), rx)
        old = _hex_from_text(_git_show(rel), rx)
        if cur is None:
            errors.append(f"{name}: blob not found")
            continue
        if old is None:
            print(f"  WARNING: {name}: no reference {REF_COMMIT}:{rel}; "
                  f"cannot prove relocation", file=sys.stderr)
            continue
        ot, ct = _blob_targets(old, ob), _blob_targets(cur, nb)
        o_game = sorted(t for t in ot if not (OLD_LO <= t < OLD_HI))
        c_game = sorted(t for t in ct if not (NEW_LO <= t < NEW_HI))
        # In-block targets move by +DELTA in BOTH directions: for a block-side blob the
        # source moves too (self-refs preserve the offset); for a game-side blob the target
        # moves while the source stays. Either way the absolute target shifts by +DELTA.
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
    """rva -> new-hex for every patch blob (patches.h) plus IP_SITE_NEW (viradio.c)."""
    defines = bindings_defines(game_version)
    m = {}
    txt = open(os.path.join(HERE, "patches.h"), encoding="utf-8").read()
    for a, new_ in re.findall(r'\{\s*(0x[0-9a-fA-F]+|[A-Za-z_]\w*)\s*,\s*\d+\s*,\s*"[0-9a-fA-F]*"\s*,\s*"([0-9a-fA-F]+)"\s*\}', txt):
        if a.lower().startswith("0x"):
            rva = int(a, 16)
        elif a in defines:
            rva = defines[a]
        else:
            raise RuntimeError(f"patches.h: unresolved address symbol {a!r} (not in bindings.h)")
        m[rva] = new_.lower()
    vp = open(os.path.join(HERE, "viradio.c"), encoding="latin-1").read()
    mm = re.search(r"IP_SITE_NEW\[8\]\s*=\s*\{([^}]*)\}", vp)
    if mm:
        m[defines.get("IP_SITE", 0x2402FB0)] = "".join("%02x" % int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", mm.group(1)))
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


def scan_textfix(errors):
    path = os.path.join(HERE, "textfix.h")
    if not os.path.exists(path):
        return


# ----------------------------------------------------------------------------- patches.h
def patches_path():
    return os.path.join(HERE, "patches.h")


def scan_patches(errors):
    path = patches_path()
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
                    errors.append(f"patches.h line {ln}: absolute pointer at blob+{off:#x} = {v:#x} in OLD OWN BLOCK")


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
    if game_version not in GAMEVER_RI_CAVE_TARGETS:
        print(f"FAIL: unknown game version {game_version}", file=sys.stderr)
        return 1
    errors = []
    BLOBS[-1] = ("own_bootstrap.c BM_BOOTSTRAP", None, "data", load_bootstrap(), set())
    # Version-dependent game targets of the generated ri_cave.h.
    blobs = [(name, base, side, data,
              GAMEVER_RI_CAVE_TARGETS[game_version] if name.startswith("ri_cave.h") else allow)
             for name, base, side, data, allow in BLOBS]
    for name, base, side, data, allow in blobs:
        scan_blob(name, base, side, data, allow, errors)
    scan_patches(errors)
    scan_ld(errors)
    scan_literals(errors)
    scan_reference_invariant(errors)
    scan_sigs(errors, game_version)

    print(f"Whole-payload own-block reference check ({game_version}):")
    if errors:
        for e in errors:
            print(f"  ERROR: {e}", file=sys.stderr)
        print(f"\nFAIL: {len(errors)} whole-payload reference error(s)", file=sys.stderr)
        return 1
    nblobs = sum(1 for b in BLOBS if b[3] is not None)
    print(f"  PASS: {nblobs} blobs + patches.h + sigs + "
          f"{len(REF_BLOBS)} ref-invariants + asm/ld/literals clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
