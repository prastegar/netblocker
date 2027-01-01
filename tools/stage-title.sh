#!/usr/bin/env bash
# Shared by the macOS release and the Linux standalone-source check.
set -euo pipefail
generated=$1
dest=$2
mkdir -p "$dest"
cp native/title.c src/*.h src/{display,platform,protocol,state_decode,render}.c \
    "$generated/"{pairing,type}.h "$dest/"
printf '#define NB_VERSION "%s"\n' "$(cat VERSION)" > "$dest/nb_version.h"
# Only official builds can point at the project's versioned download.
if [[ "${NB_REPOSITORY:-}" == prastegar/netblocker ]]; then
    printf '#define NB_RELEASE_LINK 1\n' >> "$dest/nb_version.h"
fi
