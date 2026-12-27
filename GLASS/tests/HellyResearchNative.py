"""Hermetic HTTPS search, cookie refusal, article extraction and answer-only regression."""
from pathlib import Path
import os, subprocess, tempfile, threading, uuid
from http.server import ThreadingHTTPServer
from helly_loopback import Handler, state

project=Path(__file__).resolve().parents[1]
server=ThreadingHTTPServer(("127.0.0.1",0),Handler)
threading.Thread(target=server.serve_forever,daemon=True).start()
key=uuid.uuid4().hex
home=Path(tempfile.gettempdir())/("GLASS-Suite-"+key)
exe=project/"out"/"release"/"GlassLab.exe"
try:
    proc=subprocess.Popen([str(exe),"--helly",str(server.server_port),"0",key],cwd=exe.parent,
                          env=dict(os.environ,FERARI_HELLY_CONTEXT_TEST_ONLY="1"))
    try: rc=proc.wait(timeout=110)
    except subprocess.TimeoutExpired: proc.terminate();proc.wait(timeout=10);rc=-1
    log=(home/"helly.log")
    report=log.read_text(encoding="utf-8",errors="replace") if log.exists() else "No native log"
    print(report,flush=True)
    assert rc==0 and "PASS helly" in report and state.get("research_synthesis_verified"), "Research synthesis regression failed"
finally:
    server.shutdown();server.server_close()
