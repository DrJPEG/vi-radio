# VI-Radio

![VI-Radio](src/icon/banner.jpg)

<p align="center">
  <strong>Standalone Custom Radio for Miami Simulator 6 on PS5.</strong>
</p>

<p align="center">
<code>PPSA38500</code> &nbsp;&middot;&nbsp; <code>PPSA01547</code></p>
<p align="center">
<code>01.002.001</code> &nbsp;&middot;&nbsp; <code>01.003.001</code></p>

---

VI-Radio is a standalone Custom Radio mod **optimized to be as lean as possible** and **built specifically to coexist with other popular mods**. It prioritizes the
game's **own (diegetic, in-game) radio** above all else: you add a **Custom** station to the
radio wheel and **your own music** plays *through the game's own wave player*, not overlaid on top.
It is derived & optimized from [VI-Patch](https://github.com/ZiZc3/VI-Patch)'s radio implementation and runs on
its own.

---

## Custom Radio

In a car, open the radio wheel and pick **Custom** - a new station that plays **your own music**
through the game's radio. Drop your **MP3, FLAC, OGG or WAV** files into sub-folders located in `/data/vi-radio/music/`.
Each folder becomes its own playlist, and the wheel shows its name & custom playlist art
in the radio wheel.
>[!NOTE]
> Custom uses the game's hidden station — **Thrillbilly Mud Club Radio** (`0xFD094486`) — unlocked
> onto the wheel (index 39), so it behaves like any other station: it keeps playing in the background
> and is where you left it when you come back.
<div align="center">
  
![VI-Radio Custom Radio wheel](src/icon/radio-wheel.gif)

</div>

## Features

- **Music through the game's radio** - the wave player's slot 0 is driven from a ring in game
  memory
- **Stereo output + 44.1 kHz Kaiser resampler** - stereo out via a Kaiser-window resampler; no aliasing or treble loss.
- **Loudness levelling** - BS.1770, -12 LUFS target (`loudness=` in the config) plus a limiter.
- **Multiple playlists from folders** - up to 16, each folder its own playlist (see **Music, Paths &
  Custom Cover Art**).
- **Per-playlist covers + hue-rotated stock covers** - your own `cover.png` / `cover.jpg`, or a
  built-in stock cover with an automatic, per-playlist hue rotation.
- **Live label switching** - the wheel's `playlist / song / artist` line refreshes *live*.
- **Live cover switching** - the cover updates *live* as you switch playlists.
- **Multiple formats** - MP3 / FLAC / OGG / WAV.
- **One payload for each game version** - automatic detection on which version you are running.
- **Survives save loads and rest mode** - the last playlist is restored on the next start.

## Controls

**Radio Wheel Open**

- **Song skip:** **L2** / **R2** = prev / next song.
- **Change playlist:** **Square** / **Circle** = prev / next playlist.
>[!TIP]
> Playlist controls can be changed to stock Leonida Enhanced Edition controls (L3 / R3).
> See: Settings

**Radio Wheel Closed**

- **L3 + D-pad Left** / **Right** = prev / next song.

## Music, Paths & Custom Cover Art

A typical `/data/vi-radio/` looks like this:

```text
/data/vi-radio/
├── vi-radio.txt            settings (optional)
├── music/
│   ├── VI-Punk/            playlist 1 - folder name = playlist name
│   │   ├── cover.png       playlist cover (PNG or JPEG, any size)
│   │   ├── 01 - Nihilist.mp3
│   │   ├── 02 - Pieces.flac
│   │   └── 03 - Let Me Be Your Dog.ogg
│   ├── Synthwave/          playlist 2
│   │   ├── cover.jpg
│   │   └── ...
│   └── Chill/              playlist 3 - no cover image -> built-in stock cover
│       └── ...
└── covers/                 generated 128x128 covers (written by VI-Radio)
    └── ...
```

- **Playlists:** each sub-folder of `/data/vi-radio/music/` is its own playlist (up to 16),
  named after the folder.
- **Default playlist:** loose audio files placed directly in `music/` (not in a sub-folder)
  form the default playlist.
- **Covers:** put a `cover.png` or `cover.jpg` in the playlist folder (`cover.jpeg`,
  upper-case variants, or the first `.png` / `.jpg` / `.jpeg` in the folder also work).
  **PNG or JPEG only, any size** - the image is centre-cropped to a square and box-averaged
  down to 128x128 RGBA, then written to `/data/vi-radio/covers/<index>.rgba`. Playlists with no cover
  image get a built-in stock cover with a per-playlist hue rotation.
- **Live covers** - the cover updates live while the wheel is open
- **Audio formats:** MP3, FLAC, OGG, WAV.
- **USB:** a `radio` or `music` folder on a USB drive is scanned too.
- **Legacy:** the old `/data/vi-patch/radio/` path is still scanned.


## Install

### PS5 Payload Manager (auto-updates)

1. Open **PS5 Payload Manager** -> **Settings**, enable **Multiple Payload Sources**.
2. Go to **Manage Sources** -> **+ Add Source**.
3. Paste:

   ```
   https://raw.githubusercontent.com/DrJPEG/vi-radio/main/repo.json
   ```

Then install or update **VI-Radio** from the Payload Manager catalog. `repo.json` always points at the latest release ELF.

### Direct

1. Download `vi-radio-v1.1.1.elf` from from [**Releases**](https://github.com/DrJPEG/vi-radio/releases/latest) (one ELF for GTA VI `01.002.001` & `01.003.001`; the version is detected at startup).
2. Load the payload to your payload manager, **before** you start the game.
3. Put your music in place (see **Music, Paths & Custom Cover Art** above).
4. Start the game, get in a car, open the radio wheel and pick **Custom**.

- Config: `/data/vi-radio/vi-radio.txt` - see **Settings** below.
- Logs: `/data/vi-radio/radio.log` (payload) and `/data/vi-radio/player.log` (player).
- Covers: the payload converts `<playlist>/cover.png` into `/data/vi-radio/covers/<n>.rgba`.

## Settings

All settings live in **ONE** file: `/data/vi-radio/vi-radio.txt`. The payload writes it on first
run; edit it over FTP, and it is re-read every time the game starts.

| Option | Default | Description |
|---|---|---|
| `shuffle=1` | `1` | Shuffle the track order. |
| `volume=100` | `100` | Playback volume, 0-100. |
| `loudness=-12` | `-12` | LUFS levelling target. |
| `tags=1` | `1` | `1`: read ID3/FLAC tags for the on-screen label; `0`: use file names. |
| `live=1` | `1` | `1`: live broadcast, the station moves on while unheard (tuning back in lands where the station is now); `0`: the song stays where it stopped. |
| `live_label=1` | `1` | `1`: refresh the wheel song label live (rebuilds the label on the current station); `0`: off. |
| `playlist_button=0` | `0` | `0`: **Square / Circle = prev/next playlist**; `1`: **L3 / R3 = prev/next**. |

> Older files may still contain `mode=` or `autostart=` lines from earlier versions: they are ignored and
> never written again. The radio plays in vehicles only (on foot it pauses) unless the radio is injected,
> in which case the game decides where it is heard; the payload resumes the player once the radio is on.

## Compatibility

Works alongside the following mods:

| Mod | Status | Notes |
|---|---|---|
| **ps5-fg-ng** | ✅ | FGNG v1.0.1 tested alongside v1.1.1 (2027-01-01); a *rare* SIGBUS / `copyin` crash was observed occasionally (see **Known issues & fixes**) |
| **ps5-mvfg** | ✅ | Tested with v0.10 & v0.9 |
| **VI.QSSR** | ✅ | Quick Spectral Super Resolution (QSSR) upscaler - adds an upscaling option under Settings → Display (shares Leonida EE's menu); tested alongside v1.1.1 (2027-01-01) |
| **ViceTuner** | ✅ | |
| **ViceFX** | ✅ | |
| **LPZ Framegen** | ✅ | |
| **VI-Patch 1.9.5** | ✅ | Works with any settings applied: VI-Patch skips its own Custom radio when both are active |
| **Leonida Enhanced Edition** | ✅ | Works with any settings applied: LEE's own Custom radio is skipped gracefully. ⚠️ See the `playlist_button=1` quirk below. |
  >[!NOTE]
  > **R3 + D-pad Left = Freecam quirk.** With `playlist_button=1`, **R3 = next playlist**. Leonida
  > Enhanced Edition and stock VI-Patch bind **Freecam to R3 + D-pad Left**. Because the wheel is held
  > open with D-pad Left, **R3-while-open lands on R3 + Left = Freecam, so the next-playlist switch never
  > fires under LEE / VI-Patch**; **L3 = previous playlist is unaffected and works**. The default
  > `playlist_button` and the standalone case are fine.

> [!TIP]
> `CAVES.md` lists the exact eboot / own-block / bss byte ranges VI-Radio reserves, so other payload
> and XML authors can coexist.

## Known issues & fixes

If you're seeing crashes, **back up your saves first**, then try these fixes:

- **Rare crash with ps5-fg-ng (SIGBUS / `copyin`).** Using the radio wheel while
  ps5-fg-ng is resident can *rarely* crash the game; standalone (with no fg-ng)
  is unaffected. Fix: load a different save, or **re-save in place** over it
  (the affected state clears); and avoid the radio wheel while fg-ng is still
  starting up.
- **A save that crashes on load with Custom radio.** Load it once and re-save
  (or load a different save); it then loads fine.
- **No on-screen feedback for the radio volume** while the radio player is
  running (the RadVol row is payload-only for now).

## Build

- `build_all.ps1` is the single entry point (player ELF → one outer payload `vi-radio-v<VI_RADIO_VERSION>.elf` for both game versions → artifact hashes); no `-GameVersion` any more.
- Generator-produced files (never hand-edit): per-version `src/game/<version>/{ri_cave.h,sig_table.h,crg_bytes.h,iconpick2.h,ri_stay_code.h}` (`src/gen_ri_cave_h.ps1`, `src/gen_crg_bytes.py`, `src/asm/gen_ri_stay.py`), per-version tables `src/bindings_common.h`, `src/ver_table.h`, `src/ver_tables.c` (`src/gen_ver_tables.py`), plus `src/cover_worker_cave.h`, `src/vi_radio_elf.h` and `src/own_bootstrap.h` as before.
- Signature tables: `src/sigs/PPSA38500-01.002.001.txt` and `src/sigs/PPSA38500-01.003.001.txt` (facts + live checks).
- Verifiers: `verify_jumps.py --game-version <v>`, `verify_payload_refs.py --game-version <v>`, `check_caves.py`, `verify_ri_cave.py`, `verify_generated.py <elf>` — all run by the build for both versions; `src/check_caves.py` validates every reserved range (0 problems required).

## Payload & files

- **Payload:** `vi-radio-v1.1.1.elf` - a standalone ELF, loaded through the PS5 payload loader. One ELF covers GTA VI `01.002.001` and `01.003.001`: the version is detected at startup and the corresponding per-version table is selected.
- **Config / data:** `/data/vi-radio/` (config `vi-radio.txt`; logs `radio.log` + `player.log`; covers `covers/<n>.rgba`).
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
