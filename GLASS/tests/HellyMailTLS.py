"""Offline SMTP/IMAP-over-TLS integration fixture (synthetic credentials only).
Usage: py -3 tests/HellyMailTLS.py out/backend-test/GlassHellyMailFixture.exe
The fixture executable must be built with GLASS_MAIL_FIXTURE; the production
Ferari executable never supports fixture servers or the temporary test CA.
"""
import base64
import email
import email.policy
import os
from pathlib import Path
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading

EXE=Path(sys.argv[1]).resolve()
OPENSSL=Path(os.environ.get("ProgramFiles",r"C:\Program Files"))/"Git"/"usr"/"bin"/"openssl.exe"
assert EXE.is_file() and OPENSSL.is_file()
USER=b"fixture@gmail.com"
PASSWORD=b"abcdefghijklmnop"

class State:
    def __init__(self,scenario):
        self.scenario=scenario
        self.messages=[]
        self.body_fetch=[]
        self.header_fetch=[]
        self.lock=threading.Lock()

class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True
    def __init__(self,handler,ctx,state):
        self.ctx,self.state=ctx,state
        super().__init__(("127.0.0.1",0),handler)
    def get_request(self):
        conn,addr=super().get_request()
        try:
            conn.settimeout(15)
            return self.ctx.wrap_socket(conn,server_side=True),addr
        except Exception:
            conn.close()
            raise

class Handler(socketserver.StreamRequestHandler):
    def line(self):
        data=self.rfile.readline(2*1024*1024)
        if not data: raise EOFError()
        return data.rstrip(b"\r\n")
    def send(self,data):
        self.wfile.write(data)
        self.wfile.flush()
    def auth(self,encoded):
        decoded=base64.b64decode(encoded,validate=True)
        return USER in decoded.split(b"\0") and decoded.split(b"\0")[-1]==PASSWORD

class SMTP(Handler):
    def handle(self):
        authenticated=False
        envelope_from=envelope_to=False
        try:
            self.send(b"220 fixture.local ESMTP\r\n")
            while True:
                line=self.line(); upper=line.upper()
                if upper.startswith(b"EHLO"):
                    self.send(b"250-fixture.local\r\n250-AUTH PLAIN\r\n250 SIZE 1048576\r\n")
                elif upper.startswith(b"AUTH PLAIN"):
                    parts=line.split(b" ",2)
                    if len(parts)==2:
                        self.send(b"334 \r\n")
                        auth=self.line()
                    else: auth=parts[2]
                    authenticated=self.auth(auth)
                    self.send(b"235 2.7.0 OK\r\n" if authenticated else b"535 5.7.8 Wrong fixture auth\r\n")
                elif upper.startswith(b"MAIL FROM:"):
                    envelope_from=authenticated and b"<fixture@gmail.com>" in line.lower()
                    self.send(b"250 OK\r\n" if envelope_from else b"550 denied\r\n")
                elif upper.startswith(b"RCPT TO:"):
                    envelope_to=envelope_from and b"<helly@example.invalid>" in line.lower()
                    self.send(b"250 OK\r\n" if envelope_to else b"550 denied\r\n")
                elif upper==b"DATA":
                    if not envelope_to: self.send(b"554 denied\r\n");continue
                    self.send(b"354 End data with <CRLF>.<CRLF>\r\n")
                    content=[]
                    while True:
                        raw=self.rfile.readline(2*1024*1024)
                        if not raw: raise EOFError()
                        if raw in (b".\r\n",b".\n"): break
                        if raw.startswith(b".."): raw=raw[1:]
                        content.append(raw)
                        assert sum(map(len,content))<1024*1024
                    msg=email.message_from_bytes(b"".join(content),policy=email.policy.default)
                    body=msg.get_content()
                    assert msg["From"].addresses[0].addr_spec=="fixture@gmail.com"
                    assert msg["To"].addresses[0].addr_spec=="helly@example.invalid"
                    assert str(msg["Subject"]).startswith("GLASS / Helly ")
                    nonce=str(msg["Subject"]).split()[-1]
                    assert str(msg["Message-ID"])==f"<glass.{nonce}@gmail.com>"
                    assert body.startswith("GLASS / Helly "+nonce)
                    assert "FIXTURE_MAIL synthetic request" in body and "abcdefghijklmnop" not in body
                    with self.server.state.lock:self.server.state.messages.append((nonce,str(msg["Message-ID"])))
                    self.send(b"250 2.0.0 queued fixture only\r\n")
                elif upper==b"QUIT": self.send(b"221 bye\r\n");return
                else:self.send(b"500 unknown fixture command\r\n")
        except (EOFError,ConnectionError,TimeoutError,ssl.SSLError):return

