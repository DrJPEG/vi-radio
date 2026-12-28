#!/usr/bin/env python3
"""verify_generated.py - build-integrity guard for the single dual-version payload ELF.

Checks (exit 1 on any mismatch):
  1. The built vi-radio-v1.1.0-dev.elf does not contain the OLD (stale) icon-hook bytes.
     Regression guard for the bug where the ELF silently embedded a stale hook.
  2. The built ELF embeds the CURRENT player blob (src/radio/vi-radio-pl.elf) verbatim,
     as parsed from vi_radio_elf.h. Guards against a stale generated header.
  3. The single ELF contains BOTH game versions' data (01.002.001 + 01.003.001):
     - the ASCII version strings "01.002.001" and "01.003.001";
     - the track-site jump byte strings "e9bb9ed30c9090" (01.002) and
       "e9bb608e0d9090" (01.003);
     - both versions' ri_cave_hex blobs (1015 B each; the ASCII hex text read from
       src/game/<ver>/ri_cave.h, asserted to occur literally in the ELF);
     - both versions' sig_table texts (from src/game/<ver>/sig_table.h);
     - both versions' ri_blank_jmp bytes (e94ba1d30c9090 / e94b638e0d9090 as raw
       bytes read from src/ver_tables.c).

Usage: python verify_generated.py [path/to/vi-radio-v1.1.0-dev.elf]
"""
import os, re, sys, glob

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

VERSIONS = ("01.002.001", "01.003.001")
VID_TOKEN = {'01.002.001': '01002001', '01.003.001': '01003001'}

# Track-site jump byte strings (ASCII hex as stored in the ELF's gcrg new-blob strings).
TRACK_SITE_JMP = {
    "01.002.001": "e9bb9ed30c9090",
    "01.003.001": "e9bb608e0d9090",
}

# The OLD (stale) icon-hook blob (328-byte variant from ri_iconhook.h, retired in P3-B item 6).
# Regression guard: the ELF must not contain this stale hook.
STALE_HOOK_HEX = "41514150515256574883ec08e8190000004883c4085f5e5a5941584159554889e541574156e9ae0400f9554889e54883ec108b05e892910583f803746183f8010f85cc000000b8020000008705cf92910583f8010f85b800000048b88000000080000000488d55f8bf01000000be0100000031c94531c04531c9488902e80e6af7ff4885c07404f0ff400848890596929105c7058892910501000000eb74b904000000870d77929105b80400000083f903755f48c745f8000000004c8b057692910548833d5e92910500743548833d5c929105000f95c14d85c00f95c220ca80fa01751d488d1531000000488d7df831f631c941ffd031c985c00f95c18d4409028b0d1d92910583f903740689051292910531c04883c4105dc3cccc554889e5488b3d01929105488b3502929105e8ed62f8ff48890506929105c705e09191050300000031c05dc3"

def find_latest_versioned_elf():
    """Find the newest vi-radio-v*.elf in the root directory."""
    candidates = glob.glob(os.path.join(ROOT, "vi-radio-v*.elf"))
    if not candidates:
        return None
    return max(candidates, key=os.path.getmtime)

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
    """Check that the built outer ELF embeds the current player blob verbatim.

    Returns True on PASS, False on failure (message already printed)."""
    player_path = os.path.join(HERE, "radio", "vi-radio-pl.elf")
    if not os.path.exists(player_path):
        print("FAIL: player ELF missing: " + player_path
              + " -- build the player first (src\\radio\\player\\build_player.ps1)", file=sys.stderr)
        return False
    with open(player_path, "rb") as f:
        player_bytes = f.read()

    header_path = os.path.join(HERE, "vi_radio_elf.h")
    if not os.path.exists(header_path):
        print("FAIL: generated header missing: " + header_path, file=sys.stderr)
        return False
    header_blob, declared_len = parse_viradio_elf_header(header_path)

    if declared_len != len(header_blob):
        print("FAIL: vi_radio_elf.h: vi_radio_elf_len is %d but %d bytes were parsed"
              % (declared_len, len(header_blob)), file=sys.stderr)
        return False
    if header_blob != player_bytes:
        print("FAIL: vi_radio_elf.h is stale vs vi-radio-pl.elf "
              "(header %d bytes, player %d bytes)" % (len(header_blob), len(player_bytes)),
              file=sys.stderr)
        return False
    if player_bytes not in data:
        print("FAIL: outer ELF does not embed the current player blob - stale vi_radio_elf.h?",
              file=sys.stderr)
        return False
    print("PASS: outer ELF embeds current player blob (%d bytes)" % len(player_bytes))
    return True

def c_unescape(s):
    r"""Turn C string-literal escape sequences (\n \\ \" ... \xHH) into real characters."""
    out = []
    i = 0
    while i < len(s):
        c = s[i]
        if c == '\\' and i + 1 < len(s):
            n = s[i + 1]
            if n == 'n':
                out.append('\n'); i += 2
            elif n == 't':
                out.append('\t'); i += 2
            elif n == 'r':
                out.append('\r'); i += 2
            elif n == '\\':
                out.append('\\'); i += 2
            elif n == '"':
                out.append('"'); i += 2
            elif n == "'":
                out.append("'"); i += 2
            elif n == '?':
                out.append('?'); i += 2
            elif n == 'x' and i + 3 < len(s):
                out.append(chr(int(s[i + 2:i + 4], 16))); i += 4
            else:
                out.append(c); i += 1
        else:
            out.append(c); i += 1
    return ''.join(out)

