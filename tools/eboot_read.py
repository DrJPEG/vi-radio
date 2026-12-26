#!/usr/bin/env python3
"""Read bytes from a GTA VI eboot.bin dump by module-relative address (RVA).

Mapping (validated against known 16-byte windows, see README-eboot_read.md):

    VA   = RVA + B
    file = p_offset + (VA - p_vaddr)      for the LOAD segment holding VA

B is *derived* at load time by locating a known anchor window inside the
LOAD segments (never hard-coded): the anchor's file offset gives its VA via
the segment table, and B = VA - anchor_rva.  The result is verified by
reading the anchor back through the normal RVA path.

Usage:
    python eboot_read.py 01.002.001 0x43667B8 16
    python eboot_read.py 01.003.001 0xF9C0B0 16
    python eboot_read.py --segments 01.003.001
    python eboot_read.py --anchor 01.003.001
    python eboot_read.py --raw path/to/raw.elf 0x1234 16 [--b 0x400000]

Library:
    from eboot_read import read, try_read, read_va, derive_b, segments
    data = read("01.003.001", 0xF9C0B0, 7)

No third-party dependencies (Python 3.8+).
"""
from __future__ import annotations

import argparse
import mmap
import os
import struct
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Tuple, Union

# SELF wrapper: the embedded ELF starts at this file offset in both dumps.
SELF_ELF_OFFSET = 0x1A0
ELF_HEADER_SIZE = 0x40
PHDR_SIZE = 56
PT_LOAD = 1
SELF_MAGIC = b"\x4f\x15\x3d\x1d"  # PS4/PS5 SELF magic (little-endian 0x1D3D154F)

# Known versions -> (anchor RVA, anchor bytes).  The anchor windows are the
# unpatched entry-path windows also used by the version check (build.h).
ANCHORS: Dict[str, Tuple[int, bytes]] = {
    "01.002.001": (0x43667B8, bytes.fromhex("e843fdbf04e84e98")),
    "01.003.001": (0x421AF88, bytes.fromhex("e853b5ca04e87e50")),
}

# Values we expect to derive (documentation only; never trusted for reads).
# They are asserted in the verification script, not used by the reader.
KNOWN_B: Dict[str, int] = {
    "01.002.001": 0x445D0,
    "01.003.001": 0x440D0,
}

PACKAGE_DIR = Path(__file__).resolve().parent
# tools/ -> vi-radio/ -> _Work/ -> workspace root (which holds _Sources/)
WORKSPACE_ROOT = PACKAGE_DIR.parents[2]
DEFAULT_EBOOT_DIR = Path(
    os.environ.get("GTAVI_EBOOT_DIR", str(WORKSPACE_ROOT / "_Sources" / "eboots"))
)


class NoFileBytes(LookupError):
    """The RVA maps into a non-LOAD or BSS/data region (no file bytes)."""

    def __init__(self, rva: int, va: int, reason: str):
        self.rva = rva
        self.va = va
        self.reason = reason
        super().__init__(f"RVA 0x{rva:X} (VA 0x{va:X}): {reason}")


@dataclass(frozen=True)
class Segment:
    """One ELF program header."""

    p_type: int
    p_flags: int
    p_offset: int
    p_vaddr: int
    p_paddr: int
    p_filesz: int
    p_memsz: int
    p_align: int

    @property
    def is_load(self) -> bool:
        return self.p_type == PT_LOAD

    @property
    def file_end_va(self) -> int:
        return self.p_vaddr + self.p_filesz

    @property
    def mem_end_va(self) -> int:
        return self.p_vaddr + self.p_memsz

    def holds_va(self, va: int) -> bool:
        return self.is_load and self.p_vaddr <= va < self.mem_end_va

    def has_file_va(self, va: int, length: int = 1) -> bool:
        return (
            self.is_load
            and self.p_vaddr <= va
            and va + length <= self.file_end_va
        )


def resolve_eboot_path(version: str, eboot_dir: Optional[Path] = None) -> Path:
    """Return the dump path for a version key or an existing file path."""
    p = Path(version)
    if p.is_file():
        return p
    base = Path(eboot_dir) if eboot_dir is not None else DEFAULT_EBOOT_DIR
    return base / version / "eboot.bin"


