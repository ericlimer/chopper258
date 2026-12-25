# data/

Game content as data (AGENTS.md I-6). The game finds this directory at
`<exe>/../data` (so `bin/chopper258` reads `data/`), or wherever `--data DIR`
points.

## `entities/<kind>.json` — what an enemy is

One file per kind, named after it. `flak.json`, the first enemy that is only
data:

```json
{
  "name": "flak",
  "ai": "emplacement",
  "identity": {
    "silhouette": "A sandbag ring with two barrels splayed up into a V.",
    "movement": "Never moves. Fires at you while you are in range and off to one side.",
    "sound": "A high pop, then a lower one, on every shot."
  },
  "death_text": "Flak gun destroyed.",
  "sprite": ["3.......3", ".3.....3.", "..3...3..", "...333...",
             "..33333..", ".2222222.", "222222222"],
  "tones": [1400, 900],
  "params": { "hp": 2, "fire_every": 45, "range": 130, "dead_zone": 10, "lead": 140 }
}
```

- **`identity`** (required, every kind): the three things that tell it apart
  without colour (AGENTS.md I-2). Prose, but it is a contract: the sprite,
  the AI's behaviour and the tones have to back up what it says. The game
  refuses to start on a kind missing any of the three.
- **`ai`**: a behaviour registered in `game/entity_game.h` (`ai_registry`).
  Today: `emplacement` (static, shoots up at the pilot), `patrol` (drives
  back and forth along level ground and shoots like an emplacement) and
  `structure` (a building: never moves, never shoots, hums now and then).
  `legacy` belongs to
  the five kinds the translated code drives (`soldier`, `cruise`, `tank`,
  `plane`, `heli`); their files exist for the identity triple and must stay.
- **`sprite`** (required unless legacy): rows top to bottom, `.` for nothing,
  `1`-`3` for CGA ink, all rows the same width, up to 32x32. It is drawn into
  the framebuffer, so it is solid (fact 1): bombs and choppers hit it.
- **`tones`** (required unless legacy): 1-8 frequencies in Hz, played one
  per tick through the sound arbiter when the AI makes a noise.
- **`death_text`** (optional): status-line text when it is destroyed.
- **`params`** (optional): whole numbers the AI reads. `hp` is hits to kill
  (a bomb landing on it, or a blast reaching it, costs one). `emplacement`
  reads `fire_every` (ticks between shots), `range` (pixels to either side),
  `dead_zone` (no shot when you are this close to straight overhead) and
  `lead` (percent of the distance to aim past you; `Fire()` lobs short).
  `patrol` reads the same four plus `move_every` (ticks per pixel rolled) and
  `roam` (how far from where it was placed it may go). It only rolls onto
  ground level with where it stands and into clear air, and turns round
  otherwise, so it never draws over terrain it would carve. `structure` reads
  `ping_every` (ticks between its tones; 0 or none: silent).

A new enemy that behaves like an existing one is a new file and a placement:
no C. A new behaviour is one AI function plus one `ai_registry` row.

The entity files are replay input, like the map: a recording stores a hash of
both, and replaying it against edited content fails up front. Only the kinds
map 1 can meet are hashed (the five legacy kinds and whatever map 1 places),
so a kind only a later map uses (`sam`, `halftrack`, `hangar`, `fueldump`,
`mast`, `hq`) can change without touching any recording. Name a new kind so
it sorts after map 1's kinds (kind ids follow file order), or every placed
kind's id moves and the entity selftest digest with it.

## `missions/<nn>-<slug>.json` — what a sortie is

One file per mission. Adding a mission is adding a file: SELECT MISSION offers
it, the briefing wraps itself, and nothing in C changes. Mission 8, the capsule:

