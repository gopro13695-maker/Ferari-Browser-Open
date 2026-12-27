"""Record the actual GlassLab menus. The only website is our bundled fixture."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile
import uuid

project = Path(__file__).resolve().parents[1]
encoder = shutil.which('ffmpeg') or next((project/'out/video/imageio_ffmpeg/binaries').glob('ffmpeg*.exe'))
key = uuid.uuid4().hex
base = Path(tempfile.gettempdir()) / ('GLASS-Suite-' + key)
(base/'site').mkdir(parents=True)
shutil.copyfile(project / 'tests/sky.html', base / 'site/sky.html')
binary = project/'out'/'release'/'GlassLab.exe'
shot = project/'out'/'reel'/'GlassLab.exe'
shot.parent.mkdir(parents=True,exist_ok=True)
shutil.copyfile(binary,shot)
output = project/'results'/'GLASS-Gesture.mp4'
tmp = base / output.name
print(f'local replay {base}', flush=True)
with subprocess.Popen([shot,'--clip','0','0',key],cwd=shot.parent,stdout=subprocess.PIPE) as app:
    cmd = [encoder,'-nostdin','-loglevel','error','-y','-f','rawvideo','-video_size','1280x1400',
           '-pixel_format','bgra','-framerate','60','-i','pipe:0','-an','-c:v','libx264','-preset','superfast',
           '-crf','15','-threads','3','-movflags','+faststart','-pix_fmt','yuv420p',
           '-metadata','title=GLASS | One-button tab menus',tmp]
    code = subprocess.call(cmd,stdin=app.stdout)
    app.stdout.close()
    status = app.wait(timeout=60)
report=(base/'clip.log').read_text(encoding="utf-8")
report+=f"exit={status} encoder={code} binary_sha256={hashlib.sha256(shot.read_bytes()).hexdigest()}\n"
if (base/'fault.txt').exists():
    report+=(base/'fault.txt').read_text(encoding="utf-8",errors="replace")
print(report,flush=True)
(project/'results'/'clip.log').write_text(report,encoding="utf-8")
shutil.copytree(base / 'screens',project/'results'/'gesture',dirs_exist_ok=True)
if status or code or "PASS clip" not in report or "frames=1200" not in report:
    raise SystemExit("Capture failed")
subprocess.run([encoder,'-nostdin','-loglevel','error','-xerror','-threads','2','-i',tmp,'-f','null','-'],check=True)
shutil.copyfile(tmp,output)
print(output, output.stat().st_size, flush=True)
