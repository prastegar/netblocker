#!/usr/bin/env bash
# Build the daemon and the Media title together in a fresh private workspace.
set -euo pipefail
cd "$(dirname "$0")/.."
if (( $# )); then echo 'Usage: make release' >&2; exit 2; fi
if [[ -f .venv/bin/activate ]]; then source .venv/bin/activate; fi
export LLVM_CONFIG="${LLVM_CONFIG:-$(brew --prefix llvm@18)/bin/llvm-config}"
export PATH="$(dirname "$LLVM_CONFIG"):$PATH"
test -x "$LLVM_CONFIG" || { echo "Install llvm@18 or set LLVM_CONFIG"; exit 1; }
for f in coreutils gnu-sed findutils; do
    export PATH="$(brew --prefix "$f")/libexec/gnubin:$PATH"
done
export PATH="$(brew --prefix bash)/bin:$(brew --prefix grep)/libexec/gnubin:$PATH"
export LC_ALL=C LANG=C
for f in wget ninja git tar make shasum python3 pkg-config; do
    command -v "$f" >/dev/null || { echo "Missing tool: $f (see docs/INSTALL.md)"; exit 1; }
done
bash -c 'test "$BASH_VERSINFO" -ge 4' || { echo "Install Homebrew bash"; exit 1; }
python3 -c 'import fontTools, PIL, certifi, elftools, cryptography' || { echo "Install the Python dependencies in docs/INSTALL.md"; exit 1; }
ca="$(python3 -m certifi)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/backend/tools" "$work/title"
# Native tooling uses GNU stat format strings. Keep the override local.
mkdir -p "$work/bin"
export PATH="$work/bin:$PATH"
probe="$work/stat-probe"
printf 'abc' > "$probe"
if [[ "$(stat -c %s "$probe" 2>/dev/null || true)" != 3 ]]; then
    gstat="$(brew --prefix coreutils)/bin/gstat"
    if [[ ! -x "$gstat" ]]; then
        echo 'GNU stat is required. Run brew install coreutils and retry make release.' >&2
        exit 1
    fi
    ln -s "$gstat" "$work/bin/stat"
    hash -r
fi
if [[ "$(stat -c %s "$probe" 2>/dev/null || true)" != 3 ]]; then
    echo 'GNU stat size check failed. Check brew --prefix coreutils.' >&2
    exit 1
fi
# Preserve the command name expected by third-party build scripts.
if ! command -v sha256sum >/dev/null; then
    if command -v gsha256sum >/dev/null; then
        ln -s "$(command -v gsha256sum)" "$work/bin/sha256sum"
    else
        printf '%s\n' '#!/bin/sh' 'exec shasum -a 256 "$@"' > "$work/bin/sha256sum"
        chmod +x "$work/bin/sha256sum"
    fi
    export PATH="$work/bin:$PATH"
fi
python3 tools/title/assets.py

# The payload SDK supplies libcurl for the service. The foreground build
# resolves its own SDL2 package separately.
cache="${HOME}/Library/Caches/netBlocker"
mkdir -p "$cache"
sdk="$cache/pacbrew-0.41.1.tgz"
digest=e811bc2e4676c5bb7f80a8fe928d2985dce599996a5ca6b54da3e72699287887
verify_sdk() {
    [[ -f "$1" ]] && [[ "$(shasum -a 256 < "$1" | cut -d' ' -f1)" == "$digest" ]]
}
if ! verify_sdk "$sdk"; then
    curl -fL --retry 2 -o "$work/sdk.tgz" https://github.com/ps5-payload-dev/pacbrew-repo/releases/download/v0.41.1/ps5-payload-dev.tar.gz
    verify_sdk "$work/sdk.tgz" || { echo "PacBrew checksum mismatch"; exit 1; }
    mv "$work/sdk.tgz" "$sdk"
fi
tar -xzf "$sdk" -C "$work"
unset PKG_CONFIG_PATH PKG_CONFIG_LIBDIR PKG_CONFIG_SYSROOT_DIR PS5_PAYLOAD_SDK
cp -R src fonts Makefile VERSION "$work/backend/"
cp tools/font.py "$work/backend/tools/"
PS5_PAYLOAD_SDK="$work/opt/ps5-payload-sdk" bash tools/foreground.sh "$work/backend/game-state" "$work/opt/ps5-payload-sdk/bin/prospero-clang"
make -C "$work/backend" build/pairing.h build/type.h

# Export only the native build support, SDL portability shim and notices.
repo=https://github.com/kvaps/syobon-action-ps5.git
ref=9469362
git clone --filter=blob:none --no-checkout --quiet "$repo" "$work/upstream"
rev="$(git -C "$work/upstream" rev-parse --verify "$ref^{commit}")"
case "$rev" in "$ref"*) ;; *) echo "Unexpected native tools revision"; exit 1;; esac
echo "Native build support: $repo @ $rev"
paths=(Makefile tools tooling runtime src/ps5_compat.cpp LICENSE THIRD_PARTY_NOTICES.md)
if git -C "$work/upstream" cat-file -e "$rev:third_party/miniz" 2>/dev/null; then
    paths+=(third_party/miniz)
fi
git -C "$work/upstream" archive "$rev" "${paths[@]}" | tar -xf - -C "$work/title"
mkdir -p "$work/title/assets"
cp fonts/OFL.txt "$work/title/assets/"
if [[ -f native/gamecontrollerdb.txt ]]; then cp native/gamecontrollerdb.txt "$work/title/assets/"; fi
cp -R native/sce_sys "$work/title/"
cp "$work/title/sce_sys/pic0.dds" "$work/title/sce_sys/pic1.dds"
bash tools/stage-title.sh "$work/backend/build" "$work/title/src"
make -C "$work/title" app USE_CCACHE=0 APP_CATEGORY=media GAME_PACBREW_PACKAGES= PACBREW_PACKAGES=sdl2 \
    APP_DEFINITIONS=PS5=1 APP_LAPY_HELPER=0
python3 tools/title/package.py embed "$work" "$ca" "$rev"
make -C "$work/backend" build/netBlocker.elf PS5_PAYLOAD_SDK="$work/opt/ps5-payload-sdk"
python3 tools/title/package.py finish "$work" "$ca" "$rev"
