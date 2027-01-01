"""Offline catalog deployment tests with synthetic releases and no GitHub credentials."""
import base64
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

from PIL import Image
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

sys.path.insert(0, ".")
sys.path.insert(0, "tools/title")
import package
import publish_pages as pages
from prepare_store import ASSETS, PROJECT, PAGES

key = Ed25519PrivateKey.generate()
payload = b"\x7fELF\x02\x01".ljust(18,b"\0")+b"\x3e\0"+PROJECT.encode()+b"\0"+package.SLOT+b"data"
rows = []
calls = []


def row(tag, preview=False, draft=False):
    return dict(tag_name=tag, prerelease=preview, draft=draft, published_at="2026-12-22T01:02:03Z")


def get(url):
    if url.endswith("/latest"):
        return stable
    assert url.startswith(pages.API+"?per_page=100&page=")
    start=(int(url.split("=")[-1])-1)*100
    return rows[start:start+100]


def fetch(tag, root):
    calls.append(tag)
    data, record=package.seal(payload,key,tag[1:])
    digest=hashlib.sha256(data).hexdigest()
    (root/ASSETS[0]).write_bytes(data)
    (root/ASSETS[1]).write_text(digest+"  netBlocker.elf\n")
    (root/ASSETS[2]).write_bytes(record)


def rejected(out, download=fetch):
    try:
        pages.generate(out, get, download)
    except (ValueError, OSError):
        assert not out.exists()
        return
    raise AssertionError("Invalid input accepted")


def check(out, filename, tag):
    obj=json.loads((out/filename).read_text())
    assert obj["icons_url"]==PAGES+"icons.json"
    item,=obj["payloads"]
    data,_=package.seal(payload,key,tag[1:])
    assert item["checksum"]==hashlib.sha256(data).hexdigest()
    assert item["url"]==f"https://github.com/{PROJECT}/releases/download/{tag}/netBlocker.elf"
    assert item["version"]==tag and item["last_update"]=="2026-12-22"
    icon=json.loads((out/"icons.json").read_text())["icons"][item["icon_key"]]
    image=Image.open(BytesIO(base64.b64decode(icon.split(",")[1],validate=True)))
    assert image.format=="PNG" and len(icon)<=12288
    image.verify()
    html=(out/"index.html").read_text()
    assert PAGES+filename in html and tag in html and "@ICON@" not in html


with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    stable=row("v0.9.0")
    newer=row("v0.10.0",True)
    rows[:]=[row("v9.0.0",True,True),row("../unsafe",True)]
    rejected(root/"empty")
    rows.append(newer)
    out=root/"preview"
    pages.generate(out,get,fetch)
    check(out,"preview/payloads.json","v0.10.0")
    assert not (out/"payloads.json").exists() and PAGES+"payloads.json" not in (out/"index.html").read_text()
    rows[:]=[row("v0.9.1",True)]*100+[stable,newer]
    out=root/"both"
    pages.generate(out,get,fetch)
    check(out,"payloads.json","v0.9.0")
    check(out,"preview/payloads.json","v0.10.0")
    assert {p.relative_to(out).as_posix() for p in out.rglob("*") if p.is_file()}=={
        "index.html","payloads.json","icons.json","preview/payloads.json"}
    rows[:]=[newer,stable,row("v0.10.2",True),row("v0.10.3",True,True)]
    out=root/"patch"
    pages.generate(out,get,fetch)
    check(out,"payloads.json","v0.9.0")
    check(out,"preview/payloads.json","v0.10.2")
    rows[:]=[stable,row("v0.8.0",True)]
    calls.clear()
    out=root/"stable"
    pages.generate(out,get,fetch)
    assert calls==["v0.9.0"]
    check(out,"preview/payloads.json","v0.9.0")
    for filename in ASSETS:
        def corrupt(tag, directory):
            fetch(tag,directory)
            (directory/filename).write_bytes(b"bad")
        rejected(root/"bad",corrupt)
    rejected(root/"wrong", lambda tag,d: fetch("v0.8.0",d))
    with patch("publish_pages.subprocess.run") as run:
        pages.download("v0.9.0",root)
        assert [c.args[0][-1] for c in run.call_args_list]==[pages.BASE+"/v0.9.0/"+name for name in ASSETS]
print("PASS preview isolation, stable promotion, pagination, exact asset URLs, icon, checksums and damaged downloads")
