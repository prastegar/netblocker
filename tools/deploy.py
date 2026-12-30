"""FTP transfer and read-only FTP or Web File Manager diagnostics on a trusted LAN."""
from pathlib import Path
from http.client import HTTPConnection, HTTPException
from urllib.parse import urlencode
import argparse, ftplib, hashlib, io, ipaddress, json, os, re, secrets

BASE='/data/netBlocker'
DEST=BASE+'/netBlocker.elf'
LIMIT=64*1024*1024

def check(ok, message):
    if not ok:
        raise ValueError(message)

def identity(data):
    return (len(data)<=LIMIT and data.startswith(b'\x7fELF\x02\x01') and data[18:20]==b'\x3e\x00' and
            re.search(rb'NBD1[0-9a-f]{64}\x00',data) and b'/data/netBlocker' in data and
            b'.netblocker-owner' in data)

def plan(root):
    path=root/'release/netBlocker.elf'
    raw=path.read_bytes()
    check(hashlib.sha256(raw).hexdigest()==path.with_suffix('.elf.sha256').read_text().split()[0],
          'ELF checksum mismatch')
    check(identity(raw),'Unexpected ELF')
    return raw

def fetch(ftp,path):
    b=io.BytesIO()
    def append(chunk):
        check(b.tell()+len(chunk)<=LIMIT,'Remote file is too large')
        b.write(chunk)
    ftp.retrbinary('RETR '+path,append)
    return b.getvalue()

def upload(ftp,data):
    check(identity(data),'Unexpected netBlocker release')
    def names(path):
        return {p.rstrip('/').split('/')[-1] for p in ftp.nlst(path)}
    exists='netBlocker' in names('/data')
    if not exists: ftp.mkd(BASE)
    replace=exists and 'netBlocker.elf' in names(BASE)
    if replace:
        old=fetch(ftp,DEST)
        check(identity(old),'Refusing to overwrite an unrecognized file')
        if old==data:
            print('The same release is already installed.')
            return
    stage=BASE+'/transfer-'+secrets.token_hex(8)
    backup=stage+'.bak'
    ftp.storbinary('STOR '+stage,io.BytesIO(data))
    check(fetch(ftp,stage)==data,'Verification failed. Existing ELF is unchanged.')
    if replace:
        ftp.rename(DEST,backup)
        print('Previous ELF saved at',backup)
    try:
        ftp.rename(stage,DEST)
    except Exception:
        if replace:
            try: ftp.rename(backup,DEST)
            except Exception as err: print('Restore manually from',backup,err)
        raise
    print('Transferred and verified. Start',DEST,'then open Media > netBlocker.')

class FTPReader:
    def __init__(self, ftp):
        self.ftp = ftp

    def small(self, path):
        data = bytearray()

        def copy(chunk):
            check(len(data) + len(chunk) <= 65536, 'Unexpectedly large diagnostic file at ' + path)
            data.extend(chunk)

        try:
            self.ftp.retrbinary('RETR ' + path, copy)
        except (ftplib.error_perm, FileNotFoundError):
            return None
        return bytes(data)

    def names(self, path):
        return {p.rstrip('/').split('/')[-1] for p in self.ftp.nlst(path)}

    def mode(self, path, name):
        # NLST supplies names only. Do not parse a vendor-specific LIST.
        return None

    def marker(self, folder, title):
        return self.small(folder + '/.netblocker-owner') == title.encode()


