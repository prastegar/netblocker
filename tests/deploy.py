from pathlib import Path
import tempfile,sys,hashlib
sys.path.insert(0,'tools')
from deploy import upload,plan,DEST,diagnose
class Fake:
    def __init__(self,root):self.root=root
    def path(self,p):return self.root/p.lstrip('/')
    def mkd(self,p):self.path(p).mkdir()
    def nlst(self,p):return [i.name for i in self.path(p).iterdir()]
    def storbinary(self,p,b):self.path(p[5:]).write_bytes(b.read())
    def retrbinary(self,p,cb):cb(self.path(p[5:]).read_bytes())
    fail=False
    def rename(self,a,b):
        if self.fail and b==DEST:
            self.fail=False
            raise OSError('fixture')
        self.path(a).rename(self.path(b))
with tempfile.TemporaryDirectory() as root:
    f=Fake(Path(root))
    f.mkd('/data')
    first=b'\x7fELF\x02\x01'+bytes(12)+b'\x3e\x00NBD1'+b'a'*64+b'\0/data/netBlocker/.netblocker-owner'
    second=first+b'v2'
    release=Path(root)/'release'
    release.mkdir()
    (release/'netBlocker.elf').write_bytes(first)
    (release/'netBlocker.elf.sha256').write_text(hashlib.sha256(first).hexdigest())
    upload(f,plan(Path(root)))
    upload(f,first)
    assert not f.path('/data/homebrew').exists()
    policy=f.path('/data/netBlocker/policy.txt')
    policy.write_bytes(b'test')
    f.fail=True
    try:upload(f,second)
    except OSError:pass
    else:raise AssertionError
    assert f.path(DEST).read_bytes()==first
    upload(f,second)
    assert f.path(DEST).read_bytes()==second and policy.read_bytes()==b'test'
    f.path(DEST).write_bytes(b'another file')
    try:upload(f,second)
    except ValueError:pass
    else:raise AssertionError
    assert f.path(DEST).read_bytes()==b'another file'
    print('PASS single-ELF transfer, failed rename rollback and identity conflict')
    assert not diagnose(f)
    t=f.path('/data/homebrew/PPSA48753')
    (t/'sce_sys').mkdir(parents=True)
    (t/'sce_module').mkdir()
    (t/'sce_sys/param.json').write_bytes(Path('native/sce_sys/param.json').read_bytes())
    (t/'.netblocker-owner').write_bytes(b'PPSA48753')
    for name in ['eboot.bin','sce_module/libc.prx','sce_sys/icon0.png','sce_sys/pic0.dds','sce_sys/pic1.dds']:
        (t/name).write_bytes(b'test')
    def snapshot():
        return {p:p.read_bytes() for p in Path(root).rglob('*') if p.is_file()}
    before=snapshot()
    assert diagnose(f) and snapshot()==before
    (t/'.netblocker-owner').unlink()
    (t/'assets').mkdir()
    marker=t/'assets/netBlocker-store.txt'
    marker.write_bytes(b'PPSA48753')
    before=snapshot()
    assert diagnose(f) and snapshot()==before
    marker.write_bytes(b'broken')
    assert not diagnose(f)
    marker.write_bytes(b'PPSA48753')
    (t/'eboot.bin').unlink()
    assert not diagnose(f)
    print('PASS read-only diagnosis distinguishes absent, complete and incomplete titles')

# A local server models the read-only WFM handlers. No LAN or PS5 required.
from contextlib import redirect_stdout
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs,urlsplit
from unittest.mock import patch
import io,json,os,threading,subprocess
import deploy

folder='/data/homebrew/PPSA48753'
files={'/data/netBlocker/install.log':b'netBlocker 0.3.1\nMedia files verified.\n',
       '/data/netBlocker/service.log':b'netBlocker 0.3.1\nIPv4 UDP 53  permission denied (13)  bind\n',
       folder+'/sce_sys/param.json':Path('native/sce_sys/param.json').read_bytes()}
dirs={folder:['.netblocker-owner','eboot.bin'],folder+'/sce_sys':['param.json','pic0.dds','pic1.dds','icon0.png'],
      folder+'/sce_module':['libc.prx']}
