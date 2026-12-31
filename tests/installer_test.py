"""The installer against a folder made like the console's: new, over an older one, from a drive and from a release, and what it must refuse."""
import hashlib, http.server, json, os, shutil, subprocess, sys, threading, zipfile
work = sys.argv[1]; exe = work+'/installer'; root = work+'/ps5'; bad = 0
T = 'PPSA99271/'; home = root+'/data/homebrew/'+T; usb = root+'/mnt/usb1/'
def check(ok, what):
    global bad; print('ok  ' if ok else 'FAIL', what); bad += not ok
def fresh():
    shutil.rmtree(root, ignore_errors=True); os.makedirs(usb); os.makedirs(root+'/data')
def package(path, version, build, files=None, stamp=True):
    f = {T+'eboot.bin': b'EB'+version.encode()*50000, T+'sce_sys/param.json': b'{}', T+'assets/a.png': os.urandom(300000), 'FOERSTE-TEST.md': b'guide'}
    if stamp: f[T+'version.txt'] = f'{version} {build}\n'.encode()
    f.update(files or {})
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr(T, b'')
        for n, d in f.items():
            if d is not None: z.writestr(n, d)
    return f
def run(api='http://127.0.0.1:9/none', **env):
    p = subprocess.run([exe, root, api], capture_output=True, text=True, env={**{k: v for k, v in os.environ.items() if 'proxy' not in k.lower()}, **env}); return p.returncode, p.stdout+p.stderr
def same(f): return all(open(home+n[len(T):], 'rb').read() == d for n, d in f.items() if n.startswith(T) and d is not None)
def read(p): return open(home+p).read()
def clean(): return os.listdir(root+'/data/veyamux/temp/installer') == ['lock']

import re; t = open(os.path.dirname(os.path.abspath(__file__))+'/../installer/texts.h').read(); rows = re.findall(r'^    \[(Text_\w+)\] = \{(.*)\},$', t, re.M)
check(len(rows) == t.split('Text_Count')[0].count('Text_') and all(len(re.findall(r'"[^"]*"', b)) == 8 for _, b in rows), 'every text in 8 languages')
fresh(); r, o = run(); check(r == 1 and 'GitHub could not be reached' in o and not os.path.exists(home), 'no drive and no network: says so, writes nothing')
f = package(usb+'VeyAmux-PS5-0.3.zip', '0.3', 100, {T+'old.dat': b'x', T+'cores/a_libretro.so': b'core'}); r, o = run()
check(r == 0 and same(f) and 'Version 0.3 is installed.' in o and clean(), 'a new console, from a drive')
check(not os.path.exists(root+'/data/homebrew/FOERSTE-TEST.md') and os.access(home+'eboot.bin', os.X_OK) and 'GitHub' not in o, 'only the folder, runnable, and no network')
r, o = run(); check(r == 0 and 'No newer version could be found' in o, 'the same package again: nothing to do')
open(home+'settings.txt', 'w').write('mine'); os.makedirs(home+'veyamux/saves'); open(home+'veyamux/saves/s', 'w').write('save'); inode = os.stat(home).st_ino
f = package(usb+'VeyAmux-PS5-0.3 (1).zip', '0.3', 200); r, o = run()
check(r == 0 and same(f) and not os.path.exists(home+'old.dat'), 'a newer build of the same version; what it no longer has is gone')
check(read('settings.txt') == 'mine' and read('veyamux/saves/s') == 'save' and os.stat(home).st_ino == inode, "people's own files and the folder itself stay")
package(usb+'VeyAmux-PS5-0.10.zip', '0.10', 1); package(usb+'VeyAmux-PS5-0.9.zip', '0.9', 999); r, o = run(); check(r == 0 and read('installed.txt').startswith('0.10 '), '0.10 is newer than 0.9')
r, o = run(VEYI_LANG='1'); check('Der blev ikke fundet en nyere' in o, 'in Danish')
# VeyAmux is open: people sent the installer themselves
import socket, time
lamp = work+'/open'
def start(api='http://127.0.0.1:9/none'): open(lamp, 'w').close(); return subprocess.Popen([exe, root, api], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env={**{k: v for k, v in os.environ.items() if 'proxy' not in k.lower()}, 'VEYI_RUNNING': lamp})
def follow(tests=0):
    try:
        c = socket.create_connection(('127.0.0.1', 9272), 2); c.sendall(b'FOLLOW %d\n' % tests); b = b''
        while d := c.recv(200): b += d
        return b.decode().split()
    except OSError: return []
def until(stage, tests=0):
    for _ in range(200):
        if (a := follow(tests)) and int(a[0]) == stage: return a
        time.sleep(.1)
    return a
