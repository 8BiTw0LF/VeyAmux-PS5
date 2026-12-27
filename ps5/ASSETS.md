# Assets

The assets the title ships, written from `ps5/assets.json` by
`ps5/tools/build-assets.py --notices`. Only assets with a clear licence are
shipped: in PS5_VulkanTemplate, the asset pack's other files (the `assets`
submodule) stay out, and the samples that use them get the replacements here.

| Path under `/app0/assets/` | Asset | Author | Licence | Samples |
| --- | --- | --- | --- | --- |
| `Roboto-Medium.ttf` | [Roboto Medium](https://fonts.google.com/specimen/Roboto) | Christian Robertson (Google Fonts) | Apache-2.0 | all |
| `ui.png` | [Text and icons as distance fields](https://rsms.me/inter/) (drawn from the fonts and icons in assets/veyamux by tools/bake_ui.py) | rasmus andersson (Inter), Natanael Gama (Cinzel), CodeMan38 (Press Start 2P), Bitstream and the DejaVu authors (DejaVu Sans Mono), 8BiTw0LF (icons) | OFL-1.1, Bitstream-Vera, GPL-3.0-or-later | veyamux |
| `ui.bin` | [Where each character lies in ui.png](https://github.com/8BiTw0LF/VeyAmux) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `logo-vice.png` | [VeyAmux's logo, vice](https://github.com/8BiTw0LF/VeyAmux) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `logo-code.png` | [VeyAmux's logo, code](https://github.com/8BiTw0LF/VeyAmux) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `logo-inferno.png` | [VeyAmux's logo, inferno](https://github.com/8BiTw0LF/VeyAmux) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `logo-retro.png` | [VeyAmux's logo, retro](https://github.com/8BiTw0LF/VeyAmux) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `vice-street.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `vice-signs.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `vice-palms0.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `vice-palms1.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `vice-cover.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `noise.png` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `inferno-light.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `retro-plate.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `retro-light.jpg` | [VeyAmux's moving backgrounds](https://github.com/8BiTw0LF/VeyAmux) (rendered by VeyAmux tools/backgrounds) | 8BiTw0LF | GPL-3.0-or-later | veyamux |
| `code-glyphs.png` | [Katakana and figures as distance fields](https://github.com/notofonts/noto-cjk) (drawn and mirrored by VeyAmux tools/backgrounds) | Adobe, Google (Noto Sans CJK) | OFL-1.1 | veyamux |
| `nexus3.ogg` | [Nexus 3](https://github.com/8BiTw0LF/VeyAmux) | 8BiTw0LF | All rights reserved, shipped with VeyAmux by its author | veyamux |
| `nexus3-code.ogg` | [Nexus 3, cyberpunk](https://github.com/8BiTw0LF/VeyAmux) (arranged by VeyAmux tools/music) | 8BiTw0LF | All rights reserved, shipped with VeyAmux by its author | veyamux |
| `nexus3-inferno.ogg` | [Nexus 3, orchestra, played with the FluidR3 GM soundfont by Frank Wen (MIT)](https://github.com/8BiTw0LF/VeyAmux) (arranged by VeyAmux tools/music) | 8BiTw0LF | All rights reserved, shipped with VeyAmux by its author | veyamux |
| `nexus3-retro.ogg` | [Nexus 3, chiptune](https://github.com/8BiTw0LF/VeyAmux) (arranged by VeyAmux tools/music) | 8BiTw0LF | All rights reserved, shipped with VeyAmux by its author | veyamux |
| `cacert.pem` | [The certificates Mozilla trusts](https://curl.se/docs/caextract.html) (none) | Mozilla, curl.se/docs/caextract.html | MPL-2.0 | veyamux |
| `network.fgw` | [MihawkGen, the trained network d5](https://github.com/mihawk-99/PS5_MihawkGen) | Mihawk | GPL-3.0-or-later | veyamux |
