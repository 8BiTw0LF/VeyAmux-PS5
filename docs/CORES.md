# Your own cores, BIOS files and games

VeyAmux makes these folders the first time you open *Retro games*, on the console in **`/data/veyamux`** (what your FTP program
sees). The same folders work on a USB drive or extended storage, in a folder named **`veyamux`**. If your homebrew setup hides
`/data` from titles, they are in `/data/homebrew/PPSA99271/veyamux` instead; the page always shows the real path. ShadowMountPlus
1.7beta4 or newer shows titles `/data` and the drives.

| Folder | What goes in it |
|---|---|
| `games/<system>/` | your games: `games/snes/My Game.sfc`. Folders inside are fine, `.zip` too. Disc games: `.chd`, or `.cue` with its `.bin` files; several discs: an `.m3u` that lists them |
| `bios/` | BIOS files, with exactly the names the page shows |
| `cores/` | your own cores: `NAME_libretro.so`. One with the same name as a core of VeyAmux's is used instead of it |
| `options/` | every core's settings as text, made when the core has run once. Change a value after `=`; the next start uses it |
| `saves/`, `states/` | what the games saved, and where you left them |
| `veyamux.log` | what happened last time. Send it when something does not work |

A picture beside a game (`My Game.png` or `.jpg`, or in `images/`) is shown in the list. VeyAmux comes with **no games and no
BIOS files**: use your own copies.

## Playing
× ○ □ △ are the console's buttons in the same places (○ is A, × is B). **Tap the touch pad: Select. Hold it: the menu** (L3 + R3
too): save, go back, start over, change disc, the picture of an old TV, and at 120 Hz frame generation. A game goes on where you
left it. Up to four controllers. □ on the list changes the core when a system has more than one.

## Cores that come with VeyAmux
All that may be given on freely; `cores/SOURCES.txt` in the title's folder has each one's licence, authors and exact source.

| Systems | Cores |
|---|---|
| NES, Famicom Disk System | FCEUmm, Nestopia, Mesen |
| Super Nintendo | bsnes, Mesen-S |
| Game Boy, Color, Advance | Gambatte, SameBoy, mGBA, VBA Next |
| Nintendo 64, Dreamcast, PSP | Mupen64Plus-Next, Flycast, PPSSPP |
| Nintendo DS, Virtual Boy, Pokémon Mini, Game & Watch | melonDS, Beetle VB, PokeMini, GW |
| Mega Drive, Mega-CD, Master System, Game Gear, SG-1000 | ClownMDEmu, Gearsystem |
| Saturn, PlayStation | Beetle Saturn, PCSX ReARMed, Beetle PSX |
| PC Engine and CD, SuperGrafx, PC-FX | Beetle PCE Fast, Beetle SuperGrafx, Beetle PC-FX |
| Neo Geo CD, Neo Geo Pocket, WonderSwan, Supervision | NeoCD, Beetle NeoPop, Beetle Cygne, Potator |
| Atari 2600, 5200, 7800, 8-bit, Lynx | Stella 2014, a5200, ProSystem, Atari800, Handy |
| ColecoVision, Intellivision, Vectrex, Odyssey² | Gearcoleco, FreeIntv, vecx, O2EM |
| Amiga, ZX Spectrum, Amstrad CPC, MSX, Sharp X1, PC-98, DOS | PUAE, Fuse, Caprice32, blueMSX, X Millennium, NP2kai, DOSBox Pure |
| Doom, Quake | PrBoom, TyrQuake |
| No files needed | Mr. Boom, 2048 |

For Doom without buying anything: [Freedoom](https://freedoom.github.io) is a free game for it. Put `freedoom1.wad` in `games/doom/`.

**Not included**, because their licences forbid commercial use or giving them on this way: Snes9x, Genesis Plus GX, PicoDrive,
FinalBurn Neo, MAME 2003-Plus, Opera (3DO). VeyAmux knows them: put one built for the PS5 in `cores/`, and it is used for its systems.
The same goes for **VICE** (Commodore 64) and **Virtual Jaguar**: their licences are free, but the makers' own system files are built into them.

## Nintendo 64, Dreamcast and PSP
These three draw with the graphics chip. Games: `games/n64/` (`.z64`, `.n64`, `.v64`), `games/dreamcast/` (`.chd`, `.gdi`, `.cdi`),
`games/psp/` (`.iso`, `.cso`, `.chd`). None needs a BIOS. They draw at 2 to 4 times the original size to begin with; if a game is
not smooth, choose less in `options/`:

| Core | Setting | From the start |
|---|---|---|
| Nintendo 64 | `mupen64plus-parallel-rdp-upscaling` | `4x`, then halved (`mupen64plus-parallel-rdp-downscaling`) |
| Dreamcast | `reicast_internal_resolution` | `1280x960` |
| PSP | `ppsspp_internal_resolution` | `1920x1088` |

## Adding a core
A core must be **built for the PS5**; one for Windows, Linux or Android cannot run. Two ways:

1. A core from [PS5_RetroArch](https://github.com/mihawk-99/PS5_RetroArch) (its `cores/` folder) is made the same way as VeyAmux's.
   Copy it to `veyamux/cores/`. Cores that draw 3D with
   the graphics chip work when they use Vulkan; those that need OpenGL do not, and VeyAmux says so.
2. Build one: add a line to `cores/list.txt` and run `cores/build.sh NAME`, or give any core's Makefile VeyAmux's compiler:
   ```sh
   make platform=unix CC=$PWD/cores/sdk/cc CXX=$PWD/cores/sdk/c++
   ```
   `cores/sdk/check-core.py` tells whether the file is right, and `tests/cores.sh NAME` runs it on your PC, without a console.

If VeyAmux does not know the core, it becomes a system of its own: put its games, of any type, in `games/NAME/`.

A core that asks for a function VeyAmux has not is refused with that function's name on the screen and in the log. Send it to us.

## BIOS files
Only these systems cannot do without. The rest run without, some better with one; the page says which.

| System | One of these in `bios/` |
|---|---|
| Famicom Disk System | `disksys.rom` |
| PC Engine CD | `syscard3.pce` |
| PC-FX | `pcfx.rom` |
| Saturn | `sega_101.bin` (Japan), `mpr-17933.bin` (US, Europe) |
| Neo Geo CD | `neocd/neocd_z.rom`, `neocd/neocd_f.rom`, `neocd/front-sp1.bin`, `neocd/top-sp1.bin` … |
| ColecoVision | `colecovision.rom` |
| Intellivision | `exec.bin` and `grom.bin` |
| Odyssey² / Videopac | `o2rom.bin` (or `c52.bin`, `g7400.bin`, `jopac.bin`) |
| Sharp X1 | `xmil/IPLROM.X1` |
| Amiga | runs on AROS's free replacement; many games need `kick34005.A500` or `kick40068.A1200` |
