<p align="center"><img src="ps5/sce_sys/icon0.png" width="160" alt="VeyAmux for PS5"></p>
<h1 align="center">VeyAmux for PS5</h1>

VeyAmux as a homebrew title for the PlayStation 5: a launcher for the games on the console, your own retro games, and
VeyAmux's frame generation.
It is the console's side of [VeyAmux for Linux](https://github.com/8BiTw0LF/VeyAmux). For the base PS5 and the PS5 Pro.

> **Status: 0.3.1, early.** It runs on a PS5 Pro with firmware 14.42: the pages, the picture and Mr. Boom. Most cores and the base PS5
> have not been tried on a console yet ([the plan](docs/PLAN.md), in Danish).

<p align="center"><img src="docs/images/themes.jpg" width="860" alt="The start page in its four themes: Vice, a rainy neon street; Code, falling katakana; Inferno, a hall with a river of lava; Retro, a beige console with cartridges"></p>

## What it does
- **Games:** the games installed on the console, with their pictures. Pick one, and it starts.
- **Retro games:** 48 libretro cores for 46 systems, from the NES to the Nintendo 64, Dreamcast and PSP, with nine places to save in, rewind, going on where you left a game, buttons of your own,
  five CRT looks, four controllers, and 60 → 120 fps with frame generation. Two games need no files at all: Mr. Boom and
  2048. **[Add your own games, BIOS files and cores](docs/CORES.md).** No games or BIOS files are included.
  **RetroAchievements** (softcore), and **netplay** for two over the network, also with VeyAmux on Linux.
