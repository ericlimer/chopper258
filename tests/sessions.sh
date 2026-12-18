#!/usr/bin/env bash
#
# Session recordings (#19): normal play keeps a recording that `make promote`
# can turn into a golden. Drives the real normal-play path headless by feeding
# it a golden's keys (--feed), with a throwaway roster and sessions folder.
# Since Phase 6 the roster lives in a campaign save: the first run imports the
# test's pilots.txt as campaign 1, and the feed picks it at the CAMPAIGNS screen.
#
set -u

BIN="$(realpath "${BIN:-./bin/chopper258}")"
here="$(cd "$(dirname "$0")" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
export XDG_STATE_HOME="$tmp/state" XDG_DATA_HOME="$tmp/data"
sessions="$tmp/state/chopper258/sessions"
save="$tmp/data/chopper258/campaigns/campaign1.json"
checks=0

fail() { echo "FAIL sessions: $*"; [ -f "$tmp/log" ] && sed 's/^/    /' "$tmp/log"; exit 1; }
ok()   { checks=$((checks + 1)); }
play() { (cd "$tmp" && "$BIN" --headless "$@") >"$tmp/log" 2>&1; }   # cwd holds pilots.txt
promote() { BIN="$BIN" GOLDEN_DIR="$tmp/golden" bash "$here/promote.sh" "$@" >"$tmp/log" 2>&1; }
count() { find "$sessions" -name "$1" 2>/dev/null | wc -l | tr -d ' '; }

# A roster whose slot 1 can fly. In the built-in one slot 1 is retired, so a
# replay that ignored the recorded roster would never leave the roster screen.
# No campaigns yet, so the next run imports it.
roster() {
    rm -rf "$tmp/data"
    printf '%s\n' 'Session+Test 4 100 0.00 alive Private' 'Two 1 1 0.00 dead Private' \
        'Three 2 50 0.00 alive Private' 'Four 1 1 0.00 dead Private' \
        'Five 1 1 0.00 dead Private' 'Six 1 1 0.00 dead Private' >"$tmp/pilots.txt"
    cp "$tmp/pilots.txt" "$tmp/pilots.orig"
}
mkdir "$tmp/golden"

# mission1's keys N times over, each starting where the last one's final Esc was
# (from the second time on there is no title screen, so no "s" to press; the
# first time, ENTER at the CAMPAIGNS screen follows it). They
# pick roster slot 1, then slot 3 ("1", "1" or "3", "3" for the golden's down,
# down): slot 1 is dead by then. Long gaps between keys are idling at the roster,
# which changes nothing but the test's running time, so they are cut short.
keys() {
    awk -v times="$1" '
        $1 == "world" || $1 == "play" { print }
        $1 == "kp_true" { for (i = 2; i <= NF; i++) {
                              gap = $i - last; last = $i
                              at += gap > 50000 ? 100 : gap
                              kp[++nk] = at } }
        $1 == "rk" { rk[++nr] = $3 }
        END {
            for (t = 0; t < times; t++) {
                end = (t == times - 1)
                for (i = 1; i <= nk - !end; i++) printf "kp_true %d\n", t * at + kp[i]
                for (i = 1 + (t > 0); i <= nr - !end; i++) {
                    printf "rk %d %d\n", n++, (i == 3 || i == 5) ? (t ? 51 : 49) : rk[i]
                    if (t == 0 && i == 1) printf "rk %d 13\n", n++
                }
            }
            printf "kp_calls %d\n", times * at + 1
        }' "$here/golden/mission1.rec"
}
keys 1 >"$tmp/one.rec"
keys 2 >"$tmp/two.rec"

# 1. One mission: kept, named after it, and recording it changed nothing.
roster
play --feed "$tmp/one.rec" || fail "normal play exited non-zero"
one="$(cd "$sessions" 2>/dev/null && ls ./*_m01-killed-*pts.rec 2>/dev/null)"
[ "$(count '*.rec')" = 1 ] && [ -n "$one" ] || fail "expected one m01-killed session, got: $(ls -A "$sessions" 2>&1)"
[ "$(count '*')" = 3 ] || fail "stray files: $(ls -A "$sessions")"   # folder, .rec, .digest
cmp -s "$sessions/${one%.rec}.digest" "$here/golden/mission1.digest" \
    || fail "the session's digest differs from the golden it was fed"
