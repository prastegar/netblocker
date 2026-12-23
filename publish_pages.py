"""Generate a fresh Pages artifact from public release files. Never execute an ELF."""
import argparse
from datetime import datetime
import json
from pathlib import Path
import re
import subprocess
import tempfile

from prepare_store import ASSETS, ELF, NAME, PROJECT, catalog, catalog_icon, check_assets, require

API = f"repos/{PROJECT}/releases"
BASE = f"https://github.com/{PROJECT}/releases/download"
TAG = re.compile(r"v(?:0|[1-9][0-9]{0,2})(?:\.(?:0|[1-9][0-9]{0,2})){2}")


def api(path):
    data = subprocess.check_output(["gh", "api", path], timeout=60)
    return json.loads(data)


def channels(get=api):
    # Recompute both feeds even on an old event or a manual retry.
    releases = []
    page = 1
    while True:
        batch = get(f"{API}?per_page=100&page={page}")
        require(isinstance(batch, list), "Expected a list of releases")
        releases.extend(r for r in batch if not r["draft"] and r["published_at"])
        if len(batch) < 100:
            break
        page += 1
    stable = None
    if any(not r["prerelease"] for r in releases):
        stable = get(API + "/latest")
        require(not stable["prerelease"] and not stable["draft"] and stable["published_at"],
                "Unexpected non-stable release in Latest")
        require(TAG.fullmatch(stable["tag_name"]), "Expected a stable tag like v0.9.0")
    def version(row):
        return tuple(map(int, row["tag_name"][1:].split(".")))
    candidates = [r for r in releases if r["prerelease"] and TAG.fullmatch(r["tag_name"])]
    if stable:
        candidates.append(stable)
    preview = max(candidates, key=version, default=None)
    require(preview, "No published netBlocker release with a vX.Y.Z tag")
    return stable, preview


def download(tag, directory):
    require(TAG.fullmatch(tag), "Unsafe or invalid release tag")
    for filename in ASSETS:
        limit = 64 * 1024 * 1024 if filename == ELF else 1024
        subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                        "--proto", "=https", "--proto-redir", "=https", "--max-redirs", "5",
                        "--retry", "3", "--max-time", "120", "--max-filesize", str(limit),
                        "--output", str(directory / filename), f"{BASE}/{tag}/{filename}"],
                       check=True, timeout=520)


def metadata(row, fetch):
    tag = row["tag_name"]
    day = datetime.fromisoformat(row["published_at"].replace("Z", "+00:00")).date().isoformat()
    with tempfile.TemporaryDirectory() as tmp:
        fetch(tag, Path(tmp))
        digest = check_assets(PROJECT, tag[1:], Path(tmp))
    return catalog(PROJECT, tag, digest, day)


def generate(out, get=api, fetch=download):
    require(not out.exists(), "Use a fresh output directory")
    stable, preview = channels(get)
    stable_feed = metadata(stable, fetch) if stable else None
    preview_feed = stable_feed if preview is stable else metadata(preview, fetch)
    icons = {"icons": {NAME: catalog_icon()}}
    template = Path("publishing/index.html").read_text(encoding="utf-8")
    page = template.replace("@PREVIEW@", preview["tag_name"]).replace("@ICON@", icons["icons"][NAME])
    if stable:
        page = page.replace("@STABLE@", stable["tag_name"])
    else:
        page = re.sub(r'<!-- stable:start -->.*?<!-- stable:end -->', '', page, flags=re.S)
    # Only public metadata and the static page go into the deployable tree.
    out.mkdir(parents=True)
    (out/"preview").mkdir()
    (out/"index.html").write_text(page, encoding="utf-8")
    def write(name, obj):
        (out/name).write_text(json.dumps(obj, indent=2)+"\n", encoding="utf-8")
    write("icons.json", icons)
    if stable_feed:
        write("payloads.json", stable_feed)
    write("preview/payloads.json", preview_feed)
    print("Stable:", stable["tag_name"] if stable else "unavailable", "Preview:", preview["tag_name"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    generate(parser.parse_args().output)