package(usb+'VeyAmux-PS5-0.11.zip', '0.11', 1); p = start(); time.sleep(6); check(p.poll() is None and read('installed.txt').startswith('0.10 '), 'while VeyAmux is open nothing is replaced')
os.remove(lamp); o = p.communicate(timeout=20)[0]; check(p.returncode == 0 and read('installed.txt').startswith('0.11 ') and 'Close VeyAmux, and it is installed' in o and 'opens again' in o, 'when it is closed the new version takes its place, and it opens again')
# VeyAmux asked for it
package(usb+'VeyAmux-PS5-0.12.zip', '0.12', 1); p = start(); a = until(3); check(a == ['3', '100', '0', '0.12'] and read('installed.txt').startswith('0.11 '), 'VeyAmux follows: ready, and nothing replaced yet')
os.remove(lamp); o = p.communicate(timeout=20)[0]; check(p.returncode == 0 and read('installed.txt').startswith('0.12 ') and 'opens again' in o and 'Close VeyAmux' not in o, 'VeyAmux closes, is updated and opens again')
p = start(); a = until(7); check(a[:1] + a[2:3] == ['7', '1'], 'no network: VeyAmux is told'); os.remove(lamp); p.communicate(timeout=20)

def refuse(what, files=None, cut=None, flip=False, **k):
    fresh(); f = package(usb+'VeyAmux-PS5-0.4.zip', '0.4', 5, files, **k); p = usb+'VeyAmux-PS5-0.4.zip'; d = bytearray(open(p, 'rb').read())
    if cut: d = d[:cut]
    if flip:
        i = zipfile.ZipFile(p).getinfo(T+'assets/a.png'); d[i.header_offset+5000] ^= 0xff
    open(p, 'wb').write(d); r, o = run(); left = [x for b, _, n in os.walk(root) for x in n if x not in ('lock', 'installer.log', 'VeyAmux-PS5-0.4.zip')]
    check(r == 1 and 'damaged' in o and not left, what)
refuse('a path out of the folder', {T+'../../evil': b'x'}); refuse('a backslash path', {T+'..\\evil': b'x'}); refuse('a double slash', {T+'a//b': b'x'})
refuse('half a file', cut=100000); refuse('a changed byte', flip=True); refuse('no program in it', {T+'eboot.bin': None}); refuse('no param.json', {T+'sce_sys/param.json': None}); refuse('a version that is not one', {T+'version.txt': b'new\n'})
fresh(); z = zipfile.ZipFile(usb+'VeyAmux-PS5-0.4.zip', 'w'); i = zipfile.ZipInfo(T+'link'); i.create_system = 3; i.external_attr = 0o120777 << 16; z.writestr(i, '/data'); z.writestr(T+'eboot.bin', 'x'); z.writestr(T+'sce_sys/param.json', '{}'); z.close()
r, o = run(); check(r == 1 and 'damaged' in o and not os.path.exists(home), 'a link')
no, yes = b'{"attribute": 0,\n"attribute2": 0}', b'{"attribute": 536870912,\n"attribute2": 0}'; P = T+'sce_sys/param.json'; param = lambda: open(home+'sce_sys/param.json', 'rb').read()
fresh(); package(usb+'VeyAmux-PS5-0.4.zip', '0.4', 5, {P: no}); run(); check(param() == yes, 'a title that is new here may show HDR'); package(usb+'VeyAmux-PS5-0.5.zip', '0.5', 6, {P: no}); run(); check(param() == yes and read('version.txt') == '0.5 6\n', '... and still after an update')
open(home+'sce_sys/param.json', 'wb').write(no); package(usb+'VeyAmux-PS5-0.6.zip', '0.6', 7, {P: no}); run(); check(param() == no and read('version.txt') == '0.6 7\n', 'one that was added without it is left as the console knows it')
fresh(); f = package(usb+'VeyAmux-PS5-0.3.zip', '0.3', 0, stamp=False); r, o = run(); check(r == 0 and same(f), 'an older package that only has its version in its name')

class Web(http.server.BaseHTTPRequestHandler):
    release = None; data = b''; got = []
    def do_GET(self):
        Web.got.append(self.path)
        if self.path == '/moved': self.send_response(302); self.send_header('Location', '/file'); self.end_headers(); return
        b = Web.data if self.path == '/file' else json.dumps(Web.release).encode() if Web.release else None
        self.send_response(200 if b is not None else 404); self.send_header('Content-Length', str(len(b or b'{}'))); self.end_headers(); self.wfile.write(b or b'{}')
    def log_message(self, *a): pass
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Web); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f'http://127.0.0.1:{s.server_port}'
def release(version, digest=None, build=9):
    p = work+'/rel.zip'; f = package(p, version, build); Web.data = open(p, 'rb').read(); Web.got = []
    a = [{'name': 'VeyAmux-Installer.elf', 'digest': 'sha256:'+'0'*64, 'browser_download_url': base+'/wrong'},
         {'url': base, 'name': f'VeyAmux-PS5-{version}.zip', 'label': None, 'uploader': {'login': 'x'}, 'digest': digest or 'sha256:'+hashlib.sha256(Web.data).hexdigest(), 'browser_download_url': base+'/moved'}]
    Web.release = {'tag_name': 'v'+version, 'name': 'VeyAmux '+version, 'assets': a, 'body': 'the "name" of'}; return f
