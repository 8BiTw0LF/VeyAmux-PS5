#!/usr/bin/env python3
"""app/media/head.inc: how sound from the speakers of a 7.1 set reaches each ear. head.py mit_kemar_normal_pinna.bz2 (from the PyPI package slab 1.8.2).
The measurements are Bill Gardner's and Keith Martin's, MIT Media Lab, 1994 ("HRTF Measurements of a KEMAR Dummy-Head Microphone"): free to use when
the authors are named. What all directions have in common (the loudspeaker, the ear canal) is taken out, as headphones have that of their own."""
import bz2, io, pickle, sys
import numpy as np
from scipy.signal import resample_poly
class Any:                                             # (only numbers are read: nothing of the package is run)
    def __init__(self, *a, **k): pass
    def __setstate__(self, s): self.__dict__.update(s if isinstance(s, dict) else {})
class Safe(pickle.Unpickler):
    def find_class(self, m, n):
        if m.startswith('slab'): return Any
        if (m, n) in (('numpy.core.multiarray', '_reconstruct'), ('numpy', 'ndarray'), ('numpy', 'dtype')): return getattr(np.core.multiarray, n) if n == '_reconstruct' else getattr(np, n)
        raise pickle.UnpicklingError(m + '.' + n)
h = Safe(io.BytesIO(bz2.decompress(open(sys.argv[1], 'rb').read()))).load(); src = np.asarray(h.sources); rate = float(h.samplerate)
ir = np.array([np.asarray(f.data) for f in h.data]); ir = ir if ir.shape[1] > ir.shape[2] else ir.transpose(0, 2, 1); az, el = src[:, 0] % 360, src[:, 1]; assert rate == 44100 and ir.shape[2] == 2, (rate, ir.shape)
N = 2048; mag = np.abs(np.fft.rfft(ir, N, axis=1)); weight = np.cos(np.radians(el)); common = np.sqrt((mag ** 2 * weight[:, None, None]).sum((0, 2)) / (2 * weight.sum()))
f = np.fft.rfftfreq(N, 1 / rate); smooth = np.array([common[(f >= x / 2 ** (1 / 6)) & (f <= x * 2 ** (1 / 6))].mean() if x > 0 else common[1] for x in f]); smooth[f < 200] = smooth[np.searchsorted(f, 200)]; smooth[f > 16000] = smooth[np.searchsorted(f, 16000)]
fix = np.clip(smooth[np.searchsorted(f, 1000)] / smooth, .1, 10)
cep = np.fft.irfft(np.log(fix), N); cep[1:N // 2] *= 2; cep[N // 2 + 1:] = 0; eq = np.fft.irfft(np.exp(np.fft.rfft(cep)), N)[:512]       # (without delay)
def ears(a):                                           # near ear, far ear for a speaker `a` degrees to the side, both sides' measurements together
    r = [ir[np.argmin(np.abs((az - x + 180) % 360 - 180) + 100 * np.abs(el))] for x in (a, -a)]; peak = lambda s: np.abs(s).max()
    near = [s[:, np.argmax([peak(s[:, 0]), peak(s[:, 1])])] for s in r]; far = [s[:, np.argmin([peak(s[:, 0]), peak(s[:, 1])])] for s in r]
    return near, far
def ready(two): x = sum(two) / 2; return resample_poly(np.convolve(x, eq), 160, 147)
out = {}
for a in (30, 0, 90, 150): n, r = ears(a); out[a] = (ready(n), ready(r) if a else ready(n))
first = min(np.argmax(np.abs(x) > .02 * np.abs(out[0][0]).max()) for p in out.values() for x in p); L = 224; w = np.ones(L); w[-48:] = np.cos(np.linspace(0, np.pi / 2, 48)) ** 2
out = {a: [x[max(0, first - 4):][:L] * w for x in p] for a, p in out.items()}; F = np.fft.rfftfreq(4096, 1 / 48000); level = lambda x: np.sqrt((np.abs(np.fft.rfft(x, 4096))[(F > 300) & (F < 6000)] ** 2).mean()); g = 1 / level(out[0][0])
with open('app/media/head.inc', 'w') as o:
    o.write('// Made by tools/head.py from the KEMAR measurements of Bill Gardner and Keith Martin, MIT Media Lab, 1994. 48 kHz.\n')
    for a, name in ((30, 'front'), (0, 'middle'), (90, 'side'), (150, 'back')):
        for k, e in enumerate(('Near', 'Far')): o.write(f'constexpr float {name}{e}[{L}] = {{ ' + ', '.join(f'{v * g:.6g}f'.replace('e-0', 'e-') if '.' in f'{v * g:.6g}' or 'e' in f'{v * g:.6g}' else f'{v * g:.6g}.f' for v in out[a][k]) + ' };\n')
        d = [np.argmax(np.abs(x)) for x in out[a]]; print(name, 'ears', [round(20 * np.log10(level(x) * g), 1) for x in out[a]], 'dB, apart', round((d[1] - d[0]) / 48, 2), 'ms')
