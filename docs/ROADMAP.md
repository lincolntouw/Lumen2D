# Roadmap / ideas

Rough ideas, not promises. Pick whatever is most fun.

Each area lists what's **not done yet** first; the finished work is folded away under
**Done** (click to open it). Ideas marked 💡 are new suggestions.

- [Scripting](#scripting)
- [Input and sound](#input-and-sound)
- [Graphics and animation](#graphics-and-animation)
- [Physics](#physics)
- [Editor](#editor)
- [Builds](#builds)
- [Quality](#quality)

## Scripting

- [ ] Tweens: `entity:tween({ x = 300, rotation = 90 }, 0.5, "outBack")` for smooth moves without `game.updated` code (returns a `Signal` for when it finishes)
- [ ] 💡 Property signals: `entity:propertyChanged("x"):connect(fn)`, like Roblox's `GetPropertyChangedSignal`
- [ ] 💡 `entity.destroying`: a signal that fires just before an entity is destroyed (drop its sound, spawn an explosion)
- [ ] 💡 `game.stepped`: a signal at the fixed 60 Hz physics rate, for physics code that must not depend on the frame rate
- [ ] 💡 `task.every(seconds, fn) -> Connection`: repeat something without writing a `while true do task.wait() end` loop
- [ ] 💡 A `shared` table that every script sees, for small bits of state without a module
- [ ] 💡 `fs.watch(path)`: a signal when a data file changes, to reload levels while the game runs
- [ ] 💡 JSON helpers: `fs.readJson` / `fs.writeJson` for level and dialogue data

<details>
<summary>Done (16)</summary>

- [x] `task.wait` / `spawn` / `delay` / `defer` / `cancel` (coroutine scheduler in `LuauRuntime`)
- [x] `Signal` and `Connection` types (`connect`, `once`, `wait`, `disconnect`, `Signal.new()` / `fire`), and every engine event as a signal: `game.updated`, `entity.touched` / `touchEnded` / `collided` / `sensorEntered` / `sensorExited`, `window.closed` / `resized`, `widget.clicked` / `changed` / `submitted`, `sound.ended`. The older `onX(fn)` calls still work and return a `Connection`
- [x] Collisions: `entity:overlaps(other)`, `world.query`, `entity.touched` / `touchEnded`
- [x] `Window` type: `game.window` and empty extra windows via `Window.new`
- [x] Qt widgets inside `Window`s and over the game: `window:add(Enum.Widget.Button, {...})` (Label, Button, TextBox, CheckBox, Slider, ProgressBar, Dropdown, List)
- [x] Selectable text: `textSelectable` entities (drag, double-click, Ctrl+C)
- [x] Type definitions file (`types/lumen.d.luau`) so luau-lsp can autocomplete the API
- [x] `Color` type (`fromRGB`, `fromHSV`, `fromHex`, `toHex`, `lerp`, ...)
- [x] Text options: font (system or a project .ttf), size, scaled, colour, bold/italic/underline, alignment
- [x] `screenSpace` entities for HUDs (ignore the camera), `input.mouseScreenPosition()`
- [x] `Enum` type: `Enum.XAlignment`, `Enum.YAlignment`, `Enum.Shape`, `Enum.Widget`
- [x] `Random.new(seed)`: repeatable random numbers (same level every time from the same seed)
- [x] Tags: `entity:addTag` / `hasTag`, `world.findTagged`, a Tags row in the scene editor
- [x] Save data: `game.save` / `game.load` (one JSON file per game)
- [x] `fs` library: `readFile` / `readBuffer` / `writeFile` / `appendFile` (strings or buffers), `exists`, `readDir`, `makeDir`, `removeFile`, `removeDir`, kept inside the project folder
- [x] Frame rate setting (30-1000 fps or the monitor's): `game.setFrameRate`, `game.fps()`

</details>

## Input and sound

- [ ] Gamepads: `input.isButtonDown("A")`, sticks, `input.gamepadButtonPressed` (XInput on Windows)
- [ ] 💡 Input actions: `input.bind("jump", { "Space", "W", "Up" })`, then `input.isActionDown("jump")` and `input.actionPressed`, so players can rebind keys
- [ ] 💡 `input.textTyped` signal: the characters typed (with Shift, accents, ...) for name entry and typing games
- [ ] 💡 Sounds in the world: `sound:attachTo(entity)` turns the pan and volume with its distance from the camera
- [ ] 💡 Fades: `sound:fadeTo(volume, seconds)`, and crossfading music between levels
- [ ] 💡 Volume groups: `Sound.setGroupVolume("music", 0.5)` with `group = "music"` on a sound, for a settings menu
- [ ] 💡 Streaming music: play long `.ogg` / `.mp3` files while decoding, instead of decoding the whole song first
- [ ] 💡 Play a sound from the Explorer (double-click or a play button), to hear it without running the game

<details>
<summary>Done (7)</summary>

- [x] Input events (signals): `input.keyPressed` / `keyReleased`, `mousePressed` / `mouseReleased` (Left / Right / Middle), `mouseMoved`, `wheelScrolled`
- [x] This-frame polling: `input.wasKeyPressed` / `wasKeyReleased`, `wasMousePressed` / `wasMouseReleased`, `input.wheelDelta()`, `isMouseDown("Right")`
- [x] Held keys and buttons are let go (with release events) when the game loses the keyboard
- [x] `Sound` type: `Sound.new` / `Sound.play` for `.wav` files, with `volume`, `speed` (pitch), `pan`, `looped`, `timePosition`, `pause` / `resume` and an `ended` signal; `Sound.setMasterVolume`. Our own mixer, silent in the tests
- [x] Sound effects in the examples and templates: coins and bounces (Feature Demo), footsteps (Grass World), jump and coins (Platformer)
- [x] `.ogg`, `.mp3` and `.flac` sounds, decoded by Qt Multimedia (FFmpeg)
- [x] Sound output through Qt Multimedia (`QAudioSink`), so it isn't Windows-only any more

</details>

## Graphics and animation

- [ ] Named animations defined once (`entity.animations = { walk = {...} }`), an `animationEnded` signal, frame events
- [ ] `camera.fade("black", 0.4)` / `camera.flash("white", 0.1)` for scene transitions and damage
- [ ] 💡 Tilemaps: one entity that draws a whole grid of tiles from a tileset (far cheaper than an entity per tile, as in Grass World)
- [ ] 💡 Nine-slice images (`sliceMargin = 8`) for UI panels and buttons that stretch without blurring the corners
- [ ] 💡 Simple 2D lights: a darkness layer with soft circles of light around chosen entities (torches, night levels)
- [ ] 💡 Trails: `entity.trail = { length = 0.3, color = "white" }` behind fast things

<details>
<summary>Done (5)</summary>

- [x] Sprite sheets and animation: `sheetColumns` / `sheetRows` / `frame`, `flipX` / `flipY`, `entity:playAnimation`
- [x] Particle bursts: `world.burst({ x = 100, y = 50, count = 30, color = "gold" })` for coins, hits, confetti
- [x] Antialiasing project setting (`game.window.antialiasing`), off for crisp pixel art
- [x] Top-down / 2.5D: Y-sort drawing, `examples/GrassWorld`
- [x] `canQuery = false` for purely visual entities (skipped by queries, touches and raycasts)

</details>

## Physics

- [ ] Collision layers: `layer = "enemy"` and `collidesWith = { "player", "world" }` (Box2D filter categories), so enemies pass through each other
- [ ] `world.shapecast` / `world.overlapCircle(x, y, r)`: "would a box this big fit here?", explosion radius, melee hitboxes
- [ ] `world.explode(x, y, radius, force)`: push every body away from a point, falling off with distance
- [ ] Capsule shape: the best player shape (smooth over seams and corners, no snagging on ledges)
- [ ] Edge / chain shapes: a smooth terrain line from a list of points (hills, cave walls) without lots of boxes
- [ ] Concave polygons: split into convex pieces automatically (one entity, several Box2D shapes)
- [ ] Conveyor belts: `surfaceSpeed = 120` moves whatever stands on it
- [ ] Water / buoyancy zones: a sensor with `density` that floats bodies and slows them (sets `drag`)
- [ ] Physics materials: `material = "ice" | "rubber" | "metal"` presets for friction + bounciness
- [ ] More joints: slider (prismatic, for elevators and pistons), wheel (car suspension), pulley, motor joint
- [ ] `bullet = true`: continuous collision for very fast bodies against other dynamic bodies
- [ ] `entity:move`: step up small ledges, snap down slopes, push the physics bodies it walks into
- [ ] True isometric helpers: world-to-screen projection for diamond tiles, sorting by tile
- [ ] Drop-through for one-way platforms: `entity:dropThrough()` for Down+Jump
- [ ] Ragdoll helper: a jointed body from one call
- [ ] 💡 `entity.landed` signal from `entity:move` (on the floor this frame, not the last), for landing dust and sounds
- [ ] 💡 `joint.broken` signal and a `breakForce` option, for ropes that snap and bridges that collapse

<details>
<summary>Done (14)</summary>

- [x] Physics on Box2D (`core/PhysicsWorld.cpp`): rotation, stacking, `mass`, `friction`, `bounciness`, `anchored` platforms, forces/impulses, `entity.collided`
- [x] Joints: hinge (with motor and limits), rope, spring, weld
- [x] Circle and polygon shapes, one-way platforms, sensors, `world.raycast` / `raycastAll`
- [x] Fixed 60 Hz physics at any frame rate, with drawing in between (interpolation)
- [x] A kinematic character controller: `entity:move(dx, dy)` slides along walls, reports floor / wall / ceiling
- [x] Hitboxes (`hitboxX/Y/W/H`): collide with only part of the picture
- [x] `drag` for bodies sliding on a top-down floor
- [x] `sensorEntered` / `sensorExited` from Box2D sensor events (cheaper than overlap checks for many sensors)
- [x] Chain helper: `Joint.chain(a, b, options)` for ropes made of bodies
- [x] Joints listed in the Live Explorer (kind, entities, angle, motor speed / length)
- [x] Joints in the scene editor: add, edit in Properties, drag their anchors; saved in the scene and made when it loads (`Joint.find`)
- [x] Physics debug: contact points, normals and raycasts in the overlay (Ctrl+3)
- [x] Destroy fallen entities: a project setting (and `world.setFallenHeight`) that cleans up bodies falling out of the level
- [x] Performance with thousands of entities (view culling, query pre-checks, a Live Explorer that keeps up)

</details>

## Editor

- [ ] Problems panel listing the diagnostics of every script
- [ ] Use the type checker for autocomplete too (`Luau::autocomplete`)
- [ ] Toolbox panel for assets with previews
- [ ] Drag polygon points on the canvas
- [ ] Scene joints: copy / paste / duplicate them with their entities
- [ ] Advanced docking (Qt Advanced Docking System) if `QDockWidget` feels limiting
- [ ] Rainbow brackets (each nesting level its own colour), as a setting
- [ ] "Play from here": start the game with the camera where the scene view is looking
- [ ] F12 in a running game saves a screenshot to the project's `screenshots/` folder
- [ ] A tiny confetti burst on the first successful build of a project
- [ ] 💡 Autocomplete for handlers: typing `.touched:connect(` offers `function(other) ... end` with the right parameters
- [ ] 💡 Find in all scripts (Ctrl+Shift+F), with the results in a panel
- [ ] 💡 Output filters: errors only, one script only, and a search box
- [ ] 💡 A signal view in the Live Explorer: how many functions are connected to each entity's signals (finding leaks)

<details>
<summary>Done (28)</summary>

- [x] **Scenes**: `.scene` files edited visually (select, drag, resize, undo) with properties in the Properties panel; `world.loadScene` and a start scene
- [x] Scenes: multi-select, copy/paste, rotate handle, entity groups/parenting
- [x] Editable properties (file name, read-only, project settings, main script)
- [x] Settings dialog (theme, tabs/spaces, font size, autocomplete, ...)
- [x] Basic autocomplete (keywords, API, members, words in the script)
- [x] Smarter autocomplete: signatures, docs, hover, call tips, simple type inference (`ScriptAnalyzer`)
- [x] Real type checking and diagnostics (squiggles) via Luau.Analysis, mode in Settings
- [x] Live Explorer docked in the editor while playing, with editable properties
- [x] Live Explorer: entity icons, folders collapsed by default, Studio's Properties panel (same rows and editors as the scene editor)
- [x] Entity classes (Entity / Folder / Sensor) instead of checkboxes: Add > Sensor, right-click > Change Class, `className`
- [x] Autocomplete: kind icons, and the list stays put (no refill / flicker) while typing
- [x] Table keys: the allowed keys show only while starting a new key in a typed table (`world.spawn({`), and close when the cursor leaves it
- [x] Project icons on the home screen's Recent Projects
- [x] Click an error in Output to jump to that line
- [x] Command Bar: run one line of Luau in the running game (View menu; Ctrl+4 in demos)
- [x] Autocomplete, type checking and Luau highlighting only for `.luau`/`.lua` files; other files open as plain text
- [x] `types/` hidden in the Explorer and kept up to date with the engine's API
- [x] Ctrl+Tab switching in most-recently-used order
- [x] Icons throughout the UI
- [x] Image viewer: zoom (in/out/fit/100%), pan, rotate 90° left/right and flip with undo, saved back to the file
- [x] Starter templates in New Project: Basic, Platformer, Feature Demo, Empty
- [x] Scene view: F frames the selection (Shift+F everything), cursor world coordinates in the corner
- [x] Script editor: Alt+Up/Down moves lines, Shift+Alt box selection, bracket matching, auto-closing brackets and quotes
- [x] Physics outlines overlay (demo Ctrl+3, Studio View menu)
- [x] Colour picker in the script editor: swatches after lines, a Pick colour chip in `Color.new(`, Ctrl+Shift+C
- [x] Table-key autocomplete setting
- [x] Project settings rows: Y-sort, Frame rate
- [x] Signals in the type definitions: `entity.touched:connect(function(other)` knows `other` is an Entity (in `--!strict` scripts)

</details>

## Builds

- [ ] Pack `game/` into one archive
- [ ] Exe version info (company, version, description in the file's Properties)
- [ ] "Zip it" button after a build, for sending the game to a friend
- [ ] Remember build times and show "usually takes ~4 s" in the progress bar
- [ ] 💡 Leave out files the game never uses (`.psd`, `.aseprite`, notes), with a project setting for patterns
- [ ] 💡 A Release / Debug choice: Debug keeps the Output window in the exported game for testers

<details>
<summary>Done (3)</summary>

- [x] Custom exe icon (any image; also the window icon)
- [x] Build in a background thread with a progress bar (status bar: stage, files, %, Cancel)
- [x] Sounds and every other project file are copied into the build

</details>

## Quality

- [ ] Generate the Entity part of `lumen.d.luau` from the property table, so docs can't drift
- [ ] Run the tests on every push (GitHub Actions, Windows runner)
- [ ] 💡 Benchmarks as their own test label (2,000-entity world: step, paint, Live Explorer), so slowdowns show up
- [ ] 💡 A fake audio device for tests of the output thread (buffers filled on time, no gaps)

<details>
<summary>Done (4)</summary>

- [x] Automated tests (`tests/`, CTest + QtTest): script API, physics regressions, scene files, editor, exporting
- [x] One table for entity properties (`core/EntityProperties.cpp`) shared by scripts, scenes and both explorers
- [x] The type checker runs over every example and New Project template, so API changes can't break them silently
- [x] Tests for signals, input events, WAV decoding and the mixer

</details>