```json
{
  "id": 8,
  "name": "MISSION  8A",
  "verb": "retrieve",
  "advisory_difficulty": 3,
  "offer_slot": 2,
  "briefing": { "text": "Thirty minutes ago a transport helicopter was shot down. ...", "bottom": 165 },
  "setup": [ {"set_scene": "night", "if": {"roll": [0, 6]}} ],
  "triggers": [
    { "on": "tick", "when": {"screen": 11, "ejected": true, "man_in_rect": [49, 170, 54, 32767], "step": 0},
      "then": [ {"draw": [50, 174, 51, 174, 0]}, {"set_step": 1}, {"message": "Capsule Retrieved.       "} ] }
  ],
  "outcomes": [
    { "when": {"pilot_alive": true, "step": 1, "screen": 15},
      "text": [" You picked up the top secret", "capsule and returned it to", "NorthCape Base. The General", "is very pleased."],
      "score": 130, "hate": 0 }
  ]
}
```

The loader is strict: an unknown key anywhere, a bad type, or a value out of
range refuses the whole game at startup, naming the file and the key.

**The mission**

- **`id`**: 1-999, unique. The roster's mission counter and the sim digest
  use it; 1-20 are the original twenty.
- **`name`**: the briefing title (" :" is added).
- **`verb`**: what kind of job it is. One of `destroy`, `intercept`,
  `retrieve`, `rescue`, `push`, `escort`, `defend`, `recon`, `supply`,
  `search_and_destroy`, `asset_pickup`, `base_recapture` (VISION §3). Today it
  is a label; Phase 5 part B makes verbs templates that pick their own screens.
- **`advisory_difficulty`** (1-4) and **`offer_slot`**: which SELECT MISSION
  choice offers it, and where in that choice's list. The choice's missions are
  ordered by slot and a d*N* from `rng_world` picks one (N = how many it
  offers), so the original twenty, five per choice in slots 0-4, pick exactly
  as they always did. No two missions may share a choice and slot, and every
  choice must offer at least one mission.
- **`briefing`**: `text` (one paragraph; `\n` starts a new line), wrapped by
  the text engine into the box at x 65, y 35, 205 px wide. `bottom` (default
  150) is the box's lower edge; the "press space" prompt sits 15 px above it.
  `tests/missions.expected` lists how many lines each briefing needs and has.
- **`loadout`** (optional): `ammo` (bombs at take-off), `rearm` (after a safe
  landing), `eject_recovery` (when the chopper is replaced after you ejected),
  `pickup` (when the autopilot picks you up). Defaults 150 / 150 / 50 / 40,
  which is what the retired WIMP difficulty gave.
- **`fire_cadence`** (optional, 0-3, default 1): extra enemy shots per second
  (was the hidden `lvl`).
- **`helis_strafe_base`**, **`keeps_curreheli`** (optional, false): two
  behaviours mission 3 always had. Its helicopters shoot at Ocale Base too, and
  the mission after it keeps its `curreheli`.

**Conditions** (`when`, and `if` on an effect) are objects; every key must
hold, tested in file order, stopping at the first that fails:

| key | holds when |
|---|---|
| `screen`: n | the chopper (or pilot) is on screen n |
| `step`: n | the mission's progress counter is n (effects set it) |
| `ejected`: bool | the pilot is out of the chopper |
| `man_in_rect` / `heli_in_rect`: [x1,y1,x2,y2] | pilot / chopper strictly inside |
| `elapsed_lt` / `elapsed_le`: s | the mission clock, in seconds (virtual, so replays agree) |
| `roll`: [lo,hi] | *setup only*: the mission's d10 is in lo..hi-1 |
| `pilot_alive`: bool | |
| `entity_dead` / `entity_alive`: name or [names] | `heli:N` (the helicopter tagged N; `heli` is `heli:1`), `tank`, `plane`, `cruise` |
| `building_dead` / `building_alive`: n | building slot n (1-12) |
| `buildings_dead`: {"of": [n...], "between": [lo,hi]} | how many of those are down |
| `base_hit`: bool | the cruise missile hit Ocale Base |
| `score_gt` / `score_eq`: n | *outcomes only*: the score so far |
| `rank_in`: [ranks] | *outcomes only*: the pilot's rank |
| `cruise_near_chopper`: d | the cruise missile is within d px of the chopper |
| `cruise_world_x_lt`: n | the cruise missile is west of n, measured from Ocale's screen |
| `placed_dead` / `placed_alive`: tag or [tags] | the map placement with that `"tag"` (Phase 9) has / hasn't been destroyed this mission. An unspawned placement is alive. A tag no map has is refused at startup |
| `any`: [conds] / `not`: cond | |

