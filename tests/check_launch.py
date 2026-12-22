"""Loopback-only ShadowMountPlus API fixture. No PS5 hardware or app required."""
import contextlib
import io
import json
import sys
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from unittest.mock import patch

sys.path.insert(0,'tools')
import check_launch as app

sent=[]
counter={}
def reply(name):
    counter[name]=counter.get(name,0)+1
    if name=='version':
        return dict(api_version=1,shadowmount_version='1.7')
    if name=='games/info':
        return dict(title_id=app.TITLE,content_id=app.CONTENT,source_available=True,
                    source_type='folder',path=app.FOLDER,runtime_path='/example/runtime',installed=True,version='01.003.001')
    old='[time] PPSA48753 Old error\n'
    fresh=('[time] PPSA48753 Launch\n[time] PrxModuleLoadError libc.prx\n'
           '[time] Dashboard: transport stopped\n[time] CE-108255-1\n'
           '[time] PPSA48753 token=should-never-print\n[time] PPSA88888 eboot.bin missing\n'
           '[time] unrelated username\n[time] PPSA48753 smb://user:pass@storage\n')
    return dict(content=old+(fresh if counter[name]>1 else ''))

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_POST(self):
        name=self.path.removeprefix('/api/v1/')
        request=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        sent.append((name,request))
        payload=json.dumps(dict(status=0,**reply(name))).encode()
        self.send_response(200)
        self.send_header('Content-Type','application/json')
        self.send_header('Content-Length',str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

with HTTPServer(('127.0.0.1',0),Handler) as server:
    thread=threading.Thread(target=server.serve_forever,daemon=True)
    thread.start()
    loopback=app.HTTPConnection
    def simulate(host,port,**kw):
        assert host=='192.168.1.120' and port==10101
        return loopback(*server.server_address,**kw)
    try:
        log=io.StringIO()
        with patch.object(app,'HTTPConnection',simulate),patch.object(sys,'argv',['check_launch.py','192.168.1.120']),patch('builtins.input',return_value=''),contextlib.redirect_stdout(log):
            assert app.main()==0
        assert sent==[('version',{}),('games/info',{'title_id':'PPSA48753'})]+[(n,{'max_bytes':131072}) for n in ('debug-log','kernel-log','kernel-log','debug-log')]
        output=log.getvalue()
        assert 'Launch' in output and 'PrxModuleLoadError' in output and app.FOLDER in output
        assert 'CE-108255-1' in output and 'Dashboard: transport stopped' in output
        for word in ('Old error','should-never-print','PPSA88888','username','smb://','WARNING'):
            assert word not in output
        print('PASS registration and bounded logs, only documented read routes, noise and sensitive-line filtering')
        sent.clear()
        log=io.StringIO()
        with patch.object(app,'HTTPConnection',simulate),patch.object(sys,'argv',['check_launch.py','192.168.1.120','--registration']),contextlib.redirect_stdout(log):
            assert app.main()==0
        assert sent==[('version',{}),('games/info',{'title_id':'PPSA48753'})]
        assert 'predates the 256 MiB fix' in log.getvalue()
        print('PASS registration-only lookup avoids both logs and detects old metadata')
    finally:
        server.shutdown()
        thread.join()

before='prefix '+('last complete line '*5)
assert app.delta(before,before)==('','new lines')
assert app.delta(before,before[-60:]+'fresh')[0]=='fresh'
assert app.delta(before,'new start')==('new start','recent snapshot, overlap unknown')
assert app.delta(None,before)==(before,'recent snapshot')
log=io.StringIO()
with contextlib.redirect_stdout(log):
    app.registration(dict(title_id=app.TITLE,content_id='other',source_available=False,path='/mounted/elsewhere',source_type='image'))
assert log.getvalue().count('WARNING')==3
print('PASS rotation handling, missing source and identity mismatch')

for detail,expected in [('mountApp0Dir: LNC_ISOK::0x80a40087',True),
                        ('mountApp0Dir: LNC_ISOK::0x80A40087',True),
                        ('mountApp0Dir: LNC_ISOK::0x80A40088',False),
                        ('PPSA11111 mountApp0Dir: LNC_ISOK::0x80A40087',False),
                        ('CE-107694-7',False)]:
    log=io.StringIO()
    with contextlib.redirect_stdout(log):
        app.report('kernel-log','','[SceLncService] '+detail)
    assert ('invalid download data size' in log.getvalue())==expected
print('PASS decode the exact mount error without treating every launch failure as a size error')