- **Moonlight:** the games on your PC (Sunshine), up to 4K and 120 fps, with frame generation, 7.1 sound, rumble, adaptive triggers, touch pad and motion.
- **Jellyfin and Plex:** your films and series, with frame generation between their pictures, decoded by the console's video chip, in 7.1 surround or virtual surround for headphones. **My films** plays your own files from the console or a USB drive.
- **YouTube** in VeyAmux itself, without advertisements: SponsorBlock, honest titles (DeArrow), speed, a queue, live, subtitles, up to 4K, with frame generation. Sign in with a code for your subscriptions and history, or use it without.
- **Twitch** in VeyAmux itself, without advertisements: what is live, categories, search, the channels you follow (kept on the console, no sign-in), past broadcasts, clips and the chat, with frame generation. When Twitch sends nothing but advertisements, it waits; it never shows them.
- **HDR:** VeyAmux, HDR films, YouTube and Moonlight in real HDR, and *SDR to HDR* for the rest of what VeyAmux shows.
- **Played last:** the five games you played last on the front page, whether they are PS5, PS4, retro or from a PC.
- **Try frame generation and CRT** (under *Settings*): [Abyssal Garden](https://github.com/Noniv/abyssal-garden), a world under water, at 30, 40 or 60 fps, with VeyAmux' own method from the Linux version
  making the frames in between, up to 120 fps. Compare side by side, or in slow motion, and see what a frame costs.
- **Four themes** with moving backgrounds, each with its own style of the music, and **eight languages**.

<p align="center"><img src="docs/images/demo.jpg" width="860" alt="The frame generation demo: 40 fps on the left, 120 fps with VeyAmux on the right"></p>

Frame generation and CRT looks in the console's own games are a test: one or the other, chosen for each game before it starts. PS4 games can also have their picture enlarged to 4K (Snapdragon Game Super Resolution 1), with or without frame generation; that part has not been seen on a console yet.

The CRT looks are ports of shaders from [libretro/slang-shaders](https://github.com/libretro/slang-shaders): CRT-Geom by cgwg, Themaister and DOLLS (GPL-2.0-or-later), CRT-Easymode by EasyMode (GPL), zfast-CRT and
zfast-LCD by Greg Hogan (GPL-2.0-or-later), and CRT-Lottes by Timothy Lottes (public domain).
Films and streams are enlarged with [Snapdragon Game Super Resolution 1](https://github.com/SnapdragonStudios/snapdragon-gsr) by Qualcomm (BSD-3-Clause; its licence stands in `shaders/glsl/veyamux/sgsr.glsl`).
The way into PS4 games follows what [VCFG](https://github.com/vcfg-labs/vcfg) (MIT) and [OpenGNM](https://github.com/PS4-OpenGNM/opengnm) (MIT) found out, and the room behind a game's own modules was found by
[ViceTuner](https://github.com/HSgod/ViceTuner) (GPL-3.0). Sending our own list of commands behind a game's, and leaving room for frame generation in games that take all of the
memory follow [Prism5](https://github.com/HSgod/Prism5) by HSgod and [ps5-mvfg and FGNG](https://github.com/Swordpdf/ps5-fgng) by Swordpdf and contributors (GPL-3.0); where GTA VI keeps the account of its memory is FGNG's finding. Holding a game at its first call follows [nexHEN](https://github.com/ItsJokerZz/nexHEN) by ItsJokerZz (GPL-3.0-or-later).

<p align="center"><img src="docs/images/retro.jpg" width="860" alt="Retro games: the systems on the left, a system's games on the right"></p>

## What it needs
A PS5 that already runs homebrew: kstuff, an ELF loader on port 9021, and ShadowMountPlus (or another way to show titles from
`/data/homebrew`). This project has nothing to do with how a console gets there, contains no games, firmware or keys, and starts
only games the console itself will start. Use it offline: a modified console can be banned from PSN.

## Install
**With the installer:** send [`VeyAmux-Installer.elf`](VeyAmux-Installer.elf) to the ELF loader (port 9021), with your payload sender or
`nc -q0 <the PS5's address> 9021 < VeyAmux-Installer.elf`. Messages on the screen say how it goes. It installs VeyAmux, or updates it and
keeps your settings and files:
1. A `VeyAmux-PS5-*.zip` on a USB drive (or in `/data`) that is newer than what you have is installed without touching the network.
2. Otherwise it fetches the newest release of this repository over HTTPS and installs it only if its checksum is right. A release
   has `VeyAmux-PS5-<version>.zip` attached.

**Later:** *Settings → Update VeyAmux* does the same from inside VeyAmux: it fetches the new version, closes, updates and opens again.
*Get test versions* also takes the newest build of `main` (the pre-release `debug-build`).

Its log is `/data/veyamux/installer.log`.

**By hand:** copy the folder `PPSA99271` to `/data/homebrew/` on the console and start VeyAmux from the home screen. Its helper,
`veyamuxd.elf`, lies in the same folder: VeyAmux sends it to the ELF loader by itself when you open *Games*.

## Build
On Linux, beside [PS5_VulkanTemplate](https://github.com/mihawk-99/PS5_VulkanTemplate)'s stack (its `ps5/tools/bootstrap.sh` sets
up PS5_Vulkan, PS5_Mesa and PS5_PayloadSDK):

```sh
ps5/tools/build.sh                                       # the title: dist/PPSA99271
PS5_PAYLOAD_SDK=<ps5-payload-dev/sdk> helper/build.sh    # the helper: dist/veyamuxd.elf
PS5_PAYLOAD_SDK=<ps5-payload-dev/sdk> installer/build.sh # the installer: VeyAmux-Installer.elf
cores/build.sh all                                       # the libretro cores: cores/out
tools/package.sh                                         # everything in one ZIP
tools/host.sh build && tools/host.sh shot page.png 30    # the same pages on this PC, without a console
tests/run.sh                                             # the music, the helper and what it refuses
tests/cores.sh                                           # the PS5's cores, run on this PC through VeyAmux's own loader
```

| Folder | |
|---|---|
| `examples/veyamux/` | the program: Vulkan, the pad, the backgrounds, the demo |
| `app/` | the pages, drawing, music, the games list, texts. Nothing of the console in it |
| `app/achievements.*`, `external/rcheevos/` | RetroAchievements |
| `app/tube/` | YouTube, after TizenTube, SmartTube and PStube |
| `app/titles.cpp`, `app/library.cpp` | the retro games: what is a game, what it is called, and its box art |
| `app/twitch/` | Twitch, after Twispero, signing in, and the way around its advertisements, after TwitchAdSolutions |
| `app/live/`, `external/moonlight-common-c/` | Moonlight, and what every live stream shares |
| `tools/music/` | how the Code theme's music is made |
| `app/netplay.*` | netplay, the same protocol as VeyAmux for Linux |
| `app/core/` | loading a core inside the title, and the functions it may use |
| `cores/` | which cores, at which revisions, and the compiler for them |
| `helper/` | `veyamuxd`, the payload that lists and starts games, and what the two say to each other |
| `ci/`, `.github/` | the automatic build: every push to `main` is a test version, a tag `VeyAmux-PS5-V.*` is a release |
| `installer/` | `VeyAmux-Installer.elf`, the payload that installs and updates VeyAmux |
| `app/media/`, `media/` | Jellyfin, Plex and the player; FFmpeg and dav1d are built by `media/build.sh` |
| `framegen/` | VeyAmux' own frame generation |
| `shaders/glsl/veyamux/` | the backgrounds (from VeyAmux for Linux), the interface, the demo's street |
| `base/`, `external/`, `ps5/` | the foundation: Mihawk's PS5 Vulkan Template, on Sascha Willems' Vulkan examples |

## Licence and thanks
VeyAmux is **GPL-3.0-or-later** (`LICENSE`); the foundation is MIT (`LICENSE-foundation.md`). The tune "Nexus 3" is by 8BiTw0LF.
Built on the work of **FFmpeg**, **dav1d**, **curl**, **Mbed TLS**, **Mihawk** (PS5 Vulkan Template, PS5 MihawkGen, PS5_Vulkan, PS5_Mesa, and the core loader from PS5_RetroArch), the **libretro** project and every core's authors, **TizenTube**, **SmartTube**, **PStube**, **SponsorBlock**, **unicxrn** (Twispero: how Twitch is asked, GPL-3.0), **pixeltris**, **ryanbr** and **Helli24** (TwitchAdSolutions, MIT) and **arthurbolsoni** (Purple AdBlock, Apache-2.0): the way around its advertisements, **Moonlight** (moonlight-common-c and moonlight-qt, GPL-3.0; enet and nanors, MIT), **RetroAchievements** (rcheevos, MIT), **Bill Gardner and Keith Martin**, MIT Media Lab (the KEMAR measurements behind virtual surround), **ProsperoLight** and **EVO Player** (how the console's video decoder and adaptive triggers are used, GPL-3.0), **Sascha Willems** (Vulkan examples), the
**Mesa** developers (RADV), **John Törnblom** and ps5-payload-dev (the payload SDK) **Rich Geldreich** (miniz, MIT), **Project Nayuki** (QR codes, MIT), **libretro-thumbnails** (box art), **itsPLK** (Payload Manager's DNS lookup, GPL-3.0), **illusionyy** and **edgar1016** (ps-patch-system; how a game's pointers are found without its tables), **kildahldev** (its place on firmware 14.40 to 14.42) and **dsancalm** (ps5-force-120hz): where the console decides on 120 Hz and VRR, Apache-2.0, **Pharaoh2k** (ps5debug-NG, GPL-3.0) and **Bryce4643** (Malice Menu): how the code of store games is locked from firmware 14 on, and that the way in goes through their data, **HSgod** (ViceTuner: how the console keeps pace at 120 Hz, GPL-3.0), **erickdavestech** and **porhe911** (ps5-dualsense-overlay and Common FPS for PS5: the way into the console's interface, GPL-3.0), **Daniel Stenberg** (curl), **Mbed TLS**, Mozilla's certificate list (MPL-2.0) and **Sean Barrett** (stb). Fonts: Inter,
Cinzel, Press Start 2P (OFL 1.1), DejaVu Sans Mono. Every asset and its licence: `ps5/ASSETS.md`.

Not made or endorsed by Sony Interactive Entertainment. "PlayStation" and "PS5" are its trademarks.
