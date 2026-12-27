"""Hermetic native Helly chrome and mixed-task regression suite."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import threading
import uuid
from http.server import ThreadingHTTPServer
from helly_loopback import Handler, state

project = Path(__file__).resolve().parents[1]
server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
threading.Thread(target=server.serve_forever, daemon=True).start()
key = uuid.uuid4().hex
home = Path(tempfile.gettempdir()) / ("GLASS-Suite-" + key)
exe = project / "out" / "release" / "GlassLab.exe"
out = project / "out" / "helly-chrome-native-qa"
out.mkdir(exist_ok=True)
env = dict(os.environ, FERARI_HELLY_CHROME_TEST_ONLY="1")
try:
    proc = subprocess.Popen([str(exe), "--helly", str(server.server_port), "0", key], cwd=exe.parent, env=env)
    try:
        rc = proc.wait(timeout=170)
    except subprocess.TimeoutExpired:
        proc.terminate()
        proc.wait(timeout=10)
        rc = -1
    log = home / "helly.log"
    report = log.read_text(encoding="utf-8", errors="replace") if log.exists() else "No native log"
    report += f"\nExit {rc}; model requests: {state.get('requests', 0)}\n"
    print(report, flush=True)
    (out / "helly.log").write_text(report, encoding="utf-8")
    if (home / "screens").exists():
        shutil.copytree(home / "screens", out / "screens", dirs_exist_ok=True)
    assert rc == 0 and "PASS helly" in report and state.get("requests", 0) == 0, "Native chrome suite failed"
finally:
    server.shutdown()
    server.server_close()
