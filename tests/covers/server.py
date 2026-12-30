#!/usr/bin/env python3
# A made-up libretro: the thumbnail server (its half of the time), GitHub's files with links as text, GitHub's lists, and FinalBurn Neo's list. server.py PORT LOG
import http.server, json, sys, urllib.parse
PNG = b"\x89PNG\r\n\x1a\n" + b"made up" * 9
DAT = """<datafile><game name="88games" sourcefile="x.cpp">
<description>'88 Games</description></game>
<game name="neogeo" isbios="yes" sourcefile="y.cpp"><description>Neo Geo</description></game>
<game isbios="yes" name="mybios"><description>Some board</description></game>
<game name="sf2" sourcefile="z.cpp"><comment>Bootleg</comment><description>Street Fighter II: The World Warrior (World 910522)</description></game>
<game name="sf2ce"><description>Street Fighter II: The World Warrior (USA 910206)</description></game>
<game name="tmnt"><description>Teenage &amp; Mutant (World)</description></game></datafile>"""
BOX = {"Nintendo - Game Boy": ["Tetris (World) (Rev 1)", "Tetris (Japan) (Beta)", "Legend of Zelda, The - Link's Awakening (USA, Europe)", "Tom & Jerry_ (USA)".replace("&", "_")],
       "Sony - PlayStation": ["Metal Tale (USA) (Disc 1)"], "MAME": ["Street Fighter II_ The World Warrior (World 910522)"], "FBNeo - Arcade Games": ["Teenage _ Mutant (World)"]}
class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, code, body=b"", kind="text/plain"):
        self.send_response(code); self.send_header("Content-Length", str(len(body))); self.send_header("Content-Type", kind); self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        p = urllib.parse.unquote(self.path); open(sys.argv[2], "a").write(p + "\n"); parts = p.strip("/").split("/")
        if p.startswith("/libretro/FBNeo/"): return self.answer(200, DAT.encode())
        if p.startswith("/repos/"):
            name = parts[2].replace("_", " ")
            if parts[-1] == "master": return self.answer(200, json.dumps({"tree": [{"path": "Named_Snaps", "sha": "no"}, {"path": "Named_Boxarts", "sha": "yes"}]}).encode())
            return self.answer(200, json.dumps({"tree": [{"path": n + ".png"} for n in BOX.get(name, [])]}).encode())
        if p.startswith("/libretro-thumbnails/"):       # (this one has Zelda under another name, and that one is a link)
            name, file = parts[1].replace("_", " "), parts[-1][:-4]
            if name == "Nintendo - Game Boy" and file == "Zelda DX": return self.answer(200, b"Legend of Zelda, The - Link's Awakening (USA, Europe).png")
            if name == "Sony - PlayStation" and file in BOX[name]: return self.answer(200, PNG)
            return self.answer(404)
        name = parts[0]
        if name == "Sony - PlayStation" or name not in BOX: return self.answer(404)      # (what the thumbnail server lacks, GitHub has)
        if p.endswith("/Named_Boxarts/"): return self.answer(200, "".join('<a href="%s">x</a>' % urllib.parse.quote(n + ".png") for n in ["../x"] + BOX[name]).encode(), "text/html")
        return self.answer(200, PNG) if parts[-1][:-4] in BOX[name] else self.answer(404)
http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
