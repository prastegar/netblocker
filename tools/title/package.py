"""Validate the paired Media title, embed it, then seal the linked ELF."""
from pathlib import Path
import hashlib
import json
import os
import re
import ssl
import struct
import sys
import tempfile
import zlib

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from assets import metadata
import store_zip

TITLE = metadata()['titleId']
VERSION = Path('VERSION').read_text().strip()
LIMIT = 64 * 1024 * 1024
SLOT = b'netBlocker reserved receipt v1'.ljust(128, b'\xf1')
MAGIC = b'netBlocker3\0'
ELF = 'netBlocker.elf'
UPDATE = 'netBlocker.update'


def require(ok, what):
    if not ok:
        raise ValueError(what)


def version_numbers(version):
    require(re.fullmatch(r'(?:0|[1-9]\d{0,2})(?:\.(?:0|[1-9]\d{0,2})){2}', version), 'Invalid VERSION')
    return tuple(map(int, version.split('.')))


def channel():
    repo = os.environ.get('NB_REPOSITORY', '')
    if not repo:
        return '', None
    require(re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9-]{0,38}/[A-Za-z0-9][A-Za-z0-9_.-]{0,99}', repo),
            'Set NB_REPOSITORY to a GitHub owner/repository')
    directory = Path.home() / 'Library/Application Support/netBlocker'
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    path = directory / (repo.lower().replace('/', '_') + '.key')
    if not path.exists():
        key = Ed25519PrivateKey.generate()
        with os.fdopen(os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), 'wb') as f:
            f.write(key.private_bytes(serialization.Encoding.Raw, serialization.PrivateFormat.Raw,
                                      serialization.NoEncryption()))
        print(f'New signing key. Back up this private file securely and keep it out of releases.\n{path}')
    require(path.is_file() and not path.is_symlink() and not path.stat().st_mode & 0o077,
            'Signing key must be a private regular file with mode 0600')
    return repo, Ed25519PrivateKey.from_private_bytes(path.read_bytes())


def paired_files(work, revision):
    app = work/'title/dist'/TITLE
    require(re.fullmatch('[a-f0-9]{40}', revision), 'Bad toolchain identifier')
    header = (work/'backend/build/pairing.h').read_bytes()
    identity = re.fullmatch(rb'#define NB_PAIR_TOKEN "[0-9a-f]{64}"\n#define NB_BUILD_ID "([0-9a-f]{10})"\n', header)
    require(identity, 'Invalid pairing header')
    build_id = identity.group(1).decode('ascii')
    require((work/'title/src/pairing.h').read_bytes() == header, 'Title belongs to a different build')
    src = Path('native/sce_sys')
    meta = metadata(app/'sce_sys/param.json')
    require(meta == metadata(), 'Wrong title metadata')
    major, minor, patch = version_numbers(VERSION)
    require(meta['contentVersion'] == f'{major+1:02d}.{minor:03d}.{patch:03d}', 'Update contentVersion in param.json')
    for f in ('icon0.png', 'pic0.dds', 'pic1.dds'):
        require((app/'sce_sys'/f).read_bytes() == (src/('pic0.dds' if f == 'pic1.dds' else f)).read_bytes(),
                f'Bad {f}')
    executable = app/'eboot.bin'
    with executable.open('rb') as binary:
        require(binary.read(4) == bytes.fromhex('4f153d1d') and executable.stat().st_size > 4096,
                'Bad native eboot.bin')
    # The toolchain validates the runtime independently of the eboot format.
    original = work/'title/runtime/libc.prx'
    installed = app/'sce_module/libc.prx'
    require(original.is_file() and not original.is_symlink() and original.stat().st_size > 4096,
            f'Missing or incomplete reference runtime {original}')
    require(installed.read_bytes() == original.read_bytes(), 'Runtime differs from verified build')
    files = {}
    for f in sorted(app.rglob('*')):
        require(not f.is_symlink(), 'Unexpected symlink in title')
        if f.is_dir():
            continue
        rel = f.relative_to(app).as_posix()
        require(f.is_file() and (rel == 'eboot.bin' or re.fullmatch(
            r'(?:assets|sce_module|sce_sys)/[A-Za-z0-9_][A-Za-z0-9_.-]{0,125}', rel))
            and f.suffix.lower() != '.elf' and f.name not in ('pairing.h', 'policy.txt'),
            f'Unexpected title input {rel}')
        files[rel] = f.read_bytes()
    detector = work/'backend/game-state'
    require((detector/'LICENSE').is_file() and (detector/'REVISION').is_file(),
            'Missing PS Game State Lib license or revision')
    license_text = (detector/'LICENSE').read_bytes()
    ref = (detector/'REVISION').read_text().strip()
    require(license_text.strip() and re.fullmatch('[a-f0-9]{40}', ref),
            'Invalid PS Game State Lib license or revision')
    files['assets/PS-Game-State-Lib-LICENSE.txt'] = license_text
    files['assets/PS-Game-State-Lib.txt'] = (
        'https://github.com/StonedModder/ps-game-state-lib/tree/' + ref + '\n').encode()
    files['assets/Inter-OFL.txt'] = Path('fonts/OFL.txt').read_bytes()
    files['assets/native-LICENSE'] = (work/'title/LICENSE').read_bytes()
    files['assets/native-NOTICES.md'] = (work/'title/THIRD_PARTY_NOTICES.md').read_bytes()
    # Keep the existing file set so older installers can still roll back.
    terms = Path('LICENSE').read_bytes()
    require(terms.strip(), 'Empty netBlocker license')
    files['assets/BUILD.txt'] = (f'netBlocker {VERSION}\nBuild ID {build_id}\nNative tools kvaps/syobon-action-ps5 {revision}\n'
                                 'CA roots from certifi and Mozilla, MPL 2.0\n'
                                 'https://github.com/certifi/python-certifi\n').encode()
    files['assets/BUILD.txt'] += b'\n' + terms
    return files


