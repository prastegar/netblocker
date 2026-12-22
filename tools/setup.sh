#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
command -v brew >/dev/null || { echo "Install Homebrew first."; exit 1; }
missing=()
for pkg in llvm@18 bash coreutils grep gnu-sed findutils ninja pkg-config wget; do
    if ! brew list --versions "$pkg" >/dev/null 2>&1; then missing+=("$pkg"); fi
done
if (( ${#missing[@]} )); then brew install "${missing[@]}"; fi
if [[ ! -x .venv/bin/python3 ]]; then python3 -m venv .venv; fi
.venv/bin/python3 -m pip install 'pillow>=11' certifi fonttools pyelftools cryptography
