#!/usr/bin/env python3
"""Check the signed build and prepare release text. No uploads or signing."""
import argparse
import base64
from hashlib import sha256
from io import BytesIO
import json
import os
import zipfile
from pathlib import Path
import re
import struct
import tempfile
from tools.title import store_zip


OUT = Path("release")
ELF = "netBlocker.elf"
NAME = "netblocker"
ASSETS = [ELF, ELF + ".sha256", "netBlocker.update"]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_assets(repo, version, directory):
    """Check consistency of the packager's outputs. Signing stays in package.py."""
    for filename in ASSETS:
        file = directory / filename
        require(file.is_file() and not file.is_symlink(), f"Missing or unsafe build file {file}")
    path = directory / ELF
    require(128 <= path.stat().st_size <= 64 * 1024 * 1024, "Unexpected ELF size")
    raw = path.read_bytes()
    require(raw.startswith(b"\x7fELF\x02\x01") and raw[18:20] == b"\x3e\x00",
            "Expected the final x86-64 ELF")
    digest = sha256(raw).hexdigest()
    require((directory / (ELF + ".sha256")).read_text().split() == [digest, ELF],
            "Checksum mismatch. Rebuild before publishing.")
    record = (directory / "netBlocker.update").read_bytes()
    require(len(record) == 128, "Expected the 128-byte release record")
    magic, major, minor, patch, size, offset, expected = struct.unpack("<12s5I32s", record[:64])
    require(magic == b"netBlocker3\0" and f"{major}.{minor}.{patch}" == version,
            "Release record and VERSION disagree")
    require(size == len(raw) and raw[offset:offset+128] == record,
            "ELF and update record must come from the same build")
    h = sha256(raw[:offset])
    h.update(bytes(128))
    h.update(raw[offset+128:])
    require(h.digest() == expected, "The ELF does not match the recorded digest")
    require(re.search(rb"(?<![A-Za-z0-9-])" + re.escape(repo.encode("ascii")) + rb"\x00", raw),
            "Repository does not match NB_REPOSITORY")
    return digest


def check_build(repo, version):
    digest = check_assets(repo, version, OUT)
    major, minor, patch = (int(x) for x in version.split("."))
    meta = json.loads(Path("native/sce_sys/param.json").read_text())
    require(meta["titleId"] == "PPSA48753" and
            meta["contentVersion"] == f"{major+1:02d}.{minor:03d}.{patch:03d}",
            "Media title or version mismatch")
    archive_hash = store_zip.verify_archive(OUT/store_zip.ARCHIVE, (OUT/ELF).read_bytes(), meta)
    return digest, archive_hash


def size_report(version):
    """Report real package bytes. Use a separate approved build directory for comparisons."""
    totals = {name: (OUT / name).stat().st_size for name in (ELF, store_zip.ARCHIVE)}
    baseline = os.environ.get("NB_SIZE_BASELINE")
    lines = ["netBlocker v" + version, "Bytes  Release file"]
    for name, size in totals.items():
        lines.append(f"{size}  {name}")
        print(f"{name}  {size:,} bytes")
        if baseline:
            previous = Path(baseline) / name
            require(previous.is_file() and not previous.samefile(OUT / name),
                    f"Select a separate baseline directory containing {name}")
            reference = previous.stat().st_size
            require(reference > 0, f"Empty size baseline for {name}")
            if size * 100 > reference * 110:
                print(f"WARNING {name} grew {100*(size-reference)/reference:.1f}% from {reference:,} bytes")
    lines += ["", "Compressed bytes  Original bytes  ZIP member"]
    with zipfile.ZipFile(OUT / store_zip.ARCHIVE) as archive:
        for info in archive.infolist():
            if not info.is_dir():
                lines.append(f"{info.compress_size}  {info.file_size}  {info.filename}")
    return "\n".join(lines) + "\n"


def catalog_icon():
    from PIL import Image
    # PLDMGR limits the entire URI, including the PNG prefix, to 12,288 characters.
    with Image.open("native/sce_sys/icon0.png") as original:
        require(original.width == original.height, "Expected square app artwork")
        rgb = original.convert("RGBA")
        for size in (128, 112, 96):
            im = rgb.resize((size, size), Image.Resampling.LANCZOS)
            for colors in (256, 128, 64):
                buf = BytesIO()
                im.quantize(colors=colors).save(buf, "PNG", optimize=True)
                uri = "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode("ascii")
                if len(uri) <= 12288:
                    return uri
    raise ValueError("Icon exceeds PLDMGR's size limit")


