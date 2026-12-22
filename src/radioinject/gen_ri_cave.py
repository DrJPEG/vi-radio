#!/usr/bin/env python3
"""gen_ri_cave.py - Generate ri_cave.h from ri.bin

Usage: gen_ri_cave.py [<in.bin> [<out.h>]]
Defaults: in.bin='ri.bin', out.h='../ri_cave.h' (for bash build.sh from radioinject/)
"""
import sys

def main():
    in_bin = sys.argv[1] if len(sys.argv) > 1 else 'ri.bin'
    out_h = sys.argv[2] if len(sys.argv) > 2 else '../ri_cave.h'

    with open(in_bin, 'rb') as f:
        b = f.read()
    h = b.hex()
    s = '/* radio inject cave v2 (radioinject/ri.c, build.sh): %d B at RVA 0xE882800 (own memory block); station bitmap 0xE882C00 */\n#define RI_CAVE_LEN %d\nstatic const char RI_CAVE_HEX[] = "%s";\n' % (len(b), len(b), h)
    with open(out_h, 'w') as f:
        f.write(s)
    print('Done:', len(b), 'bytes ->', out_h)
    return 0

if __name__ == '__main__':
    sys.exit(main())
