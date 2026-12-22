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
    finally:
        daemon.terminate()
        daemon.wait(timeout=6)
