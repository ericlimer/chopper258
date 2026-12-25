#!/usr/bin/env bash
#
# Procedural theatres and the endless war (Phase 10, issue #12).
#
#  1. --procgen-selftest: 1000 seeds through the real loaders, each theatre
#     reachable, landable and buildable, its content sound; then a war-won
#     campaign goes four theatres deep through COMMAND's own code. Its output,
#     including the digest of all 1000 theatres (same seed, same bytes, on any
#     machine), must match tests/procgen.expected. Re-baseline only for a
#     deliberate change to the generator or data/endless.json, and say so in
#     the commit (a different digest means every seed makes a different map):
#         ./bin/chopper258 --no-session --procgen-selftest > tests/procgen.expected
#  2. The same seed prints the same theatre twice; another seed doesn't.
#  3. A generated map is just a map: written into data/maps/ as a file, the
#     game loads it at startup like a hand-authored one, draws it, derives its
#     terrain model and passes the model's own checks (take-offs on their pads).
#  4. Bad data/endless.json, or a mission taking a theatre id, is refused at startup.
#  5. The endless war, played: a war-won campaign, X at COMMAND opens theatre 1
#     for its price, a sortie flies from its base and replays green, the save
#     holds the theatre, and a second launch loads it back unchanged.
#
set -u
BIN="$(realpath "${BIN:-./bin/chopper258}")"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
export XDG_STATE_HOME="$tmp/state" XDG_DATA_HOME="$tmp/data"
saves="$tmp/data/chopper258/campaigns"
sessions="$tmp/state/chopper258/sessions"
checks=0
fail() { echo "FAIL procgen: $*"; [ -f "$tmp/log" ] && sed 's/^/    /' "$tmp/log" | head -40; exit 1; }
ok()   { checks=$((checks + 1)); }

# 1. The selftest.
if ! "$BIN" --no-session --procgen-selftest >"$tmp/out" 2>"$tmp/log"; then
    grep -E '^FAIL' "$tmp/out" >"$tmp/log"
    fail "selftest checks failed"
fi
diff -u "$here/procgen.expected" "$tmp/out" >"$tmp/log" || fail "the generator changed (diff above)"
ok

# 2. Reproducible.
"$BIN" --no-session --procgen 12345 3 >"$tmp/a.json" || fail "--procgen failed"
"$BIN" --no-session --procgen 12345 3 >"$tmp/b.json" || fail "--procgen failed"
"$BIN" --no-session --procgen 12346 3 >"$tmp/c.json" || fail "--procgen failed"
cmp -s "$tmp/a.json" "$tmp/b.json" || fail "the same seed printed two different theatres"
cmp -s "$tmp/a.json" "$tmp/c.json" && fail "two seeds printed the same theatre"
python3 -c "import json, sys; json.load(open(sys.argv[1]))" "$tmp/a.json" || fail "a theatre isn't JSON"
ok

# 3. Indistinguishable to the loader. (The copy's theatres move out of the
#    way to screens -60 on, so the file's screens 80 on are free.)
cp -R "$root/data" "$tmp/d"
"$BIN" --no-session --procgen-map 12345 3 >"$tmp/d/maps/zz-generated.json" || fail "--procgen-map failed"
python3 -c "
import json, sys; p = sys.argv[1] + '/endless.json'; e = json.load(open(p)); e['first_screen'] = -60
json.dump(e, open(p, 'w'))" "$tmp/d"
"$BIN" --no-session --data "$tmp/d" --dump-terrain-model >"$tmp/model" 2>"$tmp/log" || { cat "$tmp/model" >>"$tmp/log"; fail "a generated map file doesn't pass the terrain model's checks"; }
grep -q '^check takeoff-on-pad screen 80 OK' "$tmp/model" || fail "the generated home base isn't checked"
grep -q "^all checks OK" "$tmp/model" || fail "the terrain model checks failed"
grep -q '^screen  85 ' "$tmp/model" || fail "the generated screens aren't in the model"
"$BIN" --no-session --data "$tmp/d" --dump-terrain >/dev/null 2>"$tmp/log" || fail "a generated map file doesn't draw"
"$BIN" --no-session --data "$tmp/d" --campaign-sim >/dev/null 2>"$tmp/log" || fail "the game won't start with a generated map file"
ok

