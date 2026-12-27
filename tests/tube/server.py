#!/usr/bin/env python3
"""A made-up YouTube on this PC: the TV page and its player, the feeds, the sign-in, videos as whole files, in pieces (SABR) and as a broadcast, and
SponsorBlock and DeArrow beside it. server.py FOLDER PORT LOG  (FOLDER: made by it, once)"""
import base64, hashlib, http.server, json, os, pathlib, re, struct, subprocess, sys, threading, time
from urllib.parse import parse_qs, urlparse, unquote
d = pathlib.Path(sys.argv[1]); port = int(sys.argv[2]); log = open(sys.argv[3], 'w', buffering=1); here = f'http://127.0.0.1:{port}'; d.mkdir(parents=True, exist_ok=True)
def ff(*a): subprocess.run(['ffmpeg', '-v', 'error', '-y', *a], check=True)
SECONDS = 24; src = ['-f', 'lavfi', '-i', f'testsrc2=s=640x360:r=30:d={SECONDS}']; snd = ['-f', 'lavfi', '-i', f'sine=f=440:r=48000:d={SECONDS}']
if not (d/'done').exists():
    ff(*src, '-c:v', 'libvpx-vp9', '-deadline', 'realtime', '-cpu-used', '8', '-b:v', '600k', '-g', '60', '-force_key_frames', 'expr:gte(t,n_forced*2)', str(d/'v.webm')); ff(*src, '-vf', 'scale=320:180', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-g', '60', '-movflags', '+faststart', str(d/'small.mp4'))
    ff(*snd, '-c:a', 'libopus', '-b:a', '64k', str(d/'a.webm')); ff(*snd, '-c:a', 'aac', '-movflags', '+faststart', str(d/'a.m4a'))
    for k, i in (('v', 'v.webm'), ('a', 'a.webm')): ff('-i', str(d/i), '-c', 'copy', '-f', 'webm', '-cluster_time_limit', '2000', '-live', '1', str(d/f'{k}.live.webm'))
    ff(*src, *snd, '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-g', '60', '-c:a', 'aac', '-f', 'hls', '-hls_time', '2', '-hls_list_size', '0', '-hls_segment_filename', str(d/'s%03d.ts'), str(d/'all.m3u8')); ff('-f', 'lavfi', '-i', 'testsrc2=s=480x270', '-frames:v', '1', str(d/'p.jpg')); (d/'done').touch()
if not (d/'apart').exists():                           # a broadcast that has been on for hours, with its sound in a list of its own: bare AAC, and a tag that says when
    ff('-i', str(d/'all.m3u8'), '-map', '0:v', '-c', 'copy', '-output_ts_offset', '40000', '-f', 'hls', '-hls_time', '2', '-hls_list_size', '0', '-hls_segment_filename', str(d/'b%03d.ts'), str(d/'apart.m3u8')); ff(*snd, '-c:a', 'aac', '-f', 'adts', str(d/'a.aac'))
    begin = float(subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'format=start_time', '-of', 'csv=p=0', str(d/'b000.ts')], check=True, capture_output=True, text=True).stdout); b = (d/'a.aac').read_bytes(); frames = []
    while len(b) > 7: n = (b[3] & 3) << 11 | b[4] << 3 | b[5] >> 5; frames.append(b[:n]); b = b[n:]
    for i in range(12):
        first, last = round(i*93.75), round((i+1)*93.75); own = b'com.apple.streaming.transportStreamTimestamp\0'+struct.pack('>Q', round((begin+first*1024/48000)*90000)); frame = b'PRIV'+bytes([0, 0, 0, len(own), 0, 0])+own
        body = b''.join(frames[first:last]); (d/f'c{i:03}.aac').write_bytes(b'ID3\x04\0\0'+bytes([0, 0, 0, len(frame)])+frame+body); (d/f'n{i:03}.aac').write_bytes(body)
    (d/'apart').touch()
def clusters(p):                                       # the head of a webm, and its clusters with the time each begins at
    b = p.read_bytes(); at = [m.start() for m in re.finditer(b'\x1f\x43\xb6\x75', b)]; out = []
    for i, a in enumerate(at):
        e = at[i+1] if i+1 < len(at) else len(b); t = b.index(b'\xe7', a+4, a+24); n = b[t+1] & 0x7f; when = int.from_bytes(b[t+2:t+2+n], 'big'); s = b.index(b'\xa3', t+2+n)+1; s += 1+next(k for k in range(8) if b[s] >> (7-k) & 1)+3
        if out and (not b[s] & 0x80 or when-out[-1][0] < 1900): out[-1] = (out[-1][0], out[-1][1]+b[a:e])       # a piece begins with a whole picture
        else: out.append((when, b[a:e]))
    return b[:at[0]], out
