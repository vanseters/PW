#!/usr/bin/env python3
"""Convert the original intro (pw.avi, Intel Indeo 5 + GSM audio) into the engine's PWV1 format.

Requires ffmpeg on PATH (only for this one-time conversion).

usage:
  python3 make_intro.py                          # find the game's imported data folder automatically
  python3 make_intro.py <data folder>            # read <data folder>/pw.avi, write <data folder>/intro.pwv
  python3 make_intro.py <pw.avi> <intro.pwv>

PWV1 layout:
  'PWV1', u32 width, u32 height, u32 fps, u32 frames, u32 audioRate
  u32 n, zlib(mono s16 PCM)
  per frame: u32 n, u8 key, zlib(planes)   planes = Y(w*h) U(w/4*h/4) V(w/4*h/4), 7-bit (value>>1);
             non-key frames store the byte-wise difference to the previous frame.
"""
import os, shutil, subprocess, sys, struct, zlib

def default_data_dir():
    """The folder the game imports the CD into (SDL_GetPrefPath("InterActive Vision", "Pacific Warriors") + "data")."""
    home = os.path.expanduser('~')
    if sys.platform == 'darwin':
        base = os.path.join(home, 'Library', 'Application Support')
    elif os.name == 'nt':
        base = os.environ.get('APPDATA', os.path.join(home, 'AppData', 'Roaming'))
    else:
        base = os.environ.get('XDG_DATA_HOME', os.path.join(home, '.local', 'share'))
    return os.path.join(base, 'InterActive Vision', 'Pacific Warriors', 'data')

def find_avi(folder):
    for name in os.listdir(folder):
        if name.lower() == 'pw.avi':
            return os.path.join(folder, name)
    return None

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
    args = sys.argv[1:]
    if len(args) == 2:
        src, dst = args
    elif len(args) <= 1:
        folder = args[0] if args else default_data_dir()
        if not os.path.isdir(folder):
            sys.exit(f"Can't find the game's data folder:\n  {folder}\n"
                     "Launch Pacific Warriors once and import your CD first, or pass the data folder as an argument.")
        src = find_avi(folder)
        if not src:
            sys.exit(f"pw.avi isn't in {folder}. Import your CD in the game first.")
        dst = os.path.join(folder, 'intro.pwv')
    else:
        sys.exit(__doc__)
    if not shutil.which('ffmpeg'):
        sys.exit("ffmpeg wasn't found. Install it from https://ffmpeg.org/download.html "
                 "(Mac with Homebrew: brew install ffmpeg), then run this again.")
    print(f'Converting {src} ...')
    main(src, dst)
    print('Done. The intro will play the next time you start the game.')
