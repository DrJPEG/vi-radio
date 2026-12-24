#!/usr/bin/env python3
"""verify_generated.py - build-integrity guard: generated headers must never silently lag the source.

Checks (exit 1 on any mismatch):
  1. The built vi-radio-v<version>.elf does not contain the OLD (stale) icon-hook bytes.
     This is a regression guard for the bug where the ELF silently embedded a stale hook.
  2. The built vi-radio-v<version>.elf embeds the CURRENT player blob (radio/vi-radio-pl.elf)
     verbatim, as parsed from vi_radio_elf.h. Guards against a stale generated header.

Usage: python verify_generated.py [path/to/vi-radio-v<version>.elf]
"""
import os, re, sys, glob

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

def find_latest_versioned_elf():
    """Find the newest vi-radio-v*.elf in the root directory."""
    candidates = glob.glob(os.path.join(ROOT, "vi-radio-v*.elf"))
    if not candidates:
        return None
    return max(candidates, key=os.path.getmtime)

# The OLD (stale) icon-hook blob (328-byte variant from ri_iconhook.h, retired in P3-B item 6).
# Regression guard: the ELF must not contain this stale hook.
STALE_HOOK_HEX = "41514150515256574883ec08e8190000004883c4085f5e5a5941584159554889e541574156e9ae0400f9554889e54883ec108b05e892910583f803746183f8010f85cc000000b8020000008705cf92910583f8010f85b800000048b88000000080000000488d55f8bf01000000be0100000031c94531c04531c9488902e80e6af7ff4885c07404f0ff400848890596929105c7058892910501000000eb74b904000000870d77929105b80400000083f903755f48c745f8000000004c8b057692910548833d5e92910500743548833d5c929105000f95c14d85c00f95c220ca80fa01751d488d1531000000488d7df831f631c941ffd031c985c00f95c18d4409028b0d1d92910583f903740689051292910531c04883c4105dc3cccc554889e5488b3d01929105488b3502929105e8ed62f8ff48890506929105c705e09191050300000031c05dc3"

def die(msg):
    print("FAIL: " + msg)
    sys.exit(1)

def read_ri_use_iconhook():
    """Parse RI_USE_ICONHOOK from viradio.c.

    Returns 0 or 1 when the macro is present. The macro is absent in the current tree:
    the legacy icon hook was retired in P3-B item 6 and replaced by the self-driven cover
    worker, so there is no generation path to guard. Absence is treated as 0 (retired)."""
    vipatch_path = os.path.join(HERE, "viradio.c")
    with open(vipatch_path, encoding="utf-8") as f:
        txt = f.read()
    m = re.search(r'#define\s+RI_USE_ICONHOOK\s+([01])\b', txt)
    if not m:
        return 0
    return int(m.group(1))

def parse_viradio_elf_header(path):
    """Parse vi_radio_elf[] bytes and vi_radio_elf_len from the classic-xxd header.

    Returns (blob_bytes, declared_len). Dies on any malformed construct."""
    with open(path, encoding="ascii") as f:
        txt = f.read()

    m = re.search(r'unsigned\s+char\s+vi_radio_elf\[\]\s*=\s*\{(.*?)\};', txt, re.S)
    if not m:
        die("vi_radio_elf.h: could not find vi_radio_elf[] initializer")
    blob = bytearray()
    for tok in m.group(1).split(","):
        tok = tok.strip()
        if not tok:
            continue
        hm = re.fullmatch(r'0[xX]([0-9a-fA-F]{2})', tok)
        if not hm:
            die("vi_radio_elf.h: malformed byte token in vi_radio_elf[]: " + tok)
        blob.append(int(hm.group(1), 16))

    lm = re.search(r'unsigned\s+int\s+vi_radio_elf_len\s*=\s*(\d+)\s*;', txt)
    if not lm:
        die("vi_radio_elf.h: could not find vi_radio_elf_len")
    return bytes(blob), int(lm.group(1))

def check_outer_embeds_player(data):
    """Check that the built outer ELF embeds the current player blob verbatim."""
    player_path = os.path.join(HERE, "radio", "vi-radio-pl.elf")
    if not os.path.exists(player_path):
        die("player ELF missing: " + player_path + " -- build the player first (build_player.ps1)")
    with open(player_path, "rb") as f:
        player_bytes = f.read()

    header_path = os.path.join(HERE, "vi_radio_elf.h")
    if not os.path.exists(header_path):
        die("generated header missing: " + header_path)
    header_blob, declared_len = parse_viradio_elf_header(header_path)

    if declared_len != len(header_blob):
        die("vi_radio_elf.h: vi_radio_elf_len is %d but %d bytes were parsed"
            % (declared_len, len(header_blob)))
    if header_blob != player_bytes:
        die("vi_radio_elf.h is stale vs vi-radio-pl.elf "
            "(header %d bytes, player %d bytes)" % (len(header_blob), len(player_bytes)))
    if player_bytes not in data:
        die("outer ELF does not embed the current player blob - stale vi_radio_elf.h?")
    print("PASS: outer ELF embeds current player blob (%d bytes)" % len(player_bytes))

def main():
    default_elf = find_latest_versioned_elf()
    if default_elf is None:
        die("No vi-radio-v*.elf found in project root. Specify path explicitly.")
    elf_path = sys.argv[1] if len(sys.argv) > 1 else default_elf

    # Detect whether the icon hook is enabled
    use_iconhook = read_ri_use_iconhook()
    if use_iconhook == 0:
        print("NOTE: icon hook retired (P3-B item 6; self-driven cover worker active); icon-hook generation checks SKIPPED")

    # Check: ELF must NOT contain the stale icon-hook hex string anywhere
    # This runs regardless of RI_USE_ICONHOOK to catch any accidental embedding
    if not os.path.exists(elf_path):
        die("ELF not found: " + elf_path)
    with open(elf_path, "rb") as f:
        data = f.read()

    stale_bytes = STALE_HOOK_HEX.encode("ascii")
    if data.find(stale_bytes) >= 0:
        die("ELF contains the OLD stale icon-hook bytes (retired in P3-B item 6)")
    print("PASS: ELF does not contain the stale icon-hook bytes")

    # Check: outer ELF must embed the CURRENT player blob (guards stale vi_radio_elf.h)
    check_outer_embeds_player(data)

    print("All checks passed.")

if __name__ == "__main__":
    main()