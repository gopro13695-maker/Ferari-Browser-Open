import http.server, threading, subprocess, json, sys, time
from pathlib import Path
exe=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else Path(__file__).resolve().parents[1]/"out"/"release"/"GlassHellyTests.exe"
assert exe.is_file(), f"Build GlassHellyTests first: {exe}"
class H(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        req=json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        assert self.path=="/v1/chat/completions" and req["model"]=="fixture"
        assert not self.headers.get("Authorization")
        self.server.count+=1
        if self.server.label.startswith("native"):
            assert req["tools"][0]["function"]["name"]=="helly_browser_step" and req["tool_choice"]=="auto"
            assert req["messages"][-1]["content"]==("Fixture only" if self.server.count==1 else "Continue fixture")
            if self.server.count==2:
                call=req["messages"][-3]
                result=req["messages"][-2]
                assert call["role"]=="assistant" and call["tool_calls"][0]["id"]=="call_fixture"
                assert call["tool_calls"][0]["function"]["name"]=="helly_browser_step"
                assert json.loads(call["tool_calls"][0]["function"]["arguments"])=={"type":"open","text":"https://www.youtube.com/"}
                assert result=={"role":"tool","tool_call_id":"call_fixture","content":"Verified local browser result"}
                assert len(req["messages"])==5
            status,data,headers=self.server.response
            if self.server.count==2 and self.server.label=="native":
                data={"choices":[{"finish_reason":"stop","message":{"content":"Done from fixture"}}]}
        else:
            assert req["messages"][-1]["content"]=="Fixture only" and "tools" not in req
            status,data,headers=self.server.response
        body=json.dumps(data).encode()
        self.send_response(status)
        for k,v in headers.items(): self.send_header(k,v)
        self.send_header("Content-Type","application/json")
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        if self.server.label=="cancel_during":
            # Synchronize cancellation on an actual POST in progress, not on a
            # guessed process startup time. Stop producing bytes after disconnect.
            self.server.started.set()
            try:
                for i in range(0,len(body),3):
                    self.wfile.write(body[i:i+3]);self.wfile.flush();time.sleep(.03)
            except (BrokenPipeError,ConnectionResetError,ConnectionAbortedError): pass
        else:self.wfile.write(body)
    def log_message(self,*args): pass
def native_payload(name="helly_browser_step"):
    return {"choices":[{"finish_reason":"tool_calls","message":{"content":None,"tool_calls":[{"id":"call_fixture","type":"function","function":{"name":name,"arguments":json.dumps({"type":"open","text":"https://www.youtube.com/"})}}]}}]}
for label,status,data,headers in [
    ("ok",200,{"choices":[{"finish_reason":"stop","message":{"content":"Hello from fixture"}}]},{}),
    ("wrapped",200,{"choices":[{"finish_reason":"stop","message":{"content":'{"actions": [{"type":"open","text":"https://www.youtube.com"}]} ``` '}}]},{}),
    ("malformed",200,{"choices":[{"finish_reason":"stop","message":{"content":'{"actions":[{"type":"open","text":"https://example.test/"}] ```'}}]},{}),
    ("overload",503,{"error":{"code":"provider_overloaded"}},{}),
    ("rate",429,{"error":{"code":"rate_limit"}},{"Retry-After":"9"}),
    ("embedded_rate",200,{"error":{"code":429,"message":"rate_limit"}},{"Retry-After":"7"}),
    ("partial_error",200,{"choices":[{"error":{"code":503,"provider_code":"overloaded_error"},"finish_reason":"stop","message":{"content":'{"actions":[{"type":"reload"}]}'}}]},{}),
    ("caps",404,{"error":{"message":"No endpoints found that support tool use"}},{}),
    ("cancel_before",200,{"choices":[{"finish_reason":"stop","message":{"content":"Never requested"}}]},{}),
    ("cancel_during",200,{"choices":[{"finish_reason":"stop","message":{"content":"An in-progress response that must not appear"}}]},{}),
    ("native",200,native_payload(),{}),
    ("native_duplicate",200,native_payload(),{}),
    ("native_bad",200,native_payload("unknown_tool"),{}),
]:
    with http.server.ThreadingHTTPServer(("127.0.0.1",0),H) as server:
        server.response=(status,data,headers);server.label=label;server.count=0
        server.started=threading.Event()
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        args=[str(exe),str(server.server_port),label]
        if label=="cancel_during":
            with subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True) as child:
                try:
                    assert server.started.wait(8), "POST never reached fixture"
                    stdout,stderr=child.communicate("cancel\n",timeout=8)
                    result=subprocess.CompletedProcess(args,child.returncode,stdout,stderr)
                finally:
                    if child.poll() is None:child.kill();child.wait()
        else:result=subprocess.run(args,capture_output=True,text=True,timeout=25)
        server.shutdown();thread.join()
        assert result.returncode==0,(label,result.stdout,result.stderr)
        assert server.count==(0 if label=="cancel_before" else 2 if label in ("native","native_duplicate") else 1),(label,server.count)
        print(label,status,result.stdout.strip(),flush=True)
