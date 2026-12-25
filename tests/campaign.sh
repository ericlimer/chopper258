#!/usr/bin/env bash
#
# Campaign state and its save format (Phase 6, issue #8).
#
#  1. --campaign-selftest: 1000 randomised campaigns, each written, read back
#     and written again; the two texts must be byte-identical and the campaign
#     read back equal to the one written. A third of their maps have no
#     craters and a third have the cap (I-7).
#  2. The fixtures in tests/campaign/ are canonical (they read back as written),
#     and older saves migrate to the current version exactly as their .expected
#     files say: version 0 (the old pilots.txt roster, as JSON), version 1
#     (Phase 6's save, before the economy), version 2 (Phase 7's, before the
#     living world: its rectangle craters read as bomb craters) and version 3
#     (Phase 8's, before the endless war).
#  3. Bad saves are refused with a message, not guessed at.
#  4. A save with no craters and one with the crater cap both play: picked at
#     the CAMPAIGNS screen, each flies a sortie from COMMAND (Phase 7) that
#     replays green and settles (counted, paid, rounds drawn, roster saved),
#     and both come back with their craters intact.
#  5. Quit mid-campaign, relaunch, resume: the save reads back as written, a
#     second launch picks it up where it was (RNG included), and quitting in the
#     middle of a sortie leaves the pilot missing (ironman).
#  6. Playing an older save keeps a copy of it, once, beside the updated one.
#  7. The campaign layer's rules (data/campaign.json, Phase 7) on paper
#     (--campaign-sim): a commander who wins every push wins the map, one who
#     loses everyone loses the campaign, a thousand coin-flippers never break a
#     rule. Bad rules are refused at startup, naming the problem.
#  8. A sortie that comes home: take off, set down on the pad again, answer Y
#     to "Are you returning?". The pilot lives, the chopper isn't charged for,
#     and every round it carried goes back on the pile.
#  9. Upgrades reach the chopper: with the engine at level 3 the same keys fly
#     a different trail from the first tick; with capacity 1 the sortie loads
#     (and draws) 200 bombs and 7 of each of the others.
# 13. The arc (Phase 9): X at COMMAND opens the Hollows only after six wins
#     and for its price; then the home flight takes off from Kettle Base on
#     map 2, comes home, replays, and settles on map 2.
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
for v in v0 v1 v2 v3; do
    check "$fx/$v.json" >"$tmp/out" 2>"$tmp/log" || fail "a $v save doesn't load through the migration"
    diff -u "$fx/$v.expected" "$tmp/out" >"$tmp/log" || fail "the $v migration changed (diff above)"
done
ok

# 3. Refusals. Each edits zero-craters.json one way and expects exit 2 naming it.
refuse() {   # <what it should say> <sed expression>
    sed "$2" "$fx/zero-craters.json" >"$tmp/bad.json"
    if check "$tmp/bad.json" >/dev/null 2>"$tmp/log"; then fail "accepted a save with $1"; fi
    grep -q "$1" "$tmp/log" || fail "refused, but without saying \"$1\""
}
refuse 'newer chopper258'       's/"version": 4/"version": 5/'
refuse 'endless.depth'          's/"depth": 0/"depth": -1/'
refuse 'endless.theatre'        's/"depth": 0 }/"depth": 1, "theatre": [] }/'
refuse 'missing "endless"'      '/"endless"/d'
refuse '"ongoing", "won" or "lost"' 's/"state": "ongoing"/"state": "winning"/'
refuse 'from 0 to 3'            's/"engine": 0/"engine": 4/'
refuse 'missing "economy"'      '/"economy"/d'
refuse 'missing "version"'      '/"version"/d'
refuse 'unknown key "gold"'     's/"offered": \[\]/"gold": 5, "offered": []/'
refuse 'at most 200'            "s/\"craters\": \[\]/\"craters\": [$(printf '[0,0,0,0,0],%.0s' $(seq 200))[0,0,0,0,0]]/"
refuse 'intact'                 's/"state": "intact"/"state": "smouldering"/'
refuse 'kind 1-3'               's/"craters": \[\]/"craters": [[3, 7, 100, 100, 5]]/'
refuse 'destroyed 0\/1'         's/"defenses": \[\]/"defenses": [[3, 125, 2]]/'
refuse 'from 0 to 99'           's/"reinforcements": 0/"reinforcements": 100/'
refuse "can't be zero"          's/"world": "[0-9a-f]*"/"world": "0"/'
refuse 'exactly 6 pilots'       '/"name": "Gef"/d'
refuse 'longer than 20'         's/"The Rookie"/"The Rookie Who Ate Paste"/'
refuse 'malformed'              's/^}$//'
ok

