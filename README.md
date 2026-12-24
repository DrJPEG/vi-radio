# VI-Radio

![VI-Radio](src/icon/banner.jpg)

<p align="center">
  <strong>Standalone Custom Radio for Miami Simulator 6 on PS5.</strong>
</p>

<p align="center">
  <code>PPSA38500</code> &nbsp;&middot;&nbsp; game <code>01.002.001</code>
</p>

---

VI-Radio is a standalone payload that adds a **Custom** station to the game's radio wheel and plays
**your own music** through the game's own wave player (inject mode). It is based on
[VI-Patch](https://github.com/ZiZc3/VI-Patch)'s radio implementation, runs on its own (the stock
VI-Patch is **not** needed), and is built to coexist with other popular mods.

---

## Custom Radio

A new **Custom** station in the radio wheel that plays **your own music**. Put **MP3, FLAC, OGG or
WAV** files in `/data/vi-radio/music/` (the legacy `/data/vi-patch/radio/` path and a `radio` or
`music` folder on a USB drive are scanned too). In a car, open the radio wheel and pick **Custom**.

- **Folders (playlists):** make folders inside `music`, one per playlist (up to 16). Each one shows
  its own name and picture in the wheel - put a `cover.png` or `cover.jpg` in the folder (see
  **Music, Paths & Custom Cover Art**).
- **Controls:** see **Controls** below for the exact wheel and skip bindings.
- **Live label:** the wheel shows `playlist / song / artist` and refreshes on the fly, without
  reopening the wheel.
- **Works without hidden settings:** the station name, playlist names and covers do not need the
  hidden settings unlocked.

> [!TIP]
> Custom is the game's hidden station, unlocked onto the wheel (index 39), so it behaves like any
> other station: it keeps playing in the background and is where you left it when you come back.

## Features

- **Music through the game's own radio** - the wave player's slot 0 is driven from a ring in game
  memory; one player only, so the audio never doubles.
- **Stereo + 44.1 kHz resampler** - a Kaiser-window resampler (no aliasing / treble loss); the
  hidden station's mono effect is cleared.
- **Loudness levelling** - BS.1770, -12 LUFS target (`loudness=` in the config) plus a limiter.
- **Per-playlist 128x128 covers** - your own `cover.png` / `cover.jpg`, or a stock cover (details
  under **Music, Paths & Custom Cover Art**).
- **Survives save loads and rest mode**; the last playlist is restored on the next start.

## Controls

The wheel must be **open on Custom**. Playlist switching depends on the `playlist_button` setting
(see **Settings**):

| `playlist_button` | Previous playlist | Next playlist |
|---|---|---|
| `0` (default) | **Square** | **Circle** |
| `1` | **L3** | **R3** |

- **Song skip:** **L2** = previous song, **R2** = next song - while the wheel is open on Custom.
- **Wheel closed:** **L3 + D-pad Left** = previous song, **L3 + D-pad Right** = next song. This skip
  is intentionally **off while the wheel is open** (the wheel is held with D-pad Left, so
  L3 + Left would otherwise read as "previous song"); use L2/R2 there instead.

## Music, Paths & Custom Cover Art

- **Library:** `/data/vi-radio/music/` - each **sub-folder is its own playlist** (up to 16); loose
  files in `music/` form the default playlist.
- **Covers:** a playlist's cover is read from its folder - `cover.png` / `cover.jpg` (then
  `cover.jpeg`, upper-case variants, or the first `.png` / `.jpg` / `.jpeg` in the folder).
  **PNG or JPEG only, any size** - the image is centre-cropped to a square and box-averaged down to
  128x128 RGBA, then written to `/data/vi-radio/covers/<index>.rgba`. Playlists with no cover image
  get a built-in stock cover with a per-playlist hue rotation.
- **Live covers** - the cover updates live while the wheel is open; no need to reopen it.
- **USB:** a `radio` or `music` folder on a USB drive is scanned too.
- **Legacy:** the old `/data/vi-patch/radio/` path is still scanned.

## Install

1. Load `vi-radio-v1.0.0.elf` with your payload manager, **before** you start the game.
2. Put your music in place (see **Music, Paths & Custom Cover Art** above).
3. Start the game, get in a car, open the radio wheel and pick **Custom**.

- Config: `/data/vi-radio/vi-radio.txt` - see **Settings** below.
- Logs: `/data/vi-radio/radio.log` (payload) and `/data/vi-radio/player.log` (player).
- Covers: the payload converts `<playlist>/cover.png` into `/data/vi-radio/covers/<n>.rgba`.

## Settings

All settings live in **ONE** file: `/data/vi-radio/vi-radio.txt`. The payload writes it on first
run; edit it over FTP, and it is re-read every time the game starts.