Reading the clock (`elapsed_*`) samples it, which the sim digest sees, so put
it last in a condition: the earlier keys guard it.

**Effects** (`setup`, a trigger's `then`) run in order; each may carry an
`if` condition:

| effect | does |
|---|---|
| `{"set_step": n}` | |
| `{"message": "text", "delay": ms}` | status line, top left; optional pause |
| `{"draw": [x1,y1,x2,y2,ink]}` | one line, ink 0-3. It is terrain (fact 1). |
| `{"set_scene": "night"}` | night or day |
| `{"spawn": "heli", "x":, "y":, "xv":, "yv":, "tag":}` | *setup only*: the hunting heli (also `cruise`, `plane`) |
| `{"clear_heli_posts": [n...]}` | those guard helis never take off |
| `{"flash": true}` | the nuclear flash |

**`setup`** runs once as the mission starts, after the d10 is rolled.

**`triggers`**: `{"on": event, "when": cond, "then": [effects]}`. Events:
`tick` (every game tick, after the enemies move), `screen_drawn` (on
arriving at a screen, after its terrain and buildings), `rearm` (a safe pad
landing; the trigger must name a `screen`, and on that pad it replaces the
"Are you returning?" prompt), `cruise_destroyed`.

**`outcomes`**: the debrief. A list of rules `{when, text, score, add_score,
hate, line, pilot_status, score_is_screen}`; **every** rule whose `when`
holds applies, in file order (the originals built scores up rule by rule).
`text` is lines drawn from y 35 + 8 × `line` (default 0), or `{"y", "text"}`
for an exact row. `score` sets, `add_score` adds; `hate` (-3..2) is how the
General takes it (2 = his office, -1 = a funeral). `pilot_status` sets the
roster status (`"C"` = contaminated). If no rule holds the score is 0 and the
General is not pleased. The base being gone overrides all of this.

**`office`** (optional): what Washington blames when the base was lost.
`base_lost`: lines from y 59; `base_lost_first`: drawn before the standard
verdict instead of after it.

The mission files are replay input: a recording stores their hash, and
replaying it against edited missions fails up front.

In the campaign the General's `hate` is also the pay: 0 (the job done, the
pilot home) pays the mission's reward, 1 pays half, anything else nothing
(`campaign.json` below).

## `campaign.json` — the commander's game

The campaign layer (Phase 7): what COMMAND offers, what things cost, what a
sortie pays and how the front line moves. One file:

```json
{
  "map": "map1",
  "start": { "funds": 300, "bombs": 600, "missiles": 20, "megabombs": 20 },
  "victory_front_line": 15,
  "offers": 3,
  "push_reach": 3,
  "stipend_per_screen": 10,
  "recruit_price": 150,
  "replacement_price": 100,
  "crates": { "rounds": { "bombs": 50, "missiles": 5, "megabombs": 5 },
              "price":  { "bombs": 25, "missiles": 40, "megabombs": 60 } },
  "upgrade_prices": { "armor": [250, 400, 600], "capacity": [150, 300, 450],
                      "engine": [300, 500, 800] },
  "pilot_survival": { "per_sortie": 5, "max": 40 },
  "pool": [ { "mission": 1, "theatre": 5, "push": true, "reward": 100 }, ... ]
}
```

