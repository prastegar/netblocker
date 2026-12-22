#!/usr/bin/env python3
"""Prepare a netBlocker release for PLDMGR locally. Never uploads or signs.

Run in the project directory after make setup and a signed build.
    make release NB_REPOSITORY=prastegar/netblocker
    .venv/bin/python3 prepare_store.py prastegar/netblocker

Create a public GitHub release tagged v<VERSION> and attach the five assets
printed below. For a stable channel, mark it as Latest. The source URL uses
Latest. For prerelease testing use the version-specific URL instead.
"""
import argparse
import base64
from datetime import datetime, timezone
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
import struct
import tempfile

from PIL import Image

OUT = Path("release")
ELF = "netBlocker.elf"
NAME = "netblocker"
ASSETS = [ELF, ELF + ".sha256", "netBlocker.update", "payloads.json", "icons.json"]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_build(repo, version):
    """Check consistency of the packager's outputs. Signing stays in package.py."""
    for filename in ASSETS[:3]:
        file = OUT / filename
        require(file.is_file() and not file.is_symlink(), f"Missing or unsafe build file {file}")
    path = OUT / ELF
    require(128 <= path.stat().st_size <= 64 * 1024 * 1024, "Unexpected ELF size")
    raw = path.read_bytes()
    require(raw.startswith(b"\x7fELF\x02\x01") and raw[18:20] == b"\x3e\x00",
            "Expected the final x86-64 ELF")
    digest = sha256(raw).hexdigest()
    require((OUT / (ELF + ".sha256")).read_text().split() == [digest, ELF],
            "Checksum mismatch. Rebuild before publishing.")
    record = (OUT / "netBlocker.update").read_bytes()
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
    meta = json.loads(Path("native/sce_sys/param.json").read_text())
    require(meta["titleId"] == "PPSA48753" and
            meta["contentVersion"] == f"{major+1:02d}.{minor:03d}.{patch:03d}",
            "Media title or version mismatch")
    return digest


def catalog_icon():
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
    if digest:
        item["checksum"] = digest
    return {"name": "netBlocker", "payloads": [item], "icons_url": pinned + "/icons.json"}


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


def verify_catalog(repo, tag, digest):
    for name in ASSETS[3:] + ["release-notes.md"]:
        path = OUT / name
        require(path.is_file() and not path.is_symlink(), f"Missing or unsafe file {path}")
    obj = json.loads((OUT / "payloads.json").read_text())
    day = obj["payloads"][0]["last_update"]
    require(datetime.strptime(day, "%Y-%m-%d").date().isoformat() == day, "Invalid release date")
    require(obj == catalog(repo, tag, digest, day), "Catalog does not match the final ELF or release")
    icons = json.loads((OUT / "icons.json").read_text())
    require(icons == {"icons": {NAME: catalog_icon()}}, "Icon catalog mismatch")
    notes = (OUT / "release-notes.md").read_text(encoding="utf-8")
    require(digest in notes and tag in notes, "Release notes need the current version and SHA-256")


def prepare(repo, check=False):
    require(re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9-]{0,38}/[a-zA-Z0-9][a-zA-Z0-9_.-]{0,99}", repo),
            "Use the same GitHub owner/repository as the signed build")
    version = Path("VERSION").read_text().strip()
    require(OUT.is_dir() and not OUT.is_symlink(), "Missing or unsafe release directory")
    digest = check_build(repo, version)
    tag = "v" + version
    project = "https://github.com/" + repo
    if not check:
        day = datetime.now(timezone.utc).date().isoformat()
        files = documents(repo, tag, digest)
        files["icons.json"] = json.dumps({"icons": {NAME: catalog_icon()}}, indent=2) + "\n"
        files["payloads.json"] = json.dumps(catalog(repo, tag, digest, day), indent=2) + "\n"
        with tempfile.TemporaryDirectory(dir=OUT) as tmp:
            for name, body in files.items():
                (Path(tmp) / name).write_text(body, encoding="utf-8")
            for name in files:
                (Path(tmp) / name).replace(OUT / name)
    verify_catalog(repo, tag, digest)
    print("Release consistency checks passed for", repo, tag)
    print("SHA-256", digest)
    for name in ASSETS:
        print("  ", OUT / name)
    print("Use release/release-notes.md for GitHub and release/listing-request.md for the mirror.")
    print("PLDMGR version source", f"{project}/releases/download/{tag}/payloads.json")
    print("PLDMGR stable source after marking Latest", project + "/releases/latest/download/payloads.json")
    print("No files uploaded by prepare_store.py.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("repo", nargs="?", default=PROJECT, metavar="OWNER/REPOSITORY")
    parser.add_argument("--check", action="store_true", help="Validate existing assets without writing")
    args = parser.parse_args()
    try:
        prepare(args.repo, args.check)
    except (ValueError, KeyError, OSError, IndexError, TypeError) as exc:
        parser.exit(1, f"Cannot prepare catalog. {exc}\nRun from the source root after a signed make release.\n")
