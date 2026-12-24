# VI-Radio

![VI-Radio](src/icon/banner.jpg)

<p align="center">
  <strong>Standalone Custom Radio for Miami Simulator 6 on PS5.</strong>
</p>

<p align="center">
  <code>PPSA38500</code> &nbsp;&middot;&nbsp; game <code>01.002.001</code>
</p>

---

VI-Radio is a standalone payload **optimized to be as lean as possible** - a minimal payload that
does only the radio path - and **built specifically to coexist with other mods**. It prioritizes the
game's **own (diegetic, in-game) radio** above everything else: you add a **Custom** station to the
radio wheel and **your own music** plays *through the game's own wave player*, not overlaid on top.
It is derived from [VI-Patch](https://github.com/ZiZc3/VI-Patch)'s radio implementation and runs on
its own (the stock VI-Patch is **not** needed).

---

## Custom Radio

In a car, open the radio wheel and pick **Custom** - a new station that plays **your own music**
through the game's own radio. Drop your **MP3, FLAC, OGG or WAV** files into `/data/vi-radio/music/`
and each folder becomes a playlist: **the folder is the playlist**, and the wheel shows its name and
picture as you scroll. Nothing hidden is needed - the station, its playlist names and its covers all
appear on the stock wheel.

> [!TIP]
> Custom is the game's hidden station — **Thrillbilly Mud Club Radio** (`0xFD094486`) — unlocked
> onto the wheel (index 39), so it behaves like any other station: it keeps playing in the background
> and is where you left it when you come back. Its wheel icon borrows The Vault's slot.

## Features

- **Music through the game's own radio** - the wave player's slot 0 is driven from a ring in game
  memory; one player only, so the audio never doubles.
- **Stereo output + 44.1 kHz Kaiser resampler** - stereo out (the hidden station's mono effect is
  cleared) via a Kaiser-window resampler, so no aliasing or treble loss.
- **Loudness levelling** - BS.1770, -12 LUFS target (`loudness=` in the config) plus a limiter.
- **Multiple playlists from folders** - up to 16, each folder its own playlist (see **Music, Paths &
  Custom Cover Art**).
- **Per-playlist covers + hue-rotated stock covers** - your own `cover.png` / `cover.jpg`, or a
  built-in stock cover with a per-playlist hue rotation.
- **Live cover switching while the wheel is open** - the cover updates live as you switch playlists,
  with no need to reopen the wheel. We believe VI-Radio is the only repo with this.
- **Live label** - the wheel's `playlist / song / artist` line refreshes on the fly, without
  reopening the wheel.
- **Multiple formats** - MP3 / FLAC / OGG / WAV.
- **Survives save loads and rest mode** - the last playlist is restored on the next start.

## Controls

Every pad input VI-Radio handles goes through `rc_pad()`; there is no other binding. The playlist
switches and L2 / R2 need the wheel **open on Custom**; the L3 + D-pad skip only works with the wheel
**closed** (not open on Custom).

**Wheel open on Custom**

| Playlist switch | Previous playlist | Next playlist |
|---|---|---|
| **DEFAULT** (`playlist_button=0`) | **Square** | **Circle** |
| `playlist_button=1` | **L3** | **R3** |

- **Song skip:** **L2** = previous song, **R2** = next song.

**Wheel closed** (not open on Custom)

- **L3 + D-pad Left** = previous song; **L3 + D-pad Right** = next song.

The L3 + D-pad skip is intentionally **off while the wheel is open** (the wheel is held with D-pad
Left, so L3 + Left would otherwise read as "previous song"); use L2 / R2 there instead.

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
| `live_label=2` | `2` | **experimental**. `0`: off; `1`: neighbour hop (re-reads via a neighbouring station - unclear, may flicker); `2`: same-station refresh (rebuilds the label on the current station). |
| `playlist_button=0` | `0` | `0`: **Square = previous playlist, Circle = next playlist**; `1`: **L3 = previous, R3 = next**. |

## Compatibility

Works alongside these mods, each with the quirk we saw (tested on console, 2026-12-22/23):

- **ps5-fg-ng** - fine; only a rare SIGBUS / `copyin` crash while using the radio wheel with fg-ng
  resident (see **Known issues & fixes**).
- **ps5-mvfg** - fine (v0.10); v0.9 is expected-equivalent via the FGNG lineage.
- **stock VI-Patch 1.9.5** - fine with `Custom radio=0` and `=1`; VI-Patch skips its own Custom radio
  when both are active (one player, no double audio), and the station survives `Unlock=1`.
- **Leonida Enhanced Edition** - fine with `Custom radio=0` and `=1`; LEE's own Custom radio is
  skipped gracefully, and VI-Radio owns the wave-player slot.
- **ViceTuner** - fine.
- **ViceFX** - fine.
- **LPZ Framegen** - fine (a transient 7/8 signature check, inject still applied).
- **FruityMusic** - **untested** (binaries unavailable).

**R3 + D-pad Left = Freecam quirk.** With `playlist_button=1`, **R3 = next playlist**. Leonida
Enhanced Edition and stock VI-Patch bind **Freecam to R3 + D-pad Left**. Because the wheel is held
open with D-pad Left, **R3-while-open lands on R3 + Left = Freecam, so the next-playlist switch never
fires under LEE / VI-Patch**; **L3 = previous playlist is unaffected and works**. The default
`playlist_button` and the standalone case are fine.

`CAVES.md` lists the exact eboot / own-block / bss byte ranges VI-Radio reserves, so other payload
and XML authors can coexist.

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
