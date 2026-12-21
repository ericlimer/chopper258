#!/usr/bin/env bash
#
# A world of several maps (Phase 9, issue #11). No golden flies anywhere but
# map 1, so this is what proves the later maps:
#
#  1. ./bin/chopper258 --world-selftest drives the real game code headless on
#     map 2 (the branch at the Fork, the cave warp, wind and fog, tagged
#     placements, the halftrack's patrol, the hangar). Any failed check exits
#     non-zero. Its output must match tests/world.expected. Re-baseline only for
#     a deliberate change, and say so in the commit:
#         ./bin/chopper258 --world-selftest > tests/world.expected
#  2. Bad content is refused at startup with a message: each case below breaks
#     one rule in a copy of data/ (a map, an operation, or the campaign's
#     expansions) and expects the game to exit 2 naming it.
#
set -u
BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

if ! "$BIN" --world-selftest >"$tmp/out" 2>/dev/null; then
    grep -E '^FAIL' "$tmp/out"
    echo "FAIL world selftest: checks failed (above)"
    exit 1
fi
if ! diff -u "$here/world.expected" "$tmp/out"; then
    echo "FAIL world selftest: the later maps behave differently (diff above)"
    exit 1
fi
checks=$(grep -c '^ok' "$tmp/out")

# refuse NAME EXPECTED-TEXT PYTHON: break a copy of data/ with PYTHON (which
# gets the copy's path as D), then expect exit 2 and EXPECTED-TEXT on stderr.
# --campaign-sim loads everything (maps, entities, missions, operations,
# campaign rules) before it does anything.
refused=0
refuse() {
    rm -rf "$tmp/d"; cp -R "$root/data" "$tmp/d"
    D="$tmp/d" python3 -c "import json, os; D = os.environ['D']; $3"
    "$BIN" --no-session --data "$tmp/d" --campaign-sim >/dev/null 2>"$tmp/err"
    rc=$?
    if [ $rc -ne 2 ] || ! grep -q -- "$2" "$tmp/err"; then
        echo "FAIL world content: $1 was not refused (exit $rc):"
        cat "$tmp/err"
        exit 1
    fi
    refused=$((refused + 1))
}
m2='p = D + "/maps/map2.json"; m = json.load(open(p)); S = {s["id"]: s for s in m["screens"]}'
save='json.dump(m, open(p, "w"))'
cj='p = D + "/campaign.json"; m = json.load(open(p)); X = m["expansions"][0]'

refuse "a map without a name" 'expected a "name"' \
    "$m2; del m['name']; $save"
refuse "two maps with one name" 'a map called "map1" is already loaded' \
    "$m2; m['name'] = 'map1'; $save"
refuse "a screen id another map has" 'already a screen of another map' \
    "$m2; S[49]['id'] = 5; S[48]['east'] = 5; $save"
refuse "a link into another map" 'east 3 is a screen of another map' \
    "$m2; S[45]['east'] = 3; $save"
refuse "a branch into another map" 'east_below.to 12 is a screen of another map' \
    "$m2; S[42]['east_below']['to'] = 12; $save"
refuse "a warp into another map" "isn't a screen of this map" \
    "$m2; S[48]['warps'][0]['to'] = 11; $save"
refuse "a gale" 'weather.wind must be -100 to 100' \
    "$m2; S[41]['weather']['wind'] = -250; $save"
refuse "a take-off spot off the screen" '"takeoff" must be' \
    "$m2; S[40]['pads'][0]['takeoff'] = [400, 163]; $save"
refuse "one tag on two placements" 'entity tag "fork-flak" is used twice' \
    "$m2; S[44]['entities'][1]['tag'] = 'fork-flak'; $save"
refuse "a tag two maps use" 'entity tag "pass-sam" is already used by another map' \
    "p = D + '/maps/map1.json'; m = json.load(open(p)); [s.update(entities=[{'kind': 'flak', 'x': 5, 'tag': 'pass-sam'}]) for s in m['screens'] if s['id'] == 12]; $save"
refuse "an operation naming no placement" 'no map placement is tagged "pass-spam"' \
    "p = D + '/operations/203-high-pass.json'; m = json.load(open(p)); m['outcomes'][0]['when']['placed_dead'] = 'pass-spam'; $save"
refuse "a later map's building without a tag" "give its \"tag\"" \
    "$cj; X['buildings'][2] = {'slot': 3, 'screen': 44, 'function': 'radar'}; $save"
refuse "a building tag nothing has" 'no placement on map2 is tagged "hill-masts"' \
    "$cj; X['buildings'][2]['tag'] = 'hill-masts'; $save"
refuse "a building that isn't a data kind" 'a building must be a data kind' \
    "$m2; S[44]['entities'][0]['kind'] = 'heli'; $save"
refuse "an expansion with no map file" 'no map called "map9"' \
    "$cj; X['map'] = 'map9'; $save"
refuse "the same map in the arc twice" 'is in the arc twice' \
    "$cj; m['expansions'].append(dict(X)); $save"
refuse "maps that open out of order" 'the maps open in order' \
    "$cj; Y = dict(X); Y['map'] = 'map3'; Y['after_wins'] = 2; Y['pool'] = []; m['expansions'].append(Y); $save"
refuse "a mission in two maps' pools" "mission 4 is already in map1's pool" \
    "$cj; X['pool'].append({'mission': 4, 'theatre': 44, 'push': False, 'reward': 10}); $save"
refuse "a theatre off the map" "theatre 5 isn't a screen of the map" \
    "$cj; X['pool'][0]['theatre'] = 5; $save"
refuse "a later map with no base" 'a map needs a base to take off from' \
    "$cj; [b.update(function='target') for b in X['buildings'] if b['function'] == 'base']; X['pool'] = [e for e in X['pool'] if 'defends' not in e and 'recaptures' not in e]; $save"

echo "PASS world ($checks checks, $refused bad-content cases refused)"
