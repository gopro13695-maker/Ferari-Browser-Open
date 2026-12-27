"""Real headless Chromium DOM regression for the exact native Helly scroll script.

Uses disposable local-only fixtures and a new temporary browser profile. No
signed-in browser, external network destination or provider key is involved.
Run: py tests/HellyPageScroll.py [path-to-chromium]
"""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


def scroll_script():
    src = (Path(__file__).resolve().parents[1] / "src/helly/PageScroll.h").read_text("utf-8")
    # Exercise exactly the JS embedded in C++, substituting only the native
    # integer parameter with the test's per-call numeric argument.
    match = re.search(r'LR"SCROLL\((.*?)\)SCROLL"\s*\+std::to_wstring\(pixels\)\+L"\)"', src, re.S)
    if not match:
        raise RuntimeError("Production scroll script not found")
    return "(dy => " + match[1] + "dy))"


def browser():
    options = [sys.argv[1]] if len(sys.argv) > 1 else [
        os.environ.get("CHROMIUM_BIN"), shutil.which("chromium"),
        shutil.which("google-chrome"), shutil.which("msedge"),
        str(Path(os.environ.get("PROGRAMFILES(X86)", "")) / "Microsoft/Edge/Application/msedge.exe"),
    ]
    return next((str(p) for p in options if p and Path(p).is_file()), None)


def main():
    executable = browser()
    if not executable:
        raise SystemExit("Pass the path to an existing Chromium-family browser as the first argument")
    html = """<!doctype html><meta charset=utf-8><style>
      *{box-sizing:border-box}html,body{padding:0;margin:0}
      .pane{height:100vh;overflow:auto} .tall{height:2500px}
      .fixed{position:fixed;inset:0;display:flex}
      </style><body><script>
      const step=SCROLL_SCRIPT, result={};
      function scene(content){document.body.innerHTML=content;window.scrollTo(0,0);}
      function check(name,rule){result[name]=Boolean(rule);}
      scene('<main class=tall></main>');
      check('document down',step(277)&&window.scrollY===277);
      check('document up',step(-155)&&window.scrollY===122);
      check('bound and direction',step(-9999)&&window.scrollY===0&&!step(-200)&&window.scrollY===0);
      check('no out-of-range step',!step(0)&&!step(10001)&&window.scrollY===0);
      scene('<div class=fixed><aside class=pane style="width:20%"><div class=tall>Sidebar</div></aside><main class=pane style="flex:1"><article class=tall>Article</article></main></div>');
      let pane=document.querySelector('main'),aside=document.querySelector('aside');
      check('fixed shell scrolls main pane',step(377)&&pane.scrollTop===377&&window.scrollY===0&&aside.scrollTop===0);
      check('nested up',step(-111)&&pane.scrollTop===266);
      pane.scrollTop=99999;
      check('no jump into sidebar at pane end',!step(100)&&aside.scrollTop===0);
      scene('<main class=tall></main><aside class=pane style="position:fixed;right:0;top:0;width:15%"><div class=tall>Sidebar</div></aside>');
      window.scrollTo(0,99999);aside=document.querySelector('aside');
      check('document boundary does not scroll sidebar',!step(200)&&aside.scrollTop===0);
      scene('<div class=fixed><aside class=pane style="width:28%"><div class=tall></div></aside><main style="flex:1">Static</main></div>');
      check('no guess of sidebar-only region',!step(400)&&document.querySelector('aside').scrollTop===0);
      scene('<div class=fixed><main class=pane style="width:100%"><div class=tall></div></main></div><dialog><article>Prompt</article></dialog>');
      document.querySelector('dialog').showModal();
      check('modal not scrolled through',!step(100)&&document.querySelector('main').scrollTop===0);
      scene('<div class=fixed><main contenteditable=true class=pane style="width:100%"><div class=tall>Editor</div></main></div>');
      check('no editor mutation',!step(100)&&document.querySelector('main').scrollTop===0);
      scene('<main class=pane style="height:100vh"><div class=tall></div></main><iframe style="position:fixed;inset:0;width:100%;height:100%" srcdoc="<p>frame</p>"></iframe>');
      check('no frame traversal',!step(200)&&document.querySelector('main').scrollTop===0);
      document.body.replaceChildren(Object.assign(document.createElement('output'),{id:'helly-result',textContent:JSON.stringify(result)}));
      </script></body>""".replace("SCROLL_SCRIPT", scroll_script())
    with tempfile.TemporaryDirectory(prefix="helly-scroll-", ignore_cleanup_errors=True) as tmp:
        fixture = Path(tmp) / "fixture.html"
        fixture.write_text(html, encoding="utf-8")
        options = [executable, "--headless=new", "--disable-gpu", "--no-first-run", "--disable-sync",
                   "--disable-background-networking", "--disable-component-update", "--disable-extensions",
                   "--host-resolver-rules=MAP * ~NOTFOUND", "--window-size=960,800",
                   "--user-data-dir=" + str(Path(tmp) / "isolated-profile"), "--dump-dom", fixture.as_uri()]
        proc = subprocess.run(options, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=40,
                              creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        dom = proc.stdout.decode("utf-8", errors="replace")
        match = re.search(r'<output id="helly-result">([^<]+)</output>', dom)
        if proc.returncode != 0 or not match:
            raise RuntimeError(f"Headless browser did not produce fixture results (exit {proc.returncode})")
        result = json.loads(match[1])
        for name, ok in result.items():
            print(("PASS " if ok else "FAIL ") + name)
        assert len(result) == 12 and all(result.values())


if __name__ == "__main__":
    main()
