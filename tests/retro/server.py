# A made-up retroachievements.org: server.py PORT LOG
import json, sys, urllib.parse, http.server
log = open(sys.argv[2], 'w')
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self): self.send_response(404); self.send_header('Content-Length', '0'); self.end_headers()
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get('Content-Length', 0))).decode(); q = {k: v[0] for k, v in urllib.parse.parse_qs(body).items()}; r = q.get('r', ''); code = 200
        log.write(json.dumps({'path': self.path, 'agent': self.headers.get('User-Agent', ''), **q}) + '\n'); log.flush()
        ok = q.get('u') == 'Bit & Wolf' and (q.get('t') == 'token-1' or (r == 'login2' and q.get('p') == 'pas+s & ø%'))
        if not ok: code = 401; a = {'Success': False, 'Status': 401, 'Code': 'invalid_credentials', 'Error': 'Invalid user/password combination.'}
        elif r == 'login2': a = {'Success': True, 'User': 'Bit & Wolf', 'Token': 'token-1', 'Score': 0, 'SoftcoreScore': 0, 'Messages': 0, 'Permissions': 1, 'AccountType': 'Registered'}
        elif r == 'achievementsets':
            one = lambda i, name, mem: {'ID': i, 'Title': name, 'Description': name, 'Flags': 3, 'Points': 5, 'MemAddr': mem, 'Author': 'x', 'BadgeName': '0', 'Created': 1, 'Modified': 1}
            a = {'Success': True, 'GameId': 7, 'Title': 'Made up', 'ConsoleId': 7, 'ImageIconUrl': '', 'RichPresenceGameId': 7, 'RichPresencePatch': '', 'Sets': [{'AchievementSetId': 1, 'GameId': 7, 'Title': 'Made up', 'Type': 'core', 'ImageIconUrl': '', 'Achievements': [one(1, 'Had before', '0xH0010=200'), one(2, 'Two seconds', '0xH0010=2'), one(3, 'Thrice', '0xH0010=5.300.')], 'Leaderboards': []}]}
        elif r == 'startsession': a = {'Success': True, 'Unlocks': [{'ID': 1, 'When': 1}], 'HardcoreUnlocks': [], 'ServerNow': 2}
        elif r == 'awardachievement': a = {'Success': True, 'Score': 0, 'SoftcoreScore': 5, 'AchievementID': int(q['a']), 'AchievementsRemaining': 1}
        else: a = {'Success': True}
        d = json.dumps(a).encode(); self.send_response(code); self.send_header('Content-Type', 'application/json'); self.send_header('Content-Length', str(len(d))); self.end_headers(); self.wfile.write(d)
http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
