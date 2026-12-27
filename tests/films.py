#!/usr/bin/env python3
"""Films for tests/player_test.cpp: films.py FOLDER. Needs the ffmpeg program. Every picture carries its number; a beep at 2, 5 and 8 s."""
import subprocess, sys, pathlib
import numpy as np
d = pathlib.Path(sys.argv[1]); d.mkdir(parents=True, exist_ok=True); W, H = 960, 544
(d/'text.srt').write_text('1\n00:00:03,000 --> 00:00:04,000\n<i>Hej</i>, verden\nto linjer\n\n2\n00:00:06,000 --> 00:00:07,000\nslut\n')
def beep(first): t = np.arange(480000) / 48000; s = np.sin(t * 2 * np.pi * 880) * sum(((t >= first + 3 * i) & (t < first + 3 * i + .1)) for i in range(3)) * .6; return (np.repeat(s[:, None], 2, 1) * 32767).astype('<i2').tobytes()
(d/'a.raw').write_bytes(beep(2)); (d/'b.raw').write_bytes(beep(3))
for name, rate, video in (('h264.mkv', '24000/1001', 'libx264 -preset veryfast -bf 3 -g 100 -pix_fmt yuv420p'), ('hevc10.mkv', '30', 'libx265 -preset ultrafast -x265-params log-level=none:bframes=3 -pix_fmt yuv420p10le'), ('av1.mp4', '25', 'libsvtav1 -preset 12 -g 100 -pix_fmt yuv420p10le')):
    r = eval(rate); two = name == 'h264.mkv'
    cmd = ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'gray', '-s', f'{W}x{H}', '-r', rate, '-i', '-', '-f', 's16le', '-ar', '48000', '-ac', '2', '-i', d/'a.raw']
    if two: cmd += ['-f', 's16le', '-ar', '48000', '-ac', '2', '-i', d/'b.raw', '-i', d/'text.srt', '-map', '0', '-map', '1', '-map', '2', '-map', '3', '-metadata:s:a:0', 'language=eng', '-metadata:s:a:1', 'language=dan', '-metadata:s:s:0', 'language=dan', '-c:s', 'srt']
    p = subprocess.Popen(cmd + ['-c:v'] + video.split() + ['-c:a', 'ac3' if two else 'aac', d/name], stdin=subprocess.PIPE)
    for n in range(round(10 * r)):
        f = np.full((H, W), 60, np.uint8); f[100 + n % 300:200 + n % 300, (n * 5) % (W - 200):(n * 5) % (W - 200) + 200] = 200
        for i in range(12): f[:64, W * i // 12:W * (i + 1) // 12] = 220 if n >> i & 1 else 30
        p.stdin.write(f.tobytes())
    p.stdin.close(); assert p.wait() == 0, name
