#!/usr/bin/env python3
"""Read netBlocker's registration and relevant launch lines using ShadowMountPlus API v1.

Run on the same trusted LAN as your console. This tool sends only read requests
to the specified address. It never writes to the console or stores logs on disk.
"""
import argparse
import ipaddress
import json
import re
import sys
from http.client import HTTPConnection, HTTPException

TITLE = 'PPSA48753'
FOLDER = '/data/homebrew/' + TITLE
CONTENT = 'UP9000-PPSA48753_00-NETBLOCKER000001'
LIMIT = 2 * 1024 * 1024
LOGS = ('debug-log', 'kernel-log')
READS = {'version': {}, 'games/info': {'title_id': TITLE},
         **{name: {'max_bytes': 131072} for name in LOGS}}
FOCUS = re.compile(r'PPSA48753|netblocker|CE-107694-7|CE-108255-1', re.I)
LOADER = re.compile(
    r'Dashboard: (?:joining transport|transport stopped|closing controller|controller cleanup complete|'
    r'releasing graphics|destroying window|SDL shutdown|network shutdown|returning from main)|'
    r'Dashboard: (?:close guide opened|close guide dismissed|waiting for system closure|dashboard connected|Dashboard transport error)|'
    r'Dashboard transport error|mountApp0Dir|0x80a40087|downloadDataSize|invalid_download_data_size|'
    r'eboot\.bin|libc\.prx|PrxModuleLoadError|(?:sce)?[Kk]ernelLoadStartModule|'
    r'/app0/sce_module|/download0|sceAppMgr|[Ll]aunchApp|'
    r'(?:launch|execve|mount|appmgr|prx|syscore|appinst|sandbox|self loader|dynlib)'
    r'.{0,90}(?:error|failed|failure|denied|invalid|missing|0x8[0-9a-f]{7})', re.I)
PRIVATE = re.compile(
    r'passw(?:or)?d|secret|token|cookie|authorization|credential|private.key|'
    r'api[_-]?key|pairing|://|\b[0-9a-f]{48,}\b', re.I)
OTHER_TITLE = re.compile(r'\b(?:PPSA|CUSA|NPXS)(?!48753)\d{5}\b', re.I)


def clean(value):
    return ''.join(ch for ch in str(value) if ch.isprintable())[:360]


def read(host, port, name):
    payload = json.dumps(READS[name]).encode('ascii')
    conn = HTTPConnection(host, port, timeout=8)
    try:
        conn.request('POST', '/api/v1/' + name, payload,
                     {'Content-Type': 'application/json', 'Connection': 'close'})
        with conn.getresponse() as response:
            if response.status != 200:
                raise ValueError(f'HTTP {response.status} for {name}')
            data = response.read(LIMIT + 1)
            if len(data) > LIMIT:
                raise ValueError('Response too large')
            reply = json.loads(data)
            if not isinstance(reply, dict) or type(reply.get('status')) is not int:
                raise ValueError('Expected ShadowMountPlus API v1 JSON')
            if reply['status']:
                raise ValueError('ShadowMountPlus status ' + str(reply['status']))
            return reply
    finally:
        conn.close()


def registration(info):
    if info.get('title_id') != TITLE:
        raise ValueError('Missing or mismatched title ID')
    print('Registration for', TITLE)
    for name in ('version', 'path', 'runtime_path', 'source_type', 'source_available',
                 'installed', 'managed', 'mounted', 'fakelib_mode', 'fakelib_effective_enabled',
                 'ignore_global_fakelib', 'backport_path'):
        value = info.get(name)
        if isinstance(value, (str, bool, int)) and value != '':
            print(' ', name, '=', '[redacted]' if PRIVATE.search(str(value)) else clean(value))
    if info.get('content_id') and info['content_id'] != CONTENT:
        print('WARNING  Another content ID is registered. Check for a duplicate before changing files.')
    elif info.get('version') in ('01.003.000', '01.003.001', '01.003.002'):
        print('This registration predates the 256 MiB fix. Compare install.log and rescan if the installed version is newer.')
    elif info.get('version') in ('01.003.003','01.004.000','01.004.001','01.004.002','01.005.000','01.006.000','01.007.000','01.007.001','01.008.000','01.009.000','01.010.000','01.010.001'):
        print('This registration uses the old dashboard. For netBlocker 0.10.2 check for 01.010.002 after a rescan.')
    if info.get('source_available') is False or info.get('installed') is False:
        print('WARNING  ShadowMountPlus reports a missing source or installation.')
    path = info.get('path')
    if not isinstance(path, str) or path.rstrip('/') != FOLDER or info.get('source_type') != 'folder':
        print('WARNING  The registered source does not match the expected folder', FOLDER)
    if info.get('fakelib_effective_enabled') and not info.get('ignore_global_fakelib'):
        print('Library overrides are enabled. This alone does not establish that one was applied.')