# mkfeed OUT key...: every keypressed() call is true, so each takes the next
# key, and readkey() takes them in the same order; the run ends when they do.
mkfeed() {
    local out="$1"; shift
    { echo "world 5"; echo "play 6"; echo "kp_calls 100000"
      echo "kp_true $(seq -s ' ' 0 5000)"
      local i=0; for k in "$@"; do echo "rk $i $k"; i=$((i + 1)); done; } >"$out"
}
# "s" at the title, ENTER at CAMPAIGNS, offer 1 at COMMAND, launch ("l"), then
# Esc, down, ENTER: abort from the pause menu (a full loss), and spaces through
# the results, the General, the stats and the ledger.
# shellcheck disable=SC2046
mkfeed "$tmp/sortie.feed" 115 13 49 108 27 80 13 $(for i in $(seq 20); do printf '32 '; done)

# 4. Zero craters and the cap both play a sortie, and keep their craters.
for f in zero-craters max-craters; do
    fresh
    cp "$fx/$f.json" "$saves/campaign1.json"
    play --feed "$tmp/sortie.feed" || fail "$f: normal play exited non-zero"
    rec="$(ls "$sessions"/*_m[0-9][0-9]-killed-*.rec 2>/dev/null)"
    [ -n "$rec" ] || fail "$f: no mNN-killed session (it didn't fly a sortie)"
    play --replay "$rec" || fail "$f: the sortie doesn't replay to its own digest"
    grep -q '"sorties": 1, "survived": 0' "$saves/campaign1.json" || fail "$f: the sortie wasn't counted"
    # 150 bombs, 5 and 5 drawn at launch; none came back (the chopper didn't)
    grep -q '"stockpile": { "bombs": 450, "missiles": 15, "megabombs": 15 }' "$saves/campaign1.json" \
        || fail "$f: the sortie didn't draw on the stockpile"
    # $300, no pay, a 0-2 point score, $50 stipend (5 screens), -$100 for the chopper
    grep -q '"economy": { "funds": 25[0-2], "won": 0, "state": "ongoing" }' "$saves/campaign1.json" \
        || fail "$f: the sortie didn't settle"
    pilot "$saves/campaign1.json" "The Rookie" | grep -q '"status": "dead", "missions": 2,' \
        || fail "$f: the roster wasn't saved"
    # Phase 8: craters persist by the policy (data/campaign.json): none stay
    # none; the cap's 200 come back as the newest 120, each a size smaller
    # (the enemy's turn lets the ground settle), none under the threshold.
    want=0; [ "$f" = max-craters ] && want=120
    [ "$(grep -c '^        \[' "$saves/campaign1.json")" = "$want" ] \
        || fail "$f: kept $(grep -c '^        \[' "$saves/campaign1.json") craters, not $want"
    if [ "$f" = max-craters ]; then
        grep '^        \[' "$saves/campaign1.json" | awk -F'[][, ]+' '$6 < 6 { bad = 1 } END { exit bad }' \
            || fail "$f: kept a crater under the policy's threshold"
        last_in="$(grep '^        \[' "$fx/$f.json" | tail -n 1 | awk -F'[][, ]+' '{ print $2, $3, $4, $5, $6 - 1 }')"
        last_out="$(grep '^        \[' "$saves/campaign1.json" | tail -n 1 | awk -F'[][, ]+' '{ print $2, $3, $4, $5, $6 }')"
        [ "$last_in" = "$last_out" ] || fail "$f: the newest crater didn't come back one size smaller ($last_in vs $last_out)"
    fi
done
ok

