from pathlib import Path
import subprocess
import sys
import shutil

root = Path(__file__).resolve().parent.parent
bindir = root / 'out' / 'release'
encoder = shutil.which('ffmpeg') or next((root / 'out' / 'video' / 'imageio_ffmpeg' / 'binaries').glob('ffmpeg*.exe'))
menus = '--menus' in sys.argv
name, size, frames = ('Menus.mp4','864x1260',450) if menus else ('Motion.mp4','1180x380',540)
with subprocess.Popen([bindir / 'GlassVisualTests.exe', '--menus' if menus else '--motion'], cwd=bindir, stdout=subprocess.PIPE) as render:
    cmd = [encoder, '-nostdin', '-loglevel', 'error', '-y', '-f', 'rawvideo', '-video_size', size,
           '-pixel_format', 'bgra', '-framerate', '60', '-i', 'pipe:0', '-c:v', 'libx264', '-crf', '15',
           '-threads', '3', '-movflags', '+faststart', '-pix_fmt', 'yuv420p', root / 'results' / name]
    subprocess.run(cmd, check=True, stdin=render.stdout)
    if render.wait():
        sys.exit('Native render failed')
print(f"{name}, {frames} frames of GLASS, 60 frames/s")