pieces = {248: clusters(d/'v.live.webm'), 251: clusters(d/'a.live.webm')}; state = {'polls': 0, 'liked': 'INDIFFERENT', 'refused': set()}
def var(n):
    o = b''
    while n > 127: o += bytes([n & 127 | 128]); n >>= 7
    return o+bytes([n])
def num(f, n): return var(f*8)+var(n)
def raw(f, b): return var(f*8+2)+var(len(b))+b
def ump(n): return bytes([n]) if n < 128 else bytes([128 | n & 63, n >> 6]) if n < 1 << 14 else b'\xf0'+struct.pack('<I', n)
def part(t, b): return ump(t)+ump(len(b))+b
def fields(b):
    o = {}; i = 0
    def v():
        nonlocal i; n = s = 0
        while True:
            c = b[i]; i += 1; n |= (c & 127) << s; s += 7
            if c < 128: return n
    while i < len(b):
        k = v(); w = k & 7
        if w == 0: x = v()
        elif w == 2: n = v(); x = b[i:i+n]; i += n
        else: n = 4 if w == 5 else 8; x = b[i:i+n]; i += n
        o.setdefault(k >> 3, []).append(x)
    return o
def sabr(body, vid):
    q = fields(body); st = fields(q[1][0]); tag = 251 if st[40][0] == 1 else 248; when = st[28][0]; head, all = pieces[tag]; end = SECONDS*1000; assert q[5][0] == b'config' and q[19]; o = b''; have = fields(q[3][0])[5][0] if 3 in q else -1
    if vid == 'pieces00002' and 'go' not in state['refused']: state['refused'].add('go'); return part(43, raw(1, f'{here}/videoplayback/other?v={vid}'.encode()))         # another server first
    if vid == 'proof000001': return part(58, num(1, 3)+num(2, 1))
    if vid.startswith('soon'):                           # gives it for some seconds, and then wants proof
        o = part(58, num(1, 2)+num(2, 1))
        if when > 9000: return part(58, num(1, 3)+num(2, 1))
    i = next((k for k in range(len(all)-1, -1, -1) if all[k][0] <= when), 0) if have < 0 else have+1; form = raw(13, num(1, tag)+num(2, 5))
    o += part(42, raw(1, vid.encode())+raw(2, num(1, tag))+num(4, len(all)-1)+num(3, end)); h = 0
    if 2 not in q: o += part(20, num(1, h)+raw(2, vid.encode())+num(3, tag)+num(8, 1)+form+num(14, len(head)))+part(21, ump(h)+head)+part(22, ump(h)); h = 1
    for k in range(i, min(i+2, len(all))):
        t, b = all[k]; n = (all[k+1][0] if k+1 < len(all) else end)-t; o += part(20, num(1, h)+raw(2, vid.encode())+num(3, tag)+num(9, k)+num(11, t)+num(12, max(1, n))+form+num(14, len(b)))
        for c in range(0, len(b), 50000): o += part(21, ump(h)+b[c:c+50000])
        o += part(22, ump(h)); h += 1
    return o+part(35, num(4, 0)+raw(7, b'cookie'))+(part(62, b'') if i >= len(all) else b'')
