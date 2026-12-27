#!/usr/bin/env python3
"""The pictures behind VeyAmux on the console's home screen: make.py [FOLDER]. Writes pic0.png (while it is picked) and pic1.png (while it starts), 3840 x
2160. The console draws its own things on top: the row of games (to 29 % down), the title and the button (the left third below 60 %), and the time played
(at the right below 77 %). The words stay clear of all of them. The home screen takes a picture in only when a title
is installed (PS5_ArtSwap found that out): VeyAmux installed before it had one must be taken off and added again once, in ShadowMount+. Needs numpy, Pillow and Chrome."""
import pathlib, subprocess, sys, tempfile
import numpy as np
from PIL import Image
here = pathlib.Path(__file__).resolve().parent; art = here.parent.parent/'assets/veyamux'; out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.'); W, H = 3840, 2160
def light():                                           # the colours of the Vice theme as bands of light in the dark, nothing of its street
    y, x = np.mgrid[0:H, 0:W].astype(np.float32); u, v = x / W, y / H; p = np.zeros((H, W, 3), np.float32)
    p += np.array([13, 7, 22], np.float32) + v[..., None] * np.array([10, 2, 16], np.float32)
    for cx, cy, rx, ry, c in ((.98, 1.02, .55, .60, (190, 28, 104)), (.62, 1.12, .42, .34, (214, 92, 34)), (1.02, .10, .42, .50, (18, 112, 128)), (.10, 1.10, .50, .45, (74, 22, 120)), (.45, .0, .5, .35, (44, 18, 82))):
        p += (np.exp(-(((u - cx) / rx) ** 2 + ((v - cy) / ry) ** 2) * 1.6) * .62)[..., None] * np.array(c, np.float32)
    t = np.linspace(0, 1, W, dtype=np.float32); rows = np.arange(H, dtype=np.float32)[:, None]; pink, orange, teal = (np.array(c, np.float32) for c in ((255, 61, 142), (255, 157, 61), (54, 226, 214)))
    def band(n, base, spread, lift, turn, a, b, strength):       # many fine lines that run beside each other and cross
        for i in range(n):
            k = i / (n - 1); at = base + spread * (k - .5) * (.25 + 1.5 * np.sin(np.pi * (t * .9 + turn)) ** 2) + lift * np.sin(2 * np.pi * (t * .62 + turn + k * .16)) - .13 * t ** 2; at *= H
            d = np.abs(rows - at); s = .35 + .65 * np.clip((t - .02) / .5, 0, 1); line = (np.exp(-(d / 1.7) ** 2) + .20 * np.exp(-(d / 9) ** 2) + .035 * np.exp(-(d / 60) ** 2)) * s * strength * (.35 + .65 * np.sin(np.pi * k) ** 2)
            p[:] += line[..., None] * (a + (b - a) * np.clip(t * 1.1 - .1 + .25 * (k - .5), 0, 1)[None, :, None])
    band(26, 1.05, .30, .05, .10, orange, pink, .46); band(18, 1.03, .20, .06, .47, pink, teal, .26)
    rng = np.random.default_rng(7); p += (rng.random((H, W, 1), np.float32) - rng.random((H, W, 1), np.float32)) * 1.1         # (so that the dark has no steps in it)
    return np.clip(p, 0, 255).astype(np.uint8)
def words(name, body):
    page = f'''<meta charset="utf-8"><style>@font-face{{font-family:I;font-weight:700;src:url(file://{art}/fonts/Inter-Bold.otf)}}@font-face{{font-family:I;font-weight:500;src:url(file://{art}/fonts/Inter-Medium.otf)}}
*{{margin:0;box-sizing:border-box}}body{{width:{W}px;height:{H}px;font-family:I;font-weight:500;color:#f2e9ff;position:relative;overflow:hidden;background:transparent}}
main{{position:absolute;left:1580px;top:690px;width:1920px}}h1{{font-weight:700;font-size:136px;line-height:1.06;letter-spacing:-3.5px;color:#fff}}h1 b{{background:linear-gradient(95deg,#ff9d3d,#ff3d8e);-webkit-background-clip:text;color:transparent}}
p.l{{font-size:49px;line-height:1.42;color:#cdb9ea;margin-top:38px;width:1700px}}section{{display:grid;grid-template-columns:1fr 1fr;gap:50px 70px;margin-top:78px}}article{{display:flex;gap:34px;align-items:flex-start}}
i{{flex:none;width:104px;height:104px;border-radius:28px;display:grid;place-items:center;background:#0d0716b8;border:2.5px solid var(--c)}}i svg{{width:58px;height:58px;color:var(--c);stroke:var(--c)}}h2{{font-weight:700;font-size:46px;color:#fff;line-height:1.15}}article p{{font-size:39px;line-height:1.36;color:#cdb9ea;margin-top:10px}}</style>{body}'''
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d)/'p.html'; f.write_text(page); subprocess.run(['google-chrome', '--headless=new', '--no-sandbox', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1', '--default-background-color=00000000', f'--window-size={W},{H}', '--virtual-time-budget=2000', '--allow-file-access-from-files', f'--screenshot={d}/p.png', f'file://{f}'], check=True, capture_output=True); return Image.open(f'{d}/p.png').convert('RGBA').crop((0, 0, W, H))
icon = lambda n: (art/f'icons/{n}.svg').read_text()
def one(colour, n, title, text): return f'<article style="--c:{colour}"><i>{icon(n)}</i><div><h2>{title}</h2><p>{text}</p></div></article>'
first = '<main><h1>Everything you play<br>and watch. <b>In one place.</b></h1><p class="l">Smoother with frame generation made by VeyAmux.</p><section>' + one('#ff3d8e', 'gamepad', 'Games', 'Your library, with more frames<br>where the game allows it') + one('#36e2d6', 'tv', 'Streaming', 'Jellyfin, Plex, and YouTube<br>without ads') + one('#ff9d3d', 'joystick', 'Retro', 'The classics, with achievements<br>and online play') + one('#b48cff', 'display', 'Remote Play', 'Your PC and the cloud<br>on the big screen') + '</section></main>'
start = f'<div style="position:absolute;inset:0;display:grid;place-content:center;justify-items:center;gap:56px"><div style="width:440px;height:440px;filter:drop-shadow(0 0 90px #ff3d8e88)">{icon("logo-vice").replace("<svg ", "<svg style=width:440px;height:440px ", 1)}</div><h1 style="font-size:150px">VeyAmux</h1></div>'
back = Image.fromarray(light()).convert('RGBA'); out.mkdir(parents=True, exist_ok=True)
for name, body in (('pic0', first), ('pic1', start)): Image.alpha_composite(back, words(name, body)).convert('RGB').save(out/f'{name}.png')
