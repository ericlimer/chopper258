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
  Today: `emplacement` (static, shoots up at the pilot). `legacy` belongs to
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

A new enemy that behaves like an existing one is a new file and a placement:
no C. A new behaviour is one AI function plus one `ai_registry` row.

The entity files are replay input, like the map: a recording stores a hash of
both, and replaying it against edited content fails up front.

## `maps/map1.json` — the strip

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

- **`id`**: the screen number the game uses (`onscreen`). Ids are still world
  positions: several formulas turn the screen number into an absolute x. So a
  screen's neighbours must be `id-1` and `id+1` until Phase 9 gives screens a
  world position.
- **`west` / `east`**: the screen you reach by leaving the left / right edge.
  The loader rejects anything except `id-1` / `id+1` for now.
- **`ops`**: terrain draw ops, run in order when the screen is entered.
- **`water`** (optional): splash zones, a list of polygons, each a list of
  `[x, y]` points (at least 3). The chopper splashes when it hits the ground
  with its position strictly inside one (a point on an edge is out).
- **`pads`** (optional): landing pads, a list of
  `{"left": l, "right": r, "top": t, "bottom": b}` rearm zones. Landed on
  (or walked to), with the pilot strictly inside, the chopper rearms. `top` and
  `bottom` are optional; a missing side is unbounded.
- **`entities`** (optional): enemies placed on the screen, a list of
  `{"kind": "flak", "x": 205}`. `kind` is a file in `entities/` (below); a
  data kind or `"heli"`, never the other legacy kinds. `x` is the left edge of
  the sprite; `y` (optional) is the row its base sits on, and defaults to the
  ground under its middle. Each one spawns the first time the player reaches
  the screen in a mission and doesn't come back that mission once destroyed.
  A screen holds at most 12 live entities (`ENT_SCREEN_BUDGET`), and
  placements always leave 8 of the pool's 32 slots for paratroopers; a
  placement past either limit just doesn't appear.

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