class WebReader:
    """PS5 Web File Manager. Only direct GETs, no credentials or redirects."""
    def __init__(self, host, port):
        self.host = host
        self.port = port
        self.listings = {}

    def get(self, endpoint, path, limit):
        conn = HTTPConnection(self.host, self.port, timeout=8)
        try:
            url = '/api/' + endpoint + '?' + urlencode({'path': path})
            conn.request('GET', url, headers={'Connection': 'close', 'Cache-Control': 'no-cache'})
            with conn.getresponse() as response:
                if response.status == 404:
                    return None
                if response.status == 409:
                    raise ValueError('Web File Manager is busy. Finish the active task and retry.')
                if response.status in (401, 403):
                    raise ValueError('Web File Manager denied access. Open the logs in your browser.')
                check(response.status == 200,
                      f'HTTP {response.status} reading {path}. Open the logs in your browser.')
                data = response.read(limit + 1)
                check(len(data) <= limit, 'Web response too large for ' + path)
                check(response.headers.get_content_type() != 'text/html' and
                      not data.lstrip().startswith(b'<'),
                      'The server returned a web page. Use its file browser to open the logs.')
                return data
        finally:
            conn.close()

    def small(self, path):
        data = self.get('text', path, 65536)
        if data is not None and path.endswith('.log'):
            check(data.startswith((b'netBlocker ', b'Cannot create cache or import folder.')),
                  'Unexpected log response. Open the netBlocker logs in your browser.')
        return data

    def names(self, path):
        if path not in self.listings:
            data = self.get('list', path, 256 * 1024)
            if data is None:
                raise FileNotFoundError(path)
            reply = json.loads(data)
            check(isinstance(reply, dict) and reply.get('ok') is True and
                  reply.get('path') == path and isinstance(reply.get('entries'), list),
                  'Unexpected directory response. Check the folder in your browser.')
            self.listings[path] = {item['name']: item.get('mode') for item in reply['entries']
                                   if isinstance(item, dict) and isinstance(item.get('name'), str)}
        return self.listings[path].keys()

    def mode(self, path, name):
        # WFM sends st_mode & 07777 as a JSON number.
        mode = self.listings[path].get(name)
        return mode if type(mode) is int and 0 <= mode <= 0o7777 else None

    def marker(self, folder, title):
        # The text editor only permits recognized text file extensions.
        try:
            present = '.netblocker-owner' in self.names(folder)
        except FileNotFoundError:
            return False
        if present:
            print('Ownership marker listed. Its contents cannot be verified in web mode.')
        return present


def diagnose(ftp):
    return inspect_title(FTPReader(ftp))


def explain_services(data):
    """Interpret one service.log snapshot without assuming who owns a socket."""
    rows = {}
    for line in data.splitlines():
        match = re.fullmatch(rb'IPv([46]) UDP 53  (.+?) \(\d+\)  (\S+)', line)
        if match:
            family, status, stage = match.groups()
            rows[family] = (status, stage)
    if len(rows) != 2:
        return
    ready = {family for family, (status, _) in rows.items() if status == b'listening'}
    if not ready:
        print('DNS offline. This instance cannot apply any DNS rules, including update and telemetry blocks.')
    elif len(ready) == 1:
        print('DNS limited. Only ' + ('127.0.0.1' if b'4' in ready else '::1') + ' is listening.')
    else:
        print('DNS listeners ready. Check Activity for fresh queries to confirm the console is using them.')
    if (b'address in use', b'bind') in rows.values():
        print('UDP 53 is occupied. The log cannot identify the owner. Check for other DNS services at startup.')
        print('Leave netBlocker running. It retries every three seconds. Recheck service.log after the conflict clears.')


