#!/usr/bin/env bash
#
# Campaign state and its save format (Phase 6, issue #8).
#
#  1. --campaign-selftest: 1000 randomised campaigns, each written, read back
#     and written again; the two texts must be byte-identical and the campaign
#     read back equal to the one written. A third of their maps have no
#     craters and a third have the cap (I-7).
#  2. The fixtures in tests/campaign/ are canonical (they read back as written),
#     and a version-0 save (the old pilots.txt roster, as JSON) migrates to the
#     current version exactly as tests/campaign/v0.expected says.
#  3. Bad saves are refused with a message, not guessed at.
#  4. A save with no craters and one with the crater cap both play: picked at
#     the CAMPAIGNS screen, each flies mission1's keys to mission1's golden
#     digest, and both come back with their craters intact.
#  5. Quit mid-campaign, relaunch, resume: the save reads back as written, a
#     second launch picks it up where it was (RNG included), and quitting in the
#     middle of a sortie leaves the pilot missing (ironman).
#  6. Playing an older save keeps a copy of it, once, beside the updated one.
#
set -u
BIN="$(realpath "${BIN:-./bin/chopper258}")"
here="$(cd "$(dirname "$0")" && pwd)"
fx="$here/campaign"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
export XDG_STATE_HOME="$tmp/state" XDG_DATA_HOME="$tmp/data"
saves="$tmp/data/chopper258/campaigns"
sessions="$tmp/state/chopper258/sessions"
checks=0

fail() { echo "FAIL campaign: $*"; [ -f "$tmp/log" ] && sed 's/^/    /' "$tmp/log"; exit 1; }
ok()   { checks=$((checks + 1)); }
check() { "$BIN" --no-session --seed 1 --campaign-check "$@"; }
play() { (cd "$tmp" && "$BIN" --headless "$@") >"$tmp/log" 2>&1; }
fresh() { rm -rf "$tmp/data" "$tmp/state"; mkdir -p "$saves"; }
# A pilot's line in a save.
pilot() { grep -F "\"name\": \"$2\"" "$1"; }

# 1. Round trips.
if ! "$BIN" --no-session --campaign-selftest >"$tmp/log"; then fail "selftest"; fi
grep -q '^PASS' "$tmp/log" || fail "selftest didn't pass"
ok

# 2. Canonical fixtures; the version-0 migration.
for f in zero-craters max-craters; do
    check "$fx/$f.json" >"$tmp/out" 2>"$tmp/log" || fail "$f.json doesn't read"
    cmp -s "$tmp/out" "$fx/$f.json" || { diff "$fx/$f.json" "$tmp/out" >"$tmp/log"; fail "$f.json isn't canonical"; }
done
[ "$(grep -c '^        \[' "$fx/max-craters.json")" = 200 ] || fail "max-craters.json doesn't have 200 craters"
check "$fx/v0.json" >"$tmp/out" 2>"$tmp/log" || fail "a version-0 save doesn't load through the migration"
diff -u "$fx/v0.expected" "$tmp/out" >"$tmp/log" || fail "the version-0 migration changed (diff above)"
ok

# 3. Refusals. Each edits zero-craters.json one way and expects exit 2 naming it.
refuse() {   # <what it should say> <sed expression>
    sed "$2" "$fx/zero-craters.json" >"$tmp/bad.json"
    if check "$tmp/bad.json" >/dev/null 2>"$tmp/log"; then fail "accepted a save with $1"; fi
    grep -q "$1" "$tmp/log" || fail "refused, but without saying \"$1\""
}
refuse 'newer chopper258'       's/"version": 1/"version": 2/'
refuse 'missing "version"'      '/"version"/d'
refuse 'unknown key "gold"'     's/"offered": \[\]/"gold": 5, "offered": []/'
refuse 'at most 200'            "s/\"craters\": \[\]/\"craters\": [$(printf '[0,0,0,0,0],%.0s' $(seq 200))[0,0,0,0,0]]/"
refuse 'intact'                 's/"state": "intact"/"state": "smouldering"/'
refuse "can't be zero"          's/"world": "[0-9a-f]*"/"world": "0"/'
refuse 'exactly 6 pilots'       '/"name": "Gef"/d'
refuse 'longer than 20'         's/"The Rookie"/"The Rookie Who Ate Paste"/'
refuse 'malformed'              's/^}$//'
ok

