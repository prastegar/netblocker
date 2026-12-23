"""Exercise the paired title's actual wire protocol against the DNS worker."""
import os, socket, struct, subprocess, tempfile, time
from pathlib import Path
build=Path("build").resolve()
token=(build/"pairing.h").read_text().split('"')[1].encode()
addr=('127.0.0.1',19780)
def connect():
    return socket.create_connection(addr,timeout=3)
def read(s,size):
    b=bytearray()
    while len(b)<size:
        chunk=s.recv(size-len(b))
        assert chunk
        b.extend(chunk)
    return b
def header(kind,n,seq):
    return struct.pack('!4sHHII',b'NBIP',1,kind,n,seq)
hello=b'NBD1'+token+b'\0'
def pair():
    s=connect()
    s.sendall(header(1,len(hello),0)+hello)
    assert read(s,16)==header(2,0,0)
    return s
from weakref import WeakKeyDictionary
sequence=WeakKeyDictionary()
def frame(s,key=0):
    seq=sequence[s]=sequence.get(s,0)+1
    s.sendall(header(5,1,seq)+bytes([key]) if key else header(3,0,seq))
    magic,version,kind,size,rid=struct.unpack('!4sHHII',read(s,16))
    assert magic==b'NBIP' and version==1 and rid==seq
    if kind in (6,7):
        assert size==0
        return -1 if kind==7 else 0
    assert kind==4 and 4<=size<=1024*1024
    payload=read(s,size)
    assert payload[:4]==b'\0\0\0\6'
    return size
def dns(domain,ipv6=False):
    q=struct.pack('!HHHHHH',2359,256,1,0,0,0)+b''.join(bytes([len(x)])+x.encode() for x in domain.split('.'))+b'\0\0\1\0\1'
    with socket.socket(socket.AF_INET6 if ipv6 else socket.AF_INET,socket.SOCK_DGRAM) as d:
        d.settimeout(.75)
        d.sendto(q,('::1' if ipv6 else '127.0.0.1',1053))
        data=d.recv(1024)
        assert data[3]&15==3 and data[12:]==q[12:]
with tempfile.TemporaryDirectory(dir=build) as temp:
    root=Path(temp)/'netBlocker-data'
    bundled=os.environ.get('NB_TEST_BUNDLE')
    if bundled:
        import shutil
        root.mkdir()
        daemon=root/'netBlocker.elf'
        shutil.copyfile(bundled,daemon)
        daemon.chmod(0o755)
    else:
        daemon=build/'netblockerd'
    # The signed fixture must not contact a public release host.
    env=dict(os.environ)
    if bundled: env.update(https_proxy="http://127.0.0.1:1",no_proxy="",NO_PROXY="")
    d=subprocess.Popen([daemon],cwd=temp,env=env)
    try:
        for i in range(100):
            assert d.poll() is None
            try:
                s=connect()
                break
            except OSError:time.sleep(.02)
        else:raise RuntimeError('No dashboard socket')
        with s:
            # Partial unauthenticated input must not stall DNS service.
            s.sendall(header(1,len(hello),0)+b'NBD1')
            time.sleep(.15)
            dns('fuk01.ps5.update.playstation.net')
            s.sendall(b'0'*64+b'\0')
            assert read(s,16)==header(8,0,0)
        def verify_handshake(expected):
            if not bundled:return
            identity='Build ID '+(build/'pairing.h').read_text().split('"')[3]
            assert identity in (root/'install.log').read_text()
            for _ in range(60):
                log=(root/'service.log').read_text()
                if 'Last dashboard handshake: '+expected in log:
                    assert identity in log and token.decode() not in log
                    return
                time.sleep(.05)
            raise AssertionError('missing handshake result '+expected)
        verify_handshake('build token rejected')
        with pair() as s:
            assert frame(s)>0
            verify_handshake('accepted')
            s.sendall(header(5,1,2)+b'\xff')
            assert s.recv(1)==b''
        for bad in [header(3,0,2),header(5,1024*1024+1,1),header(4,0,1),
                    header(5,0,1),b'NBD1'+bytes(12),b'NBIP'+bytes(12)]:
            with pair() as s:
                s.sendall(bad)
                assert not s.recv(1)
        with pair() as s:
            assert frame(s)>0 and frame(s)==0
        if bundled:
            assert 'presets 7' in (root/'policy.txt').read_text()
            assert 'Media files verified' in (root/'install.log').read_text()
            assert (Path(temp)/'homebrew/PPSA48753/eboot.bin').is_file()
            with pair() as s:
                for key in [11,2,5,6]:assert frame(s,key)
            assert (root/'auto-install').read_bytes()==b'1'
        else:
            assert not (root/'policy.txt').exists()
        (root/'import'/'hosts.txt').write_text('ads.example.org\n')
        with pair() as s:
            assert frame(s)>0
            for key in [10,10,5]:assert frame(s,key)
            assert frame(s,5)>0
            assert frame(s)>0
            assert 'hosts.txt' in (root/'policy.txt').read_text()
            assert frame(s,6)
            assert frame(s,5)==-1
        time.sleep(.7)
        dns('ads.example.org')
        saved=(root/'policy.txt').read_bytes()
        subprocess.run([build/'codec','start'],check=True,cwd=temp,timeout=7)
        for ipv6 in (False,True):dns('fuk01.ps5.update.playstation.net',ipv6)
        dns('ads.example.org')
        subprocess.run([build/'codec','report'],check=True,cwd=temp,timeout=7)
        assert saved==(root/'policy.txt').read_bytes()
        subprocess.run([build/'codec','session'],check=True,cwd=temp,timeout=7)
        if os.environ.get('NB_SDL_TEST'):
            subprocess.run([build/'netBlocker','--smoke'],check=True,cwd=temp,timeout=10)
        dns('ads.example.org')
        print('PASS wrong build, invalid input, controller import, live DNS, reopen and exit')
    finally:
        d.terminate()
        d.wait(timeout=6)

