#!/usr/bin/env bash
#
# I-1: pilot attributes must never touch the flight model (Phase 7, issue #9).
#
#  1. By inspection: the flight code -- Input(), MoveHeli(), GearDown(),
#     CheckGround() in game/chopper2.c, and the vehicle definition in
#     game/vehicle.{h,c} -- never names a pilot, the roster or the campaign.
#  2. By replay: every golden is replayed twice, once with whoever it picks at
#     the roster flying a rookie's record and once a maxed-out veteran's
#     (--pilot rookie|veteran). Both must reproduce the golden's recorded sim
#     digest (and frame digest) tick for tick.
#
set -u
BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"
root="$here/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

fail() { echo "FAIL pilots: $*"; [ -f "$tmp/log" ] && sed 's/^/    /' "$tmp/log"; exit 1; }

# 1. The flight functions' bodies, from their signature to the closing brace in
#    column 0.
body() { awk -v f="$1" '$0 ~ "^void " f "\\(" { on = 1 } on { print } on && /^}/ { exit }' "$root/game/chopper2.c"; }
for f in Input MoveHeli GearDown CheckGround; do
    body "$f" >"$tmp/$f.c"
    [ -s "$tmp/$f.c" ] || fail "couldn't find $f() in game/chopper2.c"
    cat "$tmp/$f.c" >>"$tmp/flight.c"
done
cat "$root/game/vehicle.h" "$root/game/vehicle.c" >>"$tmp/flight.c"
if grep -n -i -E 'pilot|pilnum|roster|campaign|rank' "$tmp/flight.c" | grep -v '^[0-9]*: *//' >"$tmp/log"; then
    fail "the flight code names a pilot (I-1)"
fi
grep -q 'chopper_def\.thrust' "$tmp/Input.c" || fail "Input() doesn't read its thrust from the vehicle definition"

# 2. Rookie and veteran, every golden.
n=0
for rec in "$root"/tests/golden/*.rec; do
    for who in rookie veteran; do
        "$BIN" --headless --replay "$rec" --pilot "$who" >"$tmp/log" 2>&1 \
            || fail "$(basename "$rec") with a $who flew differently (I-1)"
        # practice flies without a pilot: nobody to swap
        case "$(basename "$rec")" in practice*) continue ;; esac
        grep -q "flies with a $who's record" "$tmp/log" \
            || fail "$(basename "$rec"): the $who override never took (no roster pick?)"
    done
    n=$((n + 1))
done
[ "$n" -gt 0 ] || fail "no goldens"
echo "PASS pilots (flight code names no pilot; $n goldens identical with a rookie and a veteran)"
