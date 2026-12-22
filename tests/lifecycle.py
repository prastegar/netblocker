"""Exercise foreground teardown on the SDL main thread with real sockets."""
from contextlib import contextmanager
from pathlib import Path
import socket
import os
import struct
import subprocess
import tempfile
import time

build = Path('build').resolve()
addr = ('127.0.0.1', 19780)

@contextmanager
def process(*args,env=None):
    with subprocess.Popen(args, env=env, stdin=subprocess.PIPE, stderr=subprocess.PIPE) as p:
        try:
            yield p
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()

def shutdown(p, command):
    assert p.poll() is None
    p.stdin.write(command)
    p.stdin.flush()
    # A stalled handshake has a 3 s timeout. Cancellation must beat it.
    assert p.wait(timeout=2) == 0
    log = p.stderr.read().decode()
    trace=log
    for stage in ('joining transport', 'transport stopped', 'controller cleanup complete',
                  'releasing graphics', 'destroying window', 'SDL shutdown',
                  'network shutdown', 'returning from main'):
        before, match, log = log.partition('Dashboard: ' + stage)
        assert match, (stage, before)
    return trace

with process(build/'lifecycle') as client:
    time.sleep(.35)
    shutdown(client, b'B')
print('PASS Circle on the waiting screen')

with process(build/'lifecycle',env=dict(os.environ,NB_DENY_CONNECT='1')) as client:
    time.sleep(.55)
    trace=shutdown(client,b'B')
    assert 'Connect / permission denied' in trace and 'rejected this build' not in trace,trace

with socket.create_server(addr) as listener:
    listener.settimeout(4)
    for length in (0,1):
        with process(build/'lifecycle') as client, listener.accept()[0] as peer:
            peer.settimeout(2)
            assert peer.recv(85,socket.MSG_WAITALL).startswith(b'NBIP')
            peer.sendall(struct.pack('!4sHHII',b'NBIP',1,8,length,0)+bytes(length))
            time.sleep(.35)
            trace=shutdown(client,b'B')
            assert ('Service rejected this build' in trace)==(length==0),trace
            if length: assert 'incompatible data' in trace,trace
print('PASS permission denial, explicit build mismatch and malformed handshake are distinct')

with socket.create_server(addr) as listener:
    listener.settimeout(4)
    for command in (b'B', b'T'):
        with process(build/'lifecycle') as client, listener.accept()[0] as peer:
            peer.settimeout(2)
            assert peer.recv(85, socket.MSG_WAITALL).startswith(b'NBIP')
            shutdown(client, command)
            assert peer.recv(1) == b''
print('PASS Circle and app termination during a stalled pairing exchange')

with tempfile.TemporaryDirectory(dir=build) as temp, socket.create_server(addr) as listener:
    with subprocess.Popen([build/'staged-title','--smoke'], cwd=temp, stderr=subprocess.PIPE) as client:
        try:
            # Start the service after deliberately closing the first connection.
            listener.settimeout(4)
            with listener.accept()[0] as peer:
                peer.settimeout(2)
                assert peer.recv(85, socket.MSG_WAITALL).startswith(b'NBIP')
            listener.close()
            with subprocess.Popen([build/'netblockerd'], cwd=temp) as service:
                try:
                    assert client.wait(timeout=8) == 0, client.stderr.read()
                    assert b'Dashboard transport error' in client.stderr.read()
                finally:
                    service.terminate()
                    service.wait(timeout=4)
        finally:
            if client.poll() is None:
                client.kill()
print('PASS foreground reconnect after a broken handshake')

# The console title delegates process lifetime to the shell. Run that
# entry point against host SDL and check it remains interactive on Circle.
import select

def expect_stage(p, marker):
    deadline=time.monotonic()+4
    trace=b''
    while marker not in trace:
        left=deadline-time.monotonic()
        assert left>0 and select.select([p.stderr],[],[],left)[0], (marker,trace)
        chunk=os.read(p.stderr.fileno(),4096)
        assert chunk, (marker,trace)
        trace+=chunk
    assert b'returning from main' not in trace
    return trace

def press(p, button, marker):
    p.stdin.write(button)
    p.stdin.flush()
    trace=expect_stage(p,marker)
    assert p.poll() is None
    if button!=b'T':
        assert b'joining transport' not in trace and b'SDL shutdown' not in trace

def check_guide(p):
    for back in (b'A',b'B'):
        press(p,b'B',b'close guide opened')
        press(p,back,b'close guide dismissed')
    press(p,b'T',b'waiting for system closure')
    # A real system would remove the process here. The test owns this one.
    assert p.poll() is None

with process(build/'console-lifecycle',env=dict(os.environ,NB_DENY_CONNECT='1')) as title:
    expect_stage(title,b'permission denied')
    check_guide(title)
with socket.create_server(addr) as listener:
    listener.settimeout(4)
    for reject in (True,False):
        with process(build/'console-lifecycle') as title, listener.accept()[0] as peer:
            peer.settimeout(2)
            assert peer.recv(85,socket.MSG_WAITALL).startswith(b'NBIP')
            if reject:
                peer.sendall(struct.pack('!4sHHII',b'NBIP',1,8,0,0))
                expect_stage(title,b'Service rejected this build')
            check_guide(title)
print('PASS console Circle after connection denial, token rejection and stalled handshake')

with tempfile.TemporaryDirectory(dir=build) as temp:
    with subprocess.Popen([build/'netblockerd'],cwd=temp) as service:
        try:
            subprocess.run([build/'staged-title','--smoke'],cwd=temp,timeout=8,check=True)
            with process(build/'console-lifecycle') as title:
                expect_stage(title,b'dashboard connected')
                check_guide(title)
            assert service.poll() is None
        finally:
            service.terminate()
            service.wait(timeout=4)
print('PASS connected console Circle stays local, shell owns closure and service remains up')