def delta(before, after):
    """Find a suffix of the prior snapshot, including when a bounded log rolls."""
    if before is None:
        return after, 'recent snapshot'
    if after.startswith(before):
        return after[len(before):], 'new lines'
    # A full final line can have duplicates, use the longest available context.
    for size in (2048, 512, 128, 48):
        if len(before) >= size:
            suffix = before[-size:]
            pos = after.find(suffix)
            if pos >= 0 and after.find(suffix, pos + 1) < 0:
                return after[pos+size:], 'new lines after log rotation'
    return after, 'recent snapshot, overlap unknown'


def report(name, before, after):
    data, scope = delta(before, after)
    print('\n' + name, '(' + scope + ')')
    lines = []
    bad_size = False
    for line in data.splitlines():
        if PRIVATE.search(line) or OTHER_TITLE.search(line):
            continue
        if FOCUS.search(line):
            lines.append('[title] ' + clean(line))
        elif LOADER.search(line):
            lines.append('[context] ' + clean(line))
        if re.search(r'\b0x80a40087\b', line, re.I):
            bad_size = True
    for line in lines[-40:]:
        print(line)
    if not lines:
        print('No matching lines. This cannot tell whether the title reached its entry point.')
    if bad_size:
        print('0x80A40087 means invalid download data size. If this was netBlocker, verify '
              'downloadDataSize 256 in its param.json and compare the registered version with install.log.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('host', help='PS5 private IPv4 address')
    parser.add_argument('--port', type=int, default=10101)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--recent', action='store_true', help='show recent matches without waiting for a launch')
    mode.add_argument('--registration', action='store_true', help='check the registered title without reading logs')
    args = parser.parse_args()
    try:
        host = ipaddress.IPv4Address(args.host)
    except ValueError:
        parser.error('Enter a private IPv4 address.')
    if not any(host in ipaddress.ip_network(net) for net in ('192.168.0.0/16','172.16.0.0/12','10.0.0.0/8')):
        parser.error('Use the private IPv4 address of your console on a trusted LAN.')
    if not 1 <= args.port <= 65535:
        parser.error('Invalid port.')

    def query(name):
        return read(str(host), args.port, name)

    def capture(name):
        try:
            content = query(name).get('content')
            if not isinstance(content, str):
                raise ValueError('No log text returned')
            return content
        except (ValueError, OSError, HTTPException) as exc:
            print(name, 'unavailable.', clean(exc))
            return None

    version = query('version')
    if version.get('api_version') != 1:
        raise ValueError('Expected ShadowMountPlus API version 1.')
    print('ShadowMountPlus', clean(version.get('shadowmount_version', 'unknown')))
    try:
        registration(query('games/info'))
    except (ValueError, OSError, HTTPException) as exc:
        print('Registration unavailable.', clean(exc))
        if args.registration:
            return 1
    if args.registration:
        return 0
    before = {}
    if not args.recent:
        before = {name: capture(name) for name in LOGS}
        if all(text is None for text in before.values()):
            return 1
        input('\nOpen netBlocker on PS5 once. Press Return here when the error appears. ')
    found = False
    for name in reversed(LOGS):
        after = capture(name)
        if after is not None:
            found = True
            report(name, before.get(name), after)
    print('\nContext lines may concern other apps. Review the output before sharing.')
    return 0 if found else 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, HTTPException, EOFError) as error:
        sys.exit('Launch check stopped. ' + clean(error) + '. Check the ShadowMountPlus address and API.')
    except KeyboardInterrupt:
        sys.exit('Stopped.')