grep -q '"name": "Session Test", "rank": "Private", "status": "dead", "missions": 5,' "$save" \
    || fail "normal play didn't save the campaign's roster"
cmp -s "$tmp/pilots.txt" "$tmp/pilots.orig" || fail "pilots.txt was written: it's imported, then left alone"
ok

# 2. It promotes, whatever the save says by now, and replaying leaves it alone.
cp "$save" "$tmp/before"
promote last kept || fail "a good session was refused"
[ -f "$tmp/golden/kept.rec" ] && [ -f "$tmp/golden/kept.digest" ] || fail "nothing promoted"
play --replay "$tmp/golden/kept.rec" || fail "the promoted golden doesn't replay"
cmp -s "$tmp/before" "$save" || fail "a replay wrote the campaign save"
ok

# 3. Refused: a taken name, a session that diverges, one without its roster.
promote last kept && fail "overwrote an existing golden"
cp "$sessions/$one" "$tmp/bad.rec"
sed '$s/ [0-9a-f]* / 0000000000000000 /' "$sessions/${one%.rec}.digest" >"$tmp/bad.digest"
promote "$tmp/bad.rec" bad && fail "promoted a diverging session"
grep -v '^roster' "$sessions/$one" >"$tmp/bad.rec"
cp "$sessions/${one%.rec}.digest" "$tmp/bad.digest"
promote "$tmp/bad.rec" bad && fail "a session without its roster replayed green"
[ ! -e "$tmp/golden/bad.rec" ] || fail "a refused session was copied anyway"
ok

# 4. Two missions in one launch (this seed draws two different ones): one file,
# both named, and it replays, though the roster changed in between.
rm -rf "$sessions"
roster
play --seed 18 --feed "$tmp/two.rec" || fail "two-mission play exited non-zero"
[ "$(count '*.rec')" = 1 ] && [ "$(count '*_m[0-9][0-9]-*pts_m[0-9][0-9]-*pts.rec')" = 1 ] \
    || fail "expected one two-mission session, got: $(ls -A "$sessions" 2>&1)"
promote last two || fail "the two-mission session doesn't replay"
ok

# 5. Only the newest 50 are kept, and only our own files are ever deleted.
for i in $(seq 10 69); do
    touch "$sessions/200101${i:0:1}${i:1:1}-000000_m01-alive-1pts.rec" \
          "$sessions/200101${i:0:1}${i:1:1}-000000_m01-alive-1pts.digest"
done
touch "$sessions/notes.rec" "$sessions/20010101.txt"
roster
play --feed "$tmp/one.rec" || fail "play with a full folder exited non-zero"
[ "$(count '*_*.rec')" = 50 ] && [ "$(count '*_*.digest')" = 50 ] \
    || fail "kept $(count '*_*.rec') recordings and $(count '*_*.digest') digests, not 50"
[ -f "$sessions/notes.rec" ] && [ -f "$sessions/20010101.txt" ] || fail "deleted someone else's file"
[ "$(count "20[2-9]*_m01-killed-*.rec")" -ge 1 ] || fail "pruned the newest"
ok

# 6. Off when asked; and nowhere to write is a warning, not a broken game.
rm -rf "$tmp/state"
roster
play --no-session --feed "$tmp/one.rec" || fail "--no-session exited non-zero"
[ ! -e "$tmp/state" ] || fail "--no-session still recorded"
touch "$tmp/state"
roster
play --feed "$tmp/one.rec" || fail "play without a usable folder exited non-zero"
grep -q 'not keeping this one' "$tmp/log" || fail "no warning about the missing folder"
grep -q '"name": "Session Test", "rank": "Private", "status": "dead", "missions": 5,' "$save" \
    || fail "the game didn't carry on"
ok

echo "PASS sessions ($checks checks)"