def initializer(data):
    return '{' + ','.join(map(str, data)) + '}'


def embed(work, ca, revision):
    files = paired_files(work, revision)
    meta = json.loads(files['sce_sys/param.json'])
    media_info = f"contentVersion {meta['contentVersion']}  downloadDataSize {meta['downloadDataSize']} MiB"
    media_info += "  Build ID " + (work/'backend/build/pairing.h').read_text().split('"')[3]
    print(f'Media title {TITLE}  {media_info}')
    pem = ca.read_bytes()
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.load_verify_locations(cadata=pem.decode('ascii'))
    require(context.cert_store_stats()['x509'] > 0, 'Invalid CA file')
    repo, key = channel()
    pub = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw) if key else bytes(32)
    build = work/'backend/build'
    require(TITLE == store_zip.TITLE, 'Wrong store title')
    zip_hash = store_zip.write_archive(build/store_zip.ARCHIVE, files)
    data = bytearray()
    stored = {}
    rows = []
    for path, content in sorted(files.items()):
        require(0 < len(content) <= LIMIT, f'Invalid size for {path}')
        digest = hashlib.sha256(content).digest()
        if digest not in stored:
            packed = zlib.compress(content, 9)
            stored[digest] = (len(data), len(packed))
            data.extend(packed)
        start, length = stored[digest]
        rows.append(f'    {{"{path}", {start}, {length}, {len(content)}, {initializer(digest)}}},\n')
    (build/'app.bin').write_bytes(data)
    (build/'roots.pem').write_bytes(pem)
    (build/'receipt.bin').write_bytes(SLOT)
    (build/'public.bin').write_bytes(pub)
    # ELF assembly keeps large resources out of the C parser.
    (build/'blobs.S').write_text('.section .rodata\n' + ''.join(
        f'.balign 16\n.global nb_{label}\nnb_{label}:\n.incbin "build/{name}"\n'
        for label, name in [('app', 'app.bin'), ('roots', 'roots.pem'), ('receipt', 'receipt.bin')])
        + '.section .note.GNU-stack,"",@progbits\n')
    (build/'bundle.c').write_text(
        '#include "bundle.h"\nconst Asset nb_assets[]={\n' + ''.join(rows) + '};\n'
        f'const size_t nb_count={len(rows)}, nb_roots_size={len(pem)}, nb_app_size={len(data)};\n'
        f'const char nb_repo[]="{repo}", nb_title[]="{TITLE}";\n'
        f'const char nb_store_digest[]="{store_zip.PREFIX}{zip_hash}";\n'
        f'const char nb_media_info[]={json.dumps(media_info)};\n'
        f'const unsigned char nb_key[32]={initializer(pub)};\n')
    print(f'Embedded {len(files)} title files in {len(data):,} bytes plus {len(pem):,} bytes of CA roots')


def seal(payload, key, version):
    require(len(payload) <= LIMIT and payload.count(SLOT) == 1, 'Missing or ambiguous receipt in ELF, or ELF too large')
    start = payload.index(SLOT)
    raw = payload[:start] + bytes(128) + payload[start+128:]
    if key is None:
        return raw, None
    body = struct.pack('<12s5I32s', MAGIC, *version_numbers(version), len(raw), start, hashlib.sha256(raw).digest())
    record = body + key.sign(body)
    key.public_key().verify(record[64:], record[:64])
    return raw[:start] + record + raw[start+128:], record


def finish(work, output):
    build = work/'backend/build'
    token = (build/'pairing.h').read_bytes().split(b'"')[1]
    payload = (build/ELF).read_bytes()
    require(payload.startswith(b'\x7fELF\x02\x01') and payload[18:20] == b'\x3e\x00' and
            b'NBD1'+token in payload and (build/'roots.pem').read_bytes() in payload
            and (build/'app.bin').read_bytes() in payload, 'Missing, incomplete or mismatched ELF')
    repo, key = channel()
    if key:
        pub = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
        require(pub == (build/'public.bin').read_bytes() and pub in payload and repo.encode() in payload,
                'Update identity changed during build')
    else:
        require((build/'public.bin').read_bytes() == bytes(32), 'Missing update identity')
    archive = build/store_zip.ARCHIVE
    store_zip.verify_archive(archive, payload, metadata())
    payload, record = seal(payload, key, VERSION)
    digest = hashlib.sha256(payload).hexdigest()
    output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        stage = Path(temp)
        (stage/ELF).write_bytes(payload)
        (stage/store_zip.ARCHIVE).write_bytes(archive.read_bytes())
        (stage/(ELF+'.sha256')).write_text(f'{digest}  {ELF}\n')
        if record:
            (stage/UPDATE).write_bytes(record)
        else:
            (output/UPDATE).unlink(missing_ok=True)
        for f in stage.iterdir():
            f.replace(output/f.name)
    print(f'Created {output/ELF} ({len(payload):,} bytes)  SHA256 {digest}')
    print(f'Signed release for {repo}. Publish {ELF}, {ELF}.sha256, {UPDATE} and {store_zip.ARCHIVE} together.' if key else
          'Offline build. Set NB_REPOSITORY=owner/repo at build time to enable signed updates.')


if __name__ == '__main__':
    _, action, workspace, ca_path, rev = sys.argv
    if action == 'embed':
        embed(Path(workspace), Path(ca_path), rev)
    elif action == 'finish':
        finish(Path(workspace), Path('release'))
    else:
        raise ValueError('Expected embed or finish')