modes={'eboot.bin':0o755,'libc.prx':0o755}
requests=[]
class WebFiles(BaseHTTPRequestHandler):
    def log_message(self,*a):pass
    def do_GET(self):
        target=urlsplit(self.path)
        path=parse_qs(target.query)['path'][0]
        requests.append((target.path,path))
        status,data,ctype=200,None,'text/plain'
        if target.path=='/api/text':
            data=files.get(path)
        elif target.path=='/api/list' and path in dirs:
            ctype='application/json'
            data=json.dumps(dict(ok=True,path=path,entries=[dict(name=n,mode=modes.get(n)) for n in dirs[path]])).encode()
        if override is not None:
            status,data,ctype=override
        if data is None:status,data=404,b'{}'
        self.send_response(status)
        self.send_header('Content-Type',ctype)
        if status==302:self.send_header('Location','/unwanted')
        self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        self.wfile.write(data)

with HTTPServer(('127.0.0.1',0),WebFiles) as httpd:
    thread=threading.Thread(target=httpd.serve_forever,daemon=True)
    thread.start()
    try:
        override=None
        def read():
            log=io.StringIO()
            with redirect_stdout(log):
                ok=deploy.inspect_title(deploy.WebReader(*httpd.server_address))
            return ok,log.getvalue()
        ok,result=read()
        assert ok and 'permission denied (13)' in result
        assert set(requests)==({('/api/text',p) for p in files}|{('/api/list',p) for p in dirs})
        assert len(requests)==6
        param=folder+'/sce_sys/param.json'
        original_param=files[param]
        files[param]=json.dumps({**json.loads(original_param),'downloadDataSize':64}).encode()
        ok,result=read()
        assert not ok and '0x80A40087' in result
        files[param]=original_param
        ok,result=read()
        assert ok and 'downloadDataSize 256 MiB' in result
        print('PASS web diagnosis detects obsolete downloadDataSize 64')
        assert 'libc.prx has mode 0755' in result and 'eboot.bin has mode 0755' in result
        modes['libc.prx']=0o644
        ok,result=read()
        assert not ok and 'libc.prx has mode 0644' in result
        del modes['libc.prx']
        ok,result=read()
        assert ok and 'Launch permissions unavailable' in result
        modes['libc.prx']=0o755
        print('PASS read-only permission checks for executable, non-executable and unavailable modes')
        # A verified title and a DNS conflict can occur independently on PS5.
        conflict = (b'netBlocker 0.3.1\nDashboard TCP 19780  listening (0)\n'
                    b'IPv4 UDP 53  address in use (48)  bind\n'
                    b'IPv6 UDP 53  address in use (48)  bind\n'
                    b'Retrying unavailable services automatically.\n')
        v4 = conflict.replace(b'address in use (48)  bind',b'listening (0)  127.0.0.1',1)
        both = v4.replace(b'address in use (48)  bind',b'listening (0)  ::1')
        for sample,summary in [(conflict,'DNS offline'),(v4,'DNS limited'),(both,'DNS listeners ready')]:
            files['/data/netBlocker/service.log']=sample
            ok,result=read()
            assert ok and summary in result and 'Registration is unconfirmed' in result
            assert ('cannot identify the owner' in result)==(sample!=both)
            assert 'nanoDNS' not in result
        print('PASS PS5 DNS conflict, partial and full recovery with a verified title')
        del files['/data/netBlocker/service.log']
        ok,result=read()
        assert ok and 'Missing or unreadable' in result
        for override in [(200,b'<html>log in</html>','text/html'),(409,b'busy','text/plain'),
                         (302,b'','text/plain'),(200,b'x'*65537,'text/plain')]:
            size=len(requests)
            try:read()
            except ValueError:pass
            else:raise AssertionError(override[0])
            assert len(requests)==size+1
        override=(404,b'','text/plain')
        ok,result=read()
        assert not ok and 'different API' in result
    finally:
        httpd.shutdown()
        thread.join()
print('PASS read-only HTTP diagnostics, missing logs, invalid server, size limit, redirect and busy responses')

with patch.dict(os.environ,{'PS5':'192.168.1.120','FTP_PORT':'2121'},clear=True), \
        patch.object(sys,'argv',['deploy.py','--diagnose']), \
        patch('ftplib.FTP.connect',side_effect=ConnectionRefusedError(61,'Connection refused')):
    try:deploy.main()
    except SystemExit as exc:
        assert 'WEB_PORT=8888' in str(exc) and 'FTP connection refused' in str(exc)
    else:raise AssertionError()
for args in (['--apply'],['--diagnose']):
    env={**os.environ,'WEB_PORT':'8888','FTP_PORT':'2121','PS5':'192.168.1.120'}
    proc=subprocess.run([sys.executable,'tools/deploy.py',*args],env=env,capture_output=True,text=True,timeout=3)
    assert proc.returncode!=0 and 'Traceback' not in proc.stderr and 'WEB_PORT' in proc.stderr
print('PASS FTP refusal guidance, conflicting ports and web write prevention')