- **`start`**: a new campaign's purse and stockpile (an older save gets them
  too when it's brought up to version 2).
- **`pool`**: the missions the campaign offers. `theatre` is the screen the
  objective is on; `reward` is paid on top of the mission score when it's won
  (it tracks the advisory difficulty: authored per mission, never a global
  multiplier); `push: true` makes it a push mission. Each turn draws `offers`
  of them from `rng_world`: one push mission first whenever one is in reach,
  the rest from everything eligible. A push mission is eligible while its
  theatre is still at or past the front line and less than `push_reach`
  screens beyond it; everything else always is. Taking one forfeits the rest.
- **The front line** (`front_line` in the save) is the first hostile screen:
  everything with a lower id is held, and pays `stipend_per_screen` a sortie.
  Winning a push mission moves it to the screen past the theatre. Reaching
  `victory_front_line` wins the map; the missions keep coming after that.
- **`replacement_price`** is charged when a sortie loses its chopper
  (destroyed, aborted, or abandoned by ejecting). Funds never go below zero.
- **`crates`** are bought from the briefing; **`upgrade_prices`** are levels
  1-3 of each chopper upgrade (what each level does is the vehicle's,
  `game/vehicle.c`).
- **`pilot_survival`**: a pilot the sortie killed walks away with this chance,
  `per_sortie` percent for each sortie he'd flown before, up to `max`. It is
  rolled after the flight, never read in it (I-1).
- **Losing**: no living pilot and less than `recruit_price` in the purse, or
  every base destroyed (Phase 8).

### More maps: the arc (Phase 9)

A campaign can run across several maps. The root of `campaign.json` describes
map 1 (give it a `"title"`, shown at COMMAND); `"expansions"` lists the maps
after it, in the order they open:

```json
"expansions": [
  { "map": "map2", "title": "The Hollows", "after_wins": 6, "price": 300,
    "front_line": 41, "victory_front_line": 50,
    "enemy": { ... min_front_line 41 ... },
    "buildings": [ { "slot": 1, "tag": "kettle-hangar", "function": "base", "name": "Kettle Base" }, ... ],
    "pool": [ { "mission": 201, "theatre": 41, "push": true, "reward": 80 }, ... ] }
]
```

- **`map`** names a `maps/*.json` file by its `"name"`. **`after_wins`** is how
  many missions the campaign must have won (in all, on any map) before **X** at
  COMMAND opens it, for **`price`**. Each later map must ask for at least as
  many wins as the one before it.
- **`front_line`** is where its front starts, **`victory_front_line`** where
  winning it is. Winning a map that isn't the last says so in the ledger and
  carries on; winning the **last** map wins the war.
- **`buildings`** on a later map are not slots in C: each one names a map
  placement by **`tag`** (a data kind, usually a `structure`). One of them must
  be a `base`: a sortie takes off from the first standing base, at its pad's
  `takeoff` spot. Destroyed buildings stay down between sorties (the enemy's
  turn may rebuild them), exactly like map 1's.
- **`pool`** is the map's own missions (a mission id can be in only one map's
  pool); **`enemy`** (optional) overrides the root's enemy settings for this
  map. Set its `min_front_line` past the map's first base, or the enemy can
  push the front off the west end of the map.
- **Offers** come from the newest open map, plus a defence or recapture for
  each threatened or fallen base on the older ones: the old maps still need
  holding. The enemy takes its turn on every open map. The campaign is lost when
  every base on every map is down.
- Everything here is campaign-only: no golden reads it.

### The endless war: `endless.json` (Phase 10)

Once the last map is won, **X** at COMMAND keeps going: it generates a
**theatre** east of everything (screens 80 on), for a price, and the war carries
on there. Win the theatre (push its front to its last screen) and X opens the
next one, one screen longer, better defended, worse weather. There is no end.

