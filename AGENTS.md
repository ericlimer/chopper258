# AGENTS.md

Instructions for anyone — human or agent — working in this repository.

Read [VISION.md](VISION.md) for *what we're building and why*, and
the [implementation plan (issue #1)](https://github.com/ericlimer/chopper258/issues/1) and its per-phase sub-issues for *what order*. This file is the operating
manual: how to build it, what not to break, and where the mines are buried.

---

## 1. What this is

`chopper258` is loadzero's C/SDL2 port of **Chopper Commando**, Mark Currie's 1990 DOS game,
originally Turbo Pascal 5. This fork expands it into a roguelike campaign game while preserving
the original's feel, visual identity, and flight model.

- `origin` → `ericlimer/chopper258` (this fork)
- `upstream` → `loadzero/chopper258`

Most of `game/` is **translated Pascal**. It is strange on purpose. Treat it as a specimen, not
as code you inherited from a colleague.

---

## 2. Quickstart for agents

Before you touch anything, in order:

1. **Understand engine reality.** Collision is `getpixel(x,y) > 0` against the framebuffer
   (§6, fact 1). The semantic terrain model (Phase 3, `game/terrain_model.h`) answers ground
   height, landability, buildability and water for the terrain *as authored*; it supplements
   that collision, it doesn't replace it. Read §6 in full — every row has bitten someone.
2. **Find out which phase you are in.** Most of "how to add things" (§8) is a *target* that
   becomes true at a specific phase. Before that phase, content still means editing switch
   statements — don't add to the pile if you can wait.
3. **Protect the replay harness.** If you are asked to refactor `game/` or `base/turbo.c` and
   the harness doesn't exist yet, build it *first* (Phase 0, issue #2). Once it
   exists, run it before you start and before review (§4).
4. **Author content as data, in the original's voice.** New maps / missions / entities / text
   are JSON in `data/` (I-6). Narrative text keeps the deadpan register (§7) and fits the
   320×200 layout bounds.
5. **Report honestly.** If you didn't run it, say so. If the suite is red, paste the tick (§10).

---

## 3. Build, run, test

```bash
make
```

Binary lands at `bin/chopper258`. Requires SDL2 (Homebrew on macOS, `libsdl2-dev` on Linux).

```bash
./bin/chopper258
```

Optional first argument is the render scale factor (default 3).

**Platforms are macOS and Linux only.** The emscripten web target is dropped — do not
reintroduce it or add build steps that assume it.

**Do not change the build system.** One `Makefile`, `gcc`, no CMake, no Meson, no package
manager. Third-party code is vendored as single-header libraries, license-checked before it
lands. Note the build sets `-DNDEBUG` and `-flto`: `assert()` is compiled out and `logprintf`
is silent in the default build, so never rely on a bare `assert` to enforce an invariant at
runtime.

### Testing

`make test` replays every golden in `tests/golden/` headless and diffs both digest channels;
`make asan` builds a sanitizer variant *without* `-DNDEBUG` and runs the suite under it;
`make test-text` unit-tests the text engine. They are not optional. See §4. The golden set
is still partial (see issue #13), so for paths no golden covers, also verify by playing — and
say so plainly in your summary rather than implying a change was verified when it was not.

---

## 4. The replay discipline

Once Phase 0 lands, this is the core workflow rule.

The suite compares two independent digests per tick:

- **Sim digest** — gameplay state that decides outcomes. **This must never change during a
  refactor.** If it changes, you changed behavior, whether you meant to or not.
- **Frame digest** — the framebuffer. This *may* be re-baselined when a change is deliberately
  visual (new HUD, new art). Re-baselining requires a stated reason in the commit message.
  Never re-baseline to make a red build green.

The two channels exist for a reason: a framebuffer-only comparison would make the Phase 1 HUD
work impossible to land without discarding the whole suite. The sim channel is the invariant;
the frame channel is the deliberately-movable one.

Rules:

1. Run the suite **before** you start, so you know it was green when you got here.
2. Any change to code under `game/` or `base/turbo.c` runs the suite before review.
3. A sim-digest divergence is a bug report, not an inconvenience. The suite prints the first
   divergent tick — start there.
4. New systems ship with a new golden replay covering them.

---

## 5. Invariants

These override convenience, preference, and cleverness. They come from VISION §4.

**I-1 — Pilot attributes must never touch the flight model.** Anything that changes how the
chopper *feels* belongs to the vehicle. This erodes silently ("veterans get +5% lift") and
breaks muscle memory across the whole campaign. Flight constants live in a vehicle-definition
struct, isolated (`game/vehicle.h`, Phase 7); `tests/pilots.sh` checks the flight code never names
a pilot and replays every golden with a rookie and a veteran.

**I-2 — Strict CGA. 320×200, 4 colors. No exceptions.** Ink convention is roughly `1` =
terrain, `2` = accents/text, `3` = structures. **Color cannot carry identity** — with many
entities on screen, enemies are distinguished by silhouette, movement signature, and sound. Any
new entity kind must specify all three.

**I-3 — The game stays playable.** Every commit compiles and runs. No broken windows, no "I'll
fix it in the next commit."

**I-4 — Refactors of ported code must be proven by replay.** A refactor that changes the **sim
digest** of a recorded mission is a regression until proven otherwise. (The frame digest is the
movable channel — see §4. Do not conflate the two: "framebuffer hashes match" is *not* the
invariant, sim-digest stability is.)

**I-5 — Two RNG streams, always separated.** `rng_world` (campaign/worldgen) is seeded and
reproducible. `rng_play` (gameplay) is not. Never share state between them, never call one from
the other's code path.

**I-6 — Content is data, not code.** Maps, missions, enemies, and text are authored as JSON in
`data/`. **If adding content requires editing a switch statement, the system isn't done.**

**I-7 — Terrain damage persistence is optional by construction.** The crater layer must be
disableable without touching anything else, and the save format must be valid with zero
craters. No system may assume craters exist or survive a mission.

---

## 6. Repository map

```
exe/chopper258.c    entry point, main thread: SDL init, then input()/render() forever
base/               the "Turbo Pascal runtime" — the seam between game and host
  turbo.c/.h        graphics primitives, timing, RNG, string/number helpers (~1000 lines)
  render.c          reads the framebuffer, blits via SDL
  input.c           SDL keyboard → BIOS-style 16-slot circular queue with key repeat
  sound.c           single-channel PC speaker synth
  font.c/fontdata.h CGA font (fontdata.h is 29k lines of generated data — never hand-edit)
  regressor.h       OLS regressor for AUDIO CLOCK SYNC. NOT a test harness — a false friend.
  sound_arbiter.c/.h  one speaker, many sources: per-tick priority pick (Phase 4)
  shared.h          FrameBuffer struct + cross-thread entry points
  jsmn.h            vendored JSON tokenizer (MIT); json.c/.h is the typed accessor layer over it
game/               the translated game (headers are #included into chopper2.c, not linked)
  chopper2.c        ~80 globals, main loop, input, collision, screens  (2306 lines)
  map.c/.h          map loader + terrain op interpreter; merges every data/maps/*.json into one
                    world (links, branches, warps, weather, tags; compiled separately)
  terrain_dump.h    --dump-terrain snapshot of every screen (tests/terrain.sh)
  terrain_model.c/.h  semantic terrain model: ground height, landable, buildable, water, pads
  terrain_model_dump.c  --dump-terrain-model + checks against the legacy splash/pad rules
  entity.c/.h       the 32-slot entity pool (spawn order kept; legacy slots never freed)
  entity_def.c/.h   entity kinds loaded from data/entities/ (identity triple required)
  entity_game.h     AI registry, map placements, generic hooks for data kinds
  entity_selftest.h --entity-selftest: headless checks of the entity paths (tests/entities.sh)
  world_selftest.h  --world-selftest: map 2's branch, warp, weather, tags, patrol/structure AIs (tests/world.sh)
  mission.c/.h      mission loader: data/missions/*.json → Mission (strict; compiled separately)
  mission_game.h    runs missions: conditions, effects, triggers, outcome rules, loadout
  mission_selftest.h --mission-selftest: every mission vs the deleted C (tests/missions.sh)
  missiona.h        MissionBriefing(): draws a mission's briefing (wrapped by the text engine)
  missions.h        MissionResults(), the General, ExtraPoints(), ranks, stats
  vehicles.h        MissionSet() (runs the mission's setup), Pause(), sprite construction
  title.h           title screen, SELECT MISSION, roster (6 pilot slots; pilots.txt only for goldens)
  campaign.c/.h     Campaign struct + versioned JSON save, migrations, --campaign-selftest (Phase 6)
  campaign_game.h   save slots, the CAMPAIGNS screen, roster <-> campaign, ironman autosave
  campaign_rules.c/.h  data/campaign.json: offered set, prices, settlement, --campaign-sim (Phase 7)
  campaign_hub.h    COMMAND, the briefing's outfitting, recruits, the ledger, stockpile draws in flight
  campaign_world.h  the living world in flight: saved damage, craters, player guns, raids, bases
  crater.h          compact crater kinds and their bounding rectangles
  campaign_endless.h  the endless war: install/uninstall a frozen theatre, X deeper at COMMAND
  procgen.c/.h      theatre generator: map ops + expansion rules + operations from (seed, depth)
  procgen_selftest.h  --procgen-selftest: 1000 seeds playable, a war four theatres deep
  vehicle.c/.h      the vehicle definition: flight constants + upgrades. Never sees a pilot (I-1)
  mouse.h           mouse input — almost entirely STUBBED (see fact 18); the game is keyboard-only
  bombs.h building.h explode.h people.h
include/base/       generated-looking prototype headers
data/               JSON content (see data/README.md): maps/*.json (map1 = the original strip,
                    map2 = the Hollows; terrain, links, branches, warps, weather, placements),
                    entities/*.json (one file per entity kind), missions/*.json (one per mission),
                    campaign.json (the campaign layer's pool, prices and rules),
                    operations/*.json (campaign-only missions: recapture, defend; unhashed),
                    endless.json (the endless war's escalation, names and mission text)
tests/golden/       (Phase 0+) recorded replays + expected digests
tests/terrain.*     terrain snapshot test: every screen, not just those the goldens visit
tests/terrain_model.expected  derived model per screen (heights, landing sites, slots)
tests/sessions.sh   session recordings: normal play driven headless with --feed
tests/promote.sh    make promote: a kept play session -> tests/golden/, if it replays green
tests/entities.*    entity selftest output + bad-content refusals
tests/world.*       later-map selftest output + bad map/operation/expansion refusals
tests/missions.*    mission selftest output + bad-content refusals
tests/campaign.sh   save round trips, fixtures (tests/campaign/), refusals, play + resume, rules sim
tests/procgen.*     generator over 1000 seeds, a generated map loaded as a file, refusals, a theatre flown
tests/pilots.sh     I-1: the flight code names no pilot; goldens replay alike with a rookie and a veteran
tests/legacy/       the deleted mission code, verbatim: the oracle --mission-selftest checks against
```

> Naming hazard: `base/regressor.h` is a linear regressor for audio-clock alignment (used only
> by `sound.c`), not a regression-test harness. And the project's *internal* name is
> **chopper3** — the comments in `exe/chopper258.c`, `sound.c`, `input.c`, and `render.c` all
> say so — even though the game translation unit is `chopper2.c`. Grepping for "chopper3" or
> for an existing replay harness finds nothing real; Phase 0 builds the first one.

### Threading model

Two threads, and the data race is **deliberate**:

- **Main thread** (`exe/chopper258.c`): SDL, reads `fb` once per frame, pushes keys into the
  input queue.
- **Game thread** (`gamecode()` in `chopper2.c`): the entire game. Writes `fb` unsynchronized.

The original had no vsync, so tearing is accurate. **Do not add a lock around `fb`, and do not
move game logic onto the main thread.** Headless mode (Phase 0) drives `gamecode()` directly
and skips `render_init` / `sound_init`.

---

## 7. Engine facts that will trip you up

Each of these has bitten someone. File references are to current `master`; treat line numbers
as approximate and confirm before you cut.

| # | Fact | Where |
|---|---|---|
| 1 | **Collision is `getpixel(x,y) > 0` against the framebuffer.** Anything drawn is solid. The terrain model (`terrain_model.h`) knows ground height, landability, buildability and water for authored terrain only (no buildings, craters, HUD). | `chopper2.c` (~586, ~1682) |
| 2 | **Arrays are 1-based** and sized `[1+N]`, a Pascal artifact. Index 0 is usually unused and often uninitialized. | throughout |
| 3 | **`man` tracks the chopper when not ejected**, so screen transitions test `man.x`, not `x`. | `chopper2.c` (~2070, ~833) |
| 4 | **A mission is one JSON file** (Phase 5): briefing, `setup` effects, `triggers` fired at four fixed points in the tick (`tick`, `screen_drawn`, `rearm`, `cruise_destroyed`), and `outcomes` rules. **Every** outcome rule that holds applies, in file order — not first-match — because the original if-chains weren't exclusive. Two things are still C checks on `step`: step 5 starts you at NorthCape, step 4 is mission 19's plane carrying the tank. | `game/mission_game.h`, `data/missions/` |
| 5 | **Every enemy is an entity in one 32-slot pool** (`game/entity.h`). Any number of helicopters can fly at once; the tank, cruise missile, plane and the *legacy* heli are permanent slots because the game reads their fields after they die (`cruise.xv == -32` = base hit). Soldiers are walked by ordinal (`SOLD(n)`): delete one and the next slides into its index, which the translated loops rely on. Legacy kinds still run at their original place in the tick; only data kinds go through the generic loop. | `game/entity.h`, `game/entity_game.h` |
| 6 | **Wall-clock time decides mission outcomes.** `CalcTime()` diffs real `gettimeofday`-class time; mission 1 gates on `timedif <= 60` (`missions.h` ~482), mission 6 on `CalcDif < 120` (`chopper2.c` ~1665, *not* missions.h). Phase 0 needs a virtual clock. | `chopper2.c` (~1605, ~1665), `missions.h` (~482) |
| 7 | **`delay()` is a real `nanosleep`**, and `BlowUp()` calls `udelay()` *inside* the explosion loop. Sim and presentation are coupled. | `turbo.c` (~155), `explode.h` (~15) |
| 8 | **Input is consumed at arbitrary points per tick** and how much arrives depends on real-time key repeat. Record/replay at the `keypressed()`/`readkey()` call ordinal, never at a timestamp. | `base/input.c`, `turbo.c` (~186) |
| 9 | **Craters are compact data** (Phase 8): `{kind, cx, cy, r}`, redrawn as erasing circles by `DrawCrater`; no pixels are captured. 200 slots per mission. The digest still hashes each crater's bounding rectangle. In a campaign they persist between sorties under `data/campaign.json`'s `craters` policy. | `game/crater.h`, `chopper2.c` (`RememberHole`, `DrawCrater`) |
| 10 | **`level` is gone** (Phase 5). Its four jobs went to the mission: ammo at four sites is the mission's `loadout`, enemy fire cadence (was `lvl`) is `fire_cadence`; the score multiplier and eject penalty are retired. The sim digest still hashes a constant `'1'` where `level` was, so old trails compare. Practice flies cadence 0, as it always did. In a campaign sortie (Phase 7) take-off ammo is what the commander drew and the four resupply sites draw on the stockpile through `CampaignRefill()`, which is the plain old assignment everywhere else. | `game/mission_game.h` (`ApplyLoadout`), `game/campaign_hub.h`, `game/harness_state.h` |
| 11 | **`p` is already bound** to `nextpalette()` and `c` to `nextbkcolor()`; `Esc` calls `Shutdown()` immediately. `Pause()` is only reachable after ejecting. | `chopper2.c` (~626, ~680), `vehicles.h` (~128) |
| 12 | **Compile-time caps are baked into array sizes**, and they are two *different* limits: entity population (`Buildingtype[1+12]` = building count; `eheli[1+10]`/`deheli` are now only the legacy screen hooks' mission flags — helis themselves are pool entities since Phase 4) and screen count / map length (the hole screen index and per-screen tables). Don't conflate them — populations go dynamic with the entity system (Phase 4), screen counts with arbitrary map length (Phase 9). | `chopper2.c` (`Buildingtype` ~61, `eheli` ~137) |
| 13 | **Screens 0, 16, 17 are secret/warp areas** already. Non-linear topology is not a new concept here. | `chopper2.c` (~1013, ~2121) |
| 14 | **`getpic`/`putpic` are XOR-ish sprite blits** on packed 2bpp buffers sized by `imagesize()`. Sprite buffers are `int16_t` arrays sized by eyeball (`heli[40+1]`). | `turbo.c`, `chopper2.c` (~197–214) |
| 15 | **One sound channel, refereed.** Per-tick noises ask `base/sound_arbiter.h` (player damage > player weapon > nearest enemy > release); the engine is the bed underneath and blocking explosion sweeps aren't arbitrated. New entity sounds go through `snd_request`, never `sound()`. | `base/sound_arbiter.h` |
| 16 | **Briefings wrap themselves; debriefs don't.** A briefing is one paragraph the text engine wraps into its box (`tests/missions.expected` shows each one's fit). Outcome text is still lines at fixed rows (y 35 + 8 per line), as the original drew them. | `missiona.h`, `data/missions/` |
| 17 | **The top-level loop is a clean seam**: `do { Start(); Main(); MissionResults(); Save(); } while(!mainquit)`. The campaign layer wraps it. Don't restructure it. | `chopper2.c` (~2278) |
| 18 | **Mouse input is stubbed** — every button predicate returns `false`, `SetMousePos`/`HideMouse` are no-ops. All UI, including the future campaign hub, must be keyboard-navigated. | `game/mouse.h` |
| 19 | **Pilots persist in a campaign save** (Phase 6): six roster slots per campaign, six campaign slots, JSON, versioned, autosaved (ironman) at every pilot pick, purchase and mission end. An old `pilots.txt` is imported once, as a version-0 save. Goldens never see any of it (CLAUDE.md learning 19). | `game/campaign.h`, `game/campaign_game.h` |
| 20 | **Normal play goes through COMMAND** (Phase 7): no roster screen and no SELECT MISSION outside goldens. The offered set, prices, theatres and push missions are `data/campaign.json`; the front line (`front_line`: screens with a lower id are held) moves only when a push mission is won. Only the vehicle and the stockpile reach the sim (CLAUDE.md learning 20). | `game/campaign_hub.h`, `game/campaign_rules.h` |
| 21 | **The world remembers** (Phase 8): building damage, craters, defenses and fallen bases persist in the save; the enemy takes a turn after every sortie (repair, reinforce, counterattack). Building functions (base, radar, factory, emplacement) are `data/campaign.json`; recapture/defend operations are `data/operations/`. Everything in flight is gated on a campaign sortie (CLAUDE.md learning 21). | `game/campaign_world.h`, `game/campaign_rules.c` |
| 22 | **Several maps, one world** (Phase 9). Every `data/maps/*.json` merges at startup; screen ids are unique across maps and links/branches/warps stay within one. A screen edge can fork by height (`east_below`), a box can warp the chopper to another screen, and a screen can have wind (x drift in `MoveHeli`), fog or a dark sky. Later maps' buildings are tagged entity placements. Only map 1 and the kinds it can meet are hashed, so the goldens never see the rest. The campaign opens maps in order (`expansions`, X at COMMAND) and is won on the last one (CLAUDE.md learning 22). | `game/map.h`, `game/chopper2.c` (`CheckScreen`, `CheckWarp`, `MoveHeli`), `game/campaign_rules.c` |
| 23 | **The war never ends** (Phase 10). After the last map is won, X at COMMAND generates a theatre (screens 80+, missions 900+) from `rng_world` with `game/procgen.c`, which emits ordinary map ops, an expansion entry and operations. The whole text is frozen into the save (version 4) and reinstalled through the normal loaders; it is never regenerated. One theatre at a time; each deeper one is longer and better defended, all from `data/endless.json`. Goldens never see it (CLAUDE.md learning 23). | `game/procgen.c`, `game/campaign_endless.h`, `data/endless.json` |

---

## 8. Code style

- **New systems: modern C** (C99, as the Makefile already sets: `-std=gnu99`). Named structs, no
  globals, clear ownership, `static` by default.
- **Translated code: modernize only on contact.** Do not do drive-by cleanups of Pascal-isms in
  code you aren't otherwise changing. Every touch is replay risk for zero player value.
- **Match the surrounding code** when editing translated files — including its comment density
  and its bracing. A modern-C island inside `chopper2.c` is harder to read than consistent
  oddness.
- **Keep the original's comments**, including Mark Currie's. They are documentation and they are
  funny.
- No new dependencies without vetting: permissive license, single header, no build change.

### Writing voice

New mission text preserves the original's **deadpan humor**. It is AI-drafted and
human-approved. The register is the one in the default roster ("The Rookie", "Use arrow keys",
"F1 = Make new") and the existing briefings — matter-of-fact about absurd stakes. Read
`data/missions/` and `missions.h` before writing any; the register is specific and easy to miss.
See the implementation plan ([#1](https://github.com/ericlimer/chopper258/issues/1)) §5 for the AI-draft → validate → human-approve pipeline.

---

## 9. How to add things

Targets, not current reality — most of these become true at the phase noted.

**A screen** (*true now*): add an entry to a map file in `data/maps/` with its terrain op list and
west/east links (plus, optionally, branches, warps, weather, pads and placements) — see
`data/README.md`. Zero C changes. Don't add screens to `map1.json` lightly: it's hashed by every
recording.

**A generated theatre** (*true now*, Phase 10): tune `data/endless.json` (escalation, names,
mission text). New terrain *shapes* or mission kinds are a change to `game/procgen.c`, and move
the digest in `tests/procgen.expected`.

**A map** (*true now*, Phase 9): a new `data/maps/<name>.json`, its missions in `data/operations/`,
and an `expansions` entry in `data/campaign.json`. Zero C changes; `make test` snapshots its
terrain and the campaign sim plays it.

**A mission** (*true now*): one JSON file in `data/missions/` — `verb`, `briefing`, `setup`,
`triggers`, `outcomes`, `advisory_difficulty` and `offer_slot` (which SELECT MISSION choice offers
it). Zero C changes; see `data/README.md`. To have the campaign offer it, add a `pool` entry to
`data/campaign.json` (its theatre screen, whether it's a push mission, its reward).

**A mission verb** (Phase 5+): this *is* a C change — a new template kind. Everything that
parameterises over screens/targets/text stays data. Adding a predicate or effect to the trigger
language needs review; the vocabulary is deliberately small and the answer is usually "make it a
verb instead."

**An enemy** (*true now*): a JSON file in `data/entities/` with the identity triple (silhouette,
movement, sound — the loader refuses a kind without all three, I-2), a CGA sprite, tones and
numeric params, then place it on a screen with `"entities"` in the map. Zero C changes if an
existing AI fits (`emplacement`); a new behaviour is one function plus one row in
`ai_registry` (`game/entity_game.h`). See `data/README.md`.

**A building function** (*true now*, Phase 8): a `buildings` entry in `data/campaign.json` gives
an existing building slot its job (base, radar, factory, emplacement, target). New building
*shapes* with draw op lists and damage states are still future work.

**Before Phase 2, none of this is true** and content means editing switch statements. That is
the problem the plan exists to fix — don't add to the pile if you can wait for the phase.

---

## 10. Don't

- Add a fifth color, change the resolution, or use color to distinguish entities. (I-2)
- Let a pilot stat reach the flight integration path. (I-1)
- Share RNG state between campaign and gameplay. (I-5)
- Add content to a switch statement once the data path exists. (I-6)
- Assume craters exist, or that they survive a mission. (I-7)
- Re-baseline a frame digest to turn a build green, or treat "framebuffer match" as I-4.
- Add a lock around the framebuffer, or move game logic to the main thread.
- Assume a mouse cursor — the game is keyboard-only (fact 18).
- Change the build system, add a package manager, or restore the emscripten target.
- Hand-edit `base/fontdata.h`.
- Restructure the `Start()/Main()/MissionResults()/Save()` loop.
- Refactor translated code you aren't otherwise touching.
- Stack screens vertically. Explicitly rejected — it breaks the "fly freely to the top of the
  sky" feel, which is load-bearing.

---

## 11. Reporting your work

- If you didn't run it, say you didn't run it.
- If the suite is red, paste the failing tick and the digest diff.
- If you skipped part of a task, say which part and why — scaling work down is the maintainer's
  call.
- If you changed behavior deliberately, say so in the commit and name the digest you
  re-baselined.
