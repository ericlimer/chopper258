#!/usr/bin/env bash
#
# Entity system test (Phase 4, issue #6). No golden reaches a screen with a
# data kind on it or flies two helicopters, so this is what proves them:
#
#  1. ./bin/chopper258 --entity-selftest drives the real game code headless
#     (the flak gun on screen 12, three helicopters at once, the pool and its
#     budgets, the sound arbiter). Any failed check exits non-zero. Its output,
#     including a digest of the scenarios' end state, must match
#     tests/entities.expected. Re-baseline only for a deliberate change to how
#     an entity behaves, and say so in the commit:
#         ./bin/chopper258 --entity-selftest > tests/entities.expected
#  2. Bad content is refused at startup with a message: each case below breaks
#     one rule in a copy of data/ and expects the game to exit 2 naming it.
#
set -u
BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

if ! "$BIN" --entity-selftest >"$tmp/out"; then
    grep -E '^FAIL' "$tmp/out"
    echo "FAIL entity selftest: checks failed (above)"
    exit 1
fi
if ! diff -u "$here/entities.expected" "$tmp/out"; then
    echo "FAIL entity selftest: entity behaviour changed (diff above)"
    exit 1
fi
checks=$(grep -c '^ok' "$tmp/out")

# refuse NAME EXPECTED-TEXT PYTHON: break a copy of data/ with PYTHON (which
# gets the copy's path as D), then expect exit 2 and EXPECTED-TEXT on stderr.
refused=0
refuse() {
    rm -rf "$tmp/d"; cp -R "$root/data" "$tmp/d"
    D="$tmp/d" python3 -c "import json, os; D = os.environ['D']; $3"
    "$BIN" --data "$tmp/d" --dump-terrain >/dev/null 2>"$tmp/err"
    rc=$?
    if [ $rc -ne 2 ] || ! grep -q -- "$2" "$tmp/err"; then
        echo "FAIL entity content: $1 was not refused (exit $rc):"
        cat "$tmp/err"
        exit 1
    fi
    refused=$((refused + 1))
}
edit_flak='p = D + "/entities/flak.json"; d = json.load(open(p))'
save_flak='json.dump(d, open(p, "w"))'
refuse "a kind without a sound identity" 'identity "sound" is required' \
    "$edit_flak; del d['identity']['sound']; $save_flak"
refuse "a kind without a sprite" '"sprite" is required' \
    "$edit_flak; del d['sprite']; $save_flak"
refuse "a kind without tones" '"tones" is required' \
    "$edit_flak; del d['tones']; $save_flak"
refuse "a fifth colour" "strict CGA" \
    "$edit_flak; d['sprite'][0] = '4' + d['sprite'][0][1:]; $save_flak"
refuse "an unregistered AI" 'no AI function called "dance"' \
    "$edit_flak; d['ai'] = 'dance'; $save_flak"
refuse "a data kind claiming to be legacy" 'only for the kinds the translated code drives' \
    "$edit_flak; d['ai'] = 'legacy'; $save_flak"
refuse "a missing legacy kind" 'no tank.json' \
    "os.remove(D + '/entities/tank.json')"
refuse "a placement of an unknown kind" 'no kind "zeppelin"' \
    "p = D + '/maps/map1.json'; m = json.load(open(p)); [s.update(entities=[{'kind': 'zeppelin', 'x': 5}]) for s in m['screens'] if s['id'] == 12]; json.dump(m, open(p, 'w'))"
refuse "a placement of a legacy kind" "can't be placed from map data" \
    "p = D + '/maps/map1.json'; m = json.load(open(p)); [s.update(entities=[{'kind': 'tank', 'x': 5}]) for s in m['screens'] if s['id'] == 12]; json.dump(m, open(p, 'w'))"
refuse "a placement off the screen" 'runs off the screen' \
    "p = D + '/maps/map1.json'; m = json.load(open(p)); [s.update(entities=[{'kind': 'flak', 'x': 315}]) for s in m['screens'] if s['id'] == 12]; json.dump(m, open(p, 'w'))"

echo "PASS entities ($checks checks, $refused bad-content cases refused)"
