"""Portable preflight. Run with the system Python before installing dependencies."""
import json
from pathlib import Path
import re
from urllib.parse import unquote, urlsplit


def check_images(root):
    readme = (root / "README.md").read_text(encoding="utf-8")
    images = re.findall(r'!\[[^\]]*\]\(\s*<?([^\s)>]+)', readme)
    images += re.findall(r'<img\b[^>]*\bsrc=["\']([^"\']+)', readme, re.I)
    for image in images:
        url = urlsplit(image)
        if url.netloc or url.scheme:
            continue
        path = root
        for part in Path(unquote(url.path)).parts:
            if part == ".." or not path.is_dir() or part not in {p.name for p in path.iterdir()}:
                raise ValueError(f"Missing README image or wrong filename case: {image}")
            path = path / part
            if path.is_symlink():
                raise ValueError(f"Expected a local README image: {image}")
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f"Missing or empty README image: {image}")
    return len(images)


def check(root):
    version = (root / "VERSION").read_text().strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Invalid VERSION")
    major, minor, patch = map(int, version.split("."))
    meta = json.loads((root / "native/sce_sys/param.json").read_text())
    if meta["titleId"] != "PPSA48753" or meta["contentVersion"] != f"{major+1:02d}.{minor:03d}.{patch:03d}":
        raise ValueError("Dashboard metadata and VERSION disagree")
    header = (root / "src/release_qr.h").read_text()
    expected = "https://github.com/prastegar/netblocker/releases/tag/v" + version
    if not header.splitlines()[0].endswith(" " + expected) or len(re.findall(r'"[01]{37}",', header)) != 37:
        raise ValueError("Regenerate the release QR with python3 tools/title/release_qr.py")
    print(f"Checked dashboard version, release link and {check_images(root)} README images")


if __name__ == "__main__":
    try:
        check(Path.cwd())
    except (OSError, ValueError, KeyError, IndexError) as error:
        raise SystemExit(f"Source check failed: {error}")
