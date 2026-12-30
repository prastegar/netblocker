"""One store dashboard per ELF, assembled from the exact validated asset map."""
from hashlib import sha256
import json
import re
import stat
import zipfile

TITLE = 'PPSA48753'
ARCHIVE = TITLE + '.zip'
MARKER = 'assets/netBlocker-store.txt'
PREFIX = 'netBlocker-store-sha256='
LIMIT = 64 * 1024 * 1024


def check(ok, error):
    if not ok:
        raise ValueError(error)


def mode(name):
    if name.endswith('/'):
        return stat.S_IFDIR | 0o755
    executable = name == 'eboot.bin' or (name.startswith('sce_module/') and
                                         name.lower().endswith(('.prx', '.sprx')))
    return stat.S_IFREG | (0o755 if executable else 0o644)


def write_archive(path, files):
    check(MARKER not in files, 'Reserved store marker in application')
    entries = {'': b'', 'assets/': b'', 'sce_module/': b'', 'sce_sys/': b'',
               MARKER: TITLE.encode(), **files}
    with zipfile.ZipFile(path, 'w', allowZip64=False) as archive:
        for name, content in sorted(entries.items()):
            info = zipfile.ZipInfo(TITLE + '/' + name)
            info.create_system = 3
            info.external_attr = mode(name or '/') << 16
            if info.is_dir():
                info.external_attr |= 0x10
            archive.writestr(info, content, compress_type=zipfile.ZIP_DEFLATED if content
                             else zipfile.ZIP_STORED, compresslevel=9)
    return sha256(path.read_bytes()).hexdigest()


def verify_archive(path, elf, meta):
    check(path.is_file() and not path.is_symlink() and 0 < path.stat().st_size <= LIMIT,
          'Missing, unsafe or oversized ' + ARCHIVE)
    digest = sha256(path.read_bytes()).hexdigest()
    check((PREFIX + digest).encode() + b'\x00' in elf, 'Dashboard ZIP does not match the ELF build')
    required = {'', 'assets/', 'sce_sys/', 'sce_module/', 'eboot.bin', 'sce_module/libc.prx',
                'sce_sys/icon0.png', 'sce_sys/param.json', 'assets/BUILD.txt', MARKER}
    seen = set()
    total = 0
    with zipfile.ZipFile(path) as archive:
        for info in archive.infolist():
            check(info.filename.startswith(TITLE + '/'), 'Wrong store ZIP root')
            name = info.filename[len(TITLE)+1:]
            check(name.casefold() not in seen and (name in required or
                  re.fullmatch(r'(?:assets|sce_module|sce_sys)/[A-Za-z0-9_][A-Za-z0-9_.-]{0,125}', name))
                  and not name.lower().endswith(('.elf', '.key', 'pairing.h', 'policy.txt')),
                  'Unexpected or duplicate ZIP entry ' + name)
            seen.add(name.casefold())
            total += info.file_size
            check(total <= LIMIT and info.external_attr >> 16 == mode(name or '/')
                  and (info.file_size == 0) == info.is_dir(), 'Invalid store entry ' + name)
        check({s.casefold() for s in required} <= seen, 'Incomplete store title')
        check(archive.testzip() is None, 'Corrupted dashboard ZIP')
        check(archive.read(TITLE + '/' + MARKER) == TITLE.encode(), 'Wrong store marker')
        check(json.loads(archive.read(TITLE + '/sce_sys/param.json')) == meta, 'Wrong store title metadata')
    return digest


def listing(repo, tag, digest):
    source = 'https://github.com/' + repo
    record = dict(titleid=TITLE, name='netBlocker', kind='tool', category='utilities',
                  description='PS5 DNS filtering and game profiles require ShadowMountPlus and a separate matching '
                              'netBlocker.elf service (PSN blocked by default on new installs).',
                  license='LicenseRef-netBlocker-NonCommercial-1.0', author=repo.split('/')[0],
                  version=tag, source_repo=source, artifact_url=f'{source}/releases/download/{tag}/{ARCHIVE}',
                  sha256=digest, icon_url=f'https://raw.githubusercontent.com/{repo}/{tag}/native/sce_sys/icon0.png',
                  internalOnly=True)
    return json.dumps(record, indent=2) + '\n'
