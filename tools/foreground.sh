#!/usr/bin/env bash
# Stage just the static detector library inputs from a verified Git object.
# No upstream Makefile, daemon, TCP listener or prebuilt binary is used.
set -euo pipefail
dest=${1:?expected staging directory}
repo=https://github.com/StonedModder/ps-game-state-lib.git
rev=963a0e256ab32090143d44dc7964551aca70ed77
mkdir -p "$dest"
temp=$(mktemp -d "$dest/.fetch.XXXXXXXX")
trap 'rm -rf "$temp"' EXIT
if [[ -n "${NB_GAME_STATE_SOURCE:-}" ]]; then
    checkout=$NB_GAME_STATE_SOURCE
else
    checkout="$temp/repository"
    git clone --quiet --no-checkout "$repo" "$checkout"
fi
if [[ $(git -C "$checkout" rev-parse --verify "$rev^{commit}") != "$rev" ]]; then
    echo "Missing PS Game State Lib revision $rev in $checkout" >&2
    exit 1
fi
git -C "$checkout" show "$rev:src/fg_state.c" > "$temp/fg_state.c"
git -C "$checkout" show "$rev:include/fg_state.h" > "$temp/fg_state.h"
git -C "$checkout" show "$rev:LICENSE" > "$temp/LICENSE"
for name in fg_state.c fg_state.h LICENSE; do
    test -s "$temp/$name"
    mv "$temp/$name" "$dest/$name"
done
printf '%s\n' "$rev" > "$dest/REVISION"
# Check the actual SDK header before building the much larger Media title.
# Select a named title array, never a hard-coded offset into a wire packet.
compiler=${2:?expected SDK compiler}
# Use a named C input and compile only. A forced input language also applies
# to startup objects appended by the SDK driver, including crt1.o.
for member in titleid title_id; do
    cat > "$temp/$member.c" <<CHECK
#include <stdint.h>
#include "fg_state.h"
int probe(void) {
    struct fg_state_response s={0};
    _Static_assert(sizeof s.$member >= 10, "Title buffer too small");
    return fg_state_query(&s) || s.classification != FG_STATE_CLASS_ACTIVE_RUNNING ||
           s.confidence == 0 || !s.$member[0];
}
CHECK
    if "$compiler" -std=gnu11 -DPS5=1 -I"$dest" -c "$temp/$member.c" \
            -o "$temp/$member.o" 2>"$temp/$member.err" && [[ -s "$temp/$member.o" ]]; then
        printf '#define NB_FG_TITLE %s\n' "$member" > "$dest/fg_member.h"
        echo "PS Game State Lib $rev staged for netBlocker"
        exit 0
    fi
done
cat "$temp/titleid.err" "$temp/title_id.err" >&2
echo 'Could not compile the PS Game State Lib probes. Check the SDK and header diagnostics above.' >&2
exit 1
