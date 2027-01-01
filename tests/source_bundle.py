from hashlib import sha256
from pathlib import Path
import sys
import tempfile
from zipfile import ZipFile

sys.path.insert(0, ".")
from tools.source_bundle import export, read_zip, PREFIX

with tempfile.TemporaryDirectory() as work:
    dest = Path(work)
    original = {"VERSION": (b"0.10.1", False), "Makefile": (b"all:", False),
                "tools/release.sh": (b"exit 0", False), "docs/test.png": (b"image", False)}
    export(original, dest)
    base = dest / "netBlocker-0.10.1-source.zip"
    changed = {**original, "VERSION": (b"0.10.2", False), "tools/release.sh": (b"exit 0", True),
               "docs/health.png": (b"example", False)}
    export(changed, dest, base)
    delta = dest / "netBlocker-0.10.2-changes.zip"
    with ZipFile(delta) as z:
        assert sha256(base.read_bytes()).hexdigest().encode() in z.comment
        assert set(z.namelist()) == {"VERSION", "tools/release.sh", "docs/health.png"}
    merged = read_zip(base.read_bytes(), PREFIX)
    merged.update(read_zip(delta.read_bytes(), ""))
    assert merged == changed
    for invalid in ("key.key", "build/pairing.h", "release/export", "../file", "DOCS/Test.png", None):
        bad = changed.copy()
        if invalid:
            bad[invalid] = (b"x", False)
        else:
            del bad["docs/test.png"]
        try:
            export(bad, dest, base)
        except ValueError:
            continue
        raise AssertionError(invalid)
print("PASS source overlay, executable flags, duplicate paths, private files and deletions")
