"""Link real host executables around a synthetic Media title. No PS5 SDK or live GitHub."""
from pathlib import Path
import hashlib
import json
import os
import shlex
import shutil
import socketserver
import ssl
import stat
import subprocess as sp
import sys
import tempfile
import threading
import zipfile

sys.path.insert(0,str(Path('tools/title').resolve()))
import package as pkg

project=Path.cwd()
assets={}
requests=[]

def headers(s):
    data=b''
    while b'\r\n\r\n' not in data:
        buf=s.recv(4096)
        if not buf:break
        data+=buf
    return data

class Proxy(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.settimeout(4)
        connect=headers(self.request)
        assert connect.startswith(b'CONNECT ')
        self.request.sendall(b'HTTP/1.1 200 Connection established\r\n\r\n')
        try:
            with tls.wrap_socket(self.request,server_side=True) as s:
                req=headers(s)
                if not req:return
                path=req.split(b' ')[1].decode()
                requests.append(path)
                status='200 OK'
                if path.startswith('/fixture/netBlocker/releases/latest/download/'):
                    status='302 Found\r\nLocation: https://release-assets.githubusercontent.com/'+path.split('/')[-1]
                    body=b''
                else:
                    body=assets[path]
                s.sendall(f'HTTP/1.1 {status}\r\nContent-Length: {len(body)}\r\nConnection: close\r\n\r\n'.encode()+body)
        except (ssl.SSLError,ConnectionResetError,BrokenPipeError):
            pass

with tempfile.TemporaryDirectory(dir=project/'build') as tmp:
    work=Path(tmp)
    os.environ['HOME']=str(work)
    os.environ['NB_REPOSITORY']='fixture/netBlocker'
    backend=work/'backend'
    b=backend/'build'
    b.mkdir(parents=True)
    detector=backend/'game-state'
    detector.mkdir()
    (detector/'LICENSE').write_text('simulated detector notice')
    (detector/'REVISION').write_text('b'*40)
    t=work/'title'
    app=t/'dist'/pkg.TITLE
    (app/'sce_module').mkdir(parents=True)
    (t/'src').mkdir()
    (t/'runtime').mkdir()
    for name in ['LICENSE','THIRD_PARTY_NOTICES.md']:(t/name).write_text('fixture')
    for p in (b,t/'src'):shutil.copyfile('build/pairing.h',p/'pairing.h')
    shutil.copytree('native/sce_sys',app/'sce_sys')
    shutil.copyfile(app/'sce_sys/pic0.dds',app/'sce_sys/pic1.dds')
    (app/'eboot.bin').write_bytes(bytes.fromhex('4f153d1d')+bytes(4096))
    reference=t/'runtime/libc.prx'
    reference.write_bytes(b'PRX fixture'+bytes(8192))
    module=app/'sce_module/libc.prx'
    shutil.copyfile(reference,module)
    (app/'sce_module/extra.sprx').write_bytes(b'optional test module')
    (app/'sce_module/notes.txt').write_bytes(b'plain data')
    rev='a'*40
    out=work/'release'
    ca=work/'ca.pem'
    sp.run(['openssl','req','-x509','-newkey','rsa:2048','-keyout','server.key','-out','ca.pem',
            '-days','1','-nodes','-subj','/CN=github.com','-addext',
            'subjectAltName=DNS:github.com,DNS:release-assets.githubusercontent.com,DNS:lists.example.org'],
           cwd=work,check=True,stderr=sp.DEVNULL)
    tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(ca,work/'server.key')
    pkg.embed(work,ca,rev)
    def compile_host(version):
        opts=shlex.split(sp.check_output(['pkg-config','--cflags','--libs','libcurl','openssl','zlib'],text=True))
        sp.run([*shlex.split(os.environ.get('CC','cc')), '-O2','-Wall','-Wextra','-Werror','-std=c11',
                '-D_POSIX_C_SOURCE=200809L','-DNB_BUNDLE',f'-DNB_VERSION="{version}"','-Ibuild','-I'+str(project/'src'),
                project/'tests/bundle.c',*[project/'src'/(x+'.c') for x in ('installer','updates','storage','routing','policy','import','display','protocol')],
                'build/bundle.c','build/blobs.S','-pthread',*opts,'-o',b/pkg.ELF],cwd=backend,check=True)
    compile_host(pkg.VERSION)
    pkg.finish(work,out)
    elf=out/pkg.ELF
    original=elf.read_bytes()
    signature=(out/pkg.UPDATE).read_bytes()
    assert hashlib.sha256(original).hexdigest()==(out/(pkg.ELF+'.sha256')).read_text().split()[0]
    assert len(signature)==128 and signature in original and ca.read_bytes() in original
    def reject():
        try:pkg.paired_files(work,rev)
        except (ValueError,FileNotFoundError):pass
        else:raise AssertionError('bad title accepted')
        assert elf.read_bytes()==original
    param=app/'sce_sys/param.json'
    raw=param.read_bytes()
    expected=json.loads(raw)
    assert expected['downloadDataSize']==256 and type(expected['downloadDataSize']) is int
    for bad_size in [64, 65536, '256', 256.0, None]:
        param.write_text(json.dumps({**expected,'downloadDataSize':bad_size}))
        try:pkg.metadata(param)
        except ValueError as exc:assert 'downloadDataSize' in str(exc)
        else:raise AssertionError('bad size accepted')
        reject()
    param.write_bytes(raw)
    print('PASS reject invalid download area sizes in title source and generated package')
    module.write_bytes(reference.read_bytes()[:-1]+b'x')
    reject()
    module.write_bytes(b'')
    reject()
    shutil.copyfile(reference,module)
    unexpected=app/'sce_sys/unexpected.elf'
    unexpected.write_bytes(b'fixture')
    reject()
    unexpected.unlink()
    title=(app/'eboot.bin').read_bytes()
    (app/'eboot.bin').write_bytes(original)
    reject()
    (app/'eboot.bin').write_bytes(title)
    (t/'src/pairing.h').write_text('wrong pair')
    reject()
    shutil.copyfile(b/'pairing.h',t/'src/pairing.h')
    print('PASS native runtime integrity, title identity, ELF checks and pairing')
    root=work/'netBlocker-data'
    target=work/'homebrew'/pkg.TITLE
    live=root/pkg.ELF
    env={}
    elf.chmod(0o755)
    def run(arg,fail=False,exe=elf,mask=-1):
        proc=sp.run([exe,arg],cwd=work,env=env,capture_output=True,timeout=20,text=True,umask=mask)
        assert proc.returncode==int(fail),(arg,proc)
        return proc.stdout
    def mode(p):
        return stat.S_IMODE(p.stat().st_mode)
    run('install',mask=0o022)
    files=pkg.paired_files(work,rev)
    terms=Path('LICENSE').read_bytes()
    assert terms.strip() and (target/'assets/BUILD.txt').read_bytes().endswith(b'\n'+terms)
    assert files['assets/Inter-OFL.txt']==Path('fonts/OFL.txt').read_bytes()
    assert files['assets/native-LICENSE']==(t/'LICENSE').read_bytes()
    assert files['assets/native-NOTICES.md']==(t/'THIRD_PARTY_NOTICES.md').read_bytes()
    assert files['assets/PS-Game-State-Lib-LICENSE.txt']==b'simulated detector notice'
    assert files['assets/PS-Game-State-Lib.txt'].strip().endswith(b'/'+b'b'*40)
    for name,content in files.items():
        assert (target/name).read_bytes()==content
    boot=target/'eboot.bin'
    libc=target/'sce_module/libc.prx'
    def verify_modes():
        for name in ['eboot.bin','sce_module/libc.prx','sce_module/extra.sprx']:
            assert mode(target/name)==0o755,(name,oct(mode(target/name)))
        for name in ['sce_module/notes.txt','sce_sys/param.json','assets/BUILD.txt']:
            assert mode(target/name)==0o644,(name,oct(mode(target/name)))
        for name in ['','sce_module','sce_sys','assets']:
            assert mode(target/name)==0o755,(name,oct(mode(target/name)))
    verify_modes()
    assert not list(root.glob('*.crt'))
    policy=root/'policy.txt'
    policy.write_bytes(b'keep settings')
    (root/'cache/list').write_bytes(b'keep list')
    inode=boot.stat().st_ino
    run('install')
    assert boot.stat().st_ino==inode
    # Keep identity and settings across the older reservation change and
    # both the protocol and dashboard diagnostics upgrades.
    installed=target/'sce_sys/param.json'
    inbox=root/'import'/'example.txt'
    inbox.write_bytes(b'example.org\n')
    for version,size in [('01.003.001',64),('01.003.003',256),('01.004.000',256),('01.004.001',256),('01.004.002',256),('01.005.000',256),('01.006.000',256),('01.007.000',256),('01.007.001',256),('01.008.000',256),('01.009.000',256),('01.010.000',256),('01.010.001',256)]:
        old_meta={**expected,'downloadDataSize':size,'contentVersion':version}
        installed.write_text(json.dumps(old_meta))
        boot.write_bytes(b'previous managed dashboard')
        run('install')
        verify_modes()
        assert boot.read_bytes()==title
        assert json.loads(installed.read_bytes())==expected
        assert json.loads((root/'title.old/sce_sys/param.json').read_bytes())==old_meta
        assert (root/'title.old/eboot.bin').read_bytes()==b'previous managed dashboard'
        assert policy.read_bytes()==b'keep settings' and (root/'cache/list').read_bytes()==b'keep list'
        assert inbox.read_bytes()==b'example.org\n'
        status=(root/'install.log').read_text()
        assert ('contentVersion '+expected['contentVersion']) in status and 'downloadDataSize 256 MiB' in status
        print('PASS managed upgrade from', version, 'with backup, policy, imports, cache and verified title log')
    # 0.3.1 wrote the correct bytes with mode 0644. A loader can also
    # supply a restrictive umask. Neither should prevent the next launch.
    libc.chmod(0o644)
    run('install',mask=0o077)
    verify_modes()
    assert libc.read_bytes()==reference.read_bytes()
    assert mode(root/'title.old/sce_module/libc.prx')==0o644
    boot.chmod(0o644)
    run('install')
    verify_modes()
    (target/'sce_module').chmod(0o700)
    run('install')
    verify_modes()
    # A user tried a recursive 0777 change to troubleshoot a launch error.
    # A subsequent start must restore all staged paths without changing policy.
    for path in [target, *target.rglob('*')]:
        path.chmod(0o777)
    run('install',mask=0o022)
    verify_modes()
    assert mode(target/'.netblocker-owner')==0o644
    assert all(not mode(p)&0o022 for p in [target, *target.rglob('*')])
    assert policy.read_bytes()==b'keep settings'
    print('PASS recursive 0777 restored on the active managed title without changing policy')
    print('PASS executable Media modules, restricted umask, mode-only repair and readable data')
    boot.write_bytes(b'damaged')
    run('install')
    assert boot.read_bytes()==title
    shutil.rmtree(root/'title.old')
    target.rename(root/'title.old')
    (root/'title.new').mkdir()
    run('install')
    assert boot.read_bytes()==title
    extra=target/'user.txt'
    extra.write_text('leave me alone')
    run('install',fail=True)
    assert extra.read_text()=='leave me alone'
    extra.unlink()
    boot.unlink()
    boot.symlink_to(policy)
    run('install',fail=True)
    boot.unlink()
    run('install')
    (target/'.netblocker-owner').unlink()
    run('install',fail=True)
    assert boot.read_bytes()==title
    assert policy.read_bytes()==b'keep settings' and (root/'cache/list').read_bytes()==b'keep list'
    print('PASS offline install, no-op relaunch, repair, interrupted swap recovery, foreign file and symlink protection')
    target.rename(work/'unmanaged-title')
    with zipfile.ZipFile(out/pkg.store_zip.ARCHIVE) as archive:
        archive.extractall(target.parent)
        for entry in archive.infolist():
            (target.parent/entry.filename).chmod(stat.S_IMODE(entry.external_attr >> 16))
    marker=target/pkg.store_zip.MARKER
    assert {str(p.relative_to(target)): p.read_bytes() for p in target.rglob('*') if p.is_file()} == {
        **files, pkg.store_zip.MARKER: pkg.TITLE.encode()}
    verify_modes()
    inode=boot.stat().st_ino
    run('install')
    assert 'Store dashboard verified' in (root/'install.log').read_text()
    assert boot.stat().st_ino==inode and not (target/'.netblocker-owner').exists()
    boot.write_bytes(b'other build')
    run('install',fail=True)
    assert boot.read_bytes()==b'other build' and 'Store dashboard mismatch' in (root/'install.log').read_text()
    boot.write_bytes(title)
    boot.chmod(0o644)
    run('install',fail=True)
    assert mode(boot)==0o644
    boot.chmod(0o755)
    marker.write_bytes(b'corrupt')
    run('install',fail=True)
    assert marker.read_bytes()==b'corrupt'
    marker.write_bytes(pkg.TITLE.encode())
    run('install')
    print('PASS paired store ZIP, permissions and read-only validation of incorrect builds and markers')
    key=pkg.channel()[1]
    major,minor,patch=pkg.version_numbers(pkg.VERSION)
    version=f'{major}.{minor+1}.0'
    compile_host(version)
    upgrade,record=pkg.seal((b/pkg.ELF).read_bytes(),key,version)
    assets.update({'/netBlocker.update':record,'/netBlocker.elf':upgrade,'/list':b'tracker.example.org\n'})
    with socketserver.TCPServer(('127.0.0.1',0),Proxy) as srv:
        thread=threading.Thread(target=srv.serve_forever,daemon=True)
        thread.start()
        env['https_proxy']='http://127.0.0.1:%s'%srv.server_address[1]
        assert 'tracker.example.org' in run('list')
        assert 'managed=0' in run('ci') and not live.exists()
        live.write_bytes(original)
        live.chmod(0o755)
        before=len(requests)
        pref=root/'auto-install'
        pref.write_bytes(b'1')
        result=run('scair')
        assert all(field in result for field in ('managed=0','available=1','automatic=0','pending=0')),result
        assert live.read_bytes()==original and pref.read_bytes()==b'1'
        assert '/netBlocker.elf' not in requests[before:] and not (root/'previous.bin').exists()
        assert boot.stat().st_ino==inode and policy.read_bytes()==b'keep settings'
        marker.unlink()
        run('install',fail=True)
        assert 'managed=0' in run('sai') and live.read_bytes()==original
        assert pref.read_bytes()==b'1' and '/netBlocker.elf' not in requests[before:]
        marker.write_bytes(pkg.TITLE.encode())
        pref.unlink()
        target.rename(work/'store-title')
        run('install')
        print('PASS store update alerts with install, rollback and preference writes disabled')
        before=len(requests)
        # The legacy auto-check preference must never grant install consent.
        (root/'auto-check').write_bytes(b'1')
        pref=root/'auto-install'
        assert 'automatic=0' in run('od') and len(requests)==before
        result=run('dooh')
        assert 'automatic=0' in result and 'available=1' in result
        assert result.count('NOTICE ')==1 and 'now or later' in result
        assert len(requests)==before+4 and live.read_bytes()==original
        assert not pref.exists()
        # A failed check is retried in 30 minutes. No duplicate attempts while idle.
        assets['/netBlocker.update']=b'bad'
        before=len(requests)
        assert 'available=0' in run('ssot') and len(requests)==before+4
        assets['/netBlocker.update']=record
        # Auto-install verifies the ELF, rejects damage and retries on schedule.
        assets['/netBlocker.elf']=upgrade[:-1]
        before=len(requests)
        result=run('aot')
        assert 'automatic=1' in result and 'pending=0' in result
        assert result.count('NOTICE ')==1 and len(requests)==before+8
        assert live.read_bytes()==original and pref.read_bytes()==b'1'
        assets['/netBlocker.elf']=upgrade
        # Unmanaged installations can receive alerts but never install.
        live.rename(root/'loader-copy')
        result=run('sa')
        assert 'managed=0' in result and 'through your loader' in result and not live.exists()
        assert 'automatic=0' in result and pref.read_bytes()==b'1'
        (root/'loader-copy').rename(live)
        before=len(requests)
        result=run('shc')
        assert 'pending=1' in result and 'Restart' in result and len(requests)==before+4
        assert live.read_bytes()==upgrade and (root/'previous.bin').read_bytes()==signature+original
        assert 'pending=1' in run('r',exe=live)
        assert live.read_bytes()==original and pref.read_bytes()==b'0'
        assert 'pending=0' in run('s') and live.read_bytes()==original
        # Enable with no new release, then explicitly disable again.
        assets['/netBlocker.update']=signature
        assert 'automatic=1' in run('a')
        assert 'automatic=0' in run('a')
        assert pref.read_bytes()==b'0'
        print('PASS scheduler, prompt notice, auto-install, loader-only alerts and rollback disables automatic installs')
        assets['/netBlocker.update']=record[:-1]+bytes([record[-1]^1])
        assert 'Signature check failed' in run('ci') and live.read_bytes()==original
        assets['/netBlocker.update']=signature
        assert 'No newer' in run('ci') and live.read_bytes()==original
        assets['/netBlocker.update']=record+b'x'
        assert 'available=0' in run('ci')
        assets['/netBlocker.update']=record
        for bad in [upgrade[:-1],upgrade[:-1]+bytes([upgrade[-1]^1]),original]:
            assets['/netBlocker.elf']=bad
            assert 'pending=0' in run('ci') and live.read_bytes()==original
        assets['/netBlocker.elf']=upgrade
        live.write_bytes(original[:-1])
        assert 'managed=0' in run('ci') and live.read_bytes()==original[:-1]
        live.write_bytes(original)
        assert 'pending=1' in run('ci') and live.read_bytes()==upgrade
        backup=root/'previous.bin'
        previous=backup.read_bytes()
        backup.write_bytes(previous[:-1])
        assert 'previous=0' in run('r',exe=live) and live.read_bytes()==upgrade
        backup.write_bytes(previous)
        assert 'pending=1' in run('r',exe=live) and live.read_bytes()==original
        assert policy.read_bytes()==b'keep settings' and (root/'cache/list').read_bytes()==b'keep list'
        srv.shutdown()
        thread.join()
    print('PASS embedded TLS, opt-in installs, signed upgrades, corrupt and stale releases, verified rollback')
    # Exercise the complete packaged service with its normal event loops.
    for name in ['src','tools','fonts','tests','VERSION','Makefile']:
        (backend/name).symlink_to(project/name)
    sp.run(['make','-C',backend,'build/testbundle'],check=True)
    pkg.finish(work,out)
    sp.run([sys.executable,'tests/dashboard.py'],env={**os.environ,'NB_TEST_BUNDLE':str(elf)},check=True)
    print('PASS integrated offline bootstrap, defaults, DNS and update controls')
    os.environ.pop('NB_REPOSITORY')
    pkg.embed(work,ca,rev)
    compile_host(pkg.VERSION)
    pkg.finish(work,out)
    elf.chmod(0o755)
    assert not (out/pkg.UPDATE).exists() and 'enabled=0' in run('ci')
    print('PASS offline-only build disables updates and removes stale release metadata')
