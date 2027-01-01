"""Use a fake loopback resolver to distinguish DNS results from local blocks."""
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

build=Path('build').resolve()
with tempfile.TemporaryDirectory(dir=build) as temp, \
     socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as resolver, \
     socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
    resolver.bind(('127.0.0.1',19779))
    resolver.settimeout(2)
    client.settimeout(5)
    root=Path(temp)/'netBlocker-data'
    root.mkdir()
    (root/'policy.txt').write_text('netBlocker/2 1\nblock play.example.org\nprofile 0 DEMO00001 - Game profile\n')
    (Path(temp)/'sample.txt').write_text('3 2 DEMO00001 0\n')
    daemon=subprocess.Popen([build/'diagd'],cwd=temp)
    try:
        for i in range(100):
            assert daemon.poll() is None
            try:
                with socket.create_connection(('127.0.0.1',19780),timeout=1):
                    break
            except OSError:
                time.sleep(.025)
        else:
            raise TimeoutError('No dashboard')
        subprocess.run([build/'codec','start'],cwd=temp,check=True,timeout=8)
        with subprocess.Popen([build/'codec','health'],cwd=temp) as health:
            req,addr=resolver.recvfrom(1024)
            assert req[12:]==b'\x07example\x03org\0\0\1\0\1'
            answer=bytes.fromhex('c00c000100010000000a0004c0000201')
            resolver.sendto(req[:2]+b'\x81\x80'+req[4:6]+b'\x00\x01'+req[8:]+answer,addr)
            assert health.wait(timeout=5)==0
        time.sleep(.25)
        subprocess.run([build/'codec','no-traffic'],cwd=temp,check=True,timeout=8)
        # Same test name from another socket is real traffic.
        same=struct.pack('!HHHHHH',24,256,1,0,0,0)+b'\x06update\x0bplaystation\x03net\0\0\1\0\1'
        client.sendto(same,('127.0.0.1',1053))
        assert client.recv(1024)[3]&15==3
        time.sleep(.25)
        subprocess.run([build/'codec','real-traffic'],cwd=temp,check=True,timeout=8)
        print("PASS health check excluded from activity, game totals and capture, real same-name lookup counted once")
        for tx,flags in enumerate([0x8180,0x8183,0x8182,0x8180,0x8380,None],start=1):
            q=struct.pack('!HHHHHH',tx,256,1,0,0,0)+b'\x04room\x07example\x03org\0\0\1\0\1'
            client.sendto(q,('127.0.0.1',1053))
            data,addr=resolver.recvfrom(1024)
            assert data==q
            if flags is not None:
                answer=bytes.fromhex('c00c000100010000000a0004c0000201') if tx==1 else b''
                reply=struct.pack('!HHHHHH',tx,flags,1,int(bool(answer)),0,0)+q[12:]+answer
                resolver.sendto(reply,addr)
                assert client.recv(1024)==reply
            else:
                assert client.recv(1024)[3]&15==2
        subprocess.run([build/'codec','upstream'],cwd=temp,check=True,timeout=8)
        q=struct.pack('!HHHHHH',123,256,1,0,0,0)+b'\x04play\x07example\x03org\0\0\1\0\1'
        client.sendto(q,('127.0.0.1',1053))
        assert client.recv(1024)[3]&15==3
        time.sleep(.25)  # status publishes every 100 ms
        subprocess.run([build/'codec','timer'],cwd=temp,check=True,timeout=8)
        client.sendto(q,('127.0.0.1',1053))
        req,addr=resolver.recvfrom(1024)
        assert req==q
        reply=req[:2]+b'\x81\x80'+req[4:6]+b'\x00\x01'+req[8:]+answer
        resolver.sendto(reply,addr)
        assert client.recv(1024)==reply
        subprocess.run([build/'codec','backup'],cwd=temp,check=True,timeout=8)
        client.sendto(q,('127.0.0.1',1053))
        assert client.recv(1024)[3]&15==3
        print("PASS live temporary exception, paired backup and restore, restored denial")
    finally:
        daemon.terminate()
        daemon.wait(timeout=6)