def inspect_title(reader):
    """Read only netBlocker status, title metadata and exact title folder listings."""
    meta=json.loads(Path('native/sce_sys/param.json').read_text())
    folder='/data/homebrew/'+meta['titleId']
    readable=False
    for name in ('install.log','service.log'):
        data=reader.small(BASE+'/'+name)
        print(name)
        if data is None:
            print('  Missing or unreadable')
        else:
            readable=True
            for line in data.decode('utf-8','replace').splitlines()[:12]:
                print('  '+''.join(c for c in line[:500] if c.isprintable()))
            if name == 'service.log':
                explain_services(data)
    data=reader.small(folder+'/sce_sys/param.json')
    if data is None:
        print('No readable Media metadata at '+folder+'/sce_sys/param.json')
        if isinstance(reader,WebReader) and not readable:
            print('No diagnostic files returned. This web server may use a different API.')
            print('Open /data/netBlocker/service.log and install.log in the browser.')
        else:
            print('Check the ELF launch, write access and installation log before checking the scanner.')
        return False
    try:
        title=json.loads(data)
    except (UnicodeError,ValueError):
        print('Unreadable title metadata. Check for an interrupted installation.')
        return False
    if not isinstance(title,dict) or any(title.get(k)!=meta[k] for k in ('titleId','contentId')):
        print('Possible title ID conflict. Inspect the folder before changing anything.')
        return False
    if any(title.get(k)!=meta[k] for k in ('applicationCategoryType','contentBadgeType')) or 'gameIntent' in title:
        print('The installed title does not have the expected Media category.')
        return False
    if title.get('contentVersion')!=meta['contentVersion']:
        print('Installed title version differs from this source. Check which ELF was started.')
    size=title.get('downloadDataSize')
    ok=type(size) is int and size==meta['downloadDataSize']
    if ok:
        print(f'Media downloadDataSize {size} MiB.')
    else:
        print('Unexpected downloadDataSize. The old 64 MiB setting can cause 0x80A40087. '
              'Install the 0.3.3 or newer ELF and check for 256 MiB.')
    owned=reader.marker(folder,meta['titleId'])
    store=False
    if not owned:
        marker=reader.small(folder+'/assets/netBlocker-store.txt')
        if marker==meta['titleId'].encode():
            print('Store dashboard. Check install.log and update the dashboard and ELF together.')
            store=True
        elif marker is not None:
            print('Damaged store marker. Reinstall the matching store dashboard.')
            ok=False
    if not owned and not store:
        print('Ownership marker unavailable. An older manually copied title may block replacement.')
    for sub,required in [('',{'eboot.bin'}),('/sce_module',{'libc.prx'}),
                         ('/sce_sys',{'icon0.png','pic0.dds','pic1.dds','param.json'})]:
        try:
            found=reader.names(folder+sub)
        except (ftplib.error_perm,FileNotFoundError):
            print('Cannot list '+folder+sub)
            ok=False
            continue
        for missing in sorted(required-found):
            print('Missing '+folder+sub+'/'+missing)
            ok=False
        for name in sorted(required.intersection(found, {'eboot.bin','libc.prx'})):
            path = folder + sub + '/' + name
            mode = reader.mode(folder+sub, name)
            if mode is None:
                print(f'Launch permissions unavailable. Check {path} for 0755 in the file manager.')
            elif store:
                print(f'{path} has mode {mode:04o}.')
                if mode & 0o500 != 0o500:
                    print('Launch permissions missing. Reinstall the matching store dashboard.')
                    ok=False
            elif mode != 0o755:
                print(f'{path} has mode {mode:04o}. Expected 0755. Start the new ELF to repair.')
                ok=False
            else:
                print(f'{path} has mode 0755.')
    if ok:
        print('Media metadata and required filenames present. Registration is unconfirmed.')
        print('If the tile is missing, check that ShadowMountPlus scans /data/homebrew, then rescan.')
        print('Search its Library and /data/shadowmount/debug.log for '+meta['titleId']+'.')
    return ok

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group()
    action.add_argument('--apply', action='store_true')
    action.add_argument('--diagnose', action='store_true')
    args = parser.parse_args()
    web = 'WEB_PORT' in os.environ
    if web and not args.diagnose:
        parser.error('WEB_PORT is read-only. Use make diagnose or upload the ELF in your browser.')
    if web and 'FTP_PORT' in os.environ:
        parser.error('Choose WEB_PORT or FTP_PORT for diagnostics.')
    if not args.diagnose:
        data = plan(Path.cwd())
        print('release/netBlocker.elf ->', DEST)
        if not args.apply:
            return
    try:
        host = ipaddress.IPv4Address(os.environ.get('PS5', ''))
    except ValueError:
        parser.error('Set PS5 to your console LAN address.')
    check(any(host in ipaddress.ip_network(n) for n in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')),
          'Use a private LAN address')
    key = 'WEB_PORT' if web else 'FTP_PORT'
    raw = os.environ.get(key, '2121')
    check(raw.isascii() and raw.isdigit() and 1 <= int(raw) <= 65535, f'Invalid {key}')
    port = int(raw)
    try:
        if web:
            print(f'Read-only Web File Manager diagnostics at http://{host}:{port}/')
            ok = inspect_title(WebReader(str(host), port))
        else:
            with ftplib.FTP(timeout=45) as ftp:
                ftp.connect(str(host), port)
                ftp.login(os.environ.get('FTP_USER','anonymous'), os.environ.get('FTP_PASSWORD',''))
                if args.apply:
                    upload(ftp, data)
                    return
                ok = diagnose(ftp)
        if not ok:
            return 1
    except ConnectionRefusedError:
        if web:
            raise SystemExit(f'HTTP connection refused at {host}:{port}. Check the address in your browser.')
        hint = (f'For PS5 Web File Manager try make diagnose PS5={host} WEB_PORT=8888.'
                if args.diagnose else 'Check the FTP service or upload the ELF using the browser.')
        raise SystemExit(f'FTP connection refused at {host}:{port}. {hint}') from None


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except (OSError, EOFError, ftplib.Error, HTTPException, ValueError) as error:
        raise SystemExit(f'netBlocker tool failed. {error}') from None
