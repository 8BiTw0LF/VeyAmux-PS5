#!/usr/bin/env python3
"""What the made-up PC plays: media.py FOLDER. Pictures of 1280 x 720 at 60 a second as an encoder for games makes them, each with its number, and
sound in Opus packets of 5 ms: a beep every second, or (wide) one speaker after the other."""
import ctypes, ctypes.util, pathlib, struct, subprocess, sys
import numpy as np
d = pathlib.Path(sys.argv[1]); d.mkdir(parents=True, exist_ok=True); W, H, N = 1280, 720, 480
def unit(data, key): return struct.pack('<IB', len(data), key) + data
raw = bytearray(); grain = np.random.default_rng(1).integers(40, 100, (240, W + 64), np.uint8)
for n in range(N):
    f = np.full((H * 3 // 2, W), 60, np.uint8); f[H:] = 128; f[100 + n % 300:200 + n % 300, (n * 5) % (W - 200):(n * 5) % (W - 200) + 200] = 200
    f[420:660] = grain[:, n * 7 % 64:n * 7 % 64 + W]
    for i in range(12): f[:64, W * i // 12:W * (i + 1) // 12] = 220 if n >> i & 1 else 30
    raw += f.tobytes()
for name, codec, marks in (('h264', ['libx264', '-preset', 'veryfast', '-tune', 'zerolatency', '-x264-params', 'aud=1:repeat-headers=1:keyint=120:min-keyint=120:scenecut=0:sliced-threads=0:slices=1'], (5,)), ('hevc', ['libx265', '-preset', 'ultrafast', '-tune', 'zerolatency', '-x265-params', 'log-level=none:info=0:aud=1:repeat-headers=1:keyint=120:min-keyint=120:scenecut=0:bframes=0'], (19, 20))):
    s = subprocess.run(['ffmpeg', '-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'yuv420p', '-s', f'{W}x{H}', '-r', '60', '-i', '-', '-c:v'] + codec + ['-b:v', '15M', '-f', name, '-'], input=bytes(raw), stdout=subprocess.PIPE, check=True).stdout
    aud = b'\0\0\0\1\x09' if name == 'h264' else b'\0\0\0\1\x46'; parts = [aud + p for p in s.split(aud) if p]; assert len(parts) == N, (name, len(parts))
    def key(p): return any((p[i + 3] & 31 if name == 'h264' else p[i + 3] >> 1 & 63) in marks for i in range(len(p) - 4) if p[i] == 0 and p[i + 1] == 0 and p[i + 2] == 1) if len(p) < 3000000 else False
    if name == 'hevc': parts = [p[p.index(b'\0\0\1', 5) - (p[p.index(b'\0\0\1', 5) - 1] == 0):] for p in parts]      # (no encoder for games marks where a picture begins)
    (d / (name + '.units')).write_bytes(b''.join(unit(p, i % 120 == 0) for i, p in enumerate(parts))); assert key(parts[0]) and not key(parts[1])
o = ctypes.CDLL(ctypes.util.find_library('opus') or 'libopus.so.0'); o.opus_multistream_encoder_create.restype = ctypes.c_void_p; t = np.arange(8 * 48000) / 48000
for name, ch, streams, coupled in (('two', 2, 1, 1), ('wide', 8, 5, 3)):
    if ch == 2: s = np.repeat((np.sin(t * 2 * np.pi * 880) * .6 * (t % 1 < .1))[:, None], 2, 1)
    else: s = np.stack([np.sin(t * 2 * np.pi * (50 if k == 3 else 600)) * .5 * ((t >= k + .05) & (t < k + .9)) for k in range(8)], 1)
    pcm = (s * 32767).astype('<i2').copy(order='C'); e = ctypes.c_int(); enc = ctypes.c_void_p(o.opus_multistream_encoder_create(48000, ch, streams, coupled, bytes(range(ch)), 2051, ctypes.byref(e))); assert e.value == 0; o.opus_multistream_encoder_ctl(enc, 4002, ctypes.c_int(96000 * ch)); out = b''
    for i in range(0, len(pcm), 240): b = ctypes.create_string_buffer(1400); n = o.opus_multistream_encode(enc, pcm[i:i + 240].ctypes.data_as(ctypes.c_void_p), 240, b, 1400); assert n > 0; out += unit(b.raw[:n], 0)
    (d / (name + '.units')).write_bytes(out)
