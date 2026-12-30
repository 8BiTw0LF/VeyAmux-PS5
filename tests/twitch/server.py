#!/usr/bin/env python3
"""A made-up Twitch on this PC: its questions and answers, broadcasts with advertisements sewn into them, a past broadcast, a clip and the chat.
server.py FOLDER PORT LOG  (the chat is at PORT+1). Every part that is an advertisement is written to the log as AD when somebody fetches it."""
import http.server, json, pathlib, socketserver, subprocess, sys, threading, time
from datetime import datetime, timezone
from urllib.parse import parse_qs, urlparse
d = pathlib.Path(sys.argv[1]); port = int(sys.argv[2]); log = open(sys.argv[3], 'w', buffering=1); here = f'http://127.0.0.1:{port}'; d.mkdir(parents=True, exist_ok=True); LONG = 330
def ff(*a): subprocess.run(['ffmpeg', '-v', 'error', '-y', *a], check=True)
def parts(name, size, rate, seconds, offset, *more): ff('-f', 'lavfi', '-i', f'testsrc2=s={size}:r={rate}:d={seconds}', '-f', 'lavfi', '-i', f'sine=f=440:r=48000:d={seconds}', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-g', str(rate*2), '-sc_threshold', '0', '-c:a', 'aac', '-output_ts_offset', str(offset), *more, '-f', 'hls', '-hls_time', '2', '-hls_list_size', '0', '-hls_segment_filename', str(d/f'{name}%03d.ts'), str(d/f'{name}.m3u8'))
if not (d/'done').exists():
    parts('big', '640x360', 30, LONG, 5000); parts('small', '320x180', 30, LONG, 5000); parts('ad', '640x360', 30, 4, 0); ff('-i', str(d/'big.m3u8'), '-t', '6', '-c', 'copy', '-movflags', '+faststart', str(d/'clip.mp4'))
    for name, size in (('wide', '440x248'), ('box', '285x380')): ff('-f', 'lavfi', '-i', f'testsrc2=s={size}', '-frames:v', '1', str(d/f'{name}.jpg'))
    (d/'done').touch()
begun = None; visits = []                                       # a visit: who, as what, since when
def iso(t): return datetime.fromtimestamp(t, timezone.utc).strftime('%Y-%m-%dT%H:%M:%S.')+f'{int(t*1000)%1000:03}Z'
def sold(visit, t):                                             # is what is sent at t an advertisement for this visit?
    who, player, since = visit; age = t-since; day = t-min(v[2] for v in visits if v[0] == who)
    if who == 'preroll': return player == 'embed' and age < 9
    if who in ('midroll', 'taped', 'dateless'): return player != 'popout' and 8 <= day < 30 if who == 'midroll' else 8 <= day < 38
    if who == 'everywhere': return age < 8 if player == 'embed' else True
    if who == 'smaller': return player != 'autoplay' and 5 < day < 24
    return False
def tape(who):                                                  # the recording: ten seconds in each part, some seconds behind
    n = int((time.time()-begun-3)/10); dates = who != 'dateless'
    return '#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:10\n#EXT-X-PLAYLIST-TYPE:EVENT\n#EXT-X-MEDIA-SEQUENCE:0\n#EXT-X-TWITCH-ELAPSED-SECS:0.000\n'+''.join((f'#EXT-X-PROGRAM-DATE-TIME:{iso(begun+10*k)}\n' if dates else '')+f'#EXTINF:10.000,\n{here}/tape/{k}.ts\n' for k in range(n))
def broadcast(n):
    visit = visits[n]; now = time.time(); last = int((now-begun)/2)-1; first = max(0, last-14); name = 'small' if visit[1] == 'autoplay' else 'big'; out = f'#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:6\n#EXT-X-MEDIA-SEQUENCE:{first}\n#EXT-X-TWITCH-ELAPSED-SECS:{2*first}.000\n#EXT-X-TWITCH-TOTAL-SECS:{2*last+2}.000\n'; before = False; ads = [k for k in range(first, last+1) if sold(visit, begun+2*k+1)]
    if ads: out += f'#EXT-X-DATERANGE:ID="stitched-ad-1",CLASS="twitch-stitched-ad",START-DATE="{iso(begun+2*ads[0])}",DURATION={2*len(ads)}.000,X-TV-TWITCH-AD-URL="https://buy.this",X-TV-TWITCH-AD-ROLL-TYPE="MIDROLL"\n#EXT-X-DATERANGE:ID="source-1",CLASS="twitch-stream-source",START-DATE="{iso(begun+2*ads[0])}",END-ON-NEXT=YES,X-TV-TWITCH-STREAM-SOURCE="Amazon|1234"\n'
    if ads and ads[-1] < last: out += f'#EXT-X-DATERANGE:ID="source-2",CLASS="twitch-stream-source",START-DATE="{iso(begun+2*ads[-1]+2)}",END-ON-NEXT=YES,X-TV-TWITCH-STREAM-SOURCE="live"\n'
    for k in range(first, last+1):
        ad = k in ads
        if ad != before: out += '#EXT-X-DISCONTINUITY\n'; before = ad
        out += f'#EXT-X-PROGRAM-DATE-TIME:{iso(begun+2*k)}\n#EXTINF:2.000,{"Amazon|1234" if ad else "live"}\n{here}/part/{"ad00"+str(k%2) if ad else f"{name}{k:03}"}.ts\n'
    return out+f'#EXT-X-TWITCH-PREFETCH:{here}/part/ad000.ts\n'
def stream(who, n=1234): return {'id': '1', 'title': f'{who} is playing', 'viewersCount': n, 'previewImageURL': f'{here}/picture/{who}.jpg', 'game': {'name': 'Chess', 'displayName': 'Chess'}}
def user(who, live=True): return {'login': who, 'displayName': who.title(), 'profileImageURL': f'{here}/picture/{who}.jpg', 'stream': stream(who) if live else None}
def edges(nodes, cursor=None): return {'edges': [{'cursor': f'c{i}' if cursor is None else cursor, 'node': n} for i, n in enumerate(nodes)]}
def answer(q, v):
    log.write('ASK '+q.split('(')[0].split('{')[0].strip()+' '+json.dumps(v)+'\n'); node = lambda w, n=1234: {**stream(w, n), 'broadcaster': {'login': w, 'displayName': w.title()}}
    if 'query TopStreams' in q: return {'streams': edges([node('second'), node('third')], '') if 'after: "more"' in q else edges([node('clean', 45678), node('second')] if 'broadcasterLanguages: [DA]' not in q else [node('dansk')], 'more')}
    if 'query TopCategories' in q: return {'games': edges([{'id': '1', 'name': 'Chess', 'displayName': 'Chess', 'viewersCount': 1500000, 'boxArtURL': f'{here}/picture/box.jpg'}])}
    if 'query CategoryStreams' in q: return {'game': {'streams': edges([node('clean')])}}
    if 'query Search' in q: return {'searchUsers': edges([user('clean'), user('quiet', False)]), 'searchCategories': edges([{'id': '1', 'name': 'Chess', 'displayName': 'Chess', 'viewersCount': 5, 'boxArtURL': ''}])}
    if 'query Followed' in q: return {'users': [user(w, w != 'quiet') for w in ('quiet', 'clean', 'other', 'more0', 'more119') if f'"{w}"' in q]+[None]}
    if 'query Channel' in q:
        video = {'id': '777', 'title': 'Yesterday', 'lengthSeconds': 12, 'viewCount': 5, 'previewThumbnailURL': 'https://x/_404/404_processing_440x248.png', 'publishedAt': '2026-12-28T10:00:00Z', 'game': None}
        return {'user': {**user('clean'), 'past': edges([video]), 'best': edges([]), 'clips': edges([{'slug': 'Funny', 'title': 'A clip', 'viewCount': 9, 'durationSeconds': 6, 'thumbnailURL': f'{here}/picture/c.jpg', 'game': None}])}} if v['login'] == 'clean' else {'user': None}
    if 'query PlaybackAccessToken' in q: assert v['platform'] == ('android' if v['playerType'] in ('autoplay', 'site') else 'web'); return {'streamPlaybackAccessToken': {'value': json.dumps({'who': v['login'], 'player': v['playerType']}), 'signature': 'abc'} if v['login'] != 'nobody' else None}
    if 'query Recording' in q: return {'user': {'stream': {'archiveVideo': {'id': {'taped': '9001', 'dateless': '9002'}[v['login']], 'status': 'RECORDING'} if v['login'] in ('taped', 'dateless') else None}}}
    if 'query Pictures' in q: return {'video': {'seekPreviewsURL': f'{here}/plain/storyboards/778-info.json'}}
    if 'query VodPlayback' in q: return {'video': {'lengthSeconds': 12}, 'videoPlaybackAccessToken': {'value': '{"v": 1}', 'signature': 'abc'}}
    if 'query Clip' in q: return {'clip': {'videoQualities': [{'quality': '360', 'frameRate': 30, 'sourceURL': f'{here}/clip'}], 'playbackAccessToken': {'value': '{}', 'signature': 'abc'}}}
asked = {'pending': 0, 'keys': 0, 'refresh': None, 'access': None}
FOLLOWS = ['clean', 'quiet', 'other'] + [f'more{i}' for i in range(120)]
def account(path, form):                                        # Twitch's own page for keys: a refresh key works once
    f = {k: v[0] for k, v in parse_qs(form).items()}; log.write('KEY '+path+' '+f.get('grant_type', '')+'\n'); assert f['client_id'] == 'testclient0123'
    def keys(): asked['keys'] += 1; asked['access'] = f"access{asked['keys']}"; asked['refresh'] = f"refresh{asked['keys']}"; return 200, {'access_token': asked['access'], 'refresh_token': asked['refresh'], 'expires_in': 14000, 'scope': ['user:read:follows'], 'token_type': 'bearer'}
    if path == '/oauth2/device': assert f['scopes'] == 'user:read:follows'; asked['pending'] = 2; return 200, {'device_code': 'secretdevice', 'expires_in': 1800, 'interval': 1, 'user_code': 'ABCDEFGH', 'verification_uri': 'https://www.twitch.tv/activate?device-code=ABCDEFGH'}
    if path == '/oauth2/revoke': asked['access'] = asked['refresh'] = None; return 200, {}
    if f['grant_type'] == 'refresh_token': return keys() if f['refresh_token'] == asked['refresh'] else (400, {'status': 400, 'message': 'Invalid refresh token'})
    assert f['device_code'] == 'secretdevice'; asked['pending'] -= 1; return keys() if asked['pending'] < 0 else (400, {'status': 400, 'message': 'authorization_pending'})
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def give(self, body, status=200, kind='text/plain'):
        body = body.encode() if isinstance(body, str) else body; self.send_response(status); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_POST(self):
        raw = self.rfile.read(int(self.headers['Content-Length']))
        if self.path.startswith('/oauth2/'): status, a = account(self.path, raw.decode()); return self.give(json.dumps(a), status, 'application/json')
        q = json.loads(raw); ok = self.headers.get('Client-Id') and len(self.headers.get('X-Device-Id', '')) == (0 if q['variables'].get('playerType') == 'embed' or any(w in q['query'] for w in ('query Recording', 'query VodPlayback', 'query Pictures')) else 32); a = answer(q['query'], q['variables']) if ok else None
        self.give(json.dumps({'data': a} if a else {'errors': [{'message': 'service error'}]}))
    def do_GET(self):
        global begun
        u = urlparse(self.path); p = u.path; q = parse_qs(u.query)
        if p == '/expire': asked['access'] = 'gone'; return self.give('ok')
        if p.startswith('/helix/'):
            assert self.headers.get('Client-Id') == 'testclient0123'
            if self.headers.get('Authorization') != f"Bearer {asked['access']}": return self.give('{"error":"Unauthorized","status":401,"message":"Invalid OAuth token"}', 401)
            if p == '/helix/users': return self.give(json.dumps({'data': [{'id': '42', 'login': 'me', 'display_name': 'Me'}]}))
            assert q['user_id'] == ['42'] and q['first'] == ['100']; at = int(q.get('after', ['0'])[0]); return self.give(json.dumps({'total': len(FOLLOWS), 'data': [{'broadcaster_id': str(i), 'broadcaster_login': w, 'broadcaster_name': w.title()} for i, w in enumerate(FOLLOWS[at:at+100])], 'pagination': {'cursor': str(at+100)} if at+100 < len(FOLLOWS) else {}}))
        if p.startswith('/api/channel/hls/'):
            t = json.loads(q['token'][0]); assert q['sig'] == ['abc'] and q['supported_codecs'] == ['avc1']; who, player = t['who'], t['player']; log.write(f'VISIT {who} {player}\n')
            if who == 'off': return self.give('[]', 404)
            if who == 'far': return self.give('[{"error":"x","error_code":"content_geoblocked"}]', 403)
            if who == 'paid': return self.give('[{"error":"x","error_code":"unauthorized_entitlements"}]', 403)
            if begun is None: begun = time.time()-40
            n = len(visits); visits.append((who, player, time.time())); size = '320x180' if player == 'autoplay' else '640x360'
            return self.give(f'#EXTM3U\n#EXT-X-MEDIA:TYPE=VIDEO,GROUP-ID="chunked",NAME="360p (source)"\n#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION={size},CODECS="avc1.64002A,mp4a.40.2",VIDEO="chunked",FRAME-RATE=30.000\n{here}/list/{n}.m3u8\n#EXT-X-STREAM-INF:BANDWIDTH=160000,CODECS="mp4a.40.2",VIDEO="audio_only"\n{here}/sound.m3u8\n')
        if p.startswith('/list/'): return self.give(broadcast(int(p[6:-5])))
        if p == '/vod/778.m3u8': return self.give(f'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=640x360,CODECS="avc1.64002A",STABLE-VARIANT-ID="360p30",IVS-VARIANT-SOURCE="source",FRAME-RATE=30\n{here}/v1/vod/sewn.m3u8\n')
        if p == '/v1/vod/sewn.m3u8': log.write('AD\n')
        if p.startswith('/vod/900'): return self.give(f'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=640x360,CODECS="avc1.64002A,mp4a.40.2",FRAME-RATE=30\n{here}/tape/{"taped" if p[8] == "1" else "dateless"}.m3u8\n')
        if p.startswith('/tape/'): return self.give(tape(p[6:-5])) if p.endswith('.m3u8') else self.give(b''.join((d/f'big{int(p[6:-3])*5+k:03}.ts').read_bytes() for k in range(5)))
        if p.startswith('/vod/'): return self.give(f'#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=640x360,CODECS="avc1.64002A,mp4a.40.2",FRAME-RATE=30\n{here}/past/index.m3u8\n')
        if p in ('/past/index.m3u8', '/plain/chunked/index-dvr.m3u8'): return self.give('#EXTM3U\n#EXT-X-TARGETDURATION:3\n#EXT-X-PLAYLIST-TYPE:EVENT\n'+''.join(f'#EXTINF:2.000,\n{k}{"-unmuted" if k == 2 else ""}.ts\n'+('#EXTINF:2.000,Amazon|1\nad.ts\n' if k == 1 else '') for k in range(6)))
        if p.startswith('/plain/chunked/'): p = p.replace('/plain/chunked/', '/past/')
        if p.startswith('/past/'): log.write(f'PAST {p[6:]}\n'); return self.give((d/f'big{int(p[6])+10:03}.ts').read_bytes()) if 'unmuted' not in p and p != '/past/ad.ts' else self.give('', 403)
        if p.startswith('/part/'):
            if p[6:].startswith('ad'): log.write('AD\n')
            return self.give((d/p[6:]).read_bytes(), 200, 'video/mp2t')
        if p == '/clip': assert q['sig'] == ['abc']; return self.give((d/'clip.mp4').read_bytes())
        if p.startswith('/picture/'): return self.give((d/('box.jpg' if 'box' in p else 'wide.jpg')).read_bytes())
        self.give('', 404)
class Chat(socketserver.StreamRequestHandler):
    def handle(self):
        def hear(): return self.rfile.readline().decode().strip()
        assert hear().startswith('CAP REQ'); assert hear().startswith('NICK justinfan'); room = hear().split()[-1]; w = lambda s: (self.wfile.write((s+'\r\n').encode()), self.wfile.flush())
        w(':tmi.twitch.tv 001 justinfan :Welcome'); w('PING :tmi.twitch.tv'); log.write(hear()+'\n'); say = lambda i, who, text, more='': w(f'@badge-info=;color=#0000FF;display-name={who.title()};id=m{i}{more} :{who}!{who}@{who}.tmi.twitch.tv PRIVMSG {room} :{text}')
        say(1, 'anna', 'hej, søde 😀 venner'); say(2, 'spammer', 'buy this'); say(3, 'bo', '\x01ACTION vinker\x01'); say(4, 'bo', 'sorry'); w(f'@target-msg-id=m4 :tmi.twitch.tv CLEARMSG {room} :sorry'); w(f'@ban-duration=1 :tmi.twitch.tv CLEARCHAT {room} :spammer')
        while hear(): pass
class Server(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True; request_queue_size = 64
class Talk(socketserver.ThreadingTCPServer): daemon_threads = True; allow_reuse_address = True
threading.Thread(target=Talk(('127.0.0.1', port+1), Chat).serve_forever, daemon=True).start(); server = Server(('127.0.0.1', port), H); (d/'on').touch(); server.serve_forever()