# 5. Resume. The save just written reads back as itself...
check "$saves/campaign1.json" >"$tmp/out" 2>"$tmp/log" || fail "the game's own save doesn't read"
cmp -s "$tmp/out" "$saves/campaign1.json" || fail "the game's own save isn't what it reads back"
cp "$saves/campaign1.json" "$tmp/after1"
# ...and a second launch, from a different seed, launches offer 1 with the
# first pilot alive (F1 = Make new, the Rookie being dead), then quits before
# the mission's first tick: he is missing, his rounds are gone (ironman), and
# nothing else moved. The RNG is the campaign's, not this launch's seed.
printf '%s\n' 'world 7' 'play 8' 'kp_calls 0' 'rk 0 115' 'rk 1 13' 'rk 2 49' 'rk 3 108' >"$tmp/quit.feed"
play --no-session --feed "$tmp/quit.feed" || fail "the second launch exited non-zero"
pilot "$saves/campaign1.json" "F1 = Make new" | grep -q '"status": "missing", "missions": 2,' \
    || fail "quitting mid-sortie didn't leave the pilot missing"
grep -q '"stockpile": { "bombs": 300, "missiles": 10, "megabombs": 10 }' "$saves/campaign1.json" \
    || fail "the rounds drawn for the quit sortie came back"
diff "$tmp/after1" "$saves/campaign1.json" | grep '^[<>]' | grep -v -e 'F1 = Make new' -e '"stockpile"' >"$tmp/log" \
    && fail "the second launch changed more than its pilot and the stockpile (above)"
ok

# 6. An older save is played, updated, and kept beside the new one, once.
fresh
cp "$fx/v0.json" "$saves/campaign1.json"
play --no-session --feed "$tmp/quit.feed" || fail "playing a version-0 save exited non-zero"
grep -q '"version": 4,' "$saves/campaign1.json" || fail "the version-0 save wasn't updated"
cmp -s "$fx/v0.json" "$saves/campaign1.json.v0" || fail "the version-0 save wasn't kept"
cp "$saves/campaign1.json.v0" "$tmp/kept"
play --no-session --feed "$tmp/quit.feed" || fail "playing it again exited non-zero"
cmp -s "$tmp/kept" "$saves/campaign1.json.v0" || fail "the kept copy was overwritten"
ok

# 6b. An old pilots.txt (no saves yet) becomes campaign 1 as it was written:
#     the loader used to atoi() "24.30" down to 24, and to drop the character
#     after every %XX escape ("F1+%3D+Make" came back "F1 =Make") (issue #24).
fresh
printf '%s\n' 'Old+Hand 12 900 51.75 alive Captain' 'Gef 3 312 24.30 dead 2nd+Liut.' \
    'Mr+%3D+Pilot 2 40 0.50 dead Private' >"$tmp/pilots.txt"
play --no-session --feed "$tmp/quit.feed" || fail "importing pilots.txt exited non-zero"
rm -f "$tmp/pilots.txt"
pilot "$saves/campaign1.json" "Gef" | grep -q '"rank": "2nd Liut.", .*"dmg": 24.3 ' \
    || fail "pilots.txt's 24.30 damage didn't import as 24.3"
pilot "$saves/campaign1.json" "Old Hand" | grep -q '"dmg": 51.75 ' || fail "pilots.txt's 51.75 damage didn't import"
pilot "$saves/campaign1.json" "Mr = Pilot" | grep -q '"dmg": 0.5 ' \
    || fail "pilots.txt's \"Mr+%3D+Pilot\" or its 0.50 damage didn't import"
ok