class Eboot:
    """A SELF (or raw ELF) dump with RVA -> file-offset translation."""

    def __init__(
        self,
        path: Union[str, os.PathLike],
        *,
        version: Optional[str] = None,
        anchor: Optional[Tuple[int, bytes]] = None,
        b: Optional[int] = None,
        elf_offset: Optional[int] = None,
    ):
        self.path = Path(path)
        if not self.path.is_file():
            raise FileNotFoundError(self.path)
        self._fh = open(self.path, "rb")
        try:
            self._mm = mmap.mmap(self._fh.fileno(), 0, access=mmap.ACCESS_READ)
        except Exception:
            self._fh.close()
            raise
        self.version = version
        self.anchor = anchor
        self.elf_offset = elf_offset if elf_offset is not None else self._detect_elf_offset()
        self.segments: List[Segment] = self._parse_program_headers()
        if b is not None:
            self.b = b
        elif anchor is not None:
            self.b = self._derive_b(anchor[0], anchor[1])
        else:
            # Raw ELF without a known anchor: treat RVA as VA (B = 0).
            self.b = 0
        if anchor is not None and b is None:
            back = self.read_va(anchor[0] + self.b, len(anchor[1]))
            if back != anchor[1]:
                raise ValueError("anchor self-check failed after deriving B")

    # -- construction helpers ------------------------------------------------
    def _detect_elf_offset(self) -> int:
        head = self._mm[:16]
        if head[:4] == b"\x7fELF":
            return 0
        if self._mm[SELF_ELF_OFFSET : SELF_ELF_OFFSET + 4] == b"\x7fELF":
            return SELF_ELF_OFFSET
        raise ValueError(f"{self.path}: neither a raw ELF nor a SELF with ELF at 0x{SELF_ELF_OFFSET:X}")

    def _parse_program_headers(self) -> List[Segment]:
        off = self.elf_offset
        hdr = self._mm[off : off + ELF_HEADER_SIZE]
        if hdr[:4] != b"\x7fELF":
            raise ValueError(f"{self.path}: no ELF header at 0x{off:X}")
        if hdr[4] != 2:
            raise ValueError("only 64-bit ELF is supported")
        e_phoff = struct.unpack_from("<Q", hdr, 0x20)[0]
        e_phentsize = struct.unpack_from("<H", hdr, 0x36)[0]
        e_phnum = struct.unpack_from("<H", hdr, 0x38)[0]
        if e_phentsize != PHDR_SIZE:
            raise ValueError(f"unexpected e_phentsize {e_phentsize}")
        segs: List[Segment] = []
        for i in range(e_phnum):
            fields = struct.unpack_from("<IIQQQQQQ", self._mm, off + e_phoff + i * PHDR_SIZE)
            segs.append(Segment(*fields))
        return segs

    @property
    def loads(self) -> List[Segment]:
        return [s for s in self.segments if s.is_load]

    def _derive_b(self, anchor_rva: int, anchor_bytes: bytes) -> int:
        hits: List[Tuple[Segment, int]] = []
        for seg in self.loads:
            pos = seg.p_offset
            end = seg.p_offset + seg.p_filesz
            while True:
                pos = self._mm.find(anchor_bytes, pos, end)
                if pos < 0:
                    break
                hits.append((seg, pos))
                pos += 1
        if len(hits) != 1:
            raise ValueError(
                f"anchor 0x{anchor_rva:X} matched {len(hits)} times in {self.path}; need exactly 1"
            )
        seg, pos = hits[0]
        va = seg.p_vaddr + (pos - seg.p_offset)
        return va - anchor_rva

    # -- reading -------------------------------------------------------------
    def segment_for_va(self, va: int) -> Optional[Segment]:
        for seg in self.loads:
            if seg.holds_va(va):
                return seg
        return None

    def classify(self, rva: int, length: int = 1) -> Tuple[str, Optional[int], Optional[int]]:
        """Classify an RVA: ('file'|'bss'|'unmapped', file_offset, va)."""
        va = rva + self.b
        seg = self.segment_for_va(va)
        if seg is None:
            return "unmapped", None, va
        if not seg.has_file_va(va, length):
            return "bss", None, va
        return "file", seg.p_offset + (va - seg.p_vaddr), va

    def read_va(self, va: int, length: int = 16) -> bytes:
        """Read bytes at an absolute VA (per the segment tables)."""
        seg = self.segment_for_va(va)
        if seg is None:
            raise NoFileBytes(va - self.b, va, "not in any LOAD segment (unmapped)")
        if not seg.has_file_va(va, length):
            raise NoFileBytes(va - self.b, va, "bss/data region, no file bytes")
        off = seg.p_offset + (va - seg.p_vaddr)
        return self._mm[off : off + length]

    def read(self, rva: int, length: int = 16) -> bytes:
        """Read `length` file bytes at `rva` (raises NoFileBytes if unavailable)."""
        va = rva + self.b
        seg = self.segment_for_va(va)
        if seg is None:
            raise NoFileBytes(rva, va, "not in any LOAD segment (unmapped)")
        if not seg.has_file_va(va, length):
            raise NoFileBytes(rva, va, "bss/data region, no file bytes")
        off = seg.p_offset + (va - seg.p_vaddr)
        return self._mm[off : off + length]

    def try_read(self, rva: int, length: int = 16) -> Optional[bytes]:
        try:
            return self.read(rva, length)
        except NoFileBytes:
            return None

    def close(self) -> None:
        try:
            self._mm.close()
        finally:
            self._fh.close()

    def __enter__(self) -> "Eboot":
        return self

    def __exit__(self, *exc) -> None:
        self.close()


