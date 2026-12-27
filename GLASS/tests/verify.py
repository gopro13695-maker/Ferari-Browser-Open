"""Run GlassLab's isolated WebView2 integration checks. No GUI driving."""
import argparse
import hashlib
import pathlib
import tempfile
import subprocess
import uuid
import json
import sys
import time
import shutil
from fixtures import serve

project = pathlib.Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("suites", nargs="*", default=["local", "features", "transfers", "privacy", "crash", "restart"])
parser.add_argument("--config", choices=["release", "debug", "candidate"], default="release")
parser.add_argument("--snapshot", choices=["timing","stability"])
args = parser.parse_args()
binary = project / "out" / args.config / "GlassLab.exe"
if args.snapshot:
    target=project/"out"/args.snapshot/"GlassLab.exe"
    target.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(binary,target)
    binary=target
reports = project / "results" / "integration" / args.config
reports.mkdir(exist_ok=True, parents=True)
key = uuid.uuid4().hex
base = pathlib.Path(tempfile.gettempdir()) / ("GLASS-Suite-" + key)
fingerprint = hashlib.sha256(binary.read_bytes()).hexdigest()
print("suite:", key, fingerprint, flush=True)

def witnesses(mode):
    phrase = 'violet' + key[:20]
    needles = [version.encode(enc) for version in (phrase,phrase.upper()) for enc in ('utf-8','utf-16le')]
    private = base / 'Profile' / 'Private'
    if mode != 'crash' and list(private.iterdir()):
        raise RuntimeError('transient directory did not retire')
    inspected = 0
    for path in base.rglob('*'):
        if private in path.parents or path.is_dir() or path.is_symlink() or path.is_junction():
            continue
        inspected += 1
        with path.open('rb') as f:
            tail = b''
            while part:=f.read(262144):
                data = tail + part
                if any(term in data for term in needles):
                    raise RuntimeError("private witness found in durable files")
                tail = data[-128:]
    if inspected < 5:
        raise RuntimeError("missing durable files")
    return f'checked {inspected} durable files and diagnostics, no literal private witness (UTF-8/16 LE)\n'

def launch_check():
    # Keep only counts and boolean verdicts from engine processes with our own ephemeral profile.
    script = r"""
    $rows=@(Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" |
        Where-Object { $_.CommandLine -and $_.CommandLine.Contains('GLASS-Suite-KEY') })
    $bad=@($rows | Where-Object { $_.CommandLine -match '--(no-sandbox|ignore-certificate-errors|disable-web-security|disable-site-isolation-trials|remote-debugging-port|disable-sandbox)(\s|=|$)' })
    $r=@($rows | Where-Object { $_.CommandLine -match '--type=renderer' })
    @{ engine=$rows.Count;renderers=$r.Count;unsupported=$bad.Count } | ConvertTo-Json -Compress
    """.replace('KEY', key)
    out = subprocess.check_output(['pwsh', '-NoProfile', '-NonInteractive', '-Command', script],
                                  creationflags=subprocess.CREATE_NO_WINDOW, timeout=16)
    return json.loads(out)

def run(mode, ports):
    if mode not in ("local", "public", "features", "transfers", "privacy", "crash", "restart", "render", "races","yandex","drag","interface","frames","gesture","lenses"):
        raise ValueError(mode)
    path = base / (mode + ".log")
    p = subprocess.Popen([str(binary), "--"+mode, *map(str,ports), key], cwd=binary.parent)
    sample = None
    if mode == "local":
        start = time.monotonic()
        while p.poll() is None and time.monotonic()-start<25:
            if (base / "pids.tsv").exists():
                sample = launch_check()
                break
            time.sleep(.06)
    result = p.wait(timeout=420 if mode=="frames" else 200)
    log = path.read_text(encoding="utf-8") if path.exists() else ""
    if (base/'fault.txt').exists():
        log += (base/'fault.txt').read_text(encoding="utf-8",errors="replace")
    if mode in ('privacy','crash','restart') and "PASS " + mode in log:
        for i in range(50):
            try:
                log += witnesses(mode)
                break
            except PermissionError:
                if i==49:
                    raise
                time.sleep(.2)
    if sample is not None:
        log += "engine switches " + json.dumps(sample) + "\n"
    log += f"exit={result} binary_sha256={fingerprint}\n"
    print(log, flush=True)
    (reports / (mode+".log")).write_text(log, encoding="utf-8")
    if mode=="local" and (not sample or not sample["renderers"] or sample["unsupported"]):
        raise SystemExit("Engine switch verification failed")
    if result != (73 if mode=="crash" else 0) or ("PASS " + mode) not in log:
        raise SystemExit(mode + " did not complete successfully")

with serve() as ports:
    sequence = list(dict.fromkeys(args.suites))
    if "public" in sequence or "render" in sequence or "yandex" in sequence:
        sequence = ["local"] + [s for s in sequence if s!="local"]
    for s in sequence:
        if s not in ("crash","restart"):
            key = uuid.uuid4().hex
            base = pathlib.Path(tempfile.gettempdir()) / ("GLASS-Suite-" + key)
            print("test:", s, key, flush=True)
        run(s, ports)
        if s=="render":
            shutil.copytree(base / "screens", project / "results" / "screens", dirs_exist_ok=True)
        if s=="interface":
            shutil.copytree(base / "screens", project / "results" / "interface", dirs_exist_ok=True)
        if s=="lenses":
            shutil.copytree(base / "screens", project / "results" / "controls", dirs_exist_ok=True)
        if s=="frames":
            shutil.copyfile(base/"frames.csv",reports/"frames.csv")
            subprocess.run([sys.executable,str(project/'tools'/'frames.py'),str(reports/'frames.csv')],check=True)
        if s=="drag":
            import statistics, csv
            shutil.copyfile(base/"drag.csv",reports/"drag.csv")
            data = list(csv.DictReader((base/"drag.csv").open()))
            for name in sorted({(x['scale'],x['control']) for x in data}):
                samples=sorted(float(x['host_ms']) for x in data if (x['scale'],x['control'])==name)
                print(name,len(samples),'median %.3f ms, P95 %.3f ms'%(statistics.median(samples),samples[int(.95*len(samples))]))
