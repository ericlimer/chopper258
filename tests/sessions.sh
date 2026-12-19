#!/usr/bin/env bash
#
# Session recordings (#19): normal play keeps a recording that `make promote`
# can turn into a golden. Drives the real normal-play path headless by feeding
# it keys (--feed), with a throwaway roster and sessions folder.
# Since Phase 6 the roster lives in a campaign save: the first run imports the
# test's pilots.txt as campaign 1, and the feed picks it at the CAMPAIGNS screen.
# Since Phase 7 normal play goes through COMMAND (game/campaign_hub.h), so the
# feeds pick an offered mission there, launch it and abort it from the pause
# menu (a full loss), rather than replaying a golden's roster keys.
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
# replay that ignored the recorded roster would never get a pilot to fly.
# No campaigns yet, so the next run imports it. Slot 1 has flown nothing, so
# when he goes down he has no chance of walking away (game/campaign_rules.h).
roster() {
    rm -rf "$tmp/data"
    printf '%s\n' 'Session+Test 0 100 0.00 alive Private' 'Two 1 1 0.00 dead Private' \
        'Three 2 50 0.00 alive Private' 'Four 1 1 0.00 dead Private' \
        'Five 1 1 0.00 dead Private' 'Six 1 1 0.00 dead Private' >"$tmp/pilots.txt"
    cp "$tmp/pilots.txt" "$tmp/pilots.orig"
}
mkdir "$tmp/golden"

# mkfeed OUT WORLD key...: every keypressed() call is true, so each takes the
# next key, and readkey() takes them in the same order. The run ends (exit 0)
# when the keys do. 115 13: "s" at the title, ENTER at CAMPAIGNS. Then a
# sortie: 49 108 (offer 1, launch), 27 80 13 (Esc, down, ENTER: abort), and
# spaces through the results, the General, the stats and the ledger (COMMAND
# ignores any left over).
mkfeed() {
    local out="$1" w="$2"; shift 2
    { echo "world $w"; echo "play $((w + 1))"; echo "kp_calls 100000"
      echo "kp_true $(seq -s ' ' 0 5000)"
      local i=0; for k in "$@"; do echo "rk $i $k"; i=$((i + 1)); done; } >"$out"
}
spaces="$(for i in $(seq 20); do printf '32 '; done)"
# shellcheck disable=SC2086
mkfeed "$tmp/one.rec" 5 115 13 49 108 27 80 13 $spaces
# shellcheck disable=SC2086
mkfeed "$tmp/two.rec" 18 115 13 49 108 27 80 13 $spaces 49 108 27 80 13 $spaces

# 1. One mission: kept, named after it, and recording it changed nothing.
roster
play --feed "$tmp/one.rec" || fail "normal play exited non-zero"
one="$(cd "$sessions" 2>/dev/null && ls ./*_m[0-9][0-9]-killed-*pts.rec 2>/dev/null)"
[ "$(count '*.rec')" = 1 ] && [ -n "$one" ] || fail "expected one mNN-killed session, got: $(ls -A "$sessions" 2>&1)"
[ "$(count '*')" = 3 ] || fail "stray files: $(ls -A "$sessions")"   # folder, .rec, .digest
play --replay "$sessions/$one" || fail "the session doesn't replay to its own digest"
grep -q '"name": "Session Test", "rank": "Private", "status": "dead", "missions": 1,' "$save" \
    || fail "normal play didn't save the campaign's roster"
grep -q '"sorties": 1, "survived": 0' "$save" || fail "the sortie wasn't counted"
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
# The sim doesn't care who flies (I-1), but it does care what the stockpile
# holds: a sortie from a save that's down to 40 bombs carries 40, a fresh
# campaign 150. Replayed without the save it read, it must diverge.
sed 's/"bombs": [0-9]*, "missiles"/"bombs": 40, "missiles"/' "$save" >"$tmp/low.json" && cp "$tmp/low.json" "$save"
mv "$sessions" "$tmp/kept-sessions"
play --feed "$tmp/one.rec" || fail "play from a low stockpile exited non-zero"
low="$(ls "$sessions"/*.rec 2>/dev/null)"
[ -n "$low" ] || fail "no session from the low-stockpile sortie"
grep -v '^roster' "$low" >"$tmp/bad.rec"
cp "${low%.rec}.digest" "$tmp/bad.digest"
rm -rf "$sessions"; mv "$tmp/kept-sessions" "$sessions"
promote "$tmp/bad.rec" bad && fail "a session without its roster replayed green"
[ ! -e "$tmp/golden/bad.rec" ] || fail "a refused session was copied anyway"
ok

# 4. Two missions in one launch (each turn's offer 1 differs): one file, both
# named, and it replays, though the roster and the stockpile changed between.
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
[ "$(count "20[2-9]*_m[0-9][0-9]-killed-*.rec")" -ge 1 ] || fail "pruned the newest"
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
grep -q '"name": "Session Test", "rank": "Private", "status": "dead", "missions": 1,' "$save" \
    || fail "the game didn't carry on"
ok

echo "PASS sessions ($checks checks)"
