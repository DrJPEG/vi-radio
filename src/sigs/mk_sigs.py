#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
mk_sigs.py - Host tool to derive unique signature patterns from an eboot ELF.

Usage: mk_sigs.py --eboot <elf> --sig <sig> [--out <sig>]

Reads a .sig file, derives patterns for entries that need them, writes updated .sig.
Preserves all comments, ordering, names, hints, and check= clauses.
"""

import argparse
import re
import struct
import sys
from dataclasses import dataclass
from typing import Optional, List, Tuple, Dict, Set

# ─── ELF parsing ──────────────────────────────────────────────────────────────

PT_LOAD = 1

@dataclass
class Segment:
    vaddr: int       # virtual address (RVA) of segment start
    filesz: int      # size in file
    data: bytes      # segment content (file bytes at p_offset, length p_filesz)

    def contains_rva(self, rva: int) -> bool:
        return self.vaddr <= rva < self.vaddr + self.filesz

    def rva_to_offset(self, rva: int) -> int:
        """Convert RVA to offset within segment data (segment-relative)."""
        return rva - self.vaddr

    def get_bytes(self, rva: int, length: int) -> bytes:
        """Get bytes at RVA from segment data (segment-relative indexing)."""
        off = self.rva_to_offset(rva)
        return self.data[off:off+length]


def parse_elf_segments(elf_path: str) -> List[Segment]:
    with open(elf_path, 'rb') as f:
        file_data = f.read()

    if file_data[:4] != b'\x7fELF' or file_data[4] != 2 or file_data[5] != 1:
        raise ValueError("Not a valid ELF64 little-endian file")

    e_phoff = struct.unpack('<Q', file_data[0x20:0x28])[0]
    e_phentsize = struct.unpack('<H', file_data[0x36:0x38])[0]
    e_phnum = struct.unpack('<H', file_data[0x38:0x3a])[0]

    if e_phentsize != 56:
        raise ValueError(f"Unexpected e_phentsize={e_phentsize}")

    segments = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type = struct.unpack('<I', file_data[off:off+4])[0]
        p_offset = struct.unpack('<Q', file_data[off+8:off+16])[0]
        p_vaddr = struct.unpack('<Q', file_data[off+16:off+24])[0]
        p_filesz = struct.unpack('<Q', file_data[off+32:off+40])[0]

        if p_type == PT_LOAD and p_filesz > 0:
            seg_data = file_data[p_offset:p_offset + p_filesz]
            segments.append(Segment(p_vaddr, p_filesz, seg_data))

    return segments


# ─── Pattern matching with caching ────────────────────────────────────────────

# Cache: pattern bytes -> list of match RVAs
_fixed_cache: Dict[bytes, List[int]] = {}
_wildcard_cache: Dict[bytes, List[int]] = {}


def find_all_fixed(segments: List[Segment], pattern: bytes) -> List[int]:
    """Find all RVAs where exact pattern occurs in PT_LOAD segments."""
    if pattern in _fixed_cache:
        return _fixed_cache[pattern]

    matches = []
    for seg in segments:
        seg_data = seg.data
        idx = seg_data.find(pattern)
        while idx != -1:
            matches.append(seg.vaddr + idx)
            idx = seg_data.find(pattern, idx + 1)

    _fixed_cache[pattern] = matches
    return matches


def find_anchor(pattern: bytes) -> Tuple[int, bytes]:
    """
    Find the longest run of non-wildcard bytes in pattern.
    Returns (anchor_offset, anchor_bytes).
    """
    best_len = 0
    best_off = 0
    curr_len = 0
    curr_off = 0
    for i, b in enumerate(pattern):
        if b != 0xFF:
            if curr_len == 0:
                curr_off = i
            curr_len += 1
            if curr_len > best_len:
                best_len = curr_len
                best_off = curr_off
        else:
            curr_len = 0
    if best_len == 0:
        return 0, b''
    return best_off, pattern[best_off:best_off+best_len]


def find_all_wildcard(segments: List[Segment], pattern: bytes) -> List[int]:
    """Find all RVAs where wildcard pattern matches, using anchor-based search."""
    if pattern in _wildcard_cache:
        return _wildcard_cache[pattern]

    pat_len = len(pattern)
    anchor_off, anchor_bytes = find_anchor(pattern)
    if not anchor_bytes:
        _wildcard_cache[pattern] = []
        return []

    # Precompute all non-wildcard positions for verification
    fixed_positions = [(i, b) for i, b in enumerate(pattern) if b != 0xFF]

    matches = []
    for seg in segments:
        seg_data = seg.data
        seg_len = len(seg_data)
        if seg_len < pat_len:
            continue

        # Search for anchor in segment data
        idx = 0
        max_idx = seg_len - len(anchor_bytes) + 1
        while True:
            idx = seg_data.find(anchor_bytes, idx, max_idx)
            if idx == -1:
                break
            start = idx - anchor_off
            if start >= 0 and start + pat_len <= seg_len:
                # Verify all fixed positions
                match = True
                for pos, byte in fixed_positions:
                    if seg_data[start + pos] != byte:
                        match = False
                        break
                if match:
                    matches.append(seg.vaddr + start)
            idx += 1

    _wildcard_cache[pattern] = matches
    return matches


def matches_at_rva(segments: List[Segment], pattern: bytes, rva: int, is_wildcard: bool) -> bool:
    """Check if pattern matches at the given RVA."""
    for seg in segments:
        if seg.contains_rva(rva):
            window = seg.get_bytes(rva, len(pattern))
            if is_wildcard:
                for i, pb in enumerate(pattern):
                    if pb != 0xFF and pb != window[i]:
                        return False
                return True
            else:
                return window == pattern
    return False


def is_unique_at_rva(segments: List[Segment], pattern: bytes, rva: int, is_wildcard: bool) -> bool:
    """Check if pattern matches exactly once in the image AND at the given RVA."""
    if not matches_at_rva(segments, pattern, rva, is_wildcard):
        return False
    if is_wildcard:
        matches = find_all_wildcard(segments, pattern)
    else:
        matches = find_all_fixed(segments, pattern)
    return len(matches) == 1 and matches[0] == rva


def apply_zero_wildcards(pattern: bytes) -> bytes:
    """Replace runs of >=4 consecutive 0x00 bytes with wildcards (0xFF)."""
    result = bytearray()
    i = 0
    while i < len(pattern):
        if pattern[i] == 0x00:
            j = i
            while j < len(pattern) and pattern[j] == 0x00:
                j += 1
            run_len = j - i
            if run_len >= 4:
                result.extend([0xFF] * run_len)
            else:
                result.extend(pattern[i:j])
            i = j
        else:
            result.append(pattern[i])
            i += 1
    return bytes(result)


def pattern_to_sig_str(pattern: bytes) -> str:
    """Convert pattern bytes to sig format (?? for wildcards)."""
    return ' '.join('??' if b == 0xFF else f'{b:02x}' for b in pattern)


def sig_str_to_pattern(sig_str: str) -> bytes:
    """Convert sig format pattern string to pattern bytes (0xFF for wildcards)."""
    result = bytearray()
    for token in sig_str.split():
        result.append(0xFF if token in ('?', '??') else int(token, 16))
    return bytes(result)


# ─── Signature derivation ─────────────────────────────────────────────────────

def derive_pattern(segments: List[Segment], rva: int,
                   min_len: int = 16, max_len: int = 64) -> Tuple[Optional[bytes], str]:
    """
    Derive a unique pattern for the given RVA.
    Strategy: try max length first; if unique, find shortest prefix that works.
    Then try with zero wildcards at max length; if unique, find shortest prefix.
    The pattern must match uniquely AT the hint RVA.
    """
    global _fixed_cache, _wildcard_cache
    _fixed_cache.clear()
    _wildcard_cache.clear()

    # Find containing segment
    seg = None
    for s in segments:
        if s.contains_rva(rva):
            seg = s
            break
    if seg is None:
        return None, f"RVA 0x{rva:x} not in any PT_LOAD segment (BSS/runtime only)"

    max_available = min(max_len, seg.filesz - (rva - seg.vaddr))
    if max_available < min_len:
        return None, f"only {max_available} bytes available at RVA 0x{rva:x} (need {min_len})"

    # Helper to get window at length
    def get_window(length: int) -> bytes:
        return seg.get_bytes(rva, length)

    # Phase 1: Try fixed pattern at max length first
    max_window = get_window(max_available)
    if is_unique_at_rva(segments, max_window, rva, is_wildcard=False):
        # Unique at max length AND at correct RVA - find shortest prefix
        for length in range(min_len, max_available + 1):
            window = get_window(length)
            if is_unique_at_rva(segments, window, rva, is_wildcard=False):
                return window, f"unique fixed at 0x{rva:x} (len={length})"

    # Phase 2: Try with zero-run wildcards at max length
    max_window_wild = apply_zero_wildcards(max_window)
    if max_window_wild != max_window:
        if is_unique_at_rva(segments, max_window_wild, rva, is_wildcard=True):
            # Unique with wildcards at max length AND at correct RVA - find shortest prefix
            for length in range(min_len, max_available + 1):
                test_pat = max_window_wild[:length]
                if is_unique_at_rva(segments, test_pat, rva, is_wildcard=True):
                    return test_pat, f"unique with zero wildcards at 0x{rva:x} (len={length})"

    return None, f"could not make unique within {max_len} bytes"


# ─── .sig file parsing ────────────────────────────────────────────────────────

@dataclass
class SigEntry:
    name: str
    hint_rva: int
    pattern: str      # full pattern string including alternatives (e.g., "aa bb|cc dd")
    check: Optional[str]
    line_num: int
    raw_line: str     # original line for preservation


def parse_sig_file(sig_path: str) -> Tuple[List[str], List[SigEntry]]:
    with open(sig_path, 'r', newline='') as f:
        lines = f.readlines()

    entries = []
    for i, line in enumerate(lines):
        stripped = line.strip()
        if not stripped or stripped.startswith('#'):
            continue
        # @name hint pattern[|alt...] [check=...]
        match = re.match(r'^@(\S+)\s+(\S+)\s+(.+?)(?:\s+(check=\S+))?$', stripped)
        if not match:
            continue
        name, hint_str, pattern_str, check = match.groups()
        hint_rva = int(hint_str, 0)
        entries.append(SigEntry(name, hint_rva, pattern_str, check, i, line.rstrip('\n')))

    return lines, entries


def write_sig_file(output_path: str, original_lines: List[str], entries: List[SigEntry]):
    entry_map = {e.line_num: e for e in entries}
    with open(output_path, 'w', newline='\n') as f:
        for i, line in enumerate(original_lines):
            if i in entry_map:
                e = entry_map[i]
                if e.check:
                    f.write(f"@{e.name} {e.hint_rva:#x} {e.pattern} {e.check}\n")
                else:
                    f.write(f"@{e.name} {e.hint_rva:#x} {e.pattern}\n")
            else:
                # Preserve original line ending
                if line.endswith('\n'):
                    f.write(line)
                else:
                    f.write(line + '\n')


# ─── Main logic ───────────────────────────────────────────────────────────────

KEEP_PATTERN = {
    'wave_player_vtable',
    'next_station_site',
}

RE_DERIVE = {
    'station_current_track',
    'icon_site',
    'retune_site',
    'random_pick_site',
}


def process_signatures(elf_path: str, sig_path: str, out_path: str):
    print(f"Loading ELF: {elf_path}", file=sys.stderr)
    segments = parse_elf_segments(elf_path)
    print(f"Found {len(segments)} PT_LOAD segments", file=sys.stderr)

    print(f"\nParsing sig file: {sig_path}", file=sys.stderr)
    original_lines, entries = parse_sig_file(sig_path)
    print(f"Found {len(entries)} signature entries", file=sys.stderr)

    unresolved = []

    for e in entries:
        name = e.name
        hint = e.hint_rva
        pattern_str = e.pattern

        print(f"\n--- {name} (hint=0x{hint:x}) ---", file=sys.stderr)

        if name in KEEP_PATTERN:
            print(f"  KEEP existing pattern: {pattern_str}", file=sys.stderr)
            continue

        if name in RE_DERIVE:
            print(f"  RE-DERIVE (was ambiguous)", file=sys.stderr)
        else:
            if pattern_str == '-':
                print(f"  DERIVE (was undefined)", file=sys.stderr)
            else:
                print(f"  KEEP existing pattern: {pattern_str}", file=sys.stderr)
                continue

        derived_pat, status = derive_pattern(segments, hint)
        if derived_pat is not None:
            new_pattern_str = pattern_to_sig_str(derived_pat)
            # Preserve any alternative patterns (after |)
            if '|' in pattern_str:
                parts = pattern_str.split('|')
                parts[0] = new_pattern_str
                new_pattern_str = '|'.join(parts)
            e.pattern = new_pattern_str
            print(f"  DERIVED: {new_pattern_str} ({status})", file=sys.stderr)
        else:
            e.pattern = '-'
            unresolved.append((name, hint, status))
            print(f"  UNRESOLVED: {status}", file=sys.stderr)

    write_sig_file(out_path, original_lines, entries)
    print(f"\nWritten updated sig file: {out_path}", file=sys.stderr)

    if unresolved:
        print(f"\nUnresolved entries ({len(unresolved)}):", file=sys.stderr)
        for name, hint, reason in unresolved:
            print(f"  @{name} 0x{hint:x} - {reason}", file=sys.stderr)

    return unresolved


def main():
    parser = argparse.ArgumentParser(description='Derive signature patterns from eboot ELF')
    parser.add_argument('--eboot', required=True, help='Path to eboot ELF')
    parser.add_argument('--sig', required=True, help='Path to input .sig file')
    parser.add_argument('--out', help='Path to output .sig file (default: overwrite input)')
    args = parser.parse_args()

    out_path = args.out or args.sig
    process_signatures(args.eboot, args.sig, out_path)


if __name__ == '__main__':
    main()