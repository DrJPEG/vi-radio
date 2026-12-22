#!/usr/bin/env python3
"""Byte-faithful reproduction of vim `xxd -i -n <name>` output (classic format:
`0xNN,` with no space after the comma, CRLF line endings), matching the
existing src/vi_radio_elf.h so regeneration stays byte-comparable with prior
generations.

Usage: gen_vi_radio_elf_h.py <input-elf> <symbol-name> <output-header>
"""
import sys

def main():
    elf_path, name, out_path = sys.argv[1], sys.argv[2], sys.argv[3]
    with open(elf_path, "rb") as f:
        data = f.read()
    out = ["unsigned char %s[] = {\r\n" % name]
    for i in range(0, len(data), 12):
        chunk = data[i:i + 12]
        out.append("  " + "".join("0x%02x," % b for b in chunk) + "\r\n")
    out.append("};\r\n")
    out.append("unsigned int %s_len = %d;\r\n" % (name, len(data)))
    with open(out_path, "wb") as f:
        f.write("".join(out).encode("ascii"))

if __name__ == "__main__":
    main()
