#!/usr/bin/env python3
"""Convert the original intro (pw.avi, Intel Indeo 5 + GSM audio) into the engine's PWV1 format.

Requires ffmpeg on PATH (only for this one-time conversion).
usage: python3 make_intro.py path/to/pw.avi path/to/data/intro.pwv

PWV1 layout:
  'PWV1', u32 width, u32 height, u32 fps, u32 frames, u32 audioRate
  u32 n, zlib(mono s16 PCM)
  per frame: u32 n, u8 key, zlib(planes)   planes = Y(w*h) U(w/4*h/4) V(w/4*h/4), 7-bit (value>>1);
             non-key frames store the byte-wise difference to the previous frame.
"""
import subprocess, sys, struct, zlib

def main(src, dst):
    w, h, fps = 320, 240, 15
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', src, '-f', 'rawvideo', '-pix_fmt', 'yuv410p', '-'],
                         capture_output=True, check=True).stdout
    pcm = subprocess.run(['ffmpeg', '-v', 'error', '-i', src, '-vn', '-ac', '1', '-ar', '22050', '-f', 's16le', '-'],
                         capture_output=True, check=True).stdout
    fs = w * h + 2 * (w // 4) * (h // 4)
    n = len(raw) // fs
    out = bytearray(b'PWV1' + struct.pack('<5I', w, h, fps, n, 22050))
    a = zlib.compress(pcm, 9)
    out += struct.pack('<I', len(a)) + a
    prev = bytes(fs)
    for i in range(n):
        f = bytes(b >> 1 for b in raw[i * fs:(i + 1) * fs])
        key = (i % 60 == 0)
        payload = f if key else bytes((x - y) & 0xff for x, y in zip(f, prev))
        z = zlib.compress(payload, 9)
        out += struct.pack('<I', len(z) + 1) + bytes([1 if key else 0]) + z
        prev = f
        if i % 100 == 0:
            print(f'{i}/{n}', file=sys.stderr)
    open(dst, 'wb').write(out)
    print(f'wrote {dst}: {n} frames, {len(out) / 1e6:.1f} MB')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
