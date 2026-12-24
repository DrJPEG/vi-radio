# VI-Radio

<p align="center">
  <strong>Standalone Custom Radio for Miami Simulator 6 on PS5.</strong>
</p>

<p align="center">
  <code>PPSA38500</code> &nbsp;&middot;&nbsp; <code>v01.002.001</code>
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
  its own name and picture in the wheel - put a `cover.png` or `cover.jpg` in the folder.
- **Controls:** **R2 / L2** (wheel open) = next / previous song &middot; **L3** (wheel open) = next
  playlist &middot; **L3 + D-pad Right / Left** = next / previous song anytime.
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
- **Custom 128x128 icon** per playlist.
- **Survives save loads and rest mode**; the last playlist is restored on the next start.

## Install

1. Load `vi-radio-v0.4.0-dev.elf` with your payload manager, **before** you start the game.
2. Put your music in place (see **Custom Radio** above).
3. Start the game, get in a car, open the radio wheel and pick **Custom**.

- Config: `/data/vi-radio/vi-radio.txt` - see **Settings** below.
- Log: `/data/vi-radio/radio.log`.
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

| Other mod | Status |
|---|---|
| **ps5-mvfg** - [hadobedo's fork, test builds up to Release 30](https://github.com/hadobedo/ps5-mvfg/releases) (mvfg v0.9-based, `ps5-fg-auto`) | **Works** (both load orders). |
| **ps5-mvfg** - stock `1.0.0-beta4` (`ps5-fg-ng`) | **Works**: the payload places its caves cooperatively, so ps5-fg-ng loads and its in-game Settings menu keeps working, beside Custom Radio (name, icon, audio). |
| **ps5-mvfg** - v0.10-era (`ps5-fg-autotest32`) | Not compatible: its launch hook occupies the text-padding loader cave; upstream request pending. |
| **Stock VI-Patch 1.9.5** | Supported with `Custom radio=0` **and** `Unlock hidden settings=0`. |
| ViceTuner v2.2.0 | Expected compatible (source analysis; not console-tested). |

**Do not mix with:** stock VI-Patch with `Custom radio=1` or `Gyro aim=1`, or the PS Patch System
XML "Gyro aim" entry.

`CAVES.md` lists the exact eboot / own-block / bss byte ranges this payload reserves, so other
payload and XML authors can coexist.

## Build

- Windows: `src/build_standalone.ps1` (clang + lld against the PS5 payload SDK).
- The generated headers `src/ri_cave.h`, `src/cover_worker_cave.h`, `src/vi_radio_elf.h` and
  `src/sig_table.h` are rebuilt by `src/build_standalone.ps1` (via `src/radioinject/build_cover_worker.sh`,
  `src/radioinject/gen_ri_cave.py`, `src/gen_vi_radio_elf_h.py` and `src/sigs/mk_sig_h.py`)
  - do not hand-edit them.
- Signature table: `src/sigs/PPSA38500-01.002.001.txt` (facts + live checks). Host tests:
  `pwsh -File src/sigs/test.ps1`. Host resolution against a decrypted eboot: see
  `docs/R0-SIGNATURE-LAYER.md`.
- `src/check_caves.py` validates every reserved range (0 problems required).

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

- **Payload:** `vi-radio-v<version>.elf` (e.g. `vi-radio-v0.4.0-dev.elf`) - a standalone ELF, loaded through the PS5 payload loader. The version comes from `src/version.h` (`VI_RADIO_VERSION`).
- **Config / data:** `/data/vi-radio/`.
- **Licence:** GNU GPL v3 (see [`LICENSE`](LICENSE)).

## Fellow Custom Radio Mods

VI-Radio isn't the only Custom Radio for GTA VI on PS5. Other active projects worth a look:

- **[FruityMusic](https://github.com/hadobedo/FruityMusic)** (hadobedo) - real-station factory.
- **[radio305-ps5](https://github.com/ZackBeal/radio305-ps5)** (ZackBeal) - the original no-ptrace inject approach.
- **[Leonida Enhanced Edition](https://github.com/lowbit/leonida-enhanced-edition)** (lowbit) - the VI-Patch continuation with an integrated Custom Radio.
- **[GTA6-FM](https://github.com/mastersword64/GTA6-FM)** (mastersword64).
