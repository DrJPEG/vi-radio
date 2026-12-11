# Changelog

## v0.2.0-beta - 2026-12-11

Coexistence and upstream-parity milestone.

### Added
- Folders / playlists: each music sub-folder is its own station; **L3** switches playlists;
  per-playlist covers.
- Live wheel label `playlist / song / artist`, refreshed on the fly.
- Wheel-only skip: **R2** next / **L2** previous while the wheel is open on Custom.
- Stereo playback (the hidden station's mono effect is cleared).
- Kaiser-window 44.1 kHz resampler in the embedded player (no aliasing / treble loss).
- Loudness levelling (BS.1770) and a limiter.
- Up to 16 playlists; album-only library detection.

### Compatibility
- **ps5-mvfg 1.0.0-beta4 (`ps5-fg-ng`) now coexists.** The payload moves its live game-side state
  and its names data into its own mapped block, places its eboot-text caves adaptively around
  ps5-fg-ng's launch allocation, and chains the game's text-lookup site through ps5-fg-ng's own
  hook. Result: ps5-fg-ng loads, Custom Radio works (name, icon, audio), and the game's Settings
  menu keeps working.
- ps5-mvfg Release 30 (test24-era, `ps5-fg-auto`) still works in both load orders.
- Stock VI-Patch 1.9.5 supported with `Custom radio=0` + `Unlock hidden settings=0`.

### Changed
- New default wheel icon (the VI-Radio logo).
- The boot summary no longer shows an on-screen "N patches applied" notification (logged only).

### Fixed
- Stale wheel label after a skip; R2/L2 firing outside the wheel; double audio at the hidden
  station's own song changes; non-English station-name ownership.
- Added `CAVES.md` - the reserved byte-range reference for other payloads.

## Alpha draft - 2026-12-08

- Initial public draft: Custom station, custom icon, music through the game's own wave player.
