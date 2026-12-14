#!/usr/bin/env bash
#
# Missions as data (Phase 5 part A, issue #7). The goldens fly three of the
# twenty missions; this is what proves the rest:
#
#  1. ./bin/chopper258 --mission-selftest runs every mission's data against a
#     verbatim copy of the C it replaced (tests/legacy/missions_legacy.h): the
#     setup for every d10 roll, which mission each SELECT MISSION choice gives,
#     a seeded sweep of end-of-mission states through the outcome rules (score,
#     hate, roster status, every line of text), the General's office, and the
#     triggers (mission 8's capsule, mission 6's device, mission 18's fallout).
#     Any mismatch exits non-zero. Its output, including the catalogue of
#     missions and how full each briefing box is, must match
#     tests/missions.expected. Re-baseline only for a deliberate content change,
#     and say so in the commit:
#         ./bin/chopper258 --mission-selftest > tests/missions.expected
#  2. Adding a mission is one JSON file: a copy of data/ with one more file
#     loads, and SELECT MISSION offers it.
#  3. Bad content is refused at startup with a message: each case below breaks
#     one rule in a copy of data/ and expects the game to exit 2 naming it.
#
set -u
BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

if ! "$BIN" --mission-selftest >"$tmp/out"; then
    grep -E '^FAIL' "$tmp/out" | head -20
    echo "FAIL mission selftest: missions differ from the code they replaced (above)"
    exit 1
fi
if ! diff -u "$here/missions.expected" "$tmp/out"; then
    echo "FAIL mission selftest: mission content changed (diff above)"
    exit 1
fi
checks=$(tail -1 "$tmp/out" | awk '{print $2}')

# One more mission, one more file.
rm -rf "$tmp/d"; cp -R "$root/data" "$tmp/d"
cat >"$tmp/d/missions/21-test.json" <<'JSON'
{ "id": 21, "name": "MISSION  21A", "verb": "recon",
  "advisory_difficulty": 2, "offer_slot": 5,
  "briefing": { "text": "Fly to screen 9 and look at it. Then come home and tell us what you saw." },
  "outcomes": [ { "when": {"pilot_alive": true}, "text": ["You saw it."], "score": 10, "hate": 0 } ] }
JSON
"$BIN" --data "$tmp/d" --mission-selftest >"$tmp/out2" 2>"$tmp/err"
if ! grep -q '^mission 21  choice 2 slot 5' "$tmp/out2" || ! grep -q '^choice 2 offers 6 missions' "$tmp/out2"; then
    echo "FAIL mission content: a new mission file was not picked up:"
    cat "$tmp/err"; grep -E '^(mission 21|choice 2|FAIL)' "$tmp/out2"
    exit 1
fi

# refuse NAME EXPECTED-TEXT PYTHON: break a copy of data/ with PYTHON (which
# gets the copy's path as D), then expect exit 2 and EXPECTED-TEXT on stderr.
refused=0
refuse() {
    rm -rf "$tmp/d"; cp -R "$root/data" "$tmp/d"
    D="$tmp/d" python3 -c "import json, os; D = os.environ['D']; $3"
    "$BIN" --data "$tmp/d" --dump-terrain >/dev/null 2>"$tmp/err"
    rc=$?
    if [ $rc -ne 2 ] || ! grep -q -- "$2" "$tmp/err"; then
        echo "FAIL mission content: $1 was not refused (exit $rc):"
        cat "$tmp/err"
        exit 1
    fi
    refused=$((refused + 1))
}
edit() { echo "p = D + '/missions/$1'; d = json.load(open(p))"; }
save='json.dump(d, open(p, "w"))'
refuse "an unknown key" 'unknown key "reward"' \
    "$(edit 07-papers.json); d['reward'] = 5; $save"
refuse "an unknown verb" '"verb" "deliver" isn'"'"'t one of the verbs' \
    "$(edit 07-papers.json); d['verb'] = 'deliver'; $save"
refuse "an unknown condition" 'unknown condition' \
    "$(edit 07-papers.json); d['outcomes'][0]['when']['moon_phase'] = 3; $save"
refuse "a rearm trigger without a screen" 'a rearm trigger must name its' \
    "$(edit 06-device.json); del d['triggers'][0]['when']['screen']; $save"
refuse "a spawn outside setup" 'spawns happen in' \
    "$(edit 08-capsule.json); d['triggers'][0]['then'].append({'spawn': 'plane'}); $save"
refuse "a fifth colour" 'strict CGA' \
    "$(edit 08-capsule.json); d['triggers'][0]['then'][0]['draw'][4] = 4; $save"
refuse "two missions with one id" 'two missions have "id" 7' \
    "$(edit 09-tower.json); d['id'] = 7; d['offer_slot'] = 9; $save"
refuse "two missions in one offer slot" 'share difficulty 1, offer slot 4' \
    "$(edit 09-tower.json); d['offer_slot'] = 4; $save"
refuse "an empty SELECT MISSION choice" 'no mission has "advisory_difficulty" 4' \
    "[os.remove(D + '/missions/' + f) for f in os.listdir(D + '/missions') if json.load(open(D + '/missions/' + f))['advisory_difficulty'] == 4]"
refuse "a building that doesn't exist" "building slot 13 doesn't exist" \
    "$(edit 09-tower.json); d['outcomes'][0]['when']['building_dead'] = 13; $save"

echo "PASS missions ($checks checks against the original code, 1 added mission, $refused bad-content cases refused)"
