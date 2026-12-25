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
game('PPSA99271', {}); game('NPXS00007', {}); game('not-a-game', {})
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
rows = [r.split('\t') for r in ask(b'LIST\n').decode().split('\n')[1:-1]]; names = {r[0]: r[1] for r in rows}
check(all(len(r) == 3 for r in rows) and sorted(names) == ['CUSA00002', 'CUSA00005', 'PPSA00001', 'PPSA00003', 'PPSA00004', 'PPSA00006'], 'games are listed once, without VeyAmux and system parts')
check(names['PPSA00001'] == 'Zeta "quoted" \u00e6\u0416\u4e2d', "the default language's name, with every kind of character")
check(names['CUSA00002'] == 'Älpha', "a PS4 game's name")
check(names['CUSA00005'] == 'CUSA00005' and names['PPSA00004'] == 'PPSA00004', 'broken files give the title id')
check('\t' not in names['PPSA00006'], 'a name cannot break the list')
check(ask(b'ICON PPSA00001\n') == b'OK 300\n'+b'PNG'*100, 'a picture')
for r in (b'ICON PPSA00002\n', b'ICON ../../../\n', b'ICON\n', b'LAUNCH ../secret\n', b'LAUNCH ppsa00001\n', b'\n', b'X'*300+b'\n', b'ICON PPSA0000\0\n'): check(ask(r)[:3] in (b'ERR', b''), f'refused: {r[:24]!r}')
s = socket.create_connection(('127.0.0.1', 9271)); s.sendall(b'LI'); s.close(); check(ask(b'HELLO\n').startswith(b'OK 0 veyamuxd'), 'a caller that hangs up does no harm')
ask(b'LAUNCH PPSA00001\n'); time.sleep(1.2); log = open(work+'/log').read()
check('would start PPSA00001' in log and log.count('would start') == 1 and 'runtime error' not in log and 'ERROR' not in log, 'the picked game starts, once'); check(p.poll() is None, 'it still runs')
check(all(ask(b'WATCH '+w+b'\n') == b'OK 0\n' for w in (b'0', b'7', b'OFF')) and all(ask(b'WATCH'+w+b'\n')[:3] == b'ERR' for w in (b' 8', b' 12', b' -1', b'')), 'the touch pad test: on, off and nothing else')
ask(b'WATCH 1\n'); ask(b'LAUNCH PPSA00001\n'); time.sleep(1.5); finger = root+'/touch'
def hold(seconds): open(finger, 'w').close(); time.sleep(seconds); os.remove(finger); time.sleep(.3); return open(work+'/log').read().count('held: VeyAmux s\u00e5')
check([hold(1.5), hold(1.8), hold(4.5), hold(3.4)] == [0, 0, 1, 2], 'the touch pad: 3 seconds without a break, and once a hold')
ask(b'WATCH OFF\n'); check(hold(3.6) == 2, 'nothing when the test is off')
check(ask(b'STOP\n') == b'OK 0\n' and p.wait(3) == 0, 'it ends when a newer one is to take over')
p.kill(); sys.exit(bad != 0)
