"""Render real controller sequences and check glyphs and switch states without a GUI."""
import os
from pathlib import Path
import re
import subprocess

for path in ('src/render.c', 'src/ui.c', 'native/title.c'):
    for number, line in enumerate(Path(path).read_text().splitlines(), 1):
        for label in re.findall(r'"([^"]*)"', line):
            assert not re.search(r'\b(Cross|Circle|Triangle|Square|Options)\b', label), (path, number, label)
            assert label not in ('Yes', 'No'), (path, number, label)

def region(sequence, bounds, size=1600):
    height = size * 9 // 16
    env = dict(os.environ, NB_SCREEN=f'{size}x{height}')
    raw = subprocess.check_output(['build/screen', *sequence.split()], env=env)
    image = raw.split(b'\n', 3)[3]
    assert len(image) == 3 * size * height
    x1, y1, x2, y2 = (round(value * size / 1600) for value in bounds)
    return b''.join(image[3*(size*y+x1):3*(size*y+x2)] for y in range(y1, y2))

# At every resolution the keyboard has all four face buttons and an Options
# menu. Sample only the prompt row, away from the focused letter and buttons.
for w in (1280, 1920, 3840):
    row = region('10 10 4 5', (305, 722, 1295, 773), w)
    for color in ('88baff', 'ff9d94', 'ffabe1', '64f3cb'):
        assert row.count(bytes.fromhex(color)) > 25, (w, color)
    # The menu button has three horizontal strokes wider than a text stem.
    assert row.count(bytes.fromhex('f3f8ff') * int(19*w/1600)) >= 3, w

def switch(sequence, x, y, enabled):
    pixels = region(sequence, (x-30, y-15, x+30, y+15))
    assert pixels.count(bytes.fromhex('64f3cb' if enabled else '526984')) > 800, sequence

switch('10 10 3', 1477, 178, True)
switch('10 10 3 5', 1477, 178, False)
switch('11 2', 1194, 409, False)
switch('auto', 1194, 409, True)
assert region('offer', (339,505,1260,590)) != region('offer 3', (339,505,1260,590))
switch('routing 5 2 2 2 2 2', 889, 613, False)
switch('routing 5 2 2 2 2 2 5', 889, 613, True)
switch('routing 5 2 2 2 2 2 2', 889, 672, True)
switch('routing 5 2 2 2 2 2 2 3', 889, 672, False)
switch('apps 5 2 2', 1288, 482, False)
switch('apps 5 2 2 5', 1288, 482, True)
print('PASS  controller glyphs through 4K and switch state rendering')