def tile(vid, title, channel='A channel', **k):
    over = [{'thumbnailOverlayTimeStatusRenderer': {'text': {'simpleText': '0:24'}, 'style': k.get('style', 'DEFAULT')}}]
    if 'seen' in k: over.append({'thumbnailOverlayResumePlaybackRenderer': {'percentDurationWatched': k['seen']}})
    return {'tileRenderer': {'style': 'TILE_STYLE_YTLR_DEFAULT', 'contentId': vid, 'onSelectCommand': k.get('go') or {'watchEndpoint': {'videoId': vid}}, 'metadata': {'tileMetadataRenderer': {'title': {'simpleText': title}, 'lines': [{'lineRenderer': {'items': [{'lineItemRenderer': {'text': {'simpleText': channel}}}]}}, {'lineRenderer': {'items': [{'lineItemRenderer': {'text': {'runs': [{'text': '1.2M views'}]}}}, {'lineItemRenderer': {'text': {'simpleText': '•'}}}, {'lineItemRenderer': {'text': {'simpleText': '3 days ago'}}}]}}]}},
        'header': {'tileHeaderRenderer': {'thumbnail': {'thumbnails': [{'url': 'https://i.ytimg.com/small.jpg', 'width': 120}, {'url': f'https://i.ytimg.com/vi/{vid}/hq.jpg', 'width': 480}, {'url': 'https://i.ytimg.com/big.jpg', 'width': 1920}]}, 'thumbnailOverlays': over}}, 'onLongPressCommand': {'showMenuCommand': {'menu': {'menuRenderer': {'items': [{'menuNavigationItemRenderer': {'navigationEndpoint': {'browseEndpoint': {'browseId': 'UCaaaaaaaaaaaaaaaaaaaaaa'}}}}]}}}}}}
def shelf(title, items, more=None):
    l = {'items': items}
    if more: l['continuations'] = [{'nextContinuationData': {'continuation': more}}]
    return {'shelfRenderer': {'headerRenderer': {'shelfHeaderRenderer': {'title': {'runs': [{'text': title}]}}}, 'content': {'horizontalListRenderer': l}}}
def surface(contents, more=None):
    s = {'contents': contents}
    if more: s['continuations'] = [{'nextContinuationData': {'continuation': more}}]
    return {'contents': {'tvBrowseRenderer': {'content': {'tvSurfaceContentRenderer': {'content': {'sectionListRenderer': s}}}}}}
ad = {'adSlotRenderer': {'fulfillmentContent': tile('advert00001', 'BUY THIS')}}
def browse(q, mine):
    c = q.get('continuation'); b = q.get('browseId')
    if c == 'row-more': return {'continuationContents': {'horizontalListContinuation': {'items': [tile(f'more000000{i}', f'More {i}') for i in range(4)]}}}
    if c == 'page-more': return {'continuationContents': {'sectionListContinuation': {'contents': [shelf('Later', [tile('later000001', 'Later one')])]}}}
    if b == 'default' and not mine: return surface([{'feedNudgeRenderer': {'title': 'sign in'}}])
    if b in ('default', 'FEtopics_music'): return surface([shelf('For you', [tile('whole000001', 'A whole file'), ad, tile('pieces00001', 'In pieces', seen=50), tile('short000001', 'A Short', go={'reelWatchEndpoint': {'videoId': 'short000001'}}), tile('seen0000001', 'Seen it', seen=95)]+[tile(f'filler0000{i}', f'Video {i} with a title that is far too long for one line') for i in range(6)], 'row-more'), {'adSlotRenderer': {}}, shelf('Channels', [tile('UCaaaaaaaaaaaaaaaaaaaaaa', 'A channel', go={'browseEndpoint': {'browseId': 'UCaaaaaaaaaaaaaaaaaaaaaa'}}), tile('PLx', 'A list', go={'browseEndpoint': {'browseId': 'VLPLx'}})])], 'page-more')
    if b == 'VLUUaaaaaaaaaaaaaaaaaaaaaa': return {'contents': {'tvBrowseRenderer': {'content': {'tvSurfaceContentRenderer': {'content': {'twoColumnRenderer': {'rightColumn': {'playlistVideoListRenderer': {'contents': [tile('newest00001', 'The newest')]}}}}}}}}}
    if b and b.startswith('UC'): return surface([shelf('Popular', [tile('popular0001', 'Popular one')])])
    if b == 'FEsubscriptions': return surface([shelf('', [tile('subs0000001', 'From a subscription')])]) if mine else None
    if b == 'FEtopics_live': return surface([])
    return surface([shelf('Row', [tile('whole000001', 'A whole file')])])
