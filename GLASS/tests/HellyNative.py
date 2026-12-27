"""Isolated native Helly integration suite; no credentials or external API."""
from pathlib import Path
import json, subprocess, tempfile, threading, uuid, shutil
from http.server import ThreadingHTTPServer
from helly_loopback import Handler, state

project=Path(__file__).resolve().parents[1]
server=ThreadingHTTPServer(("127.0.0.1",0),Handler)
worker=threading.Thread(target=server.serve_forever,daemon=True)
worker.start()
key=uuid.uuid4().hex
home=Path(tempfile.gettempdir())/("GLASS-Suite-"+key)
bin=project/"out"/"release"/"GlassLab.exe"
out=project/"out"/"helly-native-qa"
out.mkdir(exist_ok=True)
try:
    proc=subprocess.Popen([str(bin),"--helly",str(server.server_port),"0",key],cwd=bin.parent)
    try: rc=proc.wait(timeout=190)
    except subprocess.TimeoutExpired:
        proc.terminate();proc.wait(timeout=10);rc=-1
    log=(home/"helly.log").read_text(encoding="utf-8",errors="replace") if (home/"helly.log").exists() else "No log"
    if (home/"fault.txt").exists(): log+="\n"+(home/"fault.txt").read_text(encoding="utf-8",errors="replace")
    log+=f"\nExit {rc}; fixture state: "+json.dumps(state)+"\n"
    print(log,flush=True)
    (out/"helly.log").write_text(log,encoding="utf-8")
    if (home/"screens").exists(): shutil.copytree(home/"screens",out/"screens",dirs_exist_ok=True)
    assert rc==0 and "PASS helly" in log and state["requests"]>=20 and state["context_requests"]>=3 and not state["context_leaked_secret"] and state["auto_chain_context"] and not state["auto_unrelated_context"] and not state["auto_sensitive_context"], "Native integration test failed"
finally:
    server.shutdown();server.server_close()
