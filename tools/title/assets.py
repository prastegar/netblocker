"""Check the supplied original art."""
from pathlib import Path
import re
import struct
import sys
import json
from PIL import Image

def metadata(path=Path('native/sce_sys/param.json')):
    meta=json.loads(path.read_text())
    # Pin this title's download area in MiB. The old 64 MiB reservation
    # failed at mountApp0Dir on 13.40 with 0x80A40087, before app startup.
    size=meta.get('downloadDataSize')
    if type(size) is not int or size!=256:
        raise ValueError(f'{path} must specify integer downloadDataSize 256 (MiB) for netBlocker')
    title=meta['titleId']
    if (not re.fullmatch(r'PPSA[0-9]{5}', title) or
            meta['conceptId']!=title[4:] or
            meta['contentId']!=f'UP9000-{title}_00-NETBLOCKER000001' or
            meta['applicationCategoryType']!=65536 or meta['contentBadgeType']!=2 or 'gameIntent' in meta or
            meta['localizedParameters']['en-US']['titleName']!='netBlocker'):
        raise ValueError('Inconsistent title identity')
    return meta

def prepare():
    root=Path('native/sce_sys')
    metadata()
    with Image.open(root/'icon0.png') as im:
        if im.size!=(512,512) or im.format!='PNG':
            raise ValueError('Bad tile')
        im.verify()
    pic=root/'pic0.dds'
    with pic.open('rb') as f:
        h=struct.unpack('<37I',f.read(148))
    if h[32:36]!=(98,3,0,1) or h[7]!=1 or pic.stat().st_size!=3840*2160+148:
        raise ValueError('Expected BC7_UNORM single-surface DX10 texture')
    with Image.open(pic) as im:
        if im.size!=(3840,2160):
            raise ValueError('Bad background dimensions')
        im.load()

if __name__=='__main__':
    prepare()
