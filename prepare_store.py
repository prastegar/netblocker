#!/usr/bin/env python3
"""Prepare a netBlocker release for PLDMGR locally. Never uploads or signs.

Run in the project directory after make setup and a signed build.
    make release NB_REPOSITORY=OWNER/netBlocker
    .venv/bin/python3 prepare_store.py OWNER/netBlocker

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


def prepare(repo):
    require(re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9-]{0,38}/[a-zA-Z0-9][a-zA-Z0-9_.-]{0,99}", repo),
            "Use a GitHub owner/repository with the exact spelling from your build")
    version = Path("VERSION").read_text().strip()
    digest = check_build(repo, version)
    tag = "v" + version
    project = "https://github.com/" + repo
    pinned = f"{project}/releases/download/{tag}"
    source = f"{project}/releases/latest/download/payloads.json"
    description = ("Local DNS filtering with a Media dashboard, blocklists, profiles and diagnostics. "
                   "Fresh installs block PSN, telemetry and system update domains by default.")
    item = {
        "id": NAME, "name": "netBlocker", "filename": ELF, "url": f"{pinned}/{ELF}",
        "version": tag, "last_update": datetime.now(timezone.utc).date().isoformat(),
        "category": "Networking", "description": description, "checksum": digest,
        "source": project + "/releases", "icon_key": NAME,
    }
    catalog = {"name": "netBlocker", "payloads": [item], "icons_url": pinned + "/icons.json"}
    icons = {"icons": {NAME: catalog_icon()}}
    notes = f"""# netBlocker {tag}

{description}

- Start one copy of netBlocker.elf using your loader. It installs its paired Media dashboard (PPSA48753). Keep the service running.
- The dashboard uses TCP 19780 on loopback. DNS uses UDP 53 on IPv4 and IPv6 loopback. Stop other local DNS listeners first.
- Save your previous DNS settings. Check the listeners and dashboard before directing DNS to the service. Restore working DNS before stopping it.
- Blocking PSN may prevent sign-in and online play. Toggle the preset on Overview as needed. Filtering affects DNS reaching the service, including background apps.
- The background ELF includes automatic game detection. App discovery uses ShadowMountPlus or readable local metadata.
- If PLDMGR installed the ELF, manage that copy through PLDMGR. In-app replacement supports only /data/netBlocker/netBlocker.elf.
- Back up /data/netBlocker before upgrading. Close Media and stop the old service before starting the new copy.
- SHA-256 of {ELF} is `{digest}`.
"""
    request = f"""# Payload request — netBlocker

Please consider adding netBlocker to the catalog under Networking.

{description}

- Project and releases [netBlocker]({project}/releases)
- Release [{tag}]({project}/releases/tag/{tag})
- Direct asset [{ELF}]({pinned}/{ELF}) with stable asset name across releases
- SHA-256 `{digest}`
- [PLDMGR catalog]({pinned}/payloads.json) and [icon catalog]({pinned}/icons.json)
- Installs a Media title (PPSA48753) and runs a background DNS service. Uses /data/netBlocker and /data/homebrew/PPSA48753.
- Requires free loopback ports UDP 53 and TCP 19780. Avoid duplicate launches and other local DNS services.
- Game detection is built into the background ELF. ShadowMountPlus supplies game artwork and metadata when available.
- Tested firmware and loader versions — [replace with confirmed results]
- Distribution license or permission to mirror — [fill in before submitting]

Thank you for reviewing the request.
"""
    outputs = {"icons.json": json.dumps(icons, indent=2) + "\n",
               "release-notes.md": notes, "listing-request.md": request,
               "payloads.json": json.dumps(catalog, indent=2) + "\n"}
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        for name, body in outputs.items():
            (Path(tmp) / name).write_text(body, encoding="utf-8")
        for name in outputs:
            (Path(tmp) / name).replace(OUT / name)
    print("Release tag", tag)
    print("Attach these five assets to the same GitHub release")
    for filename in ASSETS:
        print("  ", OUT / filename)
    print("Review release/release-notes.md and fill in release/listing-request.md.")
    print("The drafts are regenerated each run. Keep edited copies separately.")
    print("Version-specific PLDMGR source", pinned + "/payloads.json")
    print("Stable PLDMGR source after marking Latest", source)
    print("No files uploaded.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("repo", metavar="OWNER/REPOSITORY")
    args = parser.parse_args()
    try:
        prepare(args.repo)
    except (ValueError, KeyError, OSError) as exc:
        parser.exit(1, f"Cannot prepare catalog. {exc}\nRun from the source root after a signed make release.\n")