def player(q, name, mine):
    v = q['videoId']; f = lambda t, mime, **k: {'itag': t, 'mimeType': mime, 'bitrate': 600000, 'lastModified': '5', **k}; size = lambda n: str((d/n).stat().st_size); url = lambda n: f'{here}/files/{n}?v={v}'
    video = {'videoId': v, 'title': 'The title', 'author': 'A channel', 'channelId': 'UCaaaaaaaaaaaaaaaaaaaaaa', 'lengthSeconds': str(SECONDS)}; ok = {'playabilityStatus': {'status': 'OK'}, 'videoDetails': video, 'responseContext': {'visitorData': 'VISITOR'}, 'adPlacements': [1], 'playbackTracking': {'videostatsWatchtimeUrl': {'baseUrl': 'https://s.youtube.com/api/stats/watchtime?ei=EI&vm=VM&of=OF'}}}
    words = {'captions': {'playerCaptionsTracklistRenderer': {'captionTracks': [{'name': {'simpleText': 'English'}, 'languageCode': 'en', 'baseUrl': f'{here}/words?l=en'}]}}}; sound = [f(140, 'audio/mp4; codecs="mp4a.40.2"', url=url('a.m4a'), contentLength=size('a.m4a')), f(251, 'audio/webm; codecs="opus"', url=url('a.webm'), contentLength=size('a.webm'))]
    if v == 'adults00001': return {'playabilityStatus': {'status': 'LOGIN_REQUIRED', 'reason': 'Sign in to confirm your age'}}
    if v == 'gone0000001': return {'playabilityStatus': {'status': 'ERROR', 'reason': 'Video unavailable'}}
    if v == 'later000001': return {'playabilityStatus': {'status': 'LIVE_STREAM_OFFLINE', 'reason': 'Premieres in 2 hours'}, 'videoDetails': video}
    if v in ('live0000002', 'live0000003'): return {**ok, 'videoDetails': {**video, 'isLive': True}, 'streamingData': {'hlsManifestUrl': f'{here}/live/apart{v[-1]}.m3u8'}}
    if v == 'live0000001': return {**ok, 'videoDetails': {**video, 'isLive': True}, 'streamingData': {'hlsManifestUrl': f'{here}/live/master.m3u8'}}
    if v.startswith(('pieces', 'proof', 'soon')) or (mine and v == 'member00001'): return {**ok, **words, 'streamingData': {**({'hlsManifestUrl': f'{here}/vod/master3.m3u8'} if v == 'soon0000001' and name != 'TVHTML5' else {}), 'serverAbrStreamingUrl': f'{here}/videoplayback?v={v}&rn=7', 'adaptiveFormats': [f(248, 'video/webm; codecs="vp9"', width=640, height=360, fps=30), f(251, 'audio/webm; codecs="opus"')]}, 'playerConfig': {'mediaCommonConfig': {'mediaUstreamerRequestConfig': {'videoPlaybackUstreamerConfig': base64.urlsafe_b64encode(b'config').decode().rstrip('=')}}}}
    if v.startswith('parts') and name != 'TVHTML5': return {**ok, 'streamingData': {'hlsManifestUrl': f'{here}/vod/master{v[-1]}.m3u8', 'adaptiveFormats': [f(248, 'video/webm; codecs="vp9"', width=640, height=360, fps=30, url=url('v.webm'), contentLength=size('v.webm')), *sound]}}
    if name == 'TVHTML5': return {**ok, 'streamingData': {'adaptiveFormats': [f(248, 'video/webm; codecs="vp9"', width=640, height=360, fps=30, signatureCipher='s=1'), *[{**x, 'url': x['url']+'&n=abc'} for x in sound]]}}       # locked, and no other way: the next client
    return {**ok, **words, 'streamingData': {'adaptiveFormats': [f(248, 'video/webm; codecs="vp9"', width=640, height=360, fps=30, url=url('v.webm'), contentLength=size('v.webm')), f(134, 'video/mp4; codecs="avc1"', width=320, height=180, fps=30, url=url('small.mp4'), contentLength=size('small.mp4')), *sound]}}
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def send(self, code, body=b'', kind='application/json', **h):
        if isinstance(body, (dict, list)): body = json.dumps(body).encode()
        if isinstance(body, str): body = body.encode()
        self.send_response(code); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(body)))
        for k, v in h.items(): self.send_header(k.replace('_', '-'), v)
        self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass
    def do_GET(self):
        u = urlparse(self.path); p = u.path; q = parse_qs(u.query)
        if p == '/tv': return self.send(200, '<html><script id="base-js" src="/s/_/ytlr/dg=0/m=base.js"></script><script>{"INNERTUBE_CLIENT_VERSION":"7.20261220.10.00","VISITOR_DATA":"VIS\\u003d","PLAYER_JS_URL":"\\/s\\/player\\/abc\\/base.js"}</script>', 'text/html')
        if p == '/s/player/abc/base.js': return self.send(200, 'var a={signatureTimestamp:20451,b:1}')
        if p == '/s/_/ytlr/dg=0/m=base.js': return self.send(200, 'x;var n={clientId:"no.example",vb:"x"};load("\\/s\\/_\\/ytlr\\/none\\/m=other.js")')      # (the loader does not say it; the app beside it does)
        if p == '/s/_/ytlr/exm=base/ed=1/m=main.js': return self.send(200, "x;var c={ clientId : '861-abc.apps.googleusercontent.com', vb:\"theSecret\"};")
        if p == '/words': log.write(f"words {q.get('tlang', [''])[0]}\n"); return self.send(200, 'WEBVTT\n\n00:00:01.000 --> 00:00:03.000\nHej verden\n', 'text/vtt')
        if p == '/live/master.m3u8' or p.startswith('/live/apart'): state['on air'] = time.time()       # (it begins when it is opened)
        if p == '/live/master.m3u8': return self.send(200, '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=640x360,FRAME-RATE=30\nlist.m3u8\n#EXT-X-STREAM-INF:BANDWIDTH=9000000,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=7680x4320,FRAME-RATE=30\nbig.m3u8\n')
        if p.startswith('/live/apart'): return self.send(200, f'#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="s",DEFAULT=YES,URI="{"c" if p[11] == "2" else "n"}.m3u8"\n#EXT-X-STREAM-INF:BANDWIDTH=900000,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=640x360,FRAME-RATE=30,AUDIO="a"\nb.m3u8\n')
        if p in ('/live/list.m3u8', '/live/b.m3u8', '/live/c.m3u8', '/live/n.m3u8'): k = 's' if p[6] == 'l' else p[6]; n = 4+min(int((time.time()-state['on air'])/2), 8); return self.send(200, f'#EXTM3U\n#EXT-X-TARGETDURATION:2\n#EXT-X-MEDIA-SEQUENCE:{max(0, n-4)}\n'+''.join(f'#EXTINF:2.0,\n/files/{k}{i:03}.{"ts" if k in "sb" else "aac"}\n' for i in range(max(0, n-4), n)))
        if p == '/vod/master1.m3u8': return self.send(200, '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=640x360,FRAME-RATE=30\ns.m3u8\n')
        if p == '/vod/master3.m3u8': return self.send(302, '', Location='/vod/lower.m3u8')
        if p == '/vod/lower.m3u8': return self.send(200, '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=300000,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=320x180,FRAME-RATE=30\ns.m3u8\n')
        if p == '/vod/master2.m3u8': return self.send(200, '#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="s",DEFAULT=YES,URI="c.m3u8"\n#EXT-X-STREAM-INF:BANDWIDTH=900000,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=640x360,FRAME-RATE=30,AUDIO="a"\nb.m3u8\n')
        if p.startswith('/vod/'): k = p[5]; return self.send(200, '#EXTM3U\n#EXT-X-TARGETDURATION:2\n#EXT-X-PLAYLIST-TYPE:VOD\n'+''.join(f'#EXTINF:2.0,\n/files/{k}{i:03}.{"ts" if k in "sb" else "aac"}\n' for i in range(12))+'#EXT-X-ENDLIST\n')
        if p.startswith('/files/'):
            f = d/p.split('/')[-1]; b = f.read_bytes(); r = re.match(r'bytes=(\d+)-(\d*)', self.headers.get('Range', '')); log.write(f"file {f.name} {self.headers.get('Range')} {self.headers['User-Agent'][:30]}\n")
            if not r: return self.send(200, b)
            whose = parse_qs(u.query).get('v', [''])[0]; asked = (int(r[2]) if r[2] else len(b)-1)-int(r[1])+1
            if (whose.startswith('parts') and asked > 2) or (whose == 'narrow00001' and asked > 600 << 10) or (whose == 'half0000001' and int(r[1]) > 900 << 10 and 'Macintosh' in self.headers['User-Agent'] and 'Version/26' in self.headers['User-Agent']): return self.send(403)       # says yes to a few bytes only, or to small pieces, or stops half way
            a = int(r[1]); e = min(int(r[2]) if r[2] else len(b)-1, len(b)-1); return self.send(206, b[a:e+1], 'video/webm', Content_Range=f'bytes {a}-{e}/{len(b)}')
        if p.startswith('/api/skipSegments/'):
            assert re.fullmatch('[0-9a-f]{4}', p.split('/')[-1]) and 'sponsor' in unquote(u.query); return self.send(200, [{'videoID': 'someoneelse', 'segments': [{'segment': [0, 99], 'category': 'sponsor', 'actionType': 'skip'}]}]+[{'videoID': v, 'segments': [{'segment': [6, 12], 'category': 'sponsor', 'actionType': 'skip'}, {'segment': [14, 16], 'category': 'intro', 'actionType': 'skip'}, {'segment': [20, 20], 'category': 'poi_highlight', 'actionType': 'poi'}, {'segment': [1, 2], 'category': 'sponsor', 'actionType': 'mute'}]} for v in ('whole000001', 'pieces00001') if hashlib.sha256(v.encode()).hexdigest()[:4] == p[-4:]])
        if p.startswith('/api/branding/'): return self.send(200, {'whole000001': {'titles': [{'title': 'An >iPhone honest title', 'original': False, 'votes': 3, 'locked': False}]}, 'pieces00001': {'titles': [{'title': 'x', 'original': True, 'votes': 9}]}})
        if p.startswith('/api/stats/'): log.write(f"stats {p.split('/')[-1]} {q['docid'][0]} {q['cmt'][0]} {self.headers.get('Authorization')}\n"); return self.send(204)
        log.write(f'nothing at {self.path}\n'); self.send(404)
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get('Content-Length', 0))); u = urlparse(self.path); p = u.path
        if p.startswith('/videoplayback') and b'member' in u.query.encode(): log.write('refused\n'); return self.send(403)      # (yes to the question, no to the video: so it was for the user, signed in)
        if p.startswith('/videoplayback'): return self.send(200, sabr(body, parse_qs(u.query)['v'][0]), 'application/vnd.yt-ump')
        q = json.loads(body); mine = self.headers.get('Authorization') == 'Bearer ACCESS2'
        if p == '/o/oauth2/device/code': assert q['client_id'].startswith('861-') and q['model_name'] == 'ytlr::'; return self.send(200, {'device_code': 'DEV', 'user_code': 'ABC-DEF-GHI', 'verification_url': 'https://www.youtube.com/activate', 'expires_in': 1800, 'interval': 1})
        if p == '/o/oauth2/token':
            assert q['client_secret'] == 'theSecret'
            if q['grant_type'] == 'refresh_token': return self.send(200, {'access_token': 'ACCESS2', 'expires_in': 3600, 'token_type': 'Bearer'}) if q['refresh_token'] == 'REFRESH' else self.send(400, {'error': 'invalid_grant'})
            state['polls'] += 1; return self.send(200, {'access_token': 'ACCESS2', 'refresh_token': 'REFRESH', 'expires_in': 3600, 'token_type': 'Bearer'}) if state['polls'] > 1 else self.send(428, {'error': 'authorization_pending'})
        c = q['context']['client']; name = c['clientName']; e = p.rsplit('/v1/', 1)[-1]; log.write(f"{e} {name} {c['clientVersion']} {q.get('browseId') or q.get('videoId') or q.get('query') or q.get('target') or q.get('channelIds') or ''} {'mine' if mine else 'guest'}\n")
        if self.headers.get('Authorization') and name not in ('TVHTML5',): log.write('BAD a key for a client without accounts\n')
        if e == 'browse': r = browse(q, mine); return self.send(200, r) if r else self.send(401)
        if e == 'search': return self.send(200, {'contents': {'sectionListRenderer': {'contents': [shelf('', [tile('found000001', f"Found {q['query']}"), ad, tile('live0000001', 'On air', style='LIVE')])]}}})
        if e == 'player': assert q['playbackContext']['contentPlaybackContext']['signatureTimestamp'] == 20451; return self.send(200, player(q, name, mine))
        if e == 'next': return self.send(200, {'contents': {'singleColumnWatchNextResults': {'pivot': {'sectionListRenderer': {'contents': [shelf('Next', [tile(q['videoId'], 'Itself'), tile('pieces00001', 'What comes next')])]}}}}, 'x': {'likeStatus': state['liked']}})
        if e.startswith(('like/', 'subscription/')): return self.send(200, {})
        self.send(404)
H.disable_nagle_algorithm = True
http.server.ThreadingHTTPServer(('127.0.0.1', port), H).serve_forever()
