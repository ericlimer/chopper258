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

# Terrain model (Phase 3, issue #5): heights, landing sites and emplacement
# slots for every screen, plus self-checks that the map's water and pads match
# the hardcoded rules they replaced. A failed check exits non-zero.
# Re-baseline after a deliberate terrain or model change (say why):
#     ./bin/chopper258 --dump-terrain-model > tests/terrain_model.expected
if ! "$BIN" --dump-terrain-model >"$out"; then
    grep -E 'FAIL' "$out"
    echo "FAIL terrain model: self-checks failed (above)"
    exit 1
fi
if diff -u "$here/terrain_model.expected" "$out"; then
    echo "PASS terrain model ($(grep -c '^check .*OK' "$out") checks)"
else
    echo "FAIL terrain model: derived model changed (diff above)"
    exit 1
fi