| Option | Default | Description |
|---|---|---|
| `mode=car\|always` | `car` | `car`: only in vehicles (pauses on foot); `always`: everywhere. |
| `shuffle=1` | `1` | Shuffle the track order. |
| `volume=100` | `100` | Playback volume, 0-100. |
| `autostart=0` | `0` | `1`: play on game start; `0`: wait for Radio → On. |
| `loudness=-12` | `-12` | LUFS levelling target. |
| `tags=1` | `1` | `1`: read ID3/FLAC tags for the on-screen label; `0`: use file names. |
| `live_label=2` | `2` | `0` off; `1` neighbour hop; `2` same-station refresh. |
| `playlist_button=0` | `0` | `0`: **Square = previous playlist, Circle = next playlist**; `1`: **L3 = previous, R3 = next**. |

Music stays in `/data/vi-radio/music/` (unchanged).

## Compatibility

Tested on console, 2026-12-22/23, on the current VI-Radio tree. `PASS` = the pair loaded and ran with
no crash or degradation attributable to VI-Radio; `expected-equivalent` = we could not arm on console
but the lineage is established; `UNTESTED` = binaries unavailable.

| cell | Mod / config | Result | Log folder (`_Sources/_logs/`) |
|---|---|---|---|
| 1 | VI-Radio standalone (own block @ `0xEC80000`, sig 8/8) | PASS | 12-22-935pm |
| 2 | ps5-fg-ng 1.0 (FGNG) | PASS (user soak, hours; load order irrelevant - payloads hold a fixed Active-Processes order and all wait for game start) | - |
| 3 | stock VI-Patch 1.9.5, `Custom radio=0` / `Unlock=0` | PASS | 12-22-944pm |
| 3b | stock VI-Patch, `Custom radio=0` / `Unlock=1` (O12) | PASS - station survives | 12-22-950pm |
| 3c | stock VI-Patch, `Custom radio=1` (dual-active) | PASS - VI-Patch skips its own Custom radio ("own memory block there, state 2"); one player | 12-22-954pm |
| 3d | stock VI-Patch + Gyro Aim | PASS - old `0x8412402` conflict gone; both apply into their own blocks | 12-22-958pm |
| 4 | ps5-mvfg v0.10 (hadobedo test build 32) | PASS | 12-22-1004pm |
| 5 | ps5-mvfg v0.9 | expected-equivalent (could not arm on console; FGNG lineage = "ps5-mvfg up to tag v0.9") | - |
| 6 | ViceTuner v2.4.1 (HSgod) | PASS (caves at `libc.prx` tail `0x80115cd0` + eboot `0x8f6b400`, clear of us) | 12-22-1019pm |
| 7 | ViceFX v1.0.0 (windystrife) | PASS (shared struct @ `0xebc7000`, clear of `0xEC80000`) | 12-22-1026pm |
| 8 | Leonida EE v1.2.0, `Custom radio=0` | PASS | 12-22-1047pm |
| 9 | LPZ Framegen v2.0 (Lilpez) | PASS - note: sig checks 7/8 (non-gate check at `0xA395598` read `0xFFFFFFFFFFC00000` want `0x6049F0`, transient; inject still applied) | 12-22-1056pm |
| 10 | Leonida EE v1.2.0, `Custom radio=1` (+ `Gyro Aim=1`) | PASS - mutual exclusion resolves gracefully: LEE skips its own Custom radio ("state 2"); VI-Radio owns the wave-player slot; no double-audio | 12-22-1051pm |
| - | FruityMusic + VI-Radio | UNTESTED (binaries unavailable) | - |

**R3 vs Freecam quirk.** With `playlist_button=1`, **R3 = next playlist**. Leonida Enhanced Edition
and stock VI-Patch bind **Freecam to R3 + D-pad Left** (LEE binds all four R3 + D-pad combos). Because
the wheel is held open with D-pad Left, **R3-while-open lands on R3 + Left = Freecam, so the
next-playlist switch never fires under LEE / VI-Patch**. **L3 = previous playlist is unaffected and
works.** VI-Radio ships no Freecam itself, so the standalone and default-`playlist_button` cases are
fine. Reliably detecting another mod's Freecam is not feasible, so this is a documented known
compatibility quirk.

**Do not mix with:** stock VI-Patch with `Custom radio=1` or `Gyro aim=1`, or the PS Patch System
XML "Gyro aim" entry.

`CAVES.md` lists the exact eboot / own-block / bss byte ranges this payload reserves, so other
payload and XML authors can coexist.

## Known issues & fixes

If you're seeing crashes, **back up your saves first**, then try these fixes:

- **Rare crash with ps5-fg-ng (SIGBUS / `copyin`).** Using the radio wheel while
  ps5-fg-ng is resident can *rarely* crash the game; standalone (with no fg-ng)
  is unaffected. Fix: load a different save, or **re-save in place** over it
  (the affected state clears); and avoid the radio wheel while fg-ng is still
  starting up. This is a known frame-generation interaction, reported upstream.
