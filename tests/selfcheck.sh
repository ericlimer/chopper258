#!/usr/bin/env bash
#
# Negative self-check for the replay suite: a replay that bails out early must
# FAIL. Turns mission1's first briefing Space (rk 9 32) into Esc, which leaves
# through halt() before the mission starts (0 of 104 ticks replayed), and
# asserts run.sh reports it as a failure. Guards issue #16 without checking a
# deliberately broken golden into tests/golden/.
#
set -u

BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

src="$here/golden/mission1"
if ! grep -q '^rk 9 32$' "$src.rec"; then
    echo "selfcheck: mission1.rec no longer has 'rk 9 32'; update tests/selfcheck.sh" >&2
    exit 2
fi
sed 's/^rk 9 32$/rk 9 27/' "$src.rec" > "$tmp/esc_at_briefing.rec"
cp "$src.digest" "$tmp/esc_at_briefing.digest"

if BIN="$BIN" GOLDEN_DIR="$tmp" bash "$here/run.sh" >"$tmp/out" 2>&1; then
    echo "SELFCHECK FAIL: a replay that quit at the briefing was reported as PASS"
    sed 's/^/    /' "$tmp/out"
    exit 1
fi
echo "Selfcheck OK: an early-exit replay is reported as FAIL."
