# Third-party notices

VI-Radio contains, links or follows code and methods from the projects below. Each keeps its own
licence; the licence texts are in the files or folders named.

## A. Bundled libraries

Each library carries its own licence text inside the vendored file. The column names the licence and
where it lives.

| What | Origin | Licence | Where it is used |
|---|---|---|---|
| dr_mp3 v0.7.5, dr_flac v0.13.5, dr_wav v0.14.7 | [dr_libs](https://github.com/mackron/dr_libs) by mackron | Public domain or MIT-0 (`LICENSE` text at the end of each file) | Radio player decoders, `src/radio/third_party/`; used by `src/radio/player/decoders.c` |
| stb_vorbis v1.25, stb_image v2.30 | [stb](https://github.com/nothings/stb) by nothings | Public domain or MIT (`LICENSE` text at the end of each file) | Radio player: OGG decoding and cover images, `src/radio/third_party/` |
| minimp3 | [minimp3](https://github.com/lieff/minimp3) by lieff | CC0-1.0 | Bundled indirectly: dr_mp3's MP3 core is minimp3-derived |

## B. Adapted code

Code, methods or infrastructure that VI-Radio derives from or adapts. Attribution is given here;
see each upstream project for its own terms.

| What | Origin | Licence | Where it is used |
|---|---|---|---|
| Radio and patch infrastructure (cave/tab map, inject) | [VI-Patch](https://github.com/ZiZc3/VI-Patch) by ZiZc3 | Credited project (no licence qualifier) | The radio and patch infrastructure VI-Radio derives from |
| Wheel-only skip (#174), live label/broadcast (#122, #175, #215), station-stay (#250), one-player inject (#219), Kaiser resampler (#173), BS.1770 loudness (#122) | [lowbit](https://github.com/lowbit) - contributions to VI-Patch | Credited contributions | Adapted in VI-Radio |
| VI-Patch PRs #223, #228 | [dilalej](https://github.com/dilalej) | Credited contributions | Integrated into VI-Radio |
| No-ptrace block-mapper mechanism (re-implemented) | [radio305-ps5](https://github.com/ZackBeal/radio305-ps5) by ZackBeal | GPL-3.0-or-later | The no-ptrace block-mapper mechanism |
| Process / speaker-service shims | [OnionHEN](https://github.com/aydencharles/onionhen) by aydencharles | GPL-3.0 | `src/radio/onion/`, `src/radio/svc/` |
| Plumbing fixes | [Leonida Enhanced Edition](https://github.com/lowbit/leonida-enhanced-edition) by lowbit | Credited project (no licence qualifier) | Plumbing fixes adapted |
| Build toolchain | [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) by ps5-payload-dev — official v0.50 release; only `target/lib/crt1.o` rebuilt from the v0.50 CRT with `crt/kernel.c` pinned to upstream [`dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0`](https://github.com/ps5-payload-dev/sdk/commit/dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0), incorporating `6dfb63e80473652badecb1bbe56897a884fd0733` (`case 0x14230000`, FW 14.23), `d981b98252c527df2e45a91a643a50d6df5a7f84` (`case 0x14400000`, FW 14.40) and the pinned tip (`case 0x14420000`, FW 14.42), all unreleased at v0.50; drop this CRT rebuild at the next SDK release containing them. Provenance records, manifests and the restore hashes for the pinned `crt1.o` are kept in `docs/sdk-provenance/` | GPL-3.0-or-later (files under `include/freebsd/**` are BSD) | The build toolchain |

## C. Reference / compatibility

Acknowledged for reference and compatibility. No code was reused.

| What | Origin | Licence | Where it is used |
|---|---|---|---|
| Coexistence target | [ps5-fg-ng](https://github.com/Swordpdf/ps5-fgng) & [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) (now redirects to `ps5-fgng` — same upstream repo, renamed) by Swordpdf | GPL-3.0 | Reference / compatibility only |
| Test builds, FruityMusic, FruitBasket | [hadobedo](https://github.com/hadobedo) - `hadobedo/ps5-mvfg` test builds, [FruityMusic](https://github.com/hadobedo/FruityMusic) | GPL-3.0 | Reference / compatibility only |
| Reference | [GTA6-FM](https://github.com/mastersword64/GTA6-FM) by mastersword64 | - | Reference / compatibility only |
| Reference (formerly `ps5-fpsunlocker-gta6`) | [ViceTuner](https://github.com/HSgod/ViceTuner) by HSgod | GPL-3.0 | Reference / compatibility only |
| Reference | [ps5-vicefx](https://github.com/windystrife/ps5-vicefx) by windystrife | GPL-3.0 | Reference / compatibility only |
| Reference | [LPZ-Framegen](https://github.com/Lilpez/LPZ-Framegen) by Lilpez | GPL-3.0 | Reference / compatibility only |
| Reference | [miami-ytradio](https://github.com/tepaseointenso/miami-ytradio) by tepaseointenso | GPL-3.0 | Reference / compatibility only |
| Reference | [PS5-Free-Radio-FM](https://github.com/corgan2222/PS5-Free-Radio-FM) by corgan2222 | GPL-3.0 | Reference / compatibility only |
| Reference | [GTA6-Spotify-Radio](https://github.com/NEKOSAIKO/GTA6-Spotify-Radio) by NEKOSAIKO | MIT | Reference / compatibility only |
| Reference | [vice-suite](https://github.com/voidgrain/vice-suite) by voidgrain | CC BY-NC-SA 4.0 | Reference / compatibility only |
| Reference | [ps-patch-system](https://github.com/illusionyy/ps-patch-system) by illusionyy | Apache-2.0 | Reference / compatibility only |

## D. This project's own licensing

- VI-Radio payload: **GPL-3.0**.
- Signature data (`src/sigs/`): **CC0-1.0**.
- Signature tools: **GPL-3.0-or-later**.

## E. Coexistence registry

Other payloads that share game-code ranges with VI-Radio (CheatRunner, the GTA VI TR payload,
rawaim, vice-mod-menu-ps5, gta6-carnames/blinker, the ps-patch-miami XML pack) are tracked in the
project's coexistence notes; they are not code sources.
