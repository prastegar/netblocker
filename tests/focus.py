"""Use the embedded detector worker with a simulated local query and real DNS clients."""
from pathlib import Path
import tempfile, time, socket, struct
import probe

build=Path('build').resolve()

def sample(state,confidence,title,delay=0):
    path=Path(work)/'sample.tmp'
    path.write_text(f'{state} {confidence} {title} {delay}\n')
    path.replace(Path(work)/'sample.txt')

def status(rev,profile,detector,manual=0,errors=0):
    probe.wait(daemon, revision=rev, errors=errors, session=profile, manual=manual, detector=detector)

def manifest(rev,extra=''):
    p=data/'policy.tmp'
    p.write_text(f'netBlocker/2 {rev}\nlist 8 1 0 0 video.txt\nprofile 1 DEMO00001 8 Video profile\nprofile 0 DEMO00002 - Game profile\n'+extra)
    p.replace(data/'policy.txt')
def expect(denied,host='video.example.org'):
    q=struct.pack('!HHHHHH',0x6789,0x100,1,0,0,0)+b''.join(bytes([len(s)])+s.encode() for s in host.split('.'))+b'\0\0\1\0\1'
    client.sendto(q,('127.0.0.1',1053))
    if not denied:
        req,peer=up.recvfrom(1024)
        assert req==q
        up.sendto(q[:2]+b'\x81\x80'+q[4:],peer)
    response=client.recv(1024)
    assert response[3]&15==(3 if denied else 0)
with tempfile.TemporaryDirectory(dir=build) as work:
    data=Path(work)/'netBlocker-data'
    (data/'cache').mkdir(parents=True)
    (data/'cache'/'00000008.txt').write_text('video.example.org\n')
    up=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
    up.bind(('127.0.0.1',19779));up.settimeout(.75)
    client=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);client.settimeout(.5)
    sample(3,2,'DEMO00001')
    manifest(1,'redirect 1 0 DEMO00001 demo.example.org 10.0.0.15 - Local game\n')
    daemon=probe.start(build,work)
    try:
        status(1,1,2);expect(True)
        notices=Path(work)/'profile-notices.txt'
        assert notices.read_text().splitlines()==['Profile active: Video profile (DEMO00001)']
        request=struct.pack('!HHHHHH',1234,256,1,0,0,0)+b'\x04demo\x07example\x03org\0\0\1\0\1'
        client.sendto(request,('127.0.0.1',1053))
        assert client.recv(1024).endswith(socket.inet_aton('10.0.0.15'))
        sample(3,2,'DEMO00002')
        status(1,2,2)
        assert notices.read_text().splitlines()[-1]=='Profile active: Game profile (DEMO00002)'
        expect(False,'demo.example.org');expect(False);expect(True,'x.update.playstation.net')
        probe.wait(daemon,first=2,denied=1,routed=1,second=3)
        sample(3,0,'DEMO00001')
        status(1,0,2);expect(False)
        sample(3,2,'DEMO00001')
        status(1,1,2);expect(True)
        sample(4,2,'DEMO00001')
        status(1,0,2);expect(False)
        sample(3,1,'DEMO00001')
        status(1,1,2);expect(True)
        sample(3,2,'INVALID')
        status(1,0,2);expect(False)
        sample(3,2,'DEMO00001')
        status(1,1,2);expect(True)
        # Keep answering DNS during a slow query, then age out its result.
        sample(3,2,'DEMO00001',2300)
        status(1,0,1);expect(False)
        (Path(work)/'sample.txt').unlink()
        until=time.monotonic()+2.1
        while time.monotonic()<until:
            expect(False)
            time.sleep(.08)
        status(1,0,1);expect(False)
        old=notices.read_text()
        manifest(2,f'session 1 {int(time.time())+3}\n')
        status(2,1,1,1);expect(True)
        status(2,0,1);expect(False)
        assert notices.read_text()==old
        print("PASS automatic title activation notifications and silent manual overrides")
        manifest(3,'profile 1 - 999 Broken reference\n')
        status(2,0,1,errors=1);expect(True,'x.update.playstation.net')
        before=probe.wait(daemon,revision=2,errors=1)
        assert before.first>2 and before.seconds>=1
        data.joinpath('policy.txt').write_text('netBlocker/2 3\nprofile 0 DEMO00002 - Game profile\nprofile 0 DEMO00001 - Video profile\n')
        probe.wait(daemon,revision=3,first=before.second,second=before.first,routed=0)
        daemon.terminate();daemon.wait(timeout=3)
        assert 'example.org' not in (data/'games.txt').read_text()
        daemon=probe.start(build,work)
        probe.wait(daemon,revision=3,first=before.second,second=before.first,routed=0)
        print("PASS counters survive daemon restart and remain keyed by title")
        old=notices.read_text()
        manifest(5,'#netblocker-settings 0 1\n')
        status(5,0,1)
        sample(3,2,'DEMO00001')
        status(5,1,2)
        assert notices.read_text()==old
        data.joinpath('policy.txt').write_text('netBlocker/2 4\n')
        status(4,0,0);expect(False)
        probe.wait(daemon,first=0,second=0,seconds=0)
    finally:
        daemon.terminate();daemon.wait(timeout=3)

print("PASS  automatic title switching, suspension, low-confidence state, invalid IDs, delayed or unavailable detector, timed override and rollback")
