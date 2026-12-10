# Scripting API (Luau)

Games are written in [Luau](https://luau.org), the typed Lua dialect Roblox uses. All of Luau's
standard library (`math`, `string`, `table`, ...) is available, plus the Lumen2D API below.

Bindings are implemented in `src/core/api/` (one file per library: `World.cpp`, `Color.cpp`, ...). Their types and short docs live in
`src/editor/resources/api/lumen.d.luau`, which drives Studio's autocomplete, hover tooltips and
call tips. Keep all three in sync.

**Types for VS Code:** new projects include `types/lumen.d.luau` and a `.vscode/settings.json`,
so the [luau-lsp](https://marketplace.visualstudio.com/items?itemName=JohnnyMorganz.luau-lsp)
extension autocompletes and type-checks the API too.

## Type checking

Studio type-checks scripts as you type (Luau's own checker, the same one luau-lsp and Roblox
use): errors get a red squiggle, warnings such as unused variables a yellow one, and hovering
shows the message. The default mode is set in **File > Settings > Type Checking**
(nonstrict unless you change it). A script can choose its own mode with a comment on its
first line:

| Comment | Checks |
|---|---|
| `--!nocheck` | Nothing (syntax errors and lint warnings only) |
| `--!nonstrict` | Mistakes that are certainly wrong: misspelled API names (`world.spwn`), wrong argument types, missing module members, values that don't match their annotation |
| `--!strict` | Everything, including possible `nil` values and unannotated parameters |

Luau's `const` works too: `const SPEED = 200` can't be reassigned.

## How scripts run

- When the game starts, the **main script** from `project.lumen` runs once, by default
  `scripts/main.luau`.
- Work that should happen every frame goes in `game.onUpdate(function(dt) ... end)`.
- Each script has its **own global variables**. Use `require` to share code.
- The main script, every `onUpdate` call and every task run as **coroutines**, so they can all
  call `task.wait()`. (A module's top level, run by `require`, can't.)
- A script call that runs longer than **3 seconds** without waiting is stopped, so an accidental
  infinite loop won't freeze the editor. Time spent in `task.wait` doesn't count. If a task
  started with `task.spawn` hangs, the code that spawned it is stopped too.
- If an `onUpdate` function errors, the error goes to Output and that handler is disconnected.
  Other handlers keep running.
- Errors show a stack traceback. In Studio, click `scripts/main.luau:12` in Output to jump to
  that line.

## Coordinates

- Units are pixels at zoom 1. **x** grows to the right and **y** grows **down**.
- An entity's `x, y` is its **top-left** corner. Rotation is around its centre.
- The camera position is the world point shown at the top-left of the screen.

---

## Globals

| Function | Description |
|---|---|
| `print(...)` | Writes to Output (white). Tables are shown with their contents (see below) |
| `warn(...)` | Writes to Output (orange). Same formatting as `print` |
| `require(path)` | Runs a module once and returns its result. `path` is relative to the project folder and the extension is optional: `require("scripts/utils")` |

`print` shows tables with their contents instead of `table: 0x...`. Keys are sorted, long or
nested tables are split over several lines, and a table that contains itself prints `<cycle>`.
Up to 4 levels and 50 entries are shown per table:

```lua
print({x = 1, y = 2})               --> {x = 1, y = 2}
print({"sword", "shield"}, 3)       --> {"sword", "shield"}	3
print({hp = 10, pos = {x = 5}})     --> {hp = 10, pos = {x = 5}}
```

## `world`: entities and camera

| Function | Description |
|---|---|
| `world.spawn(props?) -> Entity` | Creates an entity. `props` is an optional table of properties (below) |
| `world.find(name) -> Entity?` | First entity with this name, or `nil` |
| `world.all() -> {Entity}` | Every entity, in spawn order |
| `world.destroy(entity)` | Removes an entity and its children (same as `entity:destroy()`) |
| `world.clear()` | Removes all entities and resets camera and zoom |
| `world.setCamera(x, y)` / `world.getCamera() -> x, y` | Camera position |
| `world.setZoom(z)` | 1 = normal, 2 = twice as big |
| `world.setBackground(color)` | Background colour (a string or a `Color`) |
| `world.query(x, y, w?, h?) -> {Entity}` | Entities overlapping the rectangle, or under the point `(x, y)` if `w`/`h` are left out. Topmost first. Rotation counts |
| `world.setGravity(x, y)` / `world.getGravity() -> x, y` | Gravity for physics bodies, in pixels/s². Default `(0, 0)`; `world.setGravity(0, 900)` suits a platformer |
| `world.raycast(fromX, fromY, toX, toY, options?) -> RaycastHit?` | The first physics body on the line, or `nil`. See [Raycasts](#raycasts) |
| `world.raycastAll(fromX, fromY, toX, toY, options?) -> {RaycastHit}` | Every body on the line, nearest first |
| `world.setFallenHeight(y?)` / `world.getFallenHeight() -> number?` | Physics and anchored bodies whose top goes below `y` are destroyed (with their children) after each step: clean-up for things that fell out of the level. `nil` turns it off. Starts at the project's **Destroy fallen entities** / **Fallen destroy height** setting (off by default); `world.clear()` keeps it |
| `world.findTagged(tag) -> {Entity}` | Every entity with this tag, in spawn order. See [Tags](#tags) |
| `world.findFirstTagged(tag) -> Entity?` | The first entity with this tag, or `nil` |
| `world.burst(options) -> number` | A burst of particles at `options.x`, `options.y`. See [Particles](#particles) |
| `world.loadScene(path) -> {Entity}` | Spawns every entity of a `.scene` file made in Studio's scene editor, e.g. `world.loadScene("scenes/level.scene")`, and returns them. Find one with `world.find("Name")` |

A project can also load a scene automatically before the main script runs: set **Start scene**
in the project's properties (or `"scene"` in `project.lumen`).

## `Entity`

Read and write properties directly: `player.x += 5`.

| Property | Type | Default | |
|---|---|---|---|
| `name` | string | `"Entity"` | |
| `x`, `y` | number | `0` | top-left position |
| `w`, `h` | number | `32` | size |
| `rotation` | number | `0` | degrees, clockwise |
| `color` | string | `"#4fc3f7"` | set it to `"#rrggbb"`, `"#aarrggbb"`, a name like `"red"`, or a `Color`. Reads back as a hex string |
| `image` | string | `""` | image path relative to the project, e.g. `"assets/hero.png"`. Drawn instead of the colour |
| `text` | string | `""` | label drawn in the box (see Text below) |
| `font` | string | `""` | `""` = default font, a font name like `"Georgia"`, or a font file in the project like `"assets/pixel.ttf"` |
| `textSize` | number | `14` | in pixels (zooms with the camera) |
| `textColor` | string | `"#ffffff"` | same forms as `color` |
| `bold`, `italic`, `underline` | boolean | `false` | |
| `textScaled` | boolean | `false` | make the text as big as fits the box (ignores `textSize`) |
| `textWrap` | boolean | `true` | break long lines at the box's width |
| `textXAlign` | EnumItem | `Enum.XAlignment.Center` | `Enum.XAlignment.Left`, `Center` or `Right` (the name as a string, like `"left"`, also works) |
| `textYAlign` | EnumItem | `Enum.YAlignment.Center` | `Enum.YAlignment.Top`, `Center` or `Bottom` (or `"top"` etc.) |
| `visible` | boolean | `true` | |
| `screenSpace` | boolean | `false` | fixed to the screen (HUD): see below |
| `z` | integer | `0` | draw order: higher is drawn on top |
| `id` | integer | | read-only, unique |
| `alive` | boolean | | read-only, `false` after it's destroyed |
| `solid` | boolean | `false` | physics bodies can't move through it: walls, floors, platforms |
| `physics` | boolean | `false` | the engine moves it every frame (see Collisions and physics) |
| `vx`, `vy` | number | `0` | velocity in pixels per second (`vy` positive = down) |
| `gravityScale` | number | `1` | multiplies world gravity: `0` floats, `2` falls twice as fast |
| `mass` | number | `1` | how heavy a physics body is (> 0). Bodies push each other in proportion |
| `friction` | number | `1` | `0` ice, `1` normal, `2` sticky |
| `bounciness` | number | `0` | `0` thud, `0.8` bouncy ball, `1` bounces back as high |
| `angularVelocity` | number | `0` | spin in degrees per second, clockwise |
| `lockRotation` | boolean | `false` | physics never rotates it (players) |
| `shape` | EnumItem | `Enum.Shape.Box` | `Box`, `Circle` or `Polygon` (or `"circle"` etc.): the outline for drawing, touching and physics |
| `points` | `{ {number} }` | none | polygon corners as fractions of the box: `{ {0.5, 0}, {1, 1}, {0, 1} }` is a triangle. 3 to 8 points |
| `oneWay` | boolean | `false` | solid only from above: bodies jump up through it and land on it |
| `sensor` | boolean | `false` | detects (`onTouch`, `world.query`) but never blocks anything |
| `textSelectable` | boolean | `false` | the player can select and copy the text with the mouse |
| `anchored` | boolean | `false` | never moved by gravity or collisions, only by its own velocity: moving platforms |
| `onGround` | boolean | | read-only, `true` while a physics body stands on something solid |
| `parent` | Entity? | `nil` | the entity it belongs to. Set it to group things; `nil` makes it top level. Making an entity a child of its own descendant is an error |
| `folder` | boolean | `false` | a folder only holds children: it isn't drawn, has no physics and `world.query` skips it |
| `className` | string | `"Entity"` | `"Entity"`, `"Folder"` or `"Sensor"`. Set it in `world.spawn({ className = "Sensor" })`; read-only after (it's `folder` / `sensor` underneath) |
| `tags` | {string} | `{}` | labels like `{ "enemy", "flying" }`. Reading gives a copy; assign a new list to replace them. See [Tags](#tags) |

| Method | |
|---|---|
| `entity:destroy()` | Removes it and all its children. Reading most properties afterwards is an error; check `entity.alive` |
| `entity:getChildren() -> {Entity}` | Its direct children, in spawn order |
| `entity:getDescendants() -> {Entity}` | Its children, their children, and so on |
| `entity:findChild(name, recursive?) -> Entity?` | First child with this name (`recursive = true` searches all descendants) |
| `entity:overlaps(other) -> boolean` | `true` if the two boxes overlap (rotation counts; boxes that only touch edges don't) |
| `entity:overlapping() -> {Entity}` | Every entity overlapping this one, topmost first |
| `entity:onTouch(fn)` | Calls `fn(other)` when another entity starts touching or overlapping this one |
| `entity:onTouchEnd(fn)` | Calls `fn(other)` when it stops (not when `other` was destroyed) |

`typeof(entity) == "Entity"`, and two references to the same entity are `==`.

### Screen space (HUD)

Set `screenSpace = true` to pin an entity to the window, like a score counter or a health bar.
Its `x`/`y` are then window pixels from the top-left, and camera movement, zoom and
`camera.shake` don't move it. Screen-space entities are drawn on top of the world (ordered by
`z` among themselves) and aren't part of physics.

```lua
local hud = world.spawn({ x = 12, y = 12, w = 180, h = 30, color = "#99000000",
    text = "Coins 0", screenSpace = true })
```

To click one, compare it with `input.mouseScreenPosition()` rather than `input.mousePosition()`.

### Text

Any entity can show text in its box. Give it a transparent `color` for a plain label:

```lua
local title = world.spawn({ x = 40, y = 30, w = 400, h = 60, color = "#00000000",
    text = "LEVEL 1", font = "assets/pixel.ttf", textScaled = true, textColor = "#ffcc00" })
local score = world.spawn({ x = 40, y = 100, w = 300, h = 24, color = "#00000000",
    text = "Score 0", textSize = 18, bold = true, textXAlign = Enum.XAlignment.Left })
score.text = "Score 10"
```

Font files (`.ttf`, `.otf`) go anywhere in the project and are exported with the game. An
installed font name only works on computers that have that font. If a font can't be found,
the default font is used.

`textSelectable = true` lets the player select the text like in a document: drag across it,
double-click a word, Shift+click to extend, Ctrl+A for all of it, Ctrl+C to copy. The mouse
shows a text cursor over it. Clicks still reach the game (`input.isMouseDown` etc.).
Good for codes, chat logs, error messages and seeds the player might want to paste.

### Children and folders

Any entity can have children. Positions are always in world space: a child doesn't follow its
parent around at run time (in Studio's scene editor, moving, rotating, copying or deleting a
parent takes its children along). Grouping is for organising and finding things, and destroying a
parent destroys everything in it.

```lua
local coins = world.spawn({ name = "Coins", folder = true })
for i = 1, 5 do
    world.spawn({ name = "Coin", x = i * 64, y = 200, w = 16, h = 16, parent = coins })
end
print(#coins:getChildren())            -- 5
local level = world.find("Level 1")    -- a folder made in the scene editor
for _, e in level:getDescendants() do e.visible = false end
```

### Collisions and physics

Physics runs on [Box2D](https://box2d.org): bodies tumble, stack, bounce and can be joined
together. Two switches cover most games:

- `solid = true` for walls, floors and platforms. Physics never moves them (unless they're also
  `physics`).
- `physics = true` for things the engine moves. Every frame, after your `game.onUpdate`
  functions, it applies gravity and forces, moves and rotates the body and resolves
  collisions, then writes `x`, `y`, `rotation`, `vx`, `vy`, `angularVelocity` and `onGround`
  back. Set any of them from a script and physics carries on from there.

Two physics bodies collide when either of them is `solid`; physics bodies that are neither
solid pass through each other (but still land on solid things). Collisions use the real,
rotated box: a tilted crate lands on its corner and tips over.

| To get | Set |
|---|---|
| a player that stays upright | `lockRotation = true` |
| a player that doesn't stick to walls | `friction = 0` (holding a direction into a wall otherwise grips it). Players set `vx` every frame, so they still stop instantly |
| something heavy that's hard to push | `mass = 6` (default 1) |
| ice / sticky ground | `friction = 0` / `friction = 2` |
| a bouncy ball, a trampoline | `bounciness = 0.8`; a pad with `bounciness` above 1 launches things |
| a moving platform or lift | `solid = true, anchored = true` and a velocity (below) |
| something spinning | `angularVelocity = 180` (degrees per second, clockwise) |

`anchored = true` makes a body that gravity and collisions can't move: it moves only by its
own `vx`/`vy`/`angularVelocity` and pushes physics bodies out of the way. Bodies standing on
an anchored platform ride along: their `vx` is measured relative to it, so a player script
that sets `vx = 0` when no key is held stays put on a moving platform.

```lua
local lift = world.spawn({ x = 400, y = 400, w = 100, h = 16, solid = true, anchored = true, vy = -60 })
game.onUpdate(function()
    if lift.y < 200 then lift.vy = 60 elseif lift.y > 400 then lift.vy = -60 end
end)
```

A platformer:

```lua
world.setGravity(0, 900)
world.spawn({ name = "Floor", x = 0, y = 400, w = 800, h = 40, solid = true })
local player = world.spawn({ name = "Player", x = 100, y = 100, physics = true, lockRotation = true, friction = 0 })

game.onUpdate(function(dt)
    player.vx = 0
    if input.isKeyDown("Left") then player.vx = -200 end
    if input.isKeyDown("Right") then player.vx = 200 end
    if input.isKeyDown("Space") and player.onGround then
        -- math.min: never slow down a bigger launch (a bounce pad, a spring)
        player.vy = math.min(player.vy, -450)
    end
end)

player:onTouch(function(other)
    if other.name == "Coin" then other:destroy() end
end)
```

#### Forces and collisions

| Method | |
|---|---|
| `entity:applyImpulse(ix, iy, x?, y?)` | An instant kick: the velocity changes by impulse / mass. `e:applyImpulse(0, -400 * e.mass)` launches it upwards at 400 px/s. Give a point `(x, y)` off the centre to spin it too |
| `entity:applyForce(fx, fy, x?, y?)` | A push for this frame; call it every frame for a steady push (wind, thrusters). `e:applyForce(0, -900 * e.mass)` cancels gravity of 900 |
| `entity:applyTorque(t)` | A twist for this frame (clockwise if positive). Needs big numbers (it grows with mass and size squared); setting `angularVelocity` is often easier |
| `entity:onCollide(fn)` | Calls `fn(other, info)` when a physics collision hits it. `info.speed` is how fast they hit (pixels/second), `info.normalX`/`normalY` point away from `other`, `info.x`/`y` is the contact point. Light touches (under 40 px/s) are skipped; use `onTouch` for those |
| `sensor:onSensorEnter(fn)` / `sensor:onSensorExit(fn)` | Sensors only: calls `fn(other)` when a body (an entity with `solid`, `physics` or `anchored`) starts / stops overlapping it. See [Sensors](#sensors) |

```lua
crate:onCollide(function(other, info)
    if info.speed > 500 then camera.shake(4, 0.2) end
end)
```

`onTouch`/`onTouchEnd`, `overlaps`, `overlapping` and `world.query` work on every entity,
physics or not (coins, triggers, decorations), using the rotated box. Touch events also fire
for entities that only touch edges (a body standing on the floor touches it).

Set all of these in the scene editor too: the **Physics** group in Properties.

#### Shapes, one-way platforms and sensors

Entities are boxes unless you give them a `shape`:

```lua
-- A ball: the circle fits the smaller side of the box.
world.spawn({ x = 100, y = 0, w = 40, h = 40, physics = true, solid = true, shape = Enum.Shape.Circle, bounciness = 0.6 })
-- A ramp: a polygon, its corners as fractions of the box (0,0 = top-left, 1,1 = bottom-right).
world.spawn({ x = 300, y = 300, w = 200, h = 100, solid = true, shape = "polygon",
    points = { {0, 1}, {1, 0}, {1, 1} } })
```

Polygons take 3 to 8 points and use their convex hull (Box2D's limit); for a concave shape,
use several entities. Shapes are drawn (images are clipped to them), touched (`onTouch`,
`overlaps`, `world.query`) and simulated exactly. In the scene editor: **Physics → Shape**
and **Polygon points** (`0.5,0  1,1  0,1`).

`oneWay = true` makes a platform you can jump up through and land on, like in most
platformers. "Up" turns with the entity's rotation. A body only lands on it if it was above
the platform's top when it arrived, so falling into it sideways passes through too.
To drop down through one, briefly move the player below its top (or turn `oneWay` off).

#### Sensors

A **Sensor** (`world.spawn({ className = "Sensor" })`, or `sensor = true`; in the scene
editor: Add > Sensor) is an entity that never blocks or pushes anything but still notices what
passes through it: checkpoints, pickups, water, kill zones. A sensor can also be a physics body
(a falling pickup that passes through the floor... usually you want `anchored` or nothing instead).

The cheap way to use one is `onSensorEnter` / `onSensorExit`: Box2D works out what entered, so a
level full of coins and trigger zones costs next to nothing while nothing moves. They only notice
bodies (entities with `solid`, `physics` or `anchored`), not other sensors.

```lua
for _, coin in world.findTagged("coin") do
    coin:onSensorEnter(function(other)
        if other.name == "Player" then
            coin:burst({ color = "gold", count = 16 })
            coin:destroy()
        end
    end)
end
```

`onTouch` / `onTouchEnd` and `world.query` work with sensors too and see every entity (bodies or
not), but they check overlaps every frame, so use them for a handful of things.

#### Raycasts

`world.raycast(fromX, fromY, toX, toY, options?)` follows a line and returns the first physics
body it hits (an entity with `solid`, `physics` or `anchored`), or `nil`:

| Field | |
|---|---|
| `entity` | what it hit |
| `x`, `y` | where, in world pixels |
| `normalX`, `normalY` | the surface's direction there (unit vector): `0, -1` on top of a floor |
| `distance` | pixels from the start |
| `fraction` | 0 at the start, 1 at the end |

Options: `ignore` (an entity or a list, e.g. the one casting the ray) and `sensors = true`
(also hit sensors; skipped by default). One-way platforms only stop rays that come from
above. `world.raycastAll` takes the same arguments and returns every hit, nearest first.

```lua
-- Line of sight: can the guard see the player?
local hit = world.raycast(guard.x, guard.y, player.x, player.y, { ignore = guard })
local sees = hit and hit.entity == player

-- Snap a shadow to the ground below the player.
local ground = world.raycast(player.x + player.w / 2, player.y + player.h, player.x + player.w / 2, player.y + 500,
    { ignore = player })
if ground then shadow.y = ground.y - shadow.h / 2 end
```

#### Joints

Connect two entities, or an entity and a fixed point in the world (pass `nil` as the second
entity). Both need `physics`, `solid` or `anchored`.

| Function | |
|---|---|
| `Joint.hinge(a, b?, options?)` | Pins them at one point so they turn around it: doors, wheels, pendulums, seesaws. Options: `x`, `y` (the pivot, default `a`'s centre), `motorSpeed` (degrees/second, turns it by itself), `maxTorque`, `minAngle`, `maxAngle` (degrees from the start) |
| `Joint.rope(a, b?, options?)` | Keeps them at most `length` apart, slack when closer: lamps, chains, grappling hooks. Options: `ax`, `ay` / `bx`, `by` (where it attaches, default the centres; without `b`, `bx`/`by` is the fixed point), `length` (default: the distance now) |
| `Joint.spring(a, b?, options?)` | Pulls them back to `length` apart, bouncing: suspension, wobbly things. Same options as rope, plus `stiffness` (oscillations per second, default 4) and `damping` (0 = keeps bouncing, 1 = no bounce, default 0.3) |
| `Joint.weld(a, b?, options?)` | Glues them together as they are now. Without `b`, fixes `a` in place |
| `Joint.chain(a, b?, options?) -> { links, joints }` | Spawns a chain of thin physics links from `a` to `b` (or to the fixed point `bx`, `by`), each hinged to the next: chandeliers, bridges, flails. Options: `ax`, `ay` / `bx`, `by` like rope, `links` (default one per 20 px), `thickness` (6), `color`, `mass` per link (0.2), `ghost = true` for links that pass through things. The links are solid and tagged `"chain"`; destroying one breaks it |

All of them take `collide = true` to let the two connected entities still bump into each
other (off by default). They return a `Joint`:

| Property / method | |
|---|---|
| `joint.kind` | `"hinge"`, `"rope"`, `"spring"` or `"weld"` (read-only) |
| `joint.alive` | `false` once destroyed, also when one of its entities is destroyed or loses its physics (read-only) |
| `joint.angle` | hinge: how far it has turned, -180..180 degrees (read-only) |
| `joint.motorSpeed` | hinge: degrees per second, clockwise. Setting it turns the motor on |
| `joint.length` | rope: longest length. Spring: relaxed length |
| `joint:destroy()` | Removes the joint; the entities stay |

```lua
-- A wrecking ball on a rope, hanging from (400, 0), given a shove.
local ball = world.spawn({ x = 500, y = 200, w = 40, h = 40, physics = true, solid = true, mass = 4 })
Joint.rope(ball, nil, { bx = 400, by = 0 })
ball:applyImpulse(600 * ball.mass, 0)

-- A windmill: a bar spinning around its centre.
local bar = world.spawn({ x = 700, y = 300, w = 160, h = 12, physics = true, solid = true })
Joint.hinge(bar, nil, { motorSpeed = 90 })

-- A lantern on a chain of 10 links, hanging from the ceiling at (300, 0).
local lantern = world.spawn({ x = 280, y = 200, w = 40, h = 40, physics = true, solid = true })
local chain = Joint.chain(lantern, nil, { bx = 300, by = 0, links = 10 })
task.delay(5, function() chain.links[5]:destroy() end)   -- snap!
```

The option tables are typed (`HingeOptions`, `RopeOptions`, `SpringOptions`, `WeldOptions`,
`ChainOptions`), so Studio's autocomplete lists their keys inside `{ }`. While the game runs,
the Live Explorer lists every joint under **Joints**, with its angle and an editable motor
speed or length.

#### Tags

Tags are labels for finding entities again: `"enemy"`, `"coin"`, `"breakable"`. An entity can
have any number. Set them in the scene editor (Properties > Tags: `enemy, flying`), in
`world.spawn({ tags = { "enemy" } })`, or with:

| Method | |
|---|---|
| `entity:addTag(tag)` | Adds it (nothing happens if it's already there) |
| `entity:removeTag(tag)` | Removes it |
| `entity:hasTag(tag) -> boolean` | |
| `world.findTagged(tag) -> {Entity}` | Every entity with it |
| `world.findFirstTagged(tag) -> Entity?` | The first one |

```lua
for _, e in world.findTagged("enemy") do e.vx = -60 end
player:onSensorEnter(function(other) if other:hasTag("hurts") then lives -= 1 end end)
```

A tag can't be empty or contain a comma; spaces around it are trimmed.

## Particles

`world.burst(options)` throws out a burst of particles: coin sparkles, hits, dust, confetti.
They aren't entities (no physics, no scripts, nothing to clean up), so thousands are cheap.
`entity:burst(options?)` does the same from an entity's centre. Both return how many were made.

| Option | Default | |
|---|---|---|
| `x`, `y` | entity's centre | where (needed for `world.burst`) |
| `count` | `20` | how many |
| `color` | gold | a colour, or a list to pick from at random: `{ "red", "orange", "yellow" }` |
| `endColor` | | the colour they turn into over their life |
| `speed` | `180` | pixels/second (each gets 40% to 100% of it) |
| `angle` | `-90` | direction in degrees, clockwise from right: `-90` = up, `90` = down |
| `spread` | `360` | the cone around `angle`: `360` = every way, `30` = a narrow jet |
| `life` | `0.6` | seconds (each lives 60% to 100% of it) |
| `size` / `endSize` | `6` / `0` | pixels at the start and the end (they shrink away) |
| `gravity` | `1` | times the world gravity; `0` floats |
| `drag` | `0` | air resistance: `3` slows them down fast |
| `shape` | `"circle"` | or `"square"`: spinning confetti |
| `fade` | `true` | fade out over their life |
| `screenSpace` | `false` | in window pixels over the HUD (`entity:burst`: the entity's own) |

```lua
world.burst({ x = 200, y = 100, count = 40, color = { "#ff5252", "#ffd740", "#69f0ae" },
    shape = "square", speed = 300, gravity = 1.5, life = 1.2 })
rocket:burst({ angle = 90, spread = 25, speed = 220, color = "orange", endColor = "gray", gravity = 0 })
```

At most 20,000 particles exist at once; past that the oldest go first.

## `Enum`

Some properties take one of a fixed set of choices. Each choice is an **EnumItem**:

| Enum | Items | Used by |
|---|---|---|
| `Enum.XAlignment` | `Left` (0), `Center` (1), `Right` (2) | `entity.textXAlign` |
| `Enum.YAlignment` | `Top` (0), `Center` (1), `Bottom` (2) | `entity.textYAlign` |
| `Enum.Shape` | `Box` (0), `Circle` (1), `Polygon` (2) | `entity.shape` |
| `Enum.Widget` | `Label`, `Button`, `TextBox`, `CheckBox`, `Slider`, `ProgressBar`, `Dropdown`, `List` | `window:add` |

```lua
local label = world.spawn({ text = "Hi", textXAlign = Enum.XAlignment.Left })
local a = label.textXAlign          -- Enum.XAlignment.Left
print(a.Name, a.Value, a.EnumType)  -- Left  0  Enum.XAlignment
if a == Enum.XAlignment.Left then label.textXAlign = Enum.XAlignment.Right end
for _, item in Enum.YAlignment:GetEnumItems() do print(item) end  -- Enum.YAlignment.Top ...
for _, enum in Enum:GetEnums() do print(enum) end
```

- Compare items with `==`. `tostring(item)` gives `"Enum.XAlignment.Left"`.
- Where a property takes an enum, its name as a string also works (`"left"`, any case). Reading the property always gives the EnumItem.
- Enums can't be changed, and a typo like `Enum.XAlignment.Middle` is an error that lists the real items.

## `Color`

An immutable colour with components from 0 to 1.

| Function | Description |
|---|---|
| `Color.new(r, g, b, a?)` | Components 0..1 (alpha defaults to 1) |
| `Color.fromRGB(r, g, b, a?)` | Components 0..255 |
| `Color.fromHSV(h, s, v, a?)` | Hue, saturation, value 0..1 (hue wraps around) |
| `Color.fromHex(text)` | `"#rgb"`, `"#rrggbb"`, `"#aarrggbb"` or a colour name |

| Member | Description |
|---|---|
| `c.r`, `c.g`, `c.b`, `c.a` | Components 0..1 (read-only: make a new colour instead) |
| `c:toHex() -> string` | `"#rrggbb"` (`"#aarrggbb"` if not opaque) |
| `c:toRGB() -> r, g, b` | Integers 0..255 |
| `c:toHSV() -> h, s, v` | Each 0..1 |
| `c:lerp(other, t) -> Color` | The colour `t` of the way from `c` to `other` |

```lua
player.color = Color.fromHSV(game.time() % 1, 0.8, 1)   -- rainbow
world.setBackground(Color.fromRGB(20, 24, 32))
print(Color.fromHex("orange"):toRGB())                  --> 255 165 0
```

`typeof(c) == "Color"`, `tostring(c) == "Color(#rrggbb)"` and equal colours are `==`.

## `camera`: follow, bounds, shake (optional)

A helper on top of the world camera. You don't have to use it: without it the camera simply
stays where `world.setCamera` puts it.

| Function | Description |
|---|---|
| `camera.follow(entity, options?)` | Keeps `entity` centred, so the world scrolls around it. Options: `smoothing` (0 = locked on, 0.8 = smooth, max 0.999), `offsetX`, `offsetY` (shift the view from the entity's centre) |
| `camera.unfollow()` | Stop following and leave the camera where it is |
| `camera.target() -> Entity?` | The entity being followed, or `nil` |
| `camera.setPosition(x, y)` / `camera.getPosition() -> x, y` | Same as `world.setCamera` / `getCamera`. Setting the position also stops following |
| `camera.setZoom(z)` / `camera.getZoom()` | 1 = normal |
| `camera.setBounds(x, y, w, h)` | Never show anything outside this rectangle, e.g. the level size. A level smaller than the screen is centred |
| `camera.clearBounds()` | Remove the bounds |
| `camera.shake(intensity?, duration?)` | Screen shake that fades out. Defaults: 8 pixels, 0.3 seconds. Only affects drawing |
| `camera.screenToWorld(x, y)` / `camera.worldToScreen(x, y)` | Convert between screen pixels and world coordinates |

The camera updates once per frame, after all `onUpdate` handlers. If the target is destroyed,
following stops automatically.

```lua
local player = world.spawn({ name = "Player", x = 0, y = 0 })
camera.follow(player, { smoothing = 0.85 })
camera.setBounds(0, 0, 3000, 1000)

game.onUpdate(function(dt)
    if input.isKeyDown("Right") then player.x += 300 * dt end
    if input.isKeyDown("Space") then camera.shake(6, 0.2) end
end)
```

## `task`: waiting and running things later

Times are in **game time**: they pause while the game is paused.

| Function | Description |
|---|---|
| `task.wait(seconds?) -> number` | Pauses the current script/task. No argument: until the next frame. Returns the seconds actually waited |
| `task.spawn(fn, ...) -> thread` | Runs `fn(...)` right away until it first waits, then carries on with your code |
| `task.delay(seconds, fn, ...) -> thread` | Runs `fn(...)` after `seconds` |
| `task.defer(fn, ...) -> thread` | Runs `fn(...)` at the end of this frame |
| `task.cancel(thread)` | Stops a delayed/deferred/waiting task from running again |

`spawn`, `delay` and `defer` also accept a coroutine (`thread`) instead of a function.
Errors inside a task go to Output with a traceback; other tasks keep running.

```lua
-- A countdown that doesn't block the rest of the game
task.spawn(function()
    for i = 3, 1, -1 do
        print(i)
        task.wait(1)
    end
    print("Go!")
end)

-- Flash an entity red for a moment
local function flash(e)
    e.color = "red"
    task.delay(0.15, function() e.color = "#4fc3f7" end)
end
```

## `input`

| Function | Description |
|---|---|
| `input.isKeyDown(name) -> boolean` | Key names: `"A"`..`"Z"`, `"0"`..`"9"`, `"Space"`, `"Left"`, `"Right"`, `"Up"`, `"Down"`, `"Shift"`, `"Ctrl"`, `"Return"`, `"Escape"`, `"F1"`..`"F12"`, ... |
| `input.isMouseDown() -> boolean` | Left mouse button |
| `input.mousePosition() -> x, y` | Mouse position in **world** coordinates |
| `input.mouseScreenPosition() -> x, y` | Mouse position in **window pixels** (for `screenSpace` entities, e.g. HUD buttons) |

## `game`

| Function | Description |
|---|---|
| `game.onUpdate(fn)` | Calls `fn(dt)` every frame. `dt` is the seconds since the last frame (at most 0.1) |
| `game.time() -> number` | Seconds since the game started (stops while paused) |
| `game.screenSize() -> w, h` | Size of the game view in pixels |
| `game.save(key, value)` | Saves `value` under `key`, kept between plays. `game.save(key, nil)` removes it |
| `game.load(key, default?) -> any` | The value saved under `key`, or `default` (nil if not given) |
| `game.window` | The game's own window, a `Window` (below) |

### Save data

`game.save` and `game.load` keep values between plays: high scores, unlocked levels,
settings. They are stored as JSON in one file per game, named after the project:

- Windows: `%LOCALAPPDATA%\Lumen2D\saves\<project name>.json`
- Linux: `~/.local/share/Lumen2D/saves/<project name>.json`

The editor and the exported game use the same file, so delete it to start fresh. You can
save `nil`, booleans, numbers, strings, `Color`s, and tables of these (lists, or tables with
string keys), nested. Entities, functions, tables that contain themselves, `nan` and `inf`
give an error that says where the problem is.

```lua
local best = game.load("highScore", 0)
if score > best then
    game.save("highScore", score)
end

game.save("settings", {volume = 0.8, skin = Color.fromHex("#33cc99"), levels = {1, 2, 3}})
local settings = game.load("settings", {})
print(settings.skin)                --> Color(#33cc99)
```

Every `game.save` writes the file straight away, so save when something changes, not
every frame. If the file is damaged, `game.load` returns defaults, a warning is shown, and
a copy is kept next to it as `<project name>.json.damaged`.

## `Window`

`game.window` is the window the game runs in. `Window.new(options?)` opens an extra, empty
window; fill it with [widgets](#widgets). Options and properties are the same:

| Property | Type | Default (`Window.new`) | |
|---|---|---|---|
| `title` | string | `"Window"` | title bar text |
| `width`, `height` | number | `400`, `300` | inner size in pixels |
| `x`, `y` | number | | position on the screen |
| `resizable` | boolean | `true` | can the user resize it? |
| `visible` | boolean | `true` | |
| `alwaysOnTop` | boolean | `false` | |
| `antialiasing` | boolean | project setting | `game.window` only: smooth edges and text, or `false` for crisp pixels (pixel art). Starts as the project's **Antialiasing** setting |
| `fullscreen` | boolean | `false` | |
| `opacity` | number | `1` | 0.05 .. 1 |
| `background` | Color | `"#1e1e24"` | for `game.window` this is the world background |
| `isOpen` | boolean | | read-only, `false` once closed |
| `isMain` | boolean | | read-only, `true` for `game.window` |

| Method | |
|---|---|
| `window:show()` / `window:hide()` | Hidden windows stay open |
| `window:close()` | Closes it. `game.window:close()` quits the game (in Studio: stops it) |
| `window:center()` | Moves it to the middle of the screen |
| `window:focus()` | Brings it to the front |
| `window:onClose(fn)` | Calls `fn()` when it closes (also when the user closes it) |
| `window:onResize(fn)` | Calls `fn(width, height)` when it's resized |
| `window:add(kind, props?) -> Widget` | Adds a widget (below) |

```lua
game.window.title = "My Game"
local inventory = Window.new({ title = "Inventory", width = 300, height = 200 })
inventory:center()
inventory:onClose(function() print("closed") end)
```

In Studio the game runs in the Viewport tab, so `game.window` changes (title, size, ...) are
remembered and read back but only take effect in the exported game. `Window.new` windows are
real everywhere and close when the game stops. Changing a closed window is an error.

### Widgets

Real Qt widgets: `window:add(kind, props?)`, where `kind` is an `Enum.Widget` item or its name.
On `game.window` the widget sits on top of the game (a menu button, a chat box); on a
`Window.new` window it fills that window.

```lua
local settings = Window.new({ title = "Settings", width = 300, height = 180 })
settings:center()
settings:add("Label", { text = "Volume", x = 16, y = 16 })
local volume = settings:add(Enum.Widget.Slider, { x = 90, y = 16, w = 180, min = 0, max = 100, value = 80 })
volume:onChanged(function(v) print("volume", v) end)
local name = settings:add("TextBox", { x = 16, y = 56, w = 254, placeholder = "Your name" })
name:onSubmit(function(text) print("hello", text) end)
local level = settings:add("Dropdown", { x = 16, y = 96, items = { "Easy", "Normal", "Hard" }, selected = 2 })
settings:add("Button", { text = "Done", x = 200, y = 136 }):onClick(function() settings:close() end)

local pause = game.window:add("Button", { text = "Pause", x = 8, y = 8 })   -- over the game
```

| Kind | Properties | Events |
|---|---|---|
| `Label` | `text`, `align` (an `Enum.XAlignment`); wraps long text | |
| `Button` | `text` | `onClick(fn())` |
| `TextBox` | `text`, `placeholder`, `password`, `maxLength` | `onChanged(fn(text))`, `onSubmit(fn(text))` (Enter) |
| `CheckBox` | `text`, `checked` | `onChanged(fn(checked))` |
| `Slider` | `value`, `min`, `max` (whole numbers, default 0..100) | `onChanged(fn(value))` |
| `ProgressBar` | `value`, `min`, `max`, `text` (format, `"%p%"` = percent) | |
| `Dropdown` | `items`, `selected` (from 1), `selectedText` (read-only) | `onChanged(fn(index, text))` |
| `List` | `items`, `selected`, `selectedText` | `onChanged(fn(index, text))` |

Every widget also has `x`, `y`, `w`, `h` (default: what fits), `visible`, `enabled`,
`fontSize`, `textColor`, `tooltip`, `kind` (read-only), `alive` (read-only), and the methods
`widget:focus()` and `widget:destroy()`. Pass any of them to `add` or set them later.

- `onChanged` fires when the **player** changes a widget, not when a script sets its value, so a script never loops on itself.
- Widgets on `game.window` don't take the keyboard (the arrow keys keep moving your player), except text boxes while typing; Enter gives the keyboard back to the game.
- Widgets go away with their window, and when the game stops. Using one after that is an error; check `widget.alive`.

---

## Example

```lua
local player = world.spawn({ name = "Player", x = 100, y = 100, color = "#4fc3f7" })

game.onUpdate(function(dt)
    if input.isKeyDown("Right") then player.x += 200 * dt end
    if input.isKeyDown("Space") and player.alive then
        print("Bye!")
        player:destroy()
    end
end)
```

## Not yet available

See ROADMAP.md: sound, sprite animation, tweens and more physics shapes.