# 7. The rules, on paper; and bad rules refused.
"$BIN" --no-session --campaign-sim >"$tmp/log" 2>&1 || fail "the campaign sim"
cp "$tmp/log" "$tmp/sim.log"
grep -q '^perfect commander: .*won after' "$tmp/log" || fail "the perfect commander didn't win"
grep -q '^hopeless commander: lost' "$tmp/log" || fail "the hopeless commander didn't lose"
data="$(cd "$here/../data" && pwd)"
badrules() {   # <what it should say> <sed expression>
    rm -rf "$tmp/d"; cp -R "$data" "$tmp/d"
    sed "$2" "$data/campaign.json" >"$tmp/d/campaign.json"
    if "$BIN" --no-session --data "$tmp/d" --campaign-sim >"$tmp/log" 2>&1; then fail "accepted rules with $1"; fi
    grep -q "$1" "$tmp/log" || fail "refused the rules, but without saying \"$1\""
}
badrules 'unknown key "gold"'       's/"offers": 3,/"offers": 3, "gold": 1,/'
badrules "mission 99 doesn't exist" 's/"mission": 20,/"mission": 99,/'
badrules "isn't a screen of the map" 's/"theatre": 14,/"theatre": 40,/'
badrules 'in the pool twice'        's/"mission": 20,/"mission": 19,/'
badrules 'expected 3 prices'        's/"armor":    \[250, 400, 600\]/"armor": [250]/'
ok

# 8. Home again. Up once, down three times: the chopper settles back on
#    Ocale's pad 330 ticks later (keypressed() call 334 is the first after the
#    mission), the rearm asks "Are you returning?", and "y" ends it.
fresh
cp "$fx/zero-craters.json" "$saves/campaign1.json"
{ printf '%s\n' 'world 5' 'play 6' 'kp_calls 3000' "kp_true 0 1 2 3 $(seq -s ' ' 334 400)" \
      'rk 0 115' 'rk 1 13' 'rk 2 49' 'rk 3 108' 'rk 4 72' 'rk 5 80' 'rk 6 80' 'rk 7 80' 'rk 8 121'
  for i in $(seq 9 40); do echo "rk $i 32"; done; } >"$tmp/home.feed"
play --no-session --feed "$tmp/home.feed" || fail "the sortie home exited non-zero"
grep -q '"sorties": 1, "survived": 1' "$saves/campaign1.json" || fail "the sortie home wasn't counted as survived"
grep -q '"stockpile": { "bombs": 600, "missiles": 20, "megabombs": 20 }' "$saves/campaign1.json" \
    || fail "the unspent rounds didn't come back"
grep -q '"economy": { "funds": 350, "won": 0, "state": "ongoing" }' "$saves/campaign1.json" \
    || fail "the sortie home didn't settle to \$300 + \$50 stipend, no chopper to replace"
pilot "$saves/campaign1.json" "The Rookie" | grep -q '"status": "alive", "missions": 2,' \
    || fail "the pilot didn't come home"
ok

