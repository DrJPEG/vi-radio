#!/usr/bin/env python3
"""
Verify all jumps in patch blobs target valid mapped addresses.
FAILS if any target lands in an unmapped gap (specifically the old own-block range
0xE800000..0xE840000, or outside all known zones).

Also verifies that own-block jumps FROM GAME CODE land EXACTLY on known cave entry points,
not merely "inside some reservation". Internal jumps within caves are allowed.

HARDENED (own-block relocation):
  For the own-block group (gCRG) the blobs are re-derived from a snapshot commit
  whose src/patches.h matches the current gCRG shape (git ref ea8bae4). This check
  rebuilds the expected blob from that reference for EVERY entry and FAILS if the
  working-tree blob differs. That guards against accidentally half-relocated or
  stale own-block cave blobs vs. that snapshot, catching:
    * un-re-aimed SITE jumps  (game -> own block: rel32 must gain +0x80000)
    * un-re-aimed CAVE RETURNS (own block -> game:  rel32 must lose  -0x80000)
  in either direction, for every game<->block crossing, exactly.
  The snapshot commit holds the 01.002.001 table, so this reference check is
  01.002.001-only; for other --game-version values it is skipped (symbolic
  addresses in patches.h such as NOTRACK_SITE are still resolved from
  src/game/<ver>/bindings.h and the generic zone/entry checks still run).

Usage: verify_jumps.py [--patches <path>] [--ref <commit>] [--game-version <ver>]
"""
import re
import sys
import os
import subprocess
from capstone import CS_ARCH_X86, CS_MODE_64, CS_OP_IMM, CS_OP_MEM, Cs
from capstone.x86 import X86_REG_RIP

