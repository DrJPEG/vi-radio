# eboot_read.py - read GTA VI eboot dump bytes by RVA

Host-side helper for reverse engineering (RE) of the GTA VI (PPSA38500) eboot.
It maps a **module-relative address (RVA)** - the same RVA space used by our
`src/game/<version>/bindings.h`, `src/sigs/PPSA38500-<version>.txt` and by
Leonida Enhanced Edition's `src/game/<version>/data_*.h` - to bytes in a
decrypted `eboot.bin` dump, and refuses addresses that have no file bytes
(runtime BSS/data).

Python 3.8+, standard library only. It is a host RE tool: the payload never
imports it, and the decrypted eboot stays outside the repository
(`_Sources/eboots/<version>/eboot.bin` by default, or `GTAVI_EBOOT_DIR`).

## Dumps

| version | dump |
|---|---|
| `01.002.001` | `_Sources/eboots/01.002.001/eboot.bin` |
| `01.003.001` | `_Sources/eboots/01.003.001/eboot.bin` |

Both files are SELF images: the embedded ELF starts at file offset `0x1A0`
(`SELF_ELF_OFFSET`), and there are no section headers (`e_shnum = 0`). The
reader parses the ELF header and program headers at `elf_offset + e_phoff`
(`0x1A0 + 0x40`, 14 x 56-byte `Elf64_Phdr` in both dumps), so a raw ELF
(`\x7fELF` at offset 0) works too.

## Address mapping

```
VA   = RVA + B
file = p_offset + (VA - p_vaddr)        for the PT_LOAD segment holding VA
```

* `B` is the offset between the project RVA space and the embedded ELF's
  virtual-address space (`VA = RVA + B`). It is **derived at load time, never
  hard-coded for reads**: the reader searches every PT_LOAD's *file* range
  (`p_offset .. p_offset + p_filesz`) for a known 8-byte anchor window, requires
  exactly one hit, computes `B = p_vaddr + (hit - p_offset) - anchor_rva`, then
  reads the anchor back through the normal RVA path as a self-check.
* A VA has file bytes only while `VA < p_vaddr + p_filesz` of its PT_LOAD.
  Beyond that (`p_filesz .. p_memsz`) the segment is zero-fill/BSS at runtime:
  `read()` raises `NoFileBytes`, the CLI prints `bss/data, n/a` and exits 1.
  A VA outside every PT_LOAD is reported as unmapped (same exception).
* A high LOAD segment (`p_flags = 0`) covers part of the data tail; reads
  there return file bytes (usually zeros) - `classify()` calls those `file`,
  even though the data is runtime-initialised/zero. "Verified" for such an
  address means structural/ref-count evidence, not byte content.

### Anchors and derived B

The anchors are the unpatched entry-path windows of LEE's
`src/game/<version>/build.h` `game_signatures[]`:

| version | anchor RVA | anchor bytes | hits | derived B |
|---|---|---|---|---|
| `01.002.001` | `0x43667B8` | `e843fdbf04e84e98` | 1 | `0x445D0` |
| `01.003.001` | `0x421AF88` | `e853b5ca04e87e50` | 1 | `0x440D0` |

`KNOWN_B` records these two values for documentation/assertions only; the
reader derives B itself on every load.

### LOAD segments (from the dumps)

`01.002.001` (B `0x445D0`):

| phdr | p_flags | p_offset | p_vaddr | p_filesz | p_memsz |
|---|---|---|---|---|---|
| 0 | `0x1` (x) | `0x4000` | `0x0` | `0x8F692DC` | `0x8F692DC` |
| 1 | `0x4` (r) | `0x8F70000` | `0x8F6C000` | `0xF5CEC0` | `0xF5CEC0` |
| 3 | `0x6` (rw) | `0x9ED0000` | `0x9ECC000` | `0x5219E0` | `0x524000` |
| 7 | `0x6` (rw) | `0xA3F4000` | `0xA3F0000` | `0x7EE4B6` | `0x43D54E8` |
| 8 | `0x0` | `0xABE54F0` | `0xE7C54F0` | `0xE48B58` | `0xE48B58` |

`01.003.001` (B `0x440D0`):

| phdr | p_flags | p_offset | p_vaddr | p_filesz | p_memsz |
|---|---|---|---|---|---|
| 0 | `0x1` (x) | `0x4000` | `0x0` | `0x8EC92CC` | `0x8EC92CC` |
| 1 | `0x4` (r) | `0x8ED0000` | `0x8ECC000` | `0xF5BFF0` | `0xF5BFF0` |
| 3 | `0x6` (rw) | `0x9E2C000` | `0x9E28000` | `0x521B50` | `0x524000` |
| 7 | `0x6` (rw) | `0xA350000` | `0xA34C000` | `0x7E8FF6` | `0x4395DA8` |
| 8 | `0x0` | `0xAB39DB0` | `0xE6E1DB0` | `0xE48B70` | `0xE48B70` |

(Use `--segments <version>` for the authoritative table including non-LOAD
phdrs.) In both dumps phdr 7 is the big data segment whose `p_memsz` reaches
`p_vaddr + p_memsz` = `0xE7C54E8` (01.002) / `0xE6E1DA8` (01.003), the BSS
tail; everything in phdr 7 at `VA >= p_vaddr + p_filesz` is runtime BSS.

## CLI

```
python tools/eboot_read.py <version|path> <rva> [length] [--raw] [--b 0x...] [--eboot-dir DIR]
python tools/eboot_read.py --segments <version>
python tools/eboot_read.py --derive-b <version>
```