# 9. Upgrades. The home feed again, from the stock chopper and from one with
#    the engine at level 3: different trails (more thrust per key press).
fly_home() {   # <sed for the save> -> the session's digest file
    fresh
    sed "$1" "$fx/zero-craters.json" >"$saves/campaign1.json"
    play --feed "$tmp/home.feed" || fail "the sortie home exited non-zero ($1)"
    ls "$sessions"/*.digest
}
stock="$(fly_home 's/"engine": 0/"engine": 0/')"; cp "$stock" "$tmp/stock.digest"
engine="$(fly_home 's/"engine": 0/"engine": 3/')"
[ -n "$engine" ] && ! cmp -s "$tmp/stock.digest" "$engine" || fail "the engine upgrade didn't change how the chopper flies"
fresh
sed 's/"capacity": 0/"capacity": 1/' "$fx/zero-craters.json" >"$saves/campaign1.json"
play --no-session --feed "$tmp/sortie.feed" || fail "the capacity sortie exited non-zero"
grep -q '"stockpile": { "bombs": 400, "missiles": 13, "megabombs": 13 }' "$saves/campaign1.json" \
    || fail "capacity 1 didn't load 200 bombs, 7 missiles and 7 mega bombs"
ok

# 10. I-7: one value switches crater persistence off and nothing else breaks.
#     The same sortie with "persist": false keeps the save's 200 craters
#     exactly as they were (a save written with craters on loads with them
#     off), and a save written with them off plays with them back on.
data="$(cd "$here/../data" && pwd)"
rm -rf "$tmp/nocraters"; cp -R "$data" "$tmp/nocraters"
sed -i.bak 's/"persist": true/"persist": false/' "$tmp/nocraters/campaign.json"
fresh
cp "$fx/max-craters.json" "$saves/campaign1.json"
play --data "$tmp/nocraters" --feed "$tmp/sortie.feed" || fail "craters off: normal play exited non-zero"
rec="$(ls "$sessions"/*_m[0-9][0-9]-killed-*.rec 2>/dev/null)"
[ -n "$rec" ] || fail "craters off: no sortie was flown"
play --data "$tmp/nocraters" --replay "$rec" || fail "craters off: the sortie doesn't replay"
diff <(grep '^        \[' "$fx/max-craters.json") <(grep '^        \[' "$saves/campaign1.json") >"$tmp/log" \
    || fail "craters off: the save's craters changed"
grep -q '"sorties": 1, "survived": 0' "$saves/campaign1.json" || fail "craters off: the sortie wasn't counted"
cp "$saves/campaign1.json" "$tmp/written-off.json"
fresh
cp "$tmp/written-off.json" "$saves/campaign1.json"
play --no-session --feed "$tmp/sortie.feed" || fail "a save written with craters off doesn't play with them on"
grep -q '"sorties": 2, "survived": 0' "$saves/campaign1.json" || fail "craters back on: the sortie wasn't counted"
ok

# 11. The world in flight (Phase 8). The home flight again, from saves that
#     differ in one thing each; every one must fly a different trail from
#     the stock save's (they change what the sim sees), and come back saved.
#     a. Ocale's gun (slot 11) already destroyed: it isn't there, and stays down.
gun="$(fly_home 's/"buildings": \[0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0\]/"buildings": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0]/')"
cmp -s "$tmp/stock.digest" "$gun" && fail "a destroyed building was back in the air"
grep -q '"buildings": \[0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0\]' "$saves/campaign1.json" || fail "the destroyed gun didn't stay destroyed"
#     b. A crater on screen 3, east of the pad: drawn back, and still there
#        after (a size smaller: the enemy's turn settles the ground).
hole="$(fly_home 's/"craters": \[\]/"craters": [[3, 2, 250, 186, 9]]/')"
cmp -s "$tmp/stock.digest" "$hole" && fail "a saved crater wasn't drawn back in the sortie"
grep -q '^        \[3, 2, 250, 186, 8\]$' "$saves/campaign1.json" || fail "the saved crater didn't come back one size smaller"
#     c. An emplacement the player built, in screen 3's slot at x 125: drawn
#        (the frame channel moves), and still standing after.
emp="$(fly_home 's/"defenses": \[\]/"defenses": [[3, 125, 0]]/')"
cmp -s "$tmp/stock.digest" "$emp" && fail "the emplacement wasn't drawn"
grep -q '"defenses": \[\[3, 125, 0\]\]' "$saves/campaign1.json" || fail "the emplacement didn't come home standing"
#     d. Ocale Base has fallen: the sortie takes off from NorthCape (where the
#        same keys set it back down on a pad that still rearms), and the
#        fallen base stays fallen.
nc="$(fly_home 's/{ "screen": 3, "state": "intact" }/{ "screen": 3, "state": "destroyed" }/; s/"buildings": \[0,/"buildings": [1,/')"
cmp -s "$tmp/stock.digest" "$nc" && fail "with Ocale down the sortie still took off from Ocale"
grep -q '"sorties": 1, "survived": 1' "$saves/campaign1.json" || fail "the NorthCape sortie didn't come home"
grep -q '{ "screen": 3, "state": "destroyed" }' "$saves/campaign1.json" || fail "the fallen base came back by itself"
ok

# 12. The rules on paper again, Phase 8's parts: a base threatened, left
#     alone, fallen and retaken; one defended; and the soak, 50 enemy turns
#     with nobody flying, in bounds every turn (the exit criterion).
grep -q '^base taken and retaken: threatened, fell, recaptured' "$tmp/sim.log" || fail "the base wasn't taken and retaken"
grep -q '^base defended: the attack broken' "$tmp/sim.log" || fail "the defence didn't hold"
grep -q '^soak: 100 runs:' "$tmp/sim.log" || fail "the soak didn't run"
grep -q '^steady commanders:' "$tmp/sim.log" || fail "the steady commanders didn't run"
#     Phase 9: every map passes alone, and the whole arc can be won.
[ "$(grep -c '^== ' "$tmp/sim.log")" -ge 3 ] || fail "the sim didn't run each map and the arc"
grep -q '^arc commander: .* won after [0-9]* sorties, \([0-9]*\) maps of \1$' "$tmp/sim.log" \
    || fail "a commander who wins every sortie didn't win the whole arc"
grep -q '^steady arc commanders:' "$tmp/sim.log" || fail "the steady arc commanders didn't run"
ok

# 13. The arc (Phase 9). X at COMMAND with no wins: nothing opens. With six
#     wins and $1000: the Hollows open for $300 and COMMAND looks at them.
fresh
cp "$fx/zero-craters.json" "$saves/campaign1.json"
mkfeed "$tmp/expand.feed" 115 13 120 27 27 27
play --no-session --feed "$tmp/expand.feed" || fail "X at COMMAND exited non-zero"
grep -q '"id": "map2"' "$saves/campaign1.json" && fail "the Hollows opened with no missions won"
grep -q '"economy": { "funds": 300, "won": 0' "$saves/campaign1.json" || fail "a refused expansion still charged"
fresh
sed 's/"funds": 300, "won": 0/"funds": 1000, "won": 6/' "$fx/zero-craters.json" >"$saves/campaign1.json"
play --no-session --feed "$tmp/expand.feed" || fail "opening the Hollows exited non-zero"
grep -q '"economy": { "funds": 700, "won": 6' "$saves/campaign1.json" || fail "opening the Hollows didn't cost \$300"
grep -q '"current_map": 1,' "$saves/campaign1.json" || fail "COMMAND didn't move to the Hollows"
grep -q '"id": "map2"' "$saves/campaign1.json" || fail "the save has no map 2"
grep -q '"offered": \[2[01][0-9], 2[01][0-9], 2[01][0-9]\]' "$saves/campaign1.json" \
    || fail "the offers aren't the Hollows' operations"
cp "$saves/campaign1.json" "$tmp/hollows.json"
#     The home flight from Kettle: up, down, settle, "y". It comes home alive,
#     flies a different trail from Ocale's, replays, and is paid on map 2
#     ($700 + 5 points + $10 stipend for Kettle's one screen).
fresh
cp "$tmp/hollows.json" "$saves/campaign1.json"
play --feed "$tmp/home.feed" || fail "the Kettle sortie exited non-zero"
rec="$(ls "$sessions"/*_m2[01][0-9]-alive-*.rec 2>/dev/null)"
[ -n "$rec" ] || fail "no m2NN-alive session: the Kettle sortie didn't come home"
cmp -s "$tmp/stock.digest" "${rec%.rec}.digest" && fail "the Kettle sortie flew Ocale's trail"
play --replay "$rec" || fail "the Kettle sortie doesn't replay to its own digest"
grep -q '"sorties": 1, "survived": 1' "$saves/campaign1.json" || fail "the Kettle sortie wasn't counted as survived"
grep -q '"economy": { "funds": 715, "won": 6' "$saves/campaign1.json" || fail "the Kettle sortie didn't settle on map 2"
ok

# 14. Esc on the screens after a sortie is Space, not quit (#23). The same
#     aborted sortie as 4, with Esc at the results, the General and the stats:
#     the sortie is still counted and the Rookie still dead. (Esc used to
#     halt() there, before anything was saved, so he came back alive.)
fresh
cp "$fx/zero-craters.json" "$saves/campaign1.json"
# shellcheck disable=SC2046
mkfeed "$tmp/esc.feed" 115 13 49 108 27 80 13 27 27 27 $(for i in $(seq 20); do printf '32 '; done)
play --no-session --feed "$tmp/esc.feed" || fail "Esc after the sortie: normal play exited non-zero"
grep -q '"sorties": 1, "survived": 0' "$saves/campaign1.json" || fail "Esc after the sortie: it wasn't counted"
pilot "$saves/campaign1.json" "The Rookie" | grep -q '"status": "dead", "missions": 2,' \
    || fail "Esc after the sortie: the Rookie came back alive"
ok

echo "PASS campaign ($checks checks: 1000 round trips, 18 bad saves and 5 bad rule sets refused)"