def parse_ri_cave_hex(game_version):
    """RI_CAVE_HEX hex string from src/game/<ver>/ri_cave.h."""
    path = os.path.join(HERE, "game", game_version, "ri_cave.h")
    txt = open(path, encoding="ascii").read()
    m = re.search(r'RI_CAVE_HEX\[\]\s*=\s*"([0-9a-fA-F]+)"', txt)
    if not m:
        die("%s: RI_CAVE_HEX not found" % path)
    return m.group(1)

def parse_sig_table_text(game_version):
    """Full SIG_TABLE_TEXT (C escapes unescaped) from src/game/<ver>/sig_table.h."""
    path = os.path.join(HERE, "game", game_version, "sig_table.h")
    lines = open(path, encoding="utf-8").read().split('\n')
    start = None
    for i, ln in enumerate(lines):
        if 'static const char SIG_TABLE_TEXT[]' in ln:
            start = i + 1
            break
    if start is None:
        die("%s: SIG_TABLE_TEXT not found" % path)
    chunks = []
    for ln in lines[start:]:
        stripped = ln.strip()
        if not stripped:
            continue
        ended = stripped.endswith(';')
        body = stripped[:-1].rstrip() if ended else stripped
        parts = re.findall(r'"(?:[^"\\]|\\.)*"', body)
        leftover = re.sub(r'"(?:[^"\\]|\\.)*"', '', body).strip()
        if leftover or not parts:
            die('%s: unparsed sig_table line %r' % (path, ln))
        chunks.extend(p[1:-1] for p in parts)
        if ended:
            break
    return c_unescape(''.join(chunks))

def parse_ri_blank_jmp(game_version):
    """ri_blank_jmp_<tok> raw bytes from src/ver_tables.c."""
    tok = VID_TOKEN[game_version]
    path = os.path.join(HERE, "ver_tables.c")
    txt = open(path, encoding="utf-8").read()
    m = re.search(r'static\s+const\s+uint8_t\s+ri_blank_jmp_%s\s*\[[^]]*\]\s*=\s*\{([^}]*)\}'
                  % re.escape(tok), txt, re.S)
    if not m:
        die("%s: ri_blank_jmp_%s array not found" % (path, tok))
    return bytes(int(x, 16) & 0xFF for x in re.findall(r'0x[0-9a-fA-F]+', m.group(1)))

def main():
    default_elf = find_latest_versioned_elf()
    if default_elf is None:
        die("No vi-radio-v*.elf found in project root. Specify path explicitly.")
    elf_path = sys.argv[1] if len(sys.argv) > 1 else default_elf

    if not os.path.exists(elf_path):
        die("ELF not found: " + elf_path)
    with open(elf_path, "rb") as f:
        data = f.read()

    errors = []

    def check(cond, msg):
        if cond:
            print("PASS: " + msg)
        else:
            errors.append(msg)

    # Detect whether the icon hook is enabled
    use_iconhook = read_ri_use_iconhook()
    if use_iconhook == 0:
        print("NOTE: icon hook retired (P3-B item 6; self-driven cover worker active); "
              "icon-hook generation checks SKIPPED")

    # Check: ELF must NOT contain the stale icon-hook hex string anywhere
    # This runs regardless of RI_USE_ICONHOOK to catch any accidental embedding
    stale_bytes = STALE_HOOK_HEX.encode("ascii")
    check(data.find(stale_bytes) < 0, "ELF does not contain the stale icon-hook bytes")

    # --- both game versions present in the single ELF ---
    check(b"01.002.001" in data, "ELF contains version string 01.002.001")
    check(b"01.003.001" in data, "ELF contains version string 01.003.001")

    check(TRACK_SITE_JMP["01.002.001"].encode("ascii") in data,
          "ELF contains 01.002 track-site jump %s" % TRACK_SITE_JMP["01.002.001"])
    check(TRACK_SITE_JMP["01.003.001"].encode("ascii") in data,
          "ELF contains 01.003 track-site jump %s" % TRACK_SITE_JMP["01.003.001"])

    for ver in VERSIONS:
        hexstr = parse_ri_cave_hex(ver)
        check(len(hexstr) == 2 * 1015,
              "%s ri_cave_hex is %d bytes (expected 1015)" % (ver, len(hexstr) // 2))
        check(hexstr.encode("ascii") in data,
              "ELF contains %s ri_cave_hex blob (%d B)" % (ver, len(hexstr) // 2))

    for ver in VERSIONS:
        text = parse_sig_table_text(ver)
        check(text.encode("utf-8") in data,
              "ELF contains %s sig_table text (%d chars)" % (ver, len(text)))

    for ver in VERSIONS:
        raw = parse_ri_blank_jmp(ver)
        check(raw in data,
              "ELF contains %s ri_blank_jmp bytes (%s)" % (ver, raw.hex()))

    # Check: outer ELF must embed the CURRENT player blob (guards stale vi_radio_elf.h)
    if not check_outer_embeds_player(data):
        errors.append("outer ELF player-blob embedding check failed")

    if errors:
        for e in errors:
            print("FAIL: " + e, file=sys.stderr)
        print("\nFAIL: %d check(s) failed" % len(errors), file=sys.stderr)
        return 1
    print("All checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