class IMAP(Handler):
    CAP=b"IMAP4rev1 AUTH=PLAIN SASL-IR"
    def ok(self,tag,extra=b"OK complete"):
        self.send(tag+b" "+extra+b"\r\n")
    def handle(self):
        authenticated=False
        try:
            self.send(b"* OK [CAPABILITY "+self.CAP+b"] fixture ready\r\n")
            while True:
                line=self.line();parts=line.split(b" ",2)
                if len(parts)<2:raise EOFError()
                tag,cmd=parts[:2];args=parts[2] if len(parts)>2 else b"";up=args.upper()
                cmd=cmd.upper()
                if cmd==b"CAPABILITY":
                    self.send(b"* CAPABILITY "+self.CAP+b"\r\n");self.ok(tag)
                elif cmd==b"AUTHENTICATE":
                    bits=args.split(b" ",1)
                    assert bits[0].upper()==b"PLAIN"
                    if len(bits)==1:self.send(b"+ \r\n");encoded=self.line()
                    else:encoded=bits[1]
                    authenticated=self.auth(encoded)
                    self.ok(tag,b"OK auth" if authenticated else b"NO wrong fixture auth")
                elif cmd in (b"SELECT",b"EXAMINE"):
                    assert authenticated and args.strip(b'"').upper()==b"INBOX"
                    self.send(b"* 2 EXISTS\r\n* 0 RECENT\r\n* OK [UIDVALIDITY 42] fixture\r\n* OK [UIDNEXT 13] fixture\r\n")
                    self.ok(tag,b"OK [READ-WRITE] selected")
                elif cmd==b"UID" and up.startswith(b"SEARCH"):
                    assert authenticated and b'FROM "helly@example.invalid"' in up and b'HEADER IN-REPLY-TO "<GLASS.' in up
                    with self.server.state.lock:found=bool(self.server.state.messages) and self.server.state.scenario=="success"
                    self.send(b"* SEARCH 11 12\r\n" if found else b"* SEARCH\r\n")
                    self.ok(tag)
                elif cmd==b"UID" and up.startswith(b"FETCH"):
                    assert authenticated and b"BODY.PEEK[" in up
                    uid=int(args.split()[1])
                    with self.server.state.lock:nonce,msgid=self.server.state.messages[-1]
                    sender="unapproved@example.invalid" if uid==11 else "helly@example.invalid"
                    headers=(f"From: {sender}\r\nIn-Reply-To: {msgid}\r\nSubject: Re: GLASS / Helly {nonce}\r\n")
                    if b"HEADER.FIELDS" in up:
                        with self.server.state.lock:self.server.state.header_fetch.append(uid)
                        body=(headers+"\r\n").encode()
                        section=b"BODY[HEADER.FIELDS (FROM IN-REPLY-TO SUBJECT REPLY-TO)]"
                    else:
                        with self.server.state.lock:self.server.state.body_fetch.append(uid)
                        assert uid==12, "unrelated message body fetched"
                        body=(headers+"Content-Type: text/plain; charset=UTF-8\r\n\r\n"
                              '{"reply":"Fixture email reply","actions":[]}\r\n').encode()
                        section=b"BODY[]"
                    seq=b"1" if uid==11 else b"2"
                    self.send(b"* "+seq+b" FETCH (UID "+str(uid).encode()+b" "+section+b" {"+str(len(body)).encode()+b"}\r\n"+body+b")\r\n")
                    self.ok(tag)
                elif cmd in (b"LOGOUT",):
                    self.send(b"* BYE fixture logout\r\n");self.ok(tag);return
                elif cmd in (b"NOOP",b"CLOSE"):self.ok(tag)
                else:self.ok(tag,b"BAD unknown fixture command")
        except (EOFError,ConnectionError,TimeoutError,ssl.SSLError):return

with tempfile.TemporaryDirectory(prefix="helly-mail-tls-") as td:
    cert=Path(td)/"fixture-cert.pem";key=Path(td)/"fixture-key.pem"
    subprocess.run([str(OPENSSL),"req","-x509","-newkey","rsa:2048","-nodes","-days","1","-subj","/CN=127.0.0.1",
        "-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE",
        "-addext","keyUsage=critical,digitalSignature,keyEncipherment,keyCertSign",
        "-keyout",str(key),"-out",str(cert)],check=True,capture_output=True)
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.minimum_version=ssl.TLSVersion.TLSv1_2;ctx.load_cert_chain(cert,key)
    for scenario in ("success","cancel"):
        state=State(scenario)
        with Server(SMTP,ctx,state) as smtp,Server(IMAP,ctx,state) as imap:
            ts=[threading.Thread(target=s.serve_forever,daemon=True) for s in (smtp,imap)]
            for th in ts:th.start()
            result=subprocess.run([str(EXE),str(smtp.server_address[1]),str(imap.server_address[1]),str(cert),scenario],capture_output=True,text=True,timeout=45)
            for server in (smtp,imap):server.shutdown()
            for th in ts:th.join()
            assert result.returncode==0,(scenario,result.stdout,result.stderr,state.messages,state.header_fetch,state.body_fetch)
            assert len(state.messages)==1,(scenario,state.messages)
            if scenario=="success":
                assert state.header_fetch==[11,12] and state.body_fetch==[12],(state.header_fetch,state.body_fetch)
            else:
                assert not state.body_fetch
            print(result.stdout.strip(), "SMTP sends=1", "header UIDs=",state.header_fetch,"body UIDs=",state.body_fetch,flush=True)