Examples:

```
> python tools/eboot_read.py --derive-b 01.003.001
0x440D0
> python tools/eboot_read.py 01.003.001 0xF9C0B0 16
0xF9C0B0 (VA 0xFE0180, file 0xFE4180): 554889e541565348833d719c3a090049
> python tools/eboot_read.py 01.003.001 0xDC08A10 16
0xDC08A10 (VA 0xDC4CAE0): bss/data, n/a          (exit code 1)
> python tools/eboot_read.py --raw 01.002.001 0xE4397C 4 | xxd
```

* RVAs and lengths accept decimal, `0x` hex or `0o` octal (`int(s, 0)`).
* `--raw` writes the raw bytes to stdout (no newline); exits 1 if unavailable.
* `--b <val>` overrides the derived B (for raw ELF dumps whose RVA space is
  unknown; a raw ELF defaults to `B = 0`, i.e. RVA is taken as ELF VA).
* `--eboot-dir <dir>` looks for `<dir>/<version>/eboot.bin` instead of the
  default `_Sources/eboots/`; `GTAVI_EBOOT_DIR` does the same via environment.
* A `<version|path>` argument may also be a direct path to an eboot dump file.
* Exit codes: `0` bytes printed / metadata printed; `1` BSS/unmapped (or
  `--raw` unavailable); `2` argparse usage error.

## Library

```python
import sys
sys.path.insert(0, "tools")
import eboot_read as E

data = E.read("01.003.001", 0xF9C0B0, 8)        # bytes; raises E.NoFileBytes
data = E.try_read("01.003.001", 0xDC08A10, 8)   # bytes or None
img  = E.load("01.003.001")                     # cached Eboot (mmap)
img.b                                           # derived B (0x440D0)
img.classify(0xDC08A10, 8)                      # ('bss'|'file'|'unmapped', foff, va)
img.read(rva, n) / img.try_read(rva, n) / img.read_va(va, n)
img.segments, img.loads, img.segment_for_va(va)
E.derive_b("01.003.001")                        # fresh scan, not cached
E.segments("01.003.001")                        # list[Segment]
```

* `Eboot` is a context manager and mmap-backed; `load()` caches by version
  key, `derive_b()` and `Eboot(...)` do not use the cache.
* `Segment` exposes `p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz,
  p_memsz, p_align` plus `is_load`, `file_end_va`, `mem_end_va`, `holds_va()`,
  `has_file_va()`.
* `NoFileBytes(LookupError)` carries `.rva`, `.va`, `.reason`.
* `ANCHORS` = `{version: (anchor_rva, bytes)}`; `KNOWN_B` = documentation-only
  expected B values.

## Adding a version

1. Add `"<version>": (rva, bytes.fromhex("..."))` to `ANCHORS` (the 8..16-byte
   unpatched window must occur exactly once in the dump's LOAD file ranges;
   `_derive_b` raises otherwise).
2. Optionally add the expected B to `KNOWN_B` for documentation/assertions.
3. Drop the dump at `_Sources/eboots/<version>/eboot.bin` (or use `--eboot-dir`).

## Validated against the 01.002.001 signature table

With `B = 0x445D0`, the 7 byte/dword checks of `src/sigs/PPSA38500-01.002.001.txt`
match the 01.002.001 dump's file bytes: `check8.0x1B482B0` = `554889e5415653`;
`check8.0x2402FB0` = `488b314885f67428`; `check.0xE4397C` = `0x48A58B4C`;
`check.0x6D9D0E` = `0x60A58B4C`; `check.0x6DACB9` = `0x60A58B4C`;
`check.0x6AD1382` = `0x0964B9F7`; `check8.0xE4416B` = `488b44d740488b90`.
The 8th check, `checkq.rel.0xA395598`, reads the wave-player vtable slot 0, which
is an `R_X86_64_RELATIVE` target: it is `0` in the file and receives
`base + 0x6049F0` at load time. `sig_values_eval` subtracts `base` from the read
value before comparing, so plain file bytes score 7/8 (still `OK` under the
table's 3/4 gate); on the loaded image the same slot compares as the relocated
target RVA. The 01.003.001 table (`src/sigs/PPSA38500-01.003.001.txt`, 163
lines: 44 facts - `import.error` is commented out as UNRESOLVED - and 8 checks)
was built the same way from the 01.003.001 dump: 7/8 byte/dword checks match
(`checkq.rel.0xA2F1688` is the same `0`-in-file vtable slot 0).

## Caveats

* The dump's file bytes are what the loader consumes before relocation: vtables
  and pointer slots are zero or `R_X86_64_RELATIVE` placeholders in the file and
  are filled at runtime. Byte reads verify code sites; for data/vtable RVAs
  "verified" means code-reference counts and address-family shift consistency
  (see `docs/VERSION-DELTA-01003001.md` sec. 1).
* `RVA` values that are runtime data constants or heap addresses (e.g. the
  station effect id `RI_FX_REF`, the wheel script reference `RW_CB_FN`, the
  label object VA `RI_LBL_OBJ`) cannot be confirmed by reading dump bytes.
* Some 01.003.001 data regions that are zero in 01.002.001 contain opaque
  non-zero bytes in the dump (e.g. around `0xA42E6C0`); the GOT entries
  `bm_got_mprotect` / `bm_got_error` could not be located there.
* `sig_scan`'s host dry-run is separate; this tool only maps RVA -> file bytes.
