"""Small synthesizer for the start music's styles (numpy + numba)."""
import numpy as np
from numba import njit
from scipy.signal import oaconvolve, welch, firwin2, butter, sosfilt
SR = 48000
hz = lambda m: 440.0*2**((m-69)/12)

@njit(cache=True, fastmath=True)
def saws(f, n, det, ph, glide_from, glide):
    """detuned sawtooths (band-limited steps), spread left to right"""
    out = np.zeros((n, 2)); k = len(det)
    for v in range(k):
        p = ph[v]; pan = v/(k-1) if k > 1 else .5; l, r = np.cos(pan*np.pi/2), np.sin(pan*np.pi/2)
        for i in range(n):
            fr = f if i >= glide else glide_from*(f/glide_from)**(i/glide)
            d = fr*det[v]/48000; p += d
            if p >= 1: p -= 1
            s = 2*p-1
            if p < d: t = p/d; s -= t+t-t*t-1
            elif p > 1-d: t = (p-1)/d; s -= t*t+t+t+1
            out[i, 0] += s*l; out[i, 1] += s*r
    return out/np.sqrt(k)

@njit(cache=True, fastmath=True)
def pulse(f, n, duty0, duty1, vib, vibrate, delay, arp, frame):
    """pulse wave as in an 8-bit console; arp: semitone steps changed every frame"""
    out = np.zeros(n); p = 0.0
    for i in range(n):
        a = arp[(i//frame) % len(arp)]; v = vib*min(1.0, max(0.0, (i-delay)/9600))*np.sin(2*np.pi*vibrate*i/48000)
        d = f*2**((a+v)/12)/48000; p += d
        if p >= 1: p -= 1
        w = duty0+(duty1-duty0)*i/n; s = 1.0 if p < w else -1.0
        for q, g in ((p, 1.0), ((p-w) % 1.0, -1.0)):
            if q < d: t = q/d; s += g*(t+t-t*t-1)
            elif q > 1-d: t = (q-1)/d; s += g*(t*t+t+t+1)
        out[i] = s-(2*w-1)
    return out

@njit(cache=True, fastmath=True)
def tri4(f0, f1, n):
    """the 4-bit triangle of an 8-bit console, its steps to be heard"""
    out = np.zeros(n); p = 0.0
    for i in range(n):
        p += f0*(f1/f0)**(i/n)/48000
        if p >= 1: p -= 1
        s = 4*p-1 if p < .5 else 3-4*p; out[i] = np.floor((s+1)*7.5+.5)/7.5-1
    return out

@njit(cache=True)
def lfsr(n, rate, short):
    """an 8-bit console's noise channel"""
    out = np.zeros(n); r = 1; p = 0.0; s = 1.0
    for i in range(n):
        p += rate/48000
        while p >= 1:
            p -= 1; b = (r ^ (r >> (6 if short else 1))) & 1; r = (r >> 1) | (b << 14); s = 1.0 if r & 1 else -1.0
        out[i] = s
    return out

@njit(cache=True, fastmath=True)
def fm(f, n, ops, fb):
    """four operators in two pairs, as in a 16-bit console: ops = rows of (ratio, level, decay per second)"""
    out = np.zeros(n); y = 0.0
    for i in range(n):
        t = i/48000; w = 2*np.pi*f*t; s = 0.0
        for k in (0, 2):
            m = ops[k, 1]*np.exp(-ops[k, 2]*t)*np.sin(w*ops[k, 0]+(fb*y if k == 0 else 0.0))
            if k == 0: y = m
            s += ops[k+1, 1]*np.exp(-ops[k+1, 2]*t)*np.sin(w*ops[k+1, 0]+m)
        out[i] = s
    return out

@njit(cache=True, fastmath=True)
def svf(x, cut, res, mode):
    """state variable filter with a moving cutoff. mode 0 low, 1 band, 2 high"""
    out = np.empty_like(x); ch = x.shape[1]; a = np.zeros(ch); b = np.zeros(ch); k = 2-2*res
    for i in range(x.shape[0]):
        g = np.tan(np.pi*min(max(cut[i], 20.0), 21000.0)/48000); h = 1/(1+g*(g+k))
        for c in range(ch):
            v3 = x[i, c]-b[c]; v1 = h*a[c]+g*h*v3; v2 = b[c]+g*v1; a[c] = 2*v1-a[c]; b[c] = 2*v2-b[c]
            out[i, c] = v2 if mode == 0 else v1 if mode == 1 else x[i, c]-k*v1-v2
    return out

def st(x): return np.column_stack([x, x]) if x.ndim == 1 else x
def adsr(n, a, d, s, r, hold):
    """hold: samples until release; n in all"""
    t = np.arange(n)/SR; e = np.minimum(1, t/max(a, 1e-4)); e = np.where(t > a, s+(1-s)*np.exp(-(t-a)/max(d, 1e-4)), e); h = hold/SR
    return np.where(t > h, e*np.exp(-(t-h)/max(r, 1e-4)*3), e)*np.minimum(1, (n-np.arange(n))/240)
def add(buf, x, t, g=1.0, pan=0.0):
    i = int(round(t*SR)); x = st(x); n = min(len(x), len(buf)-i)
    if n > 0 and i >= 0: buf[i:i+n, 0] += x[:n, 0]*g*min(1, 1-pan); buf[i:i+n, 1] += x[:n, 1]*g*min(1, 1+pan)
def noise(n, seed): return np.random.default_rng(seed).uniform(-1, 1, n)
def filt(x, lo=None, hi=None, order=2):
    if lo: x = sosfilt(butter(order, lo, 'high', fs=SR, output='sos'), x, axis=0)
    if hi: x = sosfilt(butter(order, hi, 'low', fs=SR, output='sos'), x, axis=0)
    return x
def reverb(x, sec, pre=.02, lo=200, hi=7000, seed=1):
    n = int(sec*1.3*SR); r = np.random.default_rng(seed); t = np.arange(n)/SR; ir = r.standard_normal((n, 2))*np.exp(-6.9*t/sec)[:, None]
    dark = filt(ir, None, 1800); k = np.minimum(1, t/sec*1.6)[:, None]; ir = filt(ir*(1-k)+dark*1.5*k, lo, hi); ir *= np.minimum(1, t/.012)[:, None]; ir = np.concatenate([np.zeros((int(pre*SR), 2)), ir]); ir /= np.sqrt((ir**2).sum(0))
    return np.column_stack([oaconvolve(x[:, c], ir[:, c])[:len(x)] for c in (0, 1)])
def echo(x, sec, fb, hi=5000, lo=250, cross=True, times=7):
    out = np.zeros_like(x); d = int(sec*SR); y = x
    for k in range(times):
        y = filt(y, lo, hi, 1)*(fb if k else 1); y = y[:, ::-1] if cross else y; s = d*(k+1)
        if s >= len(x): break
        out[s:] += y[:len(x)-s]*1.0
    return out
def tone(x, ref, much):
    """moves the balance of low, middle and high towards the original's, as far as `much` (0..1)"""
    e = np.geomspace(30, 16000, 19); f, A = welch(ref.mean(1), SR, nperseg=16384); _, B = welch(x.mean(1), SR, nperseg=16384)
    p = lambda Z: np.array([Z[(f >= a) & (f < b)].sum() for a, b in zip(e[:-1], e[1:])]); a, b = p(A), p(B); d = 10*np.log10((a/a.sum())/(b/b.sum())); d = np.convolve(np.pad(d, 1, 'edge'), [.25, .5, .25], 'valid'); d = np.clip(d*much, -8, 9)
    g = np.geomspace(20, 23000, 200); fir = firwin2(4097, np.concatenate([[0], g/(SR/2), [1]]), 10**(np.interp(np.log(np.concatenate([[20], g, [23000]])), np.log(np.sqrt(e[:-1]*e[1:])), d)/20))
    return np.column_stack([oaconvolve(x[:, c], fir, 'same') for c in (0, 1)])
def finish(x, ref, name, follow=.6, much=.6):
    """follows the original's loudness from part to part a little, limits, writes a wav"""
    import soundfile as sf
    n = len(ref); x = tone(tone(x[:n], ref, much), ref, much*.6); w = int(SR*3.93); k = np.hanning(w); k /= k.sum()
    lev = lambda y: np.sqrt(np.maximum(oaconvolve((filt(y, 100)**2).mean(1), k, 'same'), 1e-9))
    a, b = lev(ref), lev(x); g = np.clip((a/np.maximum(b, b.max()*.02))/(np.median(a[SR*40:SR*340]/b[SR*40:SR*340])), .2, 3)**follow; x = x*g[:, None]
    x = x/np.sqrt((filt(x, 100)**2).mean())*np.sqrt((filt(ref, 100)**2).mean())
    p = np.abs(x).max(1); h = 480; q = p[:len(p)//h*h].reshape(-1, h).max(1); q = np.maximum.reduce([np.roll(q, s) for s in range(-2, 3)]); lim = np.minimum(1, .84/np.maximum(q, 1e-6)); lim = np.convolve(np.pad(lim, 4, 'edge'), np.hanning(11)[1:-1]/np.hanning(11)[1:-1].sum(), 'valid'); x = x*np.interp(np.arange(n), np.arange(len(lim))*h+h/2, lim)[:, None]
    x = np.tanh(x*1.0) if np.abs(x).max() > .98 else x; sf.write(name, x.astype(np.float32), SR, subtype='FLOAT'); print(name, 'peak', round(float(np.abs(x).max()), 2), 'limiter down to', round(float(lim.min()), 2), 'gain', round(float(g.min()), 2), round(float(g.max()), 2))