# mission1.rec's keys, with ENTER at the CAMPAIGNS screen after the title's "s".
awk '{ print } /^rk 0 / { print "rk 0 13" }' "$here/golden/mission1.rec" >"$tmp/mission1.feed"

# 4. Zero craters and the cap both play. Their RNG is mission1's, so picking
#    slot 1 and flying mission1's keys must give mission1's golden digest.
for f in zero-craters max-craters; do
    fresh
    cp "$fx/$f.json" "$saves/campaign1.json"
    play --feed "$tmp/mission1.feed" || fail "$f: normal play exited non-zero"
    rec="$(ls "$sessions"/*_m01-killed-*.rec 2>/dev/null)"
    [ -n "$rec" ] || fail "$f: no m01-killed session (it didn't fly mission 1)"
    cmp -s "${rec%.rec}.digest" "$here/golden/mission1.digest" || fail "$f: flew differently from the golden"
    grep -q '"sorties": 1, "survived": 0' "$saves/campaign1.json" || fail "$f: the sortie wasn't counted"
    pilot "$saves/campaign1.json" "The Rookie" | grep -q '"status": "dead", "missions": 2,' \
        || fail "$f: the roster wasn't saved"
    [ "$(grep -c '^        \[' "$saves/campaign1.json")" = "$(grep -c '^        \[' "$fx/$f.json")" ] \
        || fail "$f: lost its craters"
done
ok

# 5. Resume. The save just written reads back as itself...
check "$saves/campaign1.json" >"$tmp/out" 2>"$tmp/log" || fail "the game's own save doesn't read"
cmp -s "$tmp/out" "$saves/campaign1.json" || fail "the game's own save isn't what it reads back"
cp "$saves/campaign1.json" "$tmp/after1"
# ...and a second launch, from a different seed, picks pilot 6, then quits
# before the mission is chosen: he is missing, nothing else moved. The RNG is
# the campaign's, not this launch's seed.
printf '%s\n' 'world 5' 'play 6' 'kp_calls 3' 'kp_true 0 1' 'rk 0 115' 'rk 1 13' 'rk 2 54' 'rk 3 13' \
    >"$tmp/quit.feed"
play --no-session --feed "$tmp/quit.feed" || fail "the second launch exited non-zero"
pilot "$saves/campaign1.json" "F1 = Make new" | grep -q '"status": "missing", "missions": 2,' \
    || fail "quitting mid-sortie didn't leave the pilot missing"
diff "$tmp/after1" "$saves/campaign1.json" | grep '^[<>]' | grep -v 'F1 = Make new' >"$tmp/log" \
    && fail "the second launch changed more than its pilot (above)"
ok

# 6. An older save is played, updated, and kept beside the new one, once.
fresh
cp "$fx/v0.json" "$saves/campaign1.json"
play --no-session --feed "$tmp/quit.feed" || fail "playing a version-0 save exited non-zero"
grep -q '"version": 1,' "$saves/campaign1.json" || fail "the version-0 save wasn't updated"
cmp -s "$fx/v0.json" "$saves/campaign1.json.v0" || fail "the version-0 save wasn't kept"
cp "$saves/campaign1.json.v0" "$tmp/kept"
play --no-session --feed "$tmp/quit.feed" || fail "playing it again exited non-zero"
cmp -s "$tmp/kept" "$saves/campaign1.json.v0" || fail "the kept copy was overwritten"
ok

echo "PASS campaign ($checks checks: 1000 round trips, 9 bad saves refused)"
