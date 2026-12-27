"""Exercise the actual embedded research reader in a fresh headless Chromium profile.

No API, external network, user profile, signed-in browser or test-only DOM reader.
Requires local Chromium, Edge or Chrome. Use --browser to choose the executable.
This tests the DOM boundary only; HellyResearchNative.py additionally covers the app workflow.
"""
import argparse
import html
import json
import os
import re
import shutil
import subprocess
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

root = Path(__file__).resolve().parents[1]
cpp = (root / "src/helly/Page.cpp").read_text(encoding="utf-8").partition("// Dedicated public YouTube")[0]
parts = re.findall(r'LR"JS\((.*?)\)JS"', cpp, flags=re.S)
assert parts and parts[0].startswith("((cmd)=>{") and parts[-1].endswith("})(")
reader = "".join(parts)

def cases():
    normal = "<article><h1>Polar survey</h1><p>Ships measured <em>ice depth</em> again.</p></article>"
    content = (
        "<article><h1>Field survey</h1><dl><dt>Instrument</dt><dd>Spectrometer</dd></dl>"
        "<div style='margin-top:1200px'>Surveyors measured the offshore glacier thickness in spring.</div>"
        "<table><tr><th>Baseline</th><td>32 metres</td></tr></table>"
        "<p>Before <span hidden>HIDDEN_CANARY</span> after.</p>"
        "<div style='height:5px;overflow:hidden'><div style='padding-top:100px'>CLIPPED_CANARY</div></div>"
        "<details><summary>Appendix</summary><p>COLLAPSED_CANARY</p></details>"
        "<p style='position:absolute;left:-9000px'>OFFCANVAS_CANARY</p>"
        "<div style='opacity:.2'><p style='opacity:.2'>TRANSPARENT_CANARY</p></div>"
        "<section class='Comments'><p>COMMENT_CANARY</p></section>"
        "<p>PRIVATE_CANARY demo@example.org</p><p><button>BUTTON_CANARY</button>Valid after button.</p></article>"
    )
    # mode, declared identity, markup, expected outcome/markers
    return [
        ("classic", "canonical", "<main>" + content + "</main>", ("Spectrometer", "offshore glacier", "Baseline 32 metres", "Before after.", "Valid after button.")),
        ("og-markup", "og", "<div itemprop='articleBody'><h2>Publication</h2><p>OPEN_GRAPH_BODY is public.</p></div>", ("OPEN_GRAPH_BODY",)),
        ("headless-private", "canonical", "<main>" + normal + "<input type=password></main>", None),
        ("authenticated-shell", "canonical", "<header><button>My account</button></header><main>"+normal+"</main>", None),
        ("noindex", "canonical", "<meta name=robots content=noindex><main>"+normal+"</main>", None),
        ("conflicting-canonical", "conflict", "<main>"+normal+"</main>", None),
        ("unidentified", "absent", "<main>"+normal+"</main>", None),
        ("generic-dialog", "canonical", "<main>"+normal+"</main><dialog open><p>Members only</p></dialog>", "blocked"),
        ("changed-url", "canonical", "<main>"+normal+"</main>", None),
    ]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--browser")
    options = parser.parse_args()
    candidates = [options.browser or "", shutil.which("chromium") or "", shutil.which("google-chrome") or ""]
    for base in ("ProgramFiles", "ProgramFiles(x86)"):
        candidates += [str(Path(os.environ.get(base, ".")) / suffix) for suffix in ("Microsoft/Edge/Application/msedge.exe", "Google/Chrome/Application/chrome.exe")]
    browser = next((str(Path(x).resolve()) for x in candidates if x and Path(x).is_file()), None)
    if not browser: raise SystemExit("No local Chromium executable; pass --browser.")
    all_cases = {x[0]: x for x in cases()}
    class Fixture(BaseHTTPRequestHandler):
        def log_message(self, *_): pass
        def do_GET(self):
            key = self.path.lstrip("/")
            if key not in all_cases:
                self.send_error(404);return
            _,identity,markup,_ = all_cases[key]
            origin=f"http://127.0.0.1:{self.server.server_port}"; url=origin+self.path
            canonical=f"<link rel=canonical href='{url}'>"
            og=f"<meta property='og:type' content=article><meta property='og:url' content='{url}'>"
            meta={"canonical":canonical,"og":og,"conflict":og+"<link rel=canonical href='/not-this-article'>","absent":""}[identity]
            cmd={"origin":origin,"fixture":False,"developer":False,"broadPublic":True,"researchRead":True,"researchUrl":url if key!="changed-url" else origin+"/other"}
            source=reader+json.dumps(cmd)+")"
            document=("<!doctype html><meta charset=utf-8><meta name=description content='Public field report'>"+meta+
                "<style>body{font:16px/1.6 Arial}td,th{padding:8px}header,main{display:block}</style>"+
                markup+"<script>addEventListener('load',()=>{let v;try{v="+source+
                "}catch(err){v={error:String(err)}};let pre=document.createElement('pre');pre.id='output';pre.textContent=JSON.stringify(v);document.body.replaceChildren(pre)})</script>")
            payload=document.encode()
            self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8");self.send_header("Content-Length",str(len(payload)));self.end_headers();self.wfile.write(payload)
    server=ThreadingHTTPServer(("127.0.0.1",0),Fixture);threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="helly-reader-profile-") as profile:
            for key, _, _, expected in all_cases.values():
                proc=subprocess.run([browser,"--headless=new","--disable-background-networking","--disable-component-update","--disable-sync",
                    "--no-first-run","--no-default-browser-check","--disable-extensions","--disable-default-apps",
                    "--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1","--user-data-dir="+profile,"--dump-dom",
                    f"http://127.0.0.1:{server.server_port}/{key}"],capture_output=True,timeout=30)
                doc=proc.stdout.decode(errors="replace")
                found=re.search(r'<pre id="output">(.*?)</pre>',doc,re.S)
                assert found,(key,"reader did not finish",proc.returncode,proc.stderr[-300:])
                value=json.loads(html.unescape(found.group(1)))
                if expected is None: assert value is False,(key,value)
                elif expected=="blocked": assert value.get("researchConsentBlocked") and "researchExcerpt" not in value,(key,value)
                else:
                    text=value.get("researchExcerpt","") if isinstance(value,dict) else ""
                    assert all(s in text for s in expected),(key,text)
                    assert "CANARY" not in text and len(text)<=8000,(key,text)
                    assert value["elements"]==[] and value["publicLinks"]==[] and not value["text"],(key,value)
                print("PASS "+key,flush=True)
    finally:
        server.shutdown();server.server_close()

if __name__=="__main__":main()
