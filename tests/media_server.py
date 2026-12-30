#!/usr/bin/env python3
"""A made-up Jellyfin and Plex server for tests: media_server.py FILMS PORT LOG. Every answer but the first ones needs the access key, in a header:
a key in an address is answered with 500. LOG gets a line for every message about what plays. Jellyfin's search answers on 127.0.0.1:7359."""
import http.server, io, json, pathlib, re, socket, sys, threading, time
from urllib.parse import parse_qs, unquote, urlparse
from PIL import Image, ImageDraw
films, port, log = pathlib.Path(sys.argv[1]), int(sys.argv[2]), open(sys.argv[3], 'a', buffering=1); asked = {'quick': 0, 'pin': 0}; here = f'http://127.0.0.1:{port}'
NAMES = ['Under the Reef', 'Night Signal', 'Paper Boats', 'The Long Tide', 'Copper Sky', 'Winter Radio', 'Glass Harbour', 'Ninth Orbit', 'Salt', 'Small Hours']
def movie(i): return {'Id': f'm{i}', 'Name': NAMES[i % 10] + (f' {i // 10 + 1}' if i > 9 else ''), 'Type': 'Movie', 'ProductionYear': 2010 + i % 15, 'RunTimeTicks': 6 * 10**10 + i * 10**9, 'Overview': 'A keeper of a lighthouse finds a radio that answers from the sea. ' * 4, 'ImageTags': {'Primary': 'x'}, 'UserData': {'PlaybackPositionTicks': 6 * 10**7 * (i == 1), 'Played': i == 3}}
def episode(i): return {'Id': f'e{i}', 'Name': f'Chapter {i}', 'Type': 'Episode', 'SeriesName': 'Harbour Lights', 'SeriesId': 's1', 'SeriesPrimaryImageTag': 'c', 'ParentIndexNumber': 1, 'IndexNumber': i, 'RunTimeTicks': 10**8, 'ImageTags': {'Primary': 'x'}, 'UserData': {}}
def plex(i): return {'type': 'movie', 'ratingKey': str(i), 'key': f'/library/metadata/{i}', 'title': NAMES[i % 10], 'year': 2001 + i, 'duration': 10000, 'summary': 'Words.', 'thumb': f'/library/metadata/{i}/thumb/1', 'viewOffset': 6000 * (i == 2), 'Media': [{'Part': [{'key': f'/library/parts/{i}/file.mkv', 'Stream': [{'streamType': 3, 'key': '/library/streams/9', 'codec': 'srt', 'languageCode': 'dan'}] if i == 1 else []}]}]}
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def send(self, status, body=b'', kind='application/json'):
        if not isinstance(body, bytes): body = json.dumps(body).encode()
        self.send_response(status); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def film(self):
        d = (films/'h264.mkv').read_bytes(); m = re.match(r'bytes=(\d+)-', self.headers.get('Range', '')); a = int(m[1]) if m else 0
        self.send_response(206); self.send_header('Content-Length', str(len(d) - a)); self.send_header('Content-Range', f'bytes {a}-{len(d) - 1}/{len(d)}'); self.end_headers(); self.wfile.write(d[a:])
    def picture(self, wide, n):
        w, h = (480, 270) if wide else (320, 480); im = Image.new('RGB', (w, h), ((n * 67) % 160 + 40, (n * 101) % 140 + 30, (n * 31) % 150 + 60)); g = ImageDraw.Draw(im)
        for k in range(6): g.ellipse([w * .1 * k, h * .3 + k * 14, w * .1 * k + 160, h * .3 + k * 14 + 160], outline=(240, 220, 180), width=4)
        g.rectangle([0, 0, w - 1, h - 1], outline=(255, 255, 255), width=3); b = io.BytesIO(); im.save(b, 'JPEG'); self.send(200, b.getvalue(), 'image/jpeg')
    def answer(self, post):
        n = int(self.headers.get('Content-Length') or 0); body = self.rfile.read(n); u = urlparse(self.path); p, q = u.path, parse_qs(u.query); num = int((re.findall(r'\d+', p) or ['0'])[-1])
        if 'KEY' in self.path: log.write('KEY IN ADDRESS\n'); return self.send(500)
        if p == '/System/Info/Public': return self.send(200, {'ServerName': 'Living room'})
        if p == '/QuickConnect/Initiate': asked['quick'] = 0; return self.send(200, {'Secret': 'abc', 'Code': '482913'}) if post else self.send(405)
        if p == '/QuickConnect/Connect': asked['quick'] += 1; return self.send(200, {'Authenticated': asked['quick'] >= 2})
        if p == '/Users/AuthenticateWithQuickConnect': return self.send(200, {'AccessToken': 'JFKEY', 'User': {'Id': 'u1'}}) if json.loads(body) == {'Secret': 'abc'} else self.send(400)
        if p == '/api/v2/pins': asked['pin'] = 0; return self.send(201, {'id': 77, 'code': 'QX4T'})
        if p == '/api/v2/pins/77': asked['pin'] += 1; return self.send(200, {'authToken': 'PXKEY' if asked['pin'] >= 2 else None})
        is_plex = 'X-Plex-Client-Identifier' in self.headers; key = self.headers.get('X-Plex-Token') == 'PXKEY' if is_plex else 'Token="JFKEY"' in self.headers.get('Authorization', '')
        if not key: return self.send(401)
        if is_plex:
            if p == '/api/v2/resources': return self.send(200, [{'provides': 'player', 'name': 'TV'}, {'provides': 'server', 'name': 'Attic', 'clientIdentifier': 'c1', 'accessToken': 'PXKEY', 'connections': [{'uri': here, 'local': False}, {'uri': 'http://127.0.0.1:1', 'local': True}]}])
            if p == '/identity': return self.send(200, {})
            box = lambda **k: self.send(200, {'MediaContainer': k})
            if p == '/library/sections': return box(Directory=[{'key': '1', 'type': 'movie', 'title': 'Films', 'agent': 'x', 'thumb': '/a/1'}, {'key': '2', 'type': 'artist', 'title': 'Music', 'agent': 'x'}])
            if p in ('/library/sections/1/all', '/library/onDeck'): return box(Metadata=[plex(i) for i in range(1, 9 if 'all' in p else 3)]+([] if 'all' in p else [{**plex(7), 'type': 'episode', 'grandparentTitle': 'Harbour Lights', 'grandparentRatingKey': '70', 'grandparentThumb': '/library/metadata/70/thumb/1', 'parentIndex': 1, 'index': 2}]))
            if p == '/hubs/search': return box(Hub=[{'type': 'artist', 'Metadata': [{'type': 'artist', 'title': 'No'}]}, {'type': 'movie', 'Metadata': [plex(4)]}, {'type': 'show', 'Metadata': [{'type': 'show', 'title': 'Harbour Lights', 'key': '/library/metadata/70/children', 'ratingKey': '70'}]}] if q['query'][0] == 'sea' else [])
            if p == '/library/sections/1/genre': return box(Directory=[{'key': '5', 'title': 'Drama', 'type': 'genre'}])
            if p.startswith('/library/metadata/'): return box(Metadata=[{**plex(num), 'Marker': [{'type': 'intro', 'startTimeOffset': 1000, 'endTimeOffset': 3000}]}])
            if p == '/library/streams/9': return self.send(200, (films/'text.srt').read_bytes(), 'text/plain')
            if p.startswith('/library/parts/'): return self.film()
            if p == '/photo/:/transcode': return self.picture(q['width'][0] == '480', int(re.findall(r'\d+', unquote(q['url'][0]))[0]))
            if p == '/:/timeline': log.write(f"plex {q['state'][0]} {q['ratingKey'][0]} {int(q['time'][0]) // 1000}\n"); return self.send(200, {})
            if p == '/:/scrobble': log.write(f"plex seen {q['key'][0]}\n"); return self.send(200, {})
        else:
            items = lambda l: self.send(200, {'Items': l})
            if p == '/UserViews': return self.send(404)                  # an old server
            if p == '/Users/u1/Views': return items([{'Id': 'L1', 'Name': 'Films', 'Type': 'CollectionFolder', 'CollectionType': 'movies', 'ImageTags': {'Primary': 'x'}}, {'Id': 'L2', 'Name': 'Series', 'Type': 'CollectionFolder', 'CollectionType': 'tvshows'}, {'Id': 'L3', 'Name': 'Music', 'Type': 'CollectionFolder', 'CollectionType': 'music'}])
            if p == '/UserItems/Resume': return items([movie(1), episode(2)])
            if p == '/Items' and 'searchTerm' in q: log.write(f"jellyfin search {q['searchTerm'][0]}\n"); return items([movie(3), {'Id': 's1', 'Name': 'Harbour Lights', 'Type': 'Series'}, episode(2)] if q['searchTerm'][0] == 'lys & hav' else [])
            if p == '/Genres': return items([{'Id': 'g1', 'Name': 'Drama'}, {'Id': 'g2', 'Name': 'Sea'}])
            if p == '/Items' and q['ParentId'][0] == 'L1': return items([movie(i) for i in range(3 if 'GenreIds' in q else 0, 40)])
            if p == '/Items' and q['ParentId'][0] == 'L2': return items([{'Id': 's1', 'Name': 'Harbour Lights', 'Type': 'Series', 'ProductionYear': 2020}])
            if p == '/Shows/s1/Seasons': return items([{'Id': 'z1', 'Name': 'Season 1', 'Type': 'Season'}])
            if p == '/Items' and q['ParentId'][0] == 'z1': return items([episode(1), episode(2)])
            if p == '/Shows/s1/Episodes': return items([episode(num) for num in (2, 3)])
            if p.startswith('/MediaSegments/'): return items([{'Type': 'Intro', 'StartTicks': 10**7, 'EndTicks': 3 * 10**7}])
            if p.endswith('/Images/Primary'): return self.picture('fillWidth' in q, int((re.findall(r'\d+', p) or ['0'])[0]))
            if p.endswith('/Stream.srt'): return self.send(200, (films/'text.srt').read_bytes(), 'text/plain')
            if p.startswith('/Items/'): return self.send(200, {'MediaSources': [{'Id': 'ms', 'MediaStreams': [{'Type': 'Subtitle', 'IsExternal': True, 'Index': 4, 'Language': 'dan', 'Title': 'Dansk'}]}]})
            if p.endswith('/stream'): return self.film()
            if p.startswith('/Sessions/Playing'): j = json.loads(body); log.write(f"jellyfin {p.split('/')[-1]} {j['ItemId']} {j['PositionTicks'] // 10**7}\n"); return self.send(204)
            if p.startswith('/UserPlayedItems/'): log.write(f"jellyfin seen {p.split('/')[-1]}\n"); return self.send(200, {})
        self.send(404)
    def do_GET(self): self.answer(False)
    def do_POST(self): self.answer(True)
def finder():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(('127.0.0.1', 7359))
    while True:
        d, a = s.recvfrom(1000)
        if d == b'Who is JellyfinServer?': s.sendto(json.dumps({'Address': here, 'Id': 'x', 'Name': 'Living room'}).encode(), a)
threading.Thread(target=finder, daemon=True).start()
H.disable_nagle_algorithm = True
http.server.ThreadingHTTPServer(('127.0.0.1', port), H).serve_forever()
