#!/usr/bin/env python3
"""Static host check for the payload -> player live-broadcast clock handoff.

Proves that each supported VID resolves through ver_pick()/ver_tables.c to the
RVA_GAME_MS in that version's bindings.h, that the payload formats that table
value as a game_ms control command, and that lb_watch() uses the commanded RVA.
The player's only hard-coded clock address must be its 01.002.001 fallback.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
VERSIONS = {
    '01.002.001': ('01002001', 0xAD9857C),
    '01.003.001': ('01003001', 0xACEF23C),
}


def read(path):
    with open(path, encoding='utf-8') as fh:
        return fh.read()


def main():
    errors = []

    def check(ok, message):
        if not ok:
            errors.append(message)

    tables = read(os.path.join(HERE, 'ver_tables.c'))
    payload = read(os.path.join(HERE, 'viradio.c'))
    player = read(os.path.join(HERE, 'radio', 'player', 'vi_radio.c'))
    resolved = {}

    for version, (token, expected) in VERSIONS.items():
        bindings = read(os.path.join(HERE, 'game', version, 'bindings.h'))
        bm = re.search(r'^\s*#\s*define\s+RVA_GAME_MS\s+'
                       r'(0x[0-9A-Fa-f]+)[uUlL]*\b', bindings, re.M)
        check(bm is not None, '%s: RVA_GAME_MS binding missing' % version)
        binding_rva = int(bm.group(1), 16) if bm else None

        block = re.search(r'const\s+struct\s+ver_table\s+ver_%s\s*=\s*'
                          r'\{(.*?)\n\};' % token, tables, re.S)
        check(block is not None, '%s: ver_%s table missing' % (version, token))
        tm = re.search(r'^\s*\.rva_game_ms\s*=\s*'
                       r'(0x[0-9A-Fa-f]+)[uUlL]*\s*,', block.group(1), re.M) if block else None
        check(tm is not None, '%s: .rva_game_ms table field missing' % version)
        table_rva = int(tm.group(1), 16) if tm else None

        pick = re.search(r'if\s*\(vid\s*==\s*VID_%s\)\s*return\s*&ver_%s\s*;'
                         % (token, token), tables)
        check(pick is not None, '%s: ver_pick() does not select ver_%s' % (version, token))
        check(binding_rva == expected,
              '%s: binding RVA %r != expected 0x%X' % (version, binding_rva, expected))
        check(table_rva == binding_rva,
              '%s: table RVA %r != binding RVA %r' % (version, table_rva, binding_rva))

        if table_rva == binding_rva == expected and pick:
            resolved[version] = table_rva

    fmt = re.search(r'snprintf\(c,\s*sizeof\s+c,\s*"(game_ms 0x%x)",\s*'
                    r'\(unsigned\)RVA_GAME_MS\)', payload)
    check(fmt is not None, 'payload does not format game_ms from RVA_GAME_MS')
    check(re.search(r'if\s*\(!player_ms_sent\s*&&\s*player_running\(\)\)\s*'
                    r'\{\s*player_game_ms\(\);\s*player_ms_sent\s*=\s*1;\s*\}', payload) is not None,
          'payload does not send game_ms once the player is running')

    check('static uint32_t g_game_ms = 0xAD9857Cu;' in player,
          'player 01.002.001 fallback missing or changed')
    check(re.search(r'!strncmp\(c,\s*"game_ms",\s*7\).*?lb_set_clock\(', player, re.S) is not None,
          'player does not parse game_ms into lb_set_clock()')
    check(re.search(r'static\s+void\s+lb_watch\(.*?\)\s*\{.*?'
                    r'grd\(g_gbase\s*\+\s*g_game_ms,\s*&ms,\s*4\)', player, re.S) is not None,
          'lb_watch() does not read g_gbase + g_game_ms')
    literals = re.findall(r'0xAD9857C(?![0-9A-Fa-f])', player, re.I)
    check(len(literals) == 1,
          'player has %d hard-coded 01.002.001 clock literals; only the fallback is allowed'
          % len(literals))

    if fmt:
        for version, rva in sorted(resolved.items()):
            command = fmt.group(1) % rva       # same formatting as player_game_ms()
            player_rva = int(command[7:], 0)   # strtoul(c + 7, NULL, 0)
            check(player_rva == VERSIONS[version][1],
                  '%s: command resolves to %r' % (version, player_rva))
            if player_rva == VERSIONS[version][1]:
                print('PASS: %s -> %s -> player clock 0x%X'
                      % (version, command, player_rva))

    if not errors:
        print('PASS: player keeps 0xAD9857C only as the pre-command/older-payload fallback')
        print('PASS: lb_watch() reads the per-version g_game_ms address')
        print('All player game-clock checks passed.')
        return 0
    for error in errors:
        print('FAIL: ' + error, file=sys.stderr)
    return 1


if __name__ == '__main__':
    sys.exit(main())
