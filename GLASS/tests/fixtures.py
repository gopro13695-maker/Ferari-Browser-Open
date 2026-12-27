"""Loopback-only test server. No certificate is installed on the machine."""
import argparse
import contextlib
import html
import http.server
import json
import pathlib
import socket
import ssl
import subprocess
import tempfile
import threading
import time
from urllib.parse import urlsplit


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def send(self, body, status=200, **headers):
        if isinstance(body, str):
            body = body.encode()
        self.send_response(status)
        self.send_header('Content-type', headers.pop('mime', 'text/html; charset=utf-8'))
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        for k, v in headers.items():
            self.send_header(k.replace('_', '-'), v)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path = urlsplit(self.path).path
        if self.headers.get('Host', '').split(':')[0] not in ('127.0.0.1', 'localhost'):
            return self.send('Invalid host', 403)
        if path == '/redirect':
            return self.send('', 302, Location='/b')
        if path == '/favicon.ico':
            return self.send('', 204)
        if path == '/blank':
            return self.send('<!doctype html><title>Blank</title>')
        if path == '/gestures':
            return self.send("""<!doctype html><meta charset=utf-8><title>Gestures</title>
<style>body{margin:0}a,button{box-sizing:border-box;width:220px;height:60px;display:block;padding:10px}</style>
<a href="/ctrl">Ctrl click</a><a href="/middle">Middle click</a>
<a href="/child" target="_blank">Child</a>
<button onclick="let state=[document.hasFocus(),document.visibilityState,navigator.userActivation.isActive].join(' ');document.documentElement.requestFullscreen().then(()=>document.title='entered fullscreen').catch(e=>document.title=e.name+' '+e.message+' '+state)">Fullscreen</button>
<script>for(const k of ['mousedown','mouseup','click','auxclick'])addEventListener(k,e=>document.title=k+' '+e.target.tagName+' '+e.button+' '+e.ctrlKey)</script>""")
        if path == '/prism':
            return self.send("""<!doctype html><html lang="ru"><meta charset=utf-8><title>Свет и цвет</title>
<style>*{box-sizing:border-box}body{margin:0;font:18px/1.53 "SF Pro Display",sans-serif;color:white;background:#20212a}
main{min-height:110vh;padding:54px 10%;background:radial-gradient(ellipse at 70% 75%,#dc6740 2%,transparent 42%),
radial-gradient(ellipse at 40% 42%,#4634b9 3%,transparent 48%),linear-gradient(165deg,#070919,#601941 62%,#7e4957)}
h1{font-size:75px;letter-spacing:-3px;line-height:1;margin:13vh 0 30px}p{max-width:22em}small{letter-spacing:4px}</style>
<main><small>ОПТИКА</small><h1>Свет и цвет</h1><p>Поворачивая призму, можно наблюдать, как меняется направление световых лучей.</p>
<p>Пройдя сквозь стекло, белый свет распадается на спектр. Красные лучи отклоняются меньше фиолетовых.</p></main></html>""")
        if path == '/slow':
            time.sleep(3)
        if path in ('/file', '/stream', '/broken'):
            n = 1 if path == '/file' else 64
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Disposition', 'attachment; filename="glass-test.bin"')
            self.send_header('Content-Length', str(n * 16384))
            self.end_headers()
            for _ in range(n):
                self.wfile.write(b'GLASS0123456789\n' * 1024)
                self.wfile.flush()
                if path == '/broken':
                    self.connection.shutdown(socket.SHUT_RDWR)
                    return
                if n > 1:
                    time.sleep(.095)
            return
        if path == '/permissions':
            return self.send("""<!doctype html><title>Permission check</title>
            <button id=geo onclick="geoTest()">Geolocation</button>
            <script>function geoTest(){navigator.geolocation.getCurrentPosition(
            () => document.title='unexpected grant',
            e => document.title='denied '+e.code, {timeout:3000});} geoTest()</script>""")
        if path == '/bridge':
            return self.send("""<!doctype html><title>Bridge check</title>
            <script>let result="missing"; try{chrome.webview.postMessage("native-test");result="sent"}catch{result="blocked"}
            document.title=result</script>
            <iframe src="/bridge-child"></iframe>""")
        if path == '/bridge-child':
            return self.send("""<script>try{chrome.webview.postMessage("native-test-iframe")}catch{}</script>""")
        other = f"http://localhost:{self.server.server_port}"
        embed = f'<iframe allow="geolocation" src="{other}/permissions"></iframe>' if path == '/frame' else ''
        title = html.escape(path[1:].upper() or "A")
        return self.send(f"""<!doctype html><html lang="ru"><meta charset="UTF-8">
        <title>GLASS {title}</title><style>
          body{{margin:0 auto;padding:5vh 7vw;max-width:980px;background:#fcfbf7;color:#132b35;font:18px/1.6 'Segoe UI'}}
          h1{{font:normal 48px/1.1 Georgia}} a{{color:#175565}}
          main{{border-top:1px solid #acc1be;margin-top:30px}}
          article{{padding:36px 0;border-bottom:1px solid #c7d4d1}}
          input,button{{font:inherit;padding:5px 12px}} a,button{{margin-right:12px}}</style>
          <a id=next href="/b">Далее</a><a href="/popup" id=popup target="_blank">Вкладка</a>
          <a id=dl href="/file" download>Скачать</a><button id=full onclick="document.documentElement.requestFullscreen()">Во весь экран</button>
          <h1>Свет и форма</h1><p>Проверка прокрутки, фокуса и поиска по странице.</p>
          <input id=entry aria-label="Ввод" placeholder="Введите текст"> {embed}
          <main>{''.join(f'<article>{i:02} · Стекло пропускает свет. Пример для локальной проверки.</article>' for i in range(1,31))}</main>
          </html>""")


class Loopback(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, client_address):
        # Canceled reads are expected during stop, tab close and download tests.
        pass


@contextlib.contextmanager
def serve():
    with tempfile.TemporaryDirectory(prefix='GlassCert-') as name, contextlib.ExitStack() as stack:
        root = pathlib.Path(name)
        openssl = pathlib.Path('C:/Program Files/Git/usr/bin/openssl.exe')
        proc = [str(openssl) if openssl.is_file() else 'openssl', 'req', '-x509', '-newkey', 'rsa:2048',
                '-days', '1', '-nodes', '-subj', '/CN=untrusted.glass.invalid', '-keyout', 'k.pem', '-out', 'c.pem']
        subprocess.run(proc, cwd=root, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        plain, tls = [stack.enter_context(Loopback(('127.0.0.1', 0), Handler)) for _ in range(2)]
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(root / 'c.pem', root / 'k.pem')
        tls.socket = context.wrap_socket(tls.socket, server_side=True)
        for server in (plain, tls):
            threading.Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        yield plain.server_port, tls.server_port


if __name__ == '__main__':
    args = argparse.ArgumentParser()
    args.add_argument('--probe', action='store_true')
    ns = args.parse_args()
    with serve() as (http_port, tls_port):
        print(json.dumps({'http': http_port, 'tls': tls_port}), flush=True)
        if ns.probe:
            from urllib.request import urlopen
            from urllib.error import URLError
            assert b'GLASS B' in urlopen('http://127.0.0.1:%s/redirect' % http_port).read()
            try:
                urlopen('https://127.0.0.1:%s/' % tls_port)
            except URLError as exc:
                assert isinstance(exc.reason, ssl.SSLCertVerificationError)
                print("PASS local redirect and invalid TLS fixture")
            else:
                raise RuntimeError('TLS validation did not reject test certificate')
        else:
            input()
