#!/usr/bin/env bash
#
# Promote a recorded play session into a golden (make promote S=... NAME=...).
#
# Every normal launch of the game keeps a recording of itself (base/harness.h,
# "session recordings"). This copies one into tests/golden/ under NAME, but only
# if this build replays it green. With no S it lists the latest sessions.
# GOLDEN_DIR overrides the destination (tests/sessions.sh does this).
#
set -u

BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"
golden_dir="${GOLDEN_DIR:-$here/golden}"
sessions="${XDG_STATE_HOME:-$HOME/.local/state}/chopper258/sessions"
src="${1:-}"
name="${2:-}"

die() { echo "promote: $*" >&2; exit 2; }

shopt -s nullglob
all=("$sessions"/[0-9]*.rec)     # names start with the launch time: oldest first

if [ -z "$src" ] || [ -z "$name" ]; then
    echo "usage: make promote S=<session|last> NAME=<golden name>"
    echo
    if [ ${#all[@]} -eq 0 ]; then
        echo "No sessions in $sessions yet: play a mission to its end."
    else
        echo "Latest sessions in $sessions (newest last):"
        for f in "${all[@]}"; do basename "$f" .rec; done | tail -15 | sed 's/^/  /'
    fi
    exit 2
fi

if [ "$src" = last ]; then
    [ ${#all[@]} -gt 0 ] || die "no sessions in $sessions"
    src="${all[${#all[@]}-1]}"
fi
src="${src%.rec}"
[ -f "$src.rec" ] || src="$sessions/$src"
[ -f "$src.rec" ]    || die "no such session: ${1%.rec}"
[ -f "$src.digest" ] || die "$src.rec has no .digest beside it"

name="${name%.rec}"
[[ "$name" =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]] || die "bad golden name: $name"
[ ! -e "$golden_dir/$name.rec" ] && [ ! -e "$golden_dir/$name.digest" ] \
    || die "$name already exists in $golden_dir; pick another name or delete it first"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cp "$src.rec" "$tmp/$name.rec" && cp "$src.digest" "$tmp/$name.digest" || die "copy failed"

if ! BIN="$BIN" GOLDEN_DIR="$tmp" bash "$here/run.sh" >"$tmp/out" 2>&1; then
    cat "$tmp/out"
    echo "promote: $(basename "$src") does not replay green on this build; not promoted." >&2
    exit 1
fi
grep '^PASS' "$tmp/out"
cp "$tmp/$name.rec" "$tmp/$name.digest" "$golden_dir/" || die "copy to $golden_dir failed"
echo "Promoted $(basename "$src") to $golden_dir/$name.rec (+ .digest)."
