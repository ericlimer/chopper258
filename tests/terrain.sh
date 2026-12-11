#!/usr/bin/env bash
#
# Terrain snapshot test (Phase 2, issue #4). Draws every screen id headless from
# fixed start states and diffs the per-screen framebuffer hash + leaked graphics
# state against tests/terrain.expected, which was generated from the original
# hardcoded DrawGroundN() functions. Covers the screens no golden flies over.
#
# To re-baseline after a DELIBERATE terrain change (say why in the commit):
#     ./bin/chopper258 --dump-terrain > tests/terrain.expected
#
set -u
BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"

out="$(mktemp)"
trap 'rm -f "$out"' EXIT

if ! "$BIN" --dump-terrain >"$out"; then
    echo "FAIL terrain snapshot: $BIN --dump-terrain exited non-zero"
    exit 1
fi
if diff -u "$here/terrain.expected" "$out"; then
    echo "PASS terrain snapshot ($(wc -l <"$out" | tr -d ' ') screen/state pairs)"
else
    echo "FAIL terrain snapshot: terrain drawing changed (diff above)"
    exit 1
fi