- **A save that crashes on load with Custom radio.** Load it once and re-save
  (or load a different save); it then loads fine. Same class as the upstream
  VI-Patch save-load crash.
- **No on-screen feedback for the radio volume** while the radio player is
  running (the RadVol row is payload-only for now).

## Build

- Windows: `build_all.ps1` (single entry point: player ELF → outer payload → artifact hashes) or
  `src/build_standalone.ps1` for the outer payload alone (clang + lld against the PS5 payload SDK).
- The generated headers `src/ri_cave.h`, `src/cover_worker_cave.h`, `src/vi_radio_elf.h` and
  `src/sig_table.h` are rebuilt by the build scripts (via `src/radioinject/build_cover_worker.sh`,
  `src/radioinject/gen_ri_cave.py`, `src/gen_vi_radio_elf_h.py` and `src/sigs/mk_sig_h.py`) -
  do not hand-edit them.
- Signature table: `src/sigs/PPSA38500-01.002.001.txt` (facts + live checks). Host tests:
  `pwsh -File src/sigs/test.ps1`.
- `src/check_caves.py` validates every reserved range (0 problems required).

## Payload & files

- **Payload:** `vi-radio-v<version>.elf` (e.g. `vi-radio-v1.0.0.elf`) - a standalone ELF, loaded
  through the PS5 payload loader. The version comes from `src/version.h` (`VI_RADIO_VERSION`).
- **Config / data:** `/data/vi-radio/` (config `vi-radio.txt`; logs `radio.log` + `player.log`;
  covers `covers/<n>.rgba`).
- **Licence:** GNU GPL v3 (see [`LICENSE`](LICENSE)).

## Fellow Custom Radio Mods

VI-Radio isn't the only Custom Radio for GTA VI on PS5. Other active projects worth a look:

- **[FruityMusic](https://github.com/hadobedo/FruityMusic)** (hadobedo) - real-station factory.
- **[radio305-ps5](https://github.com/ZackBeal/radio305-ps5)** (ZackBeal) - the original no-ptrace inject approach.
- **[Leonida Enhanced Edition](https://github.com/lowbit/leonida-enhanced-edition)** (lowbit) - the VI-Patch continuation with an integrated Custom Radio.
- **[GTA6-FM](https://github.com/mastersword64/GTA6-FM)** (mastersword64).

## Credits

VI-Radio stands on other people's work. With thanks:

- **[VI-Patch](https://github.com/ZiZc3/VI-Patch)** (ZiZc3) - the radio and patch infrastructure this derives from.
- **[lowbit](https://github.com/lowbit)** - contributions to VI-Patch that VI-Radio adapts (wheel-only skip, live label/broadcast, BS.1770 loudness, Kaiser resampler, station-stay, one-player inject), and **[Leonida Enhanced Edition](https://github.com/lowbit/leonida-enhanced-edition)** - plumbing fixes adapted.
- **[dilalej](https://github.com/dilalej)** - VI-Patch PRs integrated.
- **[radio305-ps5](https://github.com/ZackBeal/radio305-ps5)** (ZackBeal) - the no-ptrace block-mapper mechanism (re-implemented).
- **[OnionHEN](https://github.com/aydencharles/onionhen)** (aydencharles) - process / speaker-service shims.
- **[ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)** (ps5-payload-dev) - the toolchain.
- **[dr_libs](https://github.com/mackron/dr_libs)** (mackron) - MP3 / FLAC / WAV decoding.
- **[stb](https://github.com/nothings/stb)** (nothings) - OGG decoding + cover images.
- **[minimp3](https://github.com/lieff/minimp3)** (lieff) - MP3 core (via dr_mp3).

**Coexistence / compatibility** (tested against, or referenced; no code reused): [ps5-fg-ng](https://github.com/Swordpdf/ps5-fgng) & [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) (Swordpdf); [hadobedo](https://github.com/hadobedo) (ps5-mvfg tests, FruityMusic, FruitBasket); [ViceTuner](https://github.com/HSgod/ViceTuner) (HSgod); [ps5-vicefx](https://github.com/windystrife/ps5-vicefx) (windystrife); [LPZ-Framegen](https://github.com/Lilpez/LPZ-Framegen) (Lilpez); [miami-ytradio](https://github.com/tepaseointenso/miami-ytradio); [PS5-Free-Radio-FM](https://github.com/corgan2222/PS5-Free-Radio-FM); [GTA6-Spotify-Radio](https://github.com/NEKOSAIKO/GTA6-Spotify-Radio); [vice-suite](https://github.com/voidgrain/vice-suite); [ps-patch-system](https://github.com/illusionyy/ps-patch-system). Other payloads that share game-code ranges with VI-Radio are tracked in the project's coexistence notes; they are not sources.
