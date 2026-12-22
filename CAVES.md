> **STATUS 2026-12-18 — STALE (describes the pre-R1 layout).** This file documents the layout before the
> R1 block-mapper rewrite. Current tree differences: the own block is now `0xE880000` (absolute `0xEC80000`,
> not `0xE800000`/`0xEC00000`); the eboot own-block loader cave `0x8F69380` and `asm/ownload.asm` are
> retired (R1 uses a no-ptrace block mapper + 256-byte bootstrap; RI_CAVE is now RVA `0xE882800`); the icon
> hook `0x8F6AE70` still stays in eboot text. The final in-block layout is pending phase **P1** of
> `PLAN.md`; this file is fully refreshed in phase **P4**. Treat the range tables below as the living
> coexistence reference for other mods, but re-derive our own rows against the current tree before relying on them.

# Reserved byte ranges - coexistence reference

`vi-radio-v<version>.elf` (e.g. `vi-radio-v0.4.0-dev.elf`) reserves the eboot / own-block byte ranges below, for Miami Simulator 6 `PPSA38500` `01.002.001`
(the eboot's base VA is `0x400000`). This is the same map that `src/check_caves.py` enforces:
**never write a range owned by another mod**, and reserve your own ranges before shipping.

The three free areas in the eboot are:

- **`.text` padding** `0x8F692DC..0x8F6C000` - code caves (only the page padding after the last code
  byte; it cannot grow).
- **`.bss` / `.data` padding** `0xE7C54E8..0xE7C8000` - state (again only the page padding).
- The **own block** `0xE800000..0xE840000` - a 256 KB RWX block that this payload maps into the game
  itself at start (a one-shot loader cave on a game thread calls the game's own `mmap`). It holds the
  mods that only the payload installs, so they never contend with XML patches or other pre-loaders.

## Cooperation rules

- Two eboot-text caves that must stay in `.text` - the **own-block loader** (`0x8F69380`) and the
  **icon hook** (`0x8F6AE70`) - are placed **adaptively at game start**: the payload scans
  `0x8F69300..0x8F6C000`, keeps 32 bytes clear around every non-padding run (the same rule ps5-mvfg's
  `cave_layout.h` uses) and uses its usual address when free, else the first free 64-aligned stretch.
  This is what lets it coexist with a payload whose *launch* allocation fills the padding first.
- The **text-lookup site** `0x1F6B340` is contested: this payload installs it at runtime and, if
  another mod (stock VI-Patch or ps5-mvfg's Settings menu) already owns it, **chains** through that
  mod's cave instead of overwriting it.
- The radio's **live game-side state** (song text, labels, inject state, icon, counters, the names
  caves and their data) lives in the own block, so it is immune to other payloads' `.bss` claims.

## Own block `0xE800000..0xE840000`

| start | end (excl.) | owner | note |
|---|---|---|---|
| `0xE800000` | `0xE800600` | Gyro aim | gyro/link.ld .text (stub + gyro), 1375 B used |
| `0xE800600` | `0xE800800` | Gyro aim | gyro/link.ld .text2, 450 B used |
| `0xE800800` | `0xE800900` | Gyro aim | constants (gyro/link.ld .rodata), 120 B used |
| `0xE800900` | `0xE800A00` | Gyro aim | settings / state (gyro.c struct S, GY_S) |
| `0xE801000` | `0xE801100` | Color filter | own presets' params (CF_HOST_BUF, 21 x 12 B) |
| `0xE802000` | `0xE8021A0` | Custom radio | gate / quiet / randpick / notrack caves (1.9.1: 0x8F6B400..) |
| `0xE802200` | `0xE802230` | Custom radio | next-skip cave (1.9.1: 0x8F6B744) |
| `0xE802300` | `0xE8023C0` | Custom radio | one-shot name capture, CAP_CAVE 179 B (1.9.1: 0x8F6B600) |
| `0xE802400` | `0xE802440` | Custom radio | "no song line" cave RI_BLANK v2 37 B + hop station ptr RI_BLANK_HOP 0xE802438 (1.9.1: 0x8F6AFE0) |
| `0xE802800` | `0xE802C00` | Custom radio | radioinject/ri.c v2 radio inject, 937 B used (1.9.1: 0x8F6B9A0) |
| `0xE802C00` | `0xE802C80` | Custom radio | station bitmap RIBM (1024 sound ids get our music: folder stations, live label hop; ri.c v2) |
| `0xE802C80` | `0xE802CA0` | Custom radio | radio inject RIOW (ri.c v2 struct RO): which wave player of Custom has the music, 24 B |
| `0xE802D00` | `0xE802F40` | Custom radio | iconpick v2 (runs/iconhold): code 0x73 B, data +0x80, 16 entries {grc, img, uitex} at +0xC0 |
| `0xE804000` | `0xE804380` | Custom radio | O13 live game state (was game bss): song text 0xC0, label A 0x80, RS 0x50, icon 0x28, blank 8, label B 0x80, name capture 0x80 at +0x300 |
| `0xE804400` | `0xE804748` | Unlock hidden settings | O13 g_names live state (was ps5-fg-ng's alloc_shared): names hit counter +0x0, table record +0x10, 16-byte pair +0x1F0, 152-byte pointer array +0x2B0 |
| `0xE805000` | `0xE805180` | Unlock hidden settings | O6: g_names names cave A (331 B) + owntab lookup (49 B), moved from text 0x8F69400/0x8F6954C |
| `0xE805200` | `0xE805320` | Unlock hidden settings | O6: g_names cave B (79 B) + text 2 (129 B) + text 3 (62 B), moved from text 0x8F6B880/0x8F6B8D0/0x8F6B954 |
| `0xE806000` | `0xE806370` | Unlock hidden settings | O6/NG: g_names .data A (0x9EC96D0..) moved out of NG's Settings-menu writes |
| `0xE806400` | `0xE807EF0` | Unlock hidden settings | O6/NG: g_names tab/text/code (0x9ECA040..0x9ECBB30) moved out of NG's Settings-menu writes |
| `0xE807F00` | `0xE8085E8` | Unlock hidden settings | O6/NG: g_names row records (0xE7C7500..) moved out of ps5-fg-ng's alloc_shared |
| `0xE808600` | `0xE808610` | Unlock hidden settings | O6/NG: VI-Radio requests (0xE7C7F20..) moved out of ps5-fg-ng's alloc_shared |
| `0xE808700` | `0xE808710` | Unlock hidden settings | runtime names-chain thunk (vipatch.c RI_NAMES_THUNK): replays the prologue or chains to the site's previous owner |

## eboot `.text` padding `0x8F692DC..0x8F6C000`

| start | end (excl.) | owner | note |
|---|---|---|---|
| `0x8F692E0` | `0x8F69380` | First person | camera switch cave |
| `0x8F69380` | `0x8F69400` | Own block loader | asm/ownload.asm, one-shot, 127 B (kept out of LPZ Framegen's 0x8F6A600..0x8F6BD31) |
| `0x8F69580` | `0x8F696FA` | No clothing |  |
| `0x8F69700` | `0x8F697E9` | Mandy replaces Lucia |  |
| `0x8F69700` | `0x8F697E9` | Vicky replaces Lucia |  |
| `0x8F69800` | `0x8F69B7D` | No clothing |  |
| `0x8F69B80` | `0x8F69FE7` | Mandy replaces Lucia |  |
| `0x8F69B80` | `0x8F69FE7` | Vicky replaces Lucia |  |
| `0x8F6A000` | `0x8F6A1F5` | No clothing |  |
| `0x8F6A220` | `0x8F6A26C` | Ultrawide 21:9 | asm/uw_fov.asm (aspect immediate at +0x11 / +0x3F) |
| `0x8F6A220` | `0x8F6A26C` | Ultrawide 32:9 |  |
| `0x8F6A270` | `0x8F6A39E` | FOV | asm/fov.asm (hook 0x8F6A2C1) |
| `0x8F6A39E` | `0x8F6A3F6` | No clothing |  |
| `0x8F6A400` | `0x8F6A5FA` | Weather fix |  |
| `0x8F6A600` | `0x8F6AB5F` | Gyro aim XML | gyro/xml build, not in PPSA38500.xml yet (payload gyro is in "own") |
| `0x8F6AC00` | `0x8F6AD1E` | Mandy replaces Lucia | asm/swapstream.asm |
| `0x8F6AC00` | `0x8F6AD1E` | Vicky replaces Lucia | asm/swapstream.asm |
| `0x8F6AE00` | `0x8F6AE6D` | No clothing |  |
| `0x8F6AE70` | `0x8F6AFE0` | Custom radio | radioinject/icon.ld icon hook, 328 B used. Stays here: in the own block the game closed on wheel scroll (it starts a game thread) |
| `0x8F6B000` | `0x8F6B3B1` | Freecam | asm/freecam.asm |
| `0x8F6B700` | `0x8F6B744` | Custom radio | radio/custom/offcave.asm (clone mode: tv.txt; written by radiocustom.elf) |
| `0x8F6B780` | `0x8F6B880` | Custom radio | radio/custom/skipcave.asm (clone mode: tv.txt; written by radiocustom.elf) |
| `0x8F6BC00` | `0x8F6BDC2` | Gyro aim XML | gyro/xml build text 2 |
| `0x8F6BE00` | `0x8F6BEF0` | 120 Hz | hz120/hzopen.asm |
| `0x8F6BF00` | `0x8F6BF5A` | No Bloom |  |
| `0x8F6BFA8` | `0x8F6BFF8` | FOV | asm/fov_fp.asm |

## eboot `.bss` padding `0xE7C54E8..0xE7C8000`

| start | end (excl.) | owner | note |
|---|---|---|---|
| `0xE7C54E8` | `0xE7C5500` | Own block loader | OL_S mailbox 24 B: below ps5-fg-auto's mv_pub (0xE7C5500), outside ps5-fg-ng's 0xE7C6000+; written BEFORE the own block exists |
| `0xE7C6F00` | `0xE7C6F30` | Custom radio | clone mode only (radiocustom/offcave/skipcave): emitter request + skip counters |
| `0xE7C6F30` | `0xE7C6F60` | Custom radio | gate/quiet/randpick/notrack + next-skip counters (O13 Step A: left in bss for now, not the byte ps5-fg-ng probes) |
| `0xE7C6000` | `0xE7C6B00` | Custom radio | clone station (0x670) + asset copy (+0x700, up to 0x400); inject mode never uses it |
| `0xE7C6B00` | `0xE7C6C10` | Gyro aim XML | gyro/xml build state (no constants: its link.ld asserts an empty .rodata) |
| `0xE7C7D00` | `0xE7C7D48` | Unlock hidden settings | own row values (OWNTOG_VAL_0..17) |
| `0xE7C7E00` | `0xE7C7E80` | Freecam | state (struct fcst) |
| `0xE7C7E80` | `0xE7C7EC0` | 120 Hz | hzopen state |
| `0xE7C7EC0` | `0xE7C7ED8` | Mandy replaces Lucia | swapstream state |
| `0xE7C7EC0` | `0xE7C7ED8` | Vicky replaces Lucia | swapstream state |
| `0xE7C7F00` | `0xE7C7F08` | Weather fix | Weather 3.3 key |
| `0xE7C7F80` | `0xE7C7F90` | FOV | percent third / first person |

## Fixed game addresses the radio path uses (verified for `01.002.001`)

| VA | use |
|---|---|
| `0xA395598` | wave player vtable (slot 0 = the inject cave) |
| `0x6049F0` | the wave player's original `GenerateFrame` |
| `0xE7BB860` (+`0x1548`) | audio globals (mixer tick) |
| `0xDD42B98` (+`0x28`) | mixer channel buffers |
| `0x1B482B0` | the game's "current track" getter (blanked for Custom) |
| `0x1F6B340` | the name/text lookup site (chained) |
| `0x2402FB0` | the icon image site (per-playlist covers) |
| `0x8EE1900` / `0x8EF1290` | UI image factory / GetTexture |
| `0x8412402` | `CPad::Update` site (own-block loader) |
