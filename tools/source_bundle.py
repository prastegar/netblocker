"""Export a committed source tree and optionally a verified overlay for a known full ZIP."""
import argparse
from hashlib import sha256
from io import BytesIO
from pathlib import Path, PurePosixPath
import re
import stat
import subprocess
import tarfile
import tempfile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

PREFIX = "netBlocker/"


def validate(name):
    parts = PurePosixPath(name).parts
    if (not name or name.startswith("/") or "\\" in name or ":" in name or
            "/".join(parts) != name or set(parts) & {"..", ".git", "build", "release",
            "__pycache__", "netBlocker-data", ".venv", "pairing.h", ".env"} or
            name.lower().endswith((".key", ".pem", ".elf", ".pyc", ".p12", ".pfx", ".o"))):
        raise ValueError(f"Unexpected source entry {name!r}")


def read_zip(data, prefix):
    files, seen = {}, set()
    with ZipFile(BytesIO(data)) as archive:
        for info in archive.infolist():
            if info.is_dir():
                continue
            mode = info.external_attr >> 16
            if (not info.filename.startswith(prefix) or
                    stat.S_IFMT(mode) not in (0, stat.S_IFREG)):
                raise ValueError(f"Invalid source archive entry {info.filename}")
            name = info.filename[len(prefix):]
            validate(name)
            if name.casefold() in seen:
                raise ValueError(f"Duplicate path {name}")
            seen.add(name.casefold())
            files[name] = (archive.read(info), bool(mode & 0o111))
    return files


def committed():
    if subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=normal"]):
        raise ValueError("Commit your source changes before creating source archives")
    data = subprocess.check_output(["git", "archive", "--format=tar", "HEAD"])
    files = {}
    with tarfile.open(fileobj=BytesIO(data)) as archive:
        for info in archive:
            if info.isdir():
                continue
            validate(info.name)
            if not info.isfile():
                raise ValueError(f"Expected regular file {info.name}")
            files[info.name] = (archive.extractfile(info).read(), bool(info.mode & 0o111))
    return files


def write_zip(path, files, prefix, comment):
    with ZipFile(path, "w", compression=ZIP_DEFLATED) as archive:
        archive.comment = comment.encode()
        for name, (payload, executable) in sorted(files.items()):
            validate(name)
            item = ZipInfo(prefix + name)
            item.create_system = 3
            item.external_attr = (stat.S_IFREG | (0o755 if executable else 0o644)) << 16
            archive.writestr(item, payload, compress_type=ZIP_DEFLATED, compresslevel=9)
    restored = read_zip(path.read_bytes(), prefix)
    if restored != files:
        raise ValueError("Source archive differs from input")
    return restored


def export(target, dest, base=None):
    version = target["VERSION"][0].decode().strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Invalid source version")
    stem = f"netBlocker-{version}"
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest) as work:
        full = Path(work) / (stem + "-source.zip")
        final = write_zip(full, target, PREFIX, f"netBlocker {version} complete source")
        outputs = [full]
        if base:
            raw = base.read_bytes()
            old = read_zip(raw, PREFIX)
            if "VERSION" not in old or "Makefile" not in old:
                raise ValueError("Use a complete netBlocker source ZIP as the baseline")
            if old.keys() - final.keys():
                raise ValueError("An overlay cannot remove files. Export only the full archive.")
            changes = {name: data for name, data in final.items() if old.get(name) != data}
            if not changes:
                raise ValueError("No changes from baseline")
            patch = Path(work) / (stem + "-changes.zip")
            note = f"Base ZIP SHA-256 {sha256(raw).hexdigest()}\nTarget ZIP SHA-256 {sha256(full.read_bytes()).hexdigest()}"
            old.update(write_zip(patch, changes, "", note))
            if old != final:
                raise ValueError("Applied overlay differs from the complete source")
            print(note)
            print(f"Verified {len(changes)} replacements against {len(final)} files including execute bits")
            outputs.append(patch)
        for file in outputs:
            print(file.replace(dest / file.name))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, help="previous complete netBlocker source ZIP")
    parser.add_argument("--output", type=Path, default=Path("build/source"))
    args = parser.parse_args()
    try:
        export(committed(), args.output, args.base)
    except (OSError, ValueError, KeyError) as error:
        raise SystemExit(f"Cannot export source. {error}")
