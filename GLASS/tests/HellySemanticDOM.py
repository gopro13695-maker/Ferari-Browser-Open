"""Run the compiled local DOM adapter in an isolated headless Chromium.

Only loopback synthetic markup. No real site, user profile, audio, key, or
network model is used. Usage: py tests/HellySemanticDOM.py GlassHellyTests.exe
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


CASES = r"""
const fixture=document.querySelector('main'), results=[];
function test(name,body){
  try {fixture.replaceChildren();body();results.push([name,true]);}
  catch(e){results.push([name,false,String(e)]);}
}
function eq(actual,expected){if(actual!==expected)throw Error(JSON.stringify({actual,expected}));}
function inspect(operation,label='',overrides={}){
  return run({url:location.href,operation,label,select:false,signature:'',...overrides});
}
function apply(operation,label,signature){return inspect(operation,label,{select:true,signature});}
function snapshot(extra={}){return pageRun({origin:location.origin,fixture:true,developer:false,broadPublic:false,researchRead:false,researchUrl:'',...extra});}
function clickControl(c){
  return snapshot({type:'click',text:'',index:c.number-1,role:c.role,label:c.label,signature:c.signature});
}
test('content link, not just navigation',()=>{
  fixture.innerHTML='<article><p><a href="/docs/start">Quick start</a></p></article>';
  eq(inspect('link','quick start').target,location.origin+'/docs/start');
  eq(inspect('section','quick start').state,'unavailable');
});
test('two renderings, same destination',()=>{
  fixture.innerHTML='<nav><a href="/guide">Guide</a></nav><p><a href="/guide">Guide</a></p>';
  eq(inspect('link','guide').target,location.origin+'/guide');
});
test('two destinations, no guess',()=>{
  fixture.innerHTML='<a href="/guide/a">Guide</a> <a href="/guide/b">Guide</a>';
  eq(inspect('link','guide').state,'unavailable');
});
test('prefer visible referenced accessible name',()=>{
  fixture.innerHTML='<span id="lab">Release notes</span> <a aria-labelledby="lab" href="/docs/notes">Notes</a>';
  eq(inspect('link','release notes').target,location.origin+'/docs/notes');
  eq(inspect('link','notes').state,'unavailable');
});
test('ignore hidden and private name references',()=>{
  fixture.innerHTML='<span id="hid" hidden>Hidden reference</span><a aria-labelledby="hid" href="/docs">Guide</a>';
  eq(inspect('link','hidden reference').state,'unavailable');
  eq(inspect('link','guide').state,'available');
  fixture.innerHTML='<span id="priv" data-private="true">Private reference</span><a aria-labelledby="priv" href="/docs">Guide</a>';
  eq(inspect('link','private reference').state,'unavailable');
});
test('out-of-view or occluded targets ignored',()=>{
  fixture.innerHTML='<a href="/docs" style="position:absolute;top:3000px">Guide</a>';
  eq(inspect('link','guide').state,'unavailable');
  fixture.innerHTML='<a href="/docs">Guide</a><div style="position:fixed;inset:0;background:white"></div>';
  eq(inspect('link','guide').state,'unavailable');
});
test('external, sensitive or mutating destination blocked',()=>{
  for(const target of ['https://example.invalid/guide','/account','/api/delete','/checkout','/guide?token=test',
      '/delete.html','/help/.html','/help//guide.html','/guide.html.zip','/logout.htm','/help/a%2Fb.htm','/guide.htm#login']){
    fixture.innerHTML='<a href="'+target+'">Guide</a>';
    eq(inspect('link','guide').state,'unavailable');
  }
  fixture.innerHTML='<form><a href="/docs">Guide</a></form>';
  eq(inspect('link','guide').state,'unavailable');
});
test('static documentation page extensions allowed, no arbitrary file types',()=>{
  fixture.innerHTML='<article><a href="/tutorial/manual.html">Manual</a><a href="/tutorial/old.HTM">Legacy</a></article>';
  eq(inspect('link','manual').target,location.origin+'/tutorial/manual.html');
  eq(inspect('link','legacy').target,location.origin+'/tutorial/old.HTM');
});
test('offscreen, rendered public heading; verify after actual scroll',()=>{
  fixture.innerHTML='<article><div style="height:1700px"></div><h2>Release notes</h2><p style="height:700px">Local notes</p></article>';
  window.scrollTo(0,0);const start=inspect('heading','release notes');eq(start.state,'available');
  eq(apply('heading','release notes','badc0ded'),false);eq(window.scrollY,0);
  eq(apply('heading','release notes',start.signature),true);eq(window.scrollY>0,true);
  const end=inspect('heading','release notes');eq(end.state,'desired');eq(end.identity,start.identity);
  eq(apply('heading','release notes',start.signature),false);window.scrollTo(0,0);
});
test('do not open hidden, private, duplicated, or clipped headings',()=>{
  for(const content of ['<details><summary>More</summary><h2>Specs</h2></details>',
      '<section aria-hidden="true"><h2>Specs</h2></section>','<h2 style="opacity:0">Specs</h2>',
      '<h2>Specs</h2><h2>Specs</h2>','<div data-private="true"><h2>Specs</h2></div>',
      '<section style="height:10px;overflow:hidden"><div style="height:2000px"></div><h2>Specs</h2></section>']){
    fixture.innerHTML='<article>'+content+'</article>';eq(inspect('heading','specs').state,'unavailable');
  }
});
test('do not use offscreen/transparent text to name a visible control',()=>{
  for(const style of ['position:absolute;top:4000px','opacity:0']){
    fixture.innerHTML='<span style="'+style+'" id="ref">Not rendered here</span><a href="/docs" aria-labelledby="ref">Guide</a>';
    eq(inspect('link','not rendered here').state,'unavailable');eq(inspect('link','guide').state,'available');
  }
});
test('stateful native disclosure without synthetic click',()=>{
  fixture.innerHTML='<details><summary>Характеристики</summary><p>Local text</p></details>';
  const details=fixture.firstElementChild,summary=details.firstElementChild;let clicks=0;
  summary.addEventListener('click',()=>++clicks);
  const a=inspect('expand','характеристики');eq(a.state,'available');
  eq(apply('expand','характеристики','badc0ded'),false);eq(details.open,false);
  eq(apply('expand','характеристики',a.signature),true);eq(details.open,true);
  const b=inspect('expand','характеристики');eq(b.state,'desired');eq(b.identity,a.identity);
  eq(apply('expand','характеристики',a.signature),false);
  const c=inspect('collapse','характеристики');eq(c.state,'available');
  eq(apply('collapse','характеристики',c.signature),true);
  eq(inspect('collapse','характеристики').state,'desired');eq(clicks,0);
});
test('disclosure selection bound to document, label and structure',()=>{
  fixture.innerHTML='<details><summary>Guide</summary>Fixture</details>';
  const a=inspect('expand','guide');eq(a.state,'available');
  fixture.prepend(document.createElement('div'));eq(apply('expand','guide',a.signature),false);
  eq(inspect('expand','guide',{url:location.href+'/elsewhere'}),false);
  fixture.querySelector('summary').textContent='Different';eq(apply('expand','guide',a.signature),false);
});
test('fake or ambiguous disclosure not pressed',()=>{
  fixture.innerHTML='<button aria-expanded="false">Guide</button>';
  eq(inspect('expand','guide').state,'unavailable');
  fixture.innerHTML='<details><summary>Guide</summary></details><details><summary>Guide</summary></details>';
  eq(inspect('expand','guide').state,'unavailable');
});
test('model-facing controls use a visible referenced name in their own public article',()=>{
  fixture.innerHTML='<article><span id="ref">Specification</span> <button aria-labelledby="ref" style="height:45px;width:60px"></button></article>';
  const snap=snapshot();const e=snap.elements.find(x=>x.label==='Specification');
  eq(e?.role,'button');eq(e?.autoScope,true);
});
test('foreign, covered and private label references cannot be exported as control labels',()=>{
  for(const content of [
    '<article><span id="ref">Reference sentinel</span></article><article><button aria-labelledby="ref"> </button></article>',
    '<article><span id="ref" style="position:absolute;top:4000px">Reference sentinel</span><button aria-labelledby="ref"> </button></article>',
    '<article><span id="ref" hidden>Reference sentinel</span><button aria-labelledby="ref"> </button></article>',
    '<article><span id="ref" data-private="true">Reference sentinel</span><button aria-labelledby="ref"> </button></article>',
    '<article><span id="ref">Reference sentinel</span><span id="ref">Other</span><button aria-labelledby="ref"> </button></article>',
  ]){
    fixture.innerHTML=content;const snap=snapshot();
    eq(snap.elements.some(x=>x.label==='Reference sentinel'),false);
  }
});
test('generic icon-only navigation is named without reading an input',()=>{
  fixture.innerHTML='<article><a href="/manual"><svg width="36" height="36" aria-label="Manual"><circle cx="16" cy="16" r="8"/></svg></a></article>';
  const e=snapshot().elements.find(x=>x.label==='Manual');eq(e?.role,'link');eq(e?.autoScope,true);
});
test('ordinary unfamiliar public link list includes only grounded icon labels',()=>{
  // The publicLinks pathway deliberately excludes HTTP even in test mode.
  // Use an in-scope test document and an inert HTTPS link; never follow it.
  fixture.innerHTML='<article><a href="https://example.org/manual" aria-labelledby="name">'+
    '<svg width="24" height="24" aria-hidden="true"><circle cx="12" cy="12" r="6"/></svg></a> '+
    '<span id="name">Manual</span></article>';
  const res=snapshot({broadPublic:true});eq(res.publicLinks.some(l=>l.label==='Manual'&&l.target==='https://example.org/manual'),true);
  fixture.querySelector('#name').hidden=true;eq(snapshot({broadPublic:true}).publicLinks.some(l=>l.label==='Manual'),false);
});
test('generic action does not inherit an obsolete toggle state',()=>{
  fixture.innerHTML='<article><button type="button" aria-pressed="false">Show details</button></article>';
  const b=fixture.querySelector('button');let clicks=0;b.addEventListener('click',()=>++clicks);
  const before=snapshot().elements.find(e=>e.label==='Show details');eq(before?.role,'button');
  b.setAttribute('aria-pressed','true');eq(clickControl(before),false);eq(clicks,0);
  const after=snapshot().elements.find(e=>e.label==='Show details');eq(after.signature!==before.signature,true);
  eq(clickControl(after),true);eq(clicks,1);
});
test('generic controls still omit ambiguous identical labels',()=>{
  fixture.innerHTML='<article><span id="ref">Specification</span>'+
    '<button aria-labelledby="ref"> </button><button aria-labelledby="ref"> </button></article>';
  eq(snapshot().elements.some(x=>x.label==='Specification'),false);
});
test('icon-only transport and verified state; no audio or external service',()=>{
  fixture.innerHTML='<div aria-label="Media player"><b data-track-id="synthetic">Fixture</b> '+
    '<button><svg width="24" height="24"><title>Play</title><circle cx="12" cy="12" r="6"/></svg></button></div>';
  const button=fixture.querySelector('button'),title=button.querySelector('title');
  button.addEventListener('click',()=>{title.textContent='Pause';});
  const p=inspect('play');eq(p.state,'available');eq(apply('play','',p.signature),true);
  const q=inspect('play');eq(q.state,'desired');eq(q.identity,p.identity);
  button.querySelector('svg').setAttribute('aria-hidden','true');eq(inspect('pause').state,'unavailable');
});
const out=document.createElement('pre');out.id='suite-result';out.textContent=JSON.stringify(results);fixture.replaceChildren(out);
"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("backend", type=Path)
    parser.add_argument("--browser", type=Path)
    args = parser.parse_args()
    # Keep the actual native adapter function intact; replace only the JSON
    # instruction to simulate successive inspect, apply and verify operations.
    def adapter(flag):
        generated = subprocess.check_output([str(args.backend.resolve()), flag], encoding="utf-8")
        split = generated.rfind(")({")
        if split < 0 or not generated.startswith("((cmd)=>{"):
            raise RuntimeError("Could not identify the compiled DOM adapter: "+flag)
        return generated[:split + 1]
    script = ("const run="+adapter("--local-dom-fixture")+";\nconst pageRun="+
              adapter("--page-dom-fixture")+";\n"+CASES).encode("utf-8")
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path == "/suite.js":
                data, mime = script, "text/javascript"
            elif self.path == "/fixture":
                data = b'<!doctype html><meta charset=utf-8><main></main><script src=/suite.js></script>'
                mime = "text/html"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", mime+"; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        def log_message(self, *args):
            pass

    browser = args.browser or next((Path(x) for x in [
        shutil.which("chromium"), shutil.which("google-chrome"),
        str(Path(os.environ.get("PROGRAMFILES(X86)", "C:/Program Files (x86)")) /
            "Microsoft/Edge/Application/msedge.exe"),
        str(Path(os.environ.get("PROGRAMFILES", "C:/Program Files")) /
            "Google/Chrome/Application/chrome.exe"),
    ] if x and Path(x).is_file()), None)
    if not browser:
        raise RuntimeError("Provide a Chromium executable with --browser")
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    try:
        with tempfile.TemporaryDirectory(prefix="helly-semantic-", ignore_cleanup_errors=True) as profile:
            proc = subprocess.run([
                str(browser), "--headless", "--disable-gpu", "--no-first-run",
                "--disable-sync", "--disable-background-networking", "--disable-extensions",
                "--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1",
                "--user-data-dir="+profile, "--dump-dom", "--window-size=900,700",
                f"http://127.0.0.1:{server.server_port}/fixture",
            ], capture_output=True, timeout=50)
            dom = proc.stdout.decode("utf-8", "replace")
        match = re.search(r'<pre id="suite-result">(.*?)</pre>', dom, re.S)
        if not match:
            raise RuntimeError("Headless fixture did not finish: " + proc.stderr.decode("utf-8","replace")[-500:])
        results = json.loads(html.unescape(match[1]))
        for name, passed, *error in results:
            print(("PASS" if passed else "FAIL"), name, *error)
        if not results or not all(row[1] for row in results):
            raise SystemExit(1)
    finally:
        server.shutdown()
        server.server_close()


if __name__ == "__main__":
    main()
