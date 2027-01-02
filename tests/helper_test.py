"""The helper against a folder made like the console's: names in JSON and SFO, odd and broken files, and requests it must refuse."""
import atexit, json, os, socket, struct, subprocess, sys, time
work = sys.argv[1]; root = work+'/root'; bad = 0
def game(i, files):
    os.makedirs(f'{root}/user/app/{i}'); os.makedirs(f'{root}/user/appmeta/{i}', exist_ok=True)
    for n, d in files.items(): open(f'{root}/user/appmeta/{i}/{n}', 'wb').write(d)
def param(**k): return json.dumps(k).encode()
def sfo(pairs):
    keys = b''; vals = b''; ent = b''
    for k, v in pairs: ent += struct.pack('<HHIII', len(keys), 0x204, len(v)+1, len(v)+1, len(vals)); keys += k+b'\0'; vals += v+b'\0'
    o = 20+len(ent); return b'\0PSF'+struct.pack('<IIII', 0x101, o, o+len(keys), len(pairs))+ent+keys+vals
game('PPSA00001', {'param.json': param(localizedParameters={'fr-FR': {'titleName': 'Non'}, 'defaultLanguage': 'en-US', 'en-US': {'titleName': 'Zeta "quoted" \u00e6\u0416\u4e2d'}}), 'icon0.png': b'PNG'*100})
game('CUSA00002', {'param.sfo': sfo([(b'APP_VER', b'01.00'), (b'TITLE', 'Älpha'.encode()), (b'TITLE_ID', b'CUSA00002')])})
game('PPSA00003', {'param.json': b'{"localizedParameters": {"defaultLanguage": "en-US", "en-US": {"titleName": "cut'})
game('PPSA00004', {'param.json': b'{"titleName": 5, "titleName'})
game('CUSA00005', {'param.sfo': b'\0PSF'+struct.pack('<IIII', 0x101, 0xfffffff0, 0xffffffff, 0xffffffff)+b'\xff'*64})
game('PPSA00006', {'param.json': param(localizedParameters={'defaultLanguage': 'en-US', 'en-US': {'titleName': 'tab\tline\nend'}})})
game('PPSA00008', {'param.json': param(applicationCategoryType=65536, titleName='Films', attribute3=524352)}); game('CUSA00009', {'param.sfo': sfo([(b'CATEGORY', b'gde'), (b'TITLE', b'Old films')])}); game('CUSA00010', {'param.sfo': sfo([(b'CATEGORY', b'gd'), (b'TITLE', b'Old game')])})
os.makedirs(f'{root}/user/home/1a2b3c4d/savedata_prospero/PPSA00001'); open(f'{root}/user/home/1a2b3c4d/savedata_prospero/PPSA00001/sdimg', 'w').close(); os.utime(f'{root}/user/home/1a2b3c4d/savedata_prospero/PPSA00001/sdimg', (5000, 5000)); os.makedirs(f'{root}/user/home/1a2b3c4d/savedata/CUSA00002'); open(f'{root}/user/home/1a2b3c4d/savedata/CUSA00002/a', 'w').close(); os.utime(f'{root}/user/home/1a2b3c4d/savedata/CUSA00002/a', (7000, 7000))
game('PPSA99271', {}); game('NPXS00007', {}); game('not-a-game', {})
os.makedirs(f'{root}/data/homebrew/PPSA99271/sce_sys'); [open(f'{root}/data/homebrew/PPSA99271/sce_sys/{n}', 'wb').write(d) for n, d in (('icon0.png', b'same'), ('pic0.dds', b'new'), ('pic1.dds', b'newer'))]; [open(f'{root}/user/appmeta/PPSA99271/{n}', 'wb').write(d) for n, d in (('icon0.png', b'same'), ('pic0.dds', b'old'))]; os.utime(f'{root}/user/appmeta/PPSA99271/icon0.png', (9, 9))
open(work+'/secret', 'w').write('secret')
p = subprocess.Popen([work+'/veyamuxd', root], stdout=open(work+'/log', 'w'), stderr=subprocess.STDOUT); atexit.register(p.kill); time.sleep(.6)
if p.poll() is not None: sys.exit("port 9271 is in use: another helper runs")
def ask(line):
    s = socket.create_connection(('127.0.0.1', 9271), 6); s.sendall(line); b = b''
    try:
        while c := s.recv(65536): b += c
    except ConnectionResetError: pass                    # (hung up on: refused)
    return b
def check(ok, what):
    global bad; print('ok  ' if ok else 'FAIL', what); bad += not ok