A theatre is built by `game/procgen.c` from one `rng_world` draw (the seed) and
the depth, and emits *exactly* what a hand-authored expansion is: a map file in
the `maps/` format, an `expansions` entry for `campaign.json` and its missions
in the `operations/` format. They go through the same loaders, the same terrain
model and the same checks. `--procgen-map SEED DEPTH` prints the map; dropped in
`maps/` as a file it loads like any other (`tests/procgen.sh` does). The whole
text is then **frozen into the save** (`"endless": { "depth", "theatre" }`), so
a later change to the generator or to this file never moves a theatre someone is
already fighting in. Only one theatre is open at a time: the next replaces it.

`endless.json` holds every knob and every word:

- **`first_screen`**: where theatres start. The 13 screens from one before it
  must be free in the world (the game refuses to start otherwise).
- **`screens`** `{first, per_depth, max}` (max 12), **`open_price`**
  `{first, per_depth}`, **`rewards`** `{push, hq, defend, per_depth}`,
  **`fire_cadence`** and **`guards`** `{first, per_depth, max}`: the escalation,
  all linear in the depth. **`sams_from_depth`** / **`helis_from_depth`**: when
  missile sites and enemy helicopters join the guard roster.
- **`weather`**: per-screen percent chances of wind, fog and a dark sky at
  depth 1, `per_depth` more each, capped at `max`; `max_wind` caps the drift.
  The home screen is always clear.
- **`enemy`** and **`enemy_per_depth`**: the theatre's enemy turn, as in
  `campaign.json` (`min_front_line` is set by the generator).
- **`names`**: theatres, bases, and place names by terrain (`flats`, `hills`,
  `lakes`, `ridges`). No digits, at least two bases.
- **`text`**: per mission kind (`flak`, `sam`, `halftrack`, `mast`, `fueldump`,
  `hq`, `defend`, `recapture`): `title`, `verb`, a list of `briefings`, and the
  debriefs `won`, `failed`, `killed` (plus `lost` for a defence, `elsewhere`
  for a recapture). Placeholders: `{place} {base} {miles} {theatre}`, and
  `{PLACE} {BASE}` in capitals. Debriefs are wrapped at 33 columns and must fit
  five lines with the longest names, which the loader checks.

Generated terrain is checked over 1000 seeds by `--procgen-selftest`
(`tests/procgen.sh`): reachable both ways, sky to fly in, a landable pad at each
base, a building slot on every screen, every placement on level dry ground, and
every theatre the same bytes twice (its digest is in `tests/procgen.expected`;
a changed digest means every seed now makes a different map). No golden reads
`endless.json` and no recording hashes it.

### The living world (Phase 8)

```json
  "buildings": [ { "slot": 1, "screen": 3, "function": "base", "name": "Ocale Base" }, ... ],
  "craters": { "persist": true, "min_radius": 6, "max_per_map": 120, "smooth_per_turn": 1 },
  "enemy": { "repair_chance": 30, "repairs_per_turn": 1, "reinforce_chance": 20,
             "max_reinforcements": 6, "raid_size": 3, "attack_base": 2,
             "attack_per_reinforcement": 3, "attack_per_radar": 4, "attack_max": 60,
             "min_front_line": 1 },
  "build_prices": { "emplacement": 150, "repair": 100, "recapture": 200 },
  "pool": [ { "mission": 2, ..., "needs": [1], "defends": 3 },
            { "mission": 101, "theatre": 3, "push": false, "reward": 0, "recaptures": 3 } ]
```