_CACHE: Dict[str, Eboot] = {}


def load(
    version_or_path: Union[str, os.PathLike],
    *,
    eboot_dir: Optional[Path] = None,
    anchor: Optional[Tuple[int, bytes]] = None,
    b: Optional[int] = None,
    elf_offset: Optional[int] = None,
) -> Eboot:
    """Open (and cache) a dump.  `version_or_path` may be a version key
    ('01.002.001', '01.003.001'), a dump path, or a raw ELF path."""
    key = str(version_or_path)
    if key in _CACHE and anchor is None and b is None and elf_offset is None:
        return _CACHE[key]
    path = resolve_eboot_path(key, eboot_dir)
    version = key if key in ANCHORS else None
    if anchor is None and version is not None:
        anchor = ANCHORS[version]
    # Raw ELF or unknown dump with neither anchor nor b: B stays 0 (RVA is
    # treated as an ELF VA); pass b=... (or --b) to override.
    img = Eboot(path, version=version, anchor=anchor, b=b, elf_offset=elf_offset)
    if anchor is None and b is None and elf_offset is None:
        _CACHE[key] = img
    return img


def read(
    version: Union[str, os.PathLike],
    rva: int,
    length: int = 16,
    *,
    eboot_dir: Optional[Path] = None,
    b: Optional[int] = None,
) -> bytes:
    """Read `length` bytes at `rva` from the dump for `version`
    (or from a raw ELF path, with --b / b= overriding RVA->VA base)."""
    img = load(version, eboot_dir=eboot_dir, b=b)
    return img.read(rva, length)


def try_read(
    version: Union[str, os.PathLike],
    rva: int,
    length: int = 16,
    *,
    eboot_dir: Optional[Path] = None,
    b: Optional[int] = None,
) -> Optional[bytes]:
    img = load(version, eboot_dir=eboot_dir, b=b)
    return img.try_read(rva, length)


def read_va(
    version: Union[str, os.PathLike],
    va: int,
    length: int = 16,
    *,
    eboot_dir: Optional[Path] = None,
    b: Optional[int] = None,
) -> bytes:
    img = load(version, eboot_dir=eboot_dir, b=b)
    return img.read_va(va, length)


def derive_b(version: str, *, eboot_dir: Optional[Path] = None) -> int:
    """Re-derive B from the known anchor window (fresh scan, not cached)."""
    path = resolve_eboot_path(version, eboot_dir)
    anchor = ANCHORS[version]
    with Eboot(path, version=version, anchor=anchor) as img:
        return img.b


def segments(version: str, *, eboot_dir: Optional[Path] = None) -> List[Segment]:
    return load(version, eboot_dir=eboot_dir).segments


def _parse_int(text: str) -> int:
    return int(text, 0)


def _main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(description="Read GTA VI eboot bytes by RVA")
    ap.add_argument("version", help="version key (01.002.001 / 01.003.001), dump path, or raw ELF")
    ap.add_argument("rva", nargs="?", type=_parse_int, help="module-relative address")
    ap.add_argument("length", nargs="?", type=_parse_int, default=16, help="bytes to read (default 16)")
    ap.add_argument("--eboot-dir", type=Path, default=None, help="directory containing <version>/eboot.bin")
    ap.add_argument("--b", type=_parse_int, default=None, help="override derived B (RVA->VA base)")
    ap.add_argument("--raw", action="store_true", help="write raw bytes to stdout")
    ap.add_argument("--segments", action="store_true", help="list program headers and derived B")
    ap.add_argument("--derive-b", action="store_true", help="print derived B and exit")
    args = ap.parse_args(argv)

    img = load(args.version, eboot_dir=args.eboot_dir, b=args.b)
    if args.segments:
        print(f"{img.path}")
        print(f"elf_offset=0x{img.elf_offset:X}  derived B=0x{img.b:X}")
        for i, s in enumerate(img.segments):
            print(
                f"  phdr[{i:2d}] type={s.p_type} flags=0x{s.p_flags:X} "
                f"off=0x{s.p_offset:X} va=0x{s.p_vaddr:X} filesz=0x{s.p_filesz:X} "
                f"memsz=0x{s.p_memsz:X}"
            )
        return 0
    if args.derive_b:
        print(f"0x{img.b:X}")
        return 0
    if args.rva is None:
        ap.error("RVA is required unless --segments/--derive-b is used")

    va = args.rva + img.b
    kind, foff, _ = img.classify(args.rva, args.length)
    if kind != "file":
        if args.raw:
            return 1
        print(f"0x{args.rva:X} (VA 0x{va:X}): bss/data, n/a")
        return 1
    data = img.read(args.rva, args.length)
    if args.raw:
        sys.stdout.buffer.write(data)
        return 0
    print(f"0x{args.rva:X} (VA 0x{va:X}, file 0x{foff:X}): {data.hex()}")
    return 0


if __name__ == "__main__":
    sys.exit(_main())