own = f'{root}/user/appmeta/PPSA99271'; check(open(own+'/pic0.dds').read() == 'new' and open(own+'/pic1.dds').read() == 'newer' and os.stat(own+'/icon0.png').st_mtime == 9 and sorted(os.listdir(own)) == ['icon0.png', 'pic0.dds', 'pic1.dds'], "VeyAmux's own new pictures reach the home screen, and only what is new is written")
rows = [r.split('\t') for r in ask(b'LIST\n').decode().split('\n')[1:-1]]; names = {r[0]: r[1] for r in rows}
check({r[0]: r[4] for r in rows if r[4] != '0'} == {'PPSA00001': '5000', 'CUSA00002': '7000'}, 'when a game was played last, from its saves')
check({r[0]: r[5] for r in rows if r[5] != '-1'} == {'PPSA00008': '524352'}, 'what a game says about 120 Hz')
check(all(len(r) == 6 for r in rows) and sorted(names) == ['CUSA00002', 'CUSA00005', 'CUSA00009', 'CUSA00010', 'PPSA00001', 'PPSA00003', 'PPSA00004', 'PPSA00006', 'PPSA00008'], 'games are listed once, without VeyAmux and system parts')
check(sorted(r[0] for r in rows if r[3] == 'app') == ['CUSA00009', 'PPSA00008'] and all(r[3] in ('app', 'game') for r in rows), 'media apps are told from games')
check(names['PPSA00001'] == 'Zeta "quoted" \u00e6\u0416\u4e2d', "the default language's name, with every kind of character")
check(names['CUSA00002'] == 'Älpha', "a PS4 game's name")
check(names['CUSA00005'] == 'CUSA00005' and names['PPSA00004'] == 'PPSA00004', 'broken files give the title id')
check('\t' not in names['PPSA00006'], 'a name cannot break the list')
check(ask(b'ICON PPSA00001\n') == b'OK 300\n'+b'PNG'*100, 'a picture')
for r in (b'ICON PPSA00002\n', b'ICON ../../../\n', b'ICON\n', b'LAUNCH ../secret\n', b'LAUNCH ppsa00001\n', b'\n', b'X'*300+b'\n', b'ICON PPSA0000\0\n'): check(ask(r)[:3] in (b'ERR', b''), f'refused: {r[:24]!r}')
s = socket.create_connection(('127.0.0.1', 9271)); s.sendall(b'LI'); s.close(); check(ask(b'HELLO\n').startswith(b'OK 0 veyamuxd'), 'a caller that hangs up does no harm')
ask(b'LAUNCH PPSA00001\n'); time.sleep(1.2); log = open(work+'/log').read()
check('would start PPSA00001' in log and log.count('would start') == 1 and 'runtime error' not in log and 'ERROR' not in log, 'the picked game starts, once'); check(p.poll() is None, 'it still runs')
check(all(ask(b'LAUNCH '+w+b'\n')[:3] in (b'ERR', b'') for w in (b'PPSA00001 ', b'PPSA00001 fg', b'PPSA00001 FGX', b'PPSA00001  FG', b'ppsa00001 FG', b'../../../ FG', b'PPSA00001\0FG', b' FG', b'WATCH 1', b'PPSA00001 CRT', b'PPSA00001 LSX', b'PPSA00001 ls', b'PPSA00001 CRT0', b'PPSA00001 CRT6', b'PPSA00001 CRT11', b'../../../ CRT1', b'PPSA00001 FG CRT1')) and ask(b'WATCH 1\n')[:3] == b'ERR', 'starting with frame generation: exactly as agreed, or not at all')
time.sleep(1); check(open(work+'/log').read().count('would start') == 1, 'and nothing was started by those')
check(ask(b'LAUNCH PPSA00001 FG\n') == b'OK 0\n', 'with frame generation'); time.sleep(1.2); check(ask(b'LAUNCH PPSA00003\n') == b'OK 0\n', 'and one without after it'); time.sleep(1.2); log = open(work+'/log').read()
check(log.count('would start') == 3 and log.count('frame generation in') == 1 and 'frame generation in PPSA00001' in log, 'only the one that was started with it gets it')
check(log.count('a screen of 120 Hz in PPSA00003') == 1 and '120 Hz for PPSA00001' in log, 'every PS5 game gets a screen of 120 Hz')
check(ask(b'LAUNCH PPSA00001 CRT4\n') == b'OK 0\n', 'with an old screen'); time.sleep(1.2); log = open(work+'/log').read(); check(log.count('an old screen in PPSA00001') == 1 and log.count('frame generation in') == 1, 'an old screen, and then no frame generation')
check(ask(b'LAUNCH PPSA00001 FG+\n') == b'OK 0\n' and ask(b'LAUNCH PPSA00001 FGX+\n')[:3] == b'ERR' and ask(b'LAUNCH +\n')[:3] == b'ERR', 'with the small panel'); time.sleep(1.2)
check(ask(b'LAUNCH CUSA00002 FGS\n') == b'OK 0\n' and ask(b'LAUNCH CUSA00002 SGS+\n') == b'OK 0\n' and all(ask(b'LAUNCH '+w+b'\n')[:3] == b'ERR' for w in (b'PPSA00001 FGS', b'PPSA00001 SGS', b'CUSA00002 FGX', b'CUSA00002 SG')), 'larger pictures in a PS4 game, and only there'); time.sleep(1.2)
check(ask(b'LAUNCH PPSA00001 LS\n')[:3] == b'ERR', 'a way that is gone is not taken')
# nexHEN beside us, as its docs/ipc.md says: one command a connection, big-endian
import threading
check(ask(b'NEXHEN AUTO\n') == b'OK 0 gone\n', 'no nexHEN here')
nex = f'{root}/data/nexHEN'; os.makedirs(nex); os.makedirs(f'{root}/system_tmp/nexHEN'); os.makedirs(f'{root}/data/veyamux', exist_ok=True); told = []; mark = f'{root}/data/veyamux/nexhen_120hz'
def ini(on): open(nex+'/config.ini', 'w').write(f'; a note\n[general]\nmounts.external = false\nvideo.120hz       = {"true" if on else "false"}\npower.skip_rest = false\n')
ini(True); check(ask(b'NEXHEN AUTO\n') == b'OK 0 gone\n', 'its files are there, but it does not run')
door = socket.socket(); door.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); door.bind(('127.0.0.1', 9030)); door.listen(4); answer = [0]
def nexhen():
    while True:
        try: s, _ = door.accept()
        except OSError: return
        b = b''
        while c := s.recv(4096): b += c
        if len(b) >= 4:
            n, = struct.unpack('>I', b[5:9]); key = b[9:9+n]; told.append((struct.unpack('>I', b[:4])[0], b[4], key, b[9+n], b[10+n], len(b) == 11+n))
            if not answer[0]: ini(b[10+n])
            s.sendall(struct.pack('>I', answer[0]))
        s.close()