PROJECT = "prastegar/netblocker"
PAGES = "https://prastegar.github.io/netblocker/"
DESCRIPTION = ("PS5 DNS filter with a Media dashboard, game profiles, redirects and diagnostics. "
               "New installs block PSN, telemetry and system update domains by default.")


def catalog(repo, tag, digest, day):
    project = "https://github.com/" + repo
    pinned = f"{project}/releases/download/{tag}"
    item = {
        "id": NAME, "name": "netBlocker", "filename": ELF, "url": f"{pinned}/{ELF}",
        "version": tag, "last_update": day, "category": "Networking",
        "description": DESCRIPTION, "source": project + "/releases",
        "author": repo.split("/")[0], "icon_key": NAME,
    }
    item["checksum"] = digest
    return {"name": "netBlocker", "payloads": [item], "icons_url": PAGES + "icons.json"}


def documents(repo, tag, digest):
    folder = Path("publishing") / tag
    result = {}
    for filename in ("release-notes.md", "listing-request.md"):
        path = folder / filename
        if path.is_file():
            body = path.read_text(encoding="utf-8").replace(PROJECT, repo)
        else:
            body = (f"# netBlocker {tag}\n\n{DESCRIPTION}\n\n"
                    f"[Release](https://github.com/{repo}/releases/tag/{tag})\n")
            if filename == "listing-request.md":
                body += "\nAdd verified compatibility results and permission to mirror before submitting.\n"
        result[filename] = body.rstrip() + f"\n\nSHA-256 of `{ELF}`\n\n```text\n{digest}\n```\n"
    return result


def verify_notes(tag, digest):
    require((OUT / "release-notes.md").is_file() and not (OUT / "release-notes.md").is_symlink(),
            "Missing or unsafe release notes")
    notes = (OUT / "release-notes.md").read_text(encoding="utf-8")
    require(digest in notes and tag in notes, "Release notes need the current version and SHA-256")


def prepare(repo, check=False):
    require(re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9-]{0,38}/[a-zA-Z0-9][a-zA-Z0-9_.-]{0,99}", repo),
            "Use the same GitHub owner/repository as the signed build")
    version = Path("VERSION").read_text().strip()
    require(OUT.is_dir() and not OUT.is_symlink(), "Missing or unsafe release directory")
    digest, archive_hash = check_build(repo, version)
    tag = "v" + version
    report = size_report(version)
    listing = store_zip.listing(repo, tag, archive_hash)
    filename = store_zip.TITLE + '.json'
    if not check:
        files = documents(repo, tag, digest)
        files[filename] = listing
        files["size-report.txt"] = report
        files['release-notes.md'] += f'\nSHA-256 of `{store_zip.ARCHIVE}`\n\n```text\n{archive_hash}\n```\n'
        with tempfile.TemporaryDirectory(dir=OUT) as tmp:
            for name, body in files.items():
                (Path(tmp) / name).write_text(body, encoding="utf-8")
            for name in files:
                (Path(tmp) / name).replace(OUT / name)
    require(not (OUT/"size-report.txt").is_symlink() and (OUT/"size-report.txt").read_text() == report,
            "Stale package size report. Run bash tools/release.sh prepare.")
    verify_notes(tag, digest)
    require(archive_hash in (OUT/'release-notes.md').read_text(encoding='utf-8'), 'Missing dashboard checksum')
    require(not (OUT/filename).is_symlink() and (OUT/filename).read_text() == listing,
            'Stale store record. Run bash tools/release.sh prepare.')
    print('ProsperoStore record for catalog review', OUT/filename)
    print('Dashboard SHA-256', archive_hash)
    print("Release consistency checks passed for", repo, tag)
    print("SHA-256", digest)
    for name in ASSETS + [store_zip.ARCHIVE]:
        print("  ", OUT / name)
    print("Use release/release-notes.md for GitHub and release/listing-request.md for the mirror.")
    print("PLDMGR stable feed after Pages deployment:", PAGES + "payloads.json")
    print("PLDMGR preview feed:", PAGES + "preview/payloads.json")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("repo", nargs="?", default=PROJECT, metavar="OWNER/REPOSITORY")
    parser.add_argument("--check", action="store_true", help="Validate existing assets without writing")
    args = parser.parse_args()
    try:
        prepare(args.repo, args.check)
    except (ValueError, KeyError, OSError, IndexError, TypeError) as exc:
        parser.exit(1, f"Cannot prepare catalog. {exc}\nRun from the source root after a signed make release.\n")
