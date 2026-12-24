<p align="center"><img src="ps5/sce_sys/icon0.png" width="160" alt="VeyAmux for PS5"></p>
<h1 align="center">VeyAmux for PS5</h1>

VeyAmux as a homebrew title for the PlayStation 5: a launcher for the games on the console, and VeyAmux's frame generation.
It is the console's side of [VeyAmux for Linux](https://github.com/8BiTw0LF/VeyAmux). For the base PS5 and the PS5 Pro.

> **Status: 0.2, not yet run on a console.** The title is built for the PS5, and all its pages, the music, the helper and the
> frame generation run on a PC with the same code. What a console says to it is the next step ([the plan](docs/PLAN.md), in Danish).

<p align="center"><img src="docs/images/themes.jpg" width="860" alt="The start page in its four themes: Vice, a rainy neon street; Code, falling katakana; Inferno, a hall with a river of lava; Retro, a beige console with cartridges"></p>

## What it does
- **Games:** the games installed on the console, with their pictures. Pick one, and it starts.
- **Try frame generation:** a drive through a neon street at 30, 40 or 60 fps, with [MihawkGen](https://github.com/mihawk-99/PS5_MihawkGen)
  making the frames in between, up to 120 fps. Compare side by side, or in slow motion, and see what a frame costs.
- **Four themes** with moving backgrounds, each with its own style of the music, and **eight languages**.

<p align="center"><img src="docs/images/demo.jpg" width="860" alt="The frame generation demo: 40 fps on the left, 120 fps with VeyAmux on the right"></p>

Frame generation in the console's own games is planned, not there yet.

## What it needs
A PS5 that already runs homebrew: kstuff, an ELF loader on port 9021, and ShadowMountPlus (or another way to show titles from
`/data/homebrew`). This project has nothing to do with how a console gets there, contains no games, firmware or keys, and starts
only games the console itself will start. Use it offline: a modified console can be banned from PSN.

## Install
Copy the folder `PPSA99271` to `/data/homebrew/` on the console and start VeyAmux from the home screen. Its helper,
`veyamuxd.elf`, lies in the same folder: VeyAmux sends it to the ELF loader by itself when you open *Games*.

## Build
On Linux, beside [PS5_VulkanTemplate](https://github.com/mihawk-99/PS5_VulkanTemplate)'s stack (its `ps5/tools/bootstrap.sh` sets
up PS5_Vulkan, PS5_Mesa and PS5_PayloadSDK):

```sh
ps5/tools/build.sh                                       # the title: dist/PPSA99271
PS5_PAYLOAD_SDK=<ps5-payload-dev/sdk> helper/build.sh    # the helper: dist/veyamuxd.elf
tools/package.sh                                         # both in one ZIP
tools/host.sh build && tools/host.sh shot page.png 30    # the same pages on this PC, without a console
tests/run.sh                                             # the music, the helper and what it refuses
```

| Folder | |
|---|---|
| `examples/veyamux/` | the program: Vulkan, the pad, the backgrounds, the demo |
| `app/` | the pages, drawing, music, the games list, texts. Nothing of the console in it |
| `helper/` | `veyamuxd`, the payload that lists and starts games, and what the two say to each other |
| `framegen/` | MihawkGen |
| `shaders/glsl/veyamux/` | the backgrounds (from VeyAmux for Linux), the interface, the demo's street |
| `base/`, `external/`, `ps5/` | the foundation: Mihawk's PS5 Vulkan Template, on Sascha Willems' Vulkan examples |

## Licence and thanks
VeyAmux is **GPL-3.0-or-later** (`LICENSE`); the foundation is MIT (`LICENSE-foundation.md`). The tune "Nexus 3" is by 8BiTw0LF.
Built on the work of **Mihawk** (PS5 Vulkan Template, PS5_Vulkan, PS5_Mesa, MihawkGen), **Sascha Willems** (Vulkan examples), the
**Mesa** developers (RADV), **John Törnblom** and ps5-payload-dev (the payload SDK) and **Sean Barrett** (stb). Fonts: Inter,
Cinzel, Press Start 2P (OFL 1.1), DejaVu Sans Mono. Every asset and its licence: `ps5/ASSETS.md`.

Not made or endorsed by Sony Interactive Entertainment. "PlayStation" and "PS5" are its trademarks.
