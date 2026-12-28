#!/usr/bin/env python3
"""
Verify all jumps in the per-version gCRG patch rows (single-ELF layout).

The gCRG rows moved out of src/patches.h into the generated per-version tables:
  * src/ver_tables.c    -> gcrg_01002001[] / gcrg_01003001[] (plus the
     ri_blank_jmp_*/ic_names_jmp_*/ip_site_new_* byte arrays)
  * src/game/<ver>/crg_bytes.h -> gCRG[] rows + CRG_*_BYTES macros

For one game version (or --game-version both) the script checks:

  1. the gcrg_<tok>[] rows in src/ver_tables.c are exactly the gCRG[] rows of
     that version's src/game/<ver>/crg_bytes.h, in the same order
     (RVA, length, original bytes, replacement bytes);
  2. the ri_blank_jmp_<tok> / ic_names_jmp_<tok> / ip_site_new_<tok> byte
     arrays in src/ver_tables.c agree with that version's
     CRG_RI_BLANK_JMP_BYTES / CRG_IC_NAMES_JMP_BYTES / CRG_IP_SITE_NEW_BYTES
     macros;
  3. every branch / RIP-relative target inside each gcrg "new" blob lands in a
     known mapped zone, nothing targets the OLD own block
     0xE800000..0xE840000, and jumps from game code into the own block land
     exactly on known cave entry points.

Exit codes: 0 PASS, 1 FAIL. Warnings are printed but do not fail.

Usage: verify_jumps.py [--game-version <ver>]
   <ver> is 01.002.001, 01.003.001 or both (default 01.002.001).
"""
import re
import sys
import os
from capstone import CS_ARCH_X86, CS_MODE_64, CS_OP_IMM, CS_OP_MEM, Cs
from capstone.x86 import X86_REG_RIP

HERE = os.path.dirname(os.path.abspath(__file__))

VID_TOKEN = {'01.002.001': '01002001', '01.003.001': '01003001'}
VERSIONS = ('01.002.001', '01.003.001')

# Known mapped zones (from caves.map and the bindings)
ZONES = {
    "text": (0x8F692DC, 0x8F6C000),      # eboot .text caves
    "bss": (0xE7C54E8, 0xE7C8000),       # eboot .bss caves
    "own": (0xE880000, 0xE8C0000),       # payload own RWX block
    # Game code zones (not in caves.map but valid targets)
    "game_text": (0x400000, 0x8F692DC),   # main eboot .text (roughly)
    "game_data": (0xE7C0000, 0xE7C8000),  # main eboot .data/.bss (roughly)
}

# The OLD own block range that should never be targeted
OLD_OWN_START = 0xE800000
OLD_OWN_END = 0xE840000

# The NEW own block range
NEW_OWN_START = 0xE880000
NEW_OWN_END = 0xE8C0000

# Exact cave entry points in the own block (from caves.map reservations)
# These are the ONLY valid targets for jumps FROM GAME CODE into the own block.
OWN_CAVE_ENTRIES = {
    # Custom radio (gCRG)
    0xE882170,
    # Custom radio other caves
    0xE882300, 0xE882400, 0xE882800, 0xE882C00, 0xE882C80, 0xE882D00,
    # Cover worker probe (P3-B step 5.2a) - worker entry at 0xE880030 (after 32B control block at 0xE880010)
    0xE880030,
}

# Groups whose blobs live in the own block and must have all crossing refs
# correctly transformed. In the single-ELF layout the gCRG rows live in
# src/ver_tables.c as gcrg_01002001[] / gcrg_01003001[].
OWN_BLOCK_GROUPS = {"gCRG", "gcrg_01002001", "gcrg_01003001"}

# The relocation delta (kept for the stale-relocation shape check)
DELTA = 0x80000

BRANCH_MNEMONICS = {"call", "jmp", "jrcxz", "jecxz", "loop", "loope", "loopne"}


def _is_branch(mnemonic):
    return mnemonic in BRANCH_MNEMONICS or mnemonic.startswith('j')


def zone_of(addr):
    for z, (lo, hi) in ZONES.items():
        if lo <= addr < hi:
            return z
    return None


def in_old_own(addr):
    return OLD_OWN_START <= addr < OLD_OWN_END


def in_new_own(addr):
    return NEW_OWN_START <= addr < NEW_OWN_END


def in_game_zone(addr):
    z = zone_of(addr)
    return z in ("game_text", "game_data")


def in_any_known_zone(addr):
    return zone_of(addr) is not None