# 4. Refusals: break a copy of data/endless.json (or take a theatre id), expect exit 2 naming it.
refused=0
refuse() {   # <what it should say> <python on E, the parsed file>
    rm -rf "$tmp/d"; cp -R "$root/data" "$tmp/d"
    D="$tmp/d" python3 -c "
import json, os; p = os.environ['D'] + '/endless.json'; E = json.load(open(p)); $2; json.dump(E, open(p, 'w'))"
    "$BIN" --no-session --data "$tmp/d" --campaign-sim >/dev/null 2>"$tmp/log"
    rc=$?
    [ $rc -eq 2 ] && grep -q -- "$1" "$tmp/log" || fail "endless.json: \"$1\" wasn't refused (exit $rc)"
    refused=$((refused + 1))
}
refuse 'unknown key "gold"'           "E['gold'] = 1"
refuse 'unknown placeholder'          "E['text']['flak']['won'] = 'The {gun} is gone.'"
refuse 'lines with the longest names'                "E['text']['flak']['won'] = 'The flak gun at {place} is gone. ' * 6"
refuse 'screen 40 is on map2'         "E['first_screen'] = 40"
refuse 'names.bases: expected a list of 2'  "E['names']['bases'] = ['Brick']"
refuse 'missing "hq"'                 "del E['text']['hq']"
refuse 'screens.first: at least 7'    "E['screens']['first'] = 5"
refuse 'no digits'                    "E['names']['hills'][0] = 'Hill 12'"
refuse 'are the theatres. operations'  "import glob, re; f = sorted(glob.glob(os.environ['D'] + '/operations/*.json'))[0]; t = open(f).read(); open(os.environ['D'] + '/operations/900-clash.json', 'w').write(re.sub(r'\"offer_slot\": *[0-9]+', '\"offer_slot\": 49', re.sub(r'\"id\": *[0-9]+', '\"id\": 900', t, count=1), count=1))"
ok

# 5. The endless war, played. mkfeed as tests/campaign.sh: every keypressed()
#    is true, so keys are taken strictly in order. "s" at the title, ENTER at
#    CAMPAIGNS, X at COMMAND (theatre 1), offer 1, launch, then Esc, down,
#    ENTER to abort, and spaces through the results.
mkfeed() {
    local out="$1"; shift
    { echo "world 5"; echo "play 6"; echo "kp_calls 100000"
      echo "kp_true $(seq -s ' ' 0 5000)"
      local i=0; for k in "$@"; do echo "rk $i $k"; i=$((i + 1)); done; } >"$out"
}
# shellcheck disable=SC2046
mkfeed "$tmp/deeper.feed" 115 13 120 49 108 27 80 13 $(for i in $(seq 20); do printf '32 '; done)
mkfeed "$tmp/quit.feed" 115 13 27 27
rm -rf "$tmp/data" "$tmp/state"; mkdir -p "$saves"
cp "$here/campaign/war-won.json" "$saves/campaign1.json"
(cd "$tmp" && "$BIN" --headless --feed "$tmp/deeper.feed") >"$tmp/log" 2>&1 || fail "going deeper exited non-zero"
s="$saves/campaign1.json"
grep -q '"endless": { "depth": 1, "theatre": {"generator": 1, "depth": 1,' "$s" || fail "the save holds no theatre"
grep -q '"id": "endless1"' "$s" || fail "the campaign has no map for the theatre"
grep -q '"current_map": 2,' "$s" || fail "COMMAND didn't move to the theatre"
# $1000 - $400 to open, no pay, a 0-2 point score, -$100 for the chopper, a $10
# stipend for the theatre's one screen held
grep -q '"economy": { "funds": 51[0-2], "won": 20, "state": "won" }' "$s" || { grep economy "$s" >"$tmp/log"; fail "theatre 1 wasn't paid for, or the sortie didn't settle"; }
grep -q '"sorties": 1, "survived": 0' "$s" || fail "the theatre sortie wasn't counted"
rec="$(ls "$sessions"/*_m9[0-9][0-9]-killed-*.rec 2>/dev/null)"
[ -n "$rec" ] || fail "no m9NN-killed session: the sortie didn't fly a theatre operation"
(cd "$tmp" && "$BIN" --headless --replay "$rec") >"$tmp/log" 2>&1 || fail "the theatre sortie doesn't replay to its own digest"
ok
sed -n '/"endless"/p' "$s" >"$tmp/theatre.before"
(cd "$tmp" && "$BIN" --headless --no-session --feed "$tmp/quit.feed") >"$tmp/log" 2>&1 || fail "a campaign with a theatre doesn't load"
sed -n '/"endless"/p' "$s" >"$tmp/theatre.after"
cmp -s "$tmp/theatre.before" "$tmp/theatre.after" || fail "loading the campaign changed its frozen theatre"
ok

echo "PASS procgen ($checks checks: 1000 seeds, $refused bad endless.json or clashing ids refused, a theatre opened, flown and reloaded)"
