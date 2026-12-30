"""Local HTTPS endpoint behind a test CONNECT proxy. No external traffic."""
from pathlib import Path
import tempfile, subprocess, ssl, threading, socketserver, os
build=Path("build").resolve()
def headers(s):
    data=b""
    while b"\r\n\r\n" not in data:
        b=s.recv(4096)
        if not b:break
        data+=b
    return data
class Fixture(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.settimeout(4)
        connect=headers(self.request)
        assert connect.startswith(b"CONNECT ")
        self.request.sendall(b"HTTP/1.1 200 Connection established\r\n\r\n")
        try:
            with tls.wrap_socket(self.request,server_side=True) as s:
                request=headers(s)
                if not request:return
                path=request.split(b" ")[1]
                status=b'200 OK'
                body=b"ads.example.org\n"
                if path==b'/html':body=b"<html>not a list</html>"
                if path==b'/redirect':status=b'302 Found\r\nLocation: https://lists.example.org/good'
                s.sendall(b'HTTP/1.1 '+status+b'\r\nContent-Length: '+str(len(body)).encode()+b'\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\n'+body)
        except (ssl.SSLError,ConnectionResetError,BrokenPipeError):
            pass # expected for a bad hostname
with tempfile.TemporaryDirectory(dir=build) as temp:
    subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-keyout','server.key','-out','ca.pem',
                    '-days','1','-nodes','-subj','/CN=lists.example.org','-addext','subjectAltName=DNS:lists.example.org'],
                   cwd=temp,check=True,stderr=subprocess.DEVNULL)
    tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(Path(temp)/'ca.pem',Path(temp)/'server.key')
    with socketserver.TCPServer(('127.0.0.1',0),Fixture) as srv:
        thread=threading.Thread(target=srv.serve_forever,daemon=True);thread.start()
        env={'https_proxy':'http://127.0.0.1:%s'%srv.server_address[1]}
        if 'ASAN_OPTIONS' in os.environ: env['ASAN_OPTIONS']=os.environ['ASAN_OPTIONS']
        for url,ok in [('lists.example.org/good',True),('wrong.example.org/wrong',False),
                       ('lists.example.org/html',False),('lists.example.org/redirect',False)]:
            proc=subprocess.run([build/'fetch','https://'+url],cwd=temp,env=env,capture_output=True,timeout=10)
            assert proc.returncode==int(not ok),(url,proc)
            if ok: assert proc.stdout==b'ads.example.org\n'
        proc=subprocess.run([build/'fetch','https://lists.example.org/good'],cwd=temp,
                            env={**env,'NB_CANCEL':'1'},capture_output=True,timeout=4)
        assert proc.returncode==1 and b'callback' in proc.stderr.lower(),proc
        subprocess.run([build/'intelligence'],cwd=temp,env=env,check=True,timeout=20)
        srv.shutdown();thread.join()
print("PASS  HTTPS transfer, hostname verification, cancellation, redirect and HTML rejection")