def is_own_block_group(group):
    return group in OWN_BLOCK_GROUPS


def load_bindings(game_version):
    """Return {NAME: int} for #define NAME 0x... in src/game/<ver>/bindings.h."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        "game", game_version, "bindings.h")
    if not os.path.exists(path):
        raise RuntimeError(f"bindings.h not found for game version {game_version}: {path}")
    txt = open(path, encoding="ascii").read()
    return {name: int(val, 16) for name, val in
            re.findall(r'^\s*#\s*define\s+([A-Za-z_]\w*)\s+(0x[0-9a-fA-F]+)[uUlL]*\b', txt, re.M)}


def parse_crg_macros(text):
    """{CRG_*_BYTES: bytes} from src/game/<ver>/crg_bytes.h."""
    out = {}
    for name, body in re.findall(r'#define\s+(CRG_\w+_BYTES)\s+([0-9a-fA-Fx,\s]+)', text):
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


def parse_patches_h(path, defines=None, extra_text=""):
    """Parse pline entries from a source text (path + extra_text concatenated).

    Each entry: group (the array name), addr, len, orig/new bytes, line.
    Symbolic addresses are resolved via defines.
    """
    defines = defines or {}
    src = open(path, encoding="utf-8").read()
    if extra_text:
        src = src + "\n" + extra_text

    group_names = dict(re.findall(r'\{\s*"([^"]+)"\s*,\s*\d+\s*,\s*[^,]+,\s*(\w+)\s*\}', src))
    owner_of = {arr: name for name, arr in group_names.items()}

    entries = []
    current_group = None
    for n, line in enumerate(src.splitlines(), 1):
        m = re.match(r"\s*static const struct pline (\w+)\[\]", line)
        if m:
            current_group = m.group(1)
        for a, ln, orig, new_ in re.findall(r'\{\s*(0x[0-9a-fA-F]+|[A-Za-z_]\w*)\s*,\s*(\d+)\s*,\s*"([0-9a-fA-F]*)"\s*,\s*"([0-9a-fA-F]*)"\s*\}', line):
            if a.lower().startswith('0x'):
                a = int(a, 16)
            elif a in defines:
                a = defines[a]
            else:
                raise RuntimeError(f"{path}:{n}: unresolved address symbol {a!r} (not in bindings.h)")
            ln = int(ln)
            entries.append({
                'group': current_group,
                'owner': owner_of.get(current_group, 'unknown'),
                'addr': a,
                'len': ln,
                'orig': bytes.fromhex(orig) if orig else b'',
                'new': bytes.fromhex(new_) if new_ else b'',
                'line': n
            })
    return entries


def parse_jmp_array(vt_text, arr, tok):
    """Parse `static const uint8_t <arr>_<tok>[...] = { ... };` from ver_tables.c."""
    m = re.search(r'static\s+const\s+uint8_t\s+%s_%s\s*\[[^]]*\]\s*=\s*\{([^}]*)\}'
                  % (re.escape(arr), re.escape(tok)), vt_text, re.S)
    if not m:
        raise RuntimeError("ver_tables.c: array %s_%s not found" % (arr, tok))
    return bytes(int(x, 16) & 0xFF for x in re.findall(r'0x[0-9a-fA-F]+', m.group(1)))


def disasm_and_find_jumps(entries):
    """Disassemble all code blobs and find all jumps/calls with their targets."""
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = True

    all_jumps = []

    for e in entries:
        code = e['new']
        if not code:
            continue
        addr = e['addr']

        # Skip BSS zone (data, not code)
        if ZONES['bss'][0] <= addr < ZONES['bss'][1]:
            continue

        try:
            for ins in md.disasm(code, addr):
                for op in ins.operands:
                    if op.type == CS_OP_MEM and op.mem.base == X86_REG_RIP:
                        target = ins.address + ins.size + op.mem.disp
                        all_jumps.append({
                            'type': 'rip_rel',
                            'ins_addr': ins.address,
                            'ins_size': ins.size,
                            'ins_bytes': bytes(ins.bytes),
                            'mnemonic': ins.mnemonic,
                            'op_str': ins.op_str,
                            'target': target,
                            'group': e['group'],
                            'owner': e['owner'],
                            'line': e['line']
                        })
                    elif op.type == CS_OP_IMM and _is_branch(ins.mnemonic):
                        target = op.imm
                        all_jumps.append({
                            'type': 'branch',
                            'ins_addr': ins.address,
                            'ins_size': ins.size,
                            'ins_bytes': bytes(ins.bytes),
                            'mnemonic': ins.mnemonic,
                            'op_str': ins.op_str,
                            'target': target,
                            'group': e['group'],
                            'owner': e['owner'],
                            'line': e['line']
                        })
        except Exception as ex:
            print(f"ERROR: Failed to disassemble at {addr:#x}: {ex}", file=sys.stderr)
            return None, [f"Disassembly failed at {addr:#x}: {ex}"]

    return all_jumps, []


def verify_jumps(jumps):
    """Verify all jump targets are in valid mapped zones."""
    errors = []
    warnings = []

    for j in jumps:
        target = j['target']
        source = j['ins_addr']
        ins_size = j['ins_size']
        src_zone = zone_of(source)
        tgt_zone = zone_of(target)
        group = j['group']
        is_own_group = is_own_block_group(group)

        # Check for targeting old own block (the M3.2 regression)
        if in_old_own(target):
            errors.append(
                f"{group} line {j['line']}: {source:#x} ({src_zone or 'game'}) "
                f"{j['mnemonic']} -> {target:#x} (OLD OWN BLOCK - UNMAPPED!)"
            )
            continue

        # HARDENED: For own-block groups, detect stale +/-0x80000 relocation on crossing refs.
        if is_own_group:
            source_in_own = in_new_own(source)
            target_in_own = in_new_own(target)
            source_in_game = in_game_zone(source)

            # Block->game crossing: the game target is invariant across the move, so a
            # stale (un-re-aimed) return lands exactly +/-0x80000 off.
            if source_in_own and in_game_zone(target):
                stale_up = (target + DELTA) & 0xFFFFFFFF
                stale_dn = (target - DELTA) & 0xFFFFFFFF
                if in_old_own(stale_up) or in_old_own(stale_dn):
                    errors.append(
                        f"{group} line {j['line']}: {source:#x} ({src_zone}) "
                        f"{j['mnemonic']} -> {target:#x} (STALE cave-return: game target off by "
                        f"+/-{DELTA:#x}; stale counterpart in OLD OWN BLOCK)"
                    )
                    continue

            # Game->block site jump: must land exactly on a cave entry.
            elif source_in_game and target_in_own and target not in OWN_CAVE_ENTRIES:
                errors.append(
                    f"{group} line {j['line']}: {source:#x} ({src_zone}) "
                    f"{j['mnemonic']} -> {target:#x} (STALE site jump / not a cave entry; "
                    f"nearest {min(OWN_CAVE_ENTRIES, key=lambda x: abs(x - target)):#x})"
                )
                continue

        # Check for targeting completely unknown address
        if not in_any_known_zone(target):
            warnings.append(
                f"{group} line {j['line']}: {source:#x} ({src_zone or 'game'}) "
                f"{j['mnemonic']} -> {target:#x} (unknown zone)"
            )
            continue

        # Verify own-block jumps FROM GAME CODE land EXACTLY on known cave entry points
        # Internal jumps within the own block (cave-to-cave or cave-internal) are allowed
        if tgt_zone == "own" and not in_new_own(source):
            if target not in OWN_CAVE_ENTRIES:
                errors.append(
                    f"{group} line {j['line']}: {source:#x} ({src_zone or 'game'}) "
                    f"{j['mnemonic']} -> {target:#x} (INSIDE OWN BLOCK BUT NOT A CAVE ENTRY! "
                    f"Nearest: {min(OWN_CAVE_ENTRIES, key=lambda x: abs(x - target)):#x})"
                )
            else:
                # Verify the instruction length is correct (5 for e9/e8 rel32 jumps)
                if j['mnemonic'] in ('jmp', 'call') and j['type'] == 'rip_rel':
                    if ins_size != 5:
                        warnings.append(
                            f"{group} line {j['line']}: {source:#x} {j['mnemonic']} "
                            f"has instruction size {ins_size}, expected 5 for rel32 jump"
                        )

    return errors, warnings


def check_version(game_version):
    """Run every check for one game version. Returns the error count."""
    tok = VID_TOKEN[game_version]
    print(f"Verifying jumps in src/ver_tables.c + src/game/{game_version}/crg_bytes.h "
          f"(game version {game_version})...")

    defines = load_bindings(game_version)

    # --- gCRG rows: src/ver_tables.c (this version) ---
    vtables_path = os.path.join(HERE, "ver_tables.c")
    vt_text = open(vtables_path, encoding="utf-8").read()
    all_entries = parse_patches_h(vtables_path, defines)
    entries = [e for e in all_entries if e['group'] == "gcrg_" + tok]
    if not entries:
        print(f"ERROR: no gcrg_{tok}[] entries found in {vtables_path}", file=sys.stderr)
        return 1
    print(f"  Parsed {len(entries)} gcrg entries")

    # --- crg_bytes.h: gCRG[] rows + CRG_*_BYTES macros for this version ---
    crg_path = os.path.join(HERE, "game", game_version, "crg_bytes.h")
    if not os.path.exists(crg_path):
        print(f"ERROR: {crg_path} not found", file=sys.stderr)
        return 1
    crg_text = open(crg_path, encoding="utf-8").read()
    try:
        ref_rows = parse_crg_rows(crg_text, defines)
    except RuntimeError as ex:
        print(f"ERROR: {ex}", file=sys.stderr)
        return 1
    macros = parse_crg_macros(crg_text)

    errors = []

    # 1. gcrg rows in ver_tables.c == gCRG rows in crg_bytes.h, same order.
    cur_rows = [(e['addr'], e['len'], e['orig'].hex(), e['new'].hex()) for e in entries]
    if cur_rows != ref_rows:
        for i, (cr, rr) in enumerate(zip(cur_rows, ref_rows)):
            if cr != rr:
                errors.append(
                    f"gcrg[{i}] rva {cr[0]:#x}: ver_tables.c {cr} != crg_bytes.h gCRG {rr}"
                )
        if len(cur_rows) != len(ref_rows):
            errors.append(
                f"gCRG row count mismatch: ver_tables.c={len(cur_rows)} "
                f"crg_bytes.h={len(ref_rows)}"
            )

    # 2. jmp byte arrays in ver_tables.c == CRG_*_BYTES macros.
    for arr, macro in (('ri_blank_jmp', 'CRG_RI_BLANK_JMP_BYTES'),
                       ('ic_names_jmp', 'CRG_IC_NAMES_JMP_BYTES'),
                       ('ip_site_new', 'CRG_IP_SITE_NEW_BYTES')):
        try:
            have = parse_jmp_array(vt_text, arr, tok)
        except RuntimeError as ex:
            errors.append(f"{ex}")
            continue
        want = macros.get(macro)
        if want is None:
            errors.append(f"{macro}: macro not found in {crg_path}")
        elif have != want:
            errors.append(
                f"{arr}_{tok} = {have.hex()} != {macro} = {want.hex()} "
                f"in {crg_path}"
            )

    if errors:
        for e in errors:
            print(f"ERROR: {e}", file=sys.stderr)
        print(f"\nFAIL: {len(errors)} error(s)", file=sys.stderr)
        return len(errors)

    print(f"  gcrg rows match crg_bytes.h gCRG[] ({len(ref_rows)} rows)")
    print(f"  ri_blank_jmp / ic_names_jmp / ip_site_new match CRG_*_BYTES macros")

    # --- 3. Disassemble the gcrg "new" blobs and verify jump targets ---
    jumps, disasm_errors = disasm_and_find_jumps(entries)
    if disasm_errors:
        for e in disasm_errors:
            print(f"ERROR: {e}", file=sys.stderr)
        return 1

    print(f"  Found {len(jumps)} jumps/calls/RIP-relative ops")

    jerrors, warnings = verify_jumps(jumps)

    for w in warnings:
        print(f"WARNING: {w}", file=sys.stderr)

    for e in jerrors:
        print(f"ERROR: {e}", file=sys.stderr)

    nerr = len(errors) + len(jerrors)
    if nerr:
        print(f"\nFAIL: {nerr} error(s), {len(warnings)} warning(s)", file=sys.stderr)
        return nerr
    else:
        print(f"\nPASS: {len(jumps)} jumps verified, {len(warnings)} warning(s)")
        return 0


def main():
    args = sys.argv[1:]
    game_version = "01.002.001"
    i = 0
    while i < len(args):
        if args[i] == '--game-version' and i + 1 < len(args):
            game_version = args[i + 1]
            i += 2
        else:
            print(f"ERROR: unknown argument {args[i]!r}", file=sys.stderr)
            print(f"Usage: verify_jumps.py [--game-version <ver>]  "
                  f"(<ver> in {VERSIONS} or 'both', default {VERSIONS[0]})", file=sys.stderr)
            return 1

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


if __name__ == "__main__":
    sys.exit(main())
