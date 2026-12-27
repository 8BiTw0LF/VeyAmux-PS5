#!/usr/bin/env python3
"""Nexus 3 for the Code theme: the drums, and a dark atmosphere under them. No lead, bass line or arpeggio: they took over.
python3 cyberpunk.py original.wav out.wav (original: title/assets/nexus3.ogg); then oggenc -b 96 / ffmpeg -c:a libvorbis -b:a 96k"""
import sys, numpy as np, soundfile as sf
from synth import *; import nexus3 as N
ref, _ = sf.read(sys.argv[1]); n = len(ref); R = np.random.default_rng(5); bufs = {k: np.zeros((n, 2), np.float32) for k in ('sub', 'pad', 'air', 'drum', 'snare', 'fx')}; S = N.S16
def level(b):   # how much is going on: 0..3
    s = N.sec(b); return dict(intro=0, build=1, main1=2, main2=3, pause1=2, full1=3, pause2=1 if b < 144 else 2, full2=3, end=1 if b < 184 else 0)[s]
# drums
k_n = int(.42*SR); t = np.arange(k_n)/SR; kick = np.tanh(2.6*np.sin(2*np.pi*np.cumsum(47+210*np.exp(-t*42))/SR)*np.exp(-t*7.5))*.9+filt(noise(k_n, 1), 2500)*np.exp(-t*420)*.5
s_n = int(.5*SR); t = np.arange(s_n)/SR; sn = filt(noise(s_n, 2), 900, 9000)*np.exp(-t*17)*1.1+np.sin(2*np.pi*np.cumsum(182+90*np.exp(-t*50))/SR)*np.exp(-t*21)*.9; sn = np.tanh(sn*1.8)*.8
h_n = int(.09*SR); t = np.arange(h_n)/SR; hat = filt(noise(h_n, 3)+.7*np.sign(np.sin(2*np.pi*5311*t)*np.sin(2*np.pi*3767*t)), 7000)*np.exp(-t*75); o_n = int(.28*SR); t2 = np.arange(o_n)/SR; ohat = filt(noise(o_n, 4)+.6*np.sign(np.sin(2*np.pi*6121*t2)*np.sin(2*np.pi*4177*t2)), 6500)*np.exp(-t2*15)
m_n = int(.3*SR); t = np.arange(m_n)/SR; metal = np.sin(2*np.pi*417*t+5*np.exp(-t*20)*np.sin(2*np.pi*1163*t))*np.exp(-t*16)
pump = np.ones(n)
def duck(t0, depth, rel=.26):
    i = int(t0*SR); m = min(int(rel*SR), n-i)
    if m > 0: pump[i:i+m] = np.minimum(pump[i:i+m], 1-depth*(1-np.linspace(0, 1, m)**1.4))
for b in range(N.BARS):
    L = level(b); s = N.sec(b); full = s in ('full1', 'full2', 'main2'); fill = b % 8 == 7
    if L >= 2 or s == 'build' and b >= 20:
        for st4 in ((0, 4, 8, 12) if full else (0, 6, 10) if s == 'main1' else (0, 10)):
            if fill and st4 >= 12: continue
            add(bufs['drum'], kick, N.at(b, st4), .95); duck(N.at(b, st4), .62)
    if L >= 2:
        for q in (4, 12): add(bufs['snare'], sn, N.at(b, q), .62)
        if fill:
            for q, g in ((13, .3), (14, .42), (15, .55)): add(bufs['snare'], sn, N.at(b, q), g)
        for q in range(0, 16, 1 if full else 2):
            if q % 4 == 2: add(bufs['drum'], ohat, N.at(b, q), .22, .25)
            else: add(bufs['drum'], hat, N.at(b, q), .20 if q % 2 == 0 else .11+.05*R.random(), -.3 if q % 4 else .3)
    elif L == 1:
        for q in range(0, 16, 2): add(bufs['drum'], hat, N.at(b, q), .10+.05*(q % 4 == 2), .4*(-1)**(q//2))
        if s == 'build':
            for q in ((4, 12) if b < 22 else range(0, 16, 2 if b == 22 else 1)): add(bufs['snare'], sn, N.at(b, q), .16+.02*q)
    if L >= 2:
        for q in ((3, 11) if b % 2 else (7, 14)): add(bufs['fx'], metal, N.at(b, q), .13, .6 if q % 3 else -.6)
# underneath, nothing that plays a tune: a deep tone that is felt more than heard, slow dark chords that melt into each other, and air
for b in range(4, N.BARS-3):
    root = N.CH[N.chord(b)][0]-12; root += 12 if root < 33 else 0; ln = int(N.BAR*SR); nn = ln+int(.5*SR); t = np.arange(nn)/SR
    add(bufs['sub'], np.sin(2*np.pi*hz(root)*t)*adsr(nn, .25, 1, 1, .4, ln), N.at(b), .22*min(1, (b-3)/8))
for b in range(0, N.BARS-3, 2):     # two bars each, or one where the chord changes in between
    for c in ([(b, 2)] if N.chord(b) == N.chord(b+1) else [(b, 1), (b+1, 1)]):
        at, bars = c; ln = int(bars*N.BAR*SR); nn = ln+int(2.2*SR); t = np.arange(nn)/SR; x = np.zeros((nn, 2))
        for m in N.CH[N.chord(at)][1]: x += saws(hz(m), nn, np.array([.994, .998, 1.002, 1.0065]), R.random(4), hz(m), 1)
        x = svf(x, 420+170*np.sin(2*np.pi*(N.at(at)+t)/41.), .05, 0); x = filt(x, 110, 1500, 1)*(np.minimum(1, t/1.3)**1.5*np.where(t > ln/SR, np.cos(np.minimum(1, (t-ln/SR)/2.2)*np.pi/2)**2, 1))[:, None]; add(bufs['pad'], x, N.at(at), .16)
t = np.arange(n)/SR; air = np.column_stack([filt(noise(n, 21+c), 500, 3800, 1) for c in (0, 1)]); bufs['air'] += (air*(.55+.45*np.sin(2*np.pi*t/23.+np.array([[0.], [1.3]])).T)*np.clip(t/8, 0, 1)[:, None]*np.clip((n/SR-t)/8, 0, 1)[:, None]*.012).astype(np.float32)
# risers and falls before and on the big entries
for b in (24, 40, 96, 152):
    nn = int(4*N.BAR*SR); t = np.linspace(0, 1, nn); add(bufs['fx'], svf(st(noise(nn, b)), 300+9000*t**2.5, .5, 1)*(t**2.2)[:, None], N.at(b-4), .20)
    nn = int(3.5*SR); t = np.arange(nn)/SR; add(bufs['fx'], svf(st(noise(nn, b+1)), 7000*np.exp(-t*1.1)+300, .1, 0)*np.exp(-t*1.3)[:, None], N.at(b), .34); add(bufs['fx'], np.tanh(2*np.sin(2*np.pi*np.cumsum(34+55*np.exp(-t*3))/SR))*np.exp(-t*1.2), N.at(b), .42)
P = pump[:, None]; B = bufs
gated = reverb(B['snare'], .55, .004, 300, 6500, 3); room = reverb(B['pad']*.9+B['fx']*.8, 5.0, .04, 160, 4200, 7)
mix = B['drum']+B['snare']*.8+gated*.42+B['sub']*(.45+.55*P)+(B['pad']*.55+room*.75+B['air'])*(.8+.2*P)+B['fx']*.55
mix = np.tanh(filt(mix, 28)*.95)
finish(mix, ref, sys.argv[2], .35, .12)
