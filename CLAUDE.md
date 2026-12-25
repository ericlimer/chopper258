# CLAUDE.md

@AGENTS.md

AGENTS.md (imported above) is the operating manual. VISION.md is the *what* and *why*. The
implementation plan and its progress live in GitHub Issues: the parent plan is
[#1](https://github.com/ericlimer/chopper258/issues/1), with one sub-issue per phase (0–10)
and blocked-by links following the dependency spine. Update the phase issue, not a file.

**This repo is a fork of `loadzero/chopper258`.** `gh` defaults PRs to the upstream repo. Always
pass `--repo ericlimer/chopper258` to `gh pr` / `gh issue`, and `--base master` to
`gh pr create`. Push only to `origin`.

## Sanity check before and after any change

```bash
make && make test && make test-text
```

All three must be green. If `make test` prints `DIVERGENCE at tick N`, that is a real
regression: start at that tick.

## Command reference

```bash
make                 # build bin/chopper258
make test            # replay all tests/golden/*.rec, diff both digest channels
make asan            # sanitizer build (no -DNDEBUG) + run the golden suite under it
make test-text       # unit-test the text engine against real font data (headless)
./bin/chopper258 --dump-terrain                  # print every screen's terrain hash (tests/terrain.expected)
./bin/chopper258 --dump-terrain-model            # print the derived terrain model + self-checks (tests/terrain_model.expected)
./bin/chopper258 --data DIR                      # read content from DIR instead of <exe>/../data
./bin/chopper258 --fog                           # play with the (presentation-only) fog layer on
./bin/chopper258 --entity-selftest               # entity system checks + digest (tests/entities.expected)
./bin/chopper258 --world-selftest                # later maps: branch, warp, weather, tags, AIs (tests/world.expected)
./bin/chopper258 --mission-selftest              # every mission's data vs the deleted C (tests/missions.expected)
./bin/chopper258 --campaign-selftest             # 1000 randomised save round trips (tests/campaign.sh)
./bin/chopper258 --campaign-check FILE           # read a campaign save (any version), print it canonically
./bin/chopper258 --campaign-sim                  # whole campaigns on paper against data/campaign.json
./bin/chopper258 --procgen SEED DEPTH            # print a generated theatre (map + rules + operations)
./bin/chopper258 --procgen-map SEED DEPTH        # print just its map, a valid data/maps/ file
./bin/chopper258 --procgen-selftest              # 1000 seeds checked playable + 4 theatres deep (tests/procgen.expected)
./bin/chopper258 --headless --replay REC --pilot rookie|veteran   # I-1: same digests either way (tests/pilots.sh)
make record REC=tests/golden/NAME.rec [SEED=n]   # play + record a golden
./bin/chopper258 --headless --replay tests/golden/NAME.rec   # replay one golden
./bin/chopper258                                 # play normally (paced; keeps a session recording)
./bin/chopper258 --no-session                    # play without keeping one
make promote [S=last NAME=mission12]             # session -> golden, if it replays green; bare: list them
./bin/chopper258 --debug                         # play with dev toggles (p=palette, c=bkcolor)
```

In-mission keys now: **Esc** = pause (Resume / Abort Sortie); **Abort** ends the sortie as
a full loss through `MissionResults`. Quitting the whole game is still Esc/Q at the roster.
**X** turns the speaker on/off (audio only: a mute flag in `base/turbo.c`'s `sound()`, the sim
and `sounds` never see it). **F11** / **Alt+Enter** toggle fullscreen on the main thread
(`base/input.c`) and are never queued, so no recording can see them. Neither is persisted.

## Learnings & gotchas

Things that are non-obvious and already bit us once:

1. **`gettime()` now reads the virtual clock in *every* mode** (not just replay).
   Deliberate: mission duration / `CalcDif` is now sum-of-nominal-delays, not wall
   time, so it's reproducible. Minor observable change to normal play.
2. **`Shutdown()` was a bare `exit(1)`** and every recording ends with the player
   quitting (Esc/Q → `Shutdown`). It now calls `harness_finish()` first so a
   headless replay exits with its real pass/fail status. `mainquit` is dead code —
   the only way out of the top loop is `Shutdown`.
3. **`Roster()` (pilot select) busy-waits on `keypressed()` with no `delay()`.**
   Recordings show huge `kp_calls` counts (100k+) whenever the player sits on that
   screen. This is faithful original behavior, **not** a bug or a runaway.
4. **Every mission (including practice) dumps you back into `Roster` next loop.**
   `ResetVars()` sets `free_ = false`, and the second `TitleScreen()` call skips
   its menu (`firstgo == 13`) but still runs `Roster`. So recordings naturally end
   at the pilot-select screen — quit there with Esc/Q. **Quit in-game, never by
   closing the SDL window** (window close = `SDL_QUIT` → exit on the main thread →
   possibly truncated recording).
5. **Mission selection is seedable.** You choose difficulty 1–4, then `rng_world`
   picks one of that bucket's five. It's the first RNG draw, so `--seed` fully
   determines it (table in `tests/README.md`).
6. **Gameplay has no RNG.** All three `random_int` sites were campaign/selection
   (world stream). `rng_play` is seeded and ready but currently unused by ported
   code — that's expected, not an omission.
7. **RNG implementation changed** (`rand()` → xorshift64), so generated values
   differ from upstream `master`. Fine — `master` was `time()`-seeded and
   non-reproducible anyway.
8. **The sim digest must never hash a pointer.** `hole.image[]` used to hold per-process
   `malloc` addresses; only crater geometry is hashed (`game/harness_state.h`). Craters are
   compact data now (Phase 8), but the rule stands for anything new.
9. **macOS ASan has no leak detection** — don't pass `ASAN_OPTIONS=detect_leaks=1`
   (it aborts). `make asan` is configured correctly.
10. **`pilots.txt` was uncaptured external state** (roster save). `Roster()` only
    exits on Enter when the chosen pilot is `"alive"`, and every recording
    rewrites the file via `Save()`, so a mission recorded against one roster
    couldn't replay against a later one — `Roster` spun forever and the replay
    exhausted its input before Main (`replayed 0 ticks`). Fixed by routing the
    roster read/write through `harness_fopen_input/output`: record and replay use
    the built-in **default roster** and never persist (`/dev/null`); normal play
    is untouched. **Lesson: any file/network/env the sim reads is external state
    the harness must control — audit for more before trusting a new golden path.**
    (`pilots.txt` is now gitignored.)
    **Session recordings (#19) are the exception:** normal play must use the real roster, so
    every `harness_fopen_input()` read is stored in the `.rec` ("roster" lines) and handed back
    in order on replay. They hold everything since launch, not one mission each: `del`,
    `sounds`, `aeject`, `curreheli`, the RNG and the clock carry over from mission to mission,
    so a file cut at `Start()` would not replay. They are written only at mission ends, from
    the game thread, so closing the window loses just the mission in progress.
11. **Pause must freeze the *virtual* clock, not just the render.** The digest is one
    tick per `Main()` loop; `Pause()` runs mid-tick and emits no ticks, so it is invisible
    to the sim trail *as long as it advances no game state*. The trap is the clock:
    `gettime()`/`CalcTime()` derive mission pass/fail from summed `delay()` time (learning 1),
    so a pause loop that calls `delay()` would silently change outcomes. `Pause()` therefore
    uses **zero** `delay()`/`udelay()` and busy-waits on `keypressed()` like `Roster()` does.
    On resume it restores the framebuffer (`screen_save`/`screen_restore`) because terrain is
    only redrawn on screen change — a paused overlay would otherwise leave a hole.
12. **`P` (ASCII 80) == the down-arrow scancode.** In `Input()` 80 is handled as `'2'/80`
    (down) before any `'P'`; in `Input2()`/`ManCheck()` there was no down case, so 80 fell
    into `case 'p':case 'P'`. That made "down while parachuting" secretly open the (no-op)
    pause. Don't bind anything meaningful to `p`/`P` in the post-eject handlers — pause is on
    **Esc**. (This is also why `p`≠pause: `practice.rec` records a legacy `p`=palette press.)
13. **HUD text IS terrain — so a HUD's home is a design decision, not a cosmetic one.**
    Because collision is `getpixel()>0` on the framebuffer (fact 1) and `write_str` stamps
    color-3 glyphs (and blanks each cell to 0 first), any HUD text is solid, collidable, and
    even bomb-erasable (but never crater-captured — `RememberHole` is gated on color **1**).
    The bottom strip works only because the goldens baked in the original readout's *exact*,
    ammo-digit-dependent footprint; widening it perturbs the sim (mission8/practice measurably).
    **The answer is row 1 (y0-7)** — above the flight ceiling AND above everything drawn, so it's
    collision-dead for entities and the reservation lives on the *entities*, not the terrain (no
    map ever has to keep ground under it). Two things bit us on the way:
    - **Row 2 (y8-15) is NOT safe:** tall buildings reach into it, and the HUD's cell-clear carves
      their tops → a real sim change that ended missions early. Clamping entities didn't fix it
      (it was buildings, not entities). Only row 1 is above the tallest structures.
    - **Plane and cruise had NO ceiling clamp** (everything else clamps at y>=15). Unclamped, they
      climb into a top HUD and bounce on it as terrain — a runaway (test mission8 hit 359k ticks).
      Clamp them at y>=15 like the rest; the other four entities are untouched.
    Result: the row-1 HUD is a **frame-only** change (all 4 goldens sim byte-identical). Bombs
    fired straight up can still detonate on it — deterministic, color-3 so never crater-captured;
    that is the HUD-as-terrain charm, now harmless. (Phase 1 detail: issue #3.)
14. **Terrain is data, but it is still a draw script on shared state.** `data/maps/map1.json` ops
    run in order on the global graphics state and nothing resets it between screens except what
    `Doscreen()` does first. Later code depends on the leaks: screen 12 leaves fill pattern 3 set
    for `DrawTower()`, screen 0's `settextstyle` sets the font size. Don't "normalise" the ops.
    The goldens only fly over screens 3–11, so `tests/terrain.sh` (in `make test`) is what proves
    terrain for the other screens; re-baseline `tests/terrain.expected` only for a deliberate
    terrain change. The map file is replay input: new recordings store its hash, and a replay
    against an edited map fails up front (`recorded against a different map file`). (Issue #4.)
15. **The terrain model is derived offscreen at startup, from terrain only.** `terrain_model_derive()`
    draws every map screen into the real `fb`, scans it, then puts `fb` and the graphics state back
    (`graphics_state_set`). The goldens prove it leaves no trace (both channels identical), so any
    new state the terrain ops touch must be added to `GraphicsState` or the derive will leak it. The
    model knows nothing about buildings, craters or the HUD: it supplements `getpixel()` collision,
    never replaces it. "Ground" is the solid pixel under the lowest 9-row gap of open air, so floating
    text and cave ceilings aren't ground and the slashed water fill still reads as one surface.
    **The water polygons are the original splash *rules*, not the drawn water:** open-ended
    rectangles (±32767 bounds), so screen 9 splashes over dry land east of x 300 exactly as it always
    did. No golden splashes, so `--dump-terrain-model` proves the data against verbatim copies of the
    old C at 76M probe points. Fog is render-time only (`render.c`), never in `fb`, so it can't touch
    collision or either digest. (Issue #5.)
16. **The enemy that died is still read.** The original kept one record per vehicle and kept
    reading it after death (`cruise.xv == -32` means "the base was hit", `pl.yv == -32` revives
    the plane for scoring, and the sim digest hashes every field of all four). So the tank,
    cruise, plane and legacy heli are *permanent* pool slots (`EF_LEGACY`), never freed, and
    `ResetVars()` resets only the fields it always did. Everything else (soldiers, data kinds,
    extra helis) is freed per mission. Two more traps from the same migration:
    - **Soldier order is behaviour.** `DoMen`/`BlowUp`/`Crash` loop `1..totalmen` and call
      `DeleteMan(loop)` mid-loop, so the next soldier slides into `loop` and is skipped (or
      re-tested). The pool keeps spawn order and shifts it on free, and `SOLD(n)` re-fetches
      the n-th soldier on every access. Don't cache a soldier pointer across a `DeleteMan`.
    - **The tank and cruise missile were `int16_t`.** They're doubles in the entity now; every
      write goes through `i16()` to keep the wrap, and the digest hashes them as int16.
    The goldens stay byte-identical only because data kinds are spawned lazily (first visit to
    their screen) and hashed only once spawned: none of them visit 12 or 14. **Placing an
    entity on a screen a golden flies over changes its sim digest** -- that's a content
    change, re-record, don't re-baseline. (Issue #6.)
17. **More than one heli means they can kill each other.** They all chase the pilot, so without
    the separation nudge in `MoveEnemyHeli` (which only fires when another heli is within
    16x12 px, so a lone heli is untouched) one clips another and each death blast (~40 px)
    takes the next. Their shells also down each other: `BomCrash` never asked whose bomb it
    was. That is the original's rule, kept; `tests/entities.expected` pins what it does.
18. **Missions are data, proven against the code they replaced.** The goldens fly 3 of 20
    missions, so `tests/legacy/missions_legacy.h` keeps the deleted mission C *verbatim* and
    `--mission-selftest` runs both on the same state: setup for every d10 roll, the pick table,
    400k end states through the outcome rules (score, hate, status, every text line), the
    triggers. The bot goldens (`bot-mNN-*`) were recorded on a pre-change build and replay green
    on this one. Traps found on the way:
    - **Outcome rules all apply, in order** -- not first-match. The original if-chains overlapped
      (mission 16 builds its debrief up rule by rule) and `General()`'s `mis >= 4 || mis <= 13` is
      always true, so every mission gets the "chair" verdict when the base is lost.
    - **A clock read is digest state.** `elapsed_lt` calls `CalcTime()`, which sets `CalcDif`
      (hashed). Conditions stop at the first false atom, so put the clock last, as the original
      only read it where it did.
    - **`delay()` takes a `uint16_t`.** A test that "waits 120 s" with one call waits 54.
    - **Retiring `level` changed the recordings, not the trails.** The WIMP/AVERAGE/COMMANDO prompt is
      gone, so mission1/3/8.rec lost that one `rk` line (ordinals renumbered); their digests are
      byte-identical. `tests/selfcheck.sh` names a fixed `rk` ordinal -- it moved from 9 to 8.
19. **The roster lives in a campaign save now, and only normal play has one.** Saves are
    `${XDG_DATA_HOME:-~/.local/share}/chopper258/campaigns/campaign1..6.json`, picked at the
    CAMPAIGNS screen the first time the roster is needed (`game/campaign_game.h`). Fixed slots, not
    a folder listing, because every read must go through `harness_fopen_input()` so a session keeps
    it (a listing is external state the harness can't see). `harness_campaigns()` decides the path:
    true for normal play and for replaying a session (its `.rec` has a `campaigns` line), false for
    `--record` goldens and their replays, which still use `load_pilots()`'s built-in roster and
    never write. So the CAMPAIGNS screen's keypress is in sessions and never in goldens.
    - **Loading a campaign sets both RNG streams** (`rng_set_seeds` from the save), so after the
      CAMPAIGNS screen the launch's seed no longer matters. A *new* campaign captures the current
      state, which is why feeding a golden's keys into normal play still reproduces its digest.
    - **The format is versioned and strict.** `game/campaign.c` reads any version up to
      `CAMPAIGN_VERSION` and migrates it one step at a time (`migrate[]`); version 0 is the old
      `pilots.txt` roster, which is how pilots.txt gets imported. Change the format = bump the
      version + add a step; never edit an old step. The writer is canonical (`--campaign-check` of a
      game-written save prints it back byte for byte). Older saves are copied to `.json.v<N>` once.
    - **Most of the struct has no job yet** (front line, bases, building damage, craters, stockpile,
      offered set): Phase 7/8 give them one. Craters are compact rectangles, empty by default (I-7).
20. **Normal play is the campaign layer now; goldens are the classic game.** In normal play
    `TitleScreen()` opens COMMAND (`game/campaign_hub.h`) instead of `Roster()` + SELECT MISSION:
    offered missions from `data/campaign.json`'s pool, outfitting folded into the briefing, a ledger
    after each sortie. A `--record` golden and its replays never see it (no campaign), so they still
    pick a difficulty and replay byte-identical. Things that bit or will bite:
    - **The sim reads exactly two pieces of campaign state:** the vehicle (`chopper_def`, set from the
      upgrades by `CampaignSortieBegin()`) and the stockpile (`CampaignRefill()` at the four old ammo
      sites, which is the old plain assignment outside a campaign sortie). Pilot stats reach nothing
      in flight (I-1): the walk-away roll runs after `MissionResults()`, from `rng_world`.
    - **`armor_left` is not in the sim digest** (adding it would move every golden's hash). It's 0
      outside a campaign, so goldens can't notice; a campaign session's replay still pins it
      indirectly through `status`/`HitTotal`.
    - **A session's replay depends on `data/campaign.json`** (offers, prices), which no recording
      hashes. Edit the rules and old sessions may not promote. Goldens don't read it.
    - **Feeds can't reuse a golden's keys any more.** `tests/sessions.sh`/`campaign.sh` build feeds
      with every `keypressed()` true (`mkfeed`), so keys are consumed strictly in order: pick an
      offer, `l` to launch, Esc/down/ENTER to abort, spaces through the result screens. COMMAND ignores
      stray spaces, which is what makes the count forgiving.
    - **The 20 mission files are untouched.** Theatre, push and reward live in `data/campaign.json`,
      because editing `data/missions/` changes the missions hash every recording checks.
    (Phase 7 detail: issue #9.)
21. **The living world (Phase 8) lives where no recording looks.** Everything new runs only in a
    campaign sortie (`camp_flying`) or between sorties, so the goldens are byte-identical. Where
    things went, and why:
    - **Craters are `{kind, cx, cy, r}` replayed as erasing circles** (`DrawCrater`), not captured
      pixels. Proven frame-identical: only mission3 and practice ever redraw a crater, and both
      still match both channels. The digest still hashes the old rectangle (`hx/hy/size`).
    - **Building functions are in `data/campaign.json`, not the map** (the map is hashed by every
      recording). Same for player defenses: campaign data drawn with `DrawGoodGun`, not entity
      files (entity files are hashed too). Recapture/defend operations are `data/operations/`,
      a directory no recording hashes, instead of `data/missions/`.
    - **`MissionVerdict`'s "base lost" rule asks `CampaignBaseStands()`,** which is the old
      `building[1]`/`[10]` check outside a campaign. A fallen base stays fallen in flight.
    - **The enemy turn draws from `rng_world`** (`campaign_enemy_turn`, after the ledger), never
      in flight. `--campaign-sim` soaks it: 100 runs x 50 turns, no player input.
    - **The crater knob is persistence only.** `"persist": false` leaves saved craters untouched
      (a save written with it on loads with it off and back), and in-mission craters still happen.
    (Phase 8 detail: issue #10.)
22. **A world is several maps, and the goldens only ever see map 1.** Every `data/maps/*.json` is
    merged at startup (`map_merge`), screen ids unique across the world (map 2 is 40-49, 60-61,
    70). The goldens stay byte-identical because nothing they hash moved:
    - **The map hash is `map1.json` alone, and the entity hash covers only the kinds map 1 can
      meet** (legacy kinds + map 1's placements, `entity_defs_hash_of`). So map 2 and its six kinds
      are edit-freely content. **Kind ids follow file order**: a new kind named before `flak` would
      shift flak's id and move the entity selftest digest. That's why map 2's HQ is `hq`, not
      `bunker`.
    - **Links stay inside a map, and an open end never runs into another map** (`map_east_at`
      takes the map the sortie set off on). Branches (`east_below`/`west_below`) choose by the
      *pilot's* y (`man.y`) at the edge, like the screen change itself (fact 3).
    - **Warps fire only with the pilot aboard** (`CheckWarp`, after `CheckScreen2`). On foot you
      walk past the cave mouth, so ejecting can't strand you on a screen with no way home.
    - **Wind is applied to `x` in `MoveHeli()` only while `landed < 2`**, in hundredths of a pixel:
      zero on map 1, so the sim is unchanged there. Fog weather is presentation-only like `--fog`.
    - **A later map's buildings are tagged placements, not `building[]` slots.** The 12 C slots are
      map 1's drawn buildings; map 2's hangars and dumps are `structure` entities named by `tag`.
      `CampaignWorldBegin` knocks out (`PlacedKnockOut`) the ones the save says are down, and
      `CampaignWorldEnd` reads deaths back by tag. Missions use `placed_dead`/`placed_alive`.
    - **The arc: offers come from the newest map; old maps only send defences/recaptures.** Opening
      a map (X at COMMAND) needs `after_wins` total wins and its price. Winning a map that isn't the
      last keeps the campaign going; the war is won on the last map. The save format didn't change
      (version 3 already held `maps[]` and `current_map`).
    - **`--campaign-sim` plays each map alone (a copy marked last), then the whole arc.** Each later
      map needs its own `enemy.min_front_line` past its first base, or the soak pushes its front
      off the map's west end (it did: 41 -> 39 before map 2 got one).
    (Phase 9 detail: issue #11.)
23. **A generated theatre is frozen text, not a seed.** The endless war (`game/campaign_endless.h`)
    generates a theatre with `game/procgen.c` and stores the *whole* bundle (map, expansion rules,
    operations) verbatim in the save (version 4, `"endless"`). Loading a campaign re-installs that
    text through the ordinary loaders (`map_load_text`, `missions_parse`, `rules_add_theatre`); it
    never regenerates. So editing the generator or `data/endless.json` can't move a theatre in an
    existing save, and the seed only has to be reproducible at the moment of generation.
    - **The generator has its own xorshift and integer arithmetic only**, seeded from four
      `world_random()` draws (I-5) plus the depth: same seed, same bytes on any machine. The digest
      of 1000 theatres is in `tests/procgen.expected`. It changing means every seed makes a
      different map; re-baseline only for a deliberate generator/content change.
    - **Only one theatre is open at a time.** It is the last entry of the arc (`maps[]` and
      `root->maps[]`); the next replaces it in place, and `EndlessUninstall` undoes all of it
      (`map_unmerge_last`, `terrain_model_sync`, `EntitiesResize`). Expansions are capped at
      `CAMPAIGN_MAX_MAPS-2` to keep its slot.
    - **Screens 80-91 and mission ids 900+ are the theatre's.** The game refuses to start if an
      authored map takes those screens. A saved theatre that won't load is `exit(2)`: refusing is
      better than silently dropping someone's war.
    - **Nothing is merged at startup**, so goldens and the map/entity hashes never see a theatre.
      A theatre sortie's session replays because the session's `harness_fopen_input` reads include
      the save, theatre and all.
    - **`fillshape` is most of the selftest's 11 s.** It's the game's own flood fill on 10,500
      generated screens; that's the cost of using the real interpreter, not a bug.
    (Phase 10 detail: issue #12.)
