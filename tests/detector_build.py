"""Offline release preflight with a synthetic Git history and host compiler."""
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
import tempfile

stage = Path('tools/foreground.sh').resolve()
fixture = Path('tests/foreground')
compiler = shutil.which('cc')
assert compiler, 'Host compiler required'

with tempfile.TemporaryDirectory(dir='build') as tmp:
    root = Path(tmp).resolve()
    repo = root/'library'
    # Model an SDK driver that adds a binary startup object in link mode.
    # The old stdin probe forced C parsing for that object as well.
    startup = root/'crt1.o'
    (root/'crt1.c').write_text('void startup_fixture(void) {}\n')
    sp.run([compiler, '-c', root/'crt1.c', '-o', startup], check=True)
    driver = root/'sdk-cc'
    driver.write_text('''#!/bin/sh
for arg do
    if [ "$arg" = "-c" ]; then exec "$HOST_CC" "$@"; fi
done
exec "$HOST_CC" "$@" "$STARTUP_OBJECT"
''')
    driver.chmod(0o700)
    env = dict(os.environ, NB_GAME_STATE_SOURCE=str(repo), HOST_CC=compiler,
               STARTUP_OBJECT=str(startup))
    sp.run(['git', 'init', '-q', str(repo)], check=True)
    (repo/'include').mkdir()
    (repo/'src').mkdir()
    (repo/'LICENSE').write_text('fixture license')
    (repo/'src/server.c').write_text('#error Do not compile the server')
    header = (fixture/'fg_state.h').read_text().replace('#ifndef NB_FOCUS_FIXTURE', '#if 0')
    source = (fixture/'fixture.c').read_text()
    for name in ('titleid', 'title_id', 'unknown_field'):
        (repo/'include/fg_state.h').write_text(header.replace('titleid', name))
        (repo/'src/fg_state.c').write_text(source.replace('titleid', name))
        sp.run(['git', 'add', '.'], cwd=repo, check=True)
        sp.run(['git', '-c', 'user.name=Test', '-c', 'user.email=test@example.invalid',
                'commit', '-q', '--no-gpg-sign', '-m', 'fixture'], cwd=repo, check=True)
        rev = sp.check_output(['git', 'rev-parse', 'HEAD'], cwd=repo, text=True).strip()
        (repo/'src/fg_state.c').write_text('#error Uncommitted changes must be ignored')
        dest = root/name
        if name == 'titleid':
            rejected = sp.run(['bash', stage, dest, compiler], env=env, capture_output=True)
            assert rejected.returncode and b'Missing PS Game State Lib revision' in rejected.stderr
        # The production script never accepts a revision from the environment.
        script = root/'fixture.sh'
        content, n = re.subn(r'(?m)^rev=[0-9a-f]{40}$', 'rev='+rev, stage.read_text())
        assert n == 1
        script.write_text(content)
        result = sp.run(['bash', script, dest, driver], env=env, capture_output=True)
        assert b'crt1.o' not in result.stderr, result.stderr[:300]
        if name == 'unknown_field':
            assert result.returncode and b'Could not compile' in result.stderr
            assert b'titleid.c' in result.stderr and b'title_id.c' in result.stderr
            continue
        assert result.returncode == 0, result.stderr
        assert (dest/'REVISION').read_text().strip() == rev
        assert (dest/'LICENSE').read_text() == 'fixture license'
        assert not (dest/'server.c').exists()
        assert not list(dest.glob('.fetch.*'))
        for src in (Path('src/focus.c'), dest/'fg_state.c'):
            sp.run([compiler, '-std=gnu11', '-DPS5=1', '-pthread', '-Isrc', '-I'+str(dest),
                    '-Wall', '-Wextra', '-Werror', '-c', src, '-o', dest/(src.stem+'.o')], check=True)
print('PASS detector pin, license, SDK startup object handling, API checks and host adapter compilation')
