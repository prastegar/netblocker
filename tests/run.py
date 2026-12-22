"""Integration suite. Uses a loopback-only fake recursive resolver."""
import os, socket, struct, subprocess, tempfile
import probe
from pathlib import Path
build = Path('build').resolve()
def question(name, qtype=1, tx=4242):
    labels = b''.join(bytes([len(s)]) + s.encode('ascii') for s in name.split('.'))
    return struct.pack('!HHHHHH',tx,0x100,1,0,0,0)+labels+b'\0'+struct.pack('!HH',qtype,1)
def update(text):
    p=Path('netBlocker-data/policy.txt')
    p.with_suffix('.tmp').write_text(text)
    os.replace(p.with_suffix('.tmp'),p)
def wait_status(rev, error=0):
    return probe.wait(daemon, revision=rev, errors=error)
def blocked(host,kind=1, sock=None):
    s=sock or client
    s.sendto(question(host,kind),('::1' if sock else '127.0.0.1',1053))
    b=s.recv(512)
    assert b[3]&15==3 and b[2]&128 and b[12:]==question(host,kind)[12:]
def forwarded(host):
    q=question(host)
    client.sendto(q,('127.0.0.1',1053))
    data,addr=upstream.recvfrom(1024)
    assert data==q
    upstream.sendto(q,addr)  # malformed reply, must be ignored
    answer=q[:2]+b'\x81\x80'+q[4:6]+b'\x00\x01'+q[8:]+bytes.fromhex('c00c000100010000000a0004c0000201')
    upstream.sendto(answer,addr)
    assert client.recv(1024)==answer
with tempfile.TemporaryDirectory(dir=build) as temp:
    subprocess.run([build/'unit'],cwd=temp,check=True)
    subprocess.run([build/'bench'],cwd=temp,check=True)
with tempfile.TemporaryDirectory(dir=build) as temp:
    subprocess.run([build/'profiles'],cwd=temp,check=True)
with tempfile.TemporaryDirectory(dir=build) as temp:
    orig=os.getcwd()
    os.chdir(temp)
    client=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);client.settimeout(.35)
    upstream=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
    upstream.bind(('127.0.0.1',19779));upstream.settimeout(.6)
    daemon=probe.start(build)
    try:
        wait_status(1)
        blocked('fuk01.ps5.update.playstation.net')
        blocked('telemetry-console.api.playstation.com')
        blocked('smetrics.aem.playstation.com',28)
        blocked('ps5.np.playstation.net')
        blocked('x.update.playstation.net',28)
        blocked('X.UpDate.PlayStation.net',65)
        with socket.socket(socket.AF_INET6,socket.SOCK_DGRAM) as v6:
            v6.settimeout(.6)
            blocked('x.update.playstation.net',28,v6)
        forwarded('example.org')
        update('netBlocker/2 2\nmode 1\n')
        wait_status(2)
        blocked('example.org')
        update('netBlocker/2 3\nbroken policy\n')
        wait_status(2,1)
        blocked('example.org')
        update('netBlocker/2 4\nmode 2\n')
        wait_status(4)
        forwarded('ps5.update.playstation.net')
        update('netBlocker/2 5\nallow safe.update.playstation.net\n')
        wait_status(5)
        forwarded('safe.update.playstation.net')
        blocked('still.update.playstation.net')
        probe.wait(daemon,revision=5,errors=0,count=13,blocked=10,failed=0)
        print('PASS  real IPv4/IPv6 UDP, A/AAAA/HTTPS filtering, forwarding, live reload and invalid-policy retention')
    finally:
        daemon.terminate();daemon.wait(timeout=3)
        os.chdir(orig)
for seq in ([],[11],[11,2,2,5],[10],[10,10],[10,10,4,5],[9],[9,5],[6],[4,5],[9,2],[9,2,5,2],[9,2,8],[10,10,10],[10,10,10,5]):
    frame = subprocess.check_output([build/'screen',*map(str,seq)])
    assert frame.startswith(b'P6\n1920 1080\n255\n') and len(frame)==1920*1080*3+len(b"P6\n1920 1080\n255\n")
print('PASS  fifteen controller-driven views rendered')

for width,height in [(1280,720),(1366,768),(2560,1440),(3840,2160),(800,600)]:
    env=dict(os.environ,NB_SCREEN=f"{width}x{height}")
    frame=subprocess.check_output([build/'screen'],env=env)
    head=f'P6\n{width} {height}\n255\n'.encode()
    assert frame.startswith(head) and len(frame)==len(head)+width*height*3
    assert b'\xf3\xf8\xff' in frame and b'\x64\xf3\xcb' in frame
print('PASS native-size rendering through 4K')
