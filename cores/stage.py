#!/usr/bin/env python3
"""Puts the built cores into the title's folder, each with its licence, its authors and exactly where its source is.
    cores/stage.py dist/PPSA99271 [core sources, default ../cores]
"""
import re, shutil, sys
from pathlib import Path
root = Path(__file__).resolve().parent.parent; app = Path(sys.argv[1]); src = Path(sys.argv[2]) if len(sys.argv) > 2 else root.parent/'cores'
# (none of these may be given on with VeyAmux: their licences forbid commercial use or are not free)
never = {'snes9x', 'snes9x2005', 'snes9x2010', 'genesis_plus_gx', 'picodrive', 'fbneo', 'fbalpha2012', 'mame2003', 'mame2003_plus', 'opera', 'quasi88', 'dinothawr', 'cannonball'}
shutil.rmtree(app/'cores', ignore_errors=True); (app/'cores/licenses').mkdir(parents=True)
rows = [l.split('|') for l in (root/'cores/list.txt').read_text().splitlines() if l and not l.startswith('#')]
text = ['The libretro cores that come with VeyAmux for PS5', '',
        'Every core is its authors\' own program under its own licence (licenses/NAME.txt). They were built, unchanged unless a patch is',
        'named, with cores/build.sh of https://github.com/8BiTw0LF/VeyAmux-PS5; "source" is the exact revision. You may replace any of',
        'them: put your own NAME_libretro.so in the folder veyamux/cores.', '']
# (built and tested, but not given on: they hold the maker's own system files, which only the maker may give away)
firmware = {'vice_x64': 'Commodore', 'virtualjaguar': 'Atari'}
n = 0
for name, repo, rev, *_ in rows:
    if name in firmware: print('left out, holds system files from', firmware[name]+':', name); continue
    so = root/f'cores/out/{name}_libretro.so'
    if not so.exists(): print('not built:', name); continue
    assert name not in never, name
    info = (src/'info'/f'{name}_libretro.info').read_text() if (src/'info'/f'{name}_libretro.info').exists() else ''
    get = lambda k: (re.search(rf'^{k} = "(.*)"', info, re.M) or ['', ''])[1]
    files = [p for p in sorted((src/name).rglob('*')) if p.is_file() and len(p.relative_to(src/name).parts) <= 3 and re.match(r'(copying|licen[sc]e|copyright|authors|unlicense)', p.name, re.I) and p.suffix.lower() in ('', '.txt', '.md', '.lib', '.gpl', '.gplv2', '.gplv3', '.lgpl', '.mit')]
    assert files, f'{name}: no licence file found'
    seen = set(); out = [f'{get("corename") or name}: {get("license")}', f'Authors: {get("authors").replace("|", ", ")}', f'Source: https://github.com/{repo} at {rev}', '']
    for p in files:
        t = p.read_text(errors='replace')
        if t in seen: continue
        seen.add(t); out += ['='*100, str(p.relative_to(src/name)), '='*100, t]
    (app/f'cores/licenses/{name}.txt').write_text('\n'.join(out)); shutil.copy(so, app/'cores'/so.name); n += 1
    patch = root/f'cores/patches/{name}.patch'
    text += [f'{name}_libretro.so', f'    {get("corename") or name}, {get("license") or "see licenses/"+name+".txt"}', f'    by {get("authors").replace("|", ", ")}', f'    source https://github.com/{repo}/tree/{rev}' + (f', with cores/patches/{name}.patch' if patch.exists() else ''), '']
(app/'cores/SOURCES.txt').write_text('\n'.join(text))
shutil.copytree(root/'cores/system', app/'system', dirs_exist_ok=True)
if (root/'cores/out/system').exists(): shutil.copytree(root/'cores/out/system', app/'system', dirs_exist_ok=True)
print(n, 'cores,', sum(p.stat().st_size for p in (app/'cores').glob('*.so'))//1000000, 'MB')