# These are ordinary local sockets, with no NanoDNS process or configuration.
def wait_for(predicate, description):
    until=time.monotonic()+7
    while time.monotonic()<until:
        assert d.poll() is None
        if predicate(): return
        time.sleep(.04)
    raise AssertionError(description)

def port_taken(family,ip):
    import errno
    with socket.socket(family,socket.SOCK_DGRAM) as probe:
        try:probe.bind((ip,1053))
        except OSError as err:
            if err.errno==errno.EADDRINUSE:return True
            raise
        return False

def dashboard_ready():
    try:
        with pair() as s:return bool(frame(s))
    except OSError:return False

with tempfile.TemporaryDirectory(dir=build) as temp, \
        socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as v4, \
        socket.socket(socket.AF_INET6,socket.SOCK_DGRAM) as v6, \
        socket.socket(socket.AF_INET,socket.SOCK_STREAM) as tcp:
    root=Path(temp)/'netBlocker-data'
    v4.bind(('127.0.0.1',1053))
    v6.bind(('::1',1053))
    tcp.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
    tcp.bind(addr)
    tcp.listen()
    daemon=build/'netblockerd'
    if bundled:
        root.mkdir()
        daemon=root/'netBlocker.elf'
        shutil.copyfile(bundled,daemon)
        daemon.chmod(0o755)
    # The signed fixture must not contact a public release host.
    env=dict(os.environ)
    if bundled: env.update(https_proxy="http://127.0.0.1:1",no_proxy="",NO_PROXY="")
    d=subprocess.Popen([daemon],cwd=temp,env=env)
    try:
        if bundled:
            def status_has(s):
                log=root/'service.log'
                return log.exists() and s in log.read_text()
            wait_for(lambda:status_has('TCP 19780  address in use'),'missing TCP error')
            verified=(root/'install.log').read_text()
            assert 'Media files verified' in verified
            assert (Path(temp)/'homebrew/PPSA48753/sce_sys/param.json').is_file()
            assert (root/'service.log').read_text().count('address in use')==3
            # A second launch cannot replace the title or change the logs.
            previous=(root/'install.log').stat().st_mtime_ns
            sp=subprocess.run([daemon],cwd=temp,timeout=3,capture_output=True,check=True)
            assert b'already running' in sp.stderr and previous==(root/'install.log').stat().st_mtime_ns
        else:
            wait_for(lambda:(root/'service.lock').exists(),'no guard')
        tcp.close()
        wait_for(dashboard_ready,'dashboard did not recover while DNS ports were occupied')
        with pair() as s:
            assert frame(s)>0
            # Continue, change tabs and come back, then use Triangle and Retry.
            for key in [4,5,10,9,8]:assert frame(s,key)
            v4.close()
            assert frame(s,5)
            wait_for(lambda:port_taken(socket.AF_INET,'127.0.0.1'),'IPv4 retry failed')
            dns('ps5.update.playstation.net')
            if bundled:
                assert status_has('IPv4 UDP 1053  listening') and status_has('IPv6 UDP 1053  address in use')
        v6.close()  # No controller connected. Recovery still runs.
        wait_for(lambda:port_taken(socket.AF_INET6,'::1'),'IPv6 automatic retry failed')
        dns('ps5.update.playstation.net',True)
        dns('telemetry-console.api.playstation.com')
        if bundled:
            wait_for(lambda:status_has('All local listeners ready'),'missing recovery log')
            assert (root/'install.log').read_text()==verified
        with pair() as s:
            assert frame(s)>0
            assert frame(s,6)
            assert frame(s,5)==-1
        print('PASS busy dashboard, IPv4/IPv6 conflicts, retry, closed-dashboard recovery and DNS filtering')
    finally:
        d.terminate()
        d.wait(timeout=6)

if bundled:
    with tempfile.TemporaryDirectory(dir=build) as temp:
        dest=Path(temp)
        root=dest/'netBlocker-data'
        root.mkdir()
        daemon=root/'netBlocker.elf'
        shutil.copyfile(bundled,daemon)
        daemon.chmod(0o755)
        d=subprocess.Popen([daemon],cwd=temp,env={**os.environ,'NB_SIMULATE_STARTUP':'1'})
        try:
            wait_for(lambda:status_has('Network initialization failed'),'missing network failure')
            assert (dest/'homebrew/PPSA48753/eboot.bin').is_file()
            assert 'Media files verified' in (root/'install.log').read_text()
            (dest/'network-ready').touch()
            wait_for(lambda:status_has('IPv4 UDP 1053  permission denied'),'missing permission diagnostic')
            assert 'address in use' not in (root/'service.log').read_text()
            assert 'bind' in (root/'service.log').read_text()
            assert 'Media files verified' in (root/'install.log').read_text()
            dns('ps5.update.playstation.net',True)
            with pair() as s:
                assert frame(s)>0
                (dest/'allow-bind').touch()
                assert frame(s,5)
                wait_for(lambda:status_has('All local listeners ready'),'permission recovery failed')
                dns('ps5.update.playstation.net')
            print('PASS offline Media install before network startup, IPv4 permission denial and recovery')
        finally:
            d.terminate()
            d.wait(timeout=6)
