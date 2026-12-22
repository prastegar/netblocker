"""Loopback integration with actual DNS sockets and the paired diagnostic client."""
import os, socket, struct, tempfile, time, subprocess
from pathlib import Path
build=Path('build').resolve()
with tempfile.TemporaryDirectory(dir=build) as temp, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as c:
    root=Path(temp)/'netBlocker-data'
    root.mkdir()
    def policy(rev,extra=''):
        tmp=root/'new'
        tmp.write_text(f'netBlocker/2 {rev}\nredirect 1 1 - example.org 192.168.1.8 fd00::8 Private server\n'
            'redirect 1 0 - room.example.org 192.168.1.9 - Room\nblock blocked.example.org\n'+extra)
        tmp.replace(root/'policy.txt')
    policy(1)
    daemon=subprocess.Popen([build/'diagd'],cwd=temp)
    c.settimeout(1)
    def lookup(host,qtype,n,address='',rcode=0):
        q=struct.pack('!HHHHHH',0xcafe,0x0100,1,0,0,0)+b''.join(bytes([len(a)])+a.encode() for a in host.split('.'))+struct.pack('!BHH',0,qtype,1)
        c.sendto(q,('127.0.0.1',1053))
        b=c.recv(1024)
        assert b[:12]==struct.pack('!HHHHHH',0xcafe,0x8180|rcode,1,n,0,0) and b[12:len(q)]==q[12:],b
        if n:
            ip=socket.inet_pton(socket.AF_INET if qtype==1 else socket.AF_INET6,address)
            assert b[len(q):]==struct.pack('!HHHIH',0xc00c,qtype,1,10,len(ip))+ip
        else: assert len(b)==len(q)
    try:
        for i in range(100):
            assert daemon.poll() is None
            try:
                with socket.create_connection(('127.0.0.1',19780),timeout=1):break
            except OSError:time.sleep(.03)
        else:raise TimeoutError()
        subprocess.run([build/'codec','start'],cwd=temp,check=True,timeout=8)
        lookup('ROOM.example.org',1,1,'192.168.1.9')
        lookup('room.example.org',28,0)
        lookup('room.example.org',65,0)
        lookup('test.example.org',28,1,'fd00::8')
        lookup('blocked.example.org',1,0,rcode=3)
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as resolver:
            resolver.settimeout(3)
            resolver.bind(('127.0.0.1',19779))
            with subprocess.Popen([build/'codec','routes'],cwd=temp) as client:
                q,addr=resolver.recvfrom(1024)
                assert q[12:]==bytes.fromhex('04726f6f6d076578616d706c65036f72670000010001')
                resolver.sendto(q[:2]+bytes.fromhex('81800001000100000000')+q[12:]+bytes.fromhex('c00c000100010000000a0004c0000237'),addr)
                assert client.wait(timeout=6)==0
        policy(2,'redirect 1 0 - playstation.net 10.0.0.1 -\n')
        time.sleep(.8)
        lookup('test.example.org',1,1,'192.168.1.8')
        policy(3,'mode 1\n')
        time.sleep(.8)
        lookup('test.example.org',1,0,rcode=3)
        policy(4,'pause_redirects 1\n')
        time.sleep(.8)
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server:
            server.settimeout(2);server.bind(('127.0.0.1',19779))
            q=struct.pack('!HHHHHH',10,256,1,0,0,0)+b'\x04room\x07example\x03org\0\0\1\0\1'
            c.sendto(q,('127.0.0.1',1053))
            req,peer=server.recvfrom(1024)
            assert q==req
            server.sendto(q[:2]+b'\x81\x80'+q[4:],peer)
            assert c.recv(1024)[3]==128
        print('PASS A / AAAA, missing address, HTTPS hints, block precedence, invalid reload, lockdown and pause')
    finally:
        daemon.terminate()
        daemon.wait(timeout=6)
