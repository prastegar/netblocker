"""Loopback-only ShadowMountPlus fixture and paired controller test."""
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import tempfile, socket, time, subprocess, json, io, threading
from PIL import Image

build=Path('build').resolve()
games=[{'title_id':f'DEMO{i:05d}','title_name':f'Game {i:02d}',
        'icon_url':'http://invalid.example.org/never','nested':{'name':'Ignore'}} for i in range(12)]
games[0]['title_name']='Alpha "Test"'
games.extend([games[0],{'title_id':'PPSA48753','name':'netBlocker'},
              {'title_id':'../hidden','title_name':'Do not load'}])
thumb=io.BytesIO()
Image.new('RGBA',(128,128),(76,130,235,255)).save(thumb,'PNG')
palette=io.BytesIO()
indexed=Image.new('P',(96,96),1)
indexed.putpalette(list(range(256))*3)
indexed.save(palette,'PNG',bits=8)
assert palette.getvalue()[24:26]==bytes([8,3])
calls=[]
class Server(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def send(self,data,kind):
        self.send_response(200)
        self.send_header('Content-Type',kind)
        self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        self.wfile.write(data)
    def do_POST(self):
        calls.append(self.path)
        assert self.path=='/api/v1/games'
        assert json.loads(self.rfile.read(int(self.headers['Content-Length'])))==dict(include_size=False)
        self.send(json.dumps(dict(status=0,games=games,count=len(games))).encode(),'application/json')
    def do_GET(self):
        calls.append(self.path)
        assert self.path in [f'/api/v1/games/icon?title_id=DEMO{i:05d}&size=thumb' for i in range(12)]
        data=b'broken PNG' if 'DEMO00001' in self.path else thumb.getvalue()
        if 'DEMO00002' in self.path:data=palette.getvalue()
        if 'DEMO00003' in self.path:data=data[:-5]+b'inval'
        self.send(data,'image/png')

with tempfile.TemporaryDirectory(dir=build) as temp:
    root=Path(temp)/'netBlocker-data'
    local=root/'appmeta'/'NPXS00005'
    local.mkdir(parents=True)
    (local/'param.json').write_text(json.dumps({'localizedParameters':{'en-US':{'titleName':'Zebra Video'}}}))
    (local/'icon0.png').write_bytes(thumb.getvalue())
    backup=root/'homebrew'/'DEMO00000'/'sce_sys'
    backup.mkdir(parents=True)
    (backup/'param.json').write_text('{"titleName":"Backup"}')
    (backup/'icon0.png').write_bytes(thumb.getvalue())
    (root/'appmeta'/'DEMO99999').symlink_to(local)
    d=subprocess.Popen([build/'diagd'],cwd=temp)
    try:
        for i in range(120):
            assert d.poll() is None
            try:
                with socket.create_connection(('127.0.0.1',19780),timeout=1):break
            except OSError:time.sleep(.03)
        else: raise TimeoutError()
        with HTTPServer(('127.0.0.1',19776),Server) as server:
            t=threading.Thread(target=server.serve_forever,daemon=True);t.start()
            try:subprocess.run([build/'codec','catalog'],check=True,cwd=temp,timeout=22)
            finally:server.shutdown();t.join()
        assert calls.count('/api/v1/games')==4
        policy=(root/'policy.txt').read_text()
        assert 'presets 7' in policy and 'profile 3 NPXS00005 - Zebra Video' in policy
        subprocess.run([build/'codec','offline'],check=True,cwd=temp,timeout=10)
        assert (root/'policy.txt').read_text()==policy
        print('PASS app library, loopback-only API, metadata fallback, pagination, icons, profile reuse, redirects and diagnostics')
    finally:
        d.terminate();d.wait(timeout=8)
