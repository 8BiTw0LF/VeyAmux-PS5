"""VeyAmux: the score of the start music, "Nexus 3" by 8BiTw0LF, as heard from the track itself (122 BPM, D minor).
Every style plays this score on the same grid, so VeyAmux can change the style in the middle of a bar."""
import numpy as np
SR, BPM, T0, BARS = 48000, 122.0, 0.376, 187
S16 = 60/BPM/4; BAR = 16*S16
def at(bar, step=0): return T0+bar*BAR+step*S16            # seconds
CH = {'Dm': (50, (53, 57, 62)), 'Gm': (43, (50, 55, 58)), 'Bb': (46, (53, 58, 62))}   # root (D3, G2, Bb2), three notes above it
def chord(b):
    if b < 24 or 64 <= b < 68 or 128 <= b < 132 or b >= 180: return 'Dm'
    if b < 64: return ('Dm', 'Dm', 'Gm', 'Bb')[b % 4]
    return ('Gm', 'Bb', 'Dm', 'Dm')[b % 4]
# the leading voice, bar by bar: note:length in sixteenths ("." rests). Uncertain bars follow the theme where it repeats
_T = 'D4:2 F4:6 E4:6 D4:2|D4:8 G4:4 A4:4|A4:2 A#4:6 C5:6 G4:2|G4:12 D4:4'
_U = 'D4:2 F4:6 E4:6 D4:2|A#3:12 A4:4|A4:2 A#4:6 C5:6 G4:2|G4:4 A4:8 D4:4'
_V = 'D5:4 G4:4 E4:4 A#3:4|A#3:8 G4:4 A4:4|A4:2 A#4:6 C5:6 G4:2|G4:4 A4:4 G4:4 D5:4'
_W = 'D4:16|D4:4 F4:10 D4:2|D4:16|D4:4 F4:4 G4:6 D4:2'
_X = 'D4:4 G4:8 A#3:4|A#3:12 D4:4|D4:16|D4:8 .:4 D5:4'
_Y = 'D5:4 G4:8 A#3:4|A#3:12 C5:4|C5:10 .:2 A3:4|A3:10 .:2 D5:4'
_BARS = {
 0: '.:16|.:16|.:16|.:16', 4: 'A3:6 C4:2 D4:6 C4:2|D4:6 C4:2 D4:6 C4:2|.:8 D4:6 C4:2|D4:6 C4:2 D4:4 C4:4',
 8: 'C4:4 A4:10 A#4:2|A#4:6 C4:6 A3:4|C5:16|C5:4 C4:6 .:2 D5:4', 12: 'D5:8 D4:8|D4:12 .:4|.:4 D4:4 C4:4 .:4|.:6 D5:6 D4:4',
 16: 'D4:16|D4:2 A3:6 .:2 D4:6|.:2 D4:4 A3:10|A3:12 D4:4', 20: '.:4 A3:8 .:4|.:4 A3:12|A3:10 .:6|.:12 D4:4',
 24: '.:16|.:2 A3:8 .:2 D4:4|.:4 D4:6 .:4 A#3:2|A#3:10 .:2 D4:4', 28: 'D4:4 .:4 A3:6 C4:2|C4:2 D4:14|.:2 D5:14|.:6 A#3:6 D4:4', 32: _T, 36: _T, 40: _T, 44: _T, 48: _W, 52: _W, 56: _W, 60: _W,
 64: '.:4 A3:6 F4:6|F4:4 D4:8 A4:4|A4:2 A#4:6 C5:6 G4:2|G4:8 A4:8', 68: _U, 72: _U, 76: _U, 80: _U, 84: _U, 88: _X, 92: _X,
 96: _X, 100: _Y, 104: _U, 108: _U, 112: _V, 116: _V, 120: _X, 124: _X,
 128: 'D4:4 G4:8 A#4:4|A#4:4 C5:12|C5:6 D4:10|D4:12 D4:4', 132: 'D4:4 G4:8 A#3:4|A#3:12 D4:4|D4:16|D4:12 .:4', 136: '.:4 G5:2 G4:6 A#4:4|A#3:12 .:4|.:16|.:12 D5:4', 140: 'D5:4 G4:8 A#3:4|A#3:12 C5:4|C5:8 A3:8|.:12 D4:4',
 144: 'D4:12 F4:4|A#3:12 A3:4|A3:16|A3:12 D4:4', 148: 'D4:12 F4:4|A#3:16|D4:16|D4:16', 152: _Y, 156: _Y, 160: _Y, 164: _Y, 168: _U, 172: _U,
 176: 'D4:8 E4:4 D4:4|D4:2 F4:14|F4:4 A#4:4 C5:6 G4:2|G4:8 A4:4 D4:4', 180: 'D4:2 F4:6 E4:8|D4:4 F4:10 D4:2|D4:8 C5:4 A3:4|A3:12 .:4', 184: '.:16|.:16|.:16'}
_N = {n: i for i, n in enumerate('C C# D D# E F F# G G# A A# B'.split())}
def midi(s): return _N[s[:-1]]+12*(int(s[-1])+1)
def lead():
    """[(bar, step, length, midi)], notes held over a bar line joined"""
    out = []
    for b0 in sorted(_BARS):
        for i, line in enumerate(_BARS[b0].split('|')):
            s = 0
            for w in line.split():
                n, l = w.split(':'); l = int(l)
                if n != '.':
                    m = midi(n)
                    if s == 0 and out and out[-1][3] == m and out[-1][0]*16+out[-1][1]+out[-1][2] == (b0+i)*16 and out[-1][2] < 24: out[-1][2] += l
                    else: out.append([b0+i, s, l, m])
                s += l
            assert s == 16, (b0+i, line)
    return out
def total(n): return n                                   # (samples of the original: every style is as long)
SECTIONS = dict(intro=(0, 16), build=(16, 24), main1=(24, 40), main2=(40, 64), pause1=(64, 96), full1=(96, 128), pause2=(128, 152), full2=(152, 176), end=(176, 187))
def sec(b): return next(k for k, (a, e) in SECTIONS.items() if a <= b < e)
