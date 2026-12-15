# tests/ — the Phase 0 replay suite

This is the regression harness the implementation plan gates every later refactor
on (invariant I-4). It records a mission you play, then proves — headless, in a
fraction of a second — that a later build reproduces it exactly.

## How it works

Each golden is a pair beside each other in `tests/golden/`:

- `<name>.rec`     — the recording: the RNG seeds and every `keypressed()` /
  `readkey()` result, keyed by call ordinal (not by time, so it never drifts).
- `<name>.digest`  — the expected per-tick fingerprints. Two channels per tick:
  - **sim** — a hash of the gameplay state that decides outcomes. This must
    never change during a refactor. If it does, you changed behavior.
  - **frame** — a hash of the framebuffer. This *may* be re-baselined when a
    change is deliberately visual (e.g. the Phase 1 HUD), with a stated reason
    in the commit. Never re-baseline to turn a red build green.

`make test` replays every `.rec` under `--headless --replay` and diffs both
channels. On a mismatch it prints the first divergent tick and exits non-zero.
`make asan` does the same under AddressSanitizer + UBSan (a build without
`-DNDEBUG`, per finding F-7).

## The terrain snapshot

The goldens only fly over screens 3–11. `tests/terrain.sh` (part of `make test`
and `make asan`) covers terrain for every screen: `--dump-terrain` draws each
screen id from −2 to 19 from two fixed graphics start states and prints the
framebuffer hash plus the graphics state the terrain leaves behind. It is
diffed against `tests/terrain.expected`, first generated from the original
hardcoded `DrawGroundN()` functions. Re-baseline it only for a deliberate
terrain change, and say why in the commit.

Recordings also store a hash of `data/maps/map1.json`; replaying one against a
different map file fails at once with a message saying so. (Goldens recorded
before maps were data carry no hash and are not checked.)

## Promoting a session you already played

Normal play records itself. Every launch (without `--record`, `--replay`,
`--debug` or `--no-session`) keeps one `.rec` + `.digest` in
`~/.local/state/chopper258/sessions/` (`$XDG_STATE_HOME` is honoured), newest 50
kept, named after the launch time and each mission flown:

```
20261215-180030_m07-alive-60pts_m12-killed-2pts.rec
```

`alive`/`killed` is the pilot; the points are the mission score. To make one a
golden:

```bash
make promote                        # list the latest sessions
make promote S=last NAME=mission12  # or S=<a listed name>, or a path
```

It is copied into `tests/golden/` only if the current build replays it green.

- The file is saved as each mission ends, so it doesn't matter how you quit, but
  a mission you leave by closing the window isn't in it.
- It holds everything since launch, because later missions inherit state from
  earlier ones. For a short, one-mission golden, fly it first after launching.
- It contains the `pilots.txt` you played with, pilot names included, so it
  replays against any roster. A promoted session puts those names in the repo.
- A session from before a content change (`data/`) is refused, like any golden.

`tests/sessions.sh` (in `make test` and `make asan`) covers all this by feeding
the normal-play path a golden's keys (`--feed FILE.rec`, works headless).

## Recording a golden

Recording is interactive — you play, the harness watches.

```bash
make record REC=tests/golden/mission1.rec
```

Then:

1. Play the mission through to a real ending — fly home and confirm the landing
   prompt, or crash/get shot down. A natural mission end is best; it exercises
   the outcome path.
2. Back at the title screen, **quit with `Q` (or `Esc`)** — quit from inside the
   game, not by closing the window, so the recording flushes cleanly from the
   game thread.

On exit you get `mission1.rec` and `mission1.digest`. That pair is the golden.
Run `make test` and it should immediately replay green — that green is also the
proof that a paced play session reproduces bit-identically under the virtual
clock (the record→replay determinism the plan asks Phase 0 to establish).

### Choosing which mission you get

The game picks a mission by difficulty (you press 1–4) and then *randomly* from
that bucket of five. That random pick is now driven by the seeded `rng_world`
stream, and it is the first draw of the run — so `SEED=n` makes it deterministic.
Pass `SEED=n` to `make record`, press the listed difficulty key, and you get the
mission you want every time (no gambling):

| mission | press | SEED | | mission | press | SEED |
|--------:|:-----:|:----:|-|--------:|:-----:|:----:|
| 1  | 2 | 2  | | 11 | 3 | 1  |
| 2  | 3 | 2  | | 12 | 1 | 18 |
| 3  | 1 | 2  | | 13 | 2 | 1  |
| 4  | 2 | 18 | | 14 | 2 | 0  |
| 5  | 2 | 9  | | 15 | 3 | 0  |
| 6  | 3 | 18 | | 16 | 4 | 2  |
| 7  | 1 | 0  | | 17 | 4 | 18 |
| 8  | 3 | 9  | | 18 | 4 | 9  |
| 9  | 1 | 9  | | 19 | 4 | 1  |
| 10 | 1 | 1  | | 20 | 4 | 0  |

For example, to record mission 7:

```bash
make record REC=tests/golden/mission7.rec SEED=0
# ...pick difficulty 1 at the SELECT MISSION screen, play, quit with Q
```

The seed is stored in the `.rec`, so replay reproduces the same mission. (The
0/16/17 warp screens are reached in-game from within a mission, not selected
here — record those as part of whatever mission leads into them.)

Tips:
- One mission per golden. Keep them short where you can — a golden only needs to
  exercise the code path, not set a high score.
- If a replay ever fails right after you *meant* to change something visual,
  that's the frame channel doing its job: re-record (or re-baseline) with a note.

## The golden set Phase 0 wants (checklist)

One replay per original mission, plus practice, plus the secret/warp screens:

- [ ] practice
- [ ] mission 1   - [ ] mission 2   - [ ] mission 3   - [ ] mission 4
- [ ] mission 5   - [ ] mission 6   - [ ] mission 7   - [ ] mission 8
- [ ] mission 9   - [ ] mission 10  - [ ] mission 11  - [ ] mission 12
- [ ] mission 13  - [ ] mission 14  - [ ] mission 15  - [ ] mission 16
- [ ] mission 17  - [ ] mission 18  - [ ] mission 19  - [ ] mission 20
- [ ] secret/warp screens (0 / 16 / 17)

They don't all have to arrive at once — `make test` verifies whatever goldens
exist and is green (with a note) when there are none yet.