- **`buildings`**: one entry per building slot, in slot order (the slots and
  where they are drawn are still the original's, in `game/chopper2.c`). The
  `function` is what the slot does in a campaign:
  `base` (a friendly base: while it stands its pad rearms and repairs; lose it
  and that pad rearms nobody, sorties take off from another base, and a
  recapture is offered), `emplacement` (a friendly gun that shoots at enemy
  helicopters on its screen), `radar` (enemy-held: each one raises the odds of
  a counterattack; behind the front line and standing: COMMAND sees the
  enemy's strength and its odds), `factory` (enemy-held: masses
  reinforcements) or `target` (just something to blow up). `name` is optional;
  screens call the others "the radar on screen 8".
  Destroyed buildings stay destroyed (the save's `buildings`) until the enemy
  rebuilds one it holds, a base is retaken, or the player rebuilds a friendly
  gun or radar at COMMAND (B).
- **`craters`** (I-7): what of a sortie's craters the campaign keeps. Never
  below `min_radius` (the severity threshold), never one wholly inside
  another, at most `max_per_map` (the oldest go first); every enemy turn each
  shrinks by `smooth_per_turn` and the ones under the threshold close up. A
  rebuilt site is cleared of craters. **`"persist": false` switches the whole
  layer off**: nothing is kept, nothing is drawn back, and the craters already
  in a save are left exactly as they are, so switching it on again finds them.
- **`enemy`**: its turn, after every settled sortie, in this order. A base
  that was threatened and not defended falls. It rebuilds what it holds
  (`repair_chance` percent per destroyed building, at most `repairs_per_turn`;
  never a base or a gun). Each factory it holds adds a reinforcement with
  `reinforce_chance` percent, up to `max_reinforcements`. Then it may
  counterattack: `attack_base` + `attack_per_reinforcement` per reinforcement +
  `attack_per_radar` per radar it holds, at most `attack_max` percent. A
  counterattack pushes the front line back a screen (never west of
  `min_front_line`), spends the reinforcements, and threatens the intact base
  nearest the line (one at a time). In flight, up to `raid_size` of the
  massed reinforcements meet the sortie on the first screen past the front
  line; the ones shot down are gone.
- **`build_prices`**: a new emplacement in a free terrain slot on a friendly
  screen (the terrain model's slots, `game/terrain_model.h`), repairing a gun
  or rebuilding a radar, and retaking a base (paid when the recapture is won,
  as much of it as the purse holds).
- **`pool`** entries take three optional keys. `needs`: building slots that
  must be standing for it to be offered (a raid on a radar that is already
  rubble isn't). `defends`: winning it lifts the threat on that base, and while
  the base is threatened one such mission is always on offer. `recaptures`:
  offered only while that base is destroyed (and then always); winning it
  retakes the base. `on_demand: true` makes a defending mission appear only
  when its base is threatened (recaptures always are on demand).

The game refuses to start on rules naming a mission or a screen that doesn't
exist, or on any unknown key. `--campaign-sim` plays whole campaigns on paper
against the file (`tests/campaign.sh`): perfect, hopeless, coin-flipping and
steady commanders, a base taken and retaken, one defended, and a 50-turn soak
with nobody flying. Recordings don't hash it, so a play session recorded
against other rules may not replay; goldens never read it.

## `operations/<nnn>-<slug>.json` — the campaign's own missions

Missions in exactly the `missions/` format that only the campaign offers:
the recaptures of Ocale (101) and NorthCape (102) and the defence of
NorthCape (103), and all of the Hollows' missions (201-215: the push up the
strip to Cinder HQ, the Gullet, a rescue in the cave, and the defences and
recaptures of Kettle and Dry Lake). A later map's missions name its targets by
placement tag (`placed_dead`), not building slot. A recapture is the `base_recapture` verb: clear the guard,
land on the fallen base's pad, pay. Its outcome is judged on the screen the
sortie ended on (`"screen": 3`), and the fallen base doesn't void it the way
losing a base in flight does. Ids must not clash with `missions/`. SELECT
MISSION never sees them, so no golden reads them and no recording hashes
them: like `campaign.json`, editing them can stop an old play session from
promoting.

## `maps/*.json` — the world

`map1.json` is the original strip; every other file in `maps/` is another map
(Phase 9), loaded in name order and merged into one world. Each file has a
`"name"` (unique), and screen ids are unique across the whole world: map 2
uses 40-49, 60-61 and 70. A map's links, branches and warps stay inside it,
and flying off an open end never runs on into another map's screens. Only
`map1.json` is replay input (the goldens hash it); later maps aren't, so
editing them never breaks a recording.

**Adding a map**, with no C: write `maps/<name>.json` (screens, links, pads with
a `takeoff`, tagged placements for its buildings), its missions in
`operations/`, and an `expansions` entry in `campaign.json` (above). Then
`make test`: `tests/terrain.sh` adds its screens to the snapshot and model
files (regenerate them, below), and the campaign sim plays the new map alone
and as part of the arc.

```json
{
  "name": "map1",
  "screens": [
    { "id": 3, "west": 2, "east": 4, "ops": [
        ["setcolor", 1],
        ["moveto", 0, 140],
        ["lineto", 320, 140],
        ["floodfill", 1, 199, 1]
    ] }
  ]
}
```

Each screen has:

- **`id`**: the screen number the game uses (`onscreen`), unique in the world.
- **`west` / `east`**: the screen you reach by leaving the left / right edge:
  any screen of the same map (not the screen itself), or `id-1` / `id+1` for
  an open end.
- **`west_below` / `east_below`** (optional, Phase 9): `{"y": 118, "to": 60}`.
  Leave that edge with the pilot at or below `y` and you come out on `to`
  instead: the low road. The Fork (42) and Dry Lake (46) use it for the Gullet.
  Draw the terrain so the two roads are really separated at that height.
- **`warps`** (optional): up to 8 `{"left", "right", "top", "bottom", "to",
  "x", "y"}` boxes. The chopper (never a pilot on foot) entering one comes out
  on screen `to`, hovering at (x, y). The Cave Mouth (48) warps into the cave
  (70), which you leave by its ordinary west and east links.
- **`weather`** (optional): `{"wind": -12, "fog": true, "dark": true}`. `wind`
  is hundredths of a pixel per tick added to the chopper's x while it isn't
  landed (-100..100; negative blows west). `fog` turns on the fog layer for
  that screen (presentation only: it never touches collision or a digest).
  `dark` gives the screen a black sky.
- **`ops`**: terrain draw ops, run in order when the screen is entered.
- **`water`** (optional): splash zones, a list of polygons, each a list of
  `[x, y]` points (at least 3). The chopper splashes when it hits the ground
  with its position strictly inside one (a point on an edge is out).
- **`pads`** (optional): landing pads, a list of
  `{"left": l, "right": r, "top": t, "bottom": b}` rearm zones. Landed on
  (or walked to), with the pilot strictly inside, the chopper rearms. `top` and
  `bottom` are optional; a missing side is unbounded. A later map's base pads
  also carry `"takeoff": [x, y]`, where a sortie from that base puts the
  chopper (on the pad, sitting on the ground: `tests/terrain.sh` checks it).
- **`entities`** (optional): enemies placed on the screen, a list of
  `{"kind": "flak", "x": 205}`. `kind` is a file in `entities/` (below); a
  data kind or `"heli"`, never the other legacy kinds. `x` is the left edge of
  the sprite; `y` (optional) is the row its base sits on, and defaults to the
  ground under its middle. Each one spawns the first time the player reaches
  the screen in a mission and doesn't come back that mission once destroyed.
  A screen holds at most 12 live entities (`ENT_SCREEN_BUDGET`), and
  placements always leave 8 of the pool's 32 slots for paratroopers; a
  placement past either limit just doesn't appear. A placement may carry a
  `"tag"` (1-23 letters, unique in the world) for missions (`placed_dead`)
  and the campaign (a later map's buildings) to name it by.

```json
{ "id": 15, "west": 14, "east": 16,
  "pads": [{ "left": 50, "right": 105 }],
  "water": [[[170, 120], [32767, 120], [32767, 300], [170, 300]]],
  "ops": [ ... ] }
```

The water and pads in `map1.json` are the original game's hardcoded rules,
moved over exactly: the water polygons are open-ended rectangles (±32767 marks
an unbounded side), not the outline of the drawn water. That is why screen 9
splashes over the dry land east of x 300, as it always did. Pad coordinates are
the pilot's position (`man.x`, `man.y`), which is the chopper's x + 7 while
he's aboard.

Everything else about a screen (ground height, where a chopper can land, where
something could be built) is derived from the drawn terrain at startup; see
`game/terrain_model.h`. Nothing to author.

Ids missing from the file draw an empty screen and link to `id±1`, which is
what flying off either end of the strip has always done.

### Ops

The vocabulary is exactly what the original `DrawGroundN()` functions used.
Coordinates are 320×200 pixels; colors are CGA 0–3.

| op | arguments | notes |
|---|---|---|
| `setcolor` | color | line and text color |
| `moveto` | x, y | move the pen |
| `lineto` | x, y | line from the pen, pen moves |
| `line` | x1, y1, x2, y2 | pen doesn't move |
| `floodfill` | x, y, border | fills with the current fill style, up to `border` color |
| `setfillstyle` | pattern, color | pattern 1 = solid, 3 = slashes (water) |
| `setlinestyle` | style, pattern, thickness | does nothing (the engine draws solid lines); kept so transcriptions stay literal |
| `settextstyle` | font, direction, size | size 0 = BIOS font; 4, 5, 6, 10 = stroked fonts |
| `outtextxy` | x, y, "text" | ASCII only |

Things that will bite you:

- **Ops share graphics state with everything else.** Nothing is reset between
  screens except what `Doscreen()` does first (clear the screen, fill style
  solid color 1, font size 0). Whatever color, fill style or pen position your
  ops leave behind is what the building and HUD drawing after them gets. Set
  what you need; don't assume.
- **Anything drawn is solid** (AGENTS.md fact 1). Text in a map is terrain:
  the chopper collides with it. Keep it out of row 1 (y 0–7), which the HUD
  uses, and below the flight ceiling (y 15).
- **Flood-fill seeds are order- and position-sensitive.** A seed inside an
  already-filled area, or a gap in the outline, floods the wrong region.

### Checking a change

```bash
make test
```

`tests/missions.sh` runs every mission against a verbatim copy of the C it
replaced (`tests/legacy/missions_legacy.h`) and against
`tests/missions.expected`, loads one extra mission file, and checks that broken
mission content is refused. After a deliberate content change regenerate it
(`./bin/chopper258 --mission-selftest > tests/missions.expected`): the checks
against the old code still have to pass for missions 1-20, so changing what
one of them *does* means changing the oracle too, on purpose, in its own commit.

`tests/world.sh` runs the world selftest on map 2 (the branch at the Fork,
the cave warp, wind and fog, tags, the halftrack and the hangar) against
`tests/world.expected`, and checks that broken maps, operations and expansions
are refused at startup.

`tests/entities.sh` runs the entity selftest (the flak gun on screen 12, three
helicopters at once, the pool, the arbiter) against `tests/entities.expected`,
and checks that broken entity content is refused at startup.

`tests/terrain.sh` draws every screen and compares it against
`tests/terrain.expected`, then compares the derived terrain model (heights,
landing sites, emplacement slots) against `tests/terrain_model.expected` and
checks the water and pads against the original rules. Regenerate the model
file the same way after a deliberate change
(`./bin/chopper258 --dump-terrain-model > tests/terrain_model.expected`). If you changed terrain deliberately, regenerate it
(`./bin/chopper258 --dump-terrain > tests/terrain.expected`) and say why in
the commit. A recording made against one map file fails up front when replayed
against another (the harness stores the map's hash in the `.rec`), so editing
a screen the goldens fly over means re-recording them.
