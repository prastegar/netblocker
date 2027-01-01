"""Offline release checks. No real GitHub calls, PS5 binaries or signing keys."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

sys.path.insert(0, "tools/title")
import package
import store_zip

repo = "prastegar/netblocker"
tag = "v" + package.VERSION
assets = ["netBlocker.elf", "netBlocker.elf.sha256", "netBlocker.update", store_zip.ARCHIVE]

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp) / "test checkout"
    root.mkdir()
    for name in (".gitignore", "VERSION", "native/sce_sys/param.json", "native/sce_sys/icon0.png",
                 "tools/release.sh", "tools/title/store_zip.py", "prepare_store.py"):
        (root/name).parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(name, root/name)
    shutil.copytree("publishing", root/"publishing")
    out = root/"release"
    out.mkdir()
    tools = Path(tmp)/"commands"
    tools.mkdir()
    (root/".venv/bin").mkdir(parents=True)
    interpreter = root/".venv/bin/python3"
    interpreter.write_text('#!/bin/sh\nexec "$TEST_PYTHON" "$@"\n')
    interpreter.chmod(0o755)
    env = dict(os.environ, HOME=tmp, TEST_PYTHON=sys.executable, PATH=str(tools)+os.pathsep+os.environ["PATH"])
    for k in ("NB_SIZE_BASELINE", "GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
        env.pop(k, None)

    def run(*cmd, fail=False):
        result = sp.run(cmd, cwd=root, env=env, capture_output=True, text=True)
        assert bool(result.returncode) == fail, (cmd, result.stdout, result.stderr)
        return result.stdout.strip()

    def helper(name, body):
        f = tools/name
        f.write_text("#!/bin/sh\nset -eu\n"+body)
        f.chmod(0o755)

    helper("curl", """while [ "$1" != "--output" ]; do shift; done
case "$3" in
  https://github.com/prastegar/netblocker/releases/download/v*/*) cp "release/${3##*/}" "$2" ;;
  *) exit 7 ;;
esac
""")
    helper("make", 'test "$1" = release && test "$2" = NB_REPOSITORY=prastegar/netblocker\n')
    helper("gh", '''case "$1" in
      auth) exit 0 ;;
      api) case "$2" in
        */commits/*) git rev-parse HEAD ;;
        */matching-refs/*) echo "${TEST_TAG:-}" ;;
        *) exit 5 ;;
      esac ;;
      release) printf '%s\\n' "$@" > release/arguments ;;
      *) exit 6 ;;
    esac
''')
    run("git", "init", "-q")
    run("git", "remote", "add", "origin", "git@github.com:"+repo+".git")
    run("git", "add", ".")
    run("git", "-c", "user.name=Test", "-c", "user.email=test@example.invalid",
        "commit", "--no-gpg-sign", "-qm", "Release fixture")
    command = ("bash", "tools/release.sh")
    run(*command, "prepare", fail=True)
    key = Ed25519PrivateKey.generate()
    files = {"eboot.bin": b"boot", "sce_module/libc.prx": b"runtime", "assets/BUILD.txt": b"test"}
    for name in ("sce_sys/param.json", "sce_sys/icon0.png"):
        files[name] = (root/"native"/name).read_bytes()
    archive = out/store_zip.ARCHIVE
    zip_hash = store_zip.write_archive(archive, files)
    raw = b"\x7fELF\x02\x01".ljust(18,b"\0")+b"\x3e\0"+repo.encode()+b"\0"+package.SLOT+b"data"
    raw += (store_zip.PREFIX+zip_hash).encode() + bytes(1)
    data, record = package.seal(raw,key,package.VERSION)
    digest = hashlib.sha256(data).hexdigest()
    (out/assets[0]).write_bytes(data)
    (out/assets[1]).write_text(digest+"  netBlocker.elf\n")
    run(*command, "build", fail=True)
    (out/assets[2]).write_bytes(record)
    run(*command, "build")
    run(*command, "check")
    run(*command, "verify")
    report = out/"size-report.txt"
    assert f"{len(data)}  {assets[0]}" in report.read_text()
    assert "PPSA48753/eboot.bin" in report.read_text()
    assert f"{archive.stat().st_size}  {archive.name}" in report.read_text()
    baseline = Path(tmp)/"prior build"
    baseline.mkdir()
    for name in (assets[0], archive.name):
        (baseline/name).write_bytes((out/name).read_bytes())
    env["NB_SIZE_BASELINE"] = str(baseline)
    assert "WARNING" not in run(*command, "check")
    (baseline/assets[0]).write_bytes(data[:len(data)//2])
    assert "WARNING netBlocker.elf grew" in run(*command, "check")
    env.pop("NB_SIZE_BASELINE")
    report.write_text("stale")
    run(*command, "check", fail=True)
    run(*command, "prepare")
    assert digest in (out/"release-notes.md").read_text()
    listing = out/"PPSA48753.json"
    saved = listing.read_bytes()
    app = json.loads(saved)
    assert app["internalOnly"] is True and app["version"] == tag
    assert app["sha256"] == zip_hash and app["titleid"] == "PPSA48753"
    assert app["artifact_url"] == f"https://github.com/{repo}/releases/download/{tag}/{archive.name}"
    listing.write_text("{}")
    run(*command, "check", fail=True)
    listing.write_bytes(saved)
    # Both signed builds share a version. Each must pass alone, neither crossed pair may pass.
    other_hash = store_zip.write_archive(archive, {**files, "eboot.bin": b"different build"})
    run(*command, "prepare", fail=True)
    other, other_record = package.seal(raw.replace(zip_hash.encode(), other_hash.encode()), key, package.VERSION)
    (out/assets[0]).write_bytes(other)
    (out/assets[1]).write_text(hashlib.sha256(other).hexdigest()+"  netBlocker.elf\n")
    (out/assets[2]).write_bytes(other_record)
    run(*command, "prepare")
    run(*command, "check")
    assert store_zip.write_archive(archive, files) == zip_hash
    run(*command, "prepare", fail=True)
    (out/assets[0]).write_bytes(data)
    (out/assets[1]).write_text(digest+"  netBlocker.elf\n")
    (out/assets[2]).write_bytes(record)
    run(*command, "prepare")
    run(*command, "check")
    env["TEST_TAG"] = "refs/tags/"+tag
    run(*command, "draft", fail=True)
    assert not (out/"arguments").exists()
    env.pop("TEST_TAG")
    run(*command, "draft")
    args = (out/"arguments").read_text().splitlines()
    assert args[:3] == ["release","create",tag]
    assert args[args.index("--target")+1] == run("git","rev-parse","HEAD")
    assert args[args.index("--repo")+1] == repo
    assert "--draft" in args and "--prerelease" in args and "--latest=false" in args
    assert args[-4:] == ["release/"+a for a in assets]
    assert not any(a.endswith(".json") for a in args)
    for name in assets:
        path = out/name
        original = path.read_bytes()
        path.write_bytes(original+b"broken")
        run(*command, "check", fail=True)
        path.write_bytes(original)
    run(*command,"prepare")
    run("git","remote","set-url","origin","https://github.com/other/project.git")
    run(*command,"draft",fail=True)
    print("PASS signed fixture, paired ZIP, catalog, four uploads, draft only, tag conflict, wrong repo and altered assets")