fresh(); r, o = run(base); check(r == 1 and 'No package found' in o, 'GitHub shows no release: says what to do')
f = release('0.5'); r, o = run(base); check(r == 0 and same(f) and 'Downloading version 0.5' in o and clean(), 'the newest release, downloaded, checked and installed')
r, o = run(base); check(r == 0 and 'already have the newest' in o and Web.got.count('/file') == 1, 'and not downloaded twice')
release('0.4'); r, o = run(base); check(r == 0 and '/file' not in Web.got, 'an older release is left alone')
release('0.6', 'sha256:'+'1'*64); r, o = run(base); check(r == 1 and 'damaged' in o and read('installed.txt').startswith('0.5 ') and clean(), 'a wrong checksum is refused, and the old version stays')
f = package(usb+'VeyAmux-PS5-0.7.zip', '0.7', 1); release('0.8'); r, o = run(base); check(r == 0 and same(f) and not Web.got, 'a newer package on a drive: the network is not touched')
# test versions: the rolling pre-release, only for those who want them
class Two(Web):
    def do_GET(self):
        if self.path.startswith('/tags/'): Web.got.append(self.path); b = json.dumps(Two.test).encode(); self.send_response(200); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b); return
        if self.path == '/latest': self.path = '/x'
        Web.do_GET(self)
two = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Two); threading.Thread(target=two.serve_forever, daemon=True).start(); newest = f'http://127.0.0.1:{two.server_port}/latest'
fresh(); f = release('0.9'); Two.test = json.loads(json.dumps(Web.release).replace('VeyAmux-PS5-0.9.zip', 'VeyAmux-PS5-0.9-50.zip')); r, o = run(newest); check(r == 0 and not any('tags' in g for g in Web.got), 'test versions are not looked for unasked')
f = package(work+'/rel.zip', '0.9', 50); Web.data = open(work+'/rel.zip', 'rb').read(); Two.test['assets'][1]['digest'] = 'sha256:'+hashlib.sha256(Web.data).hexdigest()
open(home+'settings.txt', 'w').write('theme 1\ntests 1\n'); r, o = run(newest); check(r == 0 and same(f) and read('installed.txt').startswith('0.9 50'), 'with the setting on, a newer test version is installed')
r, o = run(newest); check(r == 0 and 'already have the newest' in o, 'and only once')
# stopped halfway: the list is gone, so the next run puts it all in place again
fresh(); f = package(usb+'VeyAmux-PS5-0.7.zip', '0.7', 1); run(); os.remove(home+'installed.txt'); os.remove(home+'assets/a.png'); os.makedirs(root+'/data/veyamux/temp/installer/new/x'); r, o = run(); check(r == 0 and same(f) and clean(), 'goes on after a stop halfway')
# HTTPS: a server whose certificate no one vouches for is refused, one that is vouched for is not
import ssl
def make(name, host): subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '2', '-subj', '/CN='+host, '-addext', 'subjectAltName=DNS:'+host, '-keyout', f'{work}/{name}.key', '-out', f'{work}/{name}.pem'], check=True, capture_output=True)
def https(name, host):
    make(name, host); t = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Web); c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(f'{work}/{name}.pem', f'{work}/{name}.key')
    t.socket = c.wrap_socket(t.socket, server_side=True); threading.Thread(target=t.serve_forever, daemon=True).start(); return f'https://localhost:{t.server_port}'
good, other = https('good', 'localhost'), https('other', 'example.org'); quiet = {'no_proxy': '*'}
fresh(); f = release('0.5'); r, o = run(good, **quiet); check(r == 1 and 'curl 60' in o and not Web.got and not os.path.exists(home), 'an unknown certificate is refused')
r, o = run(other, VEYI_CA=work+'/other.pem', **quiet); check(r == 1 and not Web.got, "another host's certificate is refused")
r, o = run(good, VEYI_CA=work+'/good.pem', **quiet); check(r == 0 and same(f), 'a right certificate is accepted') or r and print(o)
sys.exit(bad != 0)