threading.Thread(target=nexhen, daemon=True).start()
def wait(what, seconds=5):
    end = time.time()+seconds
    while time.time() < end and not what(): time.sleep(.05)
    return bool(what())
off, on = (3, 3, b'video.120hz', 2, 0, True), (3, 3, b'video.120hz', 2, 1, True)
check(ask(b'NEXHEN AUTO\n') == b'OK 0 there\n' and not told, 'nexHEN runs: nothing is asked of it yet')
open(nex+'/plugins.ini', 'w').write('; [PPSA00001]\n[PPSA00003]\n/data/a.prx\n\n[PPSA00003]\n[CUSA00002]\n/data/b.prx?autoload\n\n[PPSA00001]\n/data/c.prx\n')
open(f'{root}/system_tmp/nexHEN/patches.txt', 'w').write('0123456789abcdef CUSA00010 60 FPS\n')
began = time.time(); ask(b'LAUNCH PPSA00001 FG\n'); check(wait(lambda: told == [off]), 'its 120 Hz goes off before the game')
check(wait(lambda: open(work+'/log').read().count('frame generation in PPSA00001') >= 3) and time.time()-began > 1.4, 'and it gets the time for that'); check(wait(lambda: told == [off, on]) and wait(lambda: not os.path.exists(mark)), 'and is on again after it')
def itself(i, way=b''): ask(b'LAUNCH '+i+way+b'\n'); wait(lambda: open(work+'/log').read().rstrip().split('\n')[-1].find(f' in {i.decode()}') > 0, 4); time.sleep(.3); return f'starts something in {i.decode()} itself' in open(work+'/log').read()
ini(False); told.clear()
check([itself(b'PPSA00001', b' FG'), itself(b'PPSA00003', b' FG'), itself(b'CUSA00002', b' FGS'), itself(b'CUSA00010', b' FGS')] == [False, True, True, True] and not told, 'which games it starts something in: a plugin that loads by itself, or a patch')
open(nex+'/plugins.ini', 'w').write('[DEFAULT]\n/data/c.prx?autoload\n'); check(itself(b'PPSA00001', b' FG'), 'or a plugin for all of them')
ini(True); answer[0] = 1; told.clear(); ask(b'LAUNCH PPSA00003\n'); check(wait(lambda: told == [off]) and wait(lambda: not os.path.exists(mark)), 'it says no: then it stays as it is'); time.sleep(1.5); answer[0] = 0
ask(b'NEXHEN OFF\n'); told.clear(); ask(b'LAUNCH PPSA00003\n'); time.sleep(1.5); check(not told, 'not to be minded: it is left alone')
open(mark, 'w').close(); check(wait(lambda: told == [on] and not os.path.exists(mark), 4), 'what an earlier helper left off is put back'); door.close()
check(ask(b'STOP\n') == b'OK 0\n' and p.wait(3) == 0, 'it ends when a newer one is to take over')
p.kill(); sys.exit(bad != 0)
