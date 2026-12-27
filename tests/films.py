#!/usr/bin/env python3
"""Films for tests/player_test.cpp: films.py FOLDER. Needs the ffmpeg program. Every picture carries its number; a beep at 2, 5 and 8 s."""
import subprocess, sys, pathlib
import numpy as np
d = pathlib.Path(sys.argv[1]); d.mkdir(parents=True, exist_ok=True); W, H = 960, 544
(d/'text.srt').write_text('1\n00:00:03,000 --> 00:00:04,000\n<i>Hej</i>, verden\nto linjer\n\n2\n00:00:06,000 --> 00:00:07,000\nslut\n')
def beep(first): t = np.arange(480000) / 48000; s = np.sin(t * 2 * np.pi * 880) * sum(((t >= first + 3 * i) & (t < first + 3 * i + .1)) for i in range(3)) * .6; return (np.repeat(s[:, None], 2, 1) * 32767).astype('<i2').tobytes()
(d/'a.raw').write_bytes(beep(2)); (d/'b.raw').write_bytes(beep(3))
for name, rate, video in (('h264.mkv', '24000/1001', 'libx264 -preset veryfast -bf 3 -g 100 -pix_fmt yuv420p'), ('hevc10.mkv', '30', 'libx265 -preset ultrafast -x265-params log-level=none:bframes=3:keyint=60 -pix_fmt yuv420p10le'), ('av1.mp4', '25', 'libsvtav1 -preset 12 -g 100 -pix_fmt yuv420p10le'),
                          ('h264.ts', '25', 'libx264 -preset veryfast -bf 3 -g 50 -pix_fmt yuv420p'), ('open.mkv', '24', 'libx265 -preset ultrafast -x265-params log-level=none:bframes=4:open-gop=1:keyint=48:repeat-headers=1 -pix_fmt yuv420p'),
                          ('vp9.webm', '30', 'libvpx-vp9 -deadline good -cpu-used 5 -auto-alt-ref 1 -lag-in-frames 25 -b:v 600k -g 60 -pix_fmt yuv420p')):
    r = eval(rate); two = name == 'h264.mkv'
    cmd = ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'gray', '-s', f'{W}x{H}', '-r', rate, '-i', '-', '-f', 's16le', '-ar', '48000', '-ac', '2', '-i', d/'a.raw']
    if two: cmd += ['-f', 's16le', '-ar', '48000', '-ac', '2', '-i', d/'b.raw', '-i', d/'text.srt', '-map', '0', '-map', '1', '-map', '2', '-map', '3', '-metadata:s:a:0', 'language=eng', '-metadata:s:a:1', 'language=dan', '-metadata:s:s:0', 'language=dan', '-c:s', 'srt']
    p = subprocess.Popen(cmd + ['-c:v'] + video.split() + ['-c:a', 'ac3' if two else 'libopus' if name.endswith('webm') else 'aac', d/name], stdin=subprocess.PIPE)
    for n in range(round(10 * r)):
        f = np.full((H, W), 60, np.uint8); f[100 + n % 300:200 + n % 300, (n * 5) % (W - 200):(n * 5) % (W - 200) + 200] = 200
        for i in range(12): f[:64, W * i // 12:W * (i + 1) // 12] = 220 if n >> i & 1 else 30
        p.stdin.write(f.tobytes())
    p.stdin.close(); assert p.wait() == 0, name
    if name == 'vp9.webm':                             # twice, as YouTube does it: only then has it pictures that are never shown, which others are made from
        (d/name).rename(d/'once.webm'); two = ['ffmpeg', '-v', 'error', '-y', '-i', d/'once.webm', '-c:v'] + video.split() + ['-passlogfile', d/'pass', '-pass']
        subprocess.run(two + ['1', '-an', '-f', 'null', '-'], check=True); subprocess.run(two + ['2', '-c:a', 'copy', d/name], check=True); (d/'once.webm').unlink(); [x.unlink() for x in d.glob('pass*')]
# older and rarer kinds, some with colours the graphics chip is not given as they are
for name, how in (('rle.mov', '-c:v qtrle -pix_fmt rgb24 -c:a pcm_s16le'), ('prores.mov', '-c:v prores_ks -pix_fmt yuv422p10le -c:a pcm_s24le'), ('grey.mkv', '-c:v ffv1 -pix_fmt gray -c:a flac'), ('old.wmv', '-c:v wmv2 -b:v 2M -c:a wmav2 -b:a 128k'), ('divx.avi', '-c:v mpeg4 -b:v 2M -c:a mp2 -b:a 192k'), ('packed.mov', '-c:v rawvideo -pix_fmt yuyv422 -c:a pcm_s16le')):
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', d/'h264.mkv', '-map', '0:v', '-map', '0:a:0', '-t', '4'] + how.split() + [d/name], check=True)
# surround: speaker number k (in FFmpeg's order) is the only one to be heard from second k to second k + .9
for name, layout, count, codec in (('wide.mkv', '7.1', 8, 'flac'), ('six.mkv', '5.1', 6, 'ac3')):
    t = np.arange(480000) / 48000; s = np.stack([np.sin(t * 2 * np.pi * (50 if k == 3 else 600)) * .5 * ((t >= k + .05) & (t < k + .9)) for k in range(count)], 1); (d/'s.raw').write_bytes((s * 32767).astype('<i2').tobytes())
    p = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'gray', '-s', f'{W}x{H}', '-r', '25', '-i', '-', '-f', 's16le', '-ar', '48000', '-ac', str(count), '-channel_layout', layout, '-i', d/'s.raw', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-c:a', codec, d/name], stdin=subprocess.PIPE)
    for n in range(250): p.stdin.write(np.full((H, W), 60, np.uint8).tobytes())
    p.stdin.close(); assert p.wait() == 0, name
(d/'s.raw').unlink()