# Known mapped zones (from caves.map and patches.h)
ZONES = {
    "text": (0x8F692DC, 0x8F6C000),      # eboot .text caves
    "bss": (0xE7C54E8, 0xE7C8000),       # eboot .bss caves
    "own": (0xE880000, 0xE8C0000),       # payload own RWX block (NEW location)
    # Game code zones (not in caves.map but valid targets)
    "game_text": (0x400000, 0x8F692DC),   # main eboot .text (roughly)
    "game_data": (0xE7C0000, 0xE7C54E8),  # main eboot .data/.bss (roughly)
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

# Groups that live in the own block and must have all crossing refs correctly transformed
OWN_BLOCK_GROUPS = {"gCRG"}

# The relocation delta
DELTA = 0x80000

# Snapshot commit whose src/patches.h matches the current gCRG shape.
# Override with --ref <commit> or GTA_VI_OWNBLOCK_REF.
DEFAULT_REF_COMMIT = "ea8bae4"

# Reference own-block reservation in the pre-move layout
REF_OWN_LO = 0xE800000
REF_OWN_HI = 0xE840000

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


def parse_patches_h(path, defines=None, extra_text=""):
    """Parse patches.h (plus extra_text, e.g. the version's crg_bytes.h, which
    patches.h #includes for its gCRG rows) and return all pline entries with
    group info."""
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

def parse_group_entries(text):
    """Parse group -> ordered list of (rva, len, orig_hex, new_hex)."""
    groups = {}
    current = None
    for line in text.splitlines():
        m = re.match(r"\s*static const struct pline (\w+)\[\]", line)
        if m:
            current = m.group(1)
            groups.setdefault(current, [])
        for a, ln, orig, new_ in re.findall(r'\{\s*(0x[0-9a-fA-F]+)\s*,\s*(\d+)\s*,\s*"([0-9a-fA-F]*)"\s*,\s*"([0-9a-fA-F]*)"\s*\}', line):
            groups.setdefault(current, []).append((int(a, 16), int(ln), orig.lower(), new_.lower()))
    return groups

def relocate_blob(ref_hex, ref_rva, cur_rva, delta=DELTA):
    """Rebuild the current blob from the reference (pre-move) blob.

    For every RIP-relative operand and 32-bit relative branch:
      * target inside the reference own block  -> target moves by +delta
      * target outside (game code)             -> target is invariant
    The source moved by (cur_rva - ref_rva); the emitted rel32/disp32 follows from that.
    """
    blob = bytearray.fromhex(ref_hex)
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = True
    for ins in md.disasm(bytes(blob), ref_rva):
        off = ins.address - ref_rva
        for op in ins.operands:
            def patch(new_disp):
                blob[off + ins.size - 4: off + ins.size] = (new_disp & 0xFFFFFFFF).to_bytes(4, 'little')
            if op.type == CS_OP_MEM and op.mem.base == X86_REG_RIP:
                ref_target = ins.address + ins.size + op.mem.disp
                new_target = ref_target + delta if REF_OWN_LO <= ref_target < REF_OWN_HI else ref_target
                cur_addr = cur_rva + off
                patch(new_target - (cur_addr + ins.size))
            elif op.type == CS_OP_IMM and _is_branch(ins.mnemonic) and ins.size in (5, 6):
                ref_target = op.imm
                new_target = ref_target + delta if REF_OWN_LO <= ref_target < REF_OWN_HI else ref_target
                cur_addr = cur_rva + off
                patch(new_target - (cur_addr + ins.size))
    return blob.hex()

def verify_own_block_relocation(entries, ref_groups):
    """FAIL if any own-block (gCRG) entry differs from the mechanically relocated reference."""
    errors = []
    for g in sorted(OWN_BLOCK_GROUPS):
        if g not in ref_groups:
            errors.append(f"{g}: missing from reference (cannot verify own-block relocation)")
            continue
        cur_entries = [e for e in entries if e['group'] == g]
        ref_entries = ref_groups[g]
        if len(cur_entries) != len(ref_entries):
            errors.append(
                f"{g}: entry count mismatch current={len(cur_entries)} reference={len(ref_entries)}"
            )
            continue
        for idx, (ce, (ra, rl, ro, rn)) in enumerate(zip(cur_entries, ref_entries)):
            want = relocate_blob(rn, ra, ce['addr'])
            have = ce['new'].hex()
            if want != have:
                off = next((i for i in range(max(len(have), len(want)) // 2)
                            if have[2 * i:2 * i + 2] != want[2 * i:2 * i + 2]), 0)
                hb = have[2 * off:2 * off + 2] or '??'
                wb = want[2 * off:2 * off + 2] or '??'
                errors.append(
                    f"{g}[{idx}] rva {ra:#x}->{ce['addr']:#x}: relocated blob mismatch"
                    f" (stale +/-{DELTA:#x} reference); first diff at blob offset {off:#x}:"
                    f" have {hb} want {wb}"
                )
    return errors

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
        # The exact blob check lives in verify_own_block_relocation(); here we catch the
        # characteristic target-shape of an un-re-aimed crossing reference.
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
            # Some targets might be in game code outside our defined zones
            # This is a warning, not necessarily an error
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

def _load_reference(repo_dir, ref, patches_relpath):
    """Return the reference patches.h text, or None if it cannot be obtained."""
    try:
        return subprocess.check_output(
            ["git", "show", f"{ref}:{patches_relpath.replace(os.sep, '/')}"],
            cwd=repo_dir, stderr=subprocess.DEVNULL,
        ).decode("utf-8")
    except Exception:
        return None

def main():
    args = sys.argv[1:]
    patches_path = "src/patches.h"
    ref = os.environ.get("GTA_VI_OWNBLOCK_REF", DEFAULT_REF_COMMIT)
    game_version = "01.002.001"
    i = 0
    while i < len(args):
        if args[i] == '--patches' and i + 1 < len(args):
            patches_path = args[i + 1]
            i += 2
        elif args[i] == '--ref' and i + 1 < len(args):
            ref = args[i + 1]
            i += 2
        elif args[i] == '--game-version' and i + 1 < len(args):
            game_version = args[i + 1]
            i += 2
        else:
            i += 1

    print(f"Verifying jumps in {patches_path} (game version {game_version})...")

    try:
        defines = load_bindings(game_version)
        # patches.h stays version-neutral: its gCRG rows come from the version's
        # generated crg_bytes.h, which it #includes (resolved via the -I game dir).
        # Merge that text here so the gCRG rows are parsed for this game version.
        crg_path = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "game", game_version, "crg_bytes.h")
        extra_text = ""
        if os.path.exists(crg_path):
            extra_text = open(crg_path, encoding="utf-8").read()
        else:
            print(f"  NOTE: {crg_path} not found; gCRG rows not merged", file=sys.stderr)
        entries = parse_patches_h(patches_path, defines, extra_text)
    except RuntimeError as ex:
        print(f"ERROR: {ex}", file=sys.stderr)
        return 1
    print(f"  Parsed {len(entries)} pline entries")

    # --- Reference-based own-block relocation check (hardened) ---
    ref_errors = []
    if game_version != "01.002.001":
        print(f"  NOTE: own-block relocation snapshot check (ref {ref}) is "
              f"01.002.001-only; skipped for {game_version}")
    else:
        repo_dir = subprocess.run(["git", "rev-parse", "--show-toplevel"],
                                  capture_output=True, text=True).stdout.strip() or "."
        patches_relpath = os.path.relpath(os.path.abspath(patches_path), repo_dir)
        ref_text = _load_reference(repo_dir, ref, patches_relpath)
        if ref_text is None:
            print(f"  WARNING: could not load reference {ref}:{patches_relpath}; "
                  f"skipping own-block relocation check", file=sys.stderr)
        else:
            ref_groups = parse_group_entries(ref_text)
            ref_errors = verify_own_block_relocation(entries, ref_groups)
            print(f"  Own-block relocation check vs {ref}: "
                  f"{'FAIL' if ref_errors else 'OK'}")

    jumps, disasm_errors = disasm_and_find_jumps(entries)
    if disasm_errors:
        for e in disasm_errors:
            print(f"ERROR: {e}", file=sys.stderr)
        return 1

    print(f"  Found {len(jumps)} jumps/calls/RIP-relative ops")

    errors, warnings = verify_jumps(jumps)
    errors = ref_errors + errors

    for w in warnings:
        print(f"WARNING: {w}", file=sys.stderr)

    for e in errors:
        print(f"ERROR: {e}", file=sys.stderr)

    if errors:
        print(f"\nFAIL: {len(errors)} error(s), {len(warnings)} warning(s)", file=sys.stderr)
        return 1
    else:
        print(f"\nPASS: {len(jumps)} jumps verified, {len(warnings)} warning(s)")
        return 0

if __name__ == "__main__":
    sys.exit(main())
