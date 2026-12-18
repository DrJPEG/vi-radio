#!/usr/bin/env python3
"""verify_generated.py - build-integrity guard: generated headers must never silently lag the source.

Checks (exit 1 on any mismatch):
  1. The icon-hook blob in textfix.h == RI_ICONHOOK_HEX in ri_iconhook.h.
  2. The built vi-radio.elf contains the current RI_ICONHOOK_HEX bytes (as ASCII) and does not contain the OLD (stale) hook bytes (as ASCII).
  3. The built vi-radio.elf does not contain the stale hook hex string anywhere.

Usage: python verify_generated.py [path/to/vi-radio.elf]
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# The OLD (stale) hook blob: the 296-byte variant that textfix.h embedded before
# ri_iconhook.h was updated to the current 360-byte hook.  Regression guard for
# the bug where the ELF silently embedded the stale textfix.h blob.
STALE_HEX = "554889e54883ec108b051293910583f803746183f8010f85cc000000b8020000008705f992910583f8010f85b800000048b88000000080000000488d55f8bf01000000be0100000031c94531c04531c9488902e8386af7ff4885c07404f0ff4008488905c0929105c705b292910501000000eb74b904000000870da1929105b80400000083f903755f48c745f8000000004c8b05a092910548833d8892910500743548833d86929105000f95c14d85c00f95c220ca80fa01751d488d153b000000488d7df831f631c941ffd031c985c00f95c18d4409028b0d4792910583f903740689053c929105e8020000000f0b554889e541574156e99f0300f9cccccc554889e5488b3de1919105488b35e2919105e8cd62f8ff488905e6919105c705c09191050300000031c05dc3"

def die(msg):
    print("FAIL: " + msg)
    sys.exit(1)

def extract_current_hex():
    path = os.path.join(HERE, "ri_iconhook.h")
    with open(path, encoding="ascii") as f:
        txt = f.read()
    m = re.search(r'RI_ICONHOOK_HEX\s*\[\s*\]\s*=\s*"([0-9a-f]+)"', txt)
    if not m:
        die("could not find RI_ICONHOOK_HEX in ri_iconhook.h")
    return m.group(1)

def extract_textfix_icon_hex():
    path = os.path.join(HERE, "textfix.h")
    with open(path, encoding="ascii") as f:
        txt = f.read()
    m = re.search(r'"ICON".*?"([0-9a-f]+)"', txt)
    if not m:
        die("could not find ICON hex blob in textfix.h")
    return m.group(1)

def main():
    elf_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "vi-radio.elf")

    # Check 1: textfix.h ICON blob == RI_ICONHOOK_HEX from ri_iconhook.h
    current_hex = extract_current_hex()
    textfix_hex = extract_textfix_icon_hex()
    if current_hex != textfix_hex:
        die("textfix.h ICON hex differs from RI_ICONHOOK_HEX (textfix.h is stale)")
    print("PASS: textfix.h ICON blob == RI_ICONHOOK_HEX")

    # Check 2: ELF must contain the current RI_ICONHOOK_HEX ASCII string
    if not os.path.exists(elf_path):
        die("ELF not found: " + elf_path)
    with open(elf_path, "rb") as f:
        data = f.read()
    current_bytes = current_hex.encode("ascii")
    if data.find(current_bytes) < 0:
        die("ELF does not contain the current RI_ICONHOOK_HEX bytes")
    print("PASS: ELF contains the current RI_ICONHOOK_HEX bytes")

    # Check 3: ELF must NOT contain the stale hook hex string anywhere
    stale_bytes = STALE_HEX.encode("ascii")
    if data.find(stale_bytes) >= 0:
        die("ELF contains the OLD stale hook bytes")
    print("PASS: ELF does not contain the stale hook bytes")

    print("All checks passed.")

if __name__ == "__main__":
    main()
